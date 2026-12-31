/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenXHCIHID.cpp - USB HID (Boot & Report protocol) class driver for
 * EdenXHCIPort / IOUSBFamily.
 *
 * Matches IOUSBInterface (bInterfaceClass == 3), parses the USB HID Report
 * Descriptor to support both Boot Keyboard, Boot/Report Mouse, and Absolute
 * USB Tablet (e.g., QEMU usb-tablet), and routes live reports into
 * IOHIDFamily / hidd (com.apple.iohideventsystem) via IOHIDEventService.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "EdenXHCIHID.h"
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <kern/thread.h>

#define XHCI_HID_Log(fmt, ...) IOLog("EdenXHCIHID: " fmt "\n", ##__VA_ARGS__)

#if RAVYN_W2_MODERN_HID

/* =========================================================================
 * Modern IOHIDEventService nubs (keyboard + pointing), mirroring
 * RavynVirtIOKeyboardService / RavynVirtIOPointingService so hidd /
 * com.apple.iohideventsystem consumes USB input identically to VirtIO HID.
 * ========================================================================= */

#define super IOHIDEventService
OSDefineMetaClassAndStructors(EdenXHCIKeyboardService, IOHIDEventService);

bool EdenXHCIKeyboardService::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
    setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Keyboard, 32);
    setProperty(kIOHIDTransportKey, "USB");
    setProperty(kIOHIDProductKey, "USB Keyboard");
    setProperty(kIOHIDManufacturerKey, "USB");
    return true;
}

void EdenXHCIKeyboardService::setIdentity(UInt16 vid, UInt16 pid, const char *mfg, const char *prod)
{
    setProperty(kIOHIDVendorIDKey, (uint64_t)vid, 32);
    setProperty(kIOHIDProductIDKey, (uint64_t)pid, 32);
    if (mfg && mfg[0]) setProperty(kIOHIDManufacturerKey, mfg);
    if (prod && prod[0]) setProperty(kIOHIDProductKey, prod);
}

void EdenXHCIKeyboardService::postHidKey(UInt8 usage, bool down)
{
    if (usage == 0) return;
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchKeyboardEvent(now, kHIDPage_KeyboardOrKeypad, usage, down ? 1 : 0);
}

#undef super

#define super IOHIDEventService
OSDefineMetaClassAndStructors(EdenXHCIPointingService, IOHIDEventService);

bool EdenXHCIPointingService::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    _x = 0;
    _y = 0;
    _buttons = 0;
    _isRelative = false;
    setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
    setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Mouse, 32);
    setProperty(kIOHIDTransportKey, "USB");
    setProperty(kIOHIDProductKey, "USB Tablet");
    setProperty(kIOHIDManufacturerKey, "USB");
    return true;
}

void EdenXHCIPointingService::setIdentity(UInt16 vid, UInt16 pid, const char *mfg, const char *prod, bool relative)
{
    _isRelative = relative;
    setProperty(kIOHIDVendorIDKey, (uint64_t)vid, 32);
    setProperty(kIOHIDProductIDKey, (uint64_t)pid, 32);
    if (mfg && mfg[0]) setProperty(kIOHIDManufacturerKey, mfg);
    if (prod && prod[0]) setProperty(kIOHIDProductKey, prod);
    else setProperty(kIOHIDProductKey, relative ? "USB Mouse" : "USB Tablet");
}

void EdenXHCIPointingService::postAbsolute(SInt32 x, SInt32 y, SInt32 maxX, SInt32 maxY, UInt32 buttons)
{
    IOGBounds bounds;
    AbsoluteTime now;
    bounds.minx = 0;
    bounds.maxx = (maxX > 0) ? maxX : 0x7fff;
    bounds.miny = 0;
    bounds.maxy = (maxY > 0) ? maxY : 0x7fff;
    _x = x;
    _y = y;
    _buttons = buttons;
    clock_get_uptime((uint64_t *)&now);
    dispatchAbsolutePointerEvent(now, _x, _y, &bounds, _buttons, true, 0, 0, 1, 0);
}

