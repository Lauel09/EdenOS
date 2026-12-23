/* SPDX-License-Identifier: MPL-2.0 */
#import "WKInternal.h"
#import "WKWPEBridge.h"

@implementation WKWebView {
    WKWebViewConfiguration *_configuration;
    WKBackForwardList *_backForwardList;
    WKWPEBridge *_bridge;
    WKNavigation *_activeNavigation;
    NSString *_title;
    NSURL *_URL;
    BOOL _loading;
    double _estimatedProgress;
    BOOL _hasOnlySecureContent;
}

#pragma mark - Initialization

- (void)_initWPEBridgeWithFrame:(CGRect)frame {
    CGSize sz = frame.size;
    if (sz.width <= 0.0 || sz.height <= 0.0) {
        sz = CGSizeMake(320.0, 240.0);
    }
    CGFloat scale = (self.window && self.window.backingScaleFactor > 0.0) ? self.window.backingScaleFactor : 2.0;
    _bridge = [[WKWPEBridge alloc] initWithWebView:self configuration:_configuration initialSize:sz scale:scale];
}

- (instancetype)initWithFrame:(CGRect)frame configuration:(WKWebViewConfiguration *)configuration {
    self = [super initWithFrame:frame];
    if (self) {
        _configuration = configuration ? [configuration copy] : [[WKWebViewConfiguration alloc] init];
        _backForwardList = [[WKBackForwardList alloc] init];
        _title = @"";
        _URL = nil;
        _loading = NO;
        _estimatedProgress = 0.0;
        _hasOnlySecureContent = NO;
        _pageZoom = 1.0;
        _magnification = 1.0;
        _allowsLinkPreview = YES;
        [self _initWPEBridgeWithFrame:frame];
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
        _title = @"";
        _pageZoom = 1.0;
        _magnification = 1.0;
        _allowsLinkPreview = YES;
        [self _initWPEBridgeWithFrame:self.bounds];
    }
    return self;
}

- (void)dealloc {
    [_bridge invalidate];
    _bridge = nil;
}

#pragma mark - Properties

- (WKWebViewConfiguration *)configuration {
    return [_configuration copy];
}

- (WKBackForwardList *)backForwardList {
    [_bridge syncBackForwardList:_backForwardList];
    return _backForwardList;
}

- (NSString *)title {
    return _title;
}

- (NSURL *)URL {
    return _URL;
}

- (BOOL)isLoading {
    return _loading;
}

- (double)estimatedProgress {
    return _estimatedProgress;
}

- (BOOL)hasOnlySecureContent {
    return _hasOnlySecureContent;
}

- (BOOL)canGoBack {
    return [_bridge canGoBack];
}

- (BOOL)canGoForward {
    return [_bridge canGoForward];
}

- (void)setCustomUserAgent:(NSString *)customUserAgent {
    _customUserAgent = [customUserAgent copy];
    [_bridge setCustomUserAgent:_customUserAgent];
}

- (void)setPageZoom:(CGFloat)pageZoom {
    _pageZoom = pageZoom;
    [_bridge setPageZoom:pageZoom];
}

- (void)setMagnification:(CGFloat)magnification {
    _magnification = magnification;
    [_bridge setMagnification:magnification];
}

+ (BOOL)handlesURLScheme:(NSString *)urlScheme {
    if (!urlScheme.length) {
        return NO;
    }
    NSString *s = [urlScheme lowercaseString];
    return [s isEqualToString:@"http"] || [s isEqualToString:@"https"] || [s isEqualToString:@"file"] ||
           [s isEqualToString:@"data"] || [s isEqualToString:@"about"];
}

#pragma mark - View Sizing, Backing Scale & Responder

- (void)_syncViewportSize {
    CGFloat scale = (self.window && self.window.backingScaleFactor > 0.0) ? self.window.backingScaleFactor : 2.0;
    [_bridge resizeToSize:self.bounds.size scale:scale];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    CGFloat scale = (self.window && self.window.backingScaleFactor > 0.0) ? self.window.backingScaleFactor : 2.0;
    [_bridge resizeToSize:newSize scale:scale];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (self.window) {
        [self _syncViewportSize];
    }
}

