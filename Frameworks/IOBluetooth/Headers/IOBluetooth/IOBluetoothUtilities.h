/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_UTILITIES_H
#define IOBLUETOOTH_UTILITIES_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>

#ifdef __cplusplus
extern "C" {
#endif

extern IOReturn IOBluetoothNSStringToDeviceAddress(NSString *inNameString,
                                                   BluetoothDeviceAddress *outDeviceAddress);
extern NSString *IOBluetoothNSStringFromDeviceAddress(const BluetoothDeviceAddress *deviceAddress);
extern NSString *
IOBluetoothNSStringFromDeviceAddressColon(const BluetoothDeviceAddress *deviceAddress);

#ifdef __cplusplus
}
#endif

#endif /* IOBLUETOOTH_UTILITIES_H */
