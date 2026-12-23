/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

extern NSString *const CNLabelHome;
extern NSString *const CNLabelWork;
extern NSString *const CNLabelOther;
extern NSString *const CNLabelEmailiCloud;

@interface CNLabeledValue<ValueType : id<NSCopying, NSSecureCoding>> : NSObject <NSCopying, NSSecureCoding>

@property (readonly, copy, nonatomic) NSString *identifier;
@property (readonly, copy, nullable, nonatomic) NSString *label;
@property (readonly, copy, nonatomic) ValueType value;

+ (instancetype)labeledValueWithLabel:(nullable NSString *)label value:(ValueType)value;
- (instancetype)initWithLabel:(nullable NSString *)label value:(ValueType)value;
- (instancetype)labeledValueBySettingLabel:(nullable NSString *)label;
- (instancetype)labeledValueBySettingValue:(ValueType)value;
- (instancetype)labeledValueBySettingLabel:(nullable NSString *)label value:(ValueType)value;
+ (NSString *)localizedStringForLabel:(NSString *)label;

@end

NS_ASSUME_NONNULL_END
