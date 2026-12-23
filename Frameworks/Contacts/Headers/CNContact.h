/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@protocol CNKeyDescriptor <NSObject, NSSecureCoding, NSCopying>
@end

@interface NSString (Contacts) <CNKeyDescriptor>
@end

typedef NS_ENUM(NSInteger, CNContactType) {
    CNContactTypePerson = 0,
    CNContactTypeOrganization = 1,
};

typedef NS_ENUM(NSInteger, CNContactSortOrder) {
    CNContactSortOrderNone = 0,
    CNContactSortOrderUserDefault = 1,
    CNContactSortOrderGivenName = 2,
    CNContactSortOrderFamilyName = 3,
};

extern NSString *const CNContactIdentifierKey;
extern NSString *const CNContactNamePrefixKey;
extern NSString *const CNContactGivenNameKey;
extern NSString *const CNContactMiddleNameKey;
extern NSString *const CNContactFamilyNameKey;
extern NSString *const CNContactNameSuffixKey;
extern NSString *const CNContactNicknameKey;
extern NSString *const CNContactOrganizationNameKey;
extern NSString *const CNContactPhoneNumbersKey;
extern NSString *const CNContactEmailAddressesKey;
extern NSString *const CNContactPostalAddressesKey;

@class CNLabeledValue;

@interface CNContact : NSObject <NSCopying, NSMutableCopying, NSSecureCoding>

@property (readonly, copy, nonatomic) NSString *identifier;
@property (readonly, nonatomic) CNContactType contactType;
@property (readonly, copy, nonatomic) NSString *namePrefix;
@property (readonly, copy, nonatomic) NSString *givenName;
@property (readonly, copy, nonatomic) NSString *middleName;
@property (readonly, copy, nonatomic) NSString *familyName;
@property (readonly, copy, nonatomic) NSString *nameSuffix;
@property (readonly, copy, nonatomic) NSString *nickname;
@property (readonly, copy, nonatomic) NSString *organizationName;
@property (readonly, copy, nonatomic) NSArray<CNLabeledValue *> *phoneNumbers;
@property (readonly, copy, nonatomic) NSArray<CNLabeledValue *> *emailAddresses;
@property (readonly, copy, nonatomic) NSArray<CNLabeledValue *> *postalAddresses;

- (BOOL)isKeyAvailable:(NSString *)key;
- (BOOL)areKeysAvailable:(NSArray<id<CNKeyDescriptor>> *)keyDescriptors;

@end

@interface CNMutableContact : CNContact

@property (nonatomic) CNContactType contactType;
@property (copy, nonatomic) NSString *namePrefix;
@property (copy, nonatomic) NSString *givenName;
@property (copy, nonatomic) NSString *middleName;
@property (copy, nonatomic) NSString *familyName;
@property (copy, nonatomic) NSString *nameSuffix;
@property (copy, nonatomic) NSString *nickname;
@property (copy, nonatomic) NSString *organizationName;
@property (copy, nonatomic) NSArray<CNLabeledValue *> *phoneNumbers;
@property (copy, nonatomic) NSArray<CNLabeledValue *> *emailAddresses;
@property (copy, nonatomic) NSArray<CNLabeledValue *> *postalAddresses;

@end

NS_ASSUME_NONNULL_END