- (void)viewDidChangeBackingProperties {
    [self _syncViewportSize];
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)becomeFirstResponder {
    [_bridge setFocused:YES];
    return YES;
}

- (BOOL)resignFirstResponder {
    [_bridge setFocused:NO];
    return YES;
}

#pragma mark - AppKit Input & Clipboard Forwarding

- (CGPoint)_wpePointFromEvent:(NSEvent *)event {
    NSPoint winPt = event.locationInWindow;
    if (self.window) {
        NSPoint local = [self convertPoint:winPt fromView:nil];
        return CGPointMake(local.x, local.y);
    }
    /* Headless fallback: convert AppKit bottom-left coordinates to WPE top-left coordinates. */
    CGFloat h = self.bounds.size.height;
    return CGPointMake(winPt.x, h - winPt.y);
}

- (void)mouseDown:(NSEvent *)event {
    if (self.window) {
        [self.window makeFirstResponder:self];
    }
    [_bridge sendPointerButton:0
                       pressed:YES
                       atPoint:[self _wpePointFromEvent:event]
                    clickCount:event.clickCount
                     modifiers:event.modifierFlags
                     timestamp:event.timestamp];
}

- (void)mouseUp:(NSEvent *)event {
    [_bridge sendPointerButton:0
                       pressed:NO
                       atPoint:[self _wpePointFromEvent:event]
                    clickCount:event.clickCount
                     modifiers:event.modifierFlags
                     timestamp:event.timestamp];
}

- (void)rightMouseDown:(NSEvent *)event {
    [_bridge sendPointerButton:1
                       pressed:YES
                       atPoint:[self _wpePointFromEvent:event]
                    clickCount:event.clickCount
                     modifiers:event.modifierFlags
                     timestamp:event.timestamp];
}

- (void)rightMouseUp:(NSEvent *)event {
    [_bridge sendPointerButton:1
                       pressed:NO
                       atPoint:[self _wpePointFromEvent:event]
                    clickCount:event.clickCount
                     modifiers:event.modifierFlags
                     timestamp:event.timestamp];
}

- (void)mouseMoved:(NSEvent *)event {
    [_bridge sendPointerMoveToPoint:[self _wpePointFromEvent:event]
                             deltaX:event.deltaX
                             deltaY:event.deltaY
                          modifiers:event.modifierFlags
                          timestamp:event.timestamp];
}

- (void)mouseDragged:(NSEvent *)event {
    [_bridge sendPointerMoveToPoint:[self _wpePointFromEvent:event]
                             deltaX:event.deltaX
                             deltaY:event.deltaY
                          modifiers:event.modifierFlags
                          timestamp:event.timestamp];
}

- (void)scrollWheel:(NSEvent *)event {
    BOOL precise = event.hasPreciseScrollingDeltas;
    CGFloat dx = precise ? event.scrollingDeltaX : event.deltaX;
    CGFloat dy = precise ? event.scrollingDeltaY : event.deltaY;
    if (!precise && dx == 0.0 && dy == 0.0) {
        dx = event.scrollingDeltaX;
        dy = event.scrollingDeltaY;
    }
    [_bridge sendScrollDeltaX:dx
                       deltaY:dy
                      precise:precise
                      atPoint:[self _wpePointFromEvent:event]
                    modifiers:event.modifierFlags
                    timestamp:event.timestamp];
}

- (void)_syncSelectionToPasteboardAndCut:(BOOL)cut {
    [_bridge evaluateJavaScript:@"window.getSelection ? window.getSelection().toString() : ''"
                      worldName:nil
              completionHandler:^(id result, NSError *error) {
                  (void)error;
                  if ([result isKindOfClass:[NSString class]] && [(NSString *)result length] > 0) {
                      NSPasteboard *pb = [NSPasteboard generalPasteboard];
                      [pb clearContents];
                      [pb setString:(NSString *)result forType:NSPasteboardTypeString];
                  }
                  [self->_bridge executeEditingCommand:cut ? @"Cut" : @"Copy"];
              }];
}

- (void)copy:(id)sender {
    (void)sender;
    [self _syncSelectionToPasteboardAndCut:NO];
}

