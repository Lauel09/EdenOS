/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * IOUSBController and IOUSBControllerV2 on the FreeBSD stack.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/usb/IOUSBControllerV2.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/USBSpec.h>

#include "EdenUSBController.h"
#include "eden_usb_dev.h"
#include "eden_usb_osdep.h"

OSDefineMetaClassAndAbstractStructors(IOUSBController, IOUSBBus)
OSDefineMetaClassAndStructors(IOUSBControllerV2, IOUSBController)

/* Markers of a synchronous request; never called. */
void
IOUSBSyncCompletion(void *, void *, IOReturn, UInt32)
{
}

void
IOUSBSyncIsoCompletion(void *, void *, IOReturn, IOUSBIsocFrame *)
{
}

/* The largest bounce buffer of one request. */
static const IOByteCount kMaxRequest = 4 * 1024 * 1024;

static IOReturn
usbReturn(int error)
{
    switch (error) {
    case EDEN_USB_OK:
        return kIOReturnSuccess;
    case EDEN_USB_NODEV:
        return kIOReturnNoDevice;
    case EDEN_USB_TIMEOUT:
        return kIOUSBTransactionTimeout;
    case EDEN_USB_STALL:
        return kIOUSBPipeStalled;
    case EDEN_USB_ABORTED:
        return kIOReturnAborted;
    case EDEN_USB_NOMEM:
        return kIOReturnNoMemory;
    case EDEN_USB_INVAL:
        return kIOReturnBadArgument;
    case EDEN_USB_BUSY:
        return kIOReturnBusy;
    case EDEN_USB_UNSUPPORTED:
        return kIOReturnUnsupported;
    default:
        return kIOReturnIOError;
    }
}

static uint8_t
endpointAddress(const IOUSBController::Endpoint *endpoint)
{
    return (uint8_t)(endpoint->number | (endpoint->direction == kUSBIn ? 0x80 : 0));
}

/* One control, bulk or interrupt request, run here or on its own thread. */
struct EdenUSBRequest
{
    IOUSBController *bus;       /* retained while queued */
    eden_usb_dev *dev;          /* retained */
    IOMemoryDescriptor *buffer; /* of the caller; retained while queued */
    void *userData;             /* or the caller's kernel pointer */
    bool control;
    bool in;
    uint8_t setup[8];
    uint8_t endpoint;
    uint32_t generation;
    uint32_t length;
    uint32_t timeout;
    UInt32 *lengthDone;         /* of a device request */
    IOUSBCompletion completion;
};

static IOReturn
runRequest(EdenUSBRequest *r, uint32_t *actual)
{
    uint8_t *bounce = NULL;
    int error;

    *actual = 0;
    if (r->length != 0) {
        bounce = static_cast<uint8_t *>(IOMalloc(r->length));
        if (bounce == NULL)
            return kIOReturnNoMemory;
        bzero(bounce, r->length);
        if (!r->in) {
            if (r->buffer != NULL) {
                if (r->buffer->readBytes(0, bounce, r->length) != r->length) {
                    IOFree(bounce, r->length);
                    return kIOReturnVMError;
                }
            } else {
                bcopy(r->userData, bounce, r->length);
            }
        }
    }
    if (r->control)
        error = eden_usb_dev_control(r->dev, r->setup, bounce, actual, r->timeout);
    else
        error = eden_usb_pipe_transfer(r->dev, r->endpoint, r->generation, bounce,
            r->length, r->timeout, actual);
    if (*actual > r->length)
        *actual = r->length;
    if (r->in && *actual != 0) {
        if (r->buffer != NULL)
            (void)r->buffer->writeBytes(0, bounce, *actual);
        else
            bcopy(bounce, r->userData, *actual);
    }
    if (bounce != NULL)
        IOFree(bounce, r->length);
    return usbReturn(error);
}