void EdenXHCIPointingService::postRelative(SInt32 dx, SInt32 dy, UInt32 buttons)
{
    AbsoluteTime now;
    _buttons = buttons;
    clock_get_uptime((uint64_t *)&now);
    dispatchRelativePointerEvent(now, dx, dy, _buttons);
}

void EdenXHCIPointingService::postWheel(SInt32 dz)
{
    if (dz == 0) return;
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchScrollWheelEvent(now, dz, 0, 0);
}

#undef super

#endif /* RAVYN_W2_MODERN_HID */

/* =========================================================================
 * EdenXHCIHIDDriver
 * ========================================================================= */

#define super IOService
OSDefineMetaClassAndStructors(EdenXHCIHIDDriver, IOService);

bool EdenXHCIHIDDriver::init(OSDictionary *propTable)
{
    if (!super::init(propTable))
        return false;
    fInterface = NULL;
    fDevice = NULL;
    fIntrPipe = NULL;
    fReportBuf = NULL;
    fMaxPktSize = 8;
    fIfNum = 0;
    fSubClass = 0;
    fProtocol = 0;
    fIsKeyboard = false;
    fIsPointer = false;
    bzero(&fKbdLayout, sizeof(fKbdLayout));
    bzero(&fPtrLayout, sizeof(fPtrLayout));
    fPrevMod = 0;
    bzero(fPrevKeys, sizeof(fPrevKeys));
    fPrevButtons = 0;
    fPrevX = -1;
    fPrevY = -1;
    fLoggedFirstPtrReport = false;
    fPollRunning = false;
#if RAVYN_W2_MODERN_HID
    fKeyboardService = NULL;
    fPointingService = NULL;
#endif
    return true;
}

void EdenXHCIHIDDriver::free()
{
    if (fReportBuf) { fReportBuf->release(); fReportBuf = NULL; }
#if RAVYN_W2_MODERN_HID
    if (fKeyboardService) { fKeyboardService->release(); fKeyboardService = NULL; }
    if (fPointingService) { fPointingService->release(); fPointingService = NULL; }
#endif
    super::free();
}

void EdenXHCIHIDDriver::parseReportDescriptor(const UInt8 *desc, UInt32 len)
{
    RavynHIDParsedDescriptor parsed;
    bzero(&parsed, sizeof(parsed));
    parsed.isKeyboard = fIsKeyboard;
    parsed.isPointer  = fIsPointer;
    parsed.kbd        = fKbdLayout;
    parsed.ptr        = fPtrLayout;

    ravyn_hid_parse_report_descriptor(desc, len, &parsed);

    fIsKeyboard = parsed.isKeyboard;
    fIsPointer  = parsed.isPointer;
    fKbdLayout  = parsed.kbd;
    fPtrLayout  = parsed.ptr;
}

bool EdenXHCIHIDDriver::fetchAndParseReportDescriptor()
{
    if (!fDevice) return false;
    const UInt32 kMaxDescLen = 4096;
    UInt8 *descBuf = (UInt8 *)IOMalloc(kMaxDescLen);
    if (!descBuf) return false;
    bzero(descBuf, kMaxDescLen);

    IOUSBDevRequest req;
    req.bmRequestType = 0x81; /* IN | Standard | Interface */
    req.bRequest      = kUSBRqGetDescriptor;
    req.wValue        = (0x22U << 8) | 0; /* HID Report Descriptor */
    req.wIndex        = fIfNum;
    req.wLength       = kMaxDescLen;
    req.pData         = descBuf;
    req.wLenDone      = 0;

    bool ok = false;
    if (fDevice->DeviceRequest(&req) == kIOReturnSuccess && req.wLenDone > 0) {
        parseReportDescriptor(descBuf, req.wLenDone);
        ok = true;
    }
    IOFree(descBuf, kMaxDescLen);
    return ok;
}

