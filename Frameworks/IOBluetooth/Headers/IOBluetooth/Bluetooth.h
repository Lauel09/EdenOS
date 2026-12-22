/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_BLUETOOTH_H
#define IOBLUETOOTH_BLUETOOTH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct BluetoothDeviceAddress {
    uint8_t data[6];
};
typedef struct BluetoothDeviceAddress BluetoothDeviceAddress;

typedef uint16_t BluetoothConnectionHandle;
typedef uint8_t BluetoothPageScanRepetitionMode;
typedef uint8_t BluetoothPageScanPeriodMode;
typedef uint8_t BluetoothPageScanMode;
typedef uint32_t BluetoothClassOfDevice;
typedef uint32_t BluetoothServiceClassMajor;
typedef uint32_t BluetoothDeviceClassMajor;
typedef uint32_t BluetoothDeviceClassMinor;
typedef uint16_t BluetoothClockOffset;

typedef uint16_t BluetoothL2CAPChannelID;
typedef BluetoothL2CAPChannelID BluetoothL2CAPGroupID;
typedef uint16_t BluetoothL2CAPPSM;
typedef uint16_t BluetoothL2CAPMTU;

typedef int8_t BluetoothHCIRSSIValue;
typedef uint16_t BluetoothHCIPageTimeout;
typedef uint8_t BluetoothHCIEncryptionMode;
typedef uint8_t BluetoothLinkType;

typedef enum {
    kBluetoothHCIPowerStateOFF = 0x00,
    kBluetoothHCIPowerStateON = 0x01,
    kBluetoothHCIPowerStateUnintialized = 0xFF,
} BluetoothHCIPowerState;

typedef struct BluetoothHCIRSSIInfo {
    BluetoothConnectionHandle handle;
    BluetoothHCIRSSIValue RSSIValue;
} BluetoothHCIRSSIInfo;

typedef struct BluetoothHCILinkQualityInfo {
    BluetoothConnectionHandle handle;
    uint8_t qualityValue;
} BluetoothHCILinkQualityInfo;

typedef uint8_t BluetoothRFCOMMChannelID;
typedef uint16_t BluetoothRFCOMMMTU;
typedef uint8_t BluetoothRFCOMMParityType;
typedef uint8_t BluetoothRFCOMMLineStatus;

typedef uint32_t BluetoothSDPServiceRecordHandle;
typedef uint16_t BluetoothSDPUUID16;
typedef uint32_t BluetoothSDPUUID32;
typedef uint16_t BluetoothSDPServiceAttributeID;

#ifdef __cplusplus
}
#endif

#endif /* IOBLUETOOTH_BLUETOOTH_H */
