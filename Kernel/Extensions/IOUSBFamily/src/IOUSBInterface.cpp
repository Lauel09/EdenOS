/*
 * IOUSBInterface.cpp - PureDarwin reconstruction (Apple's original was 0
 * bytes; only IOUSBInterface.h survived). Implements withDescriptors/init,
 * property publishing (so IOKit personality matching on interface class/
 * subclass/protocol/vendor/product works), and FindNextPipe/GetPipeObj
 * (synchronous, no command gate - matches IOUSBController's approach here).
 */

#include <IOKit/usb/IOUSBInterface.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBPipe.h>
#include <IOKit/usb/IOUSBController.h>
#include <IOKit/usb/IOUSBLog.h>
#include <IOKit/IOLib.h>

#define super IOUSBNub

OSDefineMetaClassAndStructors(IOUSBInterface, IOUSBNub)

OSMetaClassDefineReservedUnused(IOUSBInterface, 10)
OSMetaClassDefineReservedUnused(IOUSBInterface, 11)
OSMetaClassDefineReservedUnused(IOUSBInterface, 12)
OSMetaClassDefineReservedUnused(IOUSBInterface, 13)
OSMetaClassDefineReservedUnused(IOUSBInterface, 14)
OSMetaClassDefineReservedUnused(IOUSBInterface, 15)
OSMetaClassDefineReservedUnused(IOUSBInterface, 16)
OSMetaClassDefineReservedUnused(IOUSBInterface, 17)
OSMetaClassDefineReservedUnused(IOUSBInterface, 18)
OSMetaClassDefineReservedUnused(IOUSBInterface, 19)

static bool
matchUSBNumber(OSDictionary *table, const char *key, UInt32 value)
{
    OSObject *obj = table->getObject(key);
    if (!obj)
        return true;
    OSNumber *num = OSDynamicCast(OSNumber, obj);
    if (!num)
        return false;
    return num->unsigned32BitValue() == value;
}

IOUSBInterface *IOUSBInterface::withDescriptors(const IOUSBConfigurationDescriptor *cfDesc,
                                                 const IOUSBInterfaceDescriptor *ifDesc)
{
    IOUSBInterface *me = OSTypeAlloc(IOUSBInterface);
    if (me && !me->init(cfDesc, ifDesc)) {
        me->release();
        return NULL;
    }
    return me;
}

bool IOUSBInterface::init(const IOUSBConfigurationDescriptor *cfDesc, const IOUSBInterfaceDescriptor *ifDesc)
{
    if (!super::init())
        return false;

    _expansionData = (ExpansionData *)IOMalloc(sizeof(ExpansionData));
    if (!_expansionData)
        return false;
    bzero(_expansionData, sizeof(ExpansionData));

    bzero(_pipeList, sizeof(_pipeList));
    _configDesc = cfDesc;
    _interfaceDesc = ifDesc;
    _device = NULL;

    _bInterfaceNumber   = ifDesc->bInterfaceNumber;
    _bAlternateSetting  = ifDesc->bAlternateSetting;
    _bNumEndpoints      = ifDesc->bNumEndpoints;
    _bInterfaceClass    = ifDesc->bInterfaceClass;
    _bInterfaceSubClass = ifDesc->bInterfaceSubClass;
    _bInterfaceProtocol = ifDesc->bInterfaceProtocol;
    _iInterface         = ifDesc->iInterface;
    return true;
}

bool IOUSBInterface::start(IOService *provider)
{
    _device = OSDynamicCast(IOUSBDevice, provider);
    if (!super::start(provider))
        return false;
    if (!_device)
        return false;
    SetProperties();
    CreatePipes();
    return true;
}

void IOUSBInterface::stop(IOService *provider)
{
    ClosePipes();
    super::stop(provider);
}

bool IOUSBInterface::finalize(IOOptionBits options) { return super::finalize(options); }
bool IOUSBInterface::terminate(IOOptionBits options) { return super::terminate(options); }

