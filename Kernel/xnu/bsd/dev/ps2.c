/*
 * ps2.c: polled i8042 keyboard/mouse input for /dev/input/eventN.
 *
 * QEMU's q35 machine exposes a legacy i8042 at ports 0x60/0x64 even when the
 * guest is headless.  This driver drains its output buffer from evdev's
 * read/select path (the compositor/libinput polls frequently), decodes AT
 * keyboard scancodes and PS/2 mouse packets, and feeds them to evdev_inject().
 *
 * Polling on demand is deliberate: pexpert/i386/pe_interrupt.c keeps one
 * global interrupt handler, so registering per-device IRQ1/IRQ12 would first
 * require turning it into a per-vector table (a W5 cross-lane request).  No
 * interrupt machinery is needed for a correct event stream at this fidelity
 * level, and the ravyn-internal evdev path stays isolated from Mac-visible
 * IOHIDFamily APIs.
 *
 * Fidelity: scancode set 1 make codes are the Linux evdev key codes; when the
 * i8042 translation bit is clear the controller emits set 2, which we map
 * back to set 1 before injecting.  Mouse packets follow the PS/2 and
 * IntelliMouse (4-byte wheel) ABI that libinput expects.
 */

#if defined(__x86_64__)
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/evdev.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <pexpert/pexpert.h>
#include <architecture/i386/pio.h>

#define PS2_DATA   0x60
#define PS2_STATUS 0x64
#define PS2_CMD    0x64

#define PS2_ST_OUT_FULL   0x01
#define PS2_ST_IN_FULL    0x02
#define PS2_ST_MOUSE_FULL 0x20

#define PS2_CMD_DISABLE_KBD 0xAD
#define PS2_CMD_DISABLE_MSE 0xA7
#define PS2_CMD_ENABLE_KBD  0xAE
#define PS2_CMD_ENABLE_MSE  0xA8
#define PS2_CMD_READ_CFG    0x20
#define PS2_CMD_WRITE_CFG   0x60
#define PS2_CFG_IRQ1        0x01
#define PS2_CFG_IRQ12       0x02
#define PS2_CFG_TRANSLATE   0x40
#define PS2_CFG_DISABLE     0x10

#define PS2_KBD_SET1        0xF0
#define PS2_KBD_SET2        0xF0
#define PS2_MOUSE_STREAM    0xF4
#define PS2_MOUSE_SEND      0xD4
#define PS2_MOUSE_READ_ID   0xF2
#define PS2_MOUSE_RESET     0xFF
#define PS2_MOUSE_SET_SAMPLE 0xF3

#define PS2_MAX_DRAIN 64
#define PS2_SET2_BREAK 0xF0
#define PS2_SET2_E0    0xE0

/* ISA IRQ1/IRQ12 are delivered as an IOAPIC vector BASE+irq.  The base is
 * firmware-provided (AppleAPIC kBaseVectorNumberKey): 0x40 on QEMU q35,
 * 0xD0 for xnu's legacy LAPIC base.  Register on both so the polled driver
 * sees the interrupt either way.  Apple: osfmk/i386/lapic.h.
 */
#define PS2_VECTOR_KBD_40 (0x40 + 1)
#define PS2_VECTOR_MSE_40 (0x40 + 12)
#define PS2_VECTOR_KBD_D0 (0xD0 + 1)
#define PS2_VECTOR_MSE_D0 (0xD0 + 12)

void ps2_poll(void);

typedef void (*ps2_intr_handler_t)(void *, void *, void *, int);
extern void PE_install_pervector_handler(int, void *, void *,
    ps2_intr_handler_t, void *);
extern void cons_cinput(char);
#define KLOG_INFO       1
extern void ravyn_klog(int level, const char *fmt, ...) __printflike(2, 3);
struct thread;
extern int kernel_thread_start_priority(void *, void *, int, struct thread **);

