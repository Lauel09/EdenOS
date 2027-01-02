/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOUSBPipeV2.cpp - the SuperSpeed-aware pipe class
 * (IOUSBPipeV2.h). Stream 0 goes through the plain controller path, exactly
 * as IOUSBPipe's Read/Write delegate here for stream 0; real streams go to
 * IOUSBControllerV2 stream UIMs, which no controller here implements yet.
 */

#include <IOKit/usb/IOUSBPipeV2.h>
#include <IOKit/usb/IOUSBControllerV2.h>
#include <IOKit/usb/IOUSBDevice.h>
#include <IOKit/usb/IOUSBInterface.h>

#define super IOUSBPipe

#define _CORRECTSTATUS _expansionData->_correctStatus
#define _INTERFACE     _expansionData->_interface

OSDefineMetaClassAndStructors(IOUSBPipeV2, IOUSBPipe)

OSMetaClassDefineReservedUnused(IOUSBPipeV2, 0)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 1)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 2)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 3)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 4)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 5)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 6)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 7)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 8)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 9)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 10)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 11)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 12)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 13)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 14)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 15)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 16)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 17)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 18)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 19)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 20)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 21)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 22)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 23)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 24)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 25)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 26)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 27)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 28)
OSMetaClassDefineReservedUnused(IOUSBPipeV2, 29)

bool
IOUSBPipeV2::InitToEndpoint(const IOUSBEndpointDescriptor *endpoint,
                            IOUSBSuperSpeedEndpointCompanionDescriptor *sscd, UInt8 speed,
                            USBDeviceAddress address, IOUSBController *controller,
                            IOUSBDevice *device, IOUSBInterface *interface)
{
    _sscd = sscd;
    _maxStream = 0;
    _maxBurst = 0;
    _configuredStreams = 0;
    _mult = 0;
    _bytesPerInterval = 0;

    if (sscd) {
        _maxBurst = sscd->bMaxBurst;
        _bytesPerInterval = sscd->wBytesPerInterval;
        /* SuperSpeed companion bmAttributes: bits 4:2 are the bulk
         * MaxStreams exponent, bits 1:0 the isoc Mult. */
        if ((endpoint->bmAttributes & 0x03) == kUSBBulk)
            _maxStream = (sscd->bmAttributes >> 2) & 0x07;
        else if ((endpoint->bmAttributes & 0x03) == kUSBIsoc)
            _mult = sscd->bmAttributes & 0x03;
    }
    if (_mult == 0 && endpoint)
        _mult = (endpoint->wMaxPacketSize & kUSB_HSFSEPDesc_wMaxPacketSize_Mult_Mask) >>
                kUSB_HSFSEPDesc_wMaxPacketSize_Mult_Shift;

    return IOUSBPipe::InitToEndpoint(endpoint, speed, address, controller, device, interface);
}

IOUSBPipeV2 *
IOUSBPipeV2::ToEndpoint(const IOUSBEndpointDescriptor *endpoint,
                        IOUSBSuperSpeedEndpointCompanionDescriptor *sscd,
                        IOUSBDevice *device, IOUSBController *controller,
                        IOUSBInterface *interface)
{
    IOUSBPipeV2 *me = new IOUSBPipeV2;
    if (!me || !device)
        return NULL;
    if (!me->InitToEndpoint(endpoint, sscd, device->GetSpeed(), device->GetAddress(),
                            controller, device, interface)) {
        me->release();
        return NULL;
    }
    return me;
}

IOReturn
IOUSBPipeV2::SetPipePolicy(UInt16 maxPacketSize, UInt8 maxInterval)
{
    return IOUSBPipe::SetPipePolicy(maxPacketSize, maxInterval);
}

