// Copyright (c) 2026 TheNightmanCodeth, SPDX-License-Identifier: MIT
// HID over I2C, from the Microsoft HID over I2C Protocol Specification 1.0
#include "PDI2CHIDDevice.h"
#include "IOKit/IOReturn.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/clock.h>
#include <pexpert/pexpert.h>

#define super IOHIDEventService
OSDefineMetaClassAndStructors(PDI2CHIDPointerService, IOHIDEventService);

bool
PDI2CHIDPointerService::init(OSDictionary *dict)
{
    if (!super::init(dict)) {
        return false;
    }
    setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
    setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Mouse, 32);
    setProperty(kIOHIDTransportKey, "I2C");
    setProperty(kIOHIDProductKey, "I2C Touchpad");
    setProperty(kIOHIDManufacturerKey, "I2C");
    return true;
}

void
PDI2CHIDPointerService::setIdentity(UInt16 vid, UInt16 pid)
{
    setProperty(kIOHIDVendorIDKey, (uint64_t)vid, 32);
    setProperty(kIOHIDProductIDKey, (uint64_t)pid, 32);
}

void
PDI2CHIDPointerService::postRelative(SInt32 dx, SInt32 dy, UInt32 buttons)
{
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchRelativePointerEvent(now, dx, dy, buttons);
}

void
PDI2CHIDPointerService::postWheel(SInt32 dz)
{
    if (dz == 0) {
        return;
    }
    AbsoluteTime now;
    clock_get_uptime((uint64_t *)&now);
    dispatchScrollWheelEvent(now, dz, 0, 0);
}
#undef super

#define super IOHIDDevice
OSDefineMetaClassAndStructors(PDI2CHIDDevice, IOHIDDevice);

#define HID_DESC_LENGTH         30
#define HID_OP_RESET            0x01
#define HID_OP_GET_REPORT       0x02
#define HID_OP_SET_REPORT       0x03
#define HID_OP_SET_POWER        0x08
#define HID_POWER_ON            0x00
#define POLL_INTERVAL_MS        8       // 125 Hz active
#define POLL_INTERVAL_MAX_MS    100     // 10 Hz idle backoff
#define POLL_IDLE_BACKOFF_TICKS 16      // ~128 ms quiet before stepping down
#define REPORTS_LOGGED          8       // then quiet. the console may be the only readout
#define DRAIN_MAX               8       // input reads per interrupt
#define CONTROLLER_WAIT_NS      (5ULL * 1000 * 1000 * 1000)

// Wait for IOInterruptControllers with a deadline (CONTROLLER_WAIT_NS)
static bool
interruptControllerReady(IOService *provider)
{
    OSArray *names = OSDynamicCast(OSArray, provider->getProperty("IOInterruptControllers"));
    OSString *name = names != NULL ? OSDynamicCast(OSString, names->getObject(0)) : NULL;
    OSDictionary *match;
    IOService *found = NULL;

    if (name == NULL) {
        return false;
    }
    match = IOService::resourceMatching(name);
    if (match != NULL) {
        found = IOService::waitForMatchingService(match, CONTROLLER_WAIT_NS);
        match->release();
    }
    if (found == NULL) {
        IOLog("PDI2CHID: interrupt controller %s never appeared\n", name->getCStringNoCopy());
        return false;
    }
    found->release();
    return true;
}

static UInt32
nodeU32(IORegistryEntry *entry, const char *key, UInt32 dflt)
{
    OSData *d = OSDynamicCast(OSData, entry->getProperty(key));
    return (d != NULL && d->getLength() >= sizeof(UInt32)) ? *(const UInt32 *)d->getBytesNoCopy() : dflt;
}

IOReturn
PDI2CHIDDevice::command(UInt8 opcode, UInt8 arg)
{
    UInt8 cmd[4] = { (UInt8)fCommandRegister, (UInt8)(fCommandRegister >> 8), arg, opcode };
    return fBus->transfer(cmd, sizeof(cmd), NULL, 0);
}