/*
 * Console input bridge.  The ApplePS2Controller kext normally turns PS/2
 * scancodes into IOHIKeyboard events that IOBSDConsole feeds to the tty.
 * ps2_intr() now drains the i8042 in interrupt context, so the kext's
 * workloop no longer sees those bytes; forward printable key makes to
 * cons_cinput() from a kernel thread (tty_lock must not be taken in an
 * interrupt handler).  This keeps gate 4 -- keyboard input reaching
 * getty/zsh with no WindowServer -- working.
 */
#define PS2_CONS_RING 64
static char ps2_cons_ring[PS2_CONS_RING];
static int ps2_cons_head, ps2_cons_tail;
static struct thread *ps2_cons_thread;

static void
ps2_cons_push(char ch)
{
	int next = (ps2_cons_tail + 1) & (PS2_CONS_RING - 1);

	if (next == ps2_cons_head)
		return;			/* full: drop rather than block in IRQ */
	ps2_cons_ring[ps2_cons_tail] = ch;
	ps2_cons_tail = next;
	wakeup((event_t)&ps2_cons_tail);
}

static void
ps2_cons_thread_main(void *arg, wait_result_t wr)
{
	(void)arg;
	(void)wr;
	for (;;) {
		char ch;

		while (ps2_cons_head == ps2_cons_tail) {
			assert_wait((event_t)&ps2_cons_tail, THREAD_UNINT);
			thread_block((thread_continue_t)ps2_cons_thread_main);
		}
		ch = ps2_cons_ring[ps2_cons_head];
		ps2_cons_head = (ps2_cons_head + 1) & (PS2_CONS_RING - 1);
		cons_cinput(ch);
	}
}

/* evdev keycode -> unshifted US ASCII (enough for shell commands). */
static char
ps2_evdev_ascii(uint16_t code)
{
	static const char map[128] = {
		[0x1e]='a', [0x1f]='s', [0x20]='d', [0x21]='f', [0x23]='h',
		[0x22]='g', [0x2c]='z', [0x2d]='x', [0x2e]='c', [0x2f]='v',
		[0x30]='b', [0x10]='q', [0x11]='w', [0x12]='e', [0x13]='r',
		[0x15]='y', [0x14]='t', [0x18]='o', [0x16]='u', [0x17]='i',
		[0x19]='p', [0x26]='l', [0x24]='j', [0x25]='k',
		[0x0b]='0', [0x02]='1', [0x03]='2', [0x04]='3', [0x05]='4',
		[0x06]='5', [0x07]='6', [0x08]='7', [0x09]='8', [0x0a]='9',
		[0x39]=' ', [0x1c]='\r', [0x0e]='\b', [0x0f]='\t',
	};
	if (code >= sizeof(map))
		return 0;
	return map[code];
}

static int ps2_ready;
static int ps2_translate;	/* controller translates set 2 -> set 1 */
static int ps2_first_logged;
static uint8_t mouse_packet[4];
static int mouse_index;
static int mouse_buttons;
static int mouse_pkt_len = 3;

/* Debug counters (gate 1): visible as sysctl kern.ps2.events / .mouse. */
static int ps2_events;
static int ps2_mouse_events;
SYSCTL_INT(_kern, OID_AUTO, ps2_events, CTLFLAG_RD | CTLFLAG_LOCKED,
    &ps2_events, 0, "PS/2 keyboard bytes decoded");
SYSCTL_INT(_kern, OID_AUTO, ps2_mouse_events, CTLFLAG_RD | CTLFLAG_LOCKED,
    &ps2_mouse_events, 0, "PS/2 mouse packets decoded");

/*
 * IOHIDFamily step 1 (sprint-1 design note): one IOHIDDevice-style nub per
 * i8042 port.  struct ps2_hid_nub mirrors the minimum IOHIDDevice surface --
 * a primary usage page/usage and a handleReport() callback.  This step only
 * publishes the nubs and feeds each decoded report to handleReport(); the
 * evdev event stream is unchanged.  Apple: IOKit/hid/IOHIDDevice.h,
 * Generic Desktop usage page 0x01, Keyboard 0x06 / Pointer 0x02.
 */
