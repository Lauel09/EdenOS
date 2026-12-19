/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKInternal_h
#define WKInternal_h

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <AppKit/NSView.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSEvent.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "WebKit.h"

NS_ASSUME_NONNULL_BEGIN

void WKDispatchMain(void (^block)(void));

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

/* ---- DOM & CSS Structures ---- */

typedef NS_ENUM(NSInteger, WKDOMNodeType) {
    WKDOMNodeTypeElement = 1,
    WKDOMNodeTypeText = 3,
    WKDOMNodeTypeComment = 8,
    WKDOMNodeTypeDocument = 9,
};

typedef struct {
    CGFloat r, g, b, a;
    BOOL valid;
} WKCSSColor;

typedef NS_ENUM(NSInteger, WKCSSDisplay) {
    WKCSSDisplayBlock = 0,
    WKCSSDisplayInline,
    WKCSSDisplayNone,
    WKCSSDisplayFlex,
};

typedef NS_ENUM(NSInteger, WKCSSTextAlign) {
    WKCSSTextAlignLeft = 0,
    WKCSSTextAlignCenter,
    WKCSSTextAlignRight,
};

@interface WKComputedStyle : NSObject
@property (nonatomic, assign) WKCSSDisplay display;
@property (nonatomic, assign) WKCSSColor color;
@property (nonatomic, assign) WKCSSColor backgroundColor;
@property (nonatomic, assign) CGFloat fontSize;
@property (nonatomic, assign) BOOL fontBold;
@property (nonatomic, assign) CGFloat width;   /* -1 = auto */
@property (nonatomic, assign) CGFloat height;  /* -1 = auto */
@property (nonatomic, assign) CGFloat marginTop;
@property (nonatomic, assign) CGFloat marginRight;
@property (nonatomic, assign) CGFloat marginBottom;
@property (nonatomic, assign) CGFloat marginLeft;
@property (nonatomic, assign) CGFloat paddingTop;
@property (nonatomic, assign) CGFloat paddingRight;
@property (nonatomic, assign) CGFloat paddingBottom;
@property (nonatomic, assign) CGFloat paddingLeft;
@property (nonatomic, assign) CGFloat borderWidth;
@property (nonatomic, assign) WKCSSColor borderColor;
@property (nonatomic, assign) WKCSSTextAlign textAlign;
@property (nonatomic, assign) BOOL flexColumn;
@end

@interface WKDOMNode : NSObject
@property (nonatomic, assign) NSInteger nodeId;
@property (nonatomic, assign) WKDOMNodeType nodeType;
@property (nonatomic, copy) NSString *tagName; /* lowercase for elements, @"#text" for text, @"#document" for doc */
@property (nonatomic, copy) NSString *textValue; /* used for text nodes */
@property (nonatomic, strong) NSMutableDictionary *attributes;
@property (nonatomic, strong) NSMutableDictionary *inlineStyles;
@property (nonatomic, strong) NSMutableArray *children;
@property (nonatomic, weak, nullable) WKDOMNode *parent;
@property (nonatomic, strong, nullable) WKComputedStyle *computedStyle;
@property (nonatomic, assign) CGRect layoutRect;

- (instancetype)initWithType:(WKDOMNodeType)type tagName:(NSString *)tagName;
- (void)appendChild:(WKDOMNode *)child;
- (void)removeChild:(WKDOMNode *)child;
- (NSString *)textContent;
- (void)setTextContent:(NSString *)text;
- (NSString *)innerHTML;
- (void)setInnerHTML:(NSString *)html;
- (nullable NSString *)attributeForName:(NSString *)name;
- (void)setAttribute:(NSString *)name value:(NSString *)value;
- (void)removeAttribute:(NSString *)name;
- (NSArray *)elementChildren;
@end

@interface WKCSSRule : NSObject
@property (nonatomic, copy) NSString *selector;
@property (nonatomic, strong) NSDictionary *declarations;
@property (nonatomic, assign) NSInteger specificity;
@property (nonatomic, assign) NSInteger order;
@end

@interface WKDOMDocument : NSObject
@property (nonatomic, strong) WKDOMNode *rootNode;
@property (nonatomic, strong, nullable) WKDOMNode *htmlNode;
@property (nonatomic, strong, nullable) WKDOMNode *headNode;
@property (nonatomic, strong, nullable) WKDOMNode *bodyNode;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *urlString;
@property (nonatomic, copy) NSString *readyState;
@property (nonatomic, strong) NSMutableArray *styleRules;
@property (nonatomic, strong) NSMutableDictionary *nodeRegistry;
@property (nonatomic, assign) NSInteger nextNodeId;
@property (nonatomic, assign) BOOL layoutDirty;

+ (instancetype)parseHTML:(NSString *)html urlString:(NSString *)urlString;
- (WKDOMNode *)registerNode:(WKDOMNode *)node;
- (nullable WKDOMNode *)nodeForId:(NSInteger)nodeId;
- (WKDOMNode *)createElement:(NSString *)tagName;
- (WKDOMNode *)createTextNode:(NSString *)text;
- (nullable WKDOMNode *)getElementById:(NSString *)elementId;
- (NSArray *)getElementsByTagName:(NSString *)tagName root:(nullable WKDOMNode *)root;
- (NSArray *)getElementsByClassName:(NSString *)className root:(nullable WKDOMNode *)root;
- (nullable WKDOMNode *)querySelector:(NSString *)selector root:(nullable WKDOMNode *)root;
- (NSArray *)querySelectorAll:(NSString *)selector root:(nullable WKDOMNode *)root;
- (NSArray *)collectScriptSources;
- (void)rebuildStyleRules;
- (void)resolveStyles;
@end

/* ---- CSS & Layout / Render helpers ---- */

WKCSSColor WKParseCSSColor(NSString *value);
NSDictionary *WKParseCSSDeclarations(NSString *cssText);
void WKComputeLayout(WKDOMDocument *doc, CGSize viewportSize);
void WKRenderDocumentInContext(WKDOMDocument *doc, CGContextRef ctx, CGSize viewportSize, CGRect clipRect);

/* ---- JS Bridge ---- */

@interface WKJSPageContext : NSObject
@property (nonatomic, strong) JSContext *jsContext;
@property (nonatomic, weak, nullable) WKWebView *webView;
@property (nonatomic, strong) WKDOMDocument *document;
@property (nonatomic, strong) WKUserContentController *userContentController;

- (instancetype)initWithWebView:(WKWebView *)webView
                       document:(WKDOMDocument *)document
          userContentController:(WKUserContentController *)ucc;
- (void)installDOMAndMessageHandlers;
- (void)runUserScriptsForInjectionTime:(WKUserScriptInjectionTime)injectionTime;
- (void)executeDocumentScripts;
- (nullable id)evaluateScript:(NSString *)script error:(NSError * _Nullable * _Nullable)outError;
@end

NS_ASSUME_NONNULL_END

#endif /* WKInternal_h */