- (void)cut:(id)sender {
    (void)sender;
    [self _syncSelectionToPasteboardAndCut:YES];
}

- (void)paste:(id)sender {
    (void)sender;
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    NSString *text = [pb stringForType:NSPasteboardTypeString];
    if (text.length > 0) {
        [_bridge insertText:text];
    } else {
        [_bridge executeEditingCommand:@"Paste"];
    }
}

- (void)selectAll:(id)sender {
    (void)sender;
    [_bridge executeEditingCommand:@"SelectAll"];
}

- (void)keyDown:(NSEvent *)event {
    NSEventModifierFlags flags = event.modifierFlags;
    if (flags & NSCommandKeyMask) {
        NSString *key = [event.charactersIgnoringModifiers lowercaseString];
        if ([key isEqualToString:@"c"]) {
            [self copy:nil];
            return;
        }
        if ([key isEqualToString:@"x"]) {
            [self cut:nil];
            return;
        }
        if ([key isEqualToString:@"v"]) {
            [self paste:nil];
            return;
        }
        if ([key isEqualToString:@"a"]) {
            [self selectAll:nil];
            return;
        }
    }
    [_bridge sendKeyDown:YES
              characters:event.characters
         unmodifiedChars:event.charactersIgnoringModifiers
                 keyCode:event.keyCode
               modifiers:flags
               timestamp:event.timestamp];
}

- (void)keyUp:(NSEvent *)event {
    [_bridge sendKeyDown:NO
              characters:event.characters
         unmodifiedChars:event.charactersIgnoringModifiers
                 keyCode:event.keyCode
               modifiers:event.modifierFlags
               timestamp:event.timestamp];
}

- (void)flagsChanged:(NSEvent *)event {
    [_bridge sendFlagsChanged:event.modifierFlags keyCode:event.keyCode timestamp:event.timestamp];
}

#pragma mark - WPE Bridge Callbacks (KVO + WKNavigationDelegate)

- (void)_wpeSyncTitle:(NSString *)title
                  URL:(nullable NSURL *)url
              loading:(BOOL)loading
    estimatedProgress:(double)progress {
    NSString *newTitle = title ?: @"";
    if (![_title isEqualToString:newTitle]) {
        [self willChangeValueForKey:@"title"];
        _title = [newTitle copy];
        [self didChangeValueForKey:@"title"];
        [_backForwardList _updateCurrentTitle:_title];
    }

    if (url != _URL && ![_URL isEqual:url]) {
        [self willChangeValueForKey:@"URL"];
        _URL = [url copy];
        [self didChangeValueForKey:@"URL"];
        BOOL secure = [[_URL.scheme lowercaseString] isEqualToString:@"https"];
        if (_hasOnlySecureContent != secure) {
            [self willChangeValueForKey:@"hasOnlySecureContent"];
            _hasOnlySecureContent = secure;
            [self didChangeValueForKey:@"hasOnlySecureContent"];
        }
    }

    if (_loading != loading) {
        [self willChangeValueForKey:@"loading"];
        _loading = loading;
        [self didChangeValueForKey:@"loading"];
    }

    if (fabs(_estimatedProgress - progress) > 1e-4) {
        [self willChangeValueForKey:@"estimatedProgress"];
        _estimatedProgress = progress;
        [self didChangeValueForKey:@"estimatedProgress"];
    }
}

- (void)_wpeSyncBackForwardList {
    [_bridge syncBackForwardList:_backForwardList];
}

- (WKNavigation *)_ensureActiveNavigation {
    if (!_activeNavigation) {
        _activeNavigation = [[WKNavigation alloc] init];
        _activeNavigation._targetURL = _URL;
    }
    return _activeNavigation;
}

- (void)_wpeDidStartProvisionalNavigation {
    WKNavigation *nav = [self _ensureActiveNavigation];
    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didStartProvisionalNavigation:)]) {
        [del webView:self didStartProvisionalNavigation:nav];
    }
}

- (void)_wpeDidReceiveServerRedirect {
    WKNavigation *nav = [self _ensureActiveNavigation];
    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didReceiveServerRedirectForProvisionalNavigation:)]) {
        [del webView:self didReceiveServerRedirectForProvisionalNavigation:nav];
    }
}

