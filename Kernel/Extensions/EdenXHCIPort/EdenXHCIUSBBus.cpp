/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

#include "EdenXHCIUSBBus.h"
#include "EdenXHCIPort.h"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>

#define super IOUSBController

OSDefineMetaClassAndStructors(EdenXHCIUSBBus, IOUSBController)

bool EdenXHCIUSBBus::initWithPort(EdenXHCIPort *port)
{
    if (!port || !init(NULL)) return false;
    fPort = port;
    bzero(fBulkInConfigured, sizeof(fBulkInConfigured));
    bzero(fBulkOutConfigured, sizeof(fBulkOutConfigured));
    bzero(fIntrConfigured, sizeof(fIntrConfigured));
    return true;
}

void EdenXHCIUSBBus::slotReleased(UInt32 slotId)
{
    if (slotId >= 64) return;
    fBulkInConfigured[slotId] = false;
    fBulkOutConfigured[slotId] = false;
    fIntrConfigured[slotId] = 0;
}

IOReturn EdenXHCIUSBBus::UIMOpenPipe(USBDeviceAddress address, UInt8 speed, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId == 0 || slotId >= 64 || !endpoint || !fPort) return kIOReturnBadArgument;
    UInt64 token = endpoint->ownerToken;
    if (token == 0 || !fPort->slotOwned(slotId, token))
        return kIOReturnNoDevice;

    switch (endpoint->transferType) {
        case kUSBControl:
            /* Endpoint 0 is already set up by addressDevice() at slot
             * address time - nothing to do. */
            return kIOReturnSuccess;

        case kUSBBulk:
            {
                bool isIn = (endpoint->direction == kUSBIn);
                if (isIn ? fBulkInConfigured[slotId] : fBulkOutConfigured[slotId])
                    return kIOReturnSuccess;
                UInt8 inEp  = isIn ? endpoint->number : 0;
                UInt8 outEp = isIn ? 0 : endpoint->number;
                if (!fPort->configureBulkEndpointsOwned(slotId, token, inEp,
                                                         endpoint->maxPacketSize,
                                                         outEp, endpoint->maxPacketSize))
                    return fPort->slotOwned(slotId, token) ? kIOReturnError
                                                           : kIOReturnNoDevice;
                if (isIn)
                    fBulkInConfigured[slotId] = true;
                else
                    fBulkOutConfigured[slotId] = true;
            }
            return kIOReturnSuccess;

        case kUSBInterrupt:
            if (endpoint->direction != kUSBIn)
                return kIOReturnUnsupported; /* no interrupt-OUT support in the UIM */
            if (fIntrConfigured[slotId] & (1U << (endpoint->number & 0x0f)))
                return kIOReturnSuccess;
            if (!fPort->configureInterruptInEndpointOwned(slotId, token, endpoint->number,
                                                            endpoint->maxPacketSize,
                                                            endpoint->interval))
                return fPort->slotOwned(slotId, token) ? kIOReturnError
                                                       : kIOReturnNoDevice;
            fIntrConfigured[slotId] |= (UInt16)(1U << (endpoint->number & 0x0f));
            return kIOReturnSuccess;

        default:
            return kIOReturnUnsupported; /* isoc: no UIM support */
    }
}

IOReturn EdenXHCIUSBBus::UIMClosePipe(USBDeviceAddress address, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId == 0 || slotId >= 64 || !endpoint || !fPort)
        return kIOReturnSuccess;
    if (endpoint->ownerToken == 0 || !fPort->slotOwned(slotId, endpoint->ownerToken))
        return kIOReturnNoDevice;
    if (endpoint->transferType == kUSBInterrupt && endpoint->direction == kUSBIn) {
        fPort->closeInterruptInEndpointOwned(slotId, endpoint->ownerToken, endpoint->number);
    }
    return kIOReturnSuccess;
}

IOReturn EdenXHCIUSBBus::UIMAbortPipe(USBDeviceAddress address, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId == 0 || slotId >= 64 || !endpoint || !fPort)
        return kIOReturnBadArgument;
    if (endpoint->ownerToken == 0 || !fPort->slotOwned(slotId, endpoint->ownerToken))
        return kIOReturnNoDevice;
    UInt32 dci = (endpoint->transferType == kUSBControl)
                     ? 1U
                     : ((UInt32)endpoint->number * 2U +
                        (endpoint->direction == kUSBIn ? 1U : 0U));
    return fPort->abortEndpointOwned(slotId, endpoint->ownerToken, dci);
}

