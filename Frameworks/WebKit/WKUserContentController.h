/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKUserContentController_h
#define WKUserContentController_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKContentRuleList;
@class WKContentWorld;
@class WKUserScript;
@protocol WKScriptMessageHandler;
@protocol WKScriptMessageHandlerWithReply;

WK_EXTERN
@interface WKUserContentController : NSObject <NSSecureCoding>

@property (nonatomic, readonly, copy) NSArray *userScripts;

- (void)addUserScript:(WKUserScript *)userScript;
- (void)removeAllUserScripts;

- (void)addScriptMessageHandler:(id<WKScriptMessageHandler>)scriptMessageHandler
                   contentWorld:(WKContentWorld *)world
                           name:(NSString *)name;

- (void)addScriptMessageHandler:(id<WKScriptMessageHandler>)scriptMessageHandler
                           name:(NSString *)name;

- (void)addScriptMessageHandlerWithReply:(id<WKScriptMessageHandlerWithReply>)scriptMessageHandlerWithReply
                            contentWorld:(WKContentWorld *)world
                                    name:(NSString *)name;

- (void)removeScriptMessageHandlerForName:(NSString *)name
                             contentWorld:(WKContentWorld *)contentWorld;

- (void)removeScriptMessageHandlerForName:(NSString *)name;

- (void)removeAllScriptMessageHandlersFromContentWorld:(WKContentWorld *)contentWorld;
- (void)removeAllScriptMessageHandlers;

- (void)addContentRuleList:(WKContentRuleList *)contentRuleList;
- (void)removeContentRuleList:(WKContentRuleList *)contentRuleList;
- (void)removeAllContentRuleLists;

@end

NS_ASSUME_NONNULL_END

#endif /* WKUserContentController_h */
