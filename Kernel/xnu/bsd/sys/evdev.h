/*
 * evdev.h: Linux-compatible evdev ABI exposed by /dev/input/eventN.
 *
 * Ground truth: Linux linux/input.h and linux/input-event-codes.h (the ABI
 * that libinput/libevdev consume).  The ioctl numbers are encoded with the
 * host (XNU) _IOC macros on purpose: libevdev's config.h maps _IOC_READ/
 * WRITE onto IOC_OUT/IOC_IN, so guest and kernel compute identical values.
 * struct input_event is 24 bytes on 64-bit (timeval is 16 bytes here).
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
#define EVDEV_EV_MSC      0x04
#define EVDEV_EV_SW       0x05
#define EVDEV_EV_LED      0x11
#define EVDEV_EV_SND      0x12
#define EVDEV_EV_REP      0x14
#define EVDEV_EV_FF       0x15

/* EV_SYN codes */
#define EVDEV_SYN_REPORT    0x00
#define EVDEV_SYN_CONFIG    0x01
#define EVDEV_SYN_MT_REPORT 0x02
#define EVDEV_SYN_DROPPED   0x03

/* Absolute axes (linux/input-event-codes.h) */
#define EVDEV_ABS_X 0x00
#define EVDEV_ABS_Y 0x01

/* Key/button codes (subset used by the AT set-1 -> evdev mapping).
 * AT set-1 make codes are numerically the Linux evdev key codes for the
 * standard layout, so ps2.c can inject them directly. */
#define EVDEV_KEY_ESC       0x01
#define EVDEV_KEY_1         0x02
#define EVDEV_KEY_2         0x03
#define EVDEV_KEY_3         0x04
#define EVDEV_KEY_4         0x05
#define EVDEV_KEY_5         0x06
#define EVDEV_KEY_6         0x07
#define EVDEV_KEY_7         0x08
#define EVDEV_KEY_8         0x09
#define EVDEV_KEY_9         0x0a
#define EVDEV_KEY_0         0x0b
#define EVDEV_KEY_MINUS     0x0c
#define EVDEV_KEY_EQUAL     0x0d
#define EVDEV_KEY_BACKSPACE 0x0e
#define EVDEV_KEY_TAB       0x0f
#define EVDEV_KEY_Q         0x10
#define EVDEV_KEY_W         0x11
#define EVDEV_KEY_E         0x12
#define EVDEV_KEY_R         0x13
#define EVDEV_KEY_T         0x14
#define EVDEV_KEY_Y         0x15
#define EVDEV_KEY_U         0x16
#define EVDEV_KEY_I         0x17
#define EVDEV_KEY_O         0x18
#define EVDEV_KEY_P         0x19
#define EVDEV_KEY_LEFTBRACE 0x1a
#define EVDEV_KEY_RIGHTBRACE 0x1b
#define EVDEV_KEY_ENTER     0x1c
#define EVDEV_KEY_LEFTCTRL  0x1d
#define EVDEV_KEY_SEMICOLON 0x27
#define EVDEV_KEY_APOSTROPHE 0x28
#define EVDEV_KEY_GRAVE     0x29
#define EVDEV_KEY_LEFTSHIFT 0x2a
#define EVDEV_KEY_BACKSLASH 0x2b
#define EVDEV_KEY_COMMA     0x33
#define EVDEV_KEY_DOT       0x34
#define EVDEV_KEY_SLASH     0x35
#define EVDEV_KEY_RIGHTSHIFT 0x36
#define EVDEV_KEY_KPASTERISK 0x37
#define EVDEV_KEY_LEFTALT   0x38
#define EVDEV_KEY_SPACE     0x39   /* Linux KEY_SPACE (KEY_C is 0x2e) */
#define EVDEV_KEY_CAPSLOCK  0x3a
#define EVDEV_KEY_F1        0x3b
#define EVDEV_KEY_NUMLOCK   0x45
#define EVDEV_KEY_SCROLLLOCK 0x46
#define EVDEV_KEY_KP_ENTER  0x9c
#define EVDEV_KEY_RIGHTCTRL 0x9d
#define EVDEV_KEY_KPSLASH   0xb5
#define EVDEV_KEY_RIGHTALT  0xb8
#define EVDEV_KEY_HOME      0xc7
#define EVDEV_KEY_UP        0xc8
#define EVDEV_KEY_PAGEUP    0xc9
#define EVDEV_KEY_LEFT      0xcb
#define EVDEV_KEY_RIGHT     0xcd
#define EVDEV_KEY_END       0xcf
#define EVDEV_KEY_DOWN      0xd0
#define EVDEV_KEY_PAGEDOWN  0xd1
#define EVDEV_KEY_INSERT    0xd2
#define EVDEV_KEY_DELETE    0xd3
#define EVDEV_KEY_A         0x1e
#define EVDEV_KEY_Z         0x2c
#define EVDEV_KEY_MAX       0x2ff

#define EVDEV_BTN_LEFT      0x110
#define EVDEV_BTN_RIGHT     0x111
#define EVDEV_BTN_MIDDLE    0x112
#define EVDEV_BTN_SIDE      0x113
#define EVDEV_BTN_EXTRA     0x114

/* Relative axes */
#define EVDEV_REL_X         0x00
#define EVDEV_REL_Y         0x01
#define EVDEV_REL_Z         0x02
#define EVDEV_REL_RX        0x03
#define EVDEV_REL_RY        0x04
#define EVDEV_REL_RZ        0x05
#define EVDEV_REL_HWHEEL    0x06
#define EVDEV_REL_DIAL      0x07
#define EVDEV_REL_WHEEL     0x08

/* Repeat parameters (struct input_absinfo-like two-int pair for EVIOCSREP) */
#define EVDEV_REP_PERIOD    0x14
#define EVDEV_REP_COUNT     0x15
#define EVDEV_REP_PERIOD_DEFAULT 250
#define EVDEV_REP_COUNT_DEFAULT  33

/* Device properties */
#define EVDEV_INPUT_PROP_POINTER 0x00

#define EVDEV_EVIOCGVERSION   _IOR('E', 0x01, int)
#define EVDEV_EVIOCGID        _IOR('E', 0x02, struct evdev_id)
#define EVDEV_EVIOCGREP       _IOR('E', 0x03, int[2])
#define EVDEV_EVIOCSREP       _IOW('E', 0x03, int[2])
#define EVDEV_EVIOCGKEYCODE   _IOWR('E', 0x04, int[2])
#define EVDEV_EVIOCSKEYCODE   _IOWR('E', 0x04, int[2])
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
/* Signal end-of-packet framing from the poller. */
void evdev_inject_syn(int node);
/* Publish a device-reported absolute axis range (virtio input config). */
void evdev_set_absinfo(int node, uint16_t code, int32_t min, int32_t max);
#endif

#endif /* !_SYS_EVDEV_H_ */
