/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKNavigation_h
#define WKNavigation_h

#import <WebKit/WKFoundation.h>
#import <WebKit/WKWebpagePreferences.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKNavigation : NSObject

@property (nonatomic, readonly) WKContentMode effectiveContentMode;

@end

NS_ASSUME_NONNULL_END

#endif /* WKNavigation_h */
