/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-WEB-3a WKWebView WPE WebKit 2.54.5 bridge verification probe:
 *  1. Loads HTML5 + CSS Grid/Flexbox via loadHTMLString:baseURL: and verifies
 *     WKNavigationDelegate lifecycle (start -> commit -> finish) + title/URL/loading.
 *  2. Verifies evaluateJavaScript:completionHandler: returns computed CSS Grid/Flexbox
 *     geometry + live DOM mutation + JSCValue -> ObjC type conversions.
 *  3. Verifies WKUserScript injection + WKScriptMessageHandler receives
 *     window.webkit.messageHandlers.eden.postMessage(...) payload.
 *  4. Verifies WKURLSchemeHandler serves a custom eden-app:// resource.
 *  5. Verifies WPEBufferIOSurface commits a non-blank BGRA8 frame
 *     (frame_count >= 1, non-zero pixel variance) + takeSnapshotWithConfiguration:.
 */

#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSImage.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import <WebKit/WebKit.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

@interface WKWebView (WKWPEProbeInspection)
- (uint64_t)_wpeFrameCount;
- (nullable IOSurfaceRef)_wpeCopyLatestIOSurface CF_RETURNS_RETAINED;
@end

static int gFails = 0;

static void report_check(const char *name, BOOL pass, NSString *detail) {
    printf("CHECK %s: %s (%s)\n", name, pass ? "PASS" : "FAIL", [detail UTF8String] ?: "");
    fflush(stdout);
    if (!pass) {
        gFails++;
    }
}

static BOOL pump_until(BOOL (^cond)(void), NSTimeInterval timeoutSec) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeoutSec];
    while (!cond()) {
        if ([deadline timeIntervalSinceNow] <= 0.0) {
            return NO;
        }
        @autoreleasepool {
            [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode
                                  beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
        }
    }
    return YES;
}

static id eval_js_sync(WKWebView *wv, NSString *script, NSError **outErr) {
    __block BOOL done = NO;
    __block id result = nil;
    __block NSError *err = nil;
    [wv evaluateJavaScript:script
         completionHandler:^(id val, NSError *e) {
             result = val;
             err = e;
             done = YES;
         }];
    pump_until(
        ^BOOL {
            return done;
        },
        15.0);
    if (outErr) {
        *outErr = err;
    }
    return result;
}

#pragma mark - Delegates & Handlers

@interface P8NavDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, strong) NSMutableArray *events;
@property (nonatomic, assign) BOOL finished;
@property (nonatomic, assign) BOOL failed;
@end

@implementation P8NavDelegate

- (instancetype)init {
    self = [super init];
    if (self) {
        _events = [NSMutableArray array];
    }
    return self;
}

- (void)reset {
    [_events removeAllObjects];
    _finished = NO;
    _failed = NO;
}

- (void)webView:(WKWebView *)webView
    decidePolicyForNavigationAction:(WKNavigationAction *)navigationAction
                    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    (void)webView;
    (void)navigationAction;
    [_events addObject:@"allow"];
    decisionHandler(WKNavigationActionPolicyAllow);
}

- (void)webView:(WKWebView *)webView didStartProvisionalNavigation:(WKNavigation *)navigation {
    (void)webView;
    (void)navigation;
    [_events addObject:@"start"];
}

- (void)webView:(WKWebView *)webView didCommitNavigation:(WKNavigation *)navigation {
    (void)webView;
    (void)navigation;
    [_events addObject:@"commit"];
}

- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation {
    (void)webView;
    (void)navigation;
    [_events addObject:@"finish"];
    _finished = YES;
}

- (void)webView:(WKWebView *)webView
    didFailProvisionalNavigation:(WKNavigation *)navigation
                       withError:(NSError *)error {
    (void)webView;
    (void)navigation;
    (void)error;
    [_events addObject:@"failProv"];
    _failed = YES;
}

- (void)webView:(WKWebView *)webView
    didFailNavigation:(WKNavigation *)navigation
            withError:(NSError *)error {
    (void)webView;
    (void)navigation;
    (void)error;
    [_events addObject:@"failNav"];
    _failed = YES;
}

@end

