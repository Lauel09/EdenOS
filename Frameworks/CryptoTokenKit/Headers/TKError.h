/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

#ifndef TK_EXTERN
#ifdef __cplusplus
#define TK_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define TK_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

TK_EXTERN NSString *const TKErrorDomain;

typedef NS_ENUM(NSInteger, TKErrorCode) {
    TKErrorCodeNotImplemented = -1,
    TKErrorCodeCommunicationError = -2,
    TKErrorCodeCorruptedData = -3,
    TKErrorCodeCanceledByUser = -4,
    TKErrorCodeAuthenticationFailed = -5,
    TKErrorCodeObjectNotFound = -6,
    TKErrorCodeTokenNotFound = -7,
    TKErrorCodeBadParameter = -8,
    TKErrorCodeAuthenticationNeeded = -9,

    TKErrorAuthenticationFailed = TKErrorCodeAuthenticationFailed,
    TKErrorObjectNotFound = TKErrorCodeObjectNotFound,
    TKErrorTokenNotFound = TKErrorCodeTokenNotFound,
};

NS_ASSUME_NONNULL_END
