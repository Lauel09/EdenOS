/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"

@implementation WKWebView {
    WKWebViewConfiguration *_configuration;
    WKBackForwardList *_backForwardList;
    WKLiteHTMLDocument *_document;
    WKJSPageContext *_jsPage;
    WKNavigation *_activeNavigation;
    NSURLSessionDataTask *_activeDataTask;
    WKURLSchemeTaskImpl *_activeSchemeTask;
    NSString *_title;
    NSURL *_URL;
    BOOL _loading;
    double _estimatedProgress;
    BOOL _hasOnlySecureContent;
}

#pragma mark - Initialization

- (instancetype)initWithFrame:(CGRect)frame configuration:(WKWebViewConfiguration *)configuration {
    self = [super initWithFrame:frame];
    if (self) {
        _configuration = configuration ? [configuration copy] : [[WKWebViewConfiguration alloc] init];
        _backForwardList = [[WKBackForwardList alloc] init];
        _document = [WKLiteHTMLDocument documentWithHTML:@"<html><head></head><body></body></html>"
                                               urlString:@"about:blank"
                                           configuration:_configuration
                                                 webView:self];
        _jsPage = [[WKJSPageContext alloc] initWithWebView:self
                                                  document:_document
                                     userContentController:_configuration.userContentController];
        [_jsPage installDOMAndMessageHandlers];
        _title = @"";
        _URL = nil;
        _loading = NO;
        _estimatedProgress = 0.0;
        _hasOnlySecureContent = NO;
        _pageZoom = 1.0;
        _magnification = 1.0;
        _allowsLinkPreview = YES;
    }
    return self;
}

- (instancetype)initWithFrame:(NSRect)frame {
    return [self initWithFrame:frame configuration:[[WKWebViewConfiguration alloc] init]];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self) {
        _configuration = [[WKWebViewConfiguration alloc] init];
        _backForwardList = [[WKBackForwardList alloc] init];
        _document = [WKLiteHTMLDocument documentWithHTML:@"<html><head></head><body></body></html>"
                                               urlString:@"about:blank"
                                           configuration:_configuration
                                                 webView:self];
        _jsPage = [[WKJSPageContext alloc] initWithWebView:self
                                                  document:_document
                                     userContentController:_configuration.userContentController];
        [_jsPage installDOMAndMessageHandlers];
        _title = @"";
        _pageZoom = 1.0;
        _magnification = 1.0;
    }
    return self;
}

- (void)dealloc {
    [self stopLoading];
}

#pragma mark - Properties

- (WKWebViewConfiguration *)configuration { return [_configuration copy]; }
- (WKBackForwardList *)backForwardList { return _backForwardList; }
- (NSString *)title { return _title; }
- (NSURL *)URL { return _URL; }
- (BOOL)isLoading { return _loading; }
- (double)estimatedProgress { return _estimatedProgress; }
- (BOOL)hasOnlySecureContent { return _hasOnlySecureContent; }
- (BOOL)canGoBack { return [_backForwardList _canGoBack]; }
- (BOOL)canGoForward { return [_backForwardList _canGoForward]; }

+ (BOOL)handlesURLScheme:(NSString *)urlScheme {
    if (!urlScheme.length) return NO;
    NSString *s = [urlScheme lowercaseString];
    return [s isEqualToString:@"http"] || [s isEqualToString:@"https"] ||
           [s isEqualToString:@"file"] || [s isEqualToString:@"data"] ||
           [s isEqualToString:@"about"];
}

#pragma mark - Navigation Core

- (void)_cancelActiveLoads {
    if (_activeNavigation) {
        _activeNavigation._cancelled = YES;
        _activeNavigation = nil;
    }
    if (_activeDataTask) {
        [_activeDataTask cancel];
        _activeDataTask = nil;
    }
    if (_activeSchemeTask) {
        _activeSchemeTask.stopped = YES;
        NSString *scheme = _activeSchemeTask.request.URL.scheme;
        id<WKURLSchemeHandler> handler = [_configuration urlSchemeHandlerForURLScheme:scheme];
        if (handler && [handler respondsToSelector:@selector(webView:stopURLSchemeTask:)]) {
            [handler webView:self stopURLSchemeTask:_activeSchemeTask];
        }
        _activeSchemeTask = nil;
    }
}

- (void)stopLoading {
    [self _cancelActiveLoads];
    _loading = NO;
}

