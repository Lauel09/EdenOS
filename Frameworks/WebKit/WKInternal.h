/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKInternal_h
#define WKInternal_h

#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSView.h>
#import <AppKit/NSWindow.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#ifdef __cplusplus
extern "C" {
#endif
#import <IOSurface/IOSurfaceRef.h>
#ifdef __cplusplus
}
#endif
#import "WebKit.h"

NS_ASSUME_NONNULL_BEGIN

@class WKWPEBridge;
@class WKWPEContentFilterBridge;
@class WKWPEContentRuleListStoreBridge;
@class WKWPEDataStoreBridge;

#ifdef __cplusplus
extern "C" {
#endif
void WKDispatchMain(void (^block)(void));
#ifdef __cplusplus
}
#endif

/* ---- Internal class initializers & helpers ---- */

@interface WKSecurityOrigin (WKInternal)
- (instancetype)_initWithURL:(nullable NSURL *)url;
@end

@interface WKFrameInfo (WKInternal)
- (instancetype)_initWithRequest:(NSURLRequest *)request
                       mainFrame:(BOOL)mainFrame
                         webView:(nullable WKWebView *)webView;
@end

@interface WKNavigation (WKInternal)
@property (nonatomic, assign) WKContentMode _effectiveContentMode;
@property (nonatomic, assign) BOOL _cancelled;
@property (nonatomic, copy, nullable) NSURL *_targetURL;
@end

@interface WKNavigationAction (WKInternal)
- (instancetype)_initWithRequest:(NSURLRequest *)request
                  navigationType:(WKNavigationType)navType
                     sourceFrame:(WKFrameInfo *)sourceFrame
                     targetFrame:(nullable WKFrameInfo *)targetFrame;
@end

@interface WKNavigationResponse (WKInternal)
- (instancetype)_initWithResponse:(NSURLResponse *)response
                     forMainFrame:(BOOL)forMainFrame
                  canShowMIMEType:(BOOL)canShow;
@end

@interface WKScriptMessage (WKInternal)
- (instancetype)_initWithName:(NSString *)name
                         body:(id)body
                      webView:(nullable WKWebView *)webView
                    frameInfo:(WKFrameInfo *)frameInfo
                        world:(WKContentWorld *)world;
@end

@interface WKUserContentController (WKInternal)
- (NSDictionary *)_allMessageHandlers;
- (nullable id<WKScriptMessageHandler>)_messageHandlerForName:(NSString *)name;
- (NSDictionary *)_allReplyMessageHandlers;
- (nullable id<WKScriptMessageHandlerWithReply>)_replyMessageHandlerForName:(NSString *)name;
- (NSArray *)_allContentRuleLists;
- (void)_attachWPEBridge:(WKWPEBridge *)bridge;
- (void)_detachWPEBridge:(WKWPEBridge *)bridge;
@end

@interface WKContentRuleList (WKInternal)
- (instancetype)_initWithIdentifier:(NSString *)identifier filterBridge:(WKWPEContentFilterBridge *)filterBridge;
- (nullable WKWPEContentFilterBridge *)_filterBridge;
@end

@interface WKFindResult (WKInternal)
- (instancetype)_initWithMatchFound:(BOOL)matchFound matchCount:(NSUInteger)matchCount;
@end

@interface WKHTTPCookieStore (WKInternal)
- (instancetype)_initWithDataStoreBridge:(WKWPEDataStoreBridge *)bridge;
- (void)_notifyObservers;
@end

@interface WKWebsiteDataStore (WKInternal)
- (WKWPEDataStoreBridge *)_wpeDataStoreBridge;
@end

@interface WKBackForwardListItem (WKInternal)
- (instancetype)_initWithURL:(NSURL *)url
                  initialURL:(NSURL *)initialURL
                       title:(nullable NSString *)title
                        html:(nullable NSString *)html
                     baseURL:(nullable NSURL *)baseURL;
@property (nonatomic, copy, nullable) NSString *_title;
@property (nonatomic, copy, nullable) NSString *_cachedHTML;
@property (nonatomic, copy, nullable) NSURL *_cachedBaseURL;
@end

@interface WKBackForwardList (WKInternal)
- (void)_pushItem:(WKBackForwardListItem *)item;
- (BOOL)_goToItem:(WKBackForwardListItem *)item;
- (void)_updateCurrentTitle:(nullable NSString *)title;
- (void)_replaceWithBackItems:(NSArray *)backItems
                  currentItem:(nullable WKBackForwardListItem *)currentItem
                 forwardItems:(NSArray *)forwardItems;
- (NSInteger)_offsetForItem:(WKBackForwardListItem *)item;
- (BOOL)_canGoBack;
- (BOOL)_canGoForward;
@end

@interface WKWebViewConfiguration (WKInternal)
- (NSDictionary *)_schemeHandlers;
@end

@interface WKURLSchemeTaskImpl : NSObject <WKURLSchemeTask>
@property (nonatomic, readonly, copy) NSURLRequest *request;
@property (nonatomic, strong, nullable) NSURLResponse *receivedResponse;
@property (nonatomic, strong) NSMutableData *receivedData;
@property (nonatomic, assign) BOOL finished;
@property (nonatomic, assign) BOOL stopped;
@property (nonatomic, copy, nullable) void (^onComplete)(NSURLResponse * _Nullable response,
                                                         NSData * _Nullable data,
                                                         NSError * _Nullable error);
- (instancetype)initWithRequest:(NSURLRequest *)request;
@end

@interface WKWebView (WKWPEInternal)
- (void)_wpeSyncTitle:(NSString *)title
                  URL:(nullable NSURL *)url
              loading:(BOOL)loading
    estimatedProgress:(double)progress;
- (void)_wpeSyncBackForwardList;
- (void)_wpeDidStartProvisionalNavigation;
- (void)_wpeDidReceiveServerRedirect;
- (void)_wpeDidCommitNavigation;
- (void)_wpeDidFinishNavigation;
- (void)_wpeDidFailNavigation:(NSError *)error provisional:(BOOL)provisional;
- (uint64_t)_wpeFrameCount;
- (nullable IOSurfaceRef)_wpeCopyLatestIOSurface CF_RETURNS_RETAINED;
- (nullable WKWPEBridge *)_wpeBridge;
@end

NS_ASSUME_NONNULL_END

#endif /* WKInternal_h */
