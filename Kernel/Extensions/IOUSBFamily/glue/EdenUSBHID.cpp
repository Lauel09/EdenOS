/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * A HID interface in IOHIDFamily: an IOHIDDevice with the report descriptor
 * for HID Manager clients, and below it an IOHIDEventService that turns the
 * decoded reports into keyboard, pointer and scroll events.
 */

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/graphics/IOGraphicsTypes.h>
#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#include "IOHIDDevice.h"
#include <kern/clock.h>

#include "EdenUSBController.h"
#include "eden_usb_dev.h"
#include "eden_usb_hid.h"

class EdenUSBHIDService : public IOHIDEventService
{
    OSDeclareDefaultStructors(EdenUSBHIDService);

public:
    virtual IOReturn setElementValue(UInt32 usagePage, UInt32 usage, UInt32 value)
        APPLE_KEXT_OVERRIDE;
    virtual UInt32 getVendorID() APPLE_KEXT_OVERRIDE;
    virtual UInt32 getProductID() APPLE_KEXT_OVERRIDE;

    void setSource(eden_usb_hid *hid, UInt16 vendor, UInt16 product);
    virtual void free() APPLE_KEXT_OVERRIDE;
    void fillSink(struct eden_hid_sink *sink);

private:
    static void key(void *ctx, uint32_t page, uint32_t usage, int down);
    static void pointer(void *ctx, int absolute, int32_t x, int32_t y,
                        int32_t xmax, int32_t ymax, uint32_t buttons);
    static void scroll(void *ctx, int32_t vertical, int32_t horizontal);

    eden_usb_hid *fHid;
    UInt16 fVendor, fProduct;
    unsigned fLeds;
    uint32_t fButtons;
};

