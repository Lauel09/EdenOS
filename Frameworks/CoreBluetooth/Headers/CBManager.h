/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_MANAGER_H_
#define _CB_MANAGER_H_

#import "CBDefines.h"
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, CBManagerState) {
    CBManagerStateUnknown = 0,
    CBManagerStateResetting,
    CBManagerStateUnsupported,
    CBManagerStateUnauthorized,
    CBManagerStatePoweredOff,
    CBManagerStatePoweredOn,
};

typedef NS_ENUM(NSInteger, CBManagerAuthorization) {
    CBManagerAuthorizationNotDetermined = 0,
    CBManagerAuthorizationRestricted,
    CBManagerAuthorizationDenied,
    CBManagerAuthorizationAllowedAlways,
};

CB_EXTERN_CLASS
@interface CBManager : NSObject

@property(nonatomic, assign, readonly) CBManagerState state;
@property(nonatomic, assign, readonly) CBManagerAuthorization authorization;
@property(class, nonatomic, assign, readonly) CBManagerAuthorization authorization;

@end

NS_ASSUME_NONNULL_END

#endif /* _CB_MANAGER_H_ */