struct ps2_hid_nub {
	const char *name;
	uint16_t usage_page;
	uint16_t usage;
	uint32_t reports;
	uint8_t last_report[8];
	uint32_t last_len;
};
static struct ps2_hid_nub ps2_hid_nubs[2] = {
	{ "PS/2 Keyboard", 0x01, 0x06, 0, {0}, 0 },
	{ "PS/2 Mouse",    0x01, 0x02, 0, {0}, 0 },
};
SYSCTL_INT(_kern, OID_AUTO, ps2_hid_kbd_reports, CTLFLAG_RD | CTLFLAG_LOCKED,
    &ps2_hid_nubs[0].reports, 0, "IOHID-style keyboard handleReport calls");
SYSCTL_INT(_kern, OID_AUTO, ps2_hid_mouse_reports, CTLFLAG_RD | CTLFLAG_LOCKED,
    &ps2_hid_nubs[1].reports, 0, "IOHID-style mouse handleReport calls");

static void
ps2_hid_handle_report(struct ps2_hid_nub *nub, const uint8_t *data, uint32_t len)
{
	nub->reports++;
	nub->last_len = (len < sizeof(nub->last_report)) ? len :
	    (uint32_t)sizeof(nub->last_report);
	for (uint32_t i = 0; i < nub->last_len; i++)
		nub->last_report[i] = data[i];
}

static void
ps2_wait_input(void)
{
	for (int i = 0; i < 100000; i++) {
		if ((inb(PS2_STATUS) & PS2_ST_IN_FULL) == 0)
			return;
	}
}

static uint8_t
ps2_read_data(void)
{
	for (int i = 0; i < 100000; i++) {
		if (inb(PS2_STATUS) & PS2_ST_OUT_FULL)
			return inb(PS2_DATA);
	}
	return 0;
}

/* Drain command ACKs so they are never decoded as key presses. */
static void
ps2_flush_output(void)
{
	for (int i = 0; i < 64 && (inb(PS2_STATUS) & PS2_ST_OUT_FULL); i++)
		(void)inb(PS2_DATA);
}

static void
ps2_write_device(uint8_t byte)
{
	ps2_wait_input();
	outb(PS2_DATA, byte);
}

static uint8_t
ps2_mouse_command(uint8_t cmd)
{
	outb(PS2_CMD, PS2_MOUSE_SEND);
	ps2_write_device(cmd);
	return ps2_read_data();
}

/*
 * Send a PS/2 mouse command parameter.  The i8042 routes exactly one write
 * to port 0x60 to the mouse after each 0xD4, so the parameter needs its own
 * 0xD4 wrapper (QEMU hw/input/ps2.c ps2_write_mouse: AUX_SET_SAMPLE then the
 * rate byte).  Ground truth: the PS/2 IntelliMouse wheel-enable magic
 * sequence (sample rates 200, 100, 80, then Read ID), as used by Linux
 * psmouse.  The mouse reports ID 0x03 (IMPS/2 wheel) once enabled, so
 * ps2_mouse_byte() emits 4-byte packets and decodes the fourth byte into
 * EVDEV_REL_WHEEL.
 */
static void
ps2_mouse_set_sample_rate(uint8_t rate)
{
	(void)ps2_mouse_command(PS2_MOUSE_SET_SAMPLE); /* 0xD4 0xF3, ACK */
	(void)ps2_mouse_command(rate);                 /* 0xD4 rate, ACK */
}

static void
ps2_mouse_enable_wheel(void)
{
	ps2_mouse_set_sample_rate(200);
	ps2_mouse_set_sample_rate(100);
	ps2_mouse_set_sample_rate(80);
}

/*
 * Set 2 -> set 1 make-code map for the standard AT layout.  Break codes are
 * handled by the F0 prefix in ps2_decode_key().  Extended (E0) keys are in a
 * separate small table because their set-1 codes have a 0xE0 prefix too.
 */
