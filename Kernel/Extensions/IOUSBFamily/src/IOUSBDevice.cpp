/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The nub of a device the FreeBSD stack enumerated. Requests go through
 * IOUSBController; the configuration and its interface nubs are managed here.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/usb/IOUSBControllerV2.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBInterface.h>
#include <IOKit/usb/IOUSBPipeV2.h>
#include <IOKit/usb/USBSpec.h>

#include "eden_usb_desc.h"
#include "eden_usb_dev.h"
#include "eden_usb_match.h"

OSDefineMetaClassAndStructors(IOUSBDevice, IOUSBNub)
OSMetaClassDefineReservedUnused(IOUSBDevice, 17)
OSMetaClassDefineReservedUnused(IOUSBDevice, 18)
OSMetaClassDefineReservedUnused(IOUSBDevice, 19)

#define super IOUSBNub

static const UInt32 kRequestTimeoutMS = 5000;

IOUSBDevice *
IOUSBDevice::NewDevice(void)
{
    IOUSBDevice *device = OSTypeAlloc(IOUSBDevice);

    if (device != NULL && !device->init()) {
        device->release();
        device = NULL;
    }
    return device;
}

bool
IOUSBDevice::init(void)
{
    if (!super::init(static_cast<OSDictionary *>(NULL)))
        return false;
    _expansionData = static_cast<ExpansionData *>(IOMalloc(sizeof(ExpansionData)));
    if (_expansionData == NULL)
        return false;
    bzero(_expansionData, sizeof(ExpansionData));
    _expansionData->_interfaceArrayLock = IOLockAlloc();
    _expansionData->_interfaceArray = OSArray::withCapacity(4);
    _expansionData->_openInterfaces = OSSet::withCapacity(1);
    return _expansionData->_interfaceArrayLock != NULL &&
        _expansionData->_interfaceArray != NULL &&
        _expansionData->_openInterfaces != NULL;
}

bool
IOUSBDevice::init(USBDeviceAddress deviceAddress, UInt32 powerAvailable, UInt8 speed,
    UInt8 maxPacketSize)
{
    if (!init())
        return false;
    _address = deviceAddress;
    _busPowerAvailable = powerAvailable;
    _speed = speed;
    _endpointZero.bLength = 7;
    _endpointZero.bDescriptorType = kUSBEndpointDesc;
    /* At SuperSpeed bMaxPacketSize0 is an exponent (USB 3.2 table 9-11). */
    _endpointZero.wMaxPacketSize = speed >= kUSBDeviceSpeedSuper ?
        (UInt16)(1u << (maxPacketSize & 15)) : maxPacketSize;
    return true;
}

bool
IOUSBDevice::initWithStack(IOUSBController *controller, const struct eden_usb_dev_info *info)
{
    IOUSBDeviceDescriptor descriptor;

    static_assert(sizeof(descriptor) == sizeof(info->device_desc), "device descriptor");
    bcopy(info->device_desc, &descriptor, sizeof(descriptor));
    /* Bus power: 500 mA, or 900 mA at SuperSpeed, in 2 mA units. */
    if (!init(info->address, info->speed >= kUSBDeviceSpeedSuper ? 450 : 250,
        info->speed, descriptor.bMaxPacketSize0))
        return false;
    _controller = controller;
    _descriptor = descriptor;
    _currentConfigValue = info->config_value;
    _expansionData->_controllerToken = controller->nextToken();
    _expansionData->_portNumber = info->port;

    /* Location: bus, then one port nibble per hub level. */
    UInt32 location = controller->locationOf(info->parent_address);
    if (location == 0)
        location = (UInt32)info->bus_unit << 24;
    location = GetChildLocationID(location, info->port);
    _expansionData->_locationID = location;

    if (info->manufacturer[0] != '\0')
        setProperty(kUSBVendorString, info->manufacturer);
    if (info->product[0] != '\0') {
        setProperty(kUSBProductString, info->product);
        setName(info->product);
    } else {
        setName("IOUSBDevice");
    }
    if (info->serial[0] != '\0')
        setProperty(kUSBSerialNumberString, info->serial);
    return true;
}