IOReturn EdenXHCIUSBBus::UIMClearPipeStall(USBDeviceAddress address, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId == 0 || slotId >= 64 || !endpoint || !fPort)
        return kIOReturnBadArgument;
    if (endpoint->ownerToken == 0 || !fPort->slotOwned(slotId, endpoint->ownerToken))
        return kIOReturnNoDevice;
    fPort->recoverHaltedEndpointOwned(slotId, endpoint->ownerToken,
                                      endpoint->number, endpoint->direction == kUSBIn);
    /* Recovery is idempotent: a STALL already cleared inline by the data
     * transfer makes a follow-up ClearPipeStall a successful no-op. Only a
     * stale slot generation is reported as NoDevice. */
    return fPort->slotOwned(slotId, endpoint->ownerToken) ? kIOReturnSuccess
                                                          : kIOReturnNoDevice;
}

static UInt32 resolveTimeoutMs(UInt32 noDataTimeout, UInt32 completionTimeout, UInt32 defaultMs)
{
    if (noDataTimeout && completionTimeout)
        return (noDataTimeout < completionTimeout) ? noDataTimeout : completionTimeout;
    if (completionTimeout)
        return completionTimeout;
    if (noDataTimeout)
        return noDataTimeout;
    return defaultMs;
}

IOReturn EdenXHCIUSBBus::UIMDeviceRequest(IOUSBDevRequest *request, USBDeviceAddress address,
                                           UInt32 noDataTimeout, UInt32 completionTimeout,
                                           UInt64 ownerToken)
{
    UInt32 slotId = address;
    if (slotId == 0 || slotId >= 64 || !request || !fPort) return kIOReturnBadArgument;
    if (ownerToken != 0 && !fPort->slotOwned(slotId, ownerToken))
        return kIOReturnNoDevice;

    USBSetupPacket setup;
    setup.bmRequestType = request->bmRequestType;
    setup.bRequest      = request->bRequest;
    setup.wValue        = request->wValue;
    setup.wIndex        = request->wIndex;
    setup.wLength       = request->wLength;

    bool in = (request->bmRequestType & 0x80) != 0;
    UInt32 timeoutMs = resolveTimeoutMs(noDataTimeout, completionTimeout, 1000);
    UInt16 actual = 0;
    IOReturn status = kIOReturnError;
    bool ok;
    if (ownerToken != 0) {
        ok = fPort->controlTransferOwned(slotId, ownerToken, setup, request->pData,
                                         request->wLength, in, &actual, timeoutMs, &status);
    } else {
        ok = fPort->controlTransfer(slotId, setup, request->pData, request->wLength, in,
                                    &actual, timeoutMs, &status);
    }
    request->wLenDone = actual;
    return ok ? kIOReturnSuccess : status;
}

IOReturn EdenXHCIUSBBus::UIMReadWrite(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                                       Endpoint *endpoint, bool isWrite,
                                       IOByteCount reqCount, IOByteCount *bytesDoneOut,
                                       UInt32 noDataTimeout, UInt32 completionTimeout)
{
    if (bytesDoneOut) *bytesDoneOut = 0;
    UInt32 slotId = address;
    if (slotId >= 64 || !endpoint || !buffer || !fPort) return kIOReturnBadArgument;
    if (endpoint->transferType != kUSBBulk && endpoint->transferType != kUSBInterrupt)
        return kIOReturnUnsupported;

    IOByteCount bufLen = buffer->getLength();
    IOByteCount effLen = reqCount ? reqCount : bufLen;
    if (effLen > bufLen) return kIOReturnBadArgument;
    UInt32 len = (UInt32)effLen;
    if (!len) return kIOReturnSuccess;

    UInt64 token = endpoint->ownerToken;
    if (token == 0 || !fPort->slotOwned(slotId, token))
        return kIOReturnNoDevice;

    if (endpoint->transferType == kUSBInterrupt) {
        if (isWrite)
            return kIOReturnUnsupported;
        UInt32 timeoutMs = resolveTimeoutMs(noDataTimeout, completionTimeout, 1000);
        UInt32 actual = 0;
        IOReturn ret = fPort->interruptTransferOwned(slotId, token, endpoint->number,
                                                     buffer, len, timeoutMs, &actual);
        if (bytesDoneOut)
            *bytesDoneOut = actual;
        return ret;
    }

    IOBufferMemoryDescriptor *bounce =
        IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            len, 0xFFFFFFFFFFFFFFFFULL);
    if (!bounce) return kIOReturnNoMemory;

    if (isWrite)
        buffer->readBytes(0, bounce->getBytesNoCopy(), len);

    UInt32 timeoutMs = resolveTimeoutMs(noDataTimeout, completionTimeout, 5000);
    UInt32 actual = 0;
    IOReturn status = kIOReturnError;
    bool ok = fPort->bulkTransferOwned(slotId, token, endpoint->number, !isWrite, bounce, len,
                                       timeoutMs, &actual, &status);

    if (!isWrite && actual > 0)
        buffer->writeBytes(0, bounce->getBytesNoCopy(), actual);

    if (bytesDoneOut)
        *bytesDoneOut = actual;

    bounce->release();
    return ok ? kIOReturnSuccess : status;
}