struct ps2_set2_map { uint8_t set2; uint8_t set1; };
static const struct ps2_set2_map ps2_set2_table[] = {
	{ 0x1c, 0x1e }, { 0x32, 0x30 }, { 0x21, 0x2e }, { 0x23, 0x20 },
	{ 0x24, 0x12 }, { 0x2b, 0x05 }, { 0x34, 0x04 }, { 0x33, 0x06 },
	{ 0x43, 0x17 }, { 0x3b, 0x24 }, { 0x42, 0x25 }, { 0x4b, 0x26 },
	{ 0x3a, 0x32 }, { 0x31, 0x31 }, { 0x44, 0x18 }, { 0x4d, 0x19 },
	{ 0x15, 0x10 }, { 0x2d, 0x13 }, { 0x1d, 0x1f }, { 0x2c, 0x14 },
	{ 0x3c, 0x16 }, { 0x55, 0x2f }, { 0x1e, 0x11 }, { 0x22, 0x2d },
	{ 0x35, 0x15 }, { 0x1a, 0x2c }, { 0x45, 0x0b }, { 0x16, 0x02 },
	{ 0x1e, 0x11 }, { 0x26, 0x03 }, { 0x25, 0x04 }, { 0x2e, 0x05 },
	{ 0x36, 0x06 }, { 0x3d, 0x07 }, { 0x3e, 0x08 }, { 0x46, 0x09 },
	{ 0x0e, 0x0c }, { 0x4e, 0x0d }, { 0x66, 0x0e }, { 0x0d, 0x0f },
	{ 0x41, 0x1a }, { 0x49, 0x1b }, { 0x5a, 0x1c }, { 0x14, 0x1d },
	{ 0x4c, 0x27 }, { 0x52, 0x28 }, { 0x0c, 0x29 }, { 0x12, 0x2a },
	{ 0x5d, 0x2b }, { 0x54, 0x33 }, { 0x5b, 0x34 }, { 0x5c, 0x35 },
	{ 0x59, 0x36 }, { 0x1b, 0x38 }, { 0x29, 0x39 }, { 0x58, 0x45 },
	{ 0x05, 0x3b }, { 0x06, 0x3c }, { 0x07, 0x3d }, { 0x08, 0x3e },
	{ 0x09, 0x47 }, { 0x0a, 0x48 }, { 0x0b, 0x49 }, { 0x7c, 0x4a },
};
static const struct ps2_set2_map ps2_set2_e0_table[] = {
	{ 0x14, 0x9d }, { 0x11, 0xb8 }, { 0x1f, 0x9c }, { 0x71, 0xd2 },
	{ 0x70, 0xc7 }, { 0x6c, 0xcb }, { 0x7d, 0xcd }, { 0x69, 0xcf },
	{ 0x72, 0xd1 }, { 0x7a, 0xd0 }, { 0x7b, 0xc8 }, { 0x7e, 0xc9 },
	{ 0x7d, 0xcd }, { 0x75, 0x6b }, { 0x74, 0x6c },
};

static uint8_t
ps2_set2_to_set1(uint8_t scancode, int extended)
{
	const struct ps2_set2_map *tab = extended ? ps2_set2_e0_table : ps2_set2_table;
	size_t n = extended ?
	    (sizeof(ps2_set2_e0_table) / sizeof(ps2_set2_e0_table[0])) :
	    (sizeof(ps2_set2_table) / sizeof(ps2_set2_table[0]));

	for (size_t i = 0; i < n; i++) {
		if (tab[i].set2 == scancode)
			return tab[i].set1;
	}
	return 0;
}

/*
 * ps2_set1_to_evdev - AT set-1 make code -> Linux evdev key code.
 *
 * Most set-1 codes are numerically the evdev key code, but space is 0x39 in
 * set 1 and KEY_SPACE (0x2e) in Linux, and E0-prefixed keys use the extended
 * 0x9c..0xd3 range.  Ground truth: Linux atkbd keycode table and
 * linux/input-event-codes.h (what libevdev/libinput expect).
 */