void
IOUSBDevice::SetProperties(void)
{
    setProperty(kUSBVendorID, _descriptor.idVendor, 16);
    setProperty(kUSBProductID, _descriptor.idProduct, 16);
    setProperty(kUSBDeviceReleaseNumber, _descriptor.bcdDevice, 16);
    setProperty(kUSBDeviceClass, _descriptor.bDeviceClass, 8);
    setProperty(kUSBDeviceSubClass, _descriptor.bDeviceSubClass, 8);
    setProperty(kUSBDeviceProtocol, _descriptor.bDeviceProtocol, 8);
    setProperty(kUSBDevicePropertyLocationID, _expansionData->_locationID, 32);
}

bool
IOUSBDevice::start(IOService *provider)
{
    if (!super::start(provider))
        return false;
    SetProperties();
    _pipeZero = IOUSBPipe::ToEndpoint(&_endpointZero, this, _controller,
        static_cast<IOUSBInterface *>(NULL));
    return _pipeZero != NULL;
}

void
IOUSBDevice::stop(IOService *provider)
{
    super::stop(provider);
}

bool
IOUSBDevice::finalize(IOOptionBits options)
{
    return super::finalize(options);
}

void
IOUSBDevice::free(void)
{
    OSSafeReleaseNULL(_pipeZero);
    if (_configList != NULL) {
        for (int i = 0; i < _descriptor.bNumConfigurations; i++)
            OSSafeReleaseNULL(_configList[i]);
        IOFree(_configList, _descriptor.bNumConfigurations * sizeof(_configList[0]));
        _configList = NULL;
    }
    if (_expansionData != NULL) {
        OSSafeReleaseNULL(_expansionData->_interfaceArray);
        OSSafeReleaseNULL(_expansionData->_openInterfaces);
        if (_expansionData->_interfaceArrayLock != NULL)
            IOLockFree(_expansionData->_interfaceArrayLock);
        IOFree(_expansionData, sizeof(ExpansionData));
        _expansionData = NULL;
    }
    super::free();
}

bool
IOUSBDevice::handleOpen(IOService *forClient, IOOptionBits options, void *arg)
{
    OSSet *clients = _expansionData->_openInterfaces;

    if (clients->getCount() != 0)
        return clients->containsObject(forClient);
    return clients->setObject(forClient);
}

bool
IOUSBDevice::handleIsOpen(const IOService *forClient) const
{
    if (forClient == NULL)
        return _expansionData->_openInterfaces->getCount() != 0;
    return _expansionData->_openInterfaces->containsObject(forClient);
}

void
IOUSBDevice::handleClose(IOService *forClient, IOOptionBits options)
{
    _expansionData->_openInterfaces->removeObject(forClient);
}

IOReturn
IOUSBDevice::message(UInt32 type, IOService *provider, void *argument)
{
    return super::message(type, provider, argument);
}

bool
IOUSBDevice::terminate(IOOptionBits options)
{
    return super::terminate(options);
}

bool
IOUSBDevice::requestTerminate(IOService *provider, IOOptionBits options)
{
    return super::requestTerminate(provider, options);
}

bool
IOUSBDevice::matchPropertyTable(OSDictionary *table, SInt32 *score)
{
    static const char *const keys[] = {
        kUSBVendorID, kUSBProductID, kUSBDeviceReleaseNumber,
        kUSBDeviceClass, kUSBDeviceSubClass, kUSBDeviceProtocol,
    };
    enum { V = 1, P = 2, R = 4, C = 8, S = 16, T = 32 };
    static const EdenUSBMatchSet sets[] = {
        { V | P | R, 100000, false }, { V | P, 90000, false },
        { V | S | T, 80000, true },   { V | S, 70000, true },
        { C | S | T, 60000, false },  { C | S, 50000, false },
    };

    if (!super::matchPropertyTable(table, score))
        return false;
    return edenUSBMatch(this, table, score, keys, 6, sets, 6, _descriptor.bDeviceClass);
}

/* Configurations */

