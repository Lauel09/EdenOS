/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_OBJC_SDP_SERVICE_RECORD_H
#define IOBLUETOOTH_OBJC_SDP_SERVICE_RECORD_H

#import <Foundation/Foundation.h>
#include <IOBluetooth/Bluetooth.h>
#include <IOBluetooth/IOBluetoothTypes.h>
#include <IOBluetooth/IOBluetoothUserLib.h>
#import <IOBluetooth/objc/IOBluetoothSDPDataElement.h>
#import <IOBluetooth/objc/IOBluetoothSDPUUID.h>

@class IOBluetoothDevice;

@interface IOBluetoothSDPServiceRecord : NSObject <NSCoding, NSSecureCoding> {
  @private
    NSDictionary *_attributes;
    IOBluetoothDevice *_device;
    BluetoothSDPServiceRecordHandle _handle;
}

+ (instancetype)publishedServiceRecordWithDictionary:(NSDictionary *)serviceDict;
- (IOReturn)removeServiceRecord;
+ (instancetype)withServiceDictionary:(NSDictionary *)serviceDict
                               device:(IOBluetoothDevice *)device;
- (instancetype)initWithServiceDictionary:(NSDictionary *)serviceDict
                                   device:(IOBluetoothDevice *)device;
+ (instancetype)withSDPServiceRecordRef:(IOBluetoothSDPServiceRecordRef)sdpServiceRecordRef;
- (IOBluetoothSDPServiceRecordRef)getSDPServiceRecordRef;

@property(readonly, retain) IOBluetoothDevice *device;
- (IOBluetoothDevice *)getDevice;
@property(readonly, copy) NSDictionary *attributes;
- (NSDictionary *)getAttributes;
- (IOBluetoothSDPDataElement *)getAttributeDataElement:(BluetoothSDPServiceAttributeID)attributeID;
- (NSString *)getServiceName;
- (IOReturn)getRFCOMMChannelID:(BluetoothRFCOMMChannelID *)rfcommChannelID;
- (IOReturn)getL2CAPPSM:(BluetoothL2CAPPSM *)outPSM;
- (IOReturn)getServiceRecordHandle:(BluetoothSDPServiceRecordHandle *)outServiceRecordHandle;
- (BOOL)matchesUUID16:(BluetoothSDPUUID16)uuid16;
- (BOOL)matchesUUIDArray:(NSArray *)uuidArray;
- (BOOL)matchesSearchArray:(NSArray *)searchArray;
- (BOOL)hasServiceFromArray:(NSArray *)array;
@property(readonly, copy) NSArray *sortedAttributes;

@end

#endif /* IOBLUETOOTH_OBJC_SDP_SERVICE_RECORD_H */
