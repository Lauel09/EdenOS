/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKFrameInfo_h
#define WKFrameInfo_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKWebView;

WK_EXTERN
@interface WKSecurityOrigin : NSObject

- (instancetype)init NS_UNAVAILABLE;

@property (nonatomic, readonly, copy) NSString *protocol;
@property (nonatomic, readonly, copy) NSString *host;
@property (nonatomic, readonly) NSInteger port;

@end

WK_EXTERN
@interface WKFrameInfo : NSObject <NSCopying>

@property (nonatomic, readonly, getter=isMainFrame) BOOL mainFrame;
@property (nonatomic, readonly, copy) NSURLRequest *request;
@property (nonatomic, readonly) WKSecurityOrigin *securityOrigin;
@property (nonatomic, readonly, weak, nullable) WKWebView *webView;

@end

NS_ASSUME_NONNULL_END

#endif /* WKFrameInfo_h */