bool EdenXHCIHIDDriver::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fInterface = OSDynamicCast(IOUSBInterface, provider);
    if (!fInterface)
        return false;

    fDevice = fInterface->GetDevice();
    if (!fDevice)
        return false;

    if (!fInterface->open(this)) {
        XHCI_HID_Log("failed to open IOUSBInterface");
        return false;
    }

    fIfNum    = fInterface->GetInterfaceNumber();
    fSubClass = fInterface->GetInterfaceSubClass();
    fProtocol = fInterface->GetInterfaceProtocol();

    /* Identify device via Boot Interface protocol + HID Report Descriptor. */
    if (fProtocol == 1) fIsKeyboard = true;
    else if (fProtocol == 2) fIsPointer = true;

    fetchAndParseReportDescriptor();

    /* Default Boot Keyboard layout fallback if Report Descriptor didn't populate keys. */
    if (fIsKeyboard && !fKbdLayout.valid) {
        fKbdLayout.valid = true;
        fKbdLayout.hasReportId = false;
        fKbdLayout.hasMod = true;
        fKbdLayout.modBitOff = 0;
        fKbdLayout.hasKeys = true;
        fKbdLayout.keyBitOff = 16;
        fKbdLayout.keyCount = 6;
    }

    /* Default Boot Mouse layout fallback if Report Descriptor didn't populate axes. */
    if (fIsPointer && !fPtrLayout.valid) {
        fPtrLayout.valid = true;
        fPtrLayout.isAbsolute = false;
        fPtrLayout.btnBitOff = 0;  fPtrLayout.btnBitCount = 3;
        fPtrLayout.xBitOff = 8;    fPtrLayout.xBitSize = 8;
        fPtrLayout.xLogMin = -127; fPtrLayout.xLogMax = 127;
        fPtrLayout.yBitOff = 16;   fPtrLayout.yBitSize = 8;
        fPtrLayout.yLogMin = -127; fPtrLayout.yLogMax = 127;
    }

    if (!fIsKeyboard && !fIsPointer) {
        XHCI_HID_Log("if=%u vid=%04x pid=%04x: unrecognized HID interface (sub=%u proto=%u), skipping",
                     fIfNum, fDevice->GetVendorID(), fDevice->GetProductID(), fSubClass, fProtocol);
        fInterface->close(this);
        return false;
    }

    /* SET_IDLE(0): silence periodic duplicate reports on keyboards/tablets. */
    {
        IOUSBDevRequest idleReq;
        idleReq.bmRequestType = 0x21; /* OUT | Class | Interface */
        idleReq.bRequest      = kHIDRqSetIdle;
        idleReq.wValue        = 0;
        idleReq.wIndex        = fIfNum;
        idleReq.wLength       = 0;
        idleReq.pData         = NULL;
        fDevice->DeviceRequest(&idleReq);
    }

    /* Use Boot Protocol only for pure Boot Keyboards without Report IDs.
     * For all other Boot-subclass interfaces (mice, tablets, combo dongles),
     * explicitly switch back to Report Protocol (1) because UEFI firmware
     * leaves Boot-subclass devices in Boot Protocol (0), which omits Report IDs. */
    if (fSubClass == 1) {
        bool useBootProto = (fIsKeyboard && !fIsPointer &&
                             !fKbdLayout.hasReportId && fProtocol == 1);
        IOUSBDevRequest protoReq;
        protoReq.bmRequestType = 0x21; /* OUT | Class | Interface */
        protoReq.bRequest      = kHIDRqSetProtocol;
        protoReq.wValue        = useBootProto ? kHIDBootProtocolValue : 1 /* Report Protocol */;
        protoReq.wIndex        = fIfNum;
        protoReq.wLength       = 0;
        protoReq.pData         = NULL;
        IOReturn pr = fDevice->DeviceRequest(&protoReq);
        XHCI_HID_Log("if=%u: SET_PROTOCOL(%u) -> 0x%x", fIfNum, protoReq.wValue, pr);
    }

    /* Locate Interrupt-IN pipe. */
    IOUSBFindEndpointRequest epReq;
    epReq.type = kUSBInterrupt;
    epReq.direction = kUSBIn;
    epReq.maxPacketSize = 0;
    epReq.interval = 0;
    fIntrPipe = fInterface->FindNextPipe(NULL, &epReq);
    if (!fIntrPipe) {
        XHCI_HID_Log("if=%u: no interrupt-IN pipe found", fIfNum);
        fInterface->close(this);
        return false;
    }
    fMaxPktSize = fIntrPipe->GetMaxPacketSize();
    if (fMaxPktSize == 0) fMaxPktSize = 8;
    if (fMaxPktSize > 64) fMaxPktSize = 64;

    fReportBuf = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionInOut, fMaxPktSize);
    if (!fReportBuf) {
        fInterface->close(this);
        return false;
    }

    char mfgStr[64], prodStr[64];
    mfgStr[0] = 0; prodStr[0] = 0;
    if (fDevice->GetManufacturerStringIndex())
        fDevice->GetStringDescriptor(fDevice->GetManufacturerStringIndex(), mfgStr, sizeof(mfgStr));
    if (fDevice->GetProductStringIndex())
        fDevice->GetStringDescriptor(fDevice->GetProductStringIndex(), prodStr, sizeof(prodStr));

    UInt16 vid = fDevice->GetVendorID();
    UInt16 pid = fDevice->GetProductID();

