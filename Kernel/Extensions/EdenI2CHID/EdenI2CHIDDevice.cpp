/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <pexpert/pexpert.h>

#include "EdenI2CHIDDevice.h"

/*
 * OpenBSD ihidev polls at 10 ms while a device reports and 200 ms once it is
 * quiet.  200 ms can miss a tap, and one empty read between two reports of a
 * moving finger would stall the pointer, so idle polling is faster here and
 * starts only after half a second of silence.
 */
#define FAST_POLL_MS    10
#define SLOW_POLL_MS    40
#define QUIET_POLLS     50
/* an interrupt line that keeps firing with nothing to read is wired wrong */
#define MAX_EMPTY_INTERRUPTS 200

extern "C" void *
eden_ihid_alloc(size_t size)
{
    void *p = IOMalloc(size);

    if (p != NULL) {
        bzero(p, size);
    }
    return p;
}

extern "C" void
eden_ihid_free(void *p, size_t size)
{
    IOFree(p, size);
}

extern "C" void
eden_ihid_sleep(unsigned int ms)
{
    IOSleep(ms);
}

extern "C" void
eden_ihid_log(const char *format, ...)
{
    va_list ap;

    va_start(ap, format);
    IOLogv(format, ap);
    va_end(ap);
}

#define super IOHIDEventService
OSDefineMetaClassAndStructors(EdenI2CHIDPointer, IOHIDEventService);

void
EdenI2CHIDPointer::describe(bool absolute, UInt16 vendor, UInt16 product)
{
    setProperty(kIOHIDDeviceUsagePageKey,
                (uint64_t)(absolute ? kHIDPage_Digitizer : kHIDPage_GenericDesktop), 32);
    setProperty(kIOHIDDeviceUsageKey,
                (uint64_t)(absolute ? kHIDUsage_Dig_TouchScreen : kHIDUsage_GD_Mouse), 32);
    setProperty(kIOHIDTransportKey, "I2C");
    setProperty(kIOHIDProductKey, absolute ? "I2C Touchscreen" : "I2C Touchpad");
    setProperty(kIOHIDVendorIDKey, (uint64_t)vendor, 32);
    setProperty(kIOHIDProductIDKey, (uint64_t)product, 32);
}

void
EdenI2CHIDPointer::post(const struct eden_ptr_event &event)
{
    AbsoluteTime now;

    clock_get_uptime((uint64_t *)&now);
    if (event.absolute) {
        IOGBounds bounds = { 0, EDEN_HIDPTR_ABS_MAX, 0, EDEN_HIDPTR_ABS_MAX };
        dispatchAbsolutePointerEvent(now, event.x, event.y, &bounds, event.buttons, true, 0, 0, 1, 0);
    } else {
        dispatchRelativePointerEvent(now, event.dx, event.dy, event.buttons);
    }
    if (event.scroll_v != 0 || event.scroll_h != 0) {
        dispatchScrollWheelEvent(now, event.scroll_v, event.scroll_h, 0);
    }
}

#undef super
#define super IOHIDDevice
OSDefineMetaClassAndStructors(EdenI2CHIDDevice, IOHIDDevice);

/* IOHIDDevice::start() runs this before it asks for the report descriptor */
bool
EdenI2CHIDDevice::handleStart(IOService *provider)
{
    if (!super::handleStart(provider)) {
        return false;
    }
    fBus = OSDynamicCast(EdenI2CDevice, provider);
    if (fBus == NULL || fBus->tag() == NULL) {
        return false;
    }
    OSData *address = OSDynamicCast(OSData, fBus->getProperty("hid-descr-addr"));

    snprintf(fHid.sc_name, sizeof(fHid.sc_name), "ihidev-%02x", fBus->address());
    fHid.sc_tag = fBus->tag();
    fHid.sc_addr = fBus->address();
    fHid.sc_hid_desc_addr = address != NULL && address->getLength() >= sizeof(UInt32)
                                ? *(const UInt32 *)address->getBytesNoCopy() : 1;
    fHid.sc_cookie = this;
    fHid.sc_input = &EdenI2CHIDDevice::input;
    if (ihidev_attach(&fHid) != 0) {
        return false;
    }
    fAttached = true;
    setProperty("HIDDefaultBehavior", kOSBooleanTrue);
    return true;
}

