/*
 * ps2.c: polled i8042 keyboard/mouse input for /dev/input/eventN.
 *
 * QEMU's q35 machine exposes a legacy i8042 at ports 0x60/0x64 even when the
 * guest is headless.  This driver drains its output buffer from evdev's
 * read/select path (the guest compositor polls every 50 ms), decodes AT
 * scancode set 1 and PS/2 mouse packets, and feeds them to evdev_inject().
 *
 * Polling on demand is deliberate: pexpert/i386/pe_interrupt.c keeps a single
 * global interrupt handler, so registering IRQ1/IRQ12 would first require
 * turning that into a per-vector table.  No interrupt machinery is needed for
 * a correct event stream at this fidelity level.
 */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/evdev.h>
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

#define PS2_KBD_SET1        0xF0
#define PS2_MOUSE_STREAM    0xF4
#define PS2_MOUSE_SEND      0xD4

#define PS2_MAX_DRAIN 64

static int ps2_ready;
static uint8_t mouse_packet[3];
static int mouse_index;
static int mouse_buttons;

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

static void
ps2_write_device(uint8_t byte)
{
	ps2_wait_input();
	outb(PS2_DATA, byte);
}

/* Set 1 make codes are numerically the Linux evdev key codes for the
 * standard AT layout; the high bit marks a break (key release). */
static void
ps2_key(uint8_t scancode)
{
	uint16_t code = scancode & 0x7f;
	int32_t value = (scancode & 0x80) ? 0 : 1;

	if (code == 0)
		return;
	evdev_inject(0 /* keyboard */, EVDEV_EV_KEY, code, value);
	evdev_inject(0, EVDEV_EV_SYN, 0, 0);
}

static void
ps2_mouse_byte(uint8_t byte)
{
	int dx, dy, changed;

	mouse_packet[mouse_index++] = byte;
	if (mouse_index < 3)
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
	dy = (int8_t)mouse_packet[2];
	if (dx)
		evdev_inject(1, EVDEV_EV_REL, EVDEV_REL_X, dx);
	if (dy)
		evdev_inject(1, EVDEV_EV_REL, EVDEV_REL_Y, dy);
	evdev_inject(1, EVDEV_EV_SYN, 0, 0);
}

void
ps2_init(void)
{
	uint8_t config;

	/* Disable both devices and drain anything left in the output buffer. */
	outb(PS2_CMD, PS2_CMD_DISABLE_KBD);
	outb(PS2_CMD, PS2_CMD_DISABLE_MSE);
	while (inb(PS2_STATUS) & PS2_ST_OUT_FULL)
		(void)inb(PS2_DATA);

	outb(PS2_CMD, PS2_CMD_READ_CFG);
	config = ps2_read_data();
	config |= PS2_CFG_IRQ1 | PS2_CFG_IRQ12;
	config &= ~0x10;		/* clear "keyboard disabled" */
	ps2_wait_input();
	outb(PS2_CMD, PS2_CMD_WRITE_CFG);
	ps2_write_device(config);

	outb(PS2_CMD, PS2_CMD_ENABLE_KBD);
	outb(PS2_CMD, PS2_CMD_ENABLE_MSE);

	/* Keyboard: scancode set 1.  Mouse: stream mode, data reporting on. */
	ps2_write_device(PS2_KBD_SET1);
	ps2_write_device(0x01);
	outb(PS2_CMD, PS2_MOUSE_SEND);
	ps2_write_device(PS2_MOUSE_STREAM);

	mouse_index = 0;
	mouse_buttons = 0;
	ps2_ready = 1;
	ravyn_klog(KLOG_INFO, "ps2: i8042 keyboard/mouse polling enabled");
}

void
ps2_poll(void)
{
	uint8_t status, byte;

	if (!ps2_ready)
		return;
	for (int i = 0; i < PS2_MAX_DRAIN; i++) {
		status = inb(PS2_STATUS);
		if (status & PS2_ST_OUT_FULL) {
			byte = inb(PS2_DATA);
			ps2_key(byte);
		} else if (status & PS2_ST_MOUSE_FULL) {
			byte = inb(PS2_DATA);
			ps2_mouse_byte(byte);
		} else {
			break;
		}
	}
}
