/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKURLSchemeHandler_h
#define WKURLSchemeHandler_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKWebView;
@protocol WKURLSchemeTask;

@protocol WKURLSchemeHandler <NSObject>

- (void)webView:(WKWebView *)webView startURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask;
- (void)webView:(WKWebView *)webView stopURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask;

@end

NS_ASSUME_NONNULL_END

#endif /* WKURLSchemeHandler_h */