- (void)_wpeDidCommitNavigation {
    WKNavigation *nav = [self _ensureActiveNavigation];
    [_bridge syncBackForwardList:_backForwardList];
    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didCommitNavigation:)]) {
        [del webView:self didCommitNavigation:nav];
    }
}

- (void)_wpeDidFinishNavigation {
    WKNavigation *nav = [self _ensureActiveNavigation];
    [_bridge syncBackForwardList:_backForwardList];
    [_backForwardList _updateCurrentTitle:_title];
    _activeNavigation = nil;
    [self setNeedsDisplay:YES];

    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (del && [del respondsToSelector:@selector(webView:didFinishNavigation:)]) {
        [del webView:self didFinishNavigation:nav];
    }
}

- (void)_wpeDidFailNavigation:(NSError *)error provisional:(BOOL)provisional {
    WKNavigation *nav = [self _ensureActiveNavigation];
    _activeNavigation = nil;
    id<WKNavigationDelegate> del = self.navigationDelegate;
    if (provisional) {
        if (del && [del respondsToSelector:@selector(webView:didFailProvisionalNavigation:withError:)]) {
            [del webView:self didFailProvisionalNavigation:nav withError:error];
        }
    } else {
        if (del && [del respondsToSelector:@selector(webView:didFailNavigation:withError:)]) {
            [del webView:self didFailNavigation:nav withError:error];
        }
    }
}

- (uint64_t)_wpeFrameCount {
    return [_bridge frameCount];
}

- (nullable IOSurfaceRef)_wpeCopyLatestIOSurface {
    return [_bridge copyLatestIOSurface];
}

- (nullable WKWPEBridge *)_wpeBridge {
    return _bridge;
}

#pragma mark - Public Load & History Methods

- (void)stopLoading {
    if (_activeNavigation) {
        _activeNavigation._cancelled = YES;
        _activeNavigation = nil;
    }
    [_bridge stopLoading];
    if (_loading) {
        [self willChangeValueForKey:@"loading"];
        _loading = NO;
        [self didChangeValueForKey:@"loading"];
    }
}

- (WKNavigation *)loadRequest:(NSURLRequest *)request {
    if (!request || !request.URL) {
        return nil;
    }
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = request.URL;
    _activeNavigation = nav;
    [_bridge loadRequest:request];
    return nav;
}

- (WKNavigation *)loadFileURL:(NSURL *)URL allowingReadAccessToURL:(NSURL *)readAccessURL {
    (void)readAccessURL;
    if (!URL) {
        return nil;
    }
    return [self loadRequest:[NSURLRequest requestWithURL:URL]];
}

- (WKNavigation *)loadHTMLString:(NSString *)string baseURL:(NSURL *)baseURL {
    NSURL *effURL = baseURL ?: [NSURL URLWithString:@"about:blank"];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = effURL;
    _activeNavigation = nav;
    [_bridge loadHTMLString:string ?: @"" baseURL:baseURL];
    return nav;
}

- (WKNavigation *)loadData:(NSData *)data
                  MIMEType:(NSString *)MIMEType
     characterEncodingName:(NSString *)characterEncodingName
                   baseURL:(NSURL *)baseURL {
    NSURL *effURL = baseURL ?: [NSURL URLWithString:@"about:blank"];
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = effURL;
    _activeNavigation = nav;
    [_bridge loadData:data ?: [NSData data]
                     MIMEType:MIMEType
        characterEncodingName:characterEncodingName
                      baseURL:baseURL];
    return nav;
}

- (WKNavigation *)goToBackForwardListItem:(WKBackForwardListItem *)item {
    if (!item || !item.URL) {
        return nil;
    }
    NSInteger offset = [_backForwardList _offsetForItem:item];
    if (offset != NSNotFound && [_bridge goToBackForwardListOffset:offset]) {
        WKNavigation *nav = [[WKNavigation alloc] init];
        nav._targetURL = item.URL;
        _activeNavigation = nav;
        return nav;
    }
    [_backForwardList _goToItem:item];
    return [self loadRequest:[NSURLRequest requestWithURL:item.URL]];
}

