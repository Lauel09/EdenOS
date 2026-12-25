/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenVirtIOHID: virtio-pci input -> IOHIDFamily (IOHIKeyboard/IOHIPointing).
 *
 * Apple's input path is a HID device driver publishing an IOHIDevice nub;
 * IOHIDSystem matches it and routes events to its user clients (WindowServer).
 * The /dev/input evdev producer in bsd/dev/virtioinput.c is the diagnostic
 * path and must not drive the same virtio queue: boot an image that does not
 * consume evdev when this kext is staged.
 *
 * Transport: virtio 1.0 modern PCI (spec s4.1.4), event queue 0, polled from
 * an IOTimerEventSource. Discovery is PCI matching (IOPCIFamily already
 * enumerated the ECAM ranges from the device tree); BARs come from the
 * vendor capability list at run time. No machine address is compiled in.
 *
 * Eden-original; virtio constants from the virtio 1.0 specification. The US
 * keymap blob is Apple's (APSL-2.0, see ApplePS2KeyboardMap.h) and the
 * evdev->kVK projection is the same table as
 * CoreServices/WindowServer/WSInput.h (Eden, Apple HIToolbox/Events.h values).
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/graphics/IOGraphicsTypes.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/hidsystem/IOHIKeyboard.h>
#include <IOKit/hidsystem/IOHIPointing.h>
#include <IOKit/hidsystem/IOHIDTypes.h>
#include <libkern/OSAtomic.h>
#include <pexpert/pexpert.h>
#include <kern/clock.h>

#include "ApplePS2KeyboardMap.h"
#include "EdenVirtIOHIDScroll.h"

#if RAVYN_W2_MODERN_HID
/* CANON Phase 4A: modern IOHIDEventService nubs alongside the legacy
 * IOHIKeyboard/IOHIPointing shims below. arm64-only for now: the modern
 * stack is built into IOHIDFamily.kext on arm64 (see its Makefile W2
 * block); x86_64 keeps the legacy-only build until that lands there. */
#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#endif

#define VIRTIO_IN_VENDOR        0x1af4
#define PCI_CFG_COMMAND         0x04
#define PCI_CFG_CAP_PTR         0x34
#define PCI_CMD_MEM_BM          0x0006  /* memory space + bus master */

#define PCI_CAP_ID_VNDR         0x09
#define VIRTIO_PCI_CAP_COMMON   1
#define VIRTIO_PCI_CAP_NOTIFY   2
#define VIRTIO_PCI_CAP_DEVICE   4

/* virtio_pci_common_cfg (spec 1.0 s4.1.4.1) */
#define VC_DEVICE_STATUS        0x14
#define VC_QUEUE_SELECT         0x16
#define VC_QUEUE_SIZE           0x18
#define VC_QUEUE_ENABLE         0x1c
#define VC_QUEUE_DESC           0x20
#define VC_QUEUE_AVAIL          0x28
#define VC_QUEUE_USED           0x30

#define VIRTIO_STATUS_ACK       0x01
#define VIRTIO_STATUS_DRIVER    0x02
#define VIRTIO_STATUS_DRIVER_OK 0x04
#define VIRTIO_STATUS_FEATURES_OK 0x08
#define VIRTIO_STATUS_RESET     0x00
#define VIRTIO_F_VERSION_1      32

#define VRING_DESC_F_WRITE      0x2
#define VQ_MAX                  64
#define EVBUF_STRIDE            16      /* one virtio_input_event is 8 bytes */
#define POLL_INTERVAL_US        5000    /* 200 Hz shared poll across virtio-input */
#define EDEN_VIRTIO_HID_MAX_INSTANCES 16

struct vring_desc {
    UInt64 addr;
    UInt32 len;
    UInt16 flags;
    UInt16 next;
} __attribute__((packed));

struct vring_used_elem {
    UInt32 id;
    UInt32 len;
} __attribute__((packed));

/* Linux evdev event types (virtio input uses these; spec 5.8.6). */
#ifndef EV_SYN
#define EV_SYN  0
#endif
#define EV_KEY  1
#define EV_ABS  3
#ifndef EV_REL
#define EV_REL  2
#endif
#ifndef REL_X
#define REL_X   0
#endif
#ifndef REL_Y
#define REL_Y   1
#endif
#ifndef REL_HWHEEL
#define REL_HWHEEL 6
#endif
#ifndef REL_WHEEL
#define REL_WHEEL  8
#endif
#define ABS_X   0
#define ABS_Y   1
#define BTN_LEFT   0x110
#define BTN_RIGHT  0x111
#define BTN_MIDDLE 0x112

/* evdev keycode -> macOS virtual keycode (kVK_*, HIToolbox/Events.h).
 * Projection kept in sync with CoreServices/WindowServer/WSInput.h
 * (w2_evdev_to_kvk) and tools/tests/w2-keymap.h. */
static UInt16
evdev_to_kvk(UInt32 evdev)
{
    struct kvk_pair { UInt16 evdev, kvk; };
    static const struct kvk_pair map[] = {
        { 0x1e, 0x00 }, { 0x1f, 0x01 }, { 0x20, 0x02 }, { 0x21, 0x03 },
        { 0x23, 0x04 }, { 0x22, 0x05 }, { 0x2c, 0x06 }, { 0x2d, 0x07 },
        { 0x2e, 0x08 }, { 0x2f, 0x09 }, { 0x30, 0x0b }, { 0x10, 0x0c },
        { 0x11, 0x0d }, { 0x12, 0x0e }, { 0x13, 0x0f }, { 0x15, 0x10 },
        { 0x14, 0x11 }, { 0x18, 0x1f }, { 0x16, 0x20 }, { 0x17, 0x22 },
        { 0x19, 0x23 }, { 0x26, 0x25 }, { 0x24, 0x26 }, { 0x25, 0x28 },
        { 0x39, 0x31 }, { 0x0b, 0x1d }, { 0x02, 0x12 }, { 0x03, 0x13 },
        { 0x04, 0x14 }, { 0x05, 0x15 }, { 0x06, 0x17 }, { 0x07, 0x16 },
        { 0x08, 0x1a }, { 0x09, 0x1c }, { 0x0a, 0x19 }, { 0x1c, 0x24 },
        { 0x0f, 0x30 }, { 0x0e, 0x33 }, { 0x01, 0x35 }, { 0x2a, 0x38 },
        { 0x3a, 0x39 }, { 0x38, 0x3a }, { 0x1d, 0x3b }, { 0xc8, 0x7e },
        { 0xd0, 0x7d }, { 0xcb, 0x7b }, { 0xcd, 0x7c },
        { 0x5b, 0x37 }, { 0x5c, 0x36 },
        { 0x61, 0x3e }, { 0x9d, 0x3e }, { 0x64, 0x3d }, { 0xb8, 0x3d },
        { 0x9c, 0x4c }, { 0xb5, 0x4b }, { 0x37, 0x43 },
        { 0x47, 0x59 }, { 0x48, 0x5b }, { 0x49, 0x5c }, { 0x4a, 0x4e },
        { 0x4b, 0x56 }, { 0x4c, 0x57 }, { 0x4d, 0x58 }, { 0x4e, 0x45 },
        { 0x4f, 0x53 }, { 0x50, 0x54 }, { 0x51, 0x55 }, { 0x52, 0x52 },
        { 0x53, 0x41 }, { 0xc7, 0x73 }, { 0xcf, 0x77 }, { 0xc9, 0x74 },
        { 0xd1, 0x79 }, { 0xd2, 0x72 }, { 0xd3, 0x75 }, { 0x70, 0x6e },
        { 0x3b, 0x7a }, { 0x3c, 0x78 }, { 0x3d, 0x63 }, { 0x3e, 0x76 },
        { 0x3f, 0x60 }, { 0x40, 0x61 }, { 0x41, 0x62 }, { 0x42, 0x64 },
        { 0x43, 0x65 }, { 0x44, 0x6d }, { 0x57, 0x67 }, { 0x58, 0x6f },
        { 0x66, 0x73 }, { 0x67, 0x7e }, { 0x68, 0x74 }, { 0x69, 0x7b },
        { 0x6a, 0x7c }, { 0x6b, 0x77 }, { 0x6c, 0x7d }, { 0x6d, 0x79 },
        { 0x6e, 0x72 }, { 0x6f, 0x75 }, { 0x7d, 0x37 }, { 0x7e, 0x36 },
        { 0x36, 0x3c },
        { 0x0a, 0x00 }, /* placeholder keeper: 0x0a is unmapped, loop skips */
    };
    unsigned int i;

    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (map[i].evdev == evdev && evdev != 0x0a)
            return map[i].kvk;
    return 0xffff;
}