bool IOUSBInterface::handleIsOpen(const IOService *forClient) const { return super::handleIsOpen(forClient); }
bool IOUSBInterface::handleOpen(IOService *forClient, IOOptionBits options, void *arg)
{
    if (!_expansionData || !forClient)
        return false;
    if (_expansionData->_openClient && _expansionData->_openClient != forClient)
        return false;
    if (!super::handleOpen(forClient, options, arg))
        return false;
    _expansionData->_openClient = forClient;
    return true;
}
void IOUSBInterface::handleClose(IOService *forClient, IOOptionBits options)
{
    if (_expansionData && _expansionData->_openClient == forClient)
        _expansionData->_openClient = NULL;
    super::handleClose(forClient, options);
}
bool IOUSBInterface::open(IOService *forClient, IOOptionBits options, void *arg) { return super::open(forClient, options, arg); }
void IOUSBInterface::close(IOService *forClient, IOOptionBits options) { super::close(forClient, options); }

IOReturn IOUSBInterface::message(UInt32 type, IOService *provider, void *argument)
{
    return super::message(type, provider, argument);
}

IOReturn IOUSBInterface::DeviceRequest(IOUSBDevRequest *request, IOUSBCompletion *completion)
{
    if (!_device)
        return kIOReturnNotAttached;
    return _device->DeviceRequest(request, completion);
}

IOReturn IOUSBInterface::DeviceRequest(IOUSBDevRequestDesc *request, IOUSBCompletion *completion)
{
    if (!_device)
        return kIOReturnNotAttached;
    return _device->DeviceRequest(request, completion);
}

bool IOUSBInterface::matchPropertyTable(OSDictionary *table, SInt32 *score)
{
    if (!super::matchPropertyTable(table, score))
        return false;
    if (!matchUSBNumber(table, kUSBInterfaceNumber, _bInterfaceNumber))
        return false;
    if (!matchUSBNumber(table, kUSBInterfaceClass, _bInterfaceClass))
        return false;
    if (!matchUSBNumber(table, kUSBInterfaceSubClass, _bInterfaceSubClass))
        return false;
    if (!matchUSBNumber(table, kUSBInterfaceProtocol, _bInterfaceProtocol))
        return false;
    if (_device) {
        if (!matchUSBNumber(table, kUSBVendorID, _device->GetVendorID()))
            return false;
        if (!matchUSBNumber(table, kUSBProductID, _device->GetProductID()))
            return false;
        if (!matchUSBNumber(table, kUSBDeviceReleaseNumber, _device->GetDeviceRelease()))
            return false;
    }
    return true;
}

void IOUSBInterface::free()
{
    ClosePipes();
    if (_expansionData) { IOFree(_expansionData, sizeof(ExpansionData)); _expansionData = NULL; }
    super::free();
}

void IOUSBInterface::SetProperties(void)
{
    setProperty(kUSBInterfaceNumber, (unsigned long long)_bInterfaceNumber, 8);
    setProperty(kUSBInterfaceClass, (unsigned long long)_bInterfaceClass, 8);
    setProperty(kUSBInterfaceSubClass, (unsigned long long)_bInterfaceSubClass, 8);
    setProperty(kUSBInterfaceProtocol, (unsigned long long)_bInterfaceProtocol, 8);
    if (_device) {
        setProperty(kUSBVendorID, (unsigned long long)_device->GetVendorID(), 16);
        setProperty(kUSBProductID, (unsigned long long)_device->GetProductID(), 16);
        setProperty(kUSBDeviceReleaseNumber, (unsigned long long)_device->GetDeviceRelease(), 16);
    }
}

IOReturn IOUSBInterface::CreatePipes(void)
{
    if (!_device || !_configDesc || !_interfaceDesc) return kIOReturnNotAttached;

    const UInt8 *base = (const UInt8 *)_configDesc;
    UInt16 total = _configDesc->wTotalLength;
    UInt32 off = (UInt32)((const UInt8 *)_interfaceDesc - base) + _interfaceDesc->bLength;
    UInt8 found = 0;

    while (off + 2 <= total && found < _bNumEndpoints) {
        UInt8 len = base[off];
        UInt8 type = base[off + 1];
        if (len < 2 || off + len > total) break;

        if (type == kUSBInterfaceDesc) {
            /* Ran into the next interface (or alt setting) - endpoints for
             * this interface/altsetting are exhausted. */
            break;
        }
        if (type == kUSBEndpointDesc && len >= 7) {
            const IOUSBEndpointDescriptor *epd = (const IOUSBEndpointDescriptor *)(base + off);
            IOUSBPipe *pipe = _device->MakePipe(epd, this);
            if (pipe) {
                UInt8 idx = (epd->bEndpointAddress & 0x0F) +
                            ((epd->bEndpointAddress & 0x80) ? (kUSBMaxPipes / 2) : 0);
                if (idx < kUSBMaxPipes) _pipeList[idx] = pipe;
            }
            found++;
        }
        off += len;
    }
    return kIOReturnSuccess;
}

