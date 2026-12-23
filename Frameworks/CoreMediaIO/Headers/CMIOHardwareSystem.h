/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room CoreMediaIO system object declarations for EdenOS.
 */

#ifndef __CMIOHardwareSystem_h__
#define __CMIOHardwareSystem_h__

#include <CoreFoundation/CFArray.h>
#include "CMIOHardwareObject.h"

#if defined(__cplusplus)
extern "C" {
#endif

#pragma pack(push, 4)

typedef CMIOObjectPropertySelector CMIOHardwarePropertyID;

enum {
    kCMIOSystemObjectClassID = 'asys',
    kCMIOObjectSystemObject = 1UL
};

enum {
    kCMIOHardwarePropertyProcessIsMain = 'main',
    kCMIOHardwarePropertyProcessIsMaster = 'mast',
    kCMIOHardwarePropertyIsInitingOrExiting = 'inot',
    kCMIOHardwarePropertyDevices = 'dev#',
    kCMIOHardwarePropertyDefaultInputDevice = 'dIn ',
    kCMIOHardwarePropertyDefaultOutputDevice = 'dOut',
    kCMIOHardwarePropertyDeviceForUID = 'duid',
    kCMIOHardwarePropertySleepingIsAllowed = 'slep',
    kCMIOHardwarePropertyUnloadingIsAllowed = 'unld',
    kCMIOHardwarePropertyPlugInForBundleID = 'pibi',
    kCMIOHardwarePropertyUserSessionIsActiveOrHeadless = 'user',
    kCMIOHardwarePropertySuspendedBySystem = 'sbys',
    kCMIOHardwarePropertyAllowScreenCaptureDevices = 'yes ',
    kCMIOHardwarePropertyAllowWirelessScreenCaptureDevices = 'wscd'
};

#pragma pack(pop)

#if defined(__cplusplus)
}
#endif

#endif /* __CMIOHardwareSystem_h__ */