const IOUSBConfigurationDescriptor *
IOUSBDevice::GetFullConfigurationDescriptor(UInt8 configIndex)
{
    const IOUSBConfigurationDescriptor *config = NULL;
    UInt8 count = _descriptor.bNumConfigurations;

    if (configIndex >= count)
        return NULL;
    IOLockLock(_expansionData->_interfaceArrayLock);
    if (_configList == NULL) {
        _configList = static_cast<IOBufferMemoryDescriptor **>(
            IOMalloc(count * sizeof(_configList[0])));
        if (_configList != NULL)
            bzero(_configList, count * sizeof(_configList[0]));
    }
    if (_configList != NULL && _configList[configIndex] == NULL) {
        IOUSBConfigurationDescriptor header;

        if (GetConfigDescriptor(configIndex, &header, sizeof(header)) == kIOReturnSuccess &&
            header.bLength >= sizeof(header) && header.bDescriptorType == kUSBConfDesc &&
            header.wTotalLength >= sizeof(header)) {
            UInt16 total = header.wTotalLength;
            IOBufferMemoryDescriptor *buffer = IOBufferMemoryDescriptor::withCapacity(
                total, kIODirectionIn);
            if (buffer != NULL &&
                GetConfigDescriptor(configIndex, buffer->getBytesNoCopy(), total) ==
                    kIOReturnSuccess &&
                static_cast<IOUSBConfigurationDescriptor *>(
                    buffer->getBytesNoCopy())->wTotalLength == total) {
                _configList[configIndex] = buffer;
            } else {
                OSSafeReleaseNULL(buffer);
            }
        }
    }
    if (_configList != NULL && _configList[configIndex] != NULL)
        config = static_cast<const IOUSBConfigurationDescriptor *>(
            _configList[configIndex]->getBytesNoCopy());
    IOLockUnlock(_expansionData->_interfaceArrayLock);
    return config;
}

const IOUSBConfigurationDescriptor *
IOUSBDevice::FindConfig(UInt8 configValue, UInt8 *configIndex)
{
    for (UInt8 i = 0; i < _descriptor.bNumConfigurations; i++) {
        const IOUSBConfigurationDescriptor *config = GetFullConfigurationDescriptor(i);

        if (config != NULL && config->bConfigurationValue == configValue) {
            if (configIndex != NULL)
                *configIndex = i;
            return config;
        }
    }
    return NULL;
}

/* "len" bytes of a configuration; fails on a shorter answer. */
IOReturn
IOUSBDevice::GetConfigDescriptor(UInt8 configIndex, void *data, UInt32 len)
{
    IOUSBDevRequest request = {};

    if (data == NULL || len > 0xffff)
        return kIOReturnBadArgument;
    request.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqGetDescriptor;
    request.wValue = (UInt16)((kUSBConfDesc << 8) | configIndex);
    request.wLength = (UInt16)len;
    request.pData = data;
    IOReturn status = DeviceRequest(&request);
    if (status == kIOReturnSuccess && request.wLenDone < len)
        status = kIOReturnUnderrun;
    return status;
}

IOReturn
IOUSBDevice::GetConfigurationDescriptor(UInt8 configValue, void *data, UInt32 len)
{
    const IOUSBConfigurationDescriptor *config = FindConfig(configValue);

    if (config == NULL)
        return kIOUSBConfigNotFound;
    if (data == NULL)
        return kIOReturnBadArgument;
    bcopy(config, data, min(len, (UInt32)config->wTotalLength));
    return kIOReturnSuccess;
}

IOReturn
IOUSBDevice::GetDeviceDescriptor(IOUSBDeviceDescriptor *desc, UInt32 size)
{
    if (desc == NULL)
        return kIOReturnBadArgument;
    bcopy(&_descriptor, desc, min(size, (UInt32)sizeof(_descriptor)));
    return kIOReturnSuccess;
}

void
IOUSBDevice::TerminateInterfaces(bool terminate)
{
    for (;;) {
        IOLockLock(_expansionData->_interfaceArrayLock);
        OSObject *last = _expansionData->_interfaceArray->getLastObject();
        IOService *interface = OSDynamicCast(IOService, last);
        if (interface != NULL) {
            interface->retain();
            _expansionData->_interfaceArray->removeObject(
                _expansionData->_interfaceArray->getCount() - 1);
        }
        IOLockUnlock(_expansionData->_interfaceArrayLock);
        if (interface == NULL)
            break;
        if (terminate)
            interface->terminate(kIOServiceRequired | kIOServiceSynchronous);
        interface->release();
    }
}

