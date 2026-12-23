/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import "CNContact.h"

NS_ASSUME_NONNULL_BEGIN

@class CNContactFetchRequest;

typedef NS_ENUM(NSInteger, CNEntityType) {
    CNEntityTypeContacts = 0,
};

typedef NS_ENUM(NSInteger, CNAuthorizationStatus) {
    CNAuthorizationStatusNotDetermined = 0,
    CNAuthorizationStatusRestricted = 1,
    CNAuthorizationStatusDenied = 2,
    CNAuthorizationStatusAuthorized = 3,
};

@interface CNContactStore : NSObject

+ (CNAuthorizationStatus)authorizationStatusForEntityType:(CNEntityType)entityType;
- (void)requestAccessForEntityType:(CNEntityType)entityType
                   completionHandler:(void (^)(BOOL granted, NSError *_Nullable error))completionHandler;

- (nullable NSArray<CNContact *> *)unifiedContactsMatchingPredicate:(NSPredicate *)predicate
                                                        keysToFetch:(NSArray<id<CNKeyDescriptor>> *)keys
                                                              error:(NSError *_Nullable *_Nullable)error;

- (BOOL)enumerateContactsWithFetchRequest:(CNContactFetchRequest *)fetchRequest
                                    error:(NSError *_Nullable *_Nullable)error
                               usingBlock:(void (^)(CNContact *contact, BOOL *stop))block;

@end

NS_ASSUME_NONNULL_END