// Runs before IOHIDDevice::start() asks for the report descriptor. Read both then power
// the device on and reset it
bool
PDI2CHIDDevice::handleStart(IOService *provider)
{
    UInt8 d[HID_DESC_LENGTH], reg[2];
    UInt16 descRegister, rdescLength, rdescRegister;
    IOReturn r;

    if (!super::handleStart(provider)) {
        return false;
    }
    fBus = OSDynamicCast(PDI2CDevice, provider);
    if (fBus == NULL) {
        return false;
    }

    descRegister = (UInt16)nodeU32(fBus, "hid-descr-addr", 1);
    reg[0] = (UInt8)descRegister;
    reg[1] = (UInt8)(descRegister >> 8);
    r = fBus->transfer(reg, sizeof(reg), d, sizeof(d), kPDI2CTransferQuiet);
    if (r == kIOReturnNotResponding) {
        // a declared device that is not fitted
        return false;
    }
    if (r != kIOReturnSuccess) {
        IOLog("PDI2CHID: 0x%02x HID descriptor read failed (0x%x)\n", fBus->address(), r);
        return false;
    }

    pd_i2c_hid_desc_t desc;
    // something that ACKs and returns anything else is not an I2C-HID device
    if (!pd_i2c_hid_parse_desc(d, &desc)) {
        return false;
    }
    rdescLength = desc.rdesc_length;
    rdescRegister = desc.rdesc_register;
    fMaxInput = desc.max_input;
    fCommandRegister = desc.command_register;
    fDataRegister = desc.data_register;
    fVendorID = desc.vendor_id;
    fProductID = desc.product_id;
    fVersionID = desc.version_id;

    UInt8 *buf = (UInt8 *)IOMalloc(rdescLength);
    if (buf == NULL) {
        return false;
    }
    reg[0] = (UInt8)rdescRegister;
    reg[1] = (UInt8)(rdescRegister >> 8);
    r = fBus->transfer(reg, sizeof(reg), buf, rdescLength);
    if (r == kIOReturnSuccess) {
        fDescriptor = OSData::withBytes(buf, rdescLength);
    }
    IOFree(buf, rdescLength);
    if (fDescriptor == NULL) {
        IOLog("PDI2CHID: 0x%02x report descriptor read failed (0x%x)\n", fBus->address(), r);
        return false;
    }

    // the end of the reset is a zero-length input report, skipped like any idle read
    IOReturn rp = command(HID_OP_SET_POWER, HID_POWER_ON);
    IOSleep(2);
    IOReturn rr = command(HID_OP_RESET, 0);
    IOSleep(20);
    if (rp != kIOReturnSuccess || rr != kIOReturnSuccess) {
        IOLog("PDI2CHID: 0x%02x power/reset 0x%x/0x%x\n", fBus->address(), rp, rr);
    }

    // IOHIDEventDriver personalities only match transports that publish this
    setProperty("HIDDefaultBehavior", kOSBooleanTrue);
    return true;
}

// input starts once IOHIDDevice is up, so no report races the parse of the descriptor
bool
PDI2CHIDDevice::start(IOService *provider)
{
    IOWorkLoop *wl;
    UInt32 forcePoll = 0;

    if (!super::start(provider)) {
        if (fDescriptor != NULL) {
            IOLog("PDI2CHID: 0x%02x IOHIDDevice start failed\n", fBus->address());
        }
        return false;
    }
    wl = getWorkLoop();
    if (wl == NULL) {
        return false;
    }

    if (fDescriptor != NULL) {
        pd_i2c_hid_parse_rdesc((const uint8_t *)fDescriptor->getBytesNoCopy(),
                               fDescriptor->getLength(), &fPtrLayout);
        if (fPtrLayout.has_mouse || fPtrLayout.has_touch) {
            OSDictionary *pair = OSDictionary::withCapacity(2);
            OSArray *pairs = OSArray::withCapacity(1);
            if (pair && pairs) {
                OSNumber *page = OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32);
                OSNumber *usage = OSNumber::withNumber((uint64_t)kHIDUsage_GD_Mouse, 32);
                if (page && usage) {
                    pair->setObject(kIOHIDDeviceUsagePageKey, page);
                    pair->setObject(kIOHIDDeviceUsageKey, usage);
                    pairs->setObject(pair);
                    setProperty(kIOHIDDeviceUsagePairsKey, pairs);
                }
                OSSafeReleaseNULL(page);
                OSSafeReleaseNULL(usage);
            }
            OSSafeReleaseNULL(pair);
            OSSafeReleaseNULL(pairs);

            fPointerService = new PDI2CHIDPointerService;
            if (fPointerService && fPointerService->init()) {
                fPointerService->setIdentity(fVendorID, fProductID);
                if (fPointerService->attach(this) && fPointerService->start(this)) {
                    fPointerService->registerService();
                    IOLog("PDI2CHID: 0x%02x published IOHIDEventService (mouse=%d id=%u, touch=%d id=%u)\n",
                          fBus->address(), fPtrLayout.has_mouse ? 1 : 0, fPtrLayout.mouse_report_id,
                          fPtrLayout.has_touch ? 1 : 0, fPtrLayout.touch_report_id);
                } else {
                    fPointerService->detach(this);
                    OSSafeReleaseNULL(fPointerService);
                }
            } else {
                OSSafeReleaseNULL(fPointerService);
            }
        }
    }

    PE_parse_boot_argn("pdi2chid_poll", &forcePoll, sizeof(forcePoll));

    // read when the device pulls its interrupt line. The nub has one
    // only when its node has interrupts and an interrupt controller resolves them
    if (!forcePoll && interruptControllerReady(provider)) {
        fInterrupt = IOInterruptEventSource::interruptEventSource(this, &PDI2CHIDDevice::interruptAction,
                                                                  provider, 0);
    }
    if (fInterrupt != NULL && wl->addEventSource(fInterrupt) == kIOReturnSuccess) {
        fInterrupt->enable();
        return true;
    }
    OSSafeReleaseNULL(fInterrupt);

    // Fallback to polling only works if the device answers an idle read with a zero-length
    // report, which the spec does not promise (observed x13s elan devices do)
    fTimer = IOTimerEventSource::timerEventSource(this, &PDI2CHIDDevice::timerAction);
    if (fTimer == NULL || wl->addEventSource(fTimer) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fTimer);
        return false;
    }
    fPollIntervalMs = POLL_INTERVAL_MS;
    fIdlePolls = 0;
    fTimer->setTimeoutMS(fPollIntervalMs);
    IOLog("PDI2CHID: Interrupt setup failed. Fallback to adaptive polling (%u-%u ms)\n",
          POLL_INTERVAL_MS, POLL_INTERVAL_MAX_MS);
    return true;
}