void
IOUSBDevice::RegisterInterfaces(void)
{
    const IOUSBConfigurationDescriptor *config = FindConfig(_currentConfigValue);

    if (config == NULL)
        return;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(config);
    const uint8_t *next = NULL;
    while ((next = eden_usb_next_desc(bytes, config->wTotalLength, next,
        kUSBInterfaceDesc)) != NULL) {
        const IOUSBInterfaceDescriptor *desc =
            reinterpret_cast<const IOUSBInterfaceDescriptor *>(next);

        if (desc->bLength < sizeof(*desc) || desc->bAlternateSetting != 0)
            continue;
        IOUSBInterface *interface = IOUSBInterface::withDescriptors(config, desc);
        if (interface == NULL)
            continue;
        if (!interface->attach(this)) {
            interface->release();
            continue;
        }
        if (!interface->start(this)) {
            interface->detach(this);
            interface->release();
            continue;
        }
        IOLockLock(_expansionData->_interfaceArrayLock);
        _expansionData->_interfaceArray->setObject(interface);
        IOLockUnlock(_expansionData->_interfaceArrayLock);
        interface->registerService();
        interface->release();
    }
}

IOReturn
IOUSBDevice::SetConfiguration(IOService *forClient, UInt8 configValue,
    bool startInterfaceMatching, bool issueRemoteWakeup)
{
    if (isInactive())
        return kIOReturnNoDevice;
    if (handleIsOpen(NULL) && !handleIsOpen(forClient))
        return kIOReturnExclusiveAccess;
    if (configValue != 0 && FindConfig(configValue) == NULL)
        return kIOUSBConfigNotFound;

    TerminateInterfaces(true);

    IOUSBDevRequest request = {};
    request.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqSetConfig;
    request.wValue = configValue;
    IOReturn status = DeviceRequest(&request);
    if (status != kIOReturnSuccess)
        return status;
    _currentConfigValue = configValue;
    if (configValue != 0 && startInterfaceMatching)
        RegisterInterfaces();
    return kIOReturnSuccess;
}

IOReturn
IOUSBDevice::SetConfiguration(IOService *forClient, UInt8 configValue,
    bool startInterfaceMatching)
{
    return SetConfiguration(forClient, configValue, startInterfaceMatching, false);
}

IOReturn
IOUSBDevice::GetConfiguration(UInt8 *configNumber)
{
    IOUSBDevRequest request = {};

    if (configNumber == NULL)
        return kIOReturnBadArgument;
    request.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqGetConfig;
    request.wLength = 1;
    request.pData = configNumber;
    return DeviceRequest(&request);
}

/* Interfaces */

static bool
interfaceFits(const IOUSBInterfaceDescriptor *desc, const IOUSBFindInterfaceRequest *request)
{
    if (request == NULL)
        return true;
    return (request->bInterfaceClass == kIOUSBFindInterfaceDontCare ||
            request->bInterfaceClass == desc->bInterfaceClass) &&
        (request->bInterfaceSubClass == kIOUSBFindInterfaceDontCare ||
            request->bInterfaceSubClass == desc->bInterfaceSubClass) &&
        (request->bInterfaceProtocol == kIOUSBFindInterfaceDontCare ||
            request->bInterfaceProtocol == desc->bInterfaceProtocol) &&
        (request->bAlternateSetting == kIOUSBFindInterfaceDontCare ||
            request->bAlternateSetting == desc->bAlternateSetting);
}

IOReturn
IOUSBDevice::FindNextInterfaceDescriptor(const IOUSBConfigurationDescriptor *configDescIn,
    const IOUSBInterfaceDescriptor *intfDesc, const IOUSBFindInterfaceRequest *request,
    IOUSBInterfaceDescriptor **descOut)
{
    const IOUSBConfigurationDescriptor *config = configDescIn != NULL ?
        configDescIn : FindConfig(_currentConfigValue);

    if (config == NULL || descOut == NULL)
        return kIOReturnBadArgument;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(config);
    const uint8_t *next = reinterpret_cast<const uint8_t *>(intfDesc);
    while ((next = eden_usb_next_desc(bytes, config->wTotalLength, next,
        kUSBInterfaceDesc)) != NULL) {
        const IOUSBInterfaceDescriptor *desc =
            reinterpret_cast<const IOUSBInterfaceDescriptor *>(next);

        if (desc->bLength >= sizeof(*desc) && interfaceFits(desc, request)) {
            *descOut = const_cast<IOUSBInterfaceDescriptor *>(desc);
            return kIOReturnSuccess;
        }
    }
    *descOut = NULL;
    return kIOUSBInterfaceNotFound;
}

