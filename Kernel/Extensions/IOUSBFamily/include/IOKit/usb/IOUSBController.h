/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * One USB bus, as IOUSBDevice, IOUSBInterface and IOUSBPipe call it. The
 * methods hand requests to the FreeBSD stack; a device address is looked up
 * in the bus's table of published devices.
 */
#ifndef _IOKIT_IOUSBCONTROLLER_H
#define _IOKIT_IOUSBCONTROLLER_H

#include <IOKit/IOLocks.h>
#include <IOKit/usb/IOUSBBus.h>
#include <IOKit/usb/USB.h>

class IOUSBDevice;
struct eden_usb_dev;
struct EdenUSBRequest;

/* Markers of a synchronous request; never called. */
void IOUSBSyncCompletion(void *target, void *parameter, IOReturn status,
                         UInt32 bufferSizeRemaining);
void IOUSBSyncIsoCompletion(void *target, void *parameter, IOReturn status,
                            IOUSBIsocFrame *frames);

class IOUSBController : public IOUSBBus
{
    OSDeclareAbstractStructors(IOUSBController)

public:
    struct Endpoint
    {
        UInt8  number;
        UInt8  direction;       /* kUSBIn, kUSBOut or kUSBAnyDirn */
        UInt8  transferType;
        UInt16 maxPacketSize;
        UInt8  interval;
        UInt64 ownerToken;      /* of the device that made the pipe */
    };

    virtual bool init(OSDictionary *properties = 0) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;

    virtual IOReturn OpenPipe(USBDeviceAddress address, UInt8 speed, Endpoint *endpoint);
    virtual IOReturn ClosePipe(USBDeviceAddress address, Endpoint *endpoint);
    virtual IOReturn AbortPipe(USBDeviceAddress address, Endpoint *endpoint);
    virtual IOReturn ResetPipe(USBDeviceAddress address, Endpoint *endpoint);
    virtual IOReturn ClearPipeStall(USBDeviceAddress address, Endpoint *endpoint);

    /* A null completion, or IOUSBSyncCompletion, waits for the result. */
    virtual IOReturn DeviceRequest(IOUSBDevRequest *request, IOUSBCompletion *completion,
                                   USBDeviceAddress address, UInt32 endpointNumber,
                                   UInt32 noDataTimeout, UInt32 completionTimeout,
                                   UInt64 ownerToken);
    virtual IOReturn DeviceRequest(IOUSBDevRequestDesc *request, IOUSBCompletion *completion,
                                   USBDeviceAddress address, UInt32 endpointNumber,
                                   UInt32 noDataTimeout, UInt32 completionTimeout,
                                   UInt64 ownerToken);
    virtual IOReturn Read(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                          Endpoint *endpoint, IOUSBCompletion *completion,
                          UInt32 noDataTimeout, UInt32 completionTimeout,
                          IOByteCount reqCount);
    virtual IOReturn Write(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                           Endpoint *endpoint, IOUSBCompletion *completion,
                           UInt32 noDataTimeout, UInt32 completionTimeout,
                           IOByteCount reqCount);

    /* Isochronous transfers are not supported. */
    virtual IOReturn IsocIO(IOMemoryDescriptor *buffer, UInt64 frameStart, UInt32 numFrames,
                            IOUSBIsocFrame *frames, USBDeviceAddress address,
                            Endpoint *endpoint, IOUSBIsocCompletion *completion);
    virtual IOReturn IsocIO(IOMemoryDescriptor *buffer, UInt64 frameStart, UInt32 numFrames,
                            IOUSBLowLatencyIsocFrame *frames, USBDeviceAddress address,
                            Endpoint *endpoint, IOUSBLowLatencyIsocCompletion *completion,
                            UInt32 updateFrequency);

    /* The published device's handle, retained for the caller, or NULL. */
    eden_usb_dev *copyDevice(USBDeviceAddress address, UInt64 ownerToken);
    bool addDevice(IOUSBDevice *device, eden_usb_dev *dev, USBDeviceAddress address);
    IOUSBDevice *removeDevice(IOUSBDevice *device, eden_usb_dev **dev);
    UInt64 nextToken(void);
    /* The locationID of a published device, or 0. */
    UInt32 locationOf(USBDeviceAddress address);

protected:
    enum { kMaxDevices = 128 };

    struct Slot
    {
        IOUSBDevice *nub;
        eden_usb_dev *dev;
    };

    IOReturn transfer(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                      Endpoint *endpoint, bool in, IOUSBCompletion *completion,
                      UInt32 noDataTimeout, UInt32 completionTimeout,
                      IOByteCount reqCount);
    IOReturn submit(EdenUSBRequest *request, IOUSBCompletion *completion);

    IOLock *fDeviceLock;
    Slot fDevices[kMaxDevices];
    UInt64 fToken;
};

#endif /* _IOKIT_IOUSBCONTROLLER_H */
