/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The nub of one interface of the current configuration. Its pipes exist
 * while a client holds it open; interfaces run by a FreeBSD class driver
 * cannot be opened.
 */

#include <IOKit/IOLib.h>
#include <IOKit/usb/IOUSBControllerV2.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBInterface.h>
#include <IOKit/usb/IOUSBPipeV2.h>
#include <IOKit/usb/USBSpec.h>

#include "eden_usb_desc.h"
#include "eden_usb_dev.h"
#include "eden_usb_match.h"

OSDefineMetaClassAndStructors(IOUSBInterface, IOUSBNub)

/* x86_64 pads the vtable; arm64 does not. */
OSMetaClassDefineReservedUnused(IOUSBInterface, 10);
OSMetaClassDefineReservedUnused(IOUSBInterface, 11);
OSMetaClassDefineReservedUnused(IOUSBInterface, 12);
OSMetaClassDefineReservedUnused(IOUSBInterface, 13);
OSMetaClassDefineReservedUnused(IOUSBInterface, 14);
OSMetaClassDefineReservedUnused(IOUSBInterface, 15);
OSMetaClassDefineReservedUnused(IOUSBInterface, 16);
OSMetaClassDefineReservedUnused(IOUSBInterface, 17);
OSMetaClassDefineReservedUnused(IOUSBInterface, 18);
OSMetaClassDefineReservedUnused(IOUSBInterface, 19);

#define super IOUSBNub

IOUSBInterface *
IOUSBInterface::withDescriptors(const IOUSBConfigurationDescriptor *cfDesc,
    const IOUSBInterfaceDescriptor *ifDesc)
{
    IOUSBInterface *interface = OSTypeAlloc(IOUSBInterface);

    if (interface != NULL && !interface->init(cfDesc, ifDesc)) {
        interface->release();
        interface = NULL;
    }
    return interface;
}

bool
IOUSBInterface::init(const IOUSBConfigurationDescriptor *cfDesc,
    const IOUSBInterfaceDescriptor *ifDesc)
{
    if (cfDesc == NULL || ifDesc == NULL ||
        !super::init(static_cast<OSDictionary *>(NULL)))
        return false;
    _expansionData = static_cast<ExpansionData *>(IOMalloc(sizeof(ExpansionData)));
    if (_expansionData == NULL)
        return false;
    bzero(_expansionData, sizeof(ExpansionData));
    _configDesc = cfDesc;
    _interfaceDesc = ifDesc;
    _bInterfaceNumber = ifDesc->bInterfaceNumber;
    _bAlternateSetting = ifDesc->bAlternateSetting;
    _bNumEndpoints = ifDesc->bNumEndpoints;
    _bInterfaceClass = ifDesc->bInterfaceClass;
    _bInterfaceSubClass = ifDesc->bInterfaceSubClass;
    _bInterfaceProtocol = ifDesc->bInterfaceProtocol;
    _iInterface = ifDesc->iInterface;
    return true;
}

bool
IOUSBInterface::start(IOService *provider)
{
    _device = OSDynamicCast(IOUSBDevice, provider);
    if (_device == NULL || !super::start(provider))
        return false;
    setName("IOUSBInterface");
    SetProperties();
    return true;
}

void
IOUSBInterface::SetProperties(void)
{
    setProperty(kUSBInterfaceNumber, _bInterfaceNumber, 8);
    setProperty(kUSBAlternateSetting, _bAlternateSetting, 8);
    setProperty(kUSBInterfaceClass, _bInterfaceClass, 8);
    setProperty(kUSBInterfaceSubClass, _bInterfaceSubClass, 8);
    setProperty(kUSBInterfaceProtocol, _bInterfaceProtocol, 8);
    setProperty(kUSBConfigurationValue, GetConfigValue(), 8);
    setProperty(kUSBVendorID, _device->GetVendorID(), 16);
    setProperty(kUSBProductID, _device->GetProductID(), 16);
    setProperty(kUSBDeviceReleaseNumber, _device->GetDeviceRelease(), 16);
    setProperty(kUSBDevicePropertyLocationID, _device->GetLocationID(), 32);
}

void
IOUSBInterface::stop(IOService *provider)
{
    ClosePipes();
    super::stop(provider);
}

bool
IOUSBInterface::finalize(IOOptionBits options)
{
    return super::finalize(options);
}

bool
IOUSBInterface::terminate(IOOptionBits options)
{
    return super::terminate(options);
}

IOReturn
IOUSBInterface::message(UInt32 type, IOService *provider, void *argument)
{
    return super::message(type, provider, argument);
}

void
IOUSBInterface::free(void)
{
    ClosePipes();
    if (_expansionData != NULL) {
        IOFree(_expansionData, sizeof(ExpansionData));
        _expansionData = NULL;
    }
    super::free();
}

