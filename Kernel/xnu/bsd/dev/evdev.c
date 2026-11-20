/*
 * evdev.c: minimal Linux-compatible /dev/input/eventN driver.
 *
 * Provides the two virtual input devices that the libudev stub in the guest
 * advertises (event0 = keyboard, event1 = mouse).  This is an honest, real
 * evdev implementation of everything libinput needs in order to *enumerate*
 * a device: identity, name, capabilities and property bits.  Events arrive
 * from the polled i8042/PS-2 driver (ps2.c) or, for tests, from a guest
 * writing struct evdev_event records to the node.  With an empty queue read()
 * returns EAGAIN and select() reports "not ready" -- no fake activity.
 *
 * Registered as a pseudo-device through MASTER (evdev_init).
 */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/conf.h>
#include <sys/proc.h>
#include <sys/uio.h>
#include <sys/malloc.h>
#include <sys/select.h>
#include <sys/fcntl.h>
#include <kern/locks.h>
#include <sys/evdev.h>
#include <miscfs/devfs/devfs.h>

int evdev_major = -1;
static void *evdev_nodes[2];

#define EVDEV_KEYBOARD 0
#define EVDEV_MOUSE    1
#define EVDEV_NODES    2
#define EVDEV_QUEUE_SZ 128

/* One event ring per node.  A zeroed selinfo is fine: selrecord() lazily
 * initialises its waitq (sys_generic.c:2190). */
struct evdev_queue {
	struct evdev_event events[EVDEV_QUEUE_SZ];
	u_int head, tail, count;
	struct selinfo sel;
	lck_spin_t lock;
};
static struct evdev_queue evdev_queues[EVDEV_NODES];
static lck_grp_t *evdev_lck_grp;
static lck_attr_t *evdev_lck_attr;

static int evdev_open(dev_t dev, int flags, int devtype, struct proc *p);
static int evdev_close(dev_t dev, int flags, int devtype, struct proc *p);
void ps2_init(void);
void ps2_poll(void);

static int evdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int flag, struct proc *p);
static int evdev_read(dev_t dev, struct uio *uio, int ioflag);
static int evdev_write(dev_t dev, struct uio *uio, int ioflag);
static int evdev_select(dev_t dev, int which, void *wql, struct proc *p);

static struct cdevsw evdev_cdevsw = {
	.d_open       = evdev_open,
	.d_close      = evdev_close,
	.d_read       = evdev_read,
	.d_write      = evdev_write,
	.d_ioctl      = evdev_ioctl,
	.d_stop       = eno_stop,
	.d_reset      = eno_reset,
	.d_ttys       = NULL,
	.d_select     = evdev_select,
	.d_mmap       = eno_mmap,
	.d_strategy   = eno_strat,
	.d_reserved_1 = NULL,
	.d_reserved_2 = NULL,
	.d_type       = 0,
};

static void
evdev_setbit(uint8_t *bits, size_t nbytes, unsigned int bit)
{
	if (bit / 8 < nbytes)
		bits[bit / 8] |= (uint8_t)(1U << (bit % 8));
}

/*
 * evdev_init - MASTER pseudo-device init entry point.
 */
int
evdev_init(__unused int the_cnt)
{
	static const char *names[EVDEV_NODES] = {
	    "input/event0", "input/event1" };

	evdev_lck_grp = lck_grp_alloc_init("evdev", LCK_GRP_ATTR_NULL);
	evdev_lck_attr = lck_attr_alloc_init();
	for (int i = 0; i < EVDEV_NODES; i++)
		lck_spin_init(&evdev_queues[i].lock, evdev_lck_grp, evdev_lck_attr);

	evdev_major = cdevsw_add(-1, &evdev_cdevsw);
	if (evdev_major < 0) {
		ravyn_klog(KLOG_ERROR, "evdev: cdevsw_add() failed");
		return evdev_major;
	}

	for (int i = 0; i < 2; i++) {
		evdev_nodes[i] = devfs_make_node(makedev(evdev_major, i),
		    DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "%s", names[i]);
		if (evdev_nodes[i] == NULL)
			ravyn_klog(KLOG_ERROR, "evdev: devfs_make_node(/dev/%s) failed",
			    names[i]);
	}

	ravyn_klog(KLOG_INFO, "evdev: /dev/input/event0-1 registered (major %d)",
	    evdev_major);
	ps2_init();
	return 0;
}