@interface P8MessageHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, copy) NSString *lastName;
@property (nonatomic, strong) id lastBody;
@property (nonatomic, assign) NSInteger count;
@end

@implementation P8MessageHandler

- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;
    _lastName = [message.name copy];
    _lastBody = message.body;
    _count++;
}

@end

@interface P8SchemeHandler : NSObject <WKURLSchemeHandler>
@property (nonatomic, assign) NSInteger handledCount;
@end

@implementation P8SchemeHandler

- (void)webView:(WKWebView *)webView startURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
    (void)webView;
    _handledCount++;
    NSURL *url = urlSchemeTask.request.URL;
    NSString *html =
        @"<!DOCTYPE html><html><head><meta charset='utf-8'><title>EdenSchemeOK</title></head>"
        @"<body><div id='scheme-el'>eden-app-served</div>"
        @"<script>window.__schemeAnswer = 6 * 7;</script></body></html>";
    NSData *data = [html dataUsingEncoding:NSUTF8StringEncoding];
    NSURLResponse *resp = [[NSURLResponse alloc] initWithURL:url
                                                    MIMEType:@"text/html"
                                       expectedContentLength:(NSInteger)data.length
                                            textEncodingName:@"utf-8"];
    [urlSchemeTask didReceiveResponse:resp];
    [urlSchemeTask didReceiveData:data];
    [urlSchemeTask didFinish];
}

- (void)webView:(WKWebView *)webView stopURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
    (void)webView;
    (void)urlSchemeTask;
}

@end

#pragma mark - Main