#if RAVYN_W2_MODERN_HID
    /* Publish kIOHIDDeviceUsagePairsKey on this provider before starting
     * IOHIDEventService, including both keyboard and mouse on combo interfaces. */
    {
        OSArray *pairs = OSArray::withCapacity(2);
        if (pairs) {
            if (fIsKeyboard) {
                OSDictionary *pair = OSDictionary::withCapacity(4);
                if (pair) {
                    pair->setObject(kIOHIDDeviceUsagePageKey,
                        OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32));
                    pair->setObject(kIOHIDDeviceUsageKey,
                        OSNumber::withNumber((uint64_t)kHIDUsage_GD_Keyboard, 32));
                    pairs->setObject(pair);
                    pair->release();
                }
            }
            if (fIsPointer) {
                OSDictionary *pair = OSDictionary::withCapacity(4);
                if (pair) {
                    pair->setObject(kIOHIDDeviceUsagePageKey,
                        OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32));
                    pair->setObject(kIOHIDDeviceUsageKey,
                        OSNumber::withNumber((uint64_t)kHIDUsage_GD_Mouse, 32));
                    pairs->setObject(pair);
                    pair->release();
                }
            }
            setProperty(kIOHIDDeviceUsagePairsKey, pairs);
            pairs->release();
        }
    }

    if (fIsKeyboard) {
        fKeyboardService = new EdenXHCIKeyboardService;
        if (!fKeyboardService || !fKeyboardService->init()) {
            XHCI_HID_Log("failed to alloc EdenXHCIKeyboardService");
            fInterface->close(this);
            return false;
        }
        fKeyboardService->setIdentity(vid, pid, mfgStr, prodStr);
        if (!fKeyboardService->attach(this) || !fKeyboardService->start(this)) {
            XHCI_HID_Log("failed to start EdenXHCIKeyboardService");
            fInterface->close(this);
            return false;
        }
        XHCI_HID_Log("IOHIDEventService keyboard published vid=%04x pid=%04x prod='%s' ep=%u(%u) rid=%d",
                     vid, pid, prodStr, fIntrPipe->GetEndpointNumber(), fMaxPktSize,
                     fKbdLayout.hasReportId ? (int)fKbdLayout.reportId : -1);
    }
    if (fIsPointer) {
        fPointingService = new EdenXHCIPointingService;
        if (!fPointingService || !fPointingService->init()) {
            XHCI_HID_Log("failed to alloc EdenXHCIPointingService");
            fInterface->close(this);
            return false;
        }
        fPointingService->setIdentity(vid, pid, mfgStr, prodStr, !fPtrLayout.isAbsolute);
        if (!fPointingService->attach(this) || !fPointingService->start(this)) {
            XHCI_HID_Log("failed to start EdenXHCIPointingService");
            fInterface->close(this);
            return false;
        }
        XHCI_HID_Log("IOHIDEventService pointing (%s) published vid=%04x pid=%04x prod='%s' ep=%u(%u) rid=%d max=(%d,%d)",
                     fPtrLayout.isAbsolute ? "tablet" : "mouse",
                     vid, pid, prodStr, fIntrPipe->GetEndpointNumber(), fMaxPktSize,
                     fPtrLayout.hasReportId ? (int)fPtrLayout.reportId : -1,
                     (int)fPtrLayout.xLogMax, (int)fPtrLayout.yLogMax);
    }
