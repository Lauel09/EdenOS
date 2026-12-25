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
 * Bitfield extraction helpers for HID Report Protocol packets
 * ========================================================================= */

static UInt32 extractUnsignedBits(const UInt8 *buf, UInt32 bufLen, UInt32 bitOff, UInt32 bitCount)
{
    if (bitCount == 0 || bitCount > 32) return 0;
    UInt32 val = 0;
    for (UInt32 i = 0; i < bitCount; i++) {
        UInt32 b = bitOff + i;
        UInt32 byteIdx = b >> 3;
        if (byteIdx >= bufLen) break;
        if (buf[byteIdx] & (1U << (b & 7U)))
            val |= (1U << i);
    }
    return val;
}

static SInt32 extractSignedBits(const UInt8 *buf, UInt32 bufLen, UInt32 bitOff, UInt32 bitCount)
{
    UInt32 raw = extractUnsignedBits(buf, bufLen, bitOff, bitCount);
    if (bitCount > 0 && bitCount < 32 && (raw & (1U << (bitCount - 1)))) {
        raw |= (~0U << bitCount);
    }
    return (SInt32)raw;
}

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
    bzero(&fPtrLayout, sizeof(fPtrLayout));
    fPrevMod = 0;
    bzero(fPrevKeys, sizeof(fPrevKeys));
    fPrevButtons = 0;
    fPrevX = -1;
    fPrevY = -1;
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
    UInt32 usagePage = 0;
    UInt32 reportSize = 0;
    UInt32 reportCount = 0;
    SInt32 logMin = 0;
    SInt32 logMax = 0;
    UInt8  reportId = 0;
    bool   hasReportId = false;
    UInt32 bitOff = 0;

    UInt32 localUsages[16];
    UInt32 localUsageCount = 0;
    UInt32 localUsageMin = 0;
    UInt32 localUsageMax = 0;
    bool   hasUsageRange = false;

    UInt32 i = 0;
    while (i < len) {
        UInt8 hdr = desc[i++];
        if (hdr == 0xFE) {
            /* Long item */
            if (i + 2 > len) break;
            UInt8 dataSz = desc[i];
            i += 2 + dataSz;
            continue;
        }
        UInt8 szCode = hdr & 0x03;
        UInt8 dataLen = (szCode == 3) ? 4 : szCode;
        UInt8 itemType = (hdr >> 2) & 0x03; /* 0=Main, 1=Global, 2=Local */
        UInt8 itemTag  = (hdr >> 4) & 0x0F;
        if (i + dataLen > len) break;

        UInt32 uval = 0;
        for (UInt8 b = 0; b < dataLen; b++)
            uval |= ((UInt32)desc[i + b] << (b * 8));
        SInt32 sval = (SInt32)uval;
        if (dataLen == 1 && (uval & 0x80)) sval = (SInt32)(uval | 0xFFFFFF00U);
        else if (dataLen == 2 && (uval & 0x8000)) sval = (SInt32)(uval | 0xFFFF0000U);
        i += dataLen;

        if (itemType == 1) {
            /* Global items */
            switch (itemTag) {
                case 0x0: usagePage = uval; break;
                case 0x1: logMin = sval; break;
                case 0x2: logMax = sval; break;
                case 0x7: reportSize = uval; break;
                case 0x8: reportId = (UInt8)uval; hasReportId = true; break;
                case 0x9: reportCount = uval; break;
                default: break;
            }
        } else if (itemType == 2) {
            /* Local items */
            switch (itemTag) {
                case 0x0:
                    if (localUsageCount < 16) localUsages[localUsageCount++] = uval;
                    break;
                case 0x1: localUsageMin = uval; hasUsageRange = true; break;
                case 0x2: localUsageMax = uval; hasUsageRange = true; break;
                default: break;
            }
        } else if (itemType == 0) {
            /* Main items */
            if (itemTag == 0xA /* Collection */) {
                if (usagePage == 0x01 /* Generic Desktop */ && localUsageCount > 0) {
                    if (localUsages[0] == 0x06 /* Keyboard */) fIsKeyboard = true;
                    else if (localUsages[0] == 0x02 /* Mouse */ || localUsages[0] == 0x01 /* Pointer */) fIsPointer = true;
                }
            } else if (itemTag == 0x8 /* Input */) {
                bool isConst = (uval & 0x01) != 0;
                bool isRel   = (uval & 0x04) != 0;
                UInt32 totalBits = reportSize * reportCount;

                if (!isConst) {
                    if (usagePage == 0x09 /* Button */ && !fPtrLayout.btnBitCount) {
                        fPtrLayout.btnBitOff = (UInt16)bitOff;
                        fPtrLayout.btnBitCount = (UInt16)reportCount;
                        fPtrLayout.valid = true;
                        if (hasReportId) { fPtrLayout.hasReportId = true; fPtrLayout.reportId = reportId; }
                    } else if (usagePage == 0x01 /* Generic Desktop */) {
                        for (UInt32 f = 0; f < reportCount; f++) {
                            UInt32 u = (f < localUsageCount) ? localUsages[f]
                                     : (hasUsageRange ? (localUsageMin + f) : 0);
                            UInt32 fieldOff = bitOff + f * reportSize;
                            if (u == 0x30 /* X */) {
                                fPtrLayout.xBitOff = (UInt16)fieldOff;
                                fPtrLayout.xBitSize = (UInt16)reportSize;
                                fPtrLayout.xLogMin = logMin;
                                fPtrLayout.xLogMax = logMax;
                                fPtrLayout.isAbsolute = !isRel;
                                fPtrLayout.valid = true;
                                fIsPointer = true;
                                if (hasReportId) { fPtrLayout.hasReportId = true; fPtrLayout.reportId = reportId; }
                            } else if (u == 0x31 /* Y */) {
                                fPtrLayout.yBitOff = (UInt16)fieldOff;
                                fPtrLayout.yBitSize = (UInt16)reportSize;
                                fPtrLayout.yLogMin = logMin;
                                fPtrLayout.yLogMax = logMax;
                                fPtrLayout.isAbsolute = !isRel;
                                fPtrLayout.valid = true;
                                fIsPointer = true;
                            } else if (u == 0x38 /* Wheel */) {
                                fPtrLayout.hasWheel = true;
                                fPtrLayout.wheelBitOff = (UInt16)fieldOff;
                                fPtrLayout.wheelBitSize = (UInt16)reportSize;
                            }
                        }
                    } else if (usagePage == 0x07 /* Keyboard/Keypad */) {
                        fIsKeyboard = true;
                    }
                }
                bitOff += totalBits;
            }
            /* Main item clears all local state per HID 1.11 §6.2.2.8. */
            localUsageCount = 0;
            hasUsageRange = false;
        }
    }
}