const IOUSBDescriptorHeader *
IOUSBDevice::FindNextDescriptor(const void *cur, UInt8 descType)
{
    const IOUSBConfigurationDescriptor *config = FindConfig(_currentConfigValue);

    if (config == NULL)
        return NULL;
    return reinterpret_cast<const IOUSBDescriptorHeader *>(eden_usb_next_desc(
        reinterpret_cast<const uint8_t *>(config), config->wTotalLength,
        static_cast<const uint8_t *>(cur), descType));
}

IOUSBInterface *
IOUSBDevice::GetInterface(const IOUSBInterfaceDescriptor *descriptor)
{
    IOUSBInterface *found = NULL;

    if (descriptor == NULL)
        return NULL;
    IOLockLock(_expansionData->_interfaceArrayLock);
    for (unsigned i = 0; i < _expansionData->_interfaceArray->getCount(); i++) {
        IOUSBInterface *interface = OSDynamicCast(IOUSBInterface,
            _expansionData->_interfaceArray->getObject(i));

        if (interface != NULL &&
            interface->GetInterfaceNumber() == descriptor->bInterfaceNumber) {
            found = interface;
            break;
        }
    }
    IOLockUnlock(_expansionData->_interfaceArrayLock);
    return found;
}

static bool
nubFits(IOUSBInterface *interface, const IOUSBFindInterfaceRequest *request)
{
    IOUSBInterfaceDescriptor desc = {};

    desc.bInterfaceClass = interface->GetInterfaceClass();
    desc.bInterfaceSubClass = interface->GetInterfaceSubClass();
    desc.bInterfaceProtocol = interface->GetInterfaceProtocol();
    desc.bAlternateSetting = interface->GetAlternateSetting();
    return interfaceFits(&desc, request);
}

IOUSBInterface *
IOUSBDevice::FindNextInterface(IOUSBInterface *current, IOUSBFindInterfaceRequest *request)
{
    IOUSBInterface *found = NULL;
    bool passed = current == NULL;

    IOLockLock(_expansionData->_interfaceArrayLock);
    for (unsigned i = 0; i < _expansionData->_interfaceArray->getCount(); i++) {
        IOUSBInterface *interface = OSDynamicCast(IOUSBInterface,
            _expansionData->_interfaceArray->getObject(i));

        if (passed && interface != NULL && nubFits(interface, request)) {
            found = interface;
            break;
        }
        if (interface == current)
            passed = true;
    }
    IOLockUnlock(_expansionData->_interfaceArrayLock);
    return found;
}

OSIterator *
IOUSBDevice::CreateInterfaceIterator(IOUSBFindInterfaceRequest *request)
{
    OSArray *matches = OSArray::withCapacity(4);

    if (matches == NULL)
        return NULL;
    for (IOUSBInterface *next = FindNextInterface(NULL, request); next != NULL;
        next = FindNextInterface(next, request))
        matches->setObject(next);
    OSIterator *iterator = OSCollectionIterator::withCollection(matches);
    matches->release();
    return iterator;
}

/* Requests on the default pipe */

IOReturn
IOUSBDevice::DeviceRequest(IOUSBDevRequest *request, UInt32 noDataTimeout,
    UInt32 completionTimeout, IOUSBCompletion *completion)
{
    if (isInactive())
        return kIOReturnNoDevice;
    return _controller->DeviceRequest(request, completion, _address, 0, noDataTimeout,
        completionTimeout, _expansionData->_controllerToken);
}

IOReturn
IOUSBDevice::DeviceRequest(IOUSBDevRequestDesc *request, UInt32 noDataTimeout,
    UInt32 completionTimeout, IOUSBCompletion *completion)
{
    if (isInactive())
        return kIOReturnNoDevice;
    return _controller->DeviceRequest(request, completion, _address, 0, noDataTimeout,
        completionTimeout, _expansionData->_controllerToken);
}

IOReturn
IOUSBDevice::DeviceRequest(IOUSBDevRequest *request, IOUSBCompletion *completion)
{
    return DeviceRequest(request, kRequestTimeoutMS, kRequestTimeoutMS, completion);
}

