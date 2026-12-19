/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKScriptMessage_h
#define WKScriptMessage_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKContentWorld;
@class WKFrameInfo;
@class WKWebView;

WK_EXTERN
@interface WKScriptMessage : NSObject

@property (nonatomic, readonly, copy) id body;
@property (nullable, nonatomic, readonly, weak) WKWebView *webView;
@property (nonatomic, readonly, copy) WKFrameInfo *frameInfo;
@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly) WKContentWorld *world;

@end

NS_ASSUME_NONNULL_END

#endif /* WKScriptMessage_h */