bool
IOUSBInterface::matchPropertyTable(OSDictionary *table, SInt32 *score)
{
    static const char *const keys[] = {
        kUSBVendorID, kUSBProductID, kUSBDeviceReleaseNumber, kUSBConfigurationValue,
        kUSBInterfaceNumber, kUSBInterfaceClass, kUSBInterfaceSubClass,
        kUSBInterfaceProtocol,
    };
    enum { V = 1, P = 2, R = 4, G = 8, N = 16, C = 32, S = 64, T = 128 };
    static const EdenUSBMatchSet sets[] = {
        { V | P | N | G | R, 100000, false }, { V | P | N | G, 90000, false },
        { V | S | T, 80000, true },           { V | S, 70000, true },
        { C | S | T, 60000, false },          { C | S, 50000, false },
    };

    if (!super::matchPropertyTable(table, score))
        return false;
    return edenUSBMatch(this, table, score, keys, 8, sets, 6, _bInterfaceClass);
}

/* Opening and pipes */

bool
IOUSBInterface::open(IOService *forClient, IOOptionBits options, void *arg)
{
    return super::open(forClient, options, arg);
}

void
IOUSBInterface::close(IOService *forClient, IOOptionBits options)
{
    super::close(forClient, options);
}

bool
IOUSBInterface::handleOpen(IOService *forClient, IOOptionBits options, void *arg)
{
    if (_expansionData->_openClient != NULL)
        return _expansionData->_openClient == forClient;

    eden_usb_dev *dev = _device->GetBus()->copyDevice(_device->GetAddress(),
        _device->GetControllerToken());
    if (dev == NULL)
        return false;
    bool claimed = eden_usb_dev_iface_claimed(dev, _bInterfaceNumber) != 0;
    eden_usb_dev_release(dev);
    if (claimed || CreatePipes() != kIOReturnSuccess)
        return false;
    _expansionData->_openClient = forClient;
    return true;
}

bool
IOUSBInterface::handleIsOpen(const IOService *forClient) const
{
    if (forClient == NULL)
        return _expansionData->_openClient != NULL;
    return _expansionData->_openClient == forClient;
}

void
IOUSBInterface::handleClose(IOService *forClient, IOOptionBits options)
{
    if (_expansionData->_openClient != forClient)
        return;
    _expansionData->_openClient = NULL;
    ClosePipes();
}

/*
 * One pipe per bulk or interrupt endpoint of the current alternate setting.
 * Isochronous endpoints get none.
 */
IOReturn
IOUSBInterface::CreatePipes(void)
{
    const uint8_t *config = reinterpret_cast<const uint8_t *>(_configDesc);
    const uint8_t *next = reinterpret_cast<const uint8_t *>(_interfaceDesc);
    size_t total = _configDesc->wTotalLength;
    int count = 0;

    while (count < kUSBMaxPipes &&
        (next = eden_usb_next_desc(config, total, next, 0)) != NULL &&
        next[1] != kUSBInterfaceDesc) {
        if (next[1] != kUSBEndpointDesc || next[0] < sizeof(IOUSBEndpointDescriptor))
            continue;
        const IOUSBEndpointDescriptor *ep =
            reinterpret_cast<const IOUSBEndpointDescriptor *>(next);
        UInt8 type = ep->bmAttributes & 3;

        if (type != kUSBBulk && type != kUSBInterrupt)
            continue;
        if (_pipeList[count] == NULL) {
            _pipeList[count] = _device->MakePipe(ep, this);
            if (_pipeList[count] == NULL) {
                ClosePipes();
                return kIOReturnNoResources;
            }
        }
        count++;
    }
    return kIOReturnSuccess;
}

void
IOUSBInterface::ClosePipes(void)
{
    for (int i = 0; i < kUSBMaxPipes; i++) {
        if (_pipeList[i] == NULL)
            continue;
        _pipeList[i]->Abort();
        _pipeList[i]->ClosePipe();
        OSSafeReleaseNULL(_pipeList[i]);
    }
}

void
IOUSBInterface::UnlinkPipes(void)
{
    ClosePipes();
}

void
IOUSBInterface::ReopenPipes(void)
{
    if (_expansionData->_openClient != NULL)
        (void)CreatePipes();
}

IOUSBPipe *
IOUSBInterface::GetPipeObj(UInt8 index)
{
    return index < kUSBMaxPipes ? _pipeList[index] : NULL;
}

