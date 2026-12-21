/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_STORE_H__
#define __OSLOG_STORE_H__

#import <Foundation/Foundation.h>
#import <OSLog/Enumerator.h>
#import <OSLog/Position.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, OSLogStoreScope) {
    OSLogStoreSystem                   = 0,
    OSLogStoreCurrentProcessIdentifier = 1,
};

@interface OSLogStore : NSObject

+ (nullable instancetype)localStoreAndReturnError:(NSError * _Nullable * _Nullable)error;
+ (nullable instancetype)storeWithScope:(OSLogStoreScope)scope
                                  error:(NSError * _Nullable * _Nullable)error;
+ (nullable instancetype)storeWithURL:(NSURL *)url
                                error:(NSError * _Nullable * _Nullable)error;

- (nullable OSLogEnumerator *)entriesEnumeratorWithOptions:(OSLogEnumeratorOptions)options
                                                  position:(nullable OSLogPosition *)position
                                                 predicate:(nullable NSPredicate *)predicate
                                                     error:(NSError * _Nullable * _Nullable)error;

- (nullable OSLogEnumerator *)entriesEnumeratorAndReturnError:(NSError * _Nullable * _Nullable)error;

- (OSLogPosition *)positionWithDate:(NSDate *)date;
- (OSLogPosition *)positionWithTimeIntervalSinceEnd:(NSTimeInterval)seconds;
- (OSLogPosition *)positionWithTimeIntervalSinceLatestBoot:(NSTimeInterval)seconds;

@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_STORE_H__ */