static void
freeRequest(EdenUSBRequest *r, bool queued)
{
    eden_usb_dev_release(r->dev);
    if (queued) {
        OSSafeReleaseNULL(r->buffer);
        r->bus->release();
    }
    IOFree(r, sizeof(*r));
}

static void
requestThread(void *arg)
{
    EdenUSBRequest *r = static_cast<EdenUSBRequest *>(arg);
    uint32_t actual;
    IOReturn status = runRequest(r, &actual);
    IOUSBCompletion completion = r->completion;
    UInt32 remaining = r->length - actual;

    if (r->lengthDone != NULL)
        *r->lengthDone = actual;
    freeRequest(r, true);
    completion.action(completion.target, completion.parameter, status, remaining);
    eden_os_thread_exit();
}

/* Takes over "request" and its device reference. */
IOReturn
IOUSBController::submit(EdenUSBRequest *request, IOUSBCompletion *completion)
{
    if (completion != NULL && completion->action != &IOUSBSyncCompletion) {
        if (completion->action == NULL) {
            freeRequest(request, false);
            return kIOReturnBadArgument;
        }
        request->completion = *completion;
        request->bus = this;
        retain();
        if (request->buffer != NULL)
            request->buffer->retain();
        if (eden_os_thread_start(requestThread, request) != 0) {
            freeRequest(request, true);
            return kIOReturnNoResources;
        }
        return kIOReturnSuccess;
    }

    uint32_t actual;
    IOReturn status = runRequest(request, &actual);

    if (request->lengthDone != NULL)
        *request->lengthDone = actual;
    else if (completion != NULL && completion->parameter != NULL)
        *static_cast<IOByteCount *>(completion->parameter) = actual;
    freeRequest(request, false);
    return status;
}

bool
IOUSBController::init(OSDictionary *properties)
{
    if (!IOUSBBus::init(properties))
        return false;
    fDeviceLock = IOLockAlloc();
    return fDeviceLock != NULL;
}

void
IOUSBController::free()
{
    if (fDeviceLock != NULL)
        IOLockFree(fDeviceLock);
    IOUSBBus::free();
}

UInt64
IOUSBController::nextToken(void)
{
    IOLockLock(fDeviceLock);
    UInt64 token = ++fToken;
    IOLockUnlock(fDeviceLock);
    return token;
}

bool
IOUSBController::addDevice(IOUSBDevice *device, eden_usb_dev *dev, USBDeviceAddress address)
{
    bool added = false;

    IOLockLock(fDeviceLock);
    if (address < kMaxDevices && fDevices[address].nub == NULL) {
        device->retain();
        eden_usb_dev_retain(dev);
        fDevices[address].nub = device;
        fDevices[address].dev = dev;
        added = true;
    }
    IOLockUnlock(fDeviceLock);
    return added;
}

/* The caller takes over the table's references. */
IOUSBDevice *
IOUSBController::removeDevice(IOUSBDevice *device, eden_usb_dev **dev)
{
    IOUSBDevice *found = NULL;

    IOLockLock(fDeviceLock);
    for (int i = 0; i < kMaxDevices; i++) {
        if (fDevices[i].nub != device)
            continue;
        found = fDevices[i].nub;
        *dev = fDevices[i].dev;
        fDevices[i].nub = NULL;
        fDevices[i].dev = NULL;
        break;
    }
    IOLockUnlock(fDeviceLock);
    return found;
}

eden_usb_dev *
IOUSBController::copyDevice(USBDeviceAddress address, UInt64 ownerToken)
{
    eden_usb_dev *dev = NULL;

    IOLockLock(fDeviceLock);
    if (address < kMaxDevices && fDevices[address].nub != NULL &&
        (ownerToken == 0 || fDevices[address].nub->GetControllerToken() == ownerToken)) {
        dev = fDevices[address].dev;
        eden_usb_dev_retain(dev);
    }
    IOLockUnlock(fDeviceLock);
    return dev;
}

