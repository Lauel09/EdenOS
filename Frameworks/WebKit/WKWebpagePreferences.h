/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWebpagePreferences_h
#define WKWebpagePreferences_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, WKContentMode) {
    WKContentModeRecommended,
    WKContentModeMobile,
    WKContentModeDesktop,
};

WK_EXTERN
@interface WKWebpagePreferences : NSObject

@property (nonatomic) WKContentMode preferredContentMode;
@property (nonatomic) BOOL allowsContentJavaScript;
@property (nonatomic, getter=isLockdownModeEnabled) BOOL lockdownModeEnabled;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWebpagePreferences_h */