IOReturn
IOUSBDevice::DeviceRequest(IOUSBDevRequestDesc *request, IOUSBCompletion *completion)
{
    return DeviceRequest(request, kRequestTimeoutMS, kRequestTimeoutMS, completion);
}

IOReturn
IOUSBDevice::GetDeviceStatus(USBStatus *status)
{
    IOUSBDevRequest request = {};

    if (status == NULL)
        return kIOReturnBadArgument;
    request.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqGetStatus;
    request.wLength = sizeof(*status);
    request.pData = status;
    return DeviceRequest(&request);
}

IOReturn
IOUSBDevice::SetFeature(UInt8 feature)
{
    IOUSBDevRequest request = {};

    request.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqSetFeature;
    request.wValue = feature;
    return DeviceRequest(&request);
}

IOReturn
IOUSBDevice::GetStringDescriptor(UInt8 index, char *buf, int maxLen, UInt16 lang)
{
    UInt8 raw[255];
    IOUSBDevRequest request = {};

    if (buf == NULL || maxLen <= 0)
        return kIOReturnBadArgument;
    buf[0] = '\0';
    if (index == 0)
        return kIOReturnSuccess;
    request.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBDevice);
    request.bRequest = kUSBRqGetDescriptor;
    request.wValue = (UInt16)((kUSBStringDesc << 8) | index);
    request.wIndex = lang;
    request.wLength = sizeof(raw);
    request.pData = raw;
    IOReturn status = DeviceRequest(&request);
    if (status != kIOReturnSuccess)
        return status;

    /* UTF-16LE after a two byte header, to UTF-8. */
    UInt32 length = min((UInt32)raw[0], request.wLenDone);
    int out = 0;
    for (UInt32 i = 2; i + 1 < length; i += 2) {
        UInt32 c = raw[i] | (raw[i + 1] << 8);

        if (c >= 0xd800 && c < 0xdc00 && i + 3 < length) {
            UInt32 low = raw[i + 2] | (raw[i + 3] << 8);
            if (low >= 0xdc00 && low < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                i += 2;
            }
        }
        int bytes = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (c == 0 || out + bytes >= maxLen)
            break;
        if (bytes == 1) {
            buf[out++] = (char)c;
        } else {
            buf[out++] = (char)((0xf00 >> bytes) | (c >> (6 * (bytes - 1))));
            for (int shift = 6 * (bytes - 2); shift >= 0; shift -= 6)
                buf[out++] = (char)(0x80 | ((c >> shift) & 0x3f));
        }
    }
    buf[out] = '\0';
    return kIOReturnSuccess;
}

/* Port operations */

IOReturn
IOUSBDevice::ReEnumerateDevice(UInt32 options)
{
    eden_usb_dev *dev = _controller->copyDevice(_address, _expansionData->_controllerToken);

    if (dev == NULL)
        return kIOReturnNoDevice;
    int error = eden_usb_dev_reenumerate(dev);
    eden_usb_dev_release(dev);
    return error == EDEN_USB_OK ? kIOReturnSuccess :
        error == EDEN_USB_NODEV ? kIOReturnNoDevice : kIOReturnUnsupported;
}

IOReturn
IOUSBDevice::ResetDevice(void)
{
    /* A port reset here means a new enumeration. */
    return ReEnumerateDevice(0);
}

IOReturn
IOUSBDevice::SuspendDevice(bool suspend)
{
    return kIOReturnUnsupported;
}

IOReturn
IOUSBDevice::GetDeviceInformation(UInt32 *info)
{
    return kIOReturnUnsupported;
}

/* No extra power beyond the port's budget is handed out. */
UInt32
IOUSBDevice::RequestExtraPower(UInt32 type, UInt32 requestedPower)
{
    return 0;
}

IOReturn
IOUSBDevice::ReturnExtraPower(UInt32 type, UInt32 returnedPower)
{
    return returnedPower == 0 ? kIOReturnSuccess : kIOReturnBadArgument;
}

UInt32
IOUSBDevice::GetExtraPowerAllocated(UInt32 type)
{
    return 0;
}

bool
IOUSBDevice::DoLocationOverrideAndModelMatch(void)
{
    return false;
}

void
IOUSBDevice::DisplayNotEnoughPowerNotice(void)
{
    IOLog("IOUSBFamily: %s needs more power than its port supplies\n", getName());
}