void
PDI2CHIDDevice::stop(IOService *provider)
{
    IOWorkLoop *wl = getWorkLoop();

    if (fTimer != NULL) {
        fTimer->cancelTimeout();
        if (wl != NULL) {
            wl->removeEventSource(fTimer);
        }
    }
    if (fInterrupt != NULL) {
        fInterrupt->disable();
        if (wl != NULL) {
            wl->removeEventSource(fInterrupt);
        }
    }
    if (fPointerService != NULL) {
        fPointerService->stop(this);
        fPointerService->detach(this);
        OSSafeReleaseNULL(fPointerService);
    }
    super::stop(provider);
}

void PDI2CHIDDevice::free(void)
{
    OSSafeReleaseNULL(fPointerService);
    OSSafeReleaseNULL(fTimer);
    OSSafeReleaseNULL(fInterrupt);
    OSSafeReleaseNULL(fDescriptor);
    super::free();
}

// the device answers {length lo, length hi, report}.
// A length of 2 or less is nothing pending. Returns whether a report came in.
bool
PDI2CHIDDevice::readInput(bool polled)
{
    if (fBus == NULL) {
        return false;
    }
    UInt32 want = pd_i2c_hid_input_read_len(fMaxInput, sizeof(fBuffer));
    UInt32 payloadLen, n;

    if (fBus->transfer(NULL, 0, fBuffer, want, kPDI2CTransferQuiet) != kIOReturnSuccess) {
        return false;
    }
    payloadLen = pd_i2c_hid_input_payload_len(fBuffer, want);
    if (payloadLen == 0) {
        return false;
    }
    n = payloadLen + 2;
    // when polled the same report again is the device repeating itself
    if (polled && n == fLastLength && memcmp(fBuffer, fLast, n) == 0) {
        return false;
    }
    memcpy(fLast, fBuffer, n);
    fLastLength = n;

    // report ID first with 2 byte length stripped
    if (fPointerService != NULL) {
        pd_i2c_hid_ptr_event_t ev = pd_i2c_hid_decode_ptr(&fPtrLayout, fBuffer + 2, payloadLen);
        if (ev.valid) {
            fPointerService->postRelative(ev.dx, ev.dy, ev.buttons);
            if (ev.dz != 0) {
                fPointerService->postWheel(ev.dz);
            }
        }
    }
    IOBufferMemoryDescriptor *md = IOBufferMemoryDescriptor::withBytes(fBuffer + 2, payloadLen, kIODirectionNone);
    if (md != NULL) {
        handleReport(md, kIOHIDReportTypeInput);
        md->release();
    }
    return true;
}

void
PDI2CHIDDevice::interruptAction(OSObject *owner, IOInterruptEventSource *sender, int count)
{
    PDI2CHIDDevice *self = (PDI2CHIDDevice *)owner;

    (void)sender;
    (void)count;
    if (self == NULL) {
        return;
    }
    // a level interrupt stays asserted while reports are pending
    for (int i = 0; i < DRAIN_MAX && self->readInput(false); i++) {
    }
}