#if RAVYN_W2_MODERN_HID
/* evdev keycode -> USB HID Keyboard/Keypad usage (page 0x07). HID values
 * are the kHIDUsage_Keyboard* constants in IOHIDUsageTables.h; each evdev
 * code is the same physical key as the evdev->kVK table above (cross-checked
 * against it). Unmapped codes return 0xffff and are logged, never guessed. */
static UInt16
evdev_to_hidusage(UInt32 evdev)
{
    struct hid_pair { UInt16 evdev, usage; };
    static const struct hid_pair map[] = {
        { 0x1e, 0x04 }, { 0x30, 0x05 }, { 0x2e, 0x06 }, { 0x20, 0x07 },
        { 0x12, 0x08 }, { 0x21, 0x09 }, { 0x22, 0x0a }, { 0x23, 0x0b },
        { 0x17, 0x0c }, { 0x24, 0x0d }, { 0x25, 0x0e }, { 0x26, 0x0f },
        { 0x32, 0x10 }, { 0x31, 0x11 }, { 0x18, 0x12 }, { 0x19, 0x13 },
        { 0x10, 0x14 }, { 0x13, 0x15 }, { 0x1f, 0x16 }, { 0x14, 0x17 },
        { 0x16, 0x18 }, { 0x2f, 0x19 }, { 0x11, 0x1a }, { 0x2d, 0x1b },
        { 0x15, 0x1c }, { 0x2c, 0x1d }, { 0x02, 0x1e }, { 0x03, 0x1f },
        { 0x04, 0x20 }, { 0x05, 0x21 }, { 0x06, 0x22 }, { 0x07, 0x23 },
        { 0x08, 0x24 }, { 0x09, 0x25 }, { 0x0a, 0x26 }, { 0x0b, 0x27 },
        { 0x1c, 0x28 }, { 0x01, 0x29 }, { 0x0e, 0x2a }, { 0x0f, 0x2b },
        { 0x39, 0x2c }, { 0x0c, 0x2d }, { 0x0d, 0x2e }, { 0x1a, 0x2f },
        { 0x1b, 0x30 }, { 0x2b, 0x31 }, { 0x27, 0x33 }, { 0x28, 0x34 },
        { 0x29, 0x35 }, { 0x33, 0x36 }, { 0x34, 0x37 }, { 0x35, 0x38 },
        { 0x3a, 0x39 }, { 0x3b, 0x3a }, { 0x3c, 0x3b }, { 0x3d, 0x3c },
        { 0x3e, 0x3d }, { 0x3f, 0x3e }, { 0x40, 0x3f }, { 0x41, 0x40 },
        { 0x42, 0x41 }, { 0x43, 0x42 }, { 0x44, 0x43 }, { 0x57, 0x44 },
        { 0x58, 0x45 }, { 0x63, 0x46 }, { 0x46, 0x47 }, { 0x77, 0x48 },
        { 0x6e, 0x49 }, { 0x66, 0x4a }, { 0x68, 0x4b }, { 0x6f, 0x4c },
        { 0x6b, 0x4d }, { 0x6d, 0x4e }, { 0x6a, 0x4f }, { 0x69, 0x50 },
        { 0x6c, 0x51 }, { 0x67, 0x52 }, { 0x45, 0x53 },
        { 0x1d, 0xe0 }, { 0x2a, 0xe1 }, { 0x38, 0xe2 }, { 0x7d, 0xe3 },
        { 0x61, 0xe4 }, { 0x9d, 0xe4 }, { 0x36, 0xe5 }, { 0x64, 0xe6 },
        { 0xb8, 0xe6 }, { 0x7e, 0xe7 }, { 0x9c, 0xe7 },
    };
    unsigned int i;

    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (map[i].evdev == evdev)
            return map[i].usage;
    return 0xffff;
}

class RavynVirtIOKeyboardService : public IOHIDEventService
{
    OSDeclareDefaultStructors(RavynVirtIOKeyboardService);
public:
    virtual bool init(OSDictionary *dict = 0);
    void postEvdevKey(UInt32 evdev, bool down);
};

#define super IOHIDEventService
OSDefineMetaClassAndStructors(RavynVirtIOKeyboardService, IOHIDEventService);

bool RavynVirtIOKeyboardService::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    /* Primary pair (GD page, Keyboard usage) matches host macOS:
     * hidutil lists AppleHIDKeyboardEventDriverV2 as page 1 usage 6. */
    setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
    setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Keyboard, 32);
    setProperty(kIOHIDProductKey, "ravynOS VirtIO Keyboard");
    setProperty(kIOHIDManufacturerKey, "ravynOS");
    return true;
}

void
RavynVirtIOKeyboardService::postEvdevKey(UInt32 evdev, bool down)
{
    UInt16 usage = evdev_to_hidusage(evdev);
    AbsoluteTime now;

    if (usage == 0xffff) {
#ifdef EDEN_VIRTIO_HID_VERBOSE_KEYS
        IOLog("EdenVirtIOHID: no HID usage for evdev 0x%x\n", (unsigned)evdev);
#endif
        return;
    }
    clock_get_uptime((uint64_t *)&now);
    dispatchKeyboardEvent(now, kHIDPage_KeyboardOrKeypad, usage, down ? 1 : 0);
#ifdef EDEN_VIRTIO_HID_VERBOSE_KEYS
    IOLog("EdenVirtIOHID: modern key evdev=0x%x usage=0x%x page=0x07 %s\n",
        (unsigned)evdev, (unsigned)usage, down ? "down" : "up");
#endif
}