void IOUSBInterface::ClosePipes(void)
{
    for (int i = 0; i < kUSBMaxPipes; i++) {
        if (_pipeList[i]) {
            _pipeList[i]->Abort();
            _pipeList[i]->release();
            _pipeList[i] = NULL;
        }
    }
}

IOReturn IOUSBInterface::ResetPipes(void) { return kIOReturnSuccess; }
IOReturn IOUSBInterface::AbortPipesGated(void) { return kIOReturnSuccess; }
IOReturn IOUSBInterface::ClosePipesGated(bool close) { ClosePipes(); return kIOReturnSuccess; }
IOReturn IOUSBInterface::ReopenPipesGated() { return CreatePipes(); }
void IOUSBInterface::RememberStreamsGated(void) { }
IOReturn IOUSBInterface::RecreateStreamsGated(void) { return kIOReturnSuccess; }

IOUSBPipe *IOUSBInterface::GetPipeObj(UInt8 index)
{
    if (index >= kUSBMaxPipes) return NULL;
    return _pipeList[index];
}

IOUSBPipe *IOUSBInterface::FindNextPipe(IOUSBPipe *current, IOUSBFindEndpointRequest *request)
{
    return FindNextPipe(current, request, false);
}

IOUSBPipe *IOUSBInterface::FindNextPipe(IOUSBPipe *current, IOUSBFindEndpointRequest *request, bool withRetain)
{
    int start = 0;
    if (current) {
        for (int i = 0; i < kUSBMaxPipes; i++)
            if (_pipeList[i] == current) { start = i + 1; break; }
    }
    for (int i = start; i < kUSBMaxPipes; i++) {
        IOUSBPipe *p = _pipeList[i];
        if (!p) continue;
        if (request) {
            if (request->type != kUSBAnyType && request->type != p->GetType()) continue;
            if (request->direction != kUSBAnyDirn && request->direction != p->GetDirection()) continue;
        }
        if (withRetain) p->retain();
        return p;
    }
    return NULL;
}

const IOUSBInterfaceDescriptor *IOUSBInterface::FindNextAltInterface(const IOUSBInterfaceDescriptor *current,
                                                                      IOUSBFindInterfaceRequest *request)
{
    if (!_configDesc) return NULL;
    const UInt8 *base = (const UInt8 *)_configDesc;
    UInt16 total = _configDesc->wTotalLength;
    UInt32 off = current ? (UInt32)((const UInt8 *)current - base) + current->bLength : 0;

    while (off + 2 <= total) {
        UInt8 len = base[off];
        UInt8 type = base[off + 1];
        if (len < 2 || off + len > total) break;
        if (type == kUSBInterfaceDesc && len >= sizeof(IOUSBInterfaceDescriptor)) {
            const IOUSBInterfaceDescriptor *ifd = (const IOUSBInterfaceDescriptor *)(base + off);
            if (ifd->bInterfaceNumber == _bInterfaceNumber)
                return ifd;
        }
        off += len;
    }
    return NULL;
}

