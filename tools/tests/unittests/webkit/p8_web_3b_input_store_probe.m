/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSEvent.h>
#import <AppKit/NSView.h>
#import <Foundation/Foundation.h>
#import <WebKit/WebKit.h>
#include <stdio.h>
#include <string.h>

static void PumpRunLoop(NSTimeInterval seconds) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([deadline timeIntervalSinceNow] > 0.0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
}

static BOOL PumpUntil(BOOL (^predicate)(void), NSTimeInterval timeoutSec) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeoutSec];
    while ([deadline timeIntervalSinceNow] > 0.0) {
        if (predicate()) {
            return YES;
        }
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return predicate();
}

static id EvalJSSync(WKWebView *webView, NSString *script, NSError **outError) {
    __block BOOL done = NO;
    __block id result = nil;
    __block NSError *err = nil;
    [webView evaluateJavaScript:script
              completionHandler:^(id r, NSError *e) {
                  result = r;
                  err = e;
                  done = YES;
              }];
    PumpUntil(
        ^BOOL {
            return done;
        },
        10.0);
    if (outError) {
        *outError = err;
    }
    return result;
}

@interface P8Web3bNavDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, assign) NSInteger finishCount;
@property (nonatomic, strong) NSError *lastError;
@end

@implementation P8Web3bNavDelegate
- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation {
    (void)webView;
    (void)navigation;
    self.finishCount++;
}
- (void)webView:(WKWebView *)webView
    didFailNavigation:(WKNavigation *)navigation
            withError:(NSError *)error {
    (void)webView;
    (void)navigation;
    self.lastError = error;
}
- (void)webView:(WKWebView *)webView
    didFailProvisionalNavigation:(WKNavigation *)navigation
                       withError:(NSError *)error {
    (void)webView;
    (void)navigation;
    self.lastError = error;
}
@end

@interface P8Web3bReplyHandler : NSObject <WKScriptMessageHandlerWithReply>
@property (nonatomic, assign) NSInteger callCount;
@property (nonatomic, strong) id lastBody;
@end

@implementation P8Web3bReplyHandler
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message
                 replyHandler:(void (^)(id _Nullable, NSString *_Nullable))replyHandler {
    (void)userContentController;
    self.callCount++;
    self.lastBody = message.body;
    double n = 0.0;
    if ([message.body isKindOfClass:[NSDictionary class]]) {
        NSNumber *num = message.body[@"n"];
        if ([num isKindOfClass:[NSNumber class]]) {
            n = [num doubleValue];
        }
    }
    replyHandler(@{@"doubled" : @(n * 2.0), @"tag" : @"eden-reply"}, nil);
}
@end

@interface P8Web3bUIDelegate : NSObject <WKUIDelegate>
@property (nonatomic, copy) NSString *alertMessage;
@property (nonatomic, copy) NSString *confirmMessage;
@property (nonatomic, copy) NSString *promptMessage;
@property (nonatomic, copy) NSString *promptDefault;
@end

@implementation P8Web3bUIDelegate
- (void)webView:(WKWebView *)webView
    runJavaScriptAlertPanelWithMessage:(NSString *)message
                      initiatedByFrame:(WKFrameInfo *)frame
                     completionHandler:(void (^)(void))completionHandler {
    (void)webView;
    (void)frame;
    self.alertMessage = message;
    completionHandler();
}

- (void)webView:(WKWebView *)webView
    runJavaScriptConfirmPanelWithMessage:(NSString *)message
                        initiatedByFrame:(WKFrameInfo *)frame
                       completionHandler:(void (^)(BOOL))completionHandler {
    (void)webView;
    (void)frame;
    self.confirmMessage = message;
    completionHandler(YES);
}

- (void)webView:(WKWebView *)webView
    runJavaScriptTextInputPanelWithPrompt:(NSString *)prompt
                              defaultText:(NSString *)defaultText
                         initiatedByFrame:(WKFrameInfo *)frame
                        completionHandler:(void (^)(NSString *_Nullable))completionHandler {
    (void)webView;
    (void)frame;
    self.promptMessage = prompt;
    self.promptDefault = defaultText;
    completionHandler(@"EdenUser");
}
@end

@interface P8Web3bSchemeHandler : NSObject <WKURLSchemeHandler>
@end