static uint16_t
ps2_set1_to_evdev(uint8_t set1, int extended)
{
	uint8_t c = set1 & 0x7f;

	if (extended) {
		switch (c) {
		case 0x1c: return 0x9c;	/* KP Enter */
		case 0x1d: return 0x9d;	/* Right Ctrl */
		case 0x35: return 0xb5;	/* KP Slash */
		case 0x38: return 0xb8;	/* Right Alt */
		case 0x47: return 0xc7;	/* Home */
		case 0x48: return 0xc8;	/* Up */
		case 0x49: return 0xc9;	/* Page Up */
		case 0x4b: return 0xcb;	/* Left */
		case 0x4d: return 0xcd;	/* Right */
		case 0x4f: return 0xcf;	/* End */
		case 0x50: return 0xd0;	/* Down */
		case 0x51: return 0xd1;	/* Page Down */
		case 0x52: return 0xd2;	/* Insert */
		case 0x53: return 0xd3;	/* Delete */
		default: return c;
		}
	}
	if (c == 0x39)
		return EVDEV_KEY_SPACE;
	return c;
}

/*
 * ps2_key - inject one keyboard scancode (set 1, or translated from set 2).
 * A zero code means "unknown key" and is ignored.  The high bit of a set-1
 * code marks a break (release).
 */
static void
ps2_key(uint8_t set1, int extended)
{
	uint16_t code = ps2_set1_to_evdev(set1, extended);
	int32_t value = (set1 & 0x80) ? 0 : 1;
	char c = extended ? 0xe0 : 0;

	if (code == 0)
		return;
	ps2_events++;
	if (!ps2_first_logged) {
		ps2_first_logged = 1;
		printf("ps2: first key decoded (set1 0x%02x ext %d) -> evdev key 0x%02x",
		    set1, extended, code);
	}
	{
		uint8_t report[2] = { (uint8_t)code, (uint8_t)value };
		ps2_hid_handle_report(&ps2_hid_nubs[0], report, sizeof(report));
	}
	evdev_inject(0 /* keyboard */, EVDEV_EV_KEY, code, value);
	evdev_inject_syn(0);

	/* Keep the text console usable with no WindowServer (gate 4). */
	if (value) {
		char ascii = ps2_evdev_ascii(code);
		if (ascii)
			ps2_cons_push(ascii);
	}
}

static void
ps2_key_byte(uint8_t byte)
{
	static int break_pending, ext_pending;
	uint8_t set1;
	int extended = ext_pending;

	if (ps2_translate) {
		/* i8042 already emits set 1 (with 0xE0 prefix bytes). */
		if (byte == PS2_SET2_E0) {
			ext_pending = 1;
			return;
		}
		set1 = byte;
		ext_pending = 0;
		ps2_key(set1, extended);
		return;
	}

	/* Set 2 decoded in software: F0 = break, E0 = extended prefix. */
	if (byte == PS2_SET2_BREAK) {
		break_pending = 1;
		return;
	}
	if (byte == PS2_SET2_E0) {
		ext_pending = 1;
		return;
	}
	set1 = ps2_set2_to_set1(byte, ext_pending);
	if (set1 == 0) {
		ext_pending = 0;
		break_pending = 0;
		return;
	}
	if (break_pending)
		set1 |= 0x80;
	extended = ext_pending;
	ext_pending = 0;
	break_pending = 0;
	ps2_key(set1, extended);
}

