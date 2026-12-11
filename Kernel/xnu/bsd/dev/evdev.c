/*
 * evdev.c: minimal Linux-compatible /dev/input/eventN driver.
 *
 * Provides the two virtual input devices that the libudev stub in the guest
 * advertises (event0 = keyboard, event1 = mouse).  This implements the evdev
 * ABI that libinput needs: identity, capabilities, an event ring with
 * select()/poll() readiness, blocking and non-blocking read(), EVIOCGRAB,
 * autorepeat parameters and SYN_DROPPED on overflow.  Events arrive from the
 * polled i8042/PS-2 driver (ps2.c) or, for tests, from a guest writing
 * struct evdev_event records to the node.  With an empty queue read() returns
 * EAGAIN in non-blocking mode and select() reports "not ready" -- no fake
 * device activity.
 *
 * Fidelity: Linux linux/input.h ABI and drivers/input/evdev.c semantics.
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
#include <sys/signal.h>
#include <sys/vnode.h>
#include <kern/locks.h>
#include <sys/evdev.h>
#include <miscfs/devfs/devfs.h>

int evdev_major = -1;
static void *evdev_nodes[2];

#define EVDEV_KEYBOARD 0
#define EVDEV_MOUSE    1
#define EVDEV_NODES    2
#define EVDEV_QUEUE_SZ 128

/*
 * One event ring per node.  A zeroed selinfo is fine: selrecord() lazily
 * initialises its waitq (sys_generic.c:2190).  The spinlock protects the ring
 * indices/count; blocking readers sleep on &q->count with tsleep().
 */
struct evdev_queue {
	struct evdev_event events[EVDEV_QUEUE_SZ];
	u_int head, tail, count;
	struct selinfo sel;
	lck_spin_t lock;
	int readers;
	int grabbed;
	int rep[2];
};
static struct evdev_queue evdev_queues[EVDEV_NODES];
static lck_grp_t *evdev_lck_grp;
static lck_attr_t *evdev_lck_attr;

/* Absolute axis ranges are device-reported (virtio input config space,
 * VIRTIO_INPUT_CFG_ABS_INFO); producers publish them here so
 * EVIOCGBIT(EV_ABS)/EVIOCGABS describe the real range to libinput. */
#define EVDEV_ABS_AXES 2
static int32_t evdev_abs_min[EVDEV_NODES][EVDEV_ABS_AXES];
static int32_t evdev_abs_max[EVDEV_NODES][EVDEV_ABS_AXES];
static int evdev_abs_valid[EVDEV_NODES][EVDEV_ABS_AXES];

static int evdev_open(dev_t dev, int flags, int devtype, struct proc *p);
static int evdev_close(dev_t dev, int flags, int devtype, struct proc *p);
void ps2_init(void);
void ps2_poll(void);
void virtio_input_init(void);
void virtio_input_poll(void);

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

void
evdev_set_absinfo(int node, uint16_t code, int32_t min, int32_t max)
{
	if (node < 0 || node >= EVDEV_NODES || code >= EVDEV_ABS_AXES)
		return;
	if (max <= min)
		return;
	evdev_abs_min[node][code] = min;
	evdev_abs_max[node][code] = max;
	evdev_abs_valid[node][code] = 1;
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
	for (int i = 0; i < EVDEV_NODES; i++) {
		lck_spin_init(&evdev_queues[i].lock, evdev_lck_grp, evdev_lck_attr);
		evdev_queues[i].rep[0] = EVDEV_REP_PERIOD_DEFAULT;
		evdev_queues[i].rep[1] = EVDEV_REP_COUNT_DEFAULT;
	}

	evdev_major = cdevsw_add(-1, &evdev_cdevsw);
	if (evdev_major < 0) {
		ravyn_klog(KLOG_ERROR, "evdev: cdevsw_add() failed");
		return evdev_major;
	}
	/*
	 * libinput watches these nodes with poll()/epoll -> kqueue.  Without
	 * CDEVSW_SELECT_KQUEUE, spec_kqfilter()/filt_specattach() rejects the
	 * EVFILT_READ attach unless NOTE_LOWAT=1 is set, so the compositor's
	 * readiness wait never fires even though evdev_inject() calls
	 * selwakeup().  Apple: xnu bsd/kern/bsd_stubs.c cdevsw_setkqueueok.
	 */
	if (cdevsw_setkqueueok(evdev_major, &evdev_cdevsw, 0) != 0)
		ravyn_klog(KLOG_ERROR, "evdev: cdevsw_setkqueueok() failed");

	for (int i = 0; i < EVDEV_NODES; i++) {
		evdev_nodes[i] = devfs_make_node(makedev(evdev_major, i),
		    DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "%s", names[i]);
		if (evdev_nodes[i] == NULL)
			ravyn_klog(KLOG_ERROR, "evdev: devfs_make_node(/dev/%s) failed",
			    names[i]);
	}

	ravyn_klog(KLOG_INFO, "evdev: /dev/input/event0-1 registered (major %d)",
	    evdev_major);
	ps2_init();
	virtio_input_init();
	return 0;
}

