/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenXHCIUSBBus: concrete IOUSBController backed directly by
 * EdenXHCIPort's existing, already-working per-slot transfer primitives
 * (controlTransfer/bulkTransfer/configureBulkEndpoints/
 * configureInterruptInEndpoint). Lets IOUSBFamily's IOUSBDevice/
 * IOUSBInterface/IOUSBPipe - and anything that matches on them, like
 * IOUSBCompositeDriver - work against xHCI devices EdenXHCIPort doesn't
 * already special-case as hub/mass-storage/keyboard.
 *
 * Scope limit inherited from EdenXHCIPort: configureBulkEndpoints()
 * configures a single bulk-in/out ring pair per slot (not indexed by
 * endpoint number), and configureInterruptInEndpoint() a single
 * interrupt-in ring. So this bus supports at most one bulk IN + one bulk
 * OUT + one interrupt IN endpoint per device, not arbitrary multi-endpoint
 * topologies. USBDeviceAddress == the device's xHCI slot ID directly (no
 * separate bus-address abstraction - we own both ends).
 */

#ifndef _RAVYN_XHCI_USB_BUS_H
#define _RAVYN_XHCI_USB_BUS_H

#include <IOKit/usb/IOUSBController.h>

class EdenXHCIPort;

class EdenXHCIUSBBus : public IOUSBController
{
    OSDeclareDefaultStructors(EdenXHCIUSBBus)

public:
    bool initWithPort(EdenXHCIPort *port);
    void slotReleased(UInt32 slotId);

    virtual IOReturn UIMOpenPipe(USBDeviceAddress address, UInt8 speed, Endpoint *endpoint) APPLE_KEXT_OVERRIDE;
    virtual IOReturn UIMClosePipe(USBDeviceAddress address, Endpoint *endpoint) APPLE_KEXT_OVERRIDE;
    virtual IOReturn UIMAbortPipe(USBDeviceAddress address, Endpoint *endpoint) APPLE_KEXT_OVERRIDE;
    virtual IOReturn UIMClearPipeStall(USBDeviceAddress address, Endpoint *endpoint) APPLE_KEXT_OVERRIDE;

    virtual IOReturn UIMDeviceRequest(IOUSBDevRequest *request, USBDeviceAddress address,
                                       UInt32 noDataTimeout = 0, UInt32 completionTimeout = 0,
                                       UInt64 ownerToken = 0) APPLE_KEXT_OVERRIDE;

    virtual IOReturn UIMReadWrite(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                                   Endpoint *endpoint, bool isWrite,
                                   IOByteCount reqCount, IOByteCount *bytesDoneOut,
                                   UInt32 noDataTimeout = 0, UInt32 completionTimeout = 0) APPLE_KEXT_OVERRIDE;

private:
    EdenXHCIPort *fPort;
    bool fBulkInConfigured[64];
    bool fBulkOutConfigured[64];
    UInt16 fIntrConfigured[64];
};

#endif /* !_RAVYN_XHCI_USB_BUS_H */