UInt32
IOUSBController::locationOf(USBDeviceAddress address)
{
    UInt32 location = 0;

    IOLockLock(fDeviceLock);
    if (address < kMaxDevices && fDevices[address].nub != NULL)
        location = fDevices[address].nub->GetLocationID();
    IOLockUnlock(fDeviceLock);
    return location;
}

IOReturn
IOUSBController::OpenPipe(USBDeviceAddress address, UInt8 speed, Endpoint *endpoint)
{
    if (endpoint->number == 0)
        return kIOReturnSuccess;
    if (endpoint->transferType != kUSBBulk && endpoint->transferType != kUSBInterrupt)
        return kIOReturnUnsupported;

    eden_usb_dev *dev = copyDevice(address, endpoint->ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    int error = eden_usb_pipe_open(dev, endpointAddress(endpoint), 0);
    eden_usb_dev_release(dev);
    return usbReturn(error);
}

IOReturn
IOUSBController::ClosePipe(USBDeviceAddress address, Endpoint *endpoint)
{
    return AbortPipe(address, endpoint);
}

IOReturn
IOUSBController::AbortPipe(USBDeviceAddress address, Endpoint *endpoint)
{
    if (endpoint->number == 0)
        return kIOReturnSuccess;

    eden_usb_dev *dev = copyDevice(address, endpoint->ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    int error = eden_usb_pipe_abort(dev, endpointAddress(endpoint));
    eden_usb_dev_release(dev);
    return usbReturn(error);
}

IOReturn
IOUSBController::ResetPipe(USBDeviceAddress address, Endpoint *endpoint)
{
    return ClearPipeStall(address, endpoint);
}

IOReturn
IOUSBController::ClearPipeStall(USBDeviceAddress address, Endpoint *endpoint)
{
    if (endpoint->number == 0)
        return kIOReturnSuccess;

    eden_usb_dev *dev = copyDevice(address, endpoint->ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    int error = eden_usb_pipe_clear_stall(dev, endpointAddress(endpoint));
    eden_usb_dev_release(dev);
    return usbReturn(error);
}

template <typename Request>
static void
packSetup(uint8_t setup[8], const Request *request)
{
    setup[0] = request->bmRequestType;
    setup[1] = request->bRequest;
    setup[2] = request->wValue & 0xff;
    setup[3] = request->wValue >> 8;
    setup[4] = request->wIndex & 0xff;
    setup[5] = request->wIndex >> 8;
    setup[6] = request->wLength & 0xff;
    setup[7] = request->wLength >> 8;
}

static EdenUSBRequest *
newRequest(eden_usb_dev *dev)
{
    EdenUSBRequest *r = static_cast<EdenUSBRequest *>(IOMalloc(sizeof(EdenUSBRequest)));

    if (r == NULL) {
        eden_usb_dev_release(dev);
        return NULL;
    }
    bzero(r, sizeof(*r));
    r->dev = dev;
    return r;
}

IOReturn
IOUSBController::DeviceRequest(IOUSBDevRequest *request, IOUSBCompletion *completion,
    USBDeviceAddress address, UInt32 endpointNumber, UInt32 noDataTimeout,
    UInt32 completionTimeout, UInt64 ownerToken)
{
    if (request == NULL || (request->wLength != 0 && request->pData == NULL))
        return kIOReturnBadArgument;
    if (endpointNumber != 0)
        return kIOReturnUnsupported;

    eden_usb_dev *dev = copyDevice(address, ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    EdenUSBRequest *r = newRequest(dev);
    if (r == NULL)
        return kIOReturnNoMemory;
    r->control = true;
    r->in = (request->bmRequestType & 0x80) != 0;
    packSetup(r->setup, request);
    r->userData = request->pData;
    r->length = request->wLength;
    r->timeout = completionTimeout != 0 ? completionTimeout : noDataTimeout;
    r->lengthDone = &request->wLenDone;
    return submit(r, completion);
}

IOReturn
IOUSBController::DeviceRequest(IOUSBDevRequestDesc *request, IOUSBCompletion *completion,
    USBDeviceAddress address, UInt32 endpointNumber, UInt32 noDataTimeout,
    UInt32 completionTimeout, UInt64 ownerToken)
{
    if (request == NULL || (request->wLength != 0 &&
        (request->pData == NULL || request->pData->getLength() < request->wLength)))
        return kIOReturnBadArgument;
    if (endpointNumber != 0)
        return kIOReturnUnsupported;

    eden_usb_dev *dev = copyDevice(address, ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    EdenUSBRequest *r = newRequest(dev);
    if (r == NULL)
        return kIOReturnNoMemory;
    r->control = true;
    r->in = (request->bmRequestType & 0x80) != 0;
    packSetup(r->setup, request);
    r->buffer = request->wLength != 0 ? request->pData : NULL;
    r->length = request->wLength;
    r->timeout = completionTimeout != 0 ? completionTimeout : noDataTimeout;
    r->lengthDone = &request->wLenDone;
    return submit(r, completion);
}

IOReturn
IOUSBController::transfer(IOMemoryDescriptor *buffer, USBDeviceAddress address,
    Endpoint *endpoint, bool in, IOUSBCompletion *completion, UInt32 noDataTimeout,
    UInt32 completionTimeout, IOByteCount reqCount)
{
    if (buffer == NULL || buffer->getLength() < reqCount || reqCount > kMaxRequest)
        return kIOReturnBadArgument;

    eden_usb_dev *dev = copyDevice(address, endpoint->ownerToken);
    if (dev == NULL)
        return kIOReturnNoDevice;
    EdenUSBRequest *r = newRequest(dev);
    if (r == NULL)
        return kIOReturnNoMemory;
    r->in = in;
    r->buffer = buffer;
    r->endpoint = endpointAddress(endpoint);
    r->generation = eden_usb_pipe_generation(dev, r->endpoint);
    r->length = (uint32_t)reqCount;
    r->timeout = completionTimeout != 0 ? completionTimeout : noDataTimeout;
    return submit(r, completion);
}

IOReturn
IOUSBController::Read(IOMemoryDescriptor *buffer, USBDeviceAddress address,
    Endpoint *endpoint, IOUSBCompletion *completion, UInt32 noDataTimeout,
    UInt32 completionTimeout, IOByteCount reqCount)
{
    return transfer(buffer, address, endpoint, true, completion, noDataTimeout,
        completionTimeout, reqCount);
}

IOReturn
IOUSBController::Write(IOMemoryDescriptor *buffer, USBDeviceAddress address,
    Endpoint *endpoint, IOUSBCompletion *completion, UInt32 noDataTimeout,
    UInt32 completionTimeout, IOByteCount reqCount)
{
    return transfer(buffer, address, endpoint, false, completion, noDataTimeout,
        completionTimeout, reqCount);
}

IOReturn
IOUSBController::IsocIO(IOMemoryDescriptor *, UInt64, UInt32, IOUSBIsocFrame *,
    USBDeviceAddress, Endpoint *, IOUSBIsocCompletion *)
{
    return kIOReturnUnsupported;
}

IOReturn
IOUSBController::IsocIO(IOMemoryDescriptor *, UInt64, UInt32, IOUSBLowLatencyIsocFrame *,
    USBDeviceAddress, Endpoint *, IOUSBLowLatencyIsocCompletion *, UInt32)
{
    return kIOReturnUnsupported;
}

/* A time-stamped read: the synchronous form, or a completion with the time. */
struct EdenTimedRead
{
    IOUSBCompletionWithTimeStamp completion;
};

static void
timedReadDone(void *target, void *, IOReturn status, UInt32 remaining)
{
    EdenTimedRead *read = static_cast<EdenTimedRead *>(target);
    uint64_t now;

    clock_get_uptime(&now);
    read->completion.action(read->completion.target, read->completion.parameter,
        status, remaining, now);
    IOFree(read, sizeof(*read));
}

IOReturn
IOUSBControllerV2::ReadV2(IOMemoryDescriptor *buffer, USBDeviceAddress address,
    Endpoint *endpoint, IOUSBCompletionWithTimeStamp *completion,
    UInt32 noDataTimeout, UInt32 completionTimeout, IOByteCount reqCount)
{
    if (completion == NULL || completion->action == NULL)
        return kIOReturnBadArgument;

    IOUSBCompletion plain;
    if (completion->action == (IOUSBCompletionActionWithTimeStamp)&IOUSBSyncCompletion) {
        plain.target = NULL;
        plain.action = &IOUSBSyncCompletion;
        plain.parameter = completion->parameter;
        return Read(buffer, address, endpoint, &plain, noDataTimeout,
            completionTimeout, reqCount);
    }

    EdenTimedRead *read = static_cast<EdenTimedRead *>(IOMalloc(sizeof(EdenTimedRead)));
    if (read == NULL)
        return kIOReturnNoMemory;
    read->completion = *completion;
    plain.target = read;
    plain.action = &timedReadDone;
    plain.parameter = NULL;
    IOReturn status = Read(buffer, address, endpoint, &plain, noDataTimeout,
        completionTimeout, reqCount);
    if (status != kIOReturnSuccess)
        IOFree(read, sizeof(*read));
    return status;
}

IOReturn
IOUSBControllerV2::ReadStream(UInt32, IOMemoryDescriptor *, USBDeviceAddress,
    Endpoint *, IOUSBCompletion *, UInt32, UInt32, IOByteCount)
{
    return kIOReturnUnsupported;
}

IOReturn
IOUSBControllerV2::WriteStream(UInt32, IOMemoryDescriptor *, USBDeviceAddress,
    Endpoint *, IOUSBCompletion *, UInt32, UInt32, IOByteCount)
{
    return kIOReturnUnsupported;
}

/* The explore thread announces devices here; see eden_usb_dev.h. */
extern "C" void *
eden_usb_nub_added(eden_usb_dev *dev, void *controller)
{
    IOUSBController *bus = static_cast<EdenUSBController *>(controller)->usbBus();
    struct eden_usb_dev_info *info;
    IOUSBDevice *device = NULL;

    info = static_cast<struct eden_usb_dev_info *>(IOMalloc(sizeof(*info)));
    if (info == NULL)
        return NULL;
    /* Root hubs are not published. */
    if (eden_usb_dev_info(dev, info) == EDEN_USB_OK && info->parent_address != 0) {
        device = IOUSBDevice::NewDevice();
        if (device != NULL && (!device->initWithStack(bus, info) ||
            !bus->addDevice(device, dev, info->address))) {
            device->release();
            device = NULL;
        }
    }
    IOFree(info, sizeof(*info));
    if (device == NULL)
        return NULL;
    if (!device->attach(bus) || !device->start(bus)) {
        IOLog("IOUSBFamily: could not publish a device\n");
        eden_usb_dev *held = NULL;
        if (bus->removeDevice(device, &held) != NULL) {
            eden_usb_dev_release(held);
            device->release();
        }
        device->release();
        return NULL;
    }
    device->registerService();
    return device;
}

extern "C" void
eden_usb_nub_removed(void *nub)
{
    IOUSBDevice *device = static_cast<IOUSBDevice *>(nub);
    IOUSBController *bus = device->GetBus();
    eden_usb_dev *dev = NULL;

    if (bus == NULL || bus->removeDevice(device, &dev) == NULL)
        return;
    eden_usb_dev_release(dev);
    device->terminate();
    device->release();      /* the table's */
    device->release();      /* of NewDevice() */
}