- (void)_failProvisionalNavigation:(WKNavigation *)nav error:(NSError *)error {
    if (nav._cancelled) return;
    _loading = NO;
    _estimatedProgress = 0.0;
    if (_activeNavigation == nav) _activeNavigation = nil;
    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didFailProvisionalNavigation:withError:)]) {
        [del webView:self didFailProvisionalNavigation:nav withError:error];
    }
}

- (void)_commitAndFinishHTML:(NSString *)html
                         url:(NSURL *)url
                     baseURL:(NSURL *)baseURL
                  navigation:(WKNavigation *)nav
                 pushHistory:(BOOL)pushHistory {
    if (nav._cancelled) return;

    NSURL *effectiveURL = url ?: baseURL ?: [NSURL URLWithString:@"about:blank"];
    _URL = [effectiveURL copy];
    _hasOnlySecureContent = [[effectiveURL.scheme lowercaseString] isEqualToString:@"https"];
    _estimatedProgress = 0.5;

    if (pushHistory) {
        WKBackForwardListItem *item = [[WKBackForwardListItem alloc] _initWithURL:effectiveURL
                                                                       initialURL:effectiveURL
                                                                            title:nil
                                                                             html:html
                                                                          baseURL:baseURL];
        [_backForwardList _pushItem:item];
    }

    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didCommitNavigation:)]) {
        [del webView:self didCommitNavigation:nav];
    }
    if (nav._cancelled) return;

    /* Parse HTML into live upstream litehtml + gumbo-parser document */
    _document = [WKLiteHTMLDocument documentWithHTML:html ?: @""
                                           urlString:effectiveURL.absoluteString ?: @"about:blank"
                                       configuration:_configuration
                                             webView:self];
    CGSize vp = self.bounds.size;
    if (vp.width <= 0 || vp.height <= 0) vp = CGSizeMake(320.0, 240.0);
    _document.lastViewportSize = vp;
    _document.readyState = @"loading";

    /* Create fresh JSContext and bind DOM + message handlers */
    _jsPage = [[WKJSPageContext alloc] initWithWebView:self
                                              document:_document
                                 userContentController:_configuration.userContentController];
    [_jsPage installDOMAndMessageHandlers];

    BOOL jsEnabled = _configuration.defaultWebpagePreferences.allowsContentJavaScript &&
                     _configuration.preferences.javaScriptEnabled;

    /* AtDocumentStart user scripts */
    if (jsEnabled) {
        [_jsPage runUserScriptsForInjectionTime:WKUserScriptInjectionTimeAtDocumentStart];
    }

    /* Execute <script> tags in document order */
    if (jsEnabled) {
        [_jsPage executeDocumentScripts];
    }
    _document.readyState = @"interactive";

    /* AtDocumentEnd user scripts */
    if (jsEnabled) {
        [_jsPage runUserScriptsForInjectionTime:WKUserScriptInjectionTimeAtDocumentEnd];
    }
    _document.readyState = @"complete";

    /* Sync title and history item */
    _title = [_document.title copy] ?: @"";
    [_backForwardList _updateCurrentTitle:_title];

    /* Compute initial upstream litehtml layout */
    [_document layoutForViewportSize:vp];

    _loading = NO;
    _estimatedProgress = 1.0;
    if (_activeNavigation == nav) _activeNavigation = nil;

    [self setNeedsDisplay:YES];

    if (del && [del respondsToSelector:@selector(webView:didFinishNavigation:)]) {
        [del webView:self didFinishNavigation:nav];
    }
}

