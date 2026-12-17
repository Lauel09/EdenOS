/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenXHCIHID.h - USB HID (Boot/Report protocol) driver for EdenXHCIPort.
 * Matches IOUSBInterface (bInterfaceClass == 3) and publishes live
 * IOHIDEventService nubs (keyboard + tablet/mouse) into IOHIDFamily / hidd
 * (com.apple.iohideventsystem) identically to EdenVirtIOHID.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _RAVYN_XHCI_HID_H
#define _RAVYN_XHCI_HID_H

#include <IOKit/IOService.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/usb/IOUSBInterface.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBPipe.h>

#if RAVYN_W2_MODERN_HID
#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#include <IOKit/hid/IOHIDKeys.h>
#endif

#if RAVYN_W2_MODERN_HID
class EdenXHCIKeyboardService : public IOHIDEventService
{
    OSDeclareDefaultStructors(EdenXHCIKeyboardService);
public:
    bool init(OSDictionary *dict = 0) override;
    void setIdentity(UInt16 vid, UInt16 pid, const char *mfg, const char *prod);
    void postHidKey(UInt8 usage, bool down);
};

class EdenXHCIPointingService : public IOHIDEventService
{
    OSDeclareDefaultStructors(EdenXHCIPointingService);
    SInt32 _x, _y;
    UInt32 _buttons;
    bool   _isRelative;
public:
    bool init(OSDictionary *dict = 0) override;
    void setIdentity(UInt16 vid, UInt16 pid, const char *mfg, const char *prod, bool relative);
    void postAbsolute(SInt32 x, SInt32 y, SInt32 maxX, SInt32 maxY, UInt32 buttons);
    void postRelative(SInt32 dx, SInt32 dy, UInt32 buttons);
    void postWheel(SInt32 dz);
};
#endif

struct RavynHIDPointerLayout {
    bool   valid;
    bool   hasReportId;
    UInt8  reportId;
    bool   isAbsolute;
    UInt16 btnBitOff;
    UInt16 btnBitCount;
    UInt16 xBitOff;
    UInt16 xBitSize;
    SInt32 xLogMin;
    SInt32 xLogMax;
    UInt16 yBitOff;
    UInt16 yBitSize;
    SInt32 yLogMin;
    SInt32 yLogMax;
    bool   hasWheel;
    UInt16 wheelBitOff;
    UInt16 wheelBitSize;
};

class EdenXHCIHIDDriver : public IOService
{
    OSDeclareDefaultStructors(EdenXHCIHIDDriver);

public:
    bool init(OSDictionary *propTable = 0) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    bool willTerminate(IOService *provider, IOOptionBits options) override;
    void free() override;

private:
    IOUSBInterface           *fInterface;
    IOUSBDevice              *fDevice;
    IOUSBPipe                *fIntrPipe;
    IOBufferMemoryDescriptor *fReportBuf;
    UInt16                    fMaxPktSize;
    UInt8                     fIfNum;
    UInt8                     fSubClass;
    UInt8                     fProtocol;

    bool                      fIsKeyboard;
    bool                      fIsPointer;
    RavynHIDPointerLayout     fPtrLayout;

    UInt8                     fPrevMod;
    UInt8                     fPrevKeys[6];
    UInt32                    fPrevButtons;
    SInt32                    fPrevX;
    SInt32                    fPrevY;

    volatile bool             fPollRunning;

#if RAVYN_W2_MODERN_HID
    EdenXHCIKeyboardService *fKeyboardService;
    EdenXHCIPointingService *fPointingService;
#endif

    bool fetchAndParseReportDescriptor();
    void parseReportDescriptor(const UInt8 *desc, UInt32 len);
    void handleKeyboardReport(const UInt8 *data, UInt32 len);
    void handlePointerReport(const UInt8 *data, UInt32 len);

    static void pollThreadEntry(void *arg, wait_result_t waitResult);
    void pollLoop();
};

#endif /* _RAVYN_XHCI_HID_H */
