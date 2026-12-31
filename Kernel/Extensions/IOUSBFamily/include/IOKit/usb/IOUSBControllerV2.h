/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The calls IOUSBPipe and IOUSBPipeV2 make beyond IOUSBController.
 */
#ifndef _IOKIT_IOUSBCONTROLLERV2_H
#define _IOKIT_IOUSBCONTROLLERV2_H

#include <IOKit/usb/IOUSBController.h>

class IOUSBControllerV2 : public IOUSBController
{
    OSDeclareDefaultStructors(IOUSBControllerV2)

public:
    virtual IOReturn ReadV2(IOMemoryDescriptor *buffer, USBDeviceAddress address,
                            Endpoint *endpoint, IOUSBCompletionWithTimeStamp *completion,
                            UInt32 noDataTimeout, UInt32 completionTimeout,
                            IOByteCount reqCount);
    /* Bulk streams are not supported. */
    virtual IOReturn ReadStream(UInt32 streamID, IOMemoryDescriptor *buffer,
                                USBDeviceAddress address, Endpoint *endpoint,
                                IOUSBCompletion *completion, UInt32 noDataTimeout,
                                UInt32 completionTimeout, IOByteCount reqCount);
    virtual IOReturn WriteStream(UInt32 streamID, IOMemoryDescriptor *buffer,
                                 USBDeviceAddress address, Endpoint *endpoint,
                                 IOUSBCompletion *completion, UInt32 noDataTimeout,
                                 UInt32 completionTimeout, IOByteCount reqCount);
};

#endif /* _IOKIT_IOUSBCONTROLLERV2_H */
