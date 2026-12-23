/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import "CNContact.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, CNContactFormatterStyle) {
    CNContactFormatterStyleFullName = 0,
    CNContactFormatterStylePhoneticFullName = 1,
};

@interface CNContactFormatter : NSFormatter

+ (id<CNKeyDescriptor>)descriptorForRequiredKeysForStyle:(CNContactFormatterStyle)style;
+ (nullable NSString *)stringFromContact:(CNContact *)contact style:(CNContactFormatterStyle)style;

@property (nonatomic) CNContactFormatterStyle style;

- (nullable NSString *)stringFromContact:(CNContact *)contact;

@end

NS_ASSUME_NONNULL_END