UInt8 IOUSBInterface::hex2char(UInt8 digit)
{
    return (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
}

UInt16 IOUSBInterface::CalculateFullMaxPacketSize(IOUSBEndpointDescriptor *ed,
                                                   IOUSBSuperSpeedEndpointCompanionDescriptor *sscd)
{
    return ed ? ed->wMaxPacketSize : 0;
}

/* Accessors over the parsed interface descriptor cached by init(). */
IOUSBDevice *IOUSBInterface::GetDevice() { return _device; }
UInt8 IOUSBInterface::GetInterfaceNumber() { return _bInterfaceNumber; }
UInt8 IOUSBInterface::GetAlternateSetting() { return _bAlternateSetting; }
UInt8 IOUSBInterface::GetNumEndpoints() { return _bNumEndpoints; }
UInt8 IOUSBInterface::GetInterfaceClass() { return _bInterfaceClass; }
UInt8 IOUSBInterface::GetInterfaceSubClass() { return _bInterfaceSubClass; }
UInt8 IOUSBInterface::GetInterfaceProtocol() { return _bInterfaceProtocol; }
UInt8 IOUSBInterface::GetInterfaceStringIndex() { return _iInterface; }

UInt8 IOUSBInterface::GetConfigValue()
{
    UInt8 value = 0;
    if (_device)
        _device->GetConfiguration(&value);
    return value;
}

const IOUSBDescriptorHeader *
IOUSBInterface::FindNextAssociatedDescriptor(const void *current, UInt8 type)
{
    if (!_configDesc || !_interfaceDesc) return NULL;
    const UInt8 *base = (const UInt8 *)_configDesc;
    UInt16 total = _configDesc->wTotalLength;
    UInt32 off;
    if (current) {
        const UInt8 *p = (const UInt8 *)current;
        if (p < base || p >= base + total) return NULL;
        off = (UInt32)(p - base) + ((const IOUSBDescriptorHeader *)current)->bLength;
    } else {
        off = (UInt32)((const UInt8 *)_interfaceDesc - base) + _interfaceDesc->bLength;
    }
    while (off + 2 <= total) {
        UInt8 len = base[off];
        UInt8 descType = base[off + 1];
        if (len < 2 || off + len > total) break;
        if (type == kUSBAnyDesc || descType == type)
            return (const IOUSBDescriptorHeader *)(base + off);
        off += len;
    }
    return NULL;
}

IOReturn IOUSBInterface::SetAlternateInterface(IOService *forClient, UInt16 alternateSetting)
{
    if (!_device || !_configDesc) return kIOReturnNotAttached;
    if (forClient && !handleIsOpen(forClient)) return kIOReturnExclusiveAccess;

    const IOUSBInterfaceDescriptor *target = NULL;
    const IOUSBInterfaceDescriptor *current = _interfaceDesc;
    while ((current = FindNextAltInterface(current, NULL)) != NULL) {
        if (current->bAlternateSetting == alternateSetting) { target = current; break; }
    }
    if (!target) return kIOUSBInterfaceNotFound;

    IOUSBDevRequest req;
    req.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBInterface);
    req.bRequest = kUSBRqSetInterface;
    req.wValue = (UInt16)alternateSetting;
    req.wIndex = _bInterfaceNumber;
    req.wLength = 0;
    req.pData = NULL;
    IOReturn ret = _device->DeviceRequest(&req, NULL);
    if (ret != kIOReturnSuccess) return ret;

    ClosePipes();
    _interfaceDesc = target;
    _bAlternateSetting = target->bAlternateSetting;
    _bNumEndpoints = target->bNumEndpoints;
    _bInterfaceClass = target->bInterfaceClass;
    _bInterfaceSubClass = target->bInterfaceSubClass;
    _bInterfaceProtocol = target->bInterfaceProtocol;
    _iInterface = target->iInterface;
    return CreatePipes();
}

void IOUSBInterface::UnlinkPipes() { ClosePipes(); }

void IOUSBInterface::ReopenPipes()
{
    ClosePipes();
    CreatePipes();
}

IOReturn IOUSBInterface::RememberStreams()
{
    if (!_expansionData) return kIOReturnBadArgument;
    for (int i = 0; i < kUSBMaxPipes; i++) {
        _expansionData->_RememberedStreams[i] = 0;
        IOUSBPipeV2 *pipeV2 = _pipeList[i] ? OSDynamicCast(IOUSBPipeV2, _pipeList[i]) : NULL;
        if (pipeV2)
            _expansionData->_RememberedStreams[i] = pipeV2->SupportsStreams();
    }
    return kIOReturnSuccess;
}

