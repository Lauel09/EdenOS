/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface CNPhoneNumber : NSObject <NSCopying, NSSecureCoding>

+ (instancetype)phoneNumberWithStringValue:(NSString *)stringValue;
- (instancetype)initWithStringValue:(NSString *)string;

@property (readonly, copy, nonatomic) NSString *stringValue;

@end

NS_ASSUME_NONNULL_END