#undef super

class RavynVirtIOPointingService : public IOHIDEventService
{
    OSDeclareDefaultStructors(RavynVirtIOPointingService);
    SInt32 _x, _y;
    UInt32 _buttons;
    bool   _isRelative;
public:
    virtual bool init(OSDictionary *dict = 0);
    void setRelative(bool rel);
    void setAbsAxis(UInt32 axis, SInt32 value);
    void flushAbs(void);
    void postRel(SInt32 dx, SInt32 dy);
    void postScroll(SInt32 dy, SInt32 dx);
    void postButton(UInt32 evdev, bool down);
private:
    void postPointerEvent(void);
};

#define super IOHIDEventService
OSDefineMetaClassAndStructors(RavynVirtIOPointingService, IOHIDEventService);

bool RavynVirtIOPointingService::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    _x = 0;
    _y = 0;
    _buttons = 0;
    _isRelative = false;
    setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
    setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Mouse, 32);
    setProperty(kIOHIDProductKey, "ravynOS VirtIO Tablet");
    setProperty(kIOHIDManufacturerKey, "ravynOS");
    return true;
}

void
RavynVirtIOPointingService::setRelative(bool rel)
{
    _isRelative = rel;
    setProperty(kIOHIDProductKey, rel ? "ravynOS VirtIO Mouse" : "ravynOS VirtIO Tablet");
}

void
RavynVirtIOPointingService::postPointerEvent(void)
{
    IOGBounds bounds;
    AbsoluteTime now;

    bounds.minx = 0;
    bounds.maxx = 0x7fff;
    bounds.miny = 0;
    bounds.maxy = 0x7fff;
    clock_get_uptime((uint64_t *)&now);
    dispatchAbsolutePointerEvent(now, _x, _y, &bounds, _buttons, true,
        0, 0, 1, 0);
}

void
RavynVirtIOPointingService::setAbsAxis(UInt32 axis, SInt32 value)
{
    if (axis == ABS_X)
        _x = value;
    else if (axis == ABS_Y)
        _y = value;
}

void
RavynVirtIOPointingService::flushAbs(void)
{
    postPointerEvent();
}

void
RavynVirtIOPointingService::postRel(SInt32 dx, SInt32 dy)
{
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchRelativePointerEvent(now, dx, dy, _buttons);
}

void
RavynVirtIOPointingService::postScroll(SInt32 dy, SInt32 dx)
{
    AbsoluteTime now;

    if (dy == 0 && dx == 0)
        return;
    clock_get_uptime((uint64_t *)&now);
    dispatchScrollWheelEvent(now, (SInt32)eden_virtio_scroll_clamp_s16(dy),
        (SInt32)eden_virtio_scroll_hwheel_delta(dx), 0);
}

void
RavynVirtIOPointingService::postButton(UInt32 evdev, bool down)
{
    UInt32 bit;

    if (evdev == BTN_LEFT)
        bit = 1;
    else if (evdev == BTN_RIGHT)
        bit = 2;
    else if (evdev == BTN_MIDDLE)
        bit = 4;
    else
        return;
    if (down)
        _buttons |= bit;
    else
        _buttons &= ~bit;
    if (_isRelative)
        postRel(0, 0);
    else
        postPointerEvent();
}

#undef super
#endif /* RAVYN_W2_MODERN_HID */

/* ---- HID nubs --------------------------------------------------------- */

class RavynVirtIOKeyboard : public IOHIKeyboard
{
    OSDeclareDefaultStructors(RavynVirtIOKeyboard);
public:
    virtual const unsigned char *defaultKeymapOfLength(UInt32 *length);
    virtual UInt32 maxKeyCodes();
    virtual UInt32 deviceType();
    virtual UInt32 interfaceID();
    void postEvdevKey(UInt32 evdev, bool down);
};

#define super IOHIKeyboard
OSDefineMetaClassAndStructors(RavynVirtIOKeyboard, IOHIKeyboard);

const unsigned char *
RavynVirtIOKeyboard::defaultKeymapOfLength(UInt32 *length)
{
    *length = sizeof(applePS2USAKeyMap);
    return applePS2USAKeyMap;
}

UInt32 RavynVirtIOKeyboard::maxKeyCodes() { return NX_NUMKEYCODES; }

UInt32 RavynVirtIOKeyboard::deviceType()
{
    return NX_EVS_DEVICE_TYPE_KEYBOARD;
}

UInt32 RavynVirtIOKeyboard::interfaceID()
{
    return NX_EVS_DEVICE_INTERFACE_ADB;
}

void
RavynVirtIOKeyboard::postEvdevKey(UInt32 evdev, bool down)
{
    UInt16 kvk = evdev_to_kvk(evdev);
    AbsoluteTime now;

    if (kvk == 0xffff) {
#ifdef EDEN_VIRTIO_HID_VERBOSE_KEYS
        IOLog("EdenVirtIOHID: no kVK for evdev 0x%x\n", (unsigned)evdev);
#endif
        return;
    }
    clock_get_uptime((uint64_t *)&now);
    dispatchKeyboardEvent(kvk, down, *(AbsoluteTime *)&now);
#ifdef EDEN_VIRTIO_HID_VERBOSE_KEYS
    IOLog("EdenVirtIOHID: key evdev=0x%x kvk=0x%x %s\n",
        (unsigned)evdev, (unsigned)kvk, down ? "down" : "up");
#endif
}

#undef super

class RavynVirtIOPointing : public IOHIPointing
{
    OSDeclareDefaultStructors(RavynVirtIOPointing);
    IOGPoint _loc;
    UInt32   _buttons;
    bool     _isRelative;
public:
    virtual bool init(OSDictionary *dict = 0);
    virtual UInt32 deviceType();
    virtual UInt32 interfaceID();
    virtual IOFixed resolution();
    void setRelative(bool rel);
    void setAbsAxis(UInt32 axis, SInt32 value);
    void flushAbs(void);
    void postRel(SInt32 dx, SInt32 dy);
    void postScroll(SInt32 dy, SInt32 dx);
    void postButton(UInt32 evdev, bool down);
};

#define super IOHIPointing
OSDefineMetaClassAndStructors(RavynVirtIOPointing, IOHIPointing);

bool RavynVirtIOPointing::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    _loc.x = 0;
    _loc.y = 0;
    _buttons = 0;
    _isRelative = false;
    return true;
}

void RavynVirtIOPointing::setRelative(bool rel)
{
    _isRelative = rel;
}

UInt32 RavynVirtIOPointing::deviceType()
{
    return NX_EVS_DEVICE_TYPE_MOUSE;
}

UInt32 RavynVirtIOPointing::interfaceID()
{
    return NX_EVS_DEVICE_INTERFACE_ADB;
}

