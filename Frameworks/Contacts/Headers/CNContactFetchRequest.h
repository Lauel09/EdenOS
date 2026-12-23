/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import "CNContact.h"

NS_ASSUME_NONNULL_BEGIN

@interface CNFetchRequest : NSObject
@end

@interface CNContactFetchRequest : CNFetchRequest <NSSecureCoding>

- (instancetype)initWithKeysToFetch:(NSArray<id<CNKeyDescriptor>> *)keysToFetch NS_DESIGNATED_INITIALIZER;

@property (copy, nullable, nonatomic) NSPredicate *predicate;
@property (copy, nonatomic) NSArray<id<CNKeyDescriptor>> *keysToFetch;
@property (nonatomic) BOOL mutableObjects;
@property (nonatomic) BOOL unifyResults;
@property (nonatomic) CNContactSortOrder sortOrder;

@end

NS_ASSUME_NONNULL_END