#endif

    registerService();

    fPollRunning = true;
    thread_t th = THREAD_NULL;
    if (kernel_thread_start((thread_continue_t)&EdenXHCIHIDDriver::pollThreadEntry, this, &th) == KERN_SUCCESS) {
        thread_deallocate(th);
    } else {
        XHCI_HID_Log("failed to start HID interrupt poll thread");
        fPollRunning = false;
    }

    return true;
}

void EdenXHCIHIDDriver::stop(IOService *provider)
{
    fPollRunning = false;
    if (fIntrPipe)
        fIntrPipe->Abort();
    if (fInterface && fInterface->isOpen(this))
        fInterface->close(this);
    super::stop(provider);
}

bool EdenXHCIHIDDriver::willTerminate(IOService *provider, IOOptionBits options)
{
    fPollRunning = false;
    if (fIntrPipe)
        fIntrPipe->Abort();
    return super::willTerminate(provider, options);
}

void EdenXHCIHIDDriver::handleKeyboardReport(const UInt8 *data, UInt32 len)
{
    if (!fKbdLayout.valid || len == 0) return;

    const UInt8 *payload = data;
    UInt32 payloadLen = len;
    if (fKbdLayout.hasReportId) {
        if (data[0] != fKbdLayout.reportId || len < 2) return;
        payload = data + 1;
        payloadLen = len - 1;
    }

    UInt8 mod = 0;
    if (fKbdLayout.hasMod) {
        mod = (UInt8)ravyn_hid_extract_unsigned_bits(payload, payloadLen,
                                                     fKbdLayout.modBitOff, 8);
    }

    UInt8 keys[RAVYN_HID_MAX_KEYS];
    bzero(keys, sizeof(keys));
    UInt32 keyCount = fKbdLayout.hasKeys ? fKbdLayout.keyCount : 0;
    if (keyCount > RAVYN_HID_MAX_KEYS) keyCount = RAVYN_HID_MAX_KEYS;
    for (UInt32 i = 0; i < keyCount; i++) {
        keys[i] = (UInt8)ravyn_hid_extract_unsigned_bits(payload, payloadLen,
                                                         fKbdLayout.keyBitOff + i * 8, 8);
    }

    /* Modifier bits 0..7 map directly to HID usages 0xE0..0xE7. */
    UInt8 modDiff = mod ^ fPrevMod;
    for (UInt8 bit = 0; bit < 8; bit++) {
        if (modDiff & (1U << bit)) {
            bool down = (mod & (1U << bit)) != 0;
#if RAVYN_W2_MODERN_HID
            if (fKeyboardService)
                fKeyboardService->postHidKey((UInt8)(0xE0 + bit), down);
#endif
        }
    }
    fPrevMod = mod;

    /* Rollover error (0x01 in all slots): ignore without dropping held keys. */
    if (keyCount > 0 && keys[0] == 0x01) return;

    /* Key-up for any key in fPrevKeys not in keys. */
    for (UInt32 i = 0; i < keyCount; i++) {
        UInt8 k = fPrevKeys[i];
        if (k < 4) continue;
        bool stillDown = false;
        for (UInt32 j = 0; j < keyCount; j++) if (keys[j] == k) { stillDown = true; break; }
        if (!stillDown) {
#if RAVYN_W2_MODERN_HID
            if (fKeyboardService) fKeyboardService->postHidKey(k, false);
#endif
        }
    }

    /* Key-down for any key in keys not in fPrevKeys. */
    for (UInt32 i = 0; i < keyCount; i++) {
        UInt8 k = keys[i];
        if (k < 4) continue;
        bool wasDown = false;
        for (UInt32 j = 0; j < keyCount; j++) if (fPrevKeys[j] == k) { wasDown = true; break; }
        if (!wasDown) {
#if RAVYN_W2_MODERN_HID
            if (fKeyboardService) fKeyboardService->postHidKey(k, true);
#endif
        }
    }
    bcopy(keys, fPrevKeys, keyCount);
}