IOFixed RavynVirtIOPointing::resolution()
{
    return 300 << 16;   /* virtio tablet reports 0..32767 over the screen */
}

void
RavynVirtIOPointing::setAbsAxis(UInt32 axis, SInt32 value)
{
    if (axis == ABS_X)
        _loc.x = value;
    else if (axis == ABS_Y)
        _loc.y = value;
}

void
RavynVirtIOPointing::flushAbs(void)
{
    IOGBounds bounds;
    AbsoluteTime now;

    bounds.minx = 0;
    bounds.maxx = 0x7fff;
    bounds.miny = 0;
    bounds.maxy = 0x7fff;
    clock_get_uptime((uint64_t *)&now);
    /* pressure 0 keeps dispatchAbsolutePointerEvent from forcing the left
     * button down (it ORs EV_LB when pressure > pressureMin). */
    dispatchAbsolutePointerEvent(&_loc, &bounds, _buttons, true,
        0, 0, 1, 0, *(AbsoluteTime *)&now);
}

void
RavynVirtIOPointing::postRel(SInt32 dx, SInt32 dy)
{
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchRelativePointerEvent(dx, dy, _buttons, *(AbsoluteTime *)&now);
}

void
RavynVirtIOPointing::postScroll(SInt32 dy, SInt32 dx)
{
    AbsoluteTime now;

    if (dy == 0 && dx == 0)
        return;
    clock_get_uptime((uint64_t *)&now);
    dispatchScrollWheelEvent(eden_virtio_scroll_clamp_s16(dy),
        eden_virtio_scroll_hwheel_delta(dx), 0, *(AbsoluteTime *)&now);
}

void
RavynVirtIOPointing::postButton(UInt32 evdev, bool down)
{
    UInt32 bit;

    if (evdev == BTN_LEFT)
        bit = 1;
    else if (evdev == BTN_RIGHT)
        bit = 2;
    else if (evdev == BTN_MIDDLE)
        bit = 4;
    else
        return;
    if (down)
        _buttons |= bit;
    else
        _buttons &= ~bit;
    if (_isRelative)
        postRel(0, 0);
    else
        flushAbs();
}

#undef super

/* ---- transport -------------------------------------------------------- */

class EdenVirtIOHID : public IOService
{
    OSDeclareDefaultStructors(EdenVirtIOHID);
private:
    IOPCIDevice            *fProvider;
    IOMemoryMap            *fCommonMap;
    IOMemoryMap            *fNotifyMap;
    IOMemoryMap            *fDeviceMap;
    volatile UInt8         *fCommon;
    volatile UInt8         *fNotify;
    volatile UInt8         *fDevice;
    UInt32                  fNotifyMult;
    UInt16                  fQNum;
    UInt16                  fLastUsed;
    UInt16                  fAvailIdx;
    IOBufferMemoryDescriptor *fRingMem;
    IOBufferMemoryDescriptor *fEvMem;
    UInt8                  *fRing;
    UInt8                  *fEv;
    IOLock                 *fLock;
    RavynVirtIOKeyboard    *fKeyboard;
    RavynVirtIOPointing    *fPointing;
#if RAVYN_W2_MODERN_HID
    RavynVirtIOKeyboardService *fKeyboardService;
    RavynVirtIOPointingService *fPointingService;
#endif
    bool                    fIsTablet;
    bool                    fIsMouse;
    bool                    fIsPointer;
    SInt32                  fPendingRelX;
    SInt32                  fPendingRelY;
    eden_virtio_scroll_state_t fScroll;
    bool                    fAbsDirty;
    bool                    fRelDirty;
    bool                    fStarted;
    bool                    fNeedsReactivate;

    bool mapCaps(IOPCIDevice *pci);
    IOMemoryMap *mapBar(IOPCIDevice *pci, UInt8 bar);
    bool inputHasAbs(void);
    bool inputHasRel(void);
    bool setupQueue(void);
    bool reactivateQueue(void);
    void poll(void);
    static bool registerForSharedPoll(EdenVirtIOHID *inst);
    static void unregisterFromSharedPoll(EdenVirtIOHID *inst);
    static void sharedTimerFired(OSObject *owner, IOTimerEventSource *sender);
public:
    virtual bool init(OSDictionary *dict = 0) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
};

#define super IOService
OSDefineMetaClassAndStructors(EdenVirtIOHID, IOService);

bool EdenVirtIOHID::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    fProvider = 0;
    fCommonMap = fNotifyMap = fDeviceMap = 0;
    fCommon = fNotify = fDevice = 0;
    fNotifyMult = 0;
    fQNum = 0;
    fLastUsed = fAvailIdx = 0;
    fRingMem = fEvMem = 0;
    fRing = fEv = 0;
    fLock = 0;
    fKeyboard = 0;
    fPointing = 0;
#if RAVYN_W2_MODERN_HID
    fKeyboardService = 0;
    fPointingService = 0;
#endif
    fIsTablet = false;
    fIsMouse = false;
    fIsPointer = false;
    fPendingRelX = 0;
    fPendingRelY = 0;
    eden_virtio_scroll_init(&fScroll);
    fAbsDirty = false;
    fRelDirty = false;
    fStarted = false;
    fNeedsReactivate = false;
    return true;
}

/* Map one PCI memory BAR.  Prefer the provider's published resource; when
 * the platform provider assigned no resource for it (arm64 ECAM providers
 * leave firmware BARs unpublished), map the firmware address directly, the
 * way bsd/dev/virtioinput.c's map_bar() does. */
IOMemoryMap *
EdenVirtIOHID::mapBar(IOPCIDevice *pci, UInt8 bar)
{
    UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + bar * 4);
    IOMemoryMap *map = pci->mapDeviceMemoryWithRegister(reg, 0);
    IODeviceMemory *mem;
    UInt32 lo, hi = 0, loMask, hiMask = 0;
    UInt64 addr, mask;

    if (map)
        return map;
    lo = pci->configRead32(reg);
    if (lo & 1)
        return 0;
    if (((lo >> 1) & 3) == 2) {
        hi = pci->configRead32(reg + 4);
        pci->configWrite32(reg, 0xffffffff);
        pci->configWrite32(reg + 4, 0xffffffff);
        loMask = pci->configRead32(reg);
        hiMask = pci->configRead32(reg + 4);
        pci->configWrite32(reg, lo);
        pci->configWrite32(reg + 4, hi);
        addr = ((UInt64)hi << 32) | (lo & ~0xfULL);
        mask = ((UInt64)hiMask << 32) | (loMask & ~0xfULL);
    } else {
        pci->configWrite32(reg, 0xffffffff);
        loMask = pci->configRead32(reg);
        pci->configWrite32(reg, lo);
        addr = lo & ~0xfULL;
        mask = loMask & ~0xfULL;
    }
    if (addr == 0 || mask == 0) {
        IOLog("EdenVirtIOHID: BAR%u unusable addr=0x%llx mask=0x%llx\n",
            (unsigned)bar, (unsigned long long)addr,
            (unsigned long long)mask);
        return 0;
    }
    mem = IODeviceMemory::withRange((IOPhysicalAddress)addr,
        (IOPhysicalLength)(~mask + 1));
    if (!mem)
        return 0;
    map = mem->map();
    mem->release();
    if (map)
        IOLog("EdenVirtIOHID: BAR%u mapped directly at 0x%llx\n",
            (unsigned)bar, (unsigned long long)addr);
    return map;
}

