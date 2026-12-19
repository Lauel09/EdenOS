/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#ifdef __OBJC__
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, SMAppServiceStatus) {
    SMAppServiceStatusNotRegistered    = 0,
    SMAppServiceStatusEnabled          = 1,
    SMAppServiceStatusRequiresApproval = 2,
    SMAppServiceStatusNotFound         = 3,
};

extern NSString * const SMAppServiceErrorDomain;

__attribute__((visibility("default")))
@interface SMAppService : NSObject

+ (instancetype)loginItemServiceWithIdentifier:(NSString *)identifier;
@property (class, readonly) SMAppService *mainAppService;
+ (instancetype)agentServiceWithPlistName:(NSString *)plistName;
+ (instancetype)daemonServiceWithPlistName:(NSString *)plistName;

- (BOOL)registerAndReturnError:(NSError * _Nullable __autoreleasing * _Nullable)error;
- (BOOL)unregisterAndReturnError:(NSError * _Nullable __autoreleasing * _Nullable)error;
- (void)unregisterWithCompletionHandler:(void (^)(NSError * _Nullable error))handler;

@property (readonly) SMAppServiceStatus status;
+ (SMAppServiceStatus)statusForLegacyURL:(NSURL *)url;
+ (void)openSystemSettingsLoginItems;

@end

NS_ASSUME_NONNULL_END
#endif /* __OBJC__ */
