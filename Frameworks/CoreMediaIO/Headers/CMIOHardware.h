/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room CoreMediaIO hardware declarations for EdenOS.
 */

#ifndef __CMIOHardware_h__
#define __CMIOHardware_h__

#include "CMIOHardwareObject.h"
#include "CMIOHardwareSystem.h"

#if defined(__cplusplus)
extern "C" {
#endif

#pragma pack(push, 4)

enum {
    kCMIOHardwareNoError = 0,
    kCMIOHardwareNotStoppedError = 'run ',
    kCMIOHardwareNotRunningError = 'stop',
    kCMIOHardwareUnspecifiedError = 'what',
    kCMIOHardwareUnknownPropertyError = 'who?',
    kCMIOHardwareBadPropertySizeError = '!siz',
    kCMIOHardwareIllegalOperationError = 'nope',
    kCMIOHardwareBadObjectError = '!obj',
    kCMIOHardwareBadDeviceError = '!dev',
    kCMIOHardwareBadStreamError = '!str',
    kCMIOHardwareUnsupportedOperationError = 'unop',
    kCMIOHardwareSuspendedBySystemError = 'deny',
    kCMIODeviceUnsupportedFormatError = '!dat',
    kCMIODevicePermissionsError = '!hog'
};

enum {
    kCMIOPlugInClassID = 'aplg'
};

enum {
    kCMIOPlugInPropertyBundleID = 'piid',
    kCMIOPlugInPropertyIsExtension = 'piie'
};

#pragma pack(pop)

#if defined(__cplusplus)
}
#endif

#endif /* __CMIOHardware_h__ */
