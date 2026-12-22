/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKScriptMessageHandler_h
#define WKScriptMessageHandler_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKScriptMessage;
@class WKUserContentController;

@protocol WKScriptMessageHandler <NSObject>

@required
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message;

@end

@protocol WKScriptMessageHandlerWithReply <NSObject>

@required
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message
                 replyHandler:(void (^)(id _Nullable reply, NSString * _Nullable errorMessage))replyHandler;

@end

NS_ASSUME_NONNULL_END

#endif /* WKScriptMessageHandler_h */
