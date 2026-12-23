/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_UUID_H_
#define _CB_UUID_H_

#import "CBDefines.h"
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

CB_EXTERN NSString *const CBUUIDCharacteristicExtendedPropertiesString;
CB_EXTERN NSString *const CBUUIDCharacteristicUserDescriptionString;
CB_EXTERN NSString *const CBUUIDClientCharacteristicConfigurationString;
CB_EXTERN NSString *const CBUUIDServerCharacteristicConfigurationString;
CB_EXTERN NSString *const CBUUIDCharacteristicFormatString;
CB_EXTERN NSString *const CBUUIDCharacteristicAggregateFormatString;
CB_EXTERN NSString *const CBUUIDCharacteristicValidRangeString;
CB_EXTERN NSString *const CBUUIDCharacteristicObservationScheduleString;
CB_EXTERN NSString *const CBUUIDL2CAPPSMCharacteristicString;

CB_EXTERN_CLASS
@interface CBUUID : NSObject <NSCopying>

@property(nonatomic, readonly) NSData *data;
@property(nonatomic, readonly) NSString *UUIDString;

+ (CBUUID *)UUIDWithString:(NSString *)theString;
+ (CBUUID *)UUIDWithData:(NSData *)theData;
+ (CBUUID *)UUIDWithCFUUID:(CFUUIDRef)theUUID;
+ (CBUUID *)UUIDWithNSUUID:(NSUUID *)theUUID;

@end

NS_ASSUME_NONNULL_END

#endif /* _CB_UUID_H_ */