/* A device with an Interrupt() resource is read when it asks, others are polled */
bool
EdenI2CHIDDevice::attachSources(IOService *provider)
{
    UInt32 forcePoll = 0;

    /* transfers sleep, so they get a work loop that nothing else waits on */
    fLoop = IOWorkLoop::workLoop();
    if (fLoop == NULL) {
        return false;
    }
    fTimer = IOTimerEventSource::timerEventSource(
        this, OSMemberFunctionCast(IOTimerEventSource::Action, this, &EdenI2CHIDDevice::timerAction));
    if (fTimer == NULL || fLoop->addEventSource(fTimer) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fTimer);
        return false;
    }
    PE_parse_boot_argn("eden_i2chid_poll", &forcePoll, sizeof(forcePoll));
    if (forcePoll == 0 && provider->getProperty(gIOInterruptControllersKey) != NULL) {
        fInterrupt = IOInterruptEventSource::interruptEventSource(
            this,
            OSMemberFunctionCast(IOInterruptEventSource::Action, this, &EdenI2CHIDDevice::interruptAction),
            provider, 0);
        if (fInterrupt != NULL && fLoop->addEventSource(fInterrupt) != kIOReturnSuccess) {
            OSSafeReleaseNULL(fInterrupt);
        }
    }
    fHid.sc_poll = fInterrupt == NULL;
    return true;
}

void
EdenI2CHIDDevice::publishPointer(void)
{
    if (eden_hidptr_setup(&fPointerState, fHid.sc_name, fHid.sc_report, fHid.sc_reportlen,
                          fHid.sc_nrepid) == 0) {
        return;
    }
    EdenI2CHIDPointer *pointer = OSTypeAlloc(EdenI2CHIDPointer);
    if (pointer == NULL || !pointer->init()) {
        OSSafeReleaseNULL(pointer);
        return;
    }
    pointer->describe(eden_hidptr_absolute(&fPointerState),
                      OSSwapLittleToHostInt16(fHid.hid_desc.wVendorID),
                      OSSwapLittleToHostInt16(fHid.hid_desc.wProductID));
    if (!pointer->attach(this)) {
        pointer->release();
        return;
    }
    if (!pointer->start(this)) {
        pointer->detach(this);
        pointer->release();
        return;
    }
    fPointer = pointer;
    fPointer->registerService();
}

void
EdenI2CHIDDevice::startInput(void)
{
    if (!fHid.sc_poll) {
        fInterrupt->enable();
    } else {
        fQuietPolls = 0;
        fTimer->setTimeoutMS(FAST_POLL_MS);
    }
}