void
IOUSBDevice::DisplayUserNotification(UInt32 notificationType)
{
    IOLog("IOUSBFamily: %s: notification %u\n", getName(), (unsigned)notificationType);
}

void
IOUSBDevice::SetPort(void *port)
{
    _port = port;
}

void
IOUSBDevice::SetHubParent(IOUSBHubPolicyMaker *hubParent)
{
    _expansionData->_hubPolicyMaker = hubParent;
}

IOUSBHubPolicyMaker *
IOUSBDevice::GetHubParent(void)
{
    return _expansionData->_hubPolicyMaker;
}

void
IOUSBDevice::OpenOrCloseAllInterfacePipes(bool open)
{
    for (IOUSBInterface *next = FindNextInterface(NULL, NULL); next != NULL;
        next = FindNextInterface(next, NULL)) {
        if (open)
            next->ReopenPipes();
        else
            next->UnlinkPipes();
    }
}

/* Pipes */

IOUSBPipe *
IOUSBDevice::GetPipeZero(void)
{
    return _pipeZero;
}

IOUSBPipe *
IOUSBDevice::MakePipe(const IOUSBEndpointDescriptor *ep, IOUSBInterface *interface)
{
    return IOUSBPipe::ToEndpoint(ep, this, _controller, interface);
}

IOUSBPipe *
IOUSBDevice::MakePipe(const IOUSBEndpointDescriptor *ep)
{
    return MakePipe(ep, static_cast<IOUSBInterface *>(NULL));
}

IOUSBPipeV2 *
IOUSBDevice::MakePipe(const IOUSBEndpointDescriptor *ep,
    IOUSBSuperSpeedEndpointCompanionDescriptor *sscd, IOUSBInterface *interface)
{
    return IOUSBPipeV2::ToEndpoint(ep, sscd, this, _controller, interface);
}

/* Fields */

void IOUSBDevice::SetAddress(USBDeviceAddress address) { _address = address; }
USBDeviceAddress IOUSBDevice::GetAddress(void) { return _address; }
void IOUSBDevice::SetControllerToken(UInt64 token) { _expansionData->_controllerToken = token; }
UInt64 IOUSBDevice::GetControllerToken(void) const { return _expansionData->_controllerToken; }
UInt8 IOUSBDevice::GetSpeed(void) { return _speed; }
IOUSBController *IOUSBDevice::GetBus(void) { return _controller; }
UInt32 IOUSBDevice::GetBusPowerAvailable(void) { return _busPowerAvailable; }
void IOUSBDevice::SetBusPowerAvailable(UInt32 newPower) { _busPowerAvailable = newPower; }
UInt8 IOUSBDevice::GetMaxPacketSize(void) { return _descriptor.bMaxPacketSize0; }
UInt16 IOUSBDevice::GetVendorID(void) { return _descriptor.idVendor; }
UInt16 IOUSBDevice::GetProductID(void) { return _descriptor.idProduct; }
UInt16 IOUSBDevice::GetDeviceRelease(void) { return _descriptor.bcdDevice; }
UInt8 IOUSBDevice::GetNumConfigurations(void) { return _descriptor.bNumConfigurations; }
UInt8 IOUSBDevice::GetManufacturerStringIndex(void) { return _descriptor.iManufacturer; }
UInt8 IOUSBDevice::GetProductStringIndex(void) { return _descriptor.iProduct; }
UInt8 IOUSBDevice::GetSerialNumberStringIndex(void) { return _descriptor.iSerialNumber; }
UInt16 IOUSBDevice::GetbcdUSB(void) { return _descriptor.bcdUSB; }
UInt8 IOUSBDevice::GetDeviceClass(void) { return _descriptor.bDeviceClass; }
UInt8 IOUSBDevice::GetDeviceSubClass(void) { return _descriptor.bDeviceSubClass; }
UInt8 IOUSBDevice::GetProtocol(void) { return _descriptor.bDeviceProtocol; }
UInt32 IOUSBDevice::GetLocationID(void) { return _expansionData->_locationID; }

UInt32
IOUSBDevice::GetChildLocationID(UInt32 parentLocationID, int port)
{
    for (int shift = 20; shift >= 0; shift -= 4)
        if (((parentLocationID >> shift) & 15) == 0)
            return parentLocationID | ((UInt32)(port & 15) << shift);
    return parentLocationID;
}