- (void)_beginNavigationWithRequest:(NSURLRequest *)request
                     navigationType:(WKNavigationType)navType
                         inlineHTML:(nullable NSString *)inlineHTML
                            baseURL:(nullable NSURL *)baseURL
                        pushHistory:(BOOL)pushHistory
                         navigation:(WKNavigation *)nav {
    NSURL *reqURL = request.URL ?: baseURL ?: [NSURL URLWithString:@"about:blank"];
    NSURLRequest *effectiveReq = request ?: [NSURLRequest requestWithURL:reqURL];

    WKFrameInfo *frameInfo = [[WKFrameInfo alloc] _initWithRequest:effectiveReq mainFrame:YES webView:self];
    WKNavigationAction *action = [[WKNavigationAction alloc] _initWithRequest:effectiveReq
                                                               navigationType:navType
                                                                  sourceFrame:frameInfo
                                                                  targetFrame:frameInfo];

    void (^proceedWithPolicy)(WKNavigationActionPolicy) = ^(WKNavigationActionPolicy policy) {
        if (nav._cancelled) return;
        if (policy == WKNavigationActionPolicyCancel) {
            NSError *cancelErr = [NSError errorWithDomain:WKErrorDomain
                                                     code:102
                                                 userInfo:@{ NSLocalizedDescriptionKey: @"Frame load interrupted" }];
            [self _failProvisionalNavigation:nav error:cancelErr];
            return;
        }

        self->_loading = YES;
        self->_estimatedProgress = 0.1;
        id<WKNavigationDelegate> del = self.navigationDelegate;
        if (del && [del respondsToSelector:@selector(webView:didStartProvisionalNavigation:)]) {
            [del webView:self didStartProvisionalNavigation:nav];
        }
        if (nav._cancelled) return;

        /* Case 1: Inline HTML (loadHTMLString / loadData / cached back-forward item) */
        if (inlineHTML != nil) {
            [self _commitAndFinishHTML:inlineHTML url:reqURL baseURL:baseURL navigation:nav pushHistory:pushHistory];
            return;
        }

        NSString *scheme = [reqURL.scheme lowercaseString] ?: @"";

        /* Case 2: Registered custom WKURLSchemeHandler */
        id<WKURLSchemeHandler> customHandler = [self->_configuration urlSchemeHandlerForURLScheme:scheme];
        if (customHandler) {
            WKURLSchemeTaskImpl *task = [[WKURLSchemeTaskImpl alloc] initWithRequest:effectiveReq];
            self->_activeSchemeTask = task;
            __weak WKWebView *weakSelf = self;
            task.onComplete = ^(NSURLResponse *resp, NSData *data, NSError *err) {
                WKDispatchMain(^{
                    WKWebView *strongSelf = weakSelf;
                    if (!strongSelf || nav._cancelled) return;
                    if (strongSelf->_activeSchemeTask == task) strongSelf->_activeSchemeTask = nil;
                    if (err) {
                        [strongSelf _failProvisionalNavigation:nav error:err];
                        return;
                    }
                    NSString *html = [[NSString alloc] initWithData:data ?: [NSData data] encoding:NSUTF8StringEncoding];
                    if (!html) html = [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding] ?: @"";
                    [strongSelf _commitAndFinishHTML:html url:reqURL baseURL:reqURL navigation:nav pushHistory:pushHistory];
                });
            };
            [customHandler webView:self startURLSchemeTask:task];
            return;
        }

        /* Case 3: about:blank */
        if ([scheme isEqualToString:@"about"]) {
            [self _commitAndFinishHTML:@"<html><head></head><body></body></html>"
                                   url:reqURL
                               baseURL:reqURL
                            navigation:nav
                           pushHistory:pushHistory];
            return;
        }

        /* Case 4: data: URL */
        if ([scheme isEqualToString:@"data"]) {
            NSString *abs = reqURL.absoluteString ?: @"";
            NSRange comma = [abs rangeOfString:@","];
            NSString *html = @"";
            if (comma.location != NSNotFound) {
                NSString *meta = [abs substringToIndex:comma.location];
                NSString *payload = [abs substringFromIndex:comma.location + 1];
                if ([meta rangeOfString:@";base64" options:NSCaseInsensitiveSearch].location != NSNotFound) {
                    NSData *decoded = [[NSData alloc] initWithBase64EncodedString:payload options:NSDataBase64DecodingIgnoreUnknownCharacters];
                    html = [[NSString alloc] initWithData:decoded ?: [NSData data] encoding:NSUTF8StringEncoding] ?: @"";
                } else {
                    html = [payload stringByRemovingPercentEncoding] ?: payload;
                }
            }
            [self _commitAndFinishHTML:html url:reqURL baseURL:reqURL navigation:nav pushHistory:pushHistory];
            return;
        }

        /* Case 5: file:// URL */
        if ([scheme isEqualToString:@"file"]) {
            NSError *readErr = nil;
            NSData *data = [NSData dataWithContentsOfURL:reqURL options:0 error:&readErr];
            if (!data) {
                [self _failProvisionalNavigation:nav error:readErr ?: [NSError errorWithDomain:NSCocoaErrorDomain code:260 userInfo:nil]];
                return;
            }
            NSString *html = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
                ?: [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding]
                ?: @"";
            [self _commitAndFinishHTML:html url:reqURL baseURL:[reqURL URLByDeletingLastPathComponent] navigation:nav pushHistory:pushHistory];
            return;
        }

        /* Case 6: http:// or https:// via NSURLSession */
        if ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"]) {
            NSURLSession *session = [NSURLSession sharedSession];
            __weak WKWebView *weakSelf = self;
            __block NSURLSessionDataTask *dataTask = nil;
            dataTask = [session dataTaskWithRequest:effectiveReq
                                                        completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
                WKDispatchMain(^{
                    WKWebView *strongSelf = weakSelf;
                    if (!strongSelf || nav._cancelled) return;
                    if (strongSelf->_activeDataTask == dataTask) strongSelf->_activeDataTask = nil;
                    if (error) {
                        [strongSelf _failProvisionalNavigation:nav error:error];
                        return;
                    }
                    NSString *html = [[NSString alloc] initWithData:data ?: [NSData data] encoding:NSUTF8StringEncoding];
                    if (!html) html = [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding] ?: @"";
                    NSURL *finalURL = response.URL ?: reqURL;

                    id<WKNavigationDelegate> d = strongSelf.navigationDelegate;
                    if (d && response && [d respondsToSelector:@selector(webView:decidePolicyForNavigationResponse:decisionHandler:)]) {
                        WKNavigationResponse *navResp = [[WKNavigationResponse alloc] _initWithResponse:response
                                                                                           forMainFrame:YES
                                                                                        canShowMIMEType:YES];
                        [d webView:strongSelf decidePolicyForNavigationResponse:navResp decisionHandler:^(WKNavigationResponsePolicy rpol) {
                            if (nav._cancelled) return;
                            if (rpol == WKNavigationResponsePolicyCancel) {
                                NSError *ce = [NSError errorWithDomain:WKErrorDomain code:102 userInfo:@{ NSLocalizedDescriptionKey: @"Frame load interrupted" }];
                                [strongSelf _failProvisionalNavigation:nav error:ce];
                                return;
                            }
                            [strongSelf _commitAndFinishHTML:html url:finalURL baseURL:finalURL navigation:nav pushHistory:pushHistory];
                        }];
                    } else {
                        [strongSelf _commitAndFinishHTML:html url:finalURL baseURL:finalURL navigation:nav pushHistory:pushHistory];
                    }
                });
            }];
            self->_activeDataTask = dataTask;
            [dataTask resume];
            return;
        }

        NSError *unsupported = [NSError errorWithDomain:@"NSURLErrorDomain"
                                                   code:-1002
                                               userInfo:@{ NSLocalizedDescriptionKey: @"Unsupported URL scheme" }];
        [self _failProvisionalNavigation:nav error:unsupported];
    };

    WKDispatchMain(^{
        if (nav._cancelled) return;
        id<WKNavigationDelegate> del = self.navigationDelegate;
        if (del && [del respondsToSelector:@selector(webView:decidePolicyForNavigationAction:preferences:decisionHandler:)]) {
            WKWebpagePreferences *prefs = [self->_configuration.defaultWebpagePreferences copy];
            [del webView:self decidePolicyForNavigationAction:action preferences:prefs decisionHandler:^(WKNavigationActionPolicy policy, WKWebpagePreferences *updatedPrefs) {
                (void)updatedPrefs;
                if ([NSThread isMainThread]) {
                    proceedWithPolicy(policy);
                } else {
                    WKDispatchMain(^{ proceedWithPolicy(policy); });
                }
            }];
        } else if (del && [del respondsToSelector:@selector(webView:decidePolicyForNavigationAction:decisionHandler:)]) {
            [del webView:self decidePolicyForNavigationAction:action decisionHandler:^(WKNavigationActionPolicy policy) {
                if ([NSThread isMainThread]) {
                    proceedWithPolicy(policy);
                } else {
                    WKDispatchMain(^{ proceedWithPolicy(policy); });
                }
            }];
        } else {
            proceedWithPolicy(WKNavigationActionPolicyAllow);
        }
    });
}

