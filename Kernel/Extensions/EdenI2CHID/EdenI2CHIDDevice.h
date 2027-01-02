/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * HID over I2C for IOKit.  ihidev.c speaks the protocol; this is the
 * IOHIDDevice that gives IOHIDFamily its descriptor and reports, and the
 * event service that posts the pointer events hidms.c decodes.
 */
#ifndef EDEN_I2C_HID_DEVICE_H
#define EDEN_I2C_HID_DEVICE_H

#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/hid/IOHIDEventService.h>

#include "EdenI2CController.h"
#include "eden_hidptr.h"
#include "ihidev.h"

class EdenI2CHIDPointer : public IOHIDEventService {
    OSDeclareDefaultStructors(EdenI2CHIDPointer);

public:
    void describe(bool absolute, UInt16 vendor, UInt16 product);
    void post(const struct eden_ptr_event &event);
};

class EdenI2CHIDDevice : public IOHIDDevice {
    OSDeclareDefaultStructors(EdenI2CHIDDevice);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setPowerState(unsigned long state, IOService *device) APPLE_KEXT_OVERRIDE;

    virtual IOReturn newReportDescriptor(IOMemoryDescriptor **descriptor) const APPLE_KEXT_OVERRIDE;
    virtual OSString *newTransportString(void) const APPLE_KEXT_OVERRIDE;
    virtual OSString *newProductString(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVendorIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newProductIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVersionNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newLocationIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual IOReturn getReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;

protected:
    virtual bool handleStart(IOService *provider) APPLE_KEXT_OVERRIDE;

private:
    static void input(void *cookie, const u_char *raw, u_int rawLength, int reportID, u_char *data,
                      u_int length);
    static IOReturn powerAction(OSObject *owner, void *on, void *, void *, void *);
    static IOReturn quiesceAction(OSObject *owner, void *, void *, void *, void *);

    void interruptAction(IOInterruptEventSource *source, int count);
    void timerAction(IOTimerEventSource *source);
    bool attachSources(IOService *provider);
    void publishPointer(void);
    void startInput(void);

    EdenI2CDevice *fBus;
    struct ihidev_softc fHid;
    struct eden_hidptr fPointerState;
    EdenI2CHIDPointer *fPointer;
    IOWorkLoop *fLoop;
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource *fTimer;
    UInt32 fEmptyInterrupts;
    UInt32 fQuietPolls;
    bool fAttached;
    bool fStopped;
    bool fSuspended;
};

#endif
