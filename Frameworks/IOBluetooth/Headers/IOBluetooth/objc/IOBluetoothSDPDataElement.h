/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_SDP_DATA_ELEMENT_H
#define IOBLUETOOTH_OBJC_SDP_DATA_ELEMENT_H

#import <Foundation/Foundation.h>
#import <IOBluetooth/objc/IOBluetoothSDPUUID.h>

@interface IOBluetoothSDPDataElement : NSObject <NSCoding, NSSecureCoding> {
  @private
    id _value;
}

+ (instancetype)withElementValue:(NSObject *)element;
- (instancetype)initWithElementValue:(NSObject *)element;
- (NSObject *)getValue;
- (NSNumber *)getNumberValue;
- (NSData *)getDataValue;
- (NSString *)getStringValue;
- (NSArray *)getArrayValue;
- (IOBluetoothSDPUUID *)getUUIDValue;

@end

#endif /* IOBLUETOOTH_OBJC_SDP_DATA_ELEMENT_H */