void EdenXHCIHIDDriver::handlePointerReport(const UInt8 *data, UInt32 len)
{
    if (!fPtrLayout.valid || len == 0) return;

    if (!fLoggedFirstPtrReport) {
        fLoggedFirstPtrReport = true;
        XHCI_HID_Log("if=%u: first ptr report len=%u bytes=%02x %02x %02x %02x %02x %02x %02x %02x (expect rid=%d/%u)",
                     fIfNum, len,
                     len > 0 ? data[0] : 0, len > 1 ? data[1] : 0,
                     len > 2 ? data[2] : 0, len > 3 ? data[3] : 0,
                     len > 4 ? data[4] : 0, len > 5 ? data[5] : 0,
                     len > 6 ? data[6] : 0, len > 7 ? data[7] : 0,
                     fPtrLayout.hasReportId ? 1 : 0, fPtrLayout.reportId);
    }

    const UInt8 *payload = data;
    UInt32 payloadLen = len;
    if (fPtrLayout.hasReportId) {
        if (data[0] != fPtrLayout.reportId || len < 2) return;
        payload = data + 1;
        payloadLen = len - 1;
    }

    UInt32 buttons = ravyn_hid_extract_unsigned_bits(payload, payloadLen,
                                                     fPtrLayout.btnBitOff, fPtrLayout.btnBitCount);
    SInt32 wheel = 0;
    if (fPtrLayout.hasWheel) {
        wheel = ravyn_hid_extract_signed_bits(payload, payloadLen,
                                              fPtrLayout.wheelBitOff, fPtrLayout.wheelBitSize);
    }

    if (fPtrLayout.isAbsolute) {
        SInt32 x = (SInt32)ravyn_hid_extract_unsigned_bits(payload, payloadLen,
                                                           fPtrLayout.xBitOff, fPtrLayout.xBitSize);
        SInt32 y = (SInt32)ravyn_hid_extract_unsigned_bits(payload, payloadLen,
                                                           fPtrLayout.yBitOff, fPtrLayout.yBitSize);
        if (x != fPrevX || y != fPrevY || buttons != fPrevButtons) {
            fPrevX = x;
            fPrevY = y;
            fPrevButtons = buttons;
#if RAVYN_W2_MODERN_HID
            if (fPointingService)
                fPointingService->postAbsolute(x, y, fPtrLayout.xLogMax, fPtrLayout.yLogMax, buttons);
#endif
        }
    } else {
        SInt32 dx = ravyn_hid_extract_signed_bits(payload, payloadLen,
                                                  fPtrLayout.xBitOff, fPtrLayout.xBitSize);
        SInt32 dy = ravyn_hid_extract_signed_bits(payload, payloadLen,
                                                  fPtrLayout.yBitOff, fPtrLayout.yBitSize);
        if (dx != 0 || dy != 0 || buttons != fPrevButtons) {
            fPrevButtons = buttons;
#if RAVYN_W2_MODERN_HID
            if (fPointingService)
                fPointingService->postRelative(dx, dy, buttons);
#endif
        }
    }

#if RAVYN_W2_MODERN_HID
    if (wheel != 0 && fPointingService)
        fPointingService->postWheel(wheel);
#endif
}

void EdenXHCIHIDDriver::pollThreadEntry(void *arg, wait_result_t)
{
    EdenXHCIHIDDriver *self = (EdenXHCIHIDDriver *)arg;
    if (self) self->pollLoop();
}

void EdenXHCIHIDDriver::pollLoop()
{
    retain();
    UInt32 errStreak = 0;
    while (fPollRunning && fIntrPipe && fReportBuf) {
        bzero(fReportBuf->getBytesNoCopy(), fMaxPktSize);
        IOReturn ret = fIntrPipe->Read(fReportBuf);
        if (ret == kIOReturnSuccess) {
            errStreak = 0;
            const UInt8 *data = (const UInt8 *)fReportBuf->getBytesNoCopy();
            if (fIsKeyboard)
                handleKeyboardReport(data, fMaxPktSize);
            if (fIsPointer)
                handlePointerReport(data, fMaxPktSize);
        } else if (ret == kIOUSBTransactionTimeout) {
            errStreak = 0;
        } else if (ret == kIOReturnNotReady) {
            break;
        } else {
            errStreak++;
            if (errStreak >= 5) {
                fIntrPipe->ClearPipeStall(true);
                errStreak = 0;
            }
            IOSleep(50);
        }
    }
    release();
}
