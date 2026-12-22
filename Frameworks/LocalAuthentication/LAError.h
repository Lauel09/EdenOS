/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _LOCALAUTHENTICATION_LAERROR_H_
#define _LOCALAUTHENTICATION_LAERROR_H_

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LABase.h>
#import <LocalAuthentication/LAPublicDefines.h>

NS_ASSUME_NONNULL_BEGIN

LA_EXTERN NSString *const LAErrorDomain;

typedef NS_ENUM(NSInteger, LAError) {
    LAErrorAuthenticationFailed = kLAErrorAuthenticationFailed,
    LAErrorUserCancel = kLAErrorUserCancel,
    LAErrorUserFallback = kLAErrorUserFallback,
    LAErrorSystemCancel = kLAErrorSystemCancel,
    LAErrorPasscodeNotSet = kLAErrorPasscodeNotSet,
    LAErrorTouchIDNotAvailable = kLAErrorTouchIDNotAvailable,
    LAErrorTouchIDNotEnrolled = kLAErrorTouchIDNotEnrolled,
    LAErrorTouchIDLockout = kLAErrorTouchIDLockout,
    LAErrorAppCancel = kLAErrorAppCancel,
    LAErrorInvalidContext = kLAErrorInvalidContext,
    LAErrorBiometryNotAvailable = kLAErrorBiometryNotAvailable,
    LAErrorBiometryNotEnrolled = kLAErrorBiometryNotEnrolled,
    LAErrorBiometryLockout = kLAErrorBiometryLockout,
    LAErrorNotInteractive = kLAErrorNotInteractive,
    LAErrorWatchNotAvailable = kLAErrorWatchNotAvailable,
    LAErrorCompanionNotAvailable = kLAErrorCompanionNotAvailable,
    LAErrorBiometryNotPaired = kLAErrorBiometryNotPaired,
    LAErrorBiometryDisconnected = kLAErrorBiometryDisconnected,
    LAErrorInvalidDimensions = kLAErrorInvalidDimensions,
};

NS_ASSUME_NONNULL_END

#endif /* _LOCALAUTHENTICATION_LAERROR_H_ */