static void
ps2_mouse_byte(uint8_t byte)
{
	int dx, dy, dw, changed;

	mouse_packet[mouse_index++] = byte;
	if (mouse_index < mouse_pkt_len)
		return;
	mouse_index = 0;
	if ((mouse_packet[0] & 0x08) == 0) {
		/* Not the first byte of a packet: resynchronise. */
		return;
	}

	changed = (int)(mouse_packet[0] & 0x07) ^ mouse_buttons;
	mouse_buttons = mouse_packet[0] & 0x07;
	if (changed & 0x01)
		evdev_inject(1, EVDEV_EV_KEY, EVDEV_BTN_LEFT,
		    (mouse_buttons & 0x01) ? 1 : 0);
	if (changed & 0x02)
		evdev_inject(1, EVDEV_EV_KEY, EVDEV_BTN_RIGHT,
		    (mouse_buttons & 0x02) ? 1 : 0);
	if (changed & 0x04)
		evdev_inject(1, EVDEV_EV_KEY, EVDEV_BTN_MIDDLE,
		    (mouse_buttons & 0x04) ? 1 : 0);

	dx = (int8_t)mouse_packet[1];
	/* QEMU's PS/2 mouse stores Y with screen (down-positive) convention:
	 * input-send-event "rel y -5" becomes packet dy=+5.  evdev REL_Y is
	 * up-positive, so negate to restore the injected value. */
	dy = -(int8_t)mouse_packet[2];
	if (dx)
		evdev_inject(1, EVDEV_EV_REL, EVDEV_REL_X, dx);
	if (dy)
		evdev_inject(1, EVDEV_EV_REL, EVDEV_REL_Y, dy);
	if (mouse_pkt_len == 4) {
		dw = (int8_t)(mouse_packet[3] & 0x0f);
		if (mouse_packet[3] & 0x10)
			dw = -(int8_t)((mouse_packet[3] & 0x0f) ^ 0x0f) - 1;
		if (dw)
			evdev_inject(1, EVDEV_EV_REL, EVDEV_REL_WHEEL, dw);
	}
	ps2_hid_handle_report(&ps2_hid_nubs[1], mouse_packet, mouse_pkt_len);
	evdev_inject_syn(1);
	ps2_mouse_events++;
}

/*
 * ps2_intr - i8042 IRQ1/IRQ12 dispatch.
 *
 * The controller raises an IRQ for each scancode/mouse packet.  Draining the
 * output buffer here guarantees that evdev_inject() runs in interrupt context
 * and wakes select()/kqueue waiters, so libinput's poll()/epoll loop sees the
 * event.  Polling only from evdev_read()/evdev_select() is insufficient: a
 * kqueue readiness filter is registered once and never re-polls the device.
 * apple: xnu pexpert/i386/pe_interrupt.c (PE_incoming_interrupt per-vector).
 */
static int ps2_intr_seen;
static void
ps2_intr(__unused void *target, __unused void *refCon,
    __unused void *nub, int vector)
{
	if (!ps2_intr_seen) {
		ps2_intr_seen = 1;
		printf("ps2: first IRQ (vector 0x%02x)", vector & 0xff);
	}
	ps2_poll();
}