- (WKNavigation *)goBack {
    if (![_bridge canGoBack]) {
        return nil;
    }
    WKNavigation *nav = [[WKNavigation alloc] init];
    _activeNavigation = nav;
    [_bridge goBack];
    return nav;
}

- (WKNavigation *)goForward {
    if (![_bridge canGoForward]) {
        return nil;
    }
    WKNavigation *nav = [[WKNavigation alloc] init];
    _activeNavigation = nav;
    [_bridge goForward];
    return nav;
}

- (WKNavigation *)reload {
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = _URL;
    _activeNavigation = nav;
    [_bridge reloadFromOrigin:NO];
    return nav;
}

- (WKNavigation *)reloadFromOrigin {
    WKNavigation *nav = [[WKNavigation alloc] init];
    nav._targetURL = _URL;
    _activeNavigation = nav;
    [_bridge reloadFromOrigin:YES];
    return nav;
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
    NSString *worldName = contentWorld ? contentWorld.name : nil;
    [_bridge evaluateJavaScript:javaScriptString ?: @"" worldName:worldName completionHandler:completionHandler];
}

- (void)callAsyncJavaScript:(NSString *)functionBody
                  arguments:(nullable NSDictionary *)arguments
                    inFrame:(nullable WKFrameInfo *)frame
             inContentWorld:(WKContentWorld *)contentWorld
          completionHandler:(void (^ _Nullable)(id _Nullable result, NSError * _Nullable error))completionHandler {
    NSString *body = functionBody ?: @"";
    NSString *wrapped = nil;
    if (arguments.count > 0) {
        NSArray *keys = [[arguments allKeys] sortedArrayUsingSelector:@selector(compare:)];
        NSMutableArray *values = [NSMutableArray arrayWithCapacity:keys.count];
        for (NSString *key in keys) {
            id val = arguments[key];
            [values addObject:val ?: [NSNull null]];
        }
        NSError *jsonErr = nil;
        NSData *jsonData = [NSJSONSerialization dataWithJSONObject:values options:0 error:&jsonErr];
        if (!jsonData || jsonErr) {
            if (completionHandler) {
                NSError *err = jsonErr ?: [NSError errorWithDomain:WKErrorDomain
                                                              code:WKErrorJavaScriptExceptionOccurred
                                                          userInfo:@{ NSLocalizedDescriptionKey : @"Failed to serialize JavaScript arguments" }];
                WKDispatchMain(^{
                    completionHandler(nil, err);
                });
            }
            return;
        }
        NSString *valsJSON = [[NSString alloc] initWithData:jsonData encoding:NSUTF8StringEncoding] ?: @"[]";
        wrapped = [NSString stringWithFormat:@"(function(%@){\n%@\n}).apply(undefined,%@);",
                                             [keys componentsJoinedByString:@","],
                                             body,
                                             valsJSON];
    } else {
        wrapped = [NSString stringWithFormat:@"(function(){\n%@\n})();", body];
    }
    [self evaluateJavaScript:wrapped
                     inFrame:frame
              inContentWorld:contentWorld ?: [WKContentWorld pageWorld]
           completionHandler:completionHandler];
}

- (void)findString:(NSString *)string
    withConfiguration:(nullable WKFindConfiguration *)configuration
    completionHandler:(void (^)(WKFindResult *result))completionHandler {
    if (!completionHandler) {
        return;
    }
    BOOL backwards = configuration ? configuration.backwards : NO;
    BOOL caseSensitive = configuration ? configuration.caseSensitive : NO;
    BOOL wraps = configuration ? configuration.wraps : YES;
    [_bridge findString:string ?: @""
              backwards:backwards
          caseSensitive:caseSensitive
                  wraps:wraps
      completionHandler:^(BOOL matchFound, NSUInteger matchCount) {
          WKFindResult *res = [[WKFindResult alloc] _initWithMatchFound:matchFound matchCount:matchCount];
          completionHandler(res);
      }];
}