int main(void) {
    @autoreleasepool {
        /* Configure WKWebView with UserScript, ScriptMessageHandler, and URLSchemeHandler */
        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];

        WKUserContentController *ucc = [[WKUserContentController alloc] init];
        P8MessageHandler *msgHandler = [[P8MessageHandler alloc] init];
        [ucc addScriptMessageHandler:msgHandler name:@"eden"];

        WKUserScript *usStart =
            [[WKUserScript alloc] initWithSource:@"window.__edenInjected = 'start-ok';"
                                   injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                forMainFrameOnly:YES];
        [ucc addUserScript:usStart];
        cfg.userContentController = ucc;

        P8SchemeHandler *schemeHandler = [[P8SchemeHandler alloc] init];
        [cfg setURLSchemeHandler:schemeHandler forURLScheme:@"eden-app"];

        WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 240)
                                           configuration:cfg];
        P8NavDelegate *nav = [[P8NavDelegate alloc] init];
        wv.navigationDelegate = nav;

        /* ----------------------------------------------------------------
         * Check 1: HTML5 + CSS Grid/Flexbox load & WKNavigationDelegate lifecycle
         * ---------------------------------------------------------------- */
        NSString *html =
            @"<!DOCTYPE html><html><head><meta charset='utf-8'><title>EdenWKGrid</title>"
            @"<style>"
            @"html,body{margin:0;padding:0;width:320px;height:240px;background:#102030;overflow:"
            @"hidden;}"
            @".grid{display:grid;grid-template-columns:1fr "
            @"1fr;gap:8px;padding:12px;box-sizing:border-box;}"
            @".flex{display:flex;align-items:center;justify-content:center;height:80px;"
            @"background:#e63946;color:#ffffff;font:bold 16px sans-serif;border-radius:6px;}"
            @".card2{background:#2a9d8f;height:80px;border-radius:6px;}"
            @"#mut{margin:12px;padding:8px;background:#f4a261;color:#111111;}"
            @"</style></head><body>"
            @"<div class='grid'>"
            @"  <div class='flex' id='fx'>EDEN</div>"
            @"  <div class='card2' id='c2'></div>"
            @"</div>"
            @"<div id='mut'>before</div>"
            @"<script>"
            @"window.webkit.messageHandlers.eden.postMessage({op:'hello',num:42,tags:['grid','flex'"
            @"]});"
            @"</script></body></html>";

        NSURL *baseURL = [NSURL URLWithString:@"http://eden.local/grid.html"];
        [wv loadHTMLString:html baseURL:baseURL];
        BOOL loadOK = pump_until(
            ^BOOL {
                return nav.finished || nav.failed;
            },
            30.0);

        NSUInteger idxStart = [nav.events indexOfObject:@"start"];
        NSUInteger idxCommit = [nav.events indexOfObject:@"commit"];
        NSUInteger idxFinish = [nav.events indexOfObject:@"finish"];
        BOOL orderOK = (idxStart != NSNotFound && idxCommit != NSNotFound &&
                        idxFinish != NSNotFound && idxStart < idxCommit && idxCommit < idxFinish);
        BOOL metaOK = ([wv.title isEqualToString:@"EdenWKGrid"] && !wv.isLoading);
        report_check("wk_load_and_delegate", (loadOK && !nav.failed && orderOK && metaOK),
                     [NSString stringWithFormat:@"title=%@ seq=%@", wv.title ?: @"",
                                                [nav.events componentsJoinedByString:@","]]);

        /* ----------------------------------------------------------------
         * Check 2: evaluateJavaScript CSS Grid/Flexbox geometry + live DOM mutation
         * ---------------------------------------------------------------- */
        NSError *jsErr = nil;
        id geomObj =
            eval_js_sync(wv,
                         @"(function(){"
                         @"  var m = document.getElementById('mut');"
                         @"  m.textContent = 'after-mutation';"
                         @"  var r1 = document.getElementById('fx').getBoundingClientRect();"
                         @"  var r2 = document.getElementById('c2').getBoundingClientRect();"
                         @"  return {"
                         @"    injected: window.__edenInjected || '',"
                         @"    mutated: m.textContent,"
                         @"    gridOK: (r1.width > 100 && r2.left > r1.left + 100 && "
                         @"Math.abs(r1.top - r2.top) < 2),"
                         @"    arr: [1, 'two', null]"
                         @"  };"
                         @"})()",
                         &jsErr);

        BOOL geomOK = NO;
        if (!jsErr && [geomObj isKindOfClass:[NSDictionary class]]) {
            NSDictionary *d = (NSDictionary *)geomObj;
            NSArray *arr = [d[@"arr"] isKindOfClass:[NSArray class]] ? d[@"arr"] : nil;
            geomOK = ([d[@"injected"] isEqualToString:@"start-ok"] &&
                      [d[@"mutated"] isEqualToString:@"after-mutation"] &&
                      [d[@"gridOK"] boolValue] && arr.count == 3 && [arr[0] integerValue] == 1 &&
                      [arr[1] isEqualToString:@"two"] && [arr[2] isKindOfClass:[NSNull class]]);
        }
        report_check("wk_eval_js_grid_dom", geomOK,
                     [NSString stringWithFormat:@"err=%@ val=%@", jsErr ?: @"none", geomObj]);

        /* ----------------------------------------------------------------
         * Check 3: WKScriptMessageHandler payload delivery
         * ---------------------------------------------------------------- */
        pump_until(
            ^BOOL {
                return msgHandler.count > 0;
            },
            10.0);

        BOOL msgOK = NO;
        if (msgHandler.count >= 1 && [msgHandler.lastName isEqualToString:@"eden"] &&
            [msgHandler.lastBody isKindOfClass:[NSDictionary class]]) {
            NSDictionary *b = (NSDictionary *)msgHandler.lastBody;
            NSArray *tags = [b[@"tags"] isKindOfClass:[NSArray class]] ? b[@"tags"] : nil;
            msgOK = ([b[@"op"] isEqualToString:@"hello"] && [b[@"num"] integerValue] == 42 &&
                     tags.count == 2 && [tags[0] isEqualToString:@"grid"] &&
                     [tags[1] isEqualToString:@"flex"]);
        }
        report_check("wk_script_message_handler", msgOK,
                     [NSString stringWithFormat:@"count=%ld name=%@ body=%@",
                                                (long)msgHandler.count, msgHandler.lastName ?: @"",
                                                msgHandler.lastBody]);

        /* ----------------------------------------------------------------
         * Check 5 (before navigating away): WPEBufferIOSurface BGRA8 frame + snapshot
         * ---------------------------------------------------------------- */
        BOOL gotFrame = pump_until(
            ^BOOL {
                return [wv _wpeFrameCount] >= 1;
            },
            20.0);

        uint64_t frames = [wv _wpeFrameCount];
        uint64_t nonBlank = 0;
        uint64_t distinctColors = 0;
        size_t surfW = 0;
        size_t surfH = 0;
        IOSurfaceRef surf = [wv _wpeCopyLatestIOSurface];
        if (surf) {
            surfW = IOSurfaceGetWidth(surf);
            surfH = IOSurfaceGetHeight(surf);
            size_t bpr = IOSurfaceGetBytesPerRow(surf);
            uint32_t seed = 0;
            if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, &seed) == 0) {
                const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
                uint32_t palette[16];
                size_t nColors = 0;
                if (base && surfW > 0 && surfH > 0 && bpr >= surfW * 4U) {
                    for (size_t y = 0; y < surfH; y++) {
                        const uint32_t *row = (const uint32_t *)(base + y * bpr);
                        for (size_t x = 0; x < surfW; x++) {
                            uint32_t px = row[x];
                            if ((px & 0x00FFFFFFU) != 0U && (px & 0x00FFFFFFU) != 0x00FFFFFFU) {
                                nonBlank++;
                            }
                            if (nColors < 16) {
                                BOOL seen = NO;
                                for (size_t k = 0; k < nColors; k++) {
                                    if (palette[k] == px) {
                                        seen = YES;
                                        break;
                                    }
                                }
                                if (!seen) {
                                    palette[nColors++] = px;
                                }
                            }
                        }
                    }
                }
                distinctColors = (uint64_t)nColors;
                IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, &seed);
            }
            CFRelease(surf);
        }

        __block BOOL snapDone = NO;
        __block NSImage *snapImg = nil;
        __block NSError *snapErr = nil;
        WKSnapshotConfiguration *sc = [[WKSnapshotConfiguration alloc] init];
        sc.snapshotWidth = @(320);
        [wv takeSnapshotWithConfiguration:sc
                        completionHandler:^(NSImage *img, NSError *err) {
                            snapImg = img;
                            snapErr = err;
                            snapDone = YES;
                        }];
        pump_until(
            ^BOOL {
                return snapDone;
            },
            10.0);

        BOOL frameOK = (gotFrame && frames >= 1 && surfW > 0 && surfH > 0 && nonBlank > 0 &&
                        distinctColors >= 3 && snapDone && snapImg != nil && snapErr == nil);
        report_check(
            "wk_iosurface_frame", frameOK,
            [NSString stringWithFormat:@"frames=%llu %zux%zu non_blank=%llu colors=%llu snap=%d",
                                       (unsigned long long)frames, surfW, surfH,
                                       (unsigned long long)nonBlank,
                                       (unsigned long long)distinctColors, snapImg != nil ? 1 : 0]);

        /* ----------------------------------------------------------------
         * Check 4: WKURLSchemeHandler serves custom eden-app:// resource
         * ---------------------------------------------------------------- */
        [nav reset];
        NSURLRequest *schemeReq =
            [NSURLRequest requestWithURL:[NSURL URLWithString:@"eden-app://local/index.html"]];
        [wv loadRequest:schemeReq];
        BOOL schemeLoadOK = pump_until(
            ^BOOL {
                return nav.finished || nav.failed;
            },
            20.0);

        NSError *schemeJSErr = nil;
        NSString *schemeRes = eval_js_sync(
            wv, @"document.getElementById('scheme-el').textContent + ':' + window.__schemeAnswer",
            &schemeJSErr);
        BOOL schemeOK = (schemeLoadOK && !nav.failed && schemeHandler.handledCount >= 1 &&
                         !schemeJSErr && [wv.title isEqualToString:@"EdenSchemeOK"] &&
                         [schemeRes isEqualToString:@"eden-app-served:42"]);
        report_check("wk_url_scheme_handler", schemeOK,
                     [NSString stringWithFormat:@"handled=%ld title=%@ res=%@ err=%@",
                                                (long)schemeHandler.handledCount, wv.title ?: @"",
                                                schemeRes ?: @"", schemeJSErr ?: @"none"]);

        printf("P8_WEB_3A_PROBE_DONE fails=%d\n", gFails);
        fflush(stdout);
        return (gFails == 0) ? 0 : 1;
    }
}