@implementation P8Web3bSchemeHandler
- (void)webView:(WKWebView *)webView startURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
    (void)webView;
    NSURL *url = urlSchemeTask.request.URL;
    NSString *host = url.host ?: @"page";
    NSString *html =
        [NSString stringWithFormat:@"<!doctype html><html><head><title>Page %@</title></head>"
                                   @"<body><h1 id='pg'>%@</h1></body></html>",
                                   host, host];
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

static NSArray *GetAllCookiesSync(WKHTTPCookieStore *store) {
    __block BOOL done = NO;
    __block NSArray *res = nil;
    [store getAllCookies:^(NSArray *cookies) {
        res = cookies;
        done = YES;
    }];
    PumpUntil(
        ^BOOL {
            return done;
        },
        10.0);
    return res ?: @[];
}

static BOOL SetCookieSync(WKHTTPCookieStore *store, NSHTTPCookie *cookie) {
    __block BOOL done = NO;
    [store setCookie:cookie
        completionHandler:^{
            done = YES;
        }];
    return PumpUntil(
        ^BOOL {
            return done;
        },
        10.0);
}

static BOOL DeleteCookieSync(WKHTTPCookieStore *store, NSHTTPCookie *cookie) {
    __block BOOL done = NO;
    [store deleteCookie:cookie
        completionHandler:^{
            done = YES;
        }];
    return PumpUntil(
        ^BOOL {
            return done;
        },
        10.0);
}

static BOOL HasCookieNamed(NSArray *cookies, NSString *name, NSString *expectedValue) {
    for (NSHTTPCookie *c in cookies) {
        if ([c.name isEqualToString:name]) {
            if (!expectedValue || [c.value isEqualToString:expectedValue]) {
                return YES;
            }
        }
    }
    return NO;
}