- (void)createPDFWithConfiguration:(nullable WKPDFConfiguration *)pdfConfiguration
                 completionHandler:(void (^)(NSData * _Nullable pdfDocumentData,
                                             NSError * _Nullable error))completionHandler {
    if (!completionHandler) {
        return;
    }
    WKDispatchMain(^{
        CGSize vp = self.bounds.size;
        if (vp.width <= 0.0 || vp.height <= 0.0) {
            vp = CGSizeMake(612.0, 792.0);
        }

        CGRect pdfRect = CGRectMake(0.0, 0.0, vp.width, vp.height);
        if (pdfConfiguration && !CGRectIsNull(pdfConfiguration.rect) && !CGRectIsEmpty(pdfConfiguration.rect)) {
            pdfRect = pdfConfiguration.rect;
        }

        size_t pxW = (size_t)fmax(1.0, ceil(pdfRect.size.width));
        size_t pxH = (size_t)fmax(1.0, ceil(pdfRect.size.height));
        CGImageRef cgImg = [self->_bridge createSnapshotCGImageForRect:pdfRect outputWidth:pxW outputHeight:pxH];

        CFMutableDataRef pdfData = CFDataCreateMutable(kCFAllocatorDefault, 0);
        CGDataConsumerRef consumer = pdfData ? CGDataConsumerCreateWithCFData(pdfData) : NULL;
        CGRect mediaBox = CGRectMake(0.0, 0.0, pdfRect.size.width, pdfRect.size.height);
        CGContextRef pdfCtx = consumer ? CGPDFContextCreate(consumer, &mediaBox, NULL) : NULL;

        if (!pdfCtx) {
            if (cgImg) {
                CGImageRelease(cgImg);
            }
            if (consumer) {
                CGDataConsumerRelease(consumer);
            }
            if (pdfData) {
                CFRelease(pdfData);
            }
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorUnknown
                                           userInfo:@{ NSLocalizedDescriptionKey : @"Failed to create PDF context" }];
            completionHandler(nil, err);
            return;
        }

        CGPDFContextBeginPage(pdfCtx, NULL);
        CGContextSetRGBFillColor(pdfCtx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(pdfCtx, mediaBox);
        if (cgImg) {
            CGContextDrawImage(pdfCtx, mediaBox, cgImg);
            CGImageRelease(cgImg);
        }
        CGPDFContextEndPage(pdfCtx);
        CGPDFContextClose(pdfCtx);
        CGContextRelease(pdfCtx);
        CGDataConsumerRelease(consumer);

        NSData *resultData = [(__bridge NSData *)pdfData copy];
        CFRelease(pdfData);
        completionHandler(resultData, nil);
    });
}

#pragma mark - Drawing & Snapshots

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (!ctx) {
        return;
    }
    CGSize vp = self.bounds.size;
    if (vp.width <= 0.0 || vp.height <= 0.0) {
        return;
    }

    CGImageRef frameImg = [_bridge createCurrentFrameCGImage];
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0.0, vp.height);
    CGContextScaleCTM(ctx, 1.0, -1.0);
    if (frameImg) {
        CGContextDrawImage(ctx, CGRectMake(0.0, 0.0, vp.width, vp.height), frameImg);
        CGImageRelease(frameImg);
    } else {
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0.0, 0.0, vp.width, vp.height));
    }
    CGContextRestoreGState(ctx);
}

- (void)takeSnapshotWithConfiguration:(WKSnapshotConfiguration *)snapshotConfiguration
                    completionHandler:(void (^)(NSImage * _Nullable, NSError * _Nullable))completionHandler {
    WKDispatchMain(^{
        CGSize vp = self.bounds.size;
        if (vp.width <= 0.0 || vp.height <= 0.0) {
            vp = CGSizeMake(320.0, 240.0);
        }

        CGRect snapRect = CGRectMake(0.0, 0.0, vp.width, vp.height);
        if (snapshotConfiguration && !CGRectIsNull(snapshotConfiguration.rect) &&
            !CGRectIsEmpty(snapshotConfiguration.rect)) {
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

        CGImageRef cgImg = [self->_bridge createSnapshotCGImageForRect:snapRect outputWidth:pxW outputHeight:pxH];
        if (!cgImg) {
            if (completionHandler) {
                NSError *err = [NSError errorWithDomain:WKErrorDomain
                                                   code:WKErrorUnknown
                                               userInfo:@{ NSLocalizedDescriptionKey : @"Failed to capture snapshot" }];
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
