/*
 * evdev.c: minimal Linux-compatible /dev/input/eventN driver.
 *
 * Provides the two virtual input devices that the libudev stub in the guest
 * advertises (event0 = keyboard, event1 = mouse).  This is an honest, real
 * evdev implementation of everything libinput needs in order to *enumerate*
 * a device: identity, name, capabilities and property bits.  No synthetic
 * input events are generated -- read() returns EAGAIN until a real input
 * source is plumbed in (QEMU input / PS/2), and select() reports "not
 * ready".  That keeps the "no /dev/input/event*" gap closed without faking
 * device activity.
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
#include <sys/evdev.h>
#include <miscfs/devfs/devfs.h>

int evdev_major = -1;
static void *evdev_nodes[2];

#define EVDEV_KEYBOARD 0
#define EVDEV_MOUSE    1

static int evdev_open(dev_t dev, int flags, int devtype, struct proc *p);
static int evdev_close(dev_t dev, int flags, int devtype, struct proc *p);
static int evdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int flag, struct proc *p);
static int evdev_read(dev_t dev, struct uio *uio, int ioflag);
static int evdev_select(dev_t dev, int which, void *wql, struct proc *p);

static struct cdevsw evdev_cdevsw = {
	.d_open       = evdev_open,
	.d_close      = evdev_close,
	.d_read       = evdev_read,
	.d_write      = eno_rdwrt,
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
	static const char *names[2] = { "input/event0", "input/event1" };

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

/* No events have been queued: poll times out, read() would block. */
static int
evdev_select(__unused dev_t dev, __unused int which,
             __unused void *wql, __unused struct proc *p)
{
	return 0;
}

static int
evdev_read(__unused dev_t dev, __unused struct uio *uio, __unused int ioflag)
{
	return EAGAIN;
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
			for (unsigned k = EVDEV_KEY_A; k <= EVDEV_KEY_Z; k++)
				evdev_setbit(bits, sizeof(bits), k);
			evdev_setbit(bits, sizeof(bits), EVDEV_KEY_SPACE);
			evdev_setbit(bits, sizeof(bits), EVDEV_KEY_ENTER);
			evdev_setbit(bits, sizeof(bits), EVDEV_KEY_ESC);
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