bool
EdenI2CHIDDevice::start(IOService *provider)
{
    if (!super::start(provider)) {
        if (fAttached) {
            ihidev_detach(&fHid);
        }
        return false;
    }
    if (!attachSources(provider)) {
        ihidev_detach(&fHid);
        super::stop(provider);
        return false;
    }
    publishPointer();
    startInput();

    static IOPMPowerState states[] = {
        { kIOPMPowerStateVersion1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        { kIOPMPowerStateVersion1, kIOPMPowerOn | kIOPMDeviceUsable, kIOPMPowerOn, kIOPMPowerOn,
          0, 0, 0, 0, 0, 0, 0, 0 },
    };
    PMinit();
    provider->joinPMtree(this);
    registerPowerDriver(this, states, 2);
    makeUsable();

    IOLog("%s: vendor 0x%x product 0x%x, %s, %s\n", fHid.sc_name,
          OSSwapLittleToHostInt16(fHid.hid_desc.wVendorID),
          OSSwapLittleToHostInt16(fHid.hid_desc.wProductID),
          fInterrupt != NULL ? "interrupt" : "polling",
          fPointer == NULL ? "no pointer" :
          eden_hidptr_absolute(&fPointerState) ? "absolute pointer" : "relative pointer");
    return true;
}

void
EdenI2CHIDDevice::input(void *cookie, const u_char *raw, u_int rawLength, int reportID,
                        u_char *data, u_int length)
{
    EdenI2CHIDDevice *self = (EdenI2CHIDDevice *)cookie;
    struct eden_ptr_event event;

    if (raw != NULL) {
        IOBufferMemoryDescriptor *report = IOBufferMemoryDescriptor::withBytes(raw, rawLength,
                                                                               kIODirectionNone);
        if (report != NULL) {
            self->handleReport(report, kIOHIDReportTypeInput);
            report->release();
        }
    } else if (!eden_hidptr_absolute(&self->fPointerState)) {
        /* a mouse reports changes only: silence does not release its buttons */
        return;
    }
    if (self->fPointer != NULL &&
        eden_hidptr_input(&self->fPointerState, reportID, data, length, &event)) {
        self->fPointer->post(event);
    }
}

void
EdenI2CHIDDevice::interruptAction(IOInterruptEventSource *source, int)
{
    if (fStopped || fSuspended) {
        return;
    }
    if (ihidev_intr(&fHid)) {
        fEmptyInterrupts = 0;
    } else if (++fEmptyInterrupts >= MAX_EMPTY_INTERRUPTS) {
        IOLog("%s: interrupt without reports, polling instead\n", fHid.sc_name);
        source->disable();
        fHid.sc_poll = 1;
        startInput();
    }
}

void
EdenI2CHIDDevice::timerAction(IOTimerEventSource *source)
{
    if (fStopped || fSuspended) {
        return;
    }
    if (ihidev_intr(&fHid) && fHid.sc_fastpoll) {
        fQuietPolls = 0;
    } else if (fQuietPolls < QUIET_POLLS) {
        fQuietPolls++;
    }
    source->setTimeoutMS(fQuietPolls < QUIET_POLLS ? FAST_POLL_MS : SLOW_POLL_MS);
}

IOReturn
EdenI2CHIDDevice::powerAction(OSObject *owner, void *on, void *, void *, void *)
{
    EdenI2CHIDDevice *self = (EdenI2CHIDDevice *)owner;

    if (self->fStopped) {
        return kIOReturnSuccess;
    }
    if (on == NULL && !self->fSuspended) {
        self->fSuspended = true;
        self->fTimer->cancelTimeout();
        if (self->fInterrupt != NULL) {
            self->fInterrupt->disable();
        }
        ihidev_suspend(&self->fHid);
    } else if (on != NULL && self->fSuspended) {
        ihidev_resume(&self->fHid);
        self->fSuspended = false;
        self->startInput();
    }
    return kIOReturnSuccess;
}

IOReturn
EdenI2CHIDDevice::setPowerState(unsigned long state, IOService *)
{
    if (fLoop != NULL) {
        fLoop->runAction(&EdenI2CHIDDevice::powerAction, this, (void *)(uintptr_t)state);
    }
    return IOPMAckImplied;
}

IOReturn
EdenI2CHIDDevice::quiesceAction(OSObject *owner, void *, void *, void *, void *)
{
    EdenI2CHIDDevice *self = (EdenI2CHIDDevice *)owner;

    self->fStopped = true;
    self->fTimer->cancelTimeout();
    if (self->fInterrupt != NULL) {
        self->fInterrupt->disable();
    }
    return kIOReturnSuccess;
}

/* IOKit terminates the pointer service, a client of this one, before this */
void
EdenI2CHIDDevice::stop(IOService *provider)
{
    PMstop();
    if (fLoop != NULL) {
        fLoop->runAction(&EdenI2CHIDDevice::quiesceAction, this);
        if (fInterrupt != NULL) {
            fLoop->removeEventSource(fInterrupt);
        }
        fLoop->removeEventSource(fTimer);
        ihidev_detach(&fHid);
    }
    super::stop(provider);
}

void
EdenI2CHIDDevice::free(void)
{
    OSSafeReleaseNULL(fPointer);
    OSSafeReleaseNULL(fInterrupt);
    OSSafeReleaseNULL(fTimer);
    OSSafeReleaseNULL(fLoop);
    ihidev_free(&fHid);
    super::free();
}

IOReturn
EdenI2CHIDDevice::newReportDescriptor(IOMemoryDescriptor **descriptor) const
{
    if (fHid.sc_report == NULL) {
        return kIOReturnNotReady;
    }
    *descriptor = IOBufferMemoryDescriptor::withBytes(fHid.sc_report, fHid.sc_reportlen,
                                                      kIODirectionNone);
    return *descriptor != NULL ? kIOReturnSuccess : kIOReturnNoMemory;
}

OSString *
EdenI2CHIDDevice::newTransportString(void) const
{
    return OSString::withCString("I2C");
}

OSString *
EdenI2CHIDDevice::newProductString(void) const
{
    return OSString::withCString("I2C HID");
}

OSNumber *
EdenI2CHIDDevice::newVendorIDNumber(void) const
{
    return OSNumber::withNumber(OSSwapLittleToHostInt16(fHid.hid_desc.wVendorID), 32);
}

OSNumber *
EdenI2CHIDDevice::newProductIDNumber(void) const
{
    return OSNumber::withNumber(OSSwapLittleToHostInt16(fHid.hid_desc.wProductID), 32);
}

OSNumber *
EdenI2CHIDDevice::newVersionNumber(void) const
{
    return OSNumber::withNumber(OSSwapLittleToHostInt16(fHid.hid_desc.wVersionID), 32);
}

/* two controllers may carry a device at the same address */
OSNumber *
EdenI2CHIDDevice::newLocationIDNumber(void) const
{
    IOService *controller = fBus != NULL ? fBus->getProvider() : NULL;
    UInt32 bus = controller != NULL ? (UInt32)controller->getRegistryEntryID() : 0;

    return OSNumber::withNumber((bus << 8) | (UInt32)fHid.sc_addr, 32);
}

/* IOKit puts a numbered report's ID in its first byte; ihidev does not */
IOReturn
EdenI2CHIDDevice::getReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                            IOOptionBits options)
{
    UInt8 id = (UInt8)(options & 0xff);
    UInt32 prefix = id != 0 ? 1 : 0;

    if (report == NULL || (UInt32)reportType > kIOHIDReportTypeFeature) {
        return kIOReturnBadArgument;
    }
    IOByteCount size = report->getLength();
    if (size <= prefix || size > IHIDEV_MAX_REPORT) {
        return kIOReturnBadArgument;
    }
    if (fHid.sc_report == NULL || fSuspended || fStopped) {
        return kIOReturnNotReady;
    }
    UInt8 *bytes = (UInt8 *)eden_ihid_alloc(size);
    if (bytes == NULL) {
        return kIOReturnNoMemory;
    }
    u_int length = (u_int)size - prefix;
    IOReturn result = kIOReturnIOError;

    bytes[0] = id;
    if (ihidev_get_report(&fHid, (int)reportType + 1, id, bytes + prefix, &length) == 0) {
        report->writeBytes(0, bytes, length + prefix);
        result = kIOReturnSuccess;
    }
    IOFree(bytes, size);
    return result;
}

IOReturn
EdenI2CHIDDevice::setReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                            IOOptionBits options)
{
    UInt8 id = (UInt8)(options & 0xff);

    if (report == NULL || (UInt32)reportType > kIOHIDReportTypeFeature) {
        return kIOReturnBadArgument;
    }
    IOByteCount size = report->getLength();
    if (size == 0 || size > IHIDEV_MAX_REPORT) {
        return kIOReturnBadArgument;
    }
    if (fHid.sc_report == NULL || fSuspended || fStopped) {
        return kIOReturnNotReady;
    }
    UInt8 *bytes = (UInt8 *)eden_ihid_alloc(size);
    if (bytes == NULL) {
        return kIOReturnNoMemory;
    }
    report->readBytes(0, bytes, size);
    UInt32 skip = id != 0 && bytes[0] == id ? 1 : 0;
    IOReturn result = ihidev_set_report(&fHid, (int)reportType + 1, id, bytes + skip,
                                        (u_int)size - skip) == 0 ? kIOReturnSuccess : kIOReturnIOError;
    IOFree(bytes, size);
    return result;
}
