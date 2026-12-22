/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_USER_LIB_H
#define IOBLUETOOTH_USER_LIB_H

#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothObjectRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothDeviceRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothL2CAPChannelRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothRFCOMMChannelRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothSDPServiceRecordRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothSDPUUIDRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothSDPDataElementRef;
typedef struct OpaqueIOBluetoothObjectRef *IOBluetoothUserNotificationRef;

typedef unsigned long IOBluetoothObjectID;
#define kIOBluetoothObjectIDNULL ((IOBluetoothObjectID)0)

typedef uint32_t IOBluetoothDeviceSearchTypes;
enum IOBluetoothDeviceSearchTypesBits {
    kIOBluetoothDeviceSearchClassic = 1,
    kIOBluetoothDeviceSearchLE = 2,
};

typedef enum IOBluetoothUserNotificationChannelDirection {
    kIOBluetoothUserNotificationChannelDirectionAny = 0,
    kIOBluetoothUserNotificationChannelDirectionIncoming = 1,
    kIOBluetoothUserNotificationChannelDirectionOutgoing = 2,
} IOBluetoothUserNotificationChannelDirection;

extern int IOBluetoothPreferenceGetControllerPowerState(void);
extern void IOBluetoothPreferenceSetControllerPowerState(int state);

#ifdef __cplusplus
}
#endif

#endif /* IOBLUETOOTH_USER_LIB_H */
