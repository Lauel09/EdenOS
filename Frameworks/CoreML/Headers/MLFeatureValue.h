/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLFEATUREVALUE_H
#define COREML_MLFEATUREVALUE_H

#import <Foundation/Foundation.h>
#import "MLFeatureType.h"
#import "MLMultiArray.h"

NS_ASSUME_NONNULL_BEGIN

@interface MLFeatureValue : NSObject <NSCopying, NSSecureCoding>

@property (readonly, nonatomic) MLFeatureType type;
@property (readonly, nonatomic, getter=isUndefined) BOOL undefined;
@property (readonly, nonatomic) int64_t int64Value;
@property (readonly, nonatomic) double doubleValue;
@property (readonly, nonatomic, copy) NSString *stringValue;
@property (readonly, nullable, nonatomic) MLMultiArray *multiArrayValue;
@property (readonly, nonatomic) NSDictionary *dictionaryValue;

+ (instancetype)featureValueWithInt64:(int64_t)value;
+ (instancetype)featureValueWithDouble:(double)value;
+ (instancetype)featureValueWithString:(NSString *)value;
+ (instancetype)featureValueWithMultiArray:(MLMultiArray *)value;
+ (instancetype)undefinedFeatureValueWithType:(MLFeatureType)type;
+ (nullable instancetype)featureValueWithDictionary:(NSDictionary *)value error:(NSError **)error;

- (BOOL)isEqualToFeatureValue:(MLFeatureValue *)value;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLFEATUREVALUE_H */