/* Walk the vendor capability list; map the BAR for `want` and return the
 * virtual address of base+offset. */
bool
EdenVirtIOHID::mapCaps(IOPCIDevice *pci)
{
    UInt8 cap = pci->configRead8(PCI_CFG_CAP_PTR);
    int guard = 0;

    while (cap && guard++ < 32) {
        UInt8 next = pci->configRead8((UInt8)(cap + 1));
        UInt8 id = pci->configRead8((UInt8)(cap + 3));

        if (pci->configRead8(cap) == PCI_CAP_ID_VNDR &&
            (id == VIRTIO_PCI_CAP_COMMON || id == VIRTIO_PCI_CAP_NOTIFY ||
             id == VIRTIO_PCI_CAP_DEVICE)) {
            UInt8 bar = pci->configRead8((UInt8)(cap + 4));
            UInt32 off = pci->configRead32((UInt8)(cap + 8));
            UInt32 mult = (id == VIRTIO_PCI_CAP_NOTIFY) ?
                pci->configRead32((UInt8)(cap + 16)) : 0;
            IOMemoryMap *map;

            if (bar >= 6)
                return false;
            map = mapBar(pci, bar);
            if (!map) {
                IOLog("EdenVirtIOHID: BAR%u map failed\n", bar);
                return false;
            }
            if (id == VIRTIO_PCI_CAP_COMMON) {
                fCommonMap = map;
                fCommon = (volatile UInt8 *)map->getVirtualAddress() + off;
            } else if (id == VIRTIO_PCI_CAP_NOTIFY) {
                fNotifyMap = map;
                fNotify = (volatile UInt8 *)map->getVirtualAddress() + off;
                fNotifyMult = mult;
            } else {
                fDeviceMap = map;
                fDevice = (volatile UInt8 *)map->getVirtualAddress() + off;
            }
        }
        cap = next;
    }
    return fCommon && fNotify;
}

/* virtio-input config space (spec 5.8.4): select/subsel/size/reserved,
 * then a 128-byte union.  There is no PCI device-id difference between the
 * QEMU keyboard and tablet (both 1af4:1052), so the EV_ABS capability is the
 * device-independent way to tell them apart. */
bool
EdenVirtIOHID::inputHasAbs(void)
{
    if (!fDevice)
        return false;
    fDevice[0] = 0x11;      /* VIRTIO_INPUT_CFG_EV_BITS */
    fDevice[1] = EV_ABS;
    OSSynchronizeIO();
    if (fDevice[2] == 0)
        return false;
    OSSynchronizeIO();
    /* ABS_X is bit 0 of the first bitmap byte. */
    return (fDevice[8] & 0x01) != 0;
}

bool
EdenVirtIOHID::inputHasRel(void)
{
    if (!fDevice)
        return false;
    fDevice[0] = 0x11;      /* VIRTIO_INPUT_CFG_EV_BITS */
    fDevice[1] = EV_REL;
    OSSynchronizeIO();
    if (fDevice[2] == 0)
        return false;
    OSSynchronizeIO();
    /* REL_X is bit 0 of the first bitmap byte. */
    return (fDevice[8] & 0x01) != 0;
}

bool
EdenVirtIOHID::setupQueue(void)
{
    UInt16 qsize, i;
    UInt64 ringPhys, evPhys;
    UInt8 *descVirt;
    UInt8 *availVirt;
    UInt8 *usedVirt;
    struct vring_desc *desc;
    UInt16 *availRing;

    /* Device init (spec 2.1.2). */
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    for (i = 0; i < 10000; i++)
        if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_ACK) == 0)
            break;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    /* Modern transport: VIRTIO_F_VERSION_1 only. */
    *(volatile UInt32 *)(fCommon + 0x08) = 0;   /* driver feature select lo */
    *(volatile UInt32 *)(fCommon + 0x0c) = 0;
    *(volatile UInt32 *)(fCommon + 0x08) = 1;   /* select hi */
    *(volatile UInt32 *)(fCommon + 0x0c) = 1u << (VIRTIO_F_VERSION_1 - 32);
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK;
    if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_FEATURES_OK) == 0) {
        IOLog("EdenVirtIOHID: FEATURES_OK rejected\n");
        return false;
    }

    *(volatile UInt16 *)(fCommon + VC_QUEUE_SELECT) = 0;
    qsize = *(volatile UInt16 *)(fCommon + VC_QUEUE_SIZE);
    if (qsize == 0 || qsize > VQ_MAX) {
        IOLog("EdenVirtIOHID: unsupported queue size %u\n", qsize);
        return false;
    }
    fQNum = qsize;

    fRingMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        4096, 0x00000000FFFFF000ULL);
    fEvMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        4096, 0x00000000FFFFF000ULL);
    if (!fRingMem || !fEvMem) {
        IOLog("EdenVirtIOHID: DMA alloc failed\n");
        return false;
    }
    fRing = (UInt8 *)fRingMem->getBytesNoCopy();
    fEv = (UInt8 *)fEvMem->getBytesNoCopy();
    bzero(fRing, 4096);
    bzero(fEv, 4096);
    ringPhys = fRingMem->getPhysicalAddress();
    evPhys = fEvMem->getPhysicalAddress();

    descVirt = fRing;
    availVirt = descVirt + (UInt32)qsize * sizeof(struct vring_desc);
    usedVirt = (UInt8 *)(((uintptr_t)(availVirt + 4 +
        (UInt32)qsize * 2 + 2) + 3) & ~(uintptr_t)3);
    desc = (struct vring_desc *)descVirt;
    availRing = (UInt16 *)(availVirt + 4);

    for (i = 0; i < qsize; i++) {
        desc[i].addr = evPhys + (UInt64)i * EVBUF_STRIDE;
        desc[i].len = 8;
        desc[i].flags = VRING_DESC_F_WRITE;
        desc[i].next = 0;
        availRing[i] = i;
    }
    *(volatile UInt16 *)(availVirt + 2) = qsize;
    fAvailIdx = qsize;
    fLastUsed = 0;

    *(volatile UInt64 *)(fCommon + VC_QUEUE_DESC) = ringPhys;
    *(volatile UInt64 *)(fCommon + VC_QUEUE_AVAIL) =
        ringPhys + (UInt32)(availVirt - fRing);
    *(volatile UInt64 *)(fCommon + VC_QUEUE_USED) =
        ringPhys + (UInt32)(usedVirt - fRing);
    *(volatile UInt8 *)(fCommon + VC_QUEUE_ENABLE) = 1;
    OSSynchronizeIO();

    *(volatile UInt16 *)fNotify = 0;    /* kick queue 0 (notify_mult*0) */
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    IOLog("EdenVirtIOHID: queue ready (size %u)\n", qsize);
    return true;
}