#pragma mark - Public Load & History Methods

- (WKNavigation *)loadRequest:(NSURLRequest *)request {
    if (!request) return nil;
    [self _cancelActiveLoads];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = request.URL;
    _activeNavigation = nav;
    [self _beginNavigationWithRequest:request
                       navigationType:WKNavigationTypeOther
                           inlineHTML:nil
                              baseURL:request.URL
                          pushHistory:YES
                           navigation:nav];
    return nav;
}

- (WKNavigation *)loadFileURL:(NSURL *)URL allowingReadAccessToURL:(NSURL *)readAccessURL {
    (void)readAccessURL;
    if (!URL) return nil;
    return [self loadRequest:[NSURLRequest requestWithURL:URL]];
}

- (WKNavigation *)loadHTMLString:(NSString *)string baseURL:(NSURL *)baseURL {
    [self _cancelActiveLoads];
    NSURL *effURL = baseURL ?: [NSURL URLWithString:@"about:blank"];
    NSURLRequest *req = [NSURLRequest requestWithURL:effURL];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = effURL;
    _activeNavigation = nav;
    [self _beginNavigationWithRequest:req
                       navigationType:WKNavigationTypeOther
                           inlineHTML:string ?: @""
                              baseURL:effURL
                          pushHistory:YES
                           navigation:nav];
    return nav;
}

