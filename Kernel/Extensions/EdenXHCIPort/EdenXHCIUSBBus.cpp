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
    bzero(fBulkConfigured, sizeof(fBulkConfigured));
    bzero(fIntrConfigured, sizeof(fIntrConfigured));
    return true;
}

void EdenXHCIUSBBus::slotReleased(UInt32 slotId)
{
    if (slotId >= 64) return;
    fBulkConfigured[slotId] = false;
    fIntrConfigured[slotId] = 0;
}

IOReturn EdenXHCIUSBBus::UIMOpenPipe(USBDeviceAddress address, UInt8 speed, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId >= 64 || !endpoint || !fPort) return kIOReturnBadArgument;

    switch (endpoint->transferType) {
        case kUSBControl:
            /* Endpoint 0 is already set up by addressDevice() at slot
             * address time - nothing to do. */
            return kIOReturnSuccess;

        case kUSBBulk:
            if (fBulkConfigured[slotId])
                return kIOReturnSuccess; /* single ring pair per slot, see header note */
            {
                UInt8 inEp  = (endpoint->direction == kUSBIn)  ? endpoint->number : 0;
                UInt8 outEp = (endpoint->direction == kUSBOut) ? endpoint->number : 0;
                /* We only ever see one direction per OpenPipe call, but
                 * configureBulkEndpoints() wants both at once - the other
                 * side just won't be usable until/unless it's also opened.
                 * Real composite devices with only one bulk direction are
                 * the common case this covers. */
                if (!fPort->configureBulkEndpoints(slotId, inEp, endpoint->maxPacketSize,
                                                    outEp, endpoint->maxPacketSize))
                    return kIOReturnError;
                fBulkConfigured[slotId] = true;
            }
            return kIOReturnSuccess;

        case kUSBInterrupt:
            if (endpoint->direction != kUSBIn)
                return kIOReturnUnsupported; /* no interrupt-OUT support in the UIM */
            if (fIntrConfigured[slotId] & (1U << (endpoint->number & 0x0f)))
                return kIOReturnSuccess;
            if (!fPort->configureInterruptInEndpoint(slotId, endpoint->number,
                                                       endpoint->maxPacketSize, endpoint->interval))
                return kIOReturnError;
            fIntrConfigured[slotId] |= (UInt16)(1U << (endpoint->number & 0x0f));
            return kIOReturnSuccess;

        default:
            return kIOReturnUnsupported; /* isoc: no UIM support */
    }
}

IOReturn EdenXHCIUSBBus::UIMClosePipe(USBDeviceAddress address, Endpoint *endpoint)
{
    /* No per-endpoint teardown primitive in EdenXHCIPort short of tearing
     * down the whole slot - treat as a no-op rather than disturb sibling
     * endpoints sharing the slot's single bulk/interrupt ring pair. */
    return kIOReturnSuccess;
}

IOReturn EdenXHCIUSBBus::UIMAbortPipe(USBDeviceAddress address, Endpoint *endpoint)
{
    return kIOReturnSuccess;
}

IOReturn EdenXHCIUSBBus::UIMClearPipeStall(USBDeviceAddress address, Endpoint *endpoint)
{
    UInt32 slotId = address;
    if (slotId >= 64 || !endpoint || !fPort)
        return kIOReturnBadArgument;
    fPort->recoverHaltedEndpoint(slotId, endpoint->number, endpoint->direction == kUSBIn);
    return kIOReturnSuccess;
}

IOReturn EdenXHCIUSBBus::UIMDeviceRequest(IOUSBDevRequest *request, USBDeviceAddress address)
{
    UInt32 slotId = address;
    if (slotId >= 64 || !request || !fPort) return kIOReturnBadArgument;

    USBSetupPacket setup;
    setup.bmRequestType = request->bmRequestType;
    setup.bRequest      = request->bRequest;
    setup.wValue        = request->wValue;
    setup.wIndex        = request->wIndex;
    setup.wLength        = request->wLength;

    bool in = (request->bmRequestType & 0x80) != 0;
    bool ok = fPort->controlTransfer(slotId, setup, request->pData, request->wLength, in);
    if (ok) request->wLenDone = request->wLength;
    return ok ? kIOReturnSuccess : kIOReturnError;
}

IOReturn EdenXHCIUSBBus::UIMReadWrite(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                                       Endpoint *endpoint, bool isWrite)
{
    UInt32 slotId = address;
    if (slotId >= 64 || !endpoint || !buffer || !fPort) return kIOReturnBadArgument;
    if (endpoint->transferType != kUSBBulk && endpoint->transferType != kUSBInterrupt)
        return kIOReturnUnsupported;

    UInt32 len = (UInt32)buffer->getLength();
    if (!len) return kIOReturnSuccess;

    if (endpoint->transferType == kUSBInterrupt) {
        if (isWrite)
            return kIOReturnUnsupported;
        return fPort->interruptTransfer(slotId, endpoint->number, buffer, len, 20);
    }

    IOBufferMemoryDescriptor *bounce =
        IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            len, 0xFFFFFFFFFFFFFFFFULL);
    if (!bounce) return kIOReturnNoMemory;

    if (isWrite)
        buffer->readBytes(0, bounce->getBytesNoCopy(), len);

    bool ok = fPort->bulkTransfer(slotId, endpoint->number, !isWrite, bounce, len, 5000);

    if (ok && !isWrite)
        buffer->writeBytes(0, bounce->getBytesNoCopy(), len);

    bounce->release();
    return ok ? kIOReturnSuccess : kIOReturnError;
}