IOUSBPipe *
IOUSBInterface::FindNextPipe(IOUSBPipe *current, IOUSBFindEndpointRequest *request,
    bool withRetain)
{
    bool passed = current == NULL;

    if (request == NULL)
        return NULL;
    for (int i = 0; i < kUSBMaxPipes && _pipeList[i] != NULL; i++) {
        IOUSBPipe *pipe = _pipeList[i];

        if (passed &&
            (request->type == kUSBAnyType || request->type == pipe->GetType()) &&
            (request->direction == kUSBAnyDirn ||
                request->direction == pipe->GetDirection())) {
            request->type = pipe->GetType();
            request->direction = pipe->GetDirection();
            request->maxPacketSize = pipe->GetMaxPacketSize();
            request->interval = pipe->GetInterval();
            if (withRetain)
                pipe->retain();
            return pipe;
        }
        if (pipe == current)
            passed = true;
    }
    return NULL;
}

IOUSBPipe *
IOUSBInterface::FindNextPipe(IOUSBPipe *current, IOUSBFindEndpointRequest *request)
{
    return FindNextPipe(current, request, false);
}

UInt16
IOUSBInterface::CalculateFullMaxPacketSize(IOUSBEndpointDescriptor *ed,
    IOUSBSuperSpeedEndpointCompanionDescriptor *sscd)
{
    if (sscd != NULL)
        return sscd->wBytesPerInterval;
    /* Bits 12:11: extra transactions per microframe (USB 2.0 section 9.6.6). */
    return (UInt16)((ed->wMaxPacketSize & 0x7ff) * (((ed->wMaxPacketSize >> 11) & 3) + 1));
}

/* Descriptors */

const IOUSBInterfaceDescriptor *
IOUSBInterface::FindNextAltInterface(const IOUSBInterfaceDescriptor *current,
    IOUSBFindInterfaceRequest *request)
{
    const uint8_t *config = reinterpret_cast<const uint8_t *>(_configDesc);
    const uint8_t *next = reinterpret_cast<const uint8_t *>(current);

    while ((next = eden_usb_next_desc(config, _configDesc->wTotalLength, next,
        kUSBInterfaceDesc)) != NULL) {
        const IOUSBInterfaceDescriptor *desc =
            reinterpret_cast<const IOUSBInterfaceDescriptor *>(next);

        if (desc->bLength < sizeof(*desc) || desc->bInterfaceNumber != _bInterfaceNumber)
            continue;
        if (request == NULL)
            return desc;
        if ((request->bInterfaceClass == kIOUSBFindInterfaceDontCare ||
                request->bInterfaceClass == desc->bInterfaceClass) &&
            (request->bInterfaceSubClass == kIOUSBFindInterfaceDontCare ||
                request->bInterfaceSubClass == desc->bInterfaceSubClass) &&
            (request->bInterfaceProtocol == kIOUSBFindInterfaceDontCare ||
                request->bInterfaceProtocol == desc->bInterfaceProtocol) &&
            (request->bAlternateSetting == kIOUSBFindInterfaceDontCare ||
                request->bAlternateSetting == desc->bAlternateSetting))
            return desc;
    }
    return NULL;
}

const IOUSBDescriptorHeader *
IOUSBInterface::FindNextAssociatedDescriptor(const void *current, UInt8 type)
{
    const uint8_t *config = reinterpret_cast<const uint8_t *>(_configDesc);
    const uint8_t *next = current != NULL ? static_cast<const uint8_t *>(current) :
        reinterpret_cast<const uint8_t *>(_interfaceDesc);

    while ((next = eden_usb_next_desc(config, _configDesc->wTotalLength, next, 0)) != NULL &&
        next[1] != kUSBInterfaceDesc) {
        if (type == 0 || next[1] == type)
            return reinterpret_cast<const IOUSBDescriptorHeader *>(next);
    }
    return NULL;
}

IOReturn
IOUSBInterface::SetAlternateInterface(IOService *forClient, UInt16 alternateSetting)
{
    if (_expansionData->_openClient != forClient)
        return kIOReturnNotOpen;

    const IOUSBFindInterfaceRequest find = {
        kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare,
        kIOUSBFindInterfaceDontCare, alternateSetting,
    };
    IOUSBFindInterfaceRequest wanted = find;
    const IOUSBInterfaceDescriptor *desc = FindNextAltInterface(NULL, &wanted);
    if (desc == NULL)
        return kIOUSBInterfaceNotFound;

    ClosePipes();
    IOUSBDevRequest request = {};
    request.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBInterface);
    request.bRequest = kUSBRqSetInterface;
    request.wValue = alternateSetting;
    request.wIndex = _bInterfaceNumber;
    IOReturn status = _device->DeviceRequest(&request);
    if (status == kIOReturnSuccess) {
        _interfaceDesc = desc;
        _bAlternateSetting = desc->bAlternateSetting;
        _bNumEndpoints = desc->bNumEndpoints;
        _bInterfaceClass = desc->bInterfaceClass;
        _bInterfaceSubClass = desc->bInterfaceSubClass;
        _bInterfaceProtocol = desc->bInterfaceProtocol;
        _iInterface = desc->iInterface;
        SetProperties();
    }
    IOReturn pipes = CreatePipes();
    return status != kIOReturnSuccess ? status : pipes;
}

