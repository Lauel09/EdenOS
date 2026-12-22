/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WebView_h
#define WebView_h

#import <WebKit/WKFoundation.h>
#import <WebKit/WKWebView.h>
#import <WebKit/WebPreferences.h>
#import <AppKit/NSView.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WebView;

WK_EXTERN
@interface WebFrame : NSObject
@property (nonatomic, readonly, weak, nullable) WebView *webView;
@property (nonatomic, readonly, copy, nullable) NSString *name;

- (void)loadRequest:(NSURLRequest *)request;
- (void)loadHTMLString:(NSString *)string baseURL:(nullable NSURL *)URL;
- (void)loadData:(NSData *)data
        MIMEType:(NSString *)MIMEType
textEncodingName:(NSString *)encodingName
         baseURL:(nullable NSURL *)URL;
- (void)stopLoading;
- (void)reload;
@end

WK_EXTERN
@interface WebView : NSView

- (instancetype)initWithFrame:(NSRect)frame
                    frameName:(nullable NSString *)frameName
                    groupName:(nullable NSString *)groupName;

@property (nonatomic, readonly, strong) WebFrame *mainFrame;
@property (nonatomic, strong) WebPreferences *preferences;
@property (nonatomic, copy, nullable) NSString *preferencesIdentifier;
@property (nonatomic, copy, nullable) NSString *mainFrameURL;
@property (nonatomic, readonly, copy, nullable) NSString *mainFrameTitle;
@property (nonatomic, copy, nullable) NSString *customUserAgent;
@property (nonatomic, copy, nullable) NSString *applicationNameForUserAgent;
@property (nonatomic) BOOL drawsBackground;
@property (nonatomic) BOOL shouldCloseWithWindow;
@property (nonatomic) float textSizeMultiplier;
@property (nonatomic, readonly) BOOL canGoBack;
@property (nonatomic, readonly) BOOL canGoForward;
@property (nonatomic, readonly, getter=isLoading) BOOL loading;
@property (nonatomic, readonly) double estimatedProgress;

@property (nonatomic, assign, nullable) id frameLoadDelegate;
@property (nonatomic, assign, nullable) id policyDelegate;
@property (nonatomic, assign, nullable) id UIDelegate;
@property (nonatomic, assign, nullable) id resourceLoadDelegate;
@property (nonatomic, assign, nullable) id downloadDelegate;

- (BOOL)goBack;
- (BOOL)goForward;
- (void)stopLoading:(nullable id)sender;
- (void)reload:(nullable id)sender;
- (void)reloadFromOrigin:(nullable id)sender;
- (void)close;

- (nullable NSString *)stringByEvaluatingJavaScriptFromString:(NSString *)script;

/* Accessor to the underlying WPE WebKit-backed WKWebView. */
@property (nonatomic, readonly, strong) WKWebView *edenWKWebView;

@end

NS_ASSUME_NONNULL_END

#endif /* WebView_h */
