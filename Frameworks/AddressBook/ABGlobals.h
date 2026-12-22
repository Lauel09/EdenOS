/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __ABGLOBALS__
#define __ABGLOBALS__

#import <Foundation/Foundation.h>

/* Common record properties */
extern NSString *const kABUIDProperty;
extern NSString *const kABCreationDateProperty;
extern NSString *const kABModificationDateProperty;

/* Person properties */
extern NSString *const kABFirstNameProperty;
extern NSString *const kABLastNameProperty;
extern NSString *const kABMiddleNameProperty;
extern NSString *const kABOrganizationProperty;
extern NSString *const kABJobTitleProperty;
extern NSString *const kABNicknameProperty;
extern NSString *const kABNoteProperty;
extern NSString *const kABEmailProperty;
extern NSString *const kABPhoneProperty;
extern NSString *const kABAddressProperty;

/* Address dictionary keys and labels */
extern NSString *const kABAddressStreetKey;
extern NSString *const kABAddressCityKey;
extern NSString *const kABAddressStateKey;
extern NSString *const kABAddressZIPKey;
extern NSString *const kABAddressCountryKey;
extern NSString *const kABAddressCountryCodeKey;
extern NSString *const kABAddressHomeLabel;
extern NSString *const kABAddressWorkLabel;

/* Person flags */
extern NSString *const kABPersonFlags;
#define kABShowAsMask 000007
#define kABShowAsPerson 000000
#define kABShowAsCompany 000001
#define kABShowAsResource 000002
#define kABShowAsRoom 000003

#define kABNameOrderingMask 000070
#define kABDefaultNameOrdering 000000
#define kABFirstNameFirst 000040
#define kABLastNameFirst 000020

/* Group properties */
extern NSString *const kABGroupNameProperty;

/* Standard labels */
extern NSString *const kABWorkLabel;
extern NSString *const kABHomeLabel;
extern NSString *const kABOtherLabel;
extern NSString *const kABEmailWorkLabel;
extern NSString *const kABEmailHomeLabel;
extern NSString *const kABPhoneWorkLabel;
extern NSString *const kABPhoneHomeLabel;
extern NSString *const kABPhoneMobileLabel;
extern NSString *const kABPhoneMainLabel;

/* Notifications and change userInfo keys */
extern NSString *const kABDatabaseChangedNotification;
extern NSString *const kABDatabaseChangedExternallyNotification;
extern NSString *const kABInsertedRecords;
extern NSString *const kABUpdatedRecords;
extern NSString *const kABDeletedRecords;

/* Error domain and keys */
enum {
    ABAddRecordsError = 1001,
    ABRemoveRecordsError = 1002,
    ABPropertyValueValidationError = 1012,
    ABPropertyUnsupportedBySourceError = 1013,
    ABPropertyReadOnlyError = 1014
};

extern NSString *ABAddressBookErrorDomain;
extern NSString *ABMultiValueIdentifiersErrorKey;

#endif /* __ABGLOBALS__ */