static int
evdev_open(dev_t dev, __unused int flags,
           __unused int devtype, __unused struct proc *p)
{
	int minor_no = minor(dev);
	struct evdev_queue *q;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return ENXIO;
	q = &evdev_queues[minor_no];
	lck_spin_lock(&q->lock);
	if (q->grabbed) {
		lck_spin_unlock(&q->lock);
		return EBUSY;
	}
	q->readers++;
	lck_spin_unlock(&q->lock);
	return 0;
}

static int
evdev_close(dev_t dev, __unused int flags,
            __unused int devtype, __unused struct proc *p)
{
	int minor_no = minor(dev);
	struct evdev_queue *q;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return ENXIO;
	q = &evdev_queues[minor_no];
	lck_spin_lock(&q->lock);
	if (q->readers > 0)
		q->readers--;
	lck_spin_unlock(&q->lock);
	return 0;
}

/*
 * evdev_inject - append one event to a node's ring and wake select()ers and
 * blocking readers.  Called by the polled PS/2 driver and by the test hook.
 *
 * On overflow we follow Linux drivers/input/evdev.c: discard the queued
 * events and deliver a single EV_SYN/SYN_DROPPED record so clients can
 * resynchronise instead of silently seeing a truncated frame.
 */
void
evdev_inject(int node, uint16_t type, uint16_t code, int32_t value)
{
	struct evdev_queue *q;
	struct evdev_event *ev;

	if (node < 0 || node >= EVDEV_NODES)
		return;
	q = &evdev_queues[node];
	lck_spin_lock(&q->lock);
	if (q->count == EVDEV_QUEUE_SZ) {
		q->head = q->tail = q->count = 0;
		ev = &q->events[q->tail];
		microuptime(&ev->time);
		ev->type = EVDEV_EV_SYN;
		ev->code = EVDEV_SYN_DROPPED;
		ev->value = 0;
		q->tail = (q->tail + 1) % EVDEV_QUEUE_SZ;
		q->count++;
	} else {
		ev = &q->events[q->tail];
		microuptime(&ev->time);
		ev->type = type;
		ev->code = code;
		ev->value = value;
		q->tail = (q->tail + 1) % EVDEV_QUEUE_SZ;
		q->count++;
	}
	lck_spin_unlock(&q->lock);
	selwakeup(&q->sel);
	wakeup(&q->count);
}

