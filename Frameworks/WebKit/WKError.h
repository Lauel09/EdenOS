/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKError_h
#define WKError_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN NSString * const WKErrorDomain;

typedef NS_ENUM(NSInteger, WKErrorCode) {
    WKErrorUnknown = 1,
    WKErrorWebContentProcessTerminated,
    WKErrorWebViewInvalidated,
    WKErrorJavaScriptExceptionOccurred,
    WKErrorJavaScriptResultTypeIsUnsupported,
    WKErrorContentRuleListStoreCompileFailed,
    WKErrorContentRuleListStoreLookUpFailed,
    WKErrorContentRuleListStoreRemoveFailed,
    WKErrorContentRuleListStoreVersionMismatch,
    WKErrorAttributedStringContentFailedToLoad,
    WKErrorAttributedStringContentLoadTimedOut,
    WKErrorJavaScriptInvalidFrameTarget,
    WKErrorNavigationAppBoundDomain,
    WKErrorJavaScriptAppBoundDomain,
    WKErrorDuplicateCredential,
    WKErrorMalformedCredential,
    WKErrorCredentialNotFound,
};

NS_ASSUME_NONNULL_END

#endif /* WKError_h */
