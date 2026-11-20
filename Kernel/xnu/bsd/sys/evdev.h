/*
 * evdev.h: Linux-compatible evdev ABI exposed by /dev/input/eventN.
 *
 * The ioctl numbers are encoded with the host (XNU) _IOC macros on purpose:
 * libevdev's config.h maps _IOC_READ/WRITE onto IOC_OUT/IOC_IN, so guest and
 * kernel compute identical values.  Struct layouts match linux/input.h on
 * 64-bit (struct timeval is 16 bytes here).
 */
#ifndef _SYS_EVDEV_H_
#define _SYS_EVDEV_H_

#include <sys/ioccom.h>
#include <sys/time.h>
#include <sys/types.h>

struct evdev_event {
	struct timeval time;
	uint16_t type;
	uint16_t code;
	int32_t value;
};

struct evdev_id {
	uint16_t bustype;
	uint16_t vendor;
	uint16_t product;
	uint16_t version;
};

struct evdev_absinfo {
	int32_t value;
	int32_t minimum;
	int32_t maximum;
	int32_t fuzz;
	int32_t flat;
	int32_t resolution;
};

/* Event types (linux/input-event-codes.h) */
#define EVDEV_EV_SYN      0x00
#define EVDEV_EV_KEY      0x01
#define EVDEV_EV_REL      0x02
#define EVDEV_EV_ABS      0x03
#define EVDEV_EV_REP      0x14

/* Key/button codes */
#define EVDEV_KEY_SPACE   0x2e
#define EVDEV_KEY_A       0x1e
#define EVDEV_KEY_Z       0x2c
#define EVDEV_KEY_ENTER   0x1c
#define EVDEV_KEY_ESC     0x01
#define EVDEV_BTN_LEFT    0x110
#define EVDEV_BTN_RIGHT   0x111
#define EVDEV_BTN_MIDDLE  0x112

/* Relative axes */
#define EVDEV_REL_X       0x00
#define EVDEV_REL_Y       0x01

/* Device properties */
#define EVDEV_INPUT_PROP_POINTER 0x00

#define EVDEV_EVIOCGVERSION   _IOR('E', 0x01, int)
#define EVDEV_EVIOCGID        _IOR('E', 0x02, struct evdev_id)
#define EVDEV_EVIOCGNAME(n)   _IOC(IOC_OUT, 'E', 0x06, (n))
#define EVDEV_EVIOCGPHYS(n)   _IOC(IOC_OUT, 'E', 0x07, (n))
#define EVDEV_EVIOCGUNIQ(n)   _IOC(IOC_OUT, 'E', 0x08, (n))
#define EVDEV_EVIOCGPROP(n)   _IOC(IOC_OUT, 'E', 0x09, (n))
#define EVDEV_EVIOCGBIT(ev,n) _IOC(IOC_OUT, 'E', 0x20 + (ev), (n))
#define EVDEV_EVIOCGABS(abs)  _IOR('E', 0x40 + (abs), struct evdev_absinfo)
#define EVDEV_EVIOCGRAB       _IOW('E', 0x90, int)

#define EVDEV_EVENT_VERSION   0x010001
#define EVDEV_BUS_VIRTUAL     0x06

#ifdef KERNEL
/* Feed one event to /dev/input/event{0,1}; used by the PS/2 poller. */
void evdev_inject(int node, uint16_t type, uint16_t code, int32_t value);
#endif

#endif /* !_SYS_EVDEV_H_ */