void
PDI2CHIDDevice::timerAction(OSObject *owner, IOTimerEventSource *sender)
{
    PDI2CHIDDevice *self = OSDynamicCast(PDI2CHIDDevice, owner);
    if (self == NULL) {
        return;
    }
    if (self->readInput(true)) {
        self->fIdlePolls = 0;
        self->fPollIntervalMs = POLL_INTERVAL_MS;
    } else {
        if (self->fIdlePolls < POLL_IDLE_BACKOFF_TICKS) {
            self->fIdlePolls++;
        } else if (self->fPollIntervalMs < POLL_INTERVAL_MAX_MS) {
            UInt32 next = self->fPollIntervalMs * 2;
            self->fPollIntervalMs = (next > POLL_INTERVAL_MAX_MS) ? POLL_INTERVAL_MAX_MS : next;
        }
    }
    sender->setTimeoutMS(self->fPollIntervalMs);
}

IOReturn
PDI2CHIDDevice::newReportDescriptor(IOMemoryDescriptor **descriptor) const
{
    IOBufferMemoryDescriptor *md;

    if (fDescriptor == NULL) {
        return kIOReturnNotReady;
    }
    md = IOBufferMemoryDescriptor::withBytes(fDescriptor->getBytesNoCopy(), fDescriptor->getLength(),
                                             kIODirectionNone);
    if (md == NULL) {
        return kIOReturnNoMemory;
    }
    *descriptor = md;
    return kIOReturnSuccess;
}

OSString *
PDI2CHIDDevice::newTransportString(void) const
{
    return OSString::withCString("I2C");
}

OSNumber *
PDI2CHIDDevice::newVendorIDNumber(void) const
{
    return OSNumber::withNumber(fVendorID, 32);
}

OSNumber *
PDI2CHIDDevice::newProductIDNumber(void) const
{
    return OSNumber::withNumber(fProductID, 32);
}

OSNumber *
PDI2CHIDDevice::newVersionNumber(void) const
{
    return OSNumber::withNumber(fVersionID, 32);
}

// unique per device on a bus. one bus per machine is all there is so far
OSNumber *
PDI2CHIDDevice::newLocationIDNumber(void) const
{
    return OSNumber::withNumber(0x12c00000u | (fBus != NULL ? fBus->address() : 0), 32);
}

UInt32
PDI2CHIDDevice::reportCommand(UInt8 *buf, UInt8 opcode, IOHIDReportType type, UInt8 id) const
{
    return pd_i2c_hid_encode_report_cmd(buf, fCommandRegister, fDataRegister, opcode, (uint8_t)type, id);
}

IOReturn
PDI2CHIDDevice::getReport(IOMemoryDescriptor *report, IOHIDReportType reportType, IOOptionBits options)
{
    UInt8 cmd[8];
    UInt8 id = (UInt8)(options & 0xff);
    IOByteCount want;
    UInt8 *buf;
    IOReturn r;

    if (fBus == NULL || report == NULL || (UInt32)reportType > kIOHIDReportTypeFeature) {
        return kIOReturnBadArgument;
    }
    want = report->getLength();
    if (want == 0 || want > kMaxReportDescriptor) {
        return kIOReturnBadArgument;
    }
    buf = (UInt8 *)IOMalloc(want + 2);
    if (buf == NULL) {
        return kIOReturnNoMemory;
    }
    r = fBus->transfer(cmd, reportCommand(cmd, HID_OP_GET_REPORT, reportType, id), buf, (UInt32)want + 2);
    if (r == kIOReturnSuccess) {
        // the length counts itself. after that is the report, ID first when it has one
        UInt32 n = pd_i2c_hid_input_payload_len(buf, (size_t)want + 2);
        report->writeBytes(0, buf + 2, n);
    }
    IOFree(buf, want + 2);
    return r;
}

IOReturn
PDI2CHIDDevice::setReport(IOMemoryDescriptor *report, IOHIDReportType reportType, IOOptionBits options)
{
    UInt8 buf[PD_I2C_HID_SET_REPORT_BUF];
    UInt8 id = (UInt8)(options & 0xff);
    IOByteCount len;
    UInt32 n;

    if (fBus == NULL || report == NULL || (UInt32)reportType > kIOHIDReportTypeFeature) {
        return kIOReturnBadArgument;
    }
    len = report->getLength();
    n = reportCommand(buf, HID_OP_SET_REPORT, reportType, id);
    // one write of command, data register, length and report
    if (!pd_i2c_hid_set_report_fits(n, (size_t)len, sizeof(buf))) {
        return kIOReturnUnsupported;
    }
    buf[n++] = (UInt8)(len + 2);
    buf[n++] = (UInt8)((len + 2) >> 8);
    report->readBytes(0, buf + n, len);
    n += (UInt32)len;
    return fBus->transfer(buf, n, NULL, 0);
}