/* Re-run the VirtIO device-init handshake on an already-allocated queue so
 * DRIVER_OK is written after any peer virtio-mouse-pci device.  QEMU activates
 * each virtio-input handler at the head of its input list on DRIVER_OK, so
 * keeping the absolute tablet at the head ensures ABS and BTN events serialize
 * on one ring instead of splitting across tablet and mouse queues. */
bool
EdenVirtIOHID::reactivateQueue(void)
{
    UInt16 qsize, i;
    UInt64 ringPhys, evPhys;
    UInt8 *descVirt;
    UInt8 *availVirt;
    UInt8 *usedVirt;
    struct vring_desc *desc;
    UInt16 *availRing;

    if (!fCommon || !fNotify || !fRingMem || !fEvMem || !fRing || !fEv ||
        fQNum == 0)
        return false;

    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    OSSynchronizeIO();
    for (i = 0; i < 10000; i++)
        if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_ACK) == 0)
            break;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    *(volatile UInt32 *)(fCommon + 0x08) = 0;
    *(volatile UInt32 *)(fCommon + 0x0c) = 0;
    *(volatile UInt32 *)(fCommon + 0x08) = 1;
    *(volatile UInt32 *)(fCommon + 0x0c) = 1u << (VIRTIO_F_VERSION_1 - 32);

    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK;
    if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_FEATURES_OK) == 0) {
        IOLog("EdenVirtIOHID: reactivate FEATURES_OK rejected\n");
        return false;
    }

    *(volatile UInt16 *)(fCommon + VC_QUEUE_SELECT) = 0;
    qsize = *(volatile UInt16 *)(fCommon + VC_QUEUE_SIZE);
    if (qsize == 0 || qsize > fQNum) {
        IOLog("EdenVirtIOHID: reactivate unsupported queue size %u (max %u)\n",
            qsize, fQNum);
        return false;
    }
    fQNum = qsize;

    bzero(fRing, 4096);
    bzero(fEv, 4096);
    ringPhys = fRingMem->getPhysicalAddress();
    evPhys = fEvMem->getPhysicalAddress();

    descVirt = fRing;
    availVirt = descVirt + (UInt32)qsize * sizeof(struct vring_desc);
    usedVirt = (UInt8 *)(((uintptr_t)(availVirt + 4 +
        (UInt32)qsize * 2 + 2) + 3) & ~(uintptr_t)3);
    desc = (struct vring_desc *)descVirt;
    availRing = (UInt16 *)(availVirt + 4);

    for (i = 0; i < qsize; i++) {
        desc[i].addr = evPhys + (UInt64)i * EVBUF_STRIDE;
        desc[i].len = 8;
        desc[i].flags = VRING_DESC_F_WRITE;
        desc[i].next = 0;
        availRing[i] = i;
    }
    *(volatile UInt16 *)(availVirt + 2) = qsize;
    fAvailIdx = qsize;
    fLastUsed = 0;
    fAbsDirty = false;
    fRelDirty = false;
    fPendingRelX = 0;
    fPendingRelY = 0;
    eden_virtio_scroll_init(&fScroll);

    *(volatile UInt64 *)(fCommon + VC_QUEUE_DESC) = ringPhys;
    *(volatile UInt64 *)(fCommon + VC_QUEUE_AVAIL) =
        ringPhys + (UInt32)(availVirt - fRing);
    *(volatile UInt64 *)(fCommon + VC_QUEUE_USED) =
        ringPhys + (UInt32)(usedVirt - fRing);
    *(volatile UInt8 *)(fCommon + VC_QUEUE_ENABLE) = 1;
    OSSynchronizeIO();

    *(volatile UInt16 *)fNotify = 0;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    OSSynchronizeIO();
    IOLog("EdenVirtIOHID: reactivated tablet queue (size %u)\n", qsize);
    return true;
}

void
EdenVirtIOHID::poll(void)
{
    UInt8 *availVirt;
    UInt8 *usedVirt;
    volatile UInt16 *usedIdxp;
    volatile UInt16 *availIdxp;
    UInt16 *availRing;
    struct vring_used_elem *usedRing;
    UInt16 usedIdx;

    if (!fStarted)
        return;
    availVirt = fRing + (UInt32)fQNum * sizeof(struct vring_desc);
    usedVirt = (UInt8 *)(((uintptr_t)(availVirt + 4 +
        (UInt32)fQNum * 2 + 2) + 3) & ~(uintptr_t)3);
    usedIdxp = (volatile UInt16 *)(usedVirt + 2);
    availIdxp = (volatile UInt16 *)(availVirt + 2);
    usedRing = (struct vring_used_elem *)(usedVirt + 4);
    availRing = (UInt16 *)(availVirt + 4);

    OSSynchronizeIO();
    usedIdx = *usedIdxp;
    if (usedIdx == fLastUsed)
        return;
    OSSynchronizeIO();

    while (fLastUsed != usedIdx) {
        struct vring_used_elem *e = &usedRing[fLastUsed % fQNum];
        UInt32 id = e->id;
        volatile UInt8 *evp;
        UInt16 type, code;
        SInt32 value;

        if (id >= fQNum) {
            fLastUsed++;
            continue;
        }
        evp = (volatile UInt8 *)(fEv + id * EVBUF_STRIDE);
        type = *(volatile UInt16 *)(evp + 0);
        code = *(volatile UInt16 *)(evp + 2);
        value = *(volatile SInt32 *)(evp + 4);
        fLastUsed++;

        if (type == EV_KEY) {
            if (fIsPointer && code >= BTN_LEFT) {
                if (fPointing)
                    fPointing->postButton(code, value != 0);
#if RAVYN_W2_MODERN_HID
                if (fPointingService)
                    fPointingService->postButton(code, value != 0);
#endif
            } else if (!fIsPointer && fKeyboard && code < 0x100) {
                fKeyboard->postEvdevKey(code, value != 0);
#if RAVYN_W2_MODERN_HID
                if (fKeyboardService)
                    fKeyboardService->postEvdevKey(code, value != 0);
#endif
            }
        } else if (fIsTablet && type == EV_ABS) {
            if (fPointing)
                fPointing->setAbsAxis(code, value);
#if RAVYN_W2_MODERN_HID
            if (fPointingService)
                fPointingService->setAbsAxis(code, value);
#endif
            fAbsDirty = true;
        } else if (fIsPointer && type == EV_REL) {
            if (eden_virtio_scroll_accum(&fScroll, fIsPointer, type, code, value)) {
                /* scroll delta accumulated; dispatched on EV_SYN */
            } else if (fIsMouse && code == REL_X) {
                fPendingRelX += value;
                fRelDirty = true;
            } else if (fIsMouse && code == REL_Y) {
                fPendingRelY += value;
                fRelDirty = true;
            }
        } else if (type == EV_SYN) {
            if (fAbsDirty) {
                if (fPointing)
                    fPointing->flushAbs();
#if RAVYN_W2_MODERN_HID
                if (fPointingService)
                    fPointingService->flushAbs();
#endif
                fAbsDirty = false;
            }
            if (fRelDirty) {
                if (fPointing)
                    fPointing->postRel(fPendingRelX, fPendingRelY);
#if RAVYN_W2_MODERN_HID
                if (fPointingService)
                    fPointingService->postRel(fPendingRelX, fPendingRelY);
#endif
                fPendingRelX = 0;
                fPendingRelY = 0;
                fRelDirty = false;
            }
            {
                int32_t scrollDy = 0;
                int32_t scrollDx = 0;

                if (eden_virtio_scroll_take(&fScroll, &scrollDy, &scrollDx)) {
                    if (fPointing)
                        fPointing->postScroll(scrollDy, scrollDx);
#if RAVYN_W2_MODERN_HID
                    if (fPointingService)
                        fPointingService->postScroll(scrollDy, scrollDx);
#endif
                }
            }
        }

        availRing[fAvailIdx % fQNum] = (UInt16)id;
        fAvailIdx++;
        OSSynchronizeIO();
        *availIdxp = fAvailIdx;
    }
    OSSynchronizeIO();
    *(volatile UInt16 *)fNotify = 0;
}

