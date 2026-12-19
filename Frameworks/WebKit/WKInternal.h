/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKInternal_h
#define WKInternal_h

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <AppKit/NSView.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSEvent.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "WebKit.h"

NS_ASSUME_NONNULL_BEGIN

#ifdef __cplusplus
extern "C" {
#endif
void WKDispatchMain(void (^block)(void));
CGGradientRef _Nullable WKLHGradientCreateWithColorComponents(CGColorSpaceRef space,
                                                              const CGFloat *components,
                                                              const CGFloat *locations,
                                                              size_t count);
void WKLHGradientRelease(CGGradientRef _Nullable gradient);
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
@property (nonatomic, copy, nullable) void (^onComplete)(NSURLResponse * _Nullable response, NSData * _Nullable data, NSError * _Nullable error);
- (instancetype)initWithRequest:(NSURLRequest *)request;
@end

/* ---- Upstream litehtml + gumbo-parser Document Adapter ---- */

typedef NS_ENUM(NSInteger, WKDOMNodeType) {
    WKDOMNodeTypeElement = 1,
    WKDOMNodeTypeText = 3,
    WKDOMNodeTypeComment = 8,
    WKDOMNodeTypeDocument = 9,
};

@interface WKLiteHTMLDocument : NSObject
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *urlString;
@property (nonatomic, copy) NSString *readyState;
@property (nonatomic, assign) BOOL layoutDirty;
@property (nonatomic, assign) CGSize lastViewportSize;

+ (instancetype)documentWithHTML:(NSString *)html
                       urlString:(NSString *)urlString
                   configuration:(nullable WKWebViewConfiguration *)configuration
                         webView:(nullable WKWebView *)webView;

- (NSInteger)htmlNodeId;
- (NSInteger)headNodeId;
- (NSInteger)bodyNodeId;

- (NSArray *)collectScriptSources;

/* Node inspection & traversal */
- (BOOL)hasNodeForId:(NSInteger)nodeId;
- (WKDOMNodeType)nodeTypeForId:(NSInteger)nodeId;
- (NSString *)tagNameForId:(NSInteger)nodeId;
- (NSInteger)parentIdForId:(NSInteger)nodeId;
- (NSArray *)childIdsForId:(NSInteger)nodeId;
- (NSArray *)elementChildIdsForId:(NSInteger)nodeId;

/* DOM Queries (backed by litehtml CSS3 selector engine & Gumbo tree) */
- (NSInteger)elementIdById:(NSString *)elementId;
- (NSArray *)elementIdsByTagName:(NSString *)tagName rootId:(NSInteger)rootId;
- (NSArray *)elementIdsByClassName:(NSString *)className rootId:(NSInteger)rootId;
- (NSInteger)querySelector:(NSString *)selector rootId:(NSInteger)rootId;
- (NSArray *)querySelectorAll:(NSString *)selector rootId:(NSInteger)rootId;

/* DOM Mutations */
- (NSInteger)createElement:(NSString *)tagName;
- (NSInteger)createTextNode:(NSString *)text;
- (void)appendChildId:(NSInteger)childId toParentId:(NSInteger)parentId;
- (void)removeChildId:(NSInteger)childId fromParentId:(NSInteger)parentId;

- (NSString *)textContentForId:(NSInteger)nodeId;
- (void)setTextContent:(NSString *)text forId:(NSInteger)nodeId;
- (NSString *)innerHTMLForId:(NSInteger)nodeId;
- (void)setInnerHTML:(NSString *)html forId:(NSInteger)nodeId;

- (nullable NSString *)attributeNamed:(NSString *)name forId:(NSInteger)nodeId;
- (void)setAttributeNamed:(NSString *)name value:(NSString *)value forId:(NSInteger)nodeId;
- (void)removeAttributeNamed:(NSString *)name forId:(NSInteger)nodeId;

- (NSString *)inlineStyleNamed:(NSString *)kebabProperty forId:(NSInteger)nodeId;
- (void)setInlineStyleNamed:(NSString *)kebabProperty value:(NSString *)value forId:(NSInteger)nodeId;

/* Layout geometry & computed styles (from litehtml) */
- (NSDictionary *)boundingClientRectForId:(NSInteger)nodeId;
- (NSString *)computedStyleProperty:(NSString *)kebabProperty forId:(NSInteger)nodeId;

/* Layout & CoreGraphics/CoreText Rendering */
- (void)layoutForViewportSize:(CGSize)viewportSize;
- (void)renderInContext:(CGContextRef)ctx viewportSize:(CGSize)viewportSize clipRect:(CGRect)clipRect;
@end

/* ---- JS Bridge ---- */

@interface WKJSPageContext : NSObject
@property (nonatomic, strong) JSContext *jsContext;
@property (nonatomic, weak, nullable) WKWebView *webView;
@property (nonatomic, strong) WKLiteHTMLDocument *document;
@property (nonatomic, strong) WKUserContentController *userContentController;

- (instancetype)initWithWebView:(WKWebView *)webView
                       document:(WKLiteHTMLDocument *)document
          userContentController:(WKUserContentController *)ucc;
- (void)installDOMAndMessageHandlers;
- (void)runUserScriptsForInjectionTime:(WKUserScriptInjectionTime)injectionTime;
- (void)executeDocumentScripts;
- (nullable id)evaluateScript:(NSString *)script error:(NSError * _Nullable * _Nullable)outError;
@end

NS_ASSUME_NONNULL_END

#endif /* WKInternal_h */