IOReturn
IOUSBPipeV2::Read(UInt32 streamID, IOMemoryDescriptor *buffer,
                  UInt32 noDataTimeout, UInt32 completionTimeout,
                  IOByteCount reqCount, IOUSBCompletion *completion,
                  IOByteCount *bytesRead)
{
    if (!buffer || buffer->getLength() < reqCount || !_controller)
        return kIOReturnBadArgument;
    if (_expansionData && _CORRECTSTATUS == kIOUSBPipeStalled)
        return kIOUSBPipeStalled;

    IOUSBCompletion tap;
    IOUSBCompletion *done = completion;
    if (!done) {
        if (bytesRead)
            *bytesRead = 0;
        tap.target = NULL;
        tap.action = &IOUSBSyncCompletion;
        tap.parameter = bytesRead;
        done = &tap;
    } else if (!done->action) {
        return kIOReturnBadArgument;
    }

    IOReturn err;
    if (streamID == 0) {
        err = _controller->Read(buffer, _address, &_endpoint, done,
                                noDataTimeout, completionTimeout, reqCount);
    } else {
        IOUSBControllerV2 *controllerV2 = OSDynamicCast(IOUSBControllerV2, _controller);
        if (!controllerV2)
            return kIOReturnUnsupported;
        err = controllerV2->ReadStream(streamID, buffer, _address, &_endpoint, done,
                                       noDataTimeout, completionTimeout, reqCount);
    }
    if (!completion && err && err != kIOUSBTransactionTimeout && err != kIOReturnAborted && _expansionData)
        _CORRECTSTATUS = kIOUSBPipeStalled;
    if (err == kIOUSBPipeStalled && _expansionData)
        _CORRECTSTATUS = kIOUSBPipeStalled;
    return err;
}

IOReturn
IOUSBPipeV2::Write(UInt32 streamID, IOMemoryDescriptor *buffer,
                   UInt32 noDataTimeout, UInt32 completionTimeout,
                   IOByteCount reqCount, IOUSBCompletion *completion)
{
    if (!buffer || buffer->getLength() < reqCount || !_controller)
        return kIOReturnBadArgument;
    if (_expansionData && _CORRECTSTATUS == kIOUSBPipeStalled)
        return kIOUSBPipeStalled;

    IOUSBCompletion tap;
    IOUSBCompletion *done = completion;
    if (!done) {
        tap.target = NULL;
        tap.action = &IOUSBSyncCompletion;
        tap.parameter = NULL;
        done = &tap;
    } else if (!done->action) {
        return kIOReturnBadArgument;
    }

    IOReturn err;
    if (streamID == 0) {
        err = _controller->Write(buffer, _address, &_endpoint, done,
                                 noDataTimeout, completionTimeout, reqCount);
    } else {
        IOUSBControllerV2 *controllerV2 = OSDynamicCast(IOUSBControllerV2, _controller);
        if (!controllerV2)
            return kIOReturnUnsupported;
        err = controllerV2->WriteStream(streamID, buffer, _address, &_endpoint, done,
                                        noDataTimeout, completionTimeout, reqCount);
    }
    if (!completion && err && err != kIOUSBTransactionTimeout && err != kIOReturnAborted && _expansionData)
        _CORRECTSTATUS = kIOUSBPipeStalled;
    if (err == kIOUSBPipeStalled && _expansionData)
        _CORRECTSTATUS = kIOUSBPipeStalled;
    return err;
}

UInt32
IOUSBPipeV2::SupportsStreams(void)
{
    /* _maxStream is the companion-descriptor exponent; the actual maximum
     * stream count is 2^exponent. */
    return _maxStream ? (1u << _maxStream) : 0;
}

IOReturn
IOUSBPipeV2::CreateStreams(UInt32 maxStreams)
{
    if (maxStreams == 0) {
        _configuredStreams = 0;
        return kIOReturnSuccess;
    }
    if (maxStreams > SupportsStreams())
        return kIOReturnBadArgument;
    /* No controller here implements OpenSSPipe stream configuration. */
    return kIOReturnUnsupported;
}

IOReturn
IOUSBPipeV2::Abort(UInt32 streamID)
{
    if (streamID != 0 && streamID != kUSBAllStreams)
        return kIOReturnUnsupported;
    if (_expansionData)
        _CORRECTSTATUS = 0;
    return _controller ? _controller->AbortPipe(_address, &_endpoint)
                       : kIOReturnNotAttached;
}

UInt32
IOUSBPipeV2::GetConfiguredStreams(void)
{
    return _configuredStreams;
}

const IOUSBSuperSpeedEndpointCompanionDescriptor *
IOUSBPipeV2::GetSuperSpeedEndpointCompanionDescriptor()
{
    return _sscd;
}

UInt8
IOUSBPipeV2::GetMaxBurst()
{
    return (UInt8)_maxBurst;
}

UInt8
IOUSBPipeV2::GetMult()
{
    return (UInt8)_mult;
}

UInt16
IOUSBPipeV2::GetBytesPerInterval()
{
    return (UInt16)_bytesPerInterval;
}
