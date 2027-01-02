/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * USB.h layouts and constants that drivers depend on. Compile only.
 */

#include <stddef.h>
#include <IOKit/usb/USB.h>

#define SIZE(type, n) _Static_assert(sizeof(type) == (n), #type)
#define AT(type, field, n) _Static_assert(offsetof(type, field) == (n), #type "." #field)
#define VALUE(name, n) _Static_assert((unsigned int)(name) == (unsigned int)(n), #name)

SIZE(IOUSBDescriptorHeader, 2);
SIZE(IOUSBDeviceDescriptor, 18);
SIZE(IOUSBDeviceQualifierDescriptor, 10);
SIZE(IOUSBConfigurationDescriptor, 9);
SIZE(IOUSBInterfaceDescriptor, 9);
SIZE(IOUSBEndpointDescriptor, 7);
SIZE(IOUSBSuperSpeedEndpointCompanionDescriptor, 6);
SIZE(IOUSBHIDDescriptor, 9);
SIZE(IOUSBInterfaceAssociationDescriptor, 8);
SIZE(IOUSBDFUDescriptor, 7);
SIZE(IOUSBDeviceCapabilityDescriptorHeader, 3);
SIZE(IOUSBBOSDescriptor, 5);
SIZE(IOUSBDevRequest, 24);
SIZE(IOUSBDevRequestTO, 32);
SIZE(IOUSBFindInterfaceRequest, 8);
SIZE(IOUSBFindEndpointRequest, 6);
SIZE(IOUSBIsocFrame, 8);
SIZE(IOUSBLowLatencyIsocFrame, 16);
SIZE(IOUSBCompletion, 24);
SIZE(IOUSBIsocCompletion, 24);
SIZE(IOUSBCompletionWithTimeStamp, 24);
SIZE(IOUSBEndpointProperties, 15);

AT(IOUSBDevRequest, pData, 8);
AT(IOUSBDevRequest, wLenDone, 16);
AT(IOUSBConfigurationDescriptor, wTotalLength, 2);
AT(IOUSBEndpointDescriptor, wMaxPacketSize, 4);

VALUE(kUSBMaxPipes, 32);
VALUE(kIOUSBFindInterfaceDontCare, 65535);
VALUE(kIOUSBPipeStalled, 0xe000404f);
VALUE(kIOUSBEndpointNotFound, 0xe0004057);
VALUE(kIOUSBTransactionTimeout, 0xe0004051);
VALUE(kIOUSBConfigNotFound, 0xe0004056);
VALUE(kIOUSBNotEnoughPowerErr, 0xe000405d);
VALUE(kIOUSBInterfaceNotFound, 0xe000404e);
VALUE(kUSBDeviceSpeedSuper, 3);
VALUE(kIOUSBMessagePortHasBeenReset, 0xe000400a);
VALUE(kIOUSBMessageCompositeDriverReconfigured, 0xe0004011);