static IOLock *volatile gSharedPollLock = 0;
static IOWorkLoop *gSharedWorkLoop = 0;
static IOTimerEventSource *gSharedTimer = 0;
static EdenVirtIOHID *gSharedInstances[EDEN_VIRTIO_HID_MAX_INSTANCES];
static UInt32 gSharedInstanceCount = 0;

static IOLock *
ensureSharedPollLock(void)
{
    IOLock *lock = gSharedPollLock;

    if (lock)
        return lock;
    IOLock *fresh = IOLockAlloc();
    if (!fresh)
        return 0;
    if (!OSCompareAndSwapPtr(0, fresh, (void *volatile *)&gSharedPollLock))
        IOLockFree(fresh);
    return gSharedPollLock;
}

bool
EdenVirtIOHID::registerForSharedPoll(EdenVirtIOHID *inst)
{
    IOLock *lock = ensureSharedPollLock();
    IOTimerEventSource *tmToArm = 0;

    if (!lock)
        return false;
    IOLockLock(lock);
    for (UInt32 i = 0; i < gSharedInstanceCount; i++) {
        if (gSharedInstances[i] == inst) {
            IOLockUnlock(lock);
            return true;
        }
    }
    if (gSharedInstanceCount >= EDEN_VIRTIO_HID_MAX_INSTANCES) {
        IOLockUnlock(lock);
        return false;
    }
    if (!gSharedWorkLoop) {
        IOWorkLoop *wl = IOWorkLoop::workLoop();
        IOTimerEventSource *tm = wl ? IOTimerEventSource::timerEventSource(
            wl, (IOTimerEventSource::Action)EdenVirtIOHID::sharedTimerFired) : 0;

        if (!wl || !tm || wl->addEventSource(tm) != kIOReturnSuccess) {
            if (tm)
                tm->release();
            if (wl)
                wl->release();
            IOLockUnlock(lock);
            return false;
        }
        gSharedWorkLoop = wl;
        gSharedTimer = tm;
        tmToArm = tm;
        tmToArm->retain();
    }
    /* Ensure any paired absolute tablet re-writes DRIVER_OK after a relative
     * mouse registers, regardless of PCI probe order. */
    if (inst->fIsMouse) {
        for (UInt32 i = 0; i < gSharedInstanceCount; i++) {
            if (gSharedInstances[i] && gSharedInstances[i]->fIsTablet)
                gSharedInstances[i]->fNeedsReactivate = true;
        }
    } else if (inst->fIsTablet) {
        for (UInt32 i = 0; i < gSharedInstanceCount; i++) {
            if (gSharedInstances[i] && gSharedInstances[i]->fIsMouse) {
                inst->fNeedsReactivate = true;
                break;
            }
        }
    }
    gSharedInstances[gSharedInstanceCount++] = inst;
    IOLockUnlock(lock);

    if (tmToArm) {
        tmToArm->setTimeoutUS(POLL_INTERVAL_US);
        tmToArm->release();
    }
    return true;
}

void
EdenVirtIOHID::unregisterFromSharedPoll(EdenVirtIOHID *inst)
{
    IOLock *lock = gSharedPollLock;
    IOWorkLoop *wlToFree = 0;
    IOTimerEventSource *tmToFree = 0;

    if (!lock)
        return;
    IOLockLock(lock);
    for (UInt32 i = 0; i < gSharedInstanceCount; i++) {
        if (gSharedInstances[i] == inst) {
            for (UInt32 j = i + 1; j < gSharedInstanceCount; j++)
                gSharedInstances[j - 1] = gSharedInstances[j];
            gSharedInstanceCount--;
            gSharedInstances[gSharedInstanceCount] = 0;
            break;
        }
    }
    if (gSharedInstanceCount == 0 && gSharedTimer && gSharedWorkLoop) {
        tmToFree = gSharedTimer;
        wlToFree = gSharedWorkLoop;
        gSharedTimer = 0;
        gSharedWorkLoop = 0;
    }
    IOLockUnlock(lock);

    if (tmToFree) {
        tmToFree->cancelTimeout();
        wlToFree->removeEventSource(tmToFree);
        tmToFree->release();
    }
    if (wlToFree)
        wlToFree->release();
}

void
EdenVirtIOHID::sharedTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    (void)owner;
    IOLock *lock = gSharedPollLock;
    EdenVirtIOHID *snap[EDEN_VIRTIO_HID_MAX_INSTANCES];
    bool needReactivate[EDEN_VIRTIO_HID_MAX_INSTANCES];
    UInt32 count = 0;

    if (!lock)
        return;
    IOLockLock(lock);
    for (UInt32 i = 0; i < gSharedInstanceCount && i < EDEN_VIRTIO_HID_MAX_INSTANCES; i++) {
        EdenVirtIOHID *inst = gSharedInstances[i];
        if (inst) {
            inst->retain();
            snap[count] = inst;
            needReactivate[count] = inst->fNeedsReactivate;
            inst->fNeedsReactivate = false;
            count++;
        }
    }
    IOLockUnlock(lock);

    /* Pass 0: poll non-tablet devices (relative mouse, keyboard) before
     * absolute tablets so button releases queued alongside tablet ABS moves
     * are timestamped and enqueued first. */
    for (UInt32 i = 0; i < count; i++) {
        if (!snap[i]->fIsTablet) {
            IOLockLock(snap[i]->fLock);
            if (snap[i]->fStarted) {
                if (needReactivate[i])
                    snap[i]->reactivateQueue();
                snap[i]->poll();
            }
            IOLockUnlock(snap[i]->fLock);
        }
    }
    /* Pass 1: poll absolute tablet devices after mouse/keyboard. */
    for (UInt32 i = 0; i < count; i++) {
        if (snap[i]->fIsTablet) {
            IOLockLock(snap[i]->fLock);
            if (snap[i]->fStarted) {
                if (needReactivate[i])
                    snap[i]->reactivateQueue();
                snap[i]->poll();
            }
            IOLockUnlock(snap[i]->fLock);
        }
    }

    for (UInt32 i = 0; i < count; i++)
        snap[i]->release();

    IOLockLock(lock);
    bool rearm = (gSharedTimer == sender && gSharedInstanceCount > 0);
    IOLockUnlock(lock);
    if (rearm)
        sender->setTimeoutUS(POLL_INTERVAL_US);
}