bool EdenXHCIHIDDriver::fetchAndParseReportDescriptor()
{
    if (!fDevice) return false;
    UInt8 descBuf[256];
    bzero(descBuf, sizeof(descBuf));

    IOUSBDevRequest req;
    req.bmRequestType = 0x81; /* IN | Standard | Interface */
    req.bRequest      = kUSBRqGetDescriptor;
    req.wValue        = (0x22U << 8) | 0; /* HID Report Descriptor */
    req.wIndex        = fIfNum;
    req.wLength       = sizeof(descBuf);
    req.pData         = descBuf;
    req.wLenDone      = 0;

    if (fDevice->DeviceRequest(&req) == kIOReturnSuccess && req.wLenDone > 0) {
        parseReportDescriptor(descBuf, req.wLenDone);
        return true;
    }
    return false;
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

    /* Use Boot Protocol only for Boot Keyboards; keep Report Protocol for
     * tablets/mice so QEMU usb-tablet 16-bit absolute coordinates work. */
    if (fIsKeyboard && fSubClass == 1 && fProtocol == 1) {
        IOUSBDevRequest protoReq;
        protoReq.bmRequestType = 0x21;
        protoReq.bRequest      = kHIDRqSetProtocol;
        protoReq.wValue        = kHIDBootProtocolValue;
        protoReq.wIndex        = fIfNum;
        protoReq.wLength       = 0;
        protoReq.pData         = NULL;
        fDevice->DeviceRequest(&protoReq);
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
     * IOHIDEventService, matching EdenVirtIOHID's exact IOHIDFamily contract. */
    {
        OSDictionary *pair = OSDictionary::withCapacity(4);
        OSArray *pairs = OSArray::withCapacity(1);
        if (pair && pairs) {
            pair->setObject(kIOHIDDeviceUsagePageKey,
                OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32));
            pair->setObject(kIOHIDDeviceUsageKey,
                OSNumber::withNumber(fIsKeyboard ? (uint64_t)kHIDUsage_GD_Keyboard
                                                 : (uint64_t)kHIDUsage_GD_Mouse, 32));
            pairs->setObject(pair);
            setProperty(kIOHIDDeviceUsagePairsKey, pairs);
        }
        OSSafeReleaseNULL(pair);
        OSSafeReleaseNULL(pairs);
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
        XHCI_HID_Log("IOHIDEventService keyboard published vid=%04x pid=%04x prod='%s' ep=%u(%u)",
                     vid, pid, prodStr, fIntrPipe->GetEndpointNumber(), fMaxPktSize);
    } else if (fIsPointer) {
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
        XHCI_HID_Log("IOHIDEventService pointing (%s) published vid=%04x pid=%04x prod='%s' ep=%u(%u) max=(%d,%d)",
                     fPtrLayout.isAbsolute ? "tablet" : "mouse",
                     vid, pid, prodStr, fIntrPipe->GetEndpointNumber(), fMaxPktSize,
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
    if (fInterface && fInterface->isOpen(this))
        fInterface->close(this);
    super::stop(provider);
}

bool EdenXHCIHIDDriver::willTerminate(IOService *provider, IOOptionBits options)
{
    fPollRunning = false;
    return super::willTerminate(provider, options);
}

void EdenXHCIHIDDriver::handleKeyboardReport(const UInt8 *data, UInt32 len)
{
    if (len < 8) return;
    UInt8 mod = data[0];
    const UInt8 *keys = data + 2;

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
    if (keys[0] == 0x01) return;

    /* Key-up for any key in fPrevKeys not in keys. */
    for (int i = 0; i < 6; i++) {
        UInt8 k = fPrevKeys[i];
        if (k < 4) continue;
        bool stillDown = false;
        for (int j = 0; j < 6; j++) if (keys[j] == k) { stillDown = true; break; }
        if (!stillDown) {
#if RAVYN_W2_MODERN_HID
            if (fKeyboardService) fKeyboardService->postHidKey(k, false);
#endif
        }
    }

    /* Key-down for any key in keys not in fPrevKeys. */
    for (int i = 0; i < 6; i++) {
        UInt8 k = keys[i];
        if (k < 4) continue;
        bool wasDown = false;
        for (int j = 0; j < 6; j++) if (fPrevKeys[j] == k) { wasDown = true; break; }
        if (!wasDown) {
#if RAVYN_W2_MODERN_HID
            if (fKeyboardService) fKeyboardService->postHidKey(k, true);
#endif
        }
    }
    bcopy(keys, fPrevKeys, 6);
}

void EdenXHCIHIDDriver::handlePointerReport(const UInt8 *data, UInt32 len)
{
    if (!fPtrLayout.valid || len == 0) return;

    const UInt8 *payload = data;
    UInt32 payloadLen = len;
    if (fPtrLayout.hasReportId) {
        if (data[0] != fPtrLayout.reportId || len < 2) return;
        payload = data + 1;
        payloadLen = len - 1;
    }

    UInt32 buttons = extractUnsignedBits(payload, payloadLen,
                                         fPtrLayout.btnBitOff, fPtrLayout.btnBitCount);
    SInt32 wheel = 0;
    if (fPtrLayout.hasWheel) {
        wheel = extractSignedBits(payload, payloadLen,
                                  fPtrLayout.wheelBitOff, fPtrLayout.wheelBitSize);
    }

    if (fPtrLayout.isAbsolute) {
        SInt32 x = (SInt32)extractUnsignedBits(payload, payloadLen,
                                               fPtrLayout.xBitOff, fPtrLayout.xBitSize);
        SInt32 y = (SInt32)extractUnsignedBits(payload, payloadLen,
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
        SInt32 dx = extractSignedBits(payload, payloadLen,
                                      fPtrLayout.xBitOff, fPtrLayout.xBitSize);
        SInt32 dy = extractSignedBits(payload, payloadLen,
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
            else if (fIsPointer)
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
