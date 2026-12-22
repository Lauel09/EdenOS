/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_SDP_UUID_H
#define IOBLUETOOTH_OBJC_SDP_UUID_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothUserLib.h>

@interface IOBluetoothSDPUUID : NSData {
  @private
    NSData *_uuidData;
}

+ (instancetype)uuidWithBytes:(const void *)bytes length:(unsigned)length;
+ (instancetype)uuidWithData:(NSData *)data;
+ (instancetype)uuid16:(BluetoothSDPUUID16)uuid16;
+ (instancetype)uuid32:(BluetoothSDPUUID32)uuid32;
+ (instancetype)withSDPUUIDRef:(IOBluetoothSDPUUIDRef)sdpUUIDRef;

- (instancetype)initWithUUID16:(BluetoothSDPUUID16)uuid16;
- (instancetype)initWithUUID32:(BluetoothSDPUUID32)uuid32;
- (IOBluetoothSDPUUIDRef)getSDPUUIDRef;
- (instancetype)getUUIDWithLength:(unsigned)newLength;
- (BOOL)isEqualToUUID:(IOBluetoothSDPUUID *)otherUUID;
- (Class)classForCoder;
- (Class)classForArchiver;
- (Class)classForPortCoder;

@end

#endif /* IOBLUETOOTH_OBJC_SDP_UUID_H */