IOReturn IOUSBInterface::RecreateStreams()
{
    if (!_expansionData) return kIOReturnBadArgument;
    for (int i = 0; i < kUSBMaxPipes; i++) {
        if (!_expansionData->_RememberedStreams[i] || !_pipeList[i]) continue;
        IOUSBPipeV2 *pipeV2 = OSDynamicCast(IOUSBPipeV2, _pipeList[i]);
        if (!pipeV2) continue;
        IOReturn ret = pipeV2->CreateStreams(_expansionData->_RememberedStreams[i]);
        if (ret != kIOReturnSuccess) return ret;
    }
    return kIOReturnSuccess;
}

/* SDK USB.h: kIOUSBEndpointNotFound = iokit_usb_err(0x57). */
#ifndef kIOUSBEndpointNotFound
#define kIOUSBEndpointNotFound iokit_usb_err(0x57)
#endif

/* SDK mungeMaxPacketSize: fold HS additional-transaction bits into MPS. */
static UInt16 FullMaxPacketSize(const IOUSBEndpointDescriptor *ep)
{
    UInt16 w = ep->wMaxPacketSize;
    if (w > 1024)
        return (UInt16)(((w >> kUSB_HSFSEPDesc_wMaxPacketSize_Mult_Shift) + 1) *
                        (w & kUSB_EPDesc_wMaxPacketSize_MPS_Mask));
    return (UInt16)(w & kUSB_EPDesc_wMaxPacketSize_MPS_Mask);
}

static const IOUSBEndpointDescriptor *
FindEndpointFor(const IOUSBConfigurationDescriptor *configDesc, UInt8 alternateSetting,
                UInt8 endpointNumber, UInt8 direction,
                const IOUSBSuperSpeedEndpointCompanionDescriptor **sscdOut)
{
    const UInt8 *base = (const UInt8 *)configDesc;
    UInt16 total = configDesc->wTotalLength;
    UInt32 off = configDesc->bLength;
    bool inAlt = false;
    if (sscdOut) *sscdOut = NULL;
    while (off + 2 <= total) {
        UInt8 len = base[off];
        UInt8 type = base[off + 1];
        if (len < 2 || off + len > total) break;
        if (type == kUSBInterfaceDesc && len >= sizeof(IOUSBInterfaceDescriptor)) {
            const IOUSBInterfaceDescriptor *ifd = (const IOUSBInterfaceDescriptor *)(base + off);
            inAlt = (ifd->bAlternateSetting == alternateSetting);
        } else if (inAlt && type == kUSBEndpointDesc && len >= sizeof(IOUSBEndpointDescriptor)) {
            const IOUSBEndpointDescriptor *epd = (const IOUSBEndpointDescriptor *)(base + off);
            UInt8 epDir = (epd->bEndpointAddress & 0x80) ? kUSBIn : kUSBOut;
            if ((epd->bEndpointAddress & 0x0F) == endpointNumber &&
                (endpointNumber == 0 || epDir == direction)) {
                if (sscdOut && off + len + 2 <= total) {
                    UInt8 nextLen = base[off + len];
                    UInt8 nextType = base[off + len + 1];
                    if (nextType == kUSBSuperSpeedEndpointCompanion && nextLen >= 6 &&
                        off + len + nextLen <= total)
                        *sscdOut = (const IOUSBSuperSpeedEndpointCompanionDescriptor *)(base + off + len);
                }
                return epd;
            }
        }
        off += len;
    }
    return NULL;
}

IOReturn IOUSBInterface::GetEndpointProperties(UInt8 alternateSetting, UInt8 endpointNumber,
                                               UInt8 direction, UInt8 *transferType,
                                               UInt16 *maxPacketSize, UInt8 *interval)
{
    if (!_configDesc) return kIOReturnBadArgument;
    const IOUSBEndpointDescriptor *epd =
        FindEndpointFor(_configDesc, alternateSetting, endpointNumber, direction, NULL);
    if (!epd) return kIOUSBEndpointNotFound;
    if (transferType) *transferType = epd->bmAttributes & 0x03;
    if (maxPacketSize) *maxPacketSize = FullMaxPacketSize(epd);
    if (interval) *interval = epd->bInterval;
    return kIOReturnSuccess;
}