static int
evdev_open(__unused dev_t dev, __unused int flags,
           __unused int devtype, __unused struct proc *p)
{
	return 0;
}

static int
evdev_close(__unused dev_t dev, __unused int flags,
            __unused int devtype, __unused struct proc *p)
{
	return 0;
}

/*
 * evdev_inject - append one event to a node's ring and wake select()ers.
 * Called by the polled PS/2 driver and by the test-only write path below.
 */
void
evdev_inject(int node, uint16_t type, uint16_t code, int32_t value)
{
	struct evdev_queue *q;
	struct evdev_event *ev;
	int wake = 0;

	if (node < 0 || node >= EVDEV_NODES)
		return;
	q = &evdev_queues[node];
	lck_spin_lock(&q->lock);
	if (q->count < EVDEV_QUEUE_SZ) {
		ev = &q->events[q->tail];
		microtime(&ev->time);
		ev->type = type;
		ev->code = code;
		ev->value = value;
		q->tail = (q->tail + 1) % EVDEV_QUEUE_SZ;
		q->count++;
		wake = 1;
	}
	lck_spin_unlock(&q->lock);
	if (wake)
		selwakeup(&q->sel);
}

static int
evdev_select(dev_t dev, int which, void *wql, struct proc *p)
{
	struct evdev_queue *q;
	int minor_no = minor(dev);
	int ready;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return 0;
	if (which & FWRITE)
		return 1;			/* writes never block */
	q = &evdev_queues[minor_no];
	ps2_poll();		/* no IRQ: drain the i8042 on demand */
	lck_spin_lock(&q->lock);
	ready = (q->count > 0);
	lck_spin_unlock(&q->lock);
	if (!ready)
		selrecord(p, &q->sel, wql);
	return ready;
}

static int
evdev_read(dev_t dev, struct uio *uio, int ioflag)
{
	struct evdev_queue *q;
	struct evdev_event ev;
	int minor_no = minor(dev);
	int error = 0;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return ENXIO;
	q = &evdev_queues[minor_no];
	ps2_poll();		/* readers also drain the i8042 */
	while (uio_resid(uio) >= (int)sizeof(ev)) {
		lck_spin_lock(&q->lock);
		if (q->count == 0) {
			lck_spin_unlock(&q->lock);
			break;
		}
		ev = q->events[q->head];
		q->head = (q->head + 1) % EVDEV_QUEUE_SZ;
		q->count--;
		lck_spin_unlock(&q->lock);
		if ((error = uiomove(&ev, sizeof(ev), uio)) != 0)
			return error;
	}
	if (q->count == 0 && uio_resid(uio) >= (int)sizeof(ev) &&
	    (ioflag & O_NONBLOCK) && error == 0)
		return EAGAIN;
	return error;
}

/* Test hook: write() struct evdev_event records to inject events without
 * needing a PS/2 front end.  Kept deliberately raw -- this is a kernel test
 * interface, not part of the Linux evdev ABI. */
static int
evdev_write(dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct evdev_event ev;
	int minor_no = minor(dev);
	int error;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return ENXIO;
	while (uio_resid(uio) >= (int)sizeof(ev)) {
		if ((error = uiomove(&ev, sizeof(ev), uio)) != 0)
			return error;
		evdev_inject(minor_no, ev.type, ev.code, ev.value);
	}
	return 0;
}