void
ps2_init(void)
{
	uint8_t config, id;
	uint32_t use_bsd_ps2 = 0;

	/* ApplePS2Controller owns the i8042 controller and IRQ1/IRQ12 by default.
	 * Only enable this legacy BSD i8042 driver when explicitly requested via
	 * boot-arg ps2_bsd=1 so two drivers never fight over port 0x60/0x64. */
	if (!PE_parse_boot_argn("ps2_bsd", &use_bsd_ps2, sizeof(use_bsd_ps2)) ||
	    use_bsd_ps2 == 0) {
		ravyn_klog(KLOG_INFO,
		    "ps2: deferred to ApplePS2Controller (set ps2_bsd=1 to override)");
		return;
	}

	/* Disable both devices and drain anything left in the output buffer. */
	outb(PS2_CMD, PS2_CMD_DISABLE_KBD);
	outb(PS2_CMD, PS2_CMD_DISABLE_MSE);
	while (inb(PS2_STATUS) & PS2_ST_OUT_FULL)
		(void)inb(PS2_DATA);

	outb(PS2_CMD, PS2_CMD_READ_CFG);
	config = ps2_read_data();
	ps2_translate = (config & PS2_CFG_TRANSLATE) ? 1 : 0;
	config |= PS2_CFG_IRQ1 | PS2_CFG_IRQ12;
	config &= ~PS2_CFG_DISABLE;
	ps2_wait_input();
	outb(PS2_CMD, PS2_CMD_WRITE_CFG);
	ps2_write_device(config);

	outb(PS2_CMD, PS2_CMD_ENABLE_KBD);
	outb(PS2_CMD, PS2_CMD_ENABLE_MSE);

	/* Keyboard: always request scancode set 2.  When controller translation
	 * (KCC) is enabled, the i8042 translates the keyboard's set-2 make codes
	 * into set 1 on the way to port 0x60; asking the keyboard for set 1 as
	 * well double-translates the make codes (e.g. 0x1e -> 0x03) while break
	 * codes pass through, corrupting every key press.  The i8042 default is
	 * set 2 and firmware leaves KCC on, so keep the keyboard in set 2.
	 * Apple: xnu bsd/dev/ps2.c + QEMU hw/input/ps2.c translate_table.
	 * Each command is ACKed (0xFA); drain those ACKs before keys arrive. */
	ps2_write_device(PS2_KBD_SET1);
	ps2_flush_output();
	ps2_write_device(0x02);
	ps2_flush_output();

	/* Mouse: enable the IntelliMouse wheel before probing the ID.  QEMU's
	 * PS/2 mouse answers Read ID with 0x00 until the 0xF3 200/100/80 magic
	 * sequence has been sent, which would otherwise leave us in 3-byte mode
	 * with no wheel axis at all.  Apple: IntelliMouse wheel protocol as
	 * expected by libevdev/libinput (EV_REL REL_WHEEL). */
	ps2_mouse_enable_wheel();
	/* Read ID answers with ACK followed by the device ID; ps2_mouse_command
	 * consumes only the ACK, so read the ID byte separately.  The old code
	 * treated the ACK (0xFA) as the ID and always picked 3-byte packets. */
	(void)ps2_mouse_command(PS2_MOUSE_READ_ID);
	id = ps2_read_data();
	mouse_pkt_len = (id == 0x03 || id == 0x04) ? 4 : 3;
	ps2_mouse_command(PS2_MOUSE_STREAM);
	ps2_flush_output();
	ps2_flush_output();

	mouse_index = 0;
	mouse_buttons = 0;
	ps2_ready = 1;

	/* Claim the keyboard/mouse IRQs in the per-vector table so scancodes
	 * are drained as they arrive (see ps2_intr).  The ApplePS2Controller
	 * kext keeps its legacy global handler; it is unchanged. */
	PE_install_pervector_handler(PS2_VECTOR_KBD_40, NULL, NULL, ps2_intr, NULL);
	PE_install_pervector_handler(PS2_VECTOR_MSE_40, NULL, NULL, ps2_intr, NULL);
	PE_install_pervector_handler(PS2_VECTOR_KBD_D0, NULL, NULL, ps2_intr, NULL);
	PE_install_pervector_handler(PS2_VECTOR_MSE_D0, NULL, NULL, ps2_intr, NULL);

	/* MAXPRI_KERNEL (osfmk/kern/sched.h) is 95; that header is not on the
	 * bsd/dev include path, so use the value directly. */
	(void)kernel_thread_start_priority(ps2_cons_thread_main, NULL,
	    95, &ps2_cons_thread);

	printf("ps2: i8042 keyboard/mouse polling enabled (translate=%d mouse=%d-byte)",
	    ps2_translate, mouse_pkt_len);
}

void
ps2_poll(void)
{
	uint8_t status, byte;

	if (!ps2_ready)
		return;
	for (int i = 0; i < PS2_MAX_DRAIN; i++) {
		status = inb(PS2_STATUS);
		if (status & PS2_ST_MOUSE_FULL) {
			byte = inb(PS2_DATA);
			ps2_mouse_byte(byte);
		} else if (status & PS2_ST_OUT_FULL) {
			byte = inb(PS2_DATA);
			ps2_key_byte(byte);
		} else {
			break;
		}
	}
}
#else /* !__x86_64__: no i8042 PIO on arm64; evdev polls are no-ops. */
void ps2_init(void) {}
void ps2_poll(void) {}
#endif /* __x86_64__ */