int main(void) {
    @autoreleasepool {
        int fails = 0;

        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        P8Web3bReplyHandler *replyHandler = [[P8Web3bReplyHandler alloc] init];
        [cfg.userContentController addScriptMessageHandlerWithReply:replyHandler
                                                       contentWorld:[WKContentWorld pageWorld]
                                                               name:@"edenReply"];
        P8Web3bSchemeHandler *schemeHandler = [[P8Web3bSchemeHandler alloc] init];
        [cfg setURLSchemeHandler:schemeHandler forURLScheme:@"edennav"];

        WKWebView *wv = [[WKWebView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 640.0, 480.0)
                                           configuration:cfg];
        P8Web3bNavDelegate *navDel = [[P8Web3bNavDelegate alloc] init];
        P8Web3bUIDelegate *uiDel = [[P8Web3bUIDelegate alloc] init];
        wv.navigationDelegate = navDel;
        wv.UIDelegate = uiDel;

        /* ---------------------------------------------------------------
         * Check Group 1: Pointer click + Keyboard typing + Scroll wheel
         * --------------------------------------------------------------- */
        NSString *interactiveHTML =
            @"<!doctype html><html><head><title>Interactive</title><style>"
             "html,body{margin:0;padding:0;}"
             "#btn{position:fixed;left:20px;top:20px;width:160px;height:48px;}"
             "#txt{position:fixed;left:20px;top:90px;width:240px;height:36px;}"
             "#spacer{height:3000px;width:100%;}"
             "</style></head><body>"
             "<button id='btn' onclick='window.clickCount=(window.clickCount||0)+1'>Click</button>"
             "<input id='txt' type='text' value=''>"
             "<div id='spacer'></div>"
             "<script>window.clickCount=0;</script>"
             "</body></html>";

        [wv loadHTMLString:interactiveHTML
                   baseURL:[NSURL URLWithString:@"https://interactive.eden.local/"]];
        BOOL loaded1 = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= 1;
            },
            20.0);
        PumpRunLoop(0.25);
        printf("CHECK interactive_load: %s\n", loaded1 ? "PASS" : "FAIL");
        if (!loaded1) {
            fails++;
        }

        /* Pointer click on #btn at WPE top-left (80, 44) => AppKit bottom-left (80, 480-44=436). */
        NSPoint btnPt = NSMakePoint(80.0, 480.0 - 44.0);
        NSEvent *btnDown = [NSEvent mouseEventWithType:NSLeftMouseDown
                                              location:btnPt
                                         modifierFlags:0
                                                window:nil
                                            clickCount:1
                                                deltaX:0.0f
                                                deltaY:0.0f];
        NSEvent *btnUp = [NSEvent mouseEventWithType:NSLeftMouseUp
                                            location:btnPt
                                       modifierFlags:0
                                              window:nil
                                          clickCount:1
                                              deltaX:0.0f
                                              deltaY:0.0f];
        [wv mouseDown:btnDown];
        [wv mouseUp:btnUp];

        BOOL clicked = PumpUntil(
            ^BOOL {
                id r = EvalJSSync(wv, @"window.clickCount", NULL);
                return [r isKindOfClass:[NSNumber class]] && [r doubleValue] >= 1.0;
            },
            5.0);
        printf("CHECK input_pointer_click: %s\n", clicked ? "PASS" : "FAIL");
        if (!clicked) {
            fails++;
        }

        /* Click #txt at WPE top-left (100, 108) => AppKit bottom-left (100, 480-108=372), then type "hi!". */
        NSPoint txtPt = NSMakePoint(100.0, 480.0 - 108.0);
        [wv mouseDown:[NSEvent mouseEventWithType:NSLeftMouseDown
                                         location:txtPt
                                    modifierFlags:0
                                           window:nil
                                       clickCount:1
                                           deltaX:0.0f
                                           deltaY:0.0f]];
        [wv mouseUp:[NSEvent mouseEventWithType:NSLeftMouseUp
                                       location:txtPt
                                  modifierFlags:0
                                         window:nil
                                     clickCount:1
                                         deltaX:0.0f
                                         deltaY:0.0f]];
        PumpRunLoop(0.15);

        NSArray *keys = @[ @"h", @"i", @"!" ];
        for (NSString *ch in keys) {
            NSEvent *kd = [NSEvent keyEventWithType:NSKeyDown
                                           location:NSZeroPoint
                                      modifierFlags:0
                                          timestamp:0.0
                                       windowNumber:0
                                            context:nil
                                         characters:ch
                        charactersIgnoringModifiers:ch
                                          isARepeat:NO
                                            keyCode:0];
            NSEvent *ku = [NSEvent keyEventWithType:NSKeyUp
                                           location:NSZeroPoint
                                      modifierFlags:0
                                          timestamp:0.0
                                       windowNumber:0
                                            context:nil
                                         characters:ch
                        charactersIgnoringModifiers:ch
                                          isARepeat:NO
                                            keyCode:0];
            [wv keyDown:kd];
            [wv keyUp:ku];
            PumpRunLoop(0.05);
        }

        __block NSString *typedVal = @"";
        BOOL typedOK = PumpUntil(
            ^BOOL {
                id r = EvalJSSync(wv, @"document.getElementById('txt').value", NULL);
                if ([r isKindOfClass:[NSString class]]) {
                    typedVal = (NSString *)r;
                    return [typedVal isEqualToString:@"hi!"];
                }
                return NO;
            },
            5.0);
        printf("CHECK input_keyboard_typing: %s (val='%s')\n", typedOK ? "PASS" : "FAIL",
               [typedVal UTF8String]);
        if (!typedOK) {
            fails++;
        }

        /* Scroll wheel down (negative deltaY in AppKit/WPE) => window.scrollY > 0. */
        NSPoint midPt = NSMakePoint(320.0, 240.0);
        for (int i = 0; i < 4; i++) {
            NSEvent *sw = [NSEvent mouseEventWithType:NSScrollWheel
                                             location:midPt
                                        modifierFlags:0
                                               window:nil
                                               deltaY:-5.0f];
            [wv scrollWheel:sw];
            PumpRunLoop(0.05);
        }

        __block double scrollY = 0.0;
        BOOL scrollOK = PumpUntil(
            ^BOOL {
                id r = EvalJSSync(wv, @"window.scrollY", NULL);
                if ([r isKindOfClass:[NSNumber class]]) {
                    scrollY = [r doubleValue];
                    return scrollY > 0.0;
                }
                return NO;
            },
            5.0);
        printf("CHECK input_scroll_wheel: %s (scrollY=%.1f)\n", scrollOK ? "PASS" : "FAIL",
               scrollY);
        if (!scrollOK) {
            fails++;
        }

        /* ---------------------------------------------------------------
         * Check Group 2: WKScriptMessageHandlerWithReply round-trip
         * --------------------------------------------------------------- */
        EvalJSSync(wv,
                   @"window.__replyRes = null;"
                    "window.webkit.messageHandlers.edenReply.postMessage({n: 21}).then(function(r){"
                    "  window.__replyRes = r;"
                    "});",
                   NULL);
        __block double doubledVal = 0.0;
        __block NSString *replyTag = @"";
        BOOL replyOK = PumpUntil(
            ^BOOL {
                id r = EvalJSSync(wv, @"window.__replyRes", NULL);
                if ([r isKindOfClass:[NSDictionary class]]) {
                    NSNumber *d = r[@"doubled"];
                    NSString *t = r[@"tag"];
                    if ([d isKindOfClass:[NSNumber class]] && [t isKindOfClass:[NSString class]]) {
                        doubledVal = [d doubleValue];
                        replyTag = t;
                        return (doubledVal == 42.0 && [replyTag isEqualToString:@"eden-reply"]);
                    }
                }
                return NO;
            },
            10.0);
        printf("CHECK script_message_reply: %s (doubled=%.0f tag='%s')\n",
               replyOK ? "PASS" : "FAIL", doubledVal, [replyTag UTF8String]);
        if (!replyOK) {
            fails++;
        }

        /* ---------------------------------------------------------------
         * Check Group 3: WKHTTPCookieStore + nonPersistentDataStore isolation
         * --------------------------------------------------------------- */
        WKWebsiteDataStore *defaultStore = [WKWebsiteDataStore defaultDataStore];
        WKWebsiteDataStore *ephemStore = [WKWebsiteDataStore nonPersistentDataStore];

        NSHTTPCookie *defCookie = [NSHTTPCookie cookieWithProperties:@{
            NSHTTPCookieName : @"eden_cookie",
            NSHTTPCookieValue : @"hello_wpe",
            NSHTTPCookieDomain : @"example.com",
            NSHTTPCookiePath : @"/",
        }];
        NSHTTPCookie *ephemCookie = [NSHTTPCookie cookieWithProperties:@{
            NSHTTPCookieName : @"ephem_only",
            NSHTTPCookieValue : @"secret_mem",
            NSHTTPCookieDomain : @"example.com",
            NSHTTPCookiePath : @"/",
        }];

        BOOL setDefOK = SetCookieSync(defaultStore.httpCookieStore, defCookie);
        NSArray *defCookies1 = GetAllCookiesSync(defaultStore.httpCookieStore);
        BOOL defFound = HasCookieNamed(defCookies1, @"eden_cookie", @"hello_wpe");

        BOOL setEphemOK = SetCookieSync(ephemStore.httpCookieStore, ephemCookie);
        NSArray *ephemCookies = GetAllCookiesSync(ephemStore.httpCookieStore);
        BOOL ephemHasOwn = HasCookieNamed(ephemCookies, @"ephem_only", @"secret_mem");
        BOOL ephemIsolated = !HasCookieNamed(ephemCookies, @"eden_cookie", nil);

        NSArray *defCookiesCheck = GetAllCookiesSync(defaultStore.httpCookieStore);
        BOOL defIsolated = !HasCookieNamed(defCookiesCheck, @"ephem_only", nil);

        BOOL delDefOK = DeleteCookieSync(defaultStore.httpCookieStore, defCookie);
        NSArray *defCookiesAfterDel = GetAllCookiesSync(defaultStore.httpCookieStore);
        BOOL defDeleted = !HasCookieNamed(defCookiesAfterDel, @"eden_cookie", nil);

        __block BOOL clearDone = NO;
        [ephemStore removeDataOfTypes:[WKWebsiteDataStore allWebsiteDataTypes]
                        modifiedSince:[NSDate distantPast]
                    completionHandler:^{
                        clearDone = YES;
                    }];
        BOOL clearOK = PumpUntil(
            ^BOOL {
                return clearDone;
            },
            10.0);

        BOOL cookieGroupOK = setDefOK && defFound && setEphemOK && ephemHasOwn && ephemIsolated &&
                             defIsolated && delDefOK && defDeleted && clearOK &&
                             defaultStore.isPersistent && !ephemStore.isPersistent;
        printf(
            "CHECK cookie_store_and_isolation: %s (defFound=%d ephemIso=%d defDel=%d clear=%d)\n",
            cookieGroupOK ? "PASS" : "FAIL", defFound ? 1 : 0,
            (ephemHasOwn && ephemIsolated && defIsolated) ? 1 : 0, defDeleted ? 1 : 0,
            clearOK ? 1 : 0);
        if (!cookieGroupOK) {
            fails++;
        }

        /* ---------------------------------------------------------------
         * Check Group 4: WKUIDelegate alert() / confirm() / prompt()
         * --------------------------------------------------------------- */
        id uiRes = EvalJSSync(wv,
                              @"(function(){ var c = confirm('Proceed?'); var p = prompt('Name?', "
                              @"'Guest'); alert('Done!'); return {c:c, p:p}; })()",
                              NULL);
        BOOL uiOK = [uiDel.alertMessage isEqualToString:@"Done!"] &&
                    [uiDel.confirmMessage isEqualToString:@"Proceed?"] &&
                    [uiDel.promptMessage isEqualToString:@"Name?"] &&
                    [uiDel.promptDefault isEqualToString:@"Guest"] &&
                    [uiRes isKindOfClass:[NSDictionary class]] && [uiRes[@"c"] boolValue] == YES &&
                    [uiRes[@"p"] isEqualToString:@"EdenUser"];
        printf("CHECK ui_delegate_dialogs: %s (alert='%s' confirm='%s' prompt='%s')\n",
               uiOK ? "PASS" : "FAIL", [uiDel.alertMessage ?: @"" UTF8String],
               [uiDel.confirmMessage ?: @"" UTF8String], [uiDel.promptMessage ?: @"" UTF8String]);
        if (!uiOK) {
            fails++;
        }

        /* ---------------------------------------------------------------
         * Check Group 5: WKBackForwardList multi-page nav + goBack/goForward
         * --------------------------------------------------------------- */
        NSInteger baseFin = navDel.finishCount;
        [wv loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"edennav://page1/"]]];
        BOOL p1OK = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= baseFin + 1;
            },
            15.0);
        [wv loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"edennav://page2/"]]];
        BOOL p2OK = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= baseFin + 2;
            },
            15.0);
        [wv loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"edennav://page3/"]]];
        BOOL p3OK = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= baseFin + 3;
            },
            15.0);

        WKBackForwardList *bfl = wv.backForwardList;
        BOOL listAt3 = p1OK && p2OK && p3OK && wv.canGoBack && !wv.canGoForward &&
                       bfl.backList.count >= 2 &&
                       [bfl.currentItem.URL.absoluteString containsString:@"page3"] &&
                       [bfl.backItem.URL.absoluteString containsString:@"page2"];

        NSInteger finBeforeBack = navDel.finishCount;
        [wv goBack];
        BOOL backLoaded = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= finBeforeBack + 1;
            },
            15.0);
        bfl = wv.backForwardList;
        BOOL at2OK = backLoaded && wv.canGoBack && wv.canGoForward &&
                     [wv.URL.absoluteString containsString:@"page2"] &&
                     [bfl.forwardItem.URL.absoluteString containsString:@"page3"];

        NSInteger finBeforeFwd = navDel.finishCount;
        [wv goForward];
        BOOL fwdLoaded = PumpUntil(
            ^BOOL {
                return navDel.finishCount >= finBeforeFwd + 1;
            },
            15.0);
        BOOL at3AgainOK =
            fwdLoaded && !wv.canGoForward && [wv.URL.absoluteString containsString:@"page3"];

        BOOL bfGroupOK = listAt3 && at2OK && at3AgainOK;
        printf("CHECK back_forward_list: %s (listAt3=%d at2=%d at3Again=%d backCount=%lu)\n",
               bfGroupOK ? "PASS" : "FAIL", listAt3 ? 1 : 0, at2OK ? 1 : 0, at3AgainOK ? 1 : 0,
               (unsigned long)bfl.backList.count);
        if (!bfGroupOK) {
            fails++;
        }

        wv = nil;
        PumpRunLoop(0.1);

        printf("CHECK total_fails: %d\n", fails);
        return (fails == 0) ? 0 : 1;
    }
}