static int
evdev_ioctl(__unused dev_t dev, u_long cmd, caddr_t data,
            __unused int flag, __unused struct proc *p)
{
	user_addr_t uptr = (user_addr_t)(uintptr_t)data;
	int minor_no = minor(dev);
	int nr = (int)(cmd & 0xff);
	size_t len = IOCPARM_LEN(cmd);
	int version;
	struct evdev_id id;
	struct evdev_absinfo abs;
	uint8_t bits[128];
	const char *str;
	size_t slen;
	int grab;

	if (IOCGROUP(cmd) != 'E')
		return ENOTTY;

	switch (nr) {
	case 0x01: /* EVIOCGVERSION */
		version = EVDEV_EVENT_VERSION;
		return copyout(&version, uptr, sizeof(version));

	case 0x02: /* EVIOCGID */
		memset(&id, 0, sizeof(id));
		id.bustype = EVDEV_BUS_VIRTUAL;
		id.vendor = 0x1;
		id.product = (uint16_t)(minor_no + 1);
		id.version = 1;
		return copyout(&id, uptr, sizeof(id));

	case 0x06: /* EVIOCGNAME(len) */
		str = (minor_no == EVDEV_KEYBOARD) ?
		    "ravynOS Virtual Keyboard" : "ravynOS Virtual Mouse";
		slen = strlen(str) + 1;
		return copyout(str, uptr, (len < slen) ? len : slen);

	case 0x07: /* EVIOCGPHYS(len) */
		str = (minor_no == EVDEV_KEYBOARD) ?
		    "ravynos/input/event0" : "ravynos/input/event1";
		slen = strlen(str) + 1;
		return copyout(str, uptr, (len < slen) ? len : slen);

	case 0x08: /* EVIOCGUNIQ(len) */
		return copyout("", uptr, (len < 1) ? len : 1);

	case 0x09: /* EVIOCGPROP(len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_MOUSE)
			evdev_setbit(bits, sizeof(bits), EVDEV_INPUT_PROP_POINTER);
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	case 0x20 + EVDEV_EV_SYN: /* EVIOCGBIT(EV_SYN, len) */
		memset(bits, 0, sizeof(bits));
		evdev_setbit(bits, sizeof(bits), 0); /* SYN_REPORT */
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	case 0x20 + EVDEV_EV_KEY: /* EVIOCGBIT(EV_KEY, len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_KEYBOARD) {
			/* AT set-1 scancodes map 1:1 to Linux key codes; the
			 * xkb keymap needs every bit, not just letters, or keys
			 * outside A-Z are silently dropped as NoSymbol. */
			for (unsigned k = 1; k < 0x80; k++)
				evdev_setbit(bits, sizeof(bits), k);
		} else {
			evdev_setbit(bits, sizeof(bits), EVDEV_BTN_LEFT);
			evdev_setbit(bits, sizeof(bits), EVDEV_BTN_RIGHT);
			evdev_setbit(bits, sizeof(bits), EVDEV_BTN_MIDDLE);
		}
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	case 0x20 + EVDEV_EV_REL: /* EVIOCGBIT(EV_REL, len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_MOUSE) {
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_X);
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_Y);
		}
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	case 0x18: /* EVIOCGKEY(len) */
	case 0x19: /* EVIOCGLED(len) */
	case 0x1a: /* EVIOCGSND(len) */
	case 0x1b: /* EVIOCGSW(len) */
	case 0x0a: /* EVIOCGMTSLOTS(len) */
		memset(bits, 0, sizeof(bits));
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	case 0x03: /* EVIOCGREP / EVIOCSREP */
	case 0x04: /* EVIOCGKEYCODE / EVIOCSKEYCODE */
		memset(bits, 0, sizeof(bits));
		return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));

	default:
		if (nr >= 0x20 && nr < 0x40) { /* other EVIOCGBIT(ev, len) */
			memset(bits, 0, sizeof(bits));
			return copyout(bits, uptr, (len < sizeof(bits)) ? len : sizeof(bits));
		}
		if (nr >= 0x40 && nr < 0x80) { /* EVIOCGABS(abs) */
			memset(&abs, 0, sizeof(abs));
			abs.minimum = 0;
			abs.maximum = (nr == 0x40) ? 1279 : 799;
			return copyout(&abs, uptr, sizeof(abs));
		}
		if (nr == 0x90) { /* EVIOCGRAB */
			int error;
			error = copyin(uptr, &grab, sizeof(grab));
			return error ? error : 0;
		}
		return ENOTTY;
	}
}
