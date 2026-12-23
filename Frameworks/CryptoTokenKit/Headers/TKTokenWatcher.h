/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface TKTokenWatcherTokenInfo : NSObject

@property (readonly, nonatomic) NSString *tokenID;
@property (readonly, nonatomic, nullable) NSString *slotName;
@property (readonly, nonatomic, nullable) NSString *driverName;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@end

@interface TKTokenWatcher : NSObject

@property (readonly) NSArray *tokenIDs;

- (instancetype)init;
- (instancetype)initWithInsertionHandler:(void (^)(NSString *tokenID))insertionHandler;
- (void)setInsertionHandler:(void (^)(NSString *tokenID))insertionHandler;
- (void)addRemovalHandler:(void (^)(NSString *tokenID))removalHandler
               forTokenID:(NSString *)tokenID;
- (nullable TKTokenWatcherTokenInfo *)tokenInfoForTokenID:(NSString *)tokenID;

@end

NS_ASSUME_NONNULL_END