- (WKNavigation *)loadData:(NSData *)data
                  MIMEType:(NSString *)MIMEType
     characterEncodingName:(NSString *)characterEncodingName
                   baseURL:(NSURL *)baseURL {
    (void)MIMEType;
    (void)characterEncodingName;
    NSString *html = [[NSString alloc] initWithData:data ?: [NSData data] encoding:NSUTF8StringEncoding];
    if (!html) {
        html = [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding] ?: @"";
    }
    return [self loadHTMLString:html baseURL:baseURL];
}

- (WKNavigation *)goToBackForwardListItem:(WKBackForwardListItem *)item {
    if (!item || ![_backForwardList _goToItem:item]) return nil;
    [self _cancelActiveLoads];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = item.URL;
    _activeNavigation = nav;
    NSURLRequest *req = [NSURLRequest requestWithURL:item.URL ?: [NSURL URLWithString:@"about:blank"]];
    [self _beginNavigationWithRequest:req
                       navigationType:WKNavigationTypeBackForward
                           inlineHTML:item._cachedHTML
                              baseURL:item._cachedBaseURL ?: item.URL
                          pushHistory:NO
                           navigation:nav];
    return nav;
}

- (WKNavigation *)goBack {
    WKBackForwardListItem *item = _backForwardList.backItem;
    if (!item) return nil;
    return [self goToBackForwardListItem:item];
}

- (WKNavigation *)goForward {
    WKBackForwardListItem *item = _backForwardList.forwardItem;
    if (!item) return nil;
    return [self goToBackForwardListItem:item];
}

- (WKNavigation *)reload {
    WKBackForwardListItem *cur = _backForwardList.currentItem;
    if (!cur) return nil;
    [self _cancelActiveLoads];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = cur.URL;
    _activeNavigation = nav;
    NSURLRequest *req = [NSURLRequest requestWithURL:cur.URL ?: [NSURL URLWithString:@"about:blank"]];
    [self _beginNavigationWithRequest:req
                       navigationType:WKNavigationTypeReload
                           inlineHTML:cur._cachedHTML
                              baseURL:cur._cachedBaseURL ?: cur.URL
                          pushHistory:NO
                           navigation:nav];
    return nav;
}

- (WKNavigation *)reloadFromOrigin {
    return [self reload];
}

#pragma mark - JavaScript Evaluation

- (void)evaluateJavaScript:(NSString *)javaScriptString
         completionHandler:(void (^)(id _Nullable, NSError * _Nullable))completionHandler {
    [self evaluateJavaScript:javaScriptString
                     inFrame:nil
              inContentWorld:[WKContentWorld pageWorld]
           completionHandler:completionHandler];
}

- (void)evaluateJavaScript:(NSString *)javaScriptString
                   inFrame:(WKFrameInfo *)frame
            inContentWorld:(WKContentWorld *)contentWorld
         completionHandler:(void (^)(id _Nullable, NSError * _Nullable))completionHandler {
    (void)frame;
    (void)contentWorld;
    WKDispatchMain(^{
        NSError *err = nil;
        id result = [self->_jsPage evaluateScript:javaScriptString error:&err];
        if (!err && self->_document) {
            if (![self->_title isEqualToString:self->_document.title ?: @""]) {
                self->_title = [self->_document.title copy] ?: @"";
                [self->_backForwardList _updateCurrentTitle:self->_title];
            }
            if (self->_document.layoutDirty) {
                [self setNeedsDisplay:YES];
            }
        }
        if (completionHandler) {
            completionHandler(result, err);
        }
    });
}

