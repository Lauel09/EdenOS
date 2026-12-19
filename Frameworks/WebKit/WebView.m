/* SPDX-License-Identifier: MPL-2.0
 * WebView.m -- Thin legacy WebKit1 WebView compatibility layer delegating
 * HTML loading, rendering, navigation, and JavaScript evaluation directly
 * to EdenOS's existing upstream litehtml-backed WKWebView.
 */
#import <WebKit/WebView.h>
#import <WebKit/WKWebViewConfiguration.h>
#import <WebKit/WKPreferences.h>
#import <WebKit/WKNavigationDelegate.h>

@interface WebFrame ()
- (instancetype)initWithWebView:(WebView *)webView name:(nullable NSString *)name;
@end

@implementation WebFrame

- (instancetype)initWithWebView:(WebView *)webView name:(nullable NSString *)name
{
    self = [super init];
    if (self != nil) {
        _webView = webView;
        _name = [name copy];
    }
    return self;
}

- (void)loadRequest:(NSURLRequest *)request
{
    [_webView.edenWKWebView loadRequest:request];
}

- (void)loadHTMLString:(NSString *)string baseURL:(nullable NSURL *)URL
{
    [_webView.edenWKWebView loadHTMLString:string baseURL:URL];
}

- (void)loadData:(NSData *)data
        MIMEType:(NSString *)MIMEType
textEncodingName:(NSString *)encodingName
         baseURL:(nullable NSURL *)URL
{
    [_webView.edenWKWebView loadData:data
                            MIMEType:MIMEType ?: @"text/html"
               characterEncodingName:encodingName ?: @"utf-8"
                             baseURL:URL ?: [NSURL URLWithString:@"about:blank"]];
}

- (void)stopLoading
{
    [_webView.edenWKWebView stopLoading];
}

- (void)reload
{
    [_webView.edenWKWebView reload];
}

@end

@interface WebView () <WKNavigationDelegate>
@end

@implementation WebView {
    WKWebView *_wkWebView;
    WebFrame *_mainFrame;
    WebPreferences *_preferences;
    NSString *_preferencesIdentifier;
    NSString *_applicationNameForUserAgent;
    BOOL _drawsBackground;
    BOOL _shouldCloseWithWindow;
    float _textSizeMultiplier;
}

- (instancetype)initWithFrame:(NSRect)frame
{
    return [self initWithFrame:frame frameName:nil groupName:nil];
}

- (instancetype)initWithFrame:(NSRect)frame
                    frameName:(nullable NSString *)frameName
                    groupName:(nullable NSString *)groupName
{
    (void)groupName;
    self = [super initWithFrame:frame];
    if (self != nil) {
        _preferences = [WebPreferences standardPreferences];
        _drawsBackground = YES;
        _shouldCloseWithWindow = YES;
        _textSizeMultiplier = 1.0f;

        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        _wkWebView = [[WKWebView alloc] initWithFrame:self.bounds configuration:cfg];
        _wkWebView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _wkWebView.navigationDelegate = self;
        [self addSubview:_wkWebView];

        _mainFrame = [[WebFrame alloc] initWithWebView:self name:frameName];
    }
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder
{
    self = [super initWithCoder:coder];
    if (self != nil) {
        _preferences = [WebPreferences standardPreferences];
        _drawsBackground = YES;
        _shouldCloseWithWindow = YES;
        _textSizeMultiplier = 1.0f;

        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        _wkWebView = [[WKWebView alloc] initWithFrame:self.bounds configuration:cfg];
        _wkWebView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _wkWebView.navigationDelegate = self;
        [self addSubview:_wkWebView];

        _mainFrame = [[WebFrame alloc] initWithWebView:self name:nil];
    }
    return self;
}

- (WKWebView *)edenWKWebView
{
    return _wkWebView;
}

- (WebFrame *)mainFrame
{
    return _mainFrame;
}

- (WebPreferences *)preferences
{
    return _preferences;
}

- (void)setPreferences:(WebPreferences *)preferences
{
    _preferences = preferences ?: [WebPreferences standardPreferences];
}

- (nullable NSString *)mainFrameURL
{
    return _wkWebView.URL.absoluteString;
}

- (void)setMainFrameURL:(nullable NSString *)urlString
{
    if (urlString.length == 0) return;
    NSURL *url = [NSURL URLWithString:urlString];
    if (url != nil) {
        [_wkWebView loadRequest:[NSURLRequest requestWithURL:url]];
    }
}

- (nullable NSString *)mainFrameTitle
{
    return _wkWebView.title;
}

- (nullable NSString *)customUserAgent
{
    return _wkWebView.customUserAgent;
}

- (void)setCustomUserAgent:(nullable NSString *)customUserAgent
{
    _wkWebView.customUserAgent = customUserAgent;
}

- (BOOL)canGoBack
{
    return _wkWebView.canGoBack;
}

- (BOOL)canGoForward
{
    return _wkWebView.canGoForward;
}

- (BOOL)isLoading
{
    return _wkWebView.isLoading;
}

- (double)estimatedProgress
{
    return _wkWebView.estimatedProgress;
}

- (BOOL)goBack
{
    return [_wkWebView goBack] != nil;
}

- (BOOL)goForward
{
    return [_wkWebView goForward] != nil;
}

- (void)stopLoading:(nullable id)sender
{
    (void)sender;
    [_wkWebView stopLoading];
}

- (void)reload:(nullable id)sender
{
    (void)sender;
    [_wkWebView reload];
}

- (void)reloadFromOrigin:(nullable id)sender
{
    (void)sender;
    [_wkWebView reloadFromOrigin];
}

- (void)close
{
    [_wkWebView stopLoading];
}

- (nullable NSString *)stringByEvaluatingJavaScriptFromString:(NSString *)script
{
    if (script.length == 0) {
        return @"";
    }
    __block NSString *resultStr = nil;
    __block BOOL done = NO;
    [_wkWebView evaluateJavaScript:script completionHandler:^(id res, NSError *err) {
        (void)err;
        if (res != nil && res != [NSNull null]) {
            resultStr = [res description];
        } else {
            resultStr = @"";
        }
        done = YES;
    }];
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
    while (!done && [deadline timeIntervalSinceNow] > 0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return resultStr ?: @"";
}

#pragma mark - WKNavigationDelegate forwarding to legacy WebFrameLoadDelegate

- (void)webView:(WKWebView *)webView didFinishNavigation:(null_unspecified WKNavigation *)navigation
{
    (void)webView;
    (void)navigation;
    SEL sel = NSSelectorFromString(@"webView:didFinishLoadForFrame:");
    if (_frameLoadDelegate != nil && [_frameLoadDelegate respondsToSelector:sel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [_frameLoadDelegate performSelector:sel withObject:self withObject:_mainFrame];
#pragma clang diagnostic pop
    }
}

@end