/* Convenience: a SYN_REPORT closes a frame (key up/down, motion packet). */
void
evdev_inject_syn(int node)
{
	evdev_inject(node, EVDEV_EV_SYN, EVDEV_SYN_REPORT, 0);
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
	virtio_input_poll();	/* arm64 producer: drain virtio queues */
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
	int error = 0, got_any = 0;

	if (minor_no < 0 || minor_no >= EVDEV_NODES)
		return ENXIO;
	q = &evdev_queues[minor_no];

	for (;;) {
		ps2_poll();		/* readers also drain the i8042 */
		virtio_input_poll();	/* and any virtio-pci queues */
		while (uio_resid(uio) >= (int)sizeof(ev)) {
			int have;
			lck_spin_lock(&q->lock);
			have = (q->count > 0);
			if (have) {
				ev = q->events[q->head];
				q->head = (q->head + 1) % EVDEV_QUEUE_SZ;
				q->count--;
			}
			lck_spin_unlock(&q->lock);
			if (!have)
				break;
			if ((error = uiomove(&ev, sizeof(ev), uio)) != 0)
				return error;
			got_any = 1;
		}
		if (uio_resid(uio) < (int)sizeof(ev))
			return 0;			/* caller's buffer filled */
		/* XNU's VNOP_READ passes IO_NDELAY (vfs_vnops.c:1017), not
		 * O_NONBLOCK, in the cdevsw d_read ioflag. */
		if (ioflag & (IO_NDELAY | O_NONBLOCK))
			return got_any ? 0 : EAGAIN;

		/* Block until an event arrives.  A 1s timeout makes a missed
		 * wakeup self-healing; PCATCH lets signals interrupt. */
		error = tsleep(&q->count, PZERO | PCATCH, "evdevrd", hz);
		if (error == EWOULDBLOCK)
			continue;
		if (error)
			return error;
	}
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

/*
 * evdev_ioctl - handle the Linux evdev ioctls libevdev/libinput issue.
 *
 * Apple: bsd/kern/sys_generic.c ioctl() allocates a kernel buffer
 * (stkbuf/kalloc), copies any IOC_IN data into it, passes that KERNEL pointer
 * as `data` to VNOP_IOCTL -> d_ioctl, then copies IOC_OUT data back to the
 * user after the driver returns.  A d_ioctl therefore writes its results
 * directly into `data`; using copyout() on it is wrong and fails with EFAULT.
 * Match that convention here (the same one bsd/dev/fbdev.c fbdev_ioctl uses).
 */
static int
evdev_ioctl(dev_t dev, u_long cmd, caddr_t data,
            __unused int flag, __unused struct proc *p)
{
	int minor_no = minor(dev);
	int nr = (int)(cmd & 0xff);
	size_t len = IOCPARM_LEN(cmd);
	struct evdev_queue *q = &evdev_queues[(minor_no >= 0 && minor_no < EVDEV_NODES) ? minor_no : 0];
	struct evdev_id id;
	struct evdev_absinfo abs;
	uint8_t bits[128];
	const char *str;
	size_t n;

	if (IOCGROUP(cmd) != 'E')
		return ENOTTY;

	/* Capability queries must see the producers' advertised axes: the
	 * virtio probe is lazy (first use) and runs here, before libinput
	 * caches EVIOCGBIT/EVIOCGABS for the device. */
	virtio_input_poll();

	/* Bound every write to the ioctl's declared parameter size. */
#define EVDEV_COPY_OUT(src, sz) do { \
	n = (len < (sz)) ? len : (sz); \
	memcpy((data), (src), n); \
} while (0)

	switch (nr) {
	case 0x01: /* EVIOCGVERSION */
		{
			int version = EVDEV_EVENT_VERSION;
			EVDEV_COPY_OUT(&version, sizeof(version));
		}
		return 0;

	case 0x02: /* EVIOCGID */
		memset(&id, 0, sizeof(id));
		id.bustype = EVDEV_BUS_VIRTUAL;
		id.vendor = 0x1;
		id.product = (uint16_t)(minor_no + 1);
		id.version = 1;
		EVDEV_COPY_OUT(&id, sizeof(id));
		return 0;

	case 0x03: /* EVIOCGREP / EVIOCSREP */
		if ((cmd & IOC_IN) == 0) {
			int rep[2] = { q->rep[0], q->rep[1] };
			EVDEV_COPY_OUT(rep, sizeof(rep));
			return 0;
		}
		{
			int rep[2] = { 0, 0 };
			if (len >= sizeof(rep))
				memcpy(rep, data, sizeof(rep));
			q->rep[0] = rep[0];
			q->rep[1] = rep[1];
		}
		return 0;

	case 0x04: /* EVIOCGKEYCODE / EVIOCSKEYCODE */
		memset(bits, 0, sizeof(bits));
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x06: /* EVIOCGNAME(len) */
		str = (minor_no == EVDEV_KEYBOARD) ?
		    "ravynOS Virtual Keyboard" : "ravynOS Virtual Mouse";
		n = strlen(str) + 1;
		if (len < n)
			n = len;
		if (n > 0)
			memcpy(data, str, n);
		return 0;

	case 0x07: /* EVIOCGPHYS(len) */
		str = (minor_no == EVDEV_KEYBOARD) ?
		    "ravynos/input/event0" : "ravynos/input/event1";
		n = strlen(str) + 1;
		if (len < n)
			n = len;
		if (n > 0)
			memcpy(data, str, n);
		return 0;

	case 0x08: /* EVIOCGUNIQ(len) */
		if (len > 0)
			*(char *)data = '\0';
		return 0;

	case 0x09: /* EVIOCGPROP(len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_MOUSE)
			evdev_setbit(bits, sizeof(bits), EVDEV_INPUT_PROP_POINTER);
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x20 + EVDEV_EV_SYN: /* EVIOCGBIT(EV_SYN, len) */
		memset(bits, 0, sizeof(bits));
		evdev_setbit(bits, sizeof(bits), EVDEV_SYN_REPORT);
		evdev_setbit(bits, sizeof(bits), EVDEV_SYN_CONFIG);
		evdev_setbit(bits, sizeof(bits), EVDEV_SYN_MT_REPORT);
		evdev_setbit(bits, sizeof(bits), EVDEV_SYN_DROPPED);
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x20 + EVDEV_EV_KEY: /* EVIOCGBIT(EV_KEY, len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_KEYBOARD) {
			/* AT set-1 scancodes map 1:1 to Linux key codes; xkb needs
			 * the whole range or keys outside A-Z become NoSymbol. */
			for (unsigned k = 1; k <= EVDEV_KEY_MAX; k++)
				evdev_setbit(bits, sizeof(bits), k);
		} else {
			for (unsigned k = EVDEV_BTN_LEFT; k <= EVDEV_BTN_EXTRA; k++)
				evdev_setbit(bits, sizeof(bits), k);
		}
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x20 + EVDEV_EV_REL: /* EVIOCGBIT(EV_REL, len) */
		memset(bits, 0, sizeof(bits));
		if (minor_no == EVDEV_MOUSE) {
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_X);
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_Y);
			/* IntelliMouse wheel: libevdev advertises a scroll-capable
			 * pointer only when EVIOCGBIT(EV_REL) includes these bits.
			 * Kernel: bsd/dev/ps2.c injects REL_WHEEL from 4-byte
			 * packets; Linux input-event-codes.h (REL_WHEEL=0x08,
			 * REL_HWHEEL=0x06). */
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_WHEEL);
			evdev_setbit(bits, sizeof(bits), EVDEV_REL_HWHEEL);
		}
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x20 + EVDEV_EV_REP: /* EVIOCGBIT(EV_REP, len) */
		memset(bits, 0, sizeof(bits));
		evdev_setbit(bits, sizeof(bits), EVDEV_REP_PERIOD);
		evdev_setbit(bits, sizeof(bits), EVDEV_REP_COUNT);
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x20 + EVDEV_EV_ABS: /* EVIOCGBIT(EV_ABS, len) */
		memset(bits, 0, sizeof(bits));
		for (unsigned a = 0; a < EVDEV_ABS_AXES; a++)
			if (evdev_abs_valid[minor_no][a])
				evdev_setbit(bits, sizeof(bits), a);
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	case 0x18: /* EVIOCGKEY(len) */
	case 0x19: /* EVIOCGLED(len) */
	case 0x1a: /* EVIOCGSND(len) */
	case 0x1b: /* EVIOCGSW(len) */
	case 0x0a: /* EVIOCGMTSLOTS(len) */
		memset(bits, 0, sizeof(bits));
		EVDEV_COPY_OUT(bits, sizeof(bits));
		return 0;

	default:
		if (nr >= 0x20 && nr < 0x40) { /* other EVIOCGBIT(ev, len) */
			memset(bits, 0, sizeof(bits));
			EVDEV_COPY_OUT(bits, sizeof(bits));
			return 0;
		}
		if (nr >= 0x40 && nr < 0x80) { /* EVIOCGABS(abs) */
			int axis = nr - 0x40;
			memset(&abs, 0, sizeof(abs));
			abs.minimum = 0;
			abs.maximum = (axis == EVDEV_ABS_X) ? 1279 : 799;
			if (axis < EVDEV_ABS_AXES &&
			    evdev_abs_valid[minor_no][axis]) {
				abs.minimum = evdev_abs_min[minor_no][axis];
				abs.maximum = evdev_abs_max[minor_no][axis];
			}
			EVDEV_COPY_OUT(&abs, sizeof(abs));
			return 0;
		}
		if (nr == 0x90) { /* EVIOCGRAB */
			int grab = 0;
			if (len >= sizeof(grab))
				memcpy(&grab, data, sizeof(grab));
			q->grabbed = grab ? 1 : 0;
			return 0;
		}
		return ENOTTY;
	}
#undef EVDEV_COPY_OUT
}