bool
EdenVirtIOHID::start(IOService *provider)
{
    UInt16 vendor, device;

    if (!super::start(provider))
        return false;
    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) {
        IOLog("EdenVirtIOHID: provider is not IOPCIDevice\n");
        return false;
    }
    vendor = fProvider->configRead16(kIOPCIConfigVendorID);
    device = fProvider->configRead16(kIOPCIConfigDeviceID);
    IOLog("EdenVirtIOHID: start %04x:%04x\n", vendor, device);

    /* The diagnostic evdev producer owns the queue when it runs; this kext
     * is the Apple-path producer. They are never enabled together. */
    fLock = IOLockAlloc();
    if (!fLock) {
        IOLog("EdenVirtIOHID: IOLockAlloc failed\n");
        return false;
    }
    fProvider->configWrite16(PCI_CFG_COMMAND,
        fProvider->configRead16(PCI_CFG_COMMAND) | PCI_CMD_MEM_BM);
    if (!mapCaps(fProvider)) {
        IOLog("EdenVirtIOHID: transport setup failed\n");
        return false;
    }
    fIsTablet = inputHasAbs();
    fIsMouse = !fIsTablet && inputHasRel();
    fIsPointer = fIsTablet || fIsMouse;
    if (!setupQueue()) {
        IOLog("EdenVirtIOHID: queue setup failed\n");
        return false;
    }

    if (fIsPointer) {
        fPointing = new RavynVirtIOPointing;
        if (!fPointing || !fPointing->init()) {
            IOLog("EdenVirtIOHID: pointing alloc failed\n");
            return false;
        }
        fPointing->setRelative(fIsMouse);
        fPointing->attach(this);
        if (!fPointing->start(this))
            return false;
        IOLog("EdenVirtIOHID: IOHIPointing published (%s)\n", fIsMouse ? "mouse" : "tablet");
    } else {
        fKeyboard = new RavynVirtIOKeyboard;
        if (!fKeyboard || !fKeyboard->init()) {
            IOLog("EdenVirtIOHID: keyboard alloc failed\n");
            return false;
        }
        fKeyboard->attach(this);
        if (!fKeyboard->start(this))
            return false;
        IOLog("EdenVirtIOHID: IOHIKeyboard published\n");
    }

#if RAVYN_W2_MODERN_HID
    /* Modern service nub on the same transport. Publish the usage pair on
     * the provider first: IOHIDEventService::getDeviceUsagePairs() reads
     * kIOHIDDeviceUsagePairsKey from its provider. */
    {
        OSDictionary *pair = OSDictionary::withCapacity(4);
        OSArray *pairs = OSArray::withCapacity(1);
        bool ok = false;

        if (pair && pairs) {
            pair->setObject(kIOHIDDeviceUsagePageKey,
                OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32));
            pair->setObject(kIOHIDDeviceUsageKey,
                OSNumber::withNumber(fIsPointer ? (uint64_t)kHIDUsage_GD_Mouse
                                                : (uint64_t)kHIDUsage_GD_Keyboard, 32));
            pairs->setObject(pair);
            setProperty(kIOHIDDeviceUsagePairsKey, pairs);
            ok = true;
        }
        OSSafeReleaseNULL(pair);
        OSSafeReleaseNULL(pairs);
        if (!ok) {
            IOLog("EdenVirtIOHID: usage pairs alloc failed\n");
            return false;
        }
    }
    if (fIsPointer) {
        fPointingService = new RavynVirtIOPointingService;
        if (!fPointingService || !fPointingService->init()) {
            IOLog("EdenVirtIOHID: pointing service alloc failed\n");
            return false;
        }
        fPointingService->setRelative(fIsMouse);
        fPointingService->attach(this);
        if (!fPointingService->start(this))
            return false;
        IOLog("EdenVirtIOHID: IOHIDEventService pointing published (%s)\n",
            fIsMouse ? "mouse" : "tablet");
    } else {
        fKeyboardService = new RavynVirtIOKeyboardService;
        if (!fKeyboardService || !fKeyboardService->init()) {
            IOLog("EdenVirtIOHID: keyboard service alloc failed\n");
            return false;
        }
        fKeyboardService->attach(this);
        if (!fKeyboardService->start(this))
            return false;
        IOLog("EdenVirtIOHID: IOHIDEventService keyboard published\n");
    }
#endif

    fStarted = true;
    if (!registerForSharedPoll(this)) {
        fStarted = false;
        IOLog("EdenVirtIOHID: shared timer setup failed\n");
        return false;
    }
    IOLog("EdenVirtIOHID: ready, %s\n",
        fIsTablet ? "tablet" : (fIsMouse ? "mouse" : "keyboard"));
    return true;
}

void
EdenVirtIOHID::stop(IOService *provider)
{
    if (fLock) {
        IOLockLock(fLock);
        fStarted = false;
        IOLockUnlock(fLock);
    } else {
        fStarted = false;
    }
    unregisterFromSharedPoll(this);
    if (fKeyboard) {
        fKeyboard->terminate(kIOServiceSynchronous);
        fKeyboard->release();
        fKeyboard = 0;
    }
    if (fPointing) {
        fPointing->terminate(kIOServiceSynchronous);
        fPointing->release();
        fPointing = 0;
    }
#if RAVYN_W2_MODERN_HID
    if (fKeyboardService) {
        fKeyboardService->terminate(kIOServiceSynchronous);
        fKeyboardService->release();
        fKeyboardService = 0;
    }
    if (fPointingService) {
        fPointingService->terminate(kIOServiceSynchronous);
        fPointingService->release();
        fPointingService = 0;
    }
#endif
    if (fCommonMap) { fCommonMap->release(); fCommonMap = 0; }
    if (fNotifyMap) { fNotifyMap->release(); fNotifyMap = 0; }
    if (fDeviceMap) { fDeviceMap->release(); fDeviceMap = 0; }
    if (fRingMem) { fRingMem->release(); fRingMem = 0; }
    if (fEvMem) { fEvMem->release(); fEvMem = 0; }
    super::stop(provider);
}

void
EdenVirtIOHID::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = 0;
    }
    super::free();
}

#undef super