#pragma mark - Drawing & Snapshots

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (!ctx) return;
    CGSize vp = self.bounds.size;
    if (vp.width <= 0 || vp.height <= 0) return;

    CGContextSaveGState(ctx);
    /* Since isFlipped == YES, flip back to standard CG bottom-up coordinates for WKLiteHTMLDocument */
    CGContextTranslateCTM(ctx, 0.0, vp.height);
    CGContextScaleCTM(ctx, 1.0, -1.0);
    [_document renderInContext:ctx viewportSize:vp clipRect:dirtyRect];
    CGContextRestoreGState(ctx);
}

- (void)takeSnapshotWithConfiguration:(WKSnapshotConfiguration *)snapshotConfiguration
                    completionHandler:(void (^)(NSImage * _Nullable, NSError * _Nullable))completionHandler {
    WKDispatchMain(^{
        CGSize vp = self.bounds.size;
        if (vp.width <= 0 || vp.height <= 0) {
            vp = CGSizeMake(320.0, 240.0);
        }

        CGRect snapRect = CGRectMake(0, 0, vp.width, vp.height);
        if (snapshotConfiguration && !CGRectIsNull(snapshotConfiguration.rect) && !CGRectIsEmpty(snapshotConfiguration.rect)) {
            snapRect = snapshotConfiguration.rect;
        }

        CGFloat outW = snapRect.size.width;
        CGFloat outH = snapRect.size.height;
        if (snapshotConfiguration.snapshotWidth && [snapshotConfiguration.snapshotWidth doubleValue] > 0.0) {
            CGFloat targetW = (CGFloat)[snapshotConfiguration.snapshotWidth doubleValue];
            CGFloat scale = targetW / fmax(1.0, outW);
            outW = targetW;
            outH = fmax(1.0, round(outH * scale));
        }

        size_t pxW = (size_t)fmax(1.0, ceil(outW));
        size_t pxH = (size_t)fmax(1.0, ceil(outH));

        /* Recompute upstream litehtml layout for viewport */
        self->_document.layoutDirty = YES;
        [self->_document layoutForViewportSize:vp];

        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGBitmapInfo info = (CGBitmapInfo)kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big;
        CGContextRef bmp = CGBitmapContextCreate(NULL, pxW, pxH, 8, pxW * 4, cs, info);
        CGColorSpaceRelease(cs);

        if (!bmp) {
            if (completionHandler) {
                NSError *err = [NSError errorWithDomain:WKErrorDomain
                                                   code:WKErrorUnknown
                                               userInfo:@{ NSLocalizedDescriptionKey: @"Failed to allocate snapshot bitmap context" }];
                completionHandler(nil, err);
            }
            return;
        }

        CGFloat sx = (CGFloat)pxW / fmax(1.0, snapRect.size.width);
        CGFloat sy = (CGFloat)pxH / fmax(1.0, snapRect.size.height);
        CGContextScaleCTM(bmp, sx, sy);
        if (snapRect.origin.x != 0 || snapRect.origin.y != 0) {
            CGContextTranslateCTM(bmp, -snapRect.origin.x, -(vp.height - snapRect.origin.y - snapRect.size.height));
        }

        [self->_document renderInContext:bmp viewportSize:vp clipRect:snapRect];

        CGImageRef cgImg = CGBitmapContextCreateImage(bmp);
        CGContextRelease(bmp);

        if (!cgImg) {
            if (completionHandler) {
                NSError *err = [NSError errorWithDomain:WKErrorDomain
                                                   code:WKErrorUnknown
                                               userInfo:@{ NSLocalizedDescriptionKey: @"Failed to create snapshot CGImage" }];
                completionHandler(nil, err);
            }
            return;
        }

        NSImage *image = [[NSImage alloc] initWithCGImage:cgImg size:NSMakeSize((CGFloat)pxW, (CGFloat)pxH)];
        CGImageRelease(cgImg);

        if (completionHandler) {
            completionHandler(image, nil);
        }
    });
}

@end