IOReturn IOUSBInterface::GetEndpointPropertiesV3(IOUSBEndpointProperties *endpointProperties)
{
    if (!endpointProperties) return kIOReturnBadArgument;
    if (!_configDesc) return kIOReturnBadArgument;
    const IOUSBSuperSpeedEndpointCompanionDescriptor *sscd = NULL;
    const IOUSBEndpointDescriptor *epd = FindEndpointFor(_configDesc,
        endpointProperties->bAlternateSetting, endpointProperties->bEndpointNumber,
        endpointProperties->bDirection, &sscd);
    if (!epd) return kIOUSBEndpointNotFound;

    endpointProperties->bTransferType = epd->bmAttributes & 0x03;
    endpointProperties->bUsageType =
        (epd->bmAttributes & kUSB_EPDesc_bmAttributes_UsageType_Mask) >>
        kUSB_EPDesc_bmAttributes_UsageType_Shift;
    endpointProperties->bSyncType =
        (epd->bmAttributes & kUSB_EPDesc_bmAttributes_SyncType_Mask) >>
        kUSB_EPDesc_bmAttributes_SyncType_Shift;
    endpointProperties->bInterval = epd->bInterval;
    endpointProperties->wMaxPacketSize = FullMaxPacketSize(epd);
    UInt8 hsMult = (UInt8)((epd->wMaxPacketSize &
                            kUSB_HSFSEPDesc_wMaxPacketSize_Mult_Mask) >>
                           kUSB_HSFSEPDesc_wMaxPacketSize_Mult_Shift);
    if (sscd) {
        endpointProperties->bMaxBurst = sscd->bMaxBurst;
        endpointProperties->bMaxStreams = (endpointProperties->bTransferType == kUSBBulk)
            ? (UInt8)((sscd->bmAttributes >> 2) & 0x07) : 0;
        endpointProperties->bMult = (endpointProperties->bTransferType == kUSBIsoc)
            ? (UInt8)(sscd->bmAttributes & 0x03) : hsMult;
        endpointProperties->wBytesPerInterval = sscd->wBytesPerInterval;
    } else {
        endpointProperties->bMaxBurst = 0;
        endpointProperties->bMaxStreams = 0;
        endpointProperties->bMult = hsMult;
        endpointProperties->wBytesPerInterval =
            (endpointProperties->bTransferType == kUSBIsoc)
                ? endpointProperties->wMaxPacketSize : 0;
    }
    return kIOReturnSuccess;
}

IOReturn IOUSBInterface::GetInterfaceStatus(USBStatus *status)
{
    if (!status) return kIOReturnBadArgument;
    if (!_device) return kIOReturnNotAttached;
    UInt16 raw = 0;
    IOUSBDevRequest req;
    req.bmRequestType = USBmakebmRequestType(kUSBIn, kUSBStandard, kUSBInterface);
    req.bRequest = kUSBRqGetStatus;
    req.wValue = 0;
    req.wIndex = _bInterfaceNumber;
    req.wLength = sizeof(raw);
    req.pData = &raw;
    IOReturn ret = _device->DeviceRequest(&req, NULL);
    if (ret == kIOReturnSuccess) *status = raw;
    return ret;
}

IOReturn IOUSBInterface::SetFunctionSuspendFeature(UInt8 options)
{
    if (!_device) return kIOReturnNotAttached;
    IOUSBDevRequest req;
    req.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBInterface);
    req.bRequest = kUSBRqSetFeature;
    /* FUNCTION_SUSPEND options live in the wValue high byte. */
    req.wValue = (UInt16)(((UInt16)options << 8) | kUSBFeatureFunctionSuspend);
    req.wIndex = _bInterfaceNumber;
    req.wLength = 0;
    req.pData = NULL;
    return _device->DeviceRequest(&req, NULL);
}

IOReturn IOUSBInterface::EnableRemoteWake(bool enable)
{
    if (!_device) return kIOReturnNotAttached;
    IOUSBDevRequest req;
    req.bmRequestType = USBmakebmRequestType(kUSBOut, kUSBStandard, kUSBInterface);
    req.bRequest = enable ? kUSBRqSetFeature : kUSBRqClearFeature;
    req.wValue = kUSBFeatureDeviceRemoteWakeup;
    req.wIndex = _bInterfaceNumber;
    req.wLength = 0;
    req.pData = NULL;
    return _device->DeviceRequest(&req, NULL);
}