class EdenUSBHIDDevice : public IOHIDDevice
{
    OSDeclareDefaultStructors(EdenUSBHIDDevice);

public:
    bool setSource(eden_usb_hid *hid, const struct eden_usb_hid_info *info);
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn newReportDescriptor(IOMemoryDescriptor **descriptor) const
        APPLE_KEXT_OVERRIDE;
    virtual OSString *newTransportString() const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVendorIDNumber() const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newProductIDNumber() const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVersionNumber() const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newLocationIDNumber() const APPLE_KEXT_OVERRIDE;
    virtual OSString *newProductString() const APPLE_KEXT_OVERRIDE;
    virtual OSString *newSerialNumberString() const APPLE_KEXT_OVERRIDE;
    virtual IOReturn getReport(IOMemoryDescriptor *report, IOHIDReportType type,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setReport(IOMemoryDescriptor *report, IOHIDReportType type,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;

    EdenUSBHIDService *service; /* retained; NULL for other devices */

private:
    eden_usb_hid *fHid;
    struct eden_usb_hid_info fInfo;
};

OSDefineMetaClassAndStructors(EdenUSBHIDService, IOHIDEventService);
OSDefineMetaClassAndStructors(EdenUSBHIDDevice, IOHIDDevice);

void
EdenUSBHIDService::setSource(eden_usb_hid *hid, UInt16 vendor, UInt16 product)
{
    eden_usb_hid_retain(hid);
    fHid = hid;
    fVendor = vendor;
    fProduct = product;
}

void
EdenUSBHIDService::free()
{
    if (fHid != NULL)
        eden_usb_hid_release(fHid);
    fHid = NULL;
    IOHIDEventService::free();
}

UInt32 EdenUSBHIDService::getVendorID() { return fVendor; }
UInt32 EdenUSBHIDService::getProductID() { return fProduct; }

/* IOHIDKeyboard sets the lock LEDs through this. */
IOReturn
EdenUSBHIDService::setElementValue(UInt32 usagePage, UInt32 usage, UInt32 value)
{
    if (usagePage != kHIDPage_LEDs || usage < kHIDUsage_LED_NumLock ||
        usage > kHIDUsage_LED_ScrollLock || fHid == NULL)
        return kIOReturnUnsupported;

    unsigned bit = 1u << (usage - kHIDUsage_LED_NumLock);

    if (value != 0)
        fLeds |= bit;
    else
        fLeds &= ~bit;
    eden_usb_hid_set_leds(fHid, fLeds);
    return kIOReturnSuccess;
}

void
EdenUSBHIDService::key(void *ctx, uint32_t page, uint32_t usage, int down)
{
    AbsoluteTime now;

    clock_get_uptime(reinterpret_cast<uint64_t *>(&now));
    static_cast<EdenUSBHIDService *>(ctx)->dispatchKeyboardEvent(now, page, usage,
        down ? 1 : 0);
}

void
EdenUSBHIDService::pointer(void *ctx, int absolute, int32_t x, int32_t y,
    int32_t xmax, int32_t ymax, uint32_t buttons)
{
    EdenUSBHIDService *self = static_cast<EdenUSBHIDService *>(ctx);
    AbsoluteTime now;

    self->fButtons = buttons;
    clock_get_uptime(reinterpret_cast<uint64_t *>(&now));
    if (!absolute) {
        self->dispatchRelativePointerEvent(now, x, y, buttons);
        return;
    }
    IOGBounds bounds;
    bounds.minx = 0;
    bounds.miny = 0;
    /* IOGBounds holds 16 bits. */
    int shift = 0;
    while ((xmax >> shift) > 0x7fff || (ymax >> shift) > 0x7fff)
        shift++;
    bounds.maxx = (SInt16)(xmax >> shift);
    bounds.maxy = (SInt16)(ymax >> shift);
    self->dispatchAbsolutePointerEvent(now, x >> shift, y >> shift, &bounds,
        buttons, true, 0, 0, 1, 0);
}

void
EdenUSBHIDService::scroll(void *ctx, int32_t vertical, int32_t horizontal)
{
    AbsoluteTime now;

    clock_get_uptime(reinterpret_cast<uint64_t *>(&now));
    static_cast<EdenUSBHIDService *>(ctx)->dispatchScrollWheelEvent(now, vertical,
        horizontal, 0);
}

void
EdenUSBHIDService::fillSink(struct eden_hid_sink *sink)
{
    sink->ctx = this;
    sink->key = &EdenUSBHIDService::key;
    sink->pointer = &EdenUSBHIDService::pointer;
    sink->scroll = &EdenUSBHIDService::scroll;
}

bool
EdenUSBHIDDevice::setSource(eden_usb_hid *hid, const struct eden_usb_hid_info *info)
{
    if (!IOHIDDevice::init(static_cast<OSDictionary *>(NULL)))
        return false;
    eden_usb_hid_retain(hid);
    fHid = hid;
    /* The strings and the descriptor live as long as the handle. */
    fInfo = *info;
    return true;
}

void
EdenUSBHIDDevice::free()
{
    OSSafeReleaseNULL(service);
    if (fHid != NULL)
        eden_usb_hid_release(fHid);
    fHid = NULL;
    IOHIDDevice::free();
}

IOReturn
EdenUSBHIDDevice::newReportDescriptor(IOMemoryDescriptor **descriptor) const
{
    IOBufferMemoryDescriptor *buffer = IOBufferMemoryDescriptor::withBytes(
        fInfo.descriptor, fInfo.descriptor_length, kIODirectionOutIn);

    if (buffer == NULL)
        return kIOReturnNoMemory;
    *descriptor = buffer;
    return kIOReturnSuccess;
}

OSString *EdenUSBHIDDevice::newTransportString() const { return OSString::withCString("USB"); }
OSNumber *EdenUSBHIDDevice::newVendorIDNumber() const { return OSNumber::withNumber(fInfo.vendor, 32); }
OSNumber *EdenUSBHIDDevice::newProductIDNumber() const { return OSNumber::withNumber(fInfo.product, 32); }
OSNumber *EdenUSBHIDDevice::newVersionNumber() const { return OSNumber::withNumber(fInfo.version, 32); }
OSNumber *EdenUSBHIDDevice::newLocationIDNumber() const { return OSNumber::withNumber(fInfo.location_id, 32); }
OSString *EdenUSBHIDDevice::newProductString() const { return OSString::withCString(fInfo.name); }
OSString *EdenUSBHIDDevice::newSerialNumberString() const { return OSString::withCString(fInfo.serial); }

static IOReturn
hidReturn(int error)
{
    switch (error) {
    case EDEN_USB_OK:
        return kIOReturnSuccess;
    case EDEN_USB_NODEV:
        return kIOReturnNoDevice;
    case EDEN_USB_TIMEOUT:
        return kIOReturnTimeout;
    case EDEN_USB_NOMEM:
        return kIOReturnNoMemory;
    case EDEN_USB_INVAL:
        return kIOReturnBadArgument;
    default:
        return kIOReturnIOError;
    }
}

/* The report ID is in the low byte of "options". */
IOReturn
EdenUSBHIDDevice::getReport(IOMemoryDescriptor *report, IOHIDReportType type,
    IOOptionBits options)
{
    if (report == NULL || report->getLength() == 0 || report->getLength() > 0xffff ||
        type >= kIOHIDReportTypeCount)
        return kIOReturnBadArgument;

    UInt16 length = (UInt16)report->getLength();
    uint8_t *bytes = static_cast<uint8_t *>(IOMalloc(length));
    if (bytes == NULL)
        return kIOReturnNoMemory;
    bzero(bytes, length);
    IOReturn status = hidReturn(eden_usb_hid_get_report(fHid,
        (uint8_t)(type + 1), (uint8_t)(options & 0xff), bytes, length));
    if (status == kIOReturnSuccess && report->writeBytes(0, bytes, length) != length)
        status = kIOReturnVMError;
    IOFree(bytes, length);
    return status;
}

IOReturn
EdenUSBHIDDevice::setReport(IOMemoryDescriptor *report, IOHIDReportType type,
    IOOptionBits options)
{
    if (report == NULL || report->getLength() == 0 || report->getLength() > 0xffff ||
        type >= kIOHIDReportTypeCount)
        return kIOReturnBadArgument;

    UInt16 length = (UInt16)report->getLength();
    uint8_t *bytes = static_cast<uint8_t *>(IOMalloc(length));
    if (bytes == NULL)
        return kIOReturnNoMemory;
    IOReturn status = kIOReturnVMError;
    if (report->readBytes(0, bytes, length) == length)
        status = hidReturn(eden_usb_hid_set_report(fHid, (uint8_t)(type + 1),
            (uint8_t)(options & 0xff), bytes, length));
    IOFree(bytes, length);
    return status;
}

extern "C" void *
eden_usb_hid_added(struct eden_usb_hid *hid, const struct eden_usb_hid_info *info)
{
    IOService *bus = static_cast<EdenUSBController *>(info->controller)->usbBus();
    EdenUSBHIDDevice *device = OSTypeAlloc(EdenUSBHIDDevice);

    if (device == NULL || !device->setSource(hid, info)) {
        OSSafeReleaseNULL(device);
        return NULL;
    }
    if (!device->attach(bus)) {
        device->release();
        return NULL;
    }
    if (!device->start(bus)) {
        IOLog("IOUSBFamily: HID device %04x:%04x did not start\n", info->vendor,
            info->product);
        device->detach(bus);
        device->release();
        return NULL;
    }
    device->registerService();

    if (info->kinds != 0) {
        EdenUSBHIDService *service = OSTypeAlloc(EdenUSBHIDService);

        if (service != NULL && service->init(static_cast<OSDictionary *>(NULL))) {
            service->setSource(hid, info->vendor, info->product);
            service->setProperty(kIOHIDTransportKey, "USB");
            service->setProperty(kIOHIDProductKey, info->name);
            if (service->attach(device) && service->start(device)) {
                service->registerService();
                device->service = service;
                service = NULL;
                IOLog("IOUSBFamily: %s %04x:%04x:%s%s%s\n", info->name, info->vendor,
                    info->product,
                    (info->kinds & EDEN_HID_KEYBOARD) != 0 ? " keyboard" : "",
                    (info->kinds & EDEN_HID_POINTER) != 0 ? " pointer" : "",
                    (info->kinds & EDEN_HID_CONSUMER) != 0 ? " media keys" : "");
            } else {
                service->detach(device);
            }
        }
        if (service != NULL) {
            IOLog("IOUSBFamily: no event service for %04x:%04x\n", info->vendor,
                info->product);
            service->release();
        }
    }
    return device;
}

static void
ignoreKey(void *, uint32_t, uint32_t, int)
{
}

static void
ignorePointer(void *, int, int32_t, int32_t, int32_t, int32_t, uint32_t)
{
}

static void
ignoreScroll(void *, int32_t, int32_t)
{
}

extern "C" void
eden_usb_hid_sink(void *nub, struct eden_hid_sink *sink)
{
    EdenUSBHIDDevice *device = static_cast<EdenUSBHIDDevice *>(nub);

    if (device->service != NULL) {
        device->service->fillSink(sink);
        return;
    }
    sink->ctx = NULL;
    sink->key = ignoreKey;
    sink->pointer = ignorePointer;
    sink->scroll = ignoreScroll;
}

extern "C" void
eden_usb_hid_input(void *nub, const uint8_t *report, size_t length)
{
    EdenUSBHIDDevice *device = static_cast<EdenUSBHIDDevice *>(nub);
    IOBufferMemoryDescriptor *buffer = IOBufferMemoryDescriptor::withBytes(report,
        length, kIODirectionOut);

    if (buffer == NULL)
        return;
    device->handleReport(buffer, kIOHIDReportTypeInput);
    buffer->release();
}

extern "C" void
eden_usb_hid_removed(void *nub)
{
    EdenUSBHIDDevice *device = static_cast<EdenUSBHIDDevice *>(nub);

    /* Terminates the event service with it. */
    device->terminate();
    device->release();
}