IOReturn
IOUSBInterface::GetEndpointProperties(UInt8 alternateSetting, UInt8 endpointNumber,
    UInt8 direction, UInt8 *transferType, UInt16 *maxPacketSize, UInt8 *interval)
{
    IOUSBFindInterfaceRequest wanted = {
        kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare,
        kIOUSBFindInterfaceDontCare, alternateSetting,
    };
    const IOUSBInterfaceDescriptor *desc = FindNextAltInterface(NULL, &wanted);
    const uint8_t *config = reinterpret_cast<const uint8_t *>(_configDesc);
    const uint8_t *next = reinterpret_cast<const uint8_t *>(desc);
    UInt8 address = (UInt8)(endpointNumber | (direction == kUSBIn ? 0x80 : 0));

    while (desc != NULL &&
        (next = eden_usb_next_desc(config, _configDesc->wTotalLength, next, 0)) != NULL &&
        next[1] != kUSBInterfaceDesc) {
        const IOUSBEndpointDescriptor *ep =
            reinterpret_cast<const IOUSBEndpointDescriptor *>(next);

        if (next[1] != kUSBEndpointDesc || next[0] < sizeof(*ep) ||
            ep->bEndpointAddress != address)
            continue;
        if (transferType != NULL)
            *transferType = ep->bmAttributes & 3;
        if (maxPacketSize != NULL)
            *maxPacketSize = ep->wMaxPacketSize & 0x7ff;
        if (interval != NULL)
            *interval = ep->bInterval;
        return kIOReturnSuccess;
    }
    return kIOUSBEndpointNotFound;
}

IOReturn
IOUSBInterface::GetEndpointPropertiesV3(IOUSBEndpointProperties *p)
{
    if (p == NULL)
        return kIOReturnBadArgument;
    IOReturn status = GetEndpointProperties(p->bAlternateSetting, p->bEndpointNumber,
        p->bDirection, &p->bTransferType, &p->wMaxPacketSize, &p->bInterval);
    p->bSyncType = 0;
    p->bUsageType = 0;
    p->bMaxBurst = 0;
    p->bMaxStreams = 0;
    p->bMult = 0;
    p->wBytesPerInterval = 0;
    return status;
}

/* Requests */

IOReturn
IOUSBInterface::DeviceRequest(IOUSBDevRequest *request, IOUSBCompletion *completion)
{
    return _device->DeviceRequest(request, completion);
}

IOReturn
IOUSBInterface::DeviceRequest(IOUSBDevRequestDesc *request, IOUSBCompletion *completion)
{
    return _device->DeviceRequest(request, completion);
}

IOReturn
IOUSBInterface::GetInterfaceStatus(USBStatus *status)
{
    IOUSBDevRequest request = {};

    if (status == NULL)
        return kIOReturnBadArgument;
    request.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBInterface);
    request.bRequest = kUSBRqGetStatus;
    request.wIndex = _bInterfaceNumber;
    request.wLength = sizeof(*status);
    request.pData = status;
    return _device->DeviceRequest(&request);
}

/* Bulk streams, function suspend and remote wake are not supported. */
IOReturn IOUSBInterface::RememberStreams(void) { return kIOReturnUnsupported; }
IOReturn IOUSBInterface::RecreateStreams(void) { return kIOReturnUnsupported; }
IOReturn IOUSBInterface::SetFunctionSuspendFeature(UInt8) { return kIOReturnUnsupported; }
IOReturn IOUSBInterface::EnableRemoteWake(bool) { return kIOReturnUnsupported; }

UInt8 IOUSBInterface::GetConfigValue(void) { return _configDesc->bConfigurationValue; }
IOUSBDevice *IOUSBInterface::GetDevice(void) { return _device; }
UInt8 IOUSBInterface::GetInterfaceNumber(void) { return _bInterfaceNumber; }
UInt8 IOUSBInterface::GetAlternateSetting(void) { return _bAlternateSetting; }
UInt8 IOUSBInterface::GetNumEndpoints(void) { return _bNumEndpoints; }
UInt8 IOUSBInterface::GetInterfaceClass(void) { return _bInterfaceClass; }
UInt8 IOUSBInterface::GetInterfaceSubClass(void) { return _bInterfaceSubClass; }
UInt8 IOUSBInterface::GetInterfaceProtocol(void) { return _bInterfaceProtocol; }
UInt8 IOUSBInterface::GetInterfaceStringIndex(void) { return _iInterface; }
