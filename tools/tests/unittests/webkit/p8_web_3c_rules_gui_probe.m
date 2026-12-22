/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSView.h>
#import <AppKit/NSWindow.h>
#import <Foundation/Foundation.h>
#import <WebKit/WebKit.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

@interface WKWebView (P8Web3cProbePrivate)
- (uint64_t)_wpeFrameCount;
@end

static int gFails = 0;

static void checkCond(const char *name, BOOL ok, const char *detail) {
    printf("CHECK %s: %s (%s)\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    fflush(stdout);
    if (!ok) {
        gFails++;
    }
}

static void pumpRunLoop(NSTimeInterval seconds) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([deadline timeIntervalSinceNow] > 0.0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
}

static BOOL waitUntil(NSTimeInterval timeoutSec, BOOL (^cond)(void)) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeoutSec];
    while ([deadline timeIntervalSinceNow] > 0.0) {
        if (cond()) {
            return YES;
        }
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return cond();
}

static id evalJSSync(WKWebView *wv, NSString *script, NSTimeInterval timeoutSec, NSError **outErr) {
    __block BOOL done = NO;
    __block id result = nil;
    __block NSError *err = nil;
    [wv evaluateJavaScript:script
         completionHandler:^(id r, NSError *e) {
             result = r;
             err = e;
             done = YES;
         }];
    waitUntil(timeoutSec, ^{
        return done;
    });
    if (outErr) {
        *outErr = err;
    }
    return result;
}

#pragma mark - Minimal Local HTTP Loopback Server (for WKContentRuleListStore)

typedef struct {
    int listenFd;
    uint16_t port;
    volatile int stopFlag;
    volatile int blockedHits;
    volatile int allowedHits;
    pthread_t thread;
} LocalHttpServer;

static void writeHttpResponse(int fd, const char *contentType, const char *body) {
    char header[512];
    size_t bodyLen = strlen(body);
    int hlen = snprintf(header, sizeof(header),
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n",
                        contentType, bodyLen);
    if (hlen > 0) {
        (void)send(fd, header, (size_t)hlen, 0);
    }
    if (bodyLen > 0) {
        (void)send(fd, body, bodyLen, 0);
    }
}

static void *httpServerThread(void *arg) {
    LocalHttpServer *srv = (LocalHttpServer *)arg;
    while (!srv->stopFlag) {
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 100000;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv->listenFd, &rfds);
        int sel = select(srv->listenFd + 1, &rfds, NULL, NULL, &tv);
        if (sel <= 0) {
            continue;
        }
        int cfd = accept(srv->listenFd, NULL, NULL);
        if (cfd < 0) {
            continue;
        }
        char req[2048];
        ssize_t n = recv(cfd, req, sizeof(req) - 1, 0);
        if (n > 0) {
            req[n] = '\0';
            if (strstr(req, "GET /blocked.js") != NULL) {
                srv->blockedHits++;
                writeHttpResponse(cfd, "application/javascript", "window.__blockedLoaded = 1;\n");
            } else if (strstr(req, "GET /allowed.js") != NULL) {
                srv->allowedHits++;
                writeHttpResponse(cfd, "application/javascript", "window.__allowedLoaded = 1;\n");
            } else {
                const char *html =
                    "<!doctype html><html><head><title>RuleList Probe</title>"
                    "<script>"
                    "window.__blockedLoaded = 0; window.__allowedLoaded = 0; window.__done = 0;"
                    "Promise.all(["
                    "  fetch('/allowed.js').then(function(r){ return r.text(); "
                    "}).then(function(t){ eval(t); }).catch(function(){}),"
                    "  fetch('/blocked.js').then(function(r){ return r.text(); "
                    "}).then(function(t){ eval(t); }).catch(function(){})"
                    "]).then(function(){ window.__done = 1; });"
                    "</script>"
                    "</head><body><h1>RuleList Page</h1></body></html>";
                writeHttpResponse(cfd, "text/html; charset=utf-8", html);
            }
        }
        close(cfd);
    }
    return NULL;
}

static BOOL startHttpServer(LocalHttpServer *srv) {
    memset(srv, 0, sizeof(*srv));
    srv->listenFd = socket(AF_INET, SOCK_STREAM, 0);
    if (srv->listenFd < 0) {
        return NO;
    }
    int opt = 1;
    setsockopt(srv->listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(srv->listenFd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(srv->listenFd);
        srv->listenFd = -1;
        return NO;
    }
    socklen_t alen = sizeof(addr);
    if (getsockname(srv->listenFd, (struct sockaddr *)&addr, &alen) != 0) {
        close(srv->listenFd);
        srv->listenFd = -1;
        return NO;
    }
    srv->port = ntohs(addr.sin_port);
    if (listen(srv->listenFd, 16) != 0) {
        close(srv->listenFd);
        srv->listenFd = -1;
        return NO;
    }
    if (pthread_create(&srv->thread, NULL, httpServerThread, srv) != 0) {
        close(srv->listenFd);
        srv->listenFd = -1;
        return NO;
    }
    return YES;
}

static void stopHttpServer(LocalHttpServer *srv) {
    if (srv->listenFd >= 0) {
        srv->stopFlag = 1;
        pthread_join(srv->thread, NULL);
        close(srv->listenFd);
        srv->listenFd = -1;
    }
}

#pragma mark - Navigation & Script Message Delegates

@interface P8Web3cNavDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, assign) NSInteger finishCount;
@property (nonatomic, assign) NSInteger failCount;
@end

@implementation P8Web3cNavDelegate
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
    (void)error;
    self.failCount++;
}
- (void)webView:(WKWebView *)webView
    didFailProvisionalNavigation:(WKNavigation *)navigation
                       withError:(NSError *)error {
    (void)webView;
    (void)navigation;
    (void)error;
    self.failCount++;
}
@end

@interface P8Web3cClickHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, assign) NSInteger clicks;
@end

@implementation P8Web3cClickHandler
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;
    NSInteger c =
        [message.body respondsToSelector:@selector(integerValue)] ? [message.body integerValue] : 0;
    self.clicks = c;
    NSString *txt = [NSString stringWithFormat:@"%ld\n", (long)c];
    [txt writeToFile:@"/tmp/p8_web_3c_gui_clicks"
          atomically:YES
            encoding:NSUTF8StringEncoding
               error:nil];
}
@end

#pragma mark - Showcase HTML (Light & Dark Modes)

static NSString *buildShowcaseHTML(BOOL darkMode) {
    NSString *bg = darkMode ? @"#12151c" : @"#f4f6fa";
    NSString *card = darkMode ? @"#1c212c" : @"#ffffff";
    NSString *border = darkMode ? @"#2d3546" : @"#dce2ec";
    NSString *fg = darkMode ? @"#f1f5f9" : @"#0f172a";
    NSString *muted = darkMode ? @"#94a3b8" : @"#475569";
    NSString *accent = darkMode ? @"#3b82f6" : @"#2563eb";
    NSString *accentHover = darkMode ? @"#60a5fa" : @"#1d4ed8";
    NSString *pillBg = darkMode ? @"#1e3a5f" : @"#dbeafe";
    NSString *pillFg = darkMode ? @"#93c5fd" : @"#1e40af";
    NSString *modeLabel = darkMode ? @"Dark Mode @2x" : @"Light Mode @2x";

    return [NSString
        stringWithFormat:
            @"<!doctype html>"
             "<html lang='en'><head><meta charset='utf-8'><title>EdenOS WebKit 2.54.5 "
             "Showcase</title>"
             "<style>"
             "*{box-sizing:border-box;margin:0;padding:0;}"
             "body{font-family:-apple-system,BlinkMacSystemFont,'Helvetica Neue',sans-serif;"
             "background:%@;color:%@;padding:28px;line-height:1.45;}"
             ".header{display:flex;align-items:center;justify-content:space-between;"
             "background:%@;border:1px solid %@;border-radius:14px;padding:18px "
             "22px;margin-bottom:22px;}"
             ".brand{display:flex;align-items:center;gap:14px;}"
             ".title{font-size:22px;font-weight:700;letter-spacing:-0.3px;}"
             ".subtitle{font-size:13px;color:%@;margin-top:2px;}"
             ".badges{display:flex;align-items:center;gap:10px;}"
             ".pill{background:%@;color:%@;font-size:12px;font-weight:600;padding:6px "
             "12px;border-radius:999px;}"
             ".grid{display:grid;grid-template-columns:repeat(3,1fr);gap:18px;margin-bottom:22px;}"
             ".card{background:%@;border:1px solid "
             "%@;border-radius:14px;padding:20px;display:flex;flex-direction:column;gap:10px;}"
             ".card h2{font-size:16px;font-weight:600;}"
             ".card p{font-size:13px;color:%@;}"
             ".metric{font-size:28px;font-weight:700;color:%@;}"
             ".action-bar{display:flex;align-items:center;justify-content:space-between;"
             "background:%@;border:1px solid %@;border-radius:14px;padding:18px 22px;}"
             "#cta{background:%@;color:#ffffff;border:none;border-radius:10px;padding:12px 22px;"
             "font-size:15px;font-weight:600;cursor:pointer;}"
             "#cta:hover{background:%@;}"
             "#counter{font-size:16px;font-weight:700;color:%@;}"
             "</style></head><body>"
             "<div class='header'>"
             "  <div class='brand'>"
             "    <svg width='40' height='40' viewBox='0 0 40 40'>"
             "      <rect width='40' height='40' rx='10' fill='%@'/>"
             "      <circle cx='20' cy='20' r='11' fill='none' stroke='#ffffff' "
             "stroke-width='2.5'/>"
             "      <path d='M13 20 L18 25 L28 15' fill='none' stroke='#ffffff' stroke-width='2.5' "
             "stroke-linecap='round' stroke-linejoin='round'/>"
             "    </svg>"
             "    <div><div class='title'>EdenOS WebKit 2.54.5</div>"
             "    <div class='subtitle'>WPE Platform Eden &bull; IOSurface Zero-Copy &bull; "
             "WKWebView</div></div>"
             "  </div>"
             "  <div class='badges'><span class='pill'>%@</span><span class='pill'>CSS Grid + Flex "
             "+ SVG</span></div>"
             "</div>"
             "<div class='grid'>"
             "  <div class='card'><h2>CSS Grid Layout</h2><div class='metric'>3 Columns</div>"
             "  <p>Balanced responsive columns with crisp hairline borders and Retina "
             "typography.</p></div>"
             "  <div class='card'><h2>Vector SVG Engine</h2>"
             "  <svg width='100%%' height='44' viewBox='0 0 220 44'>"
             "    <rect x='0' y='26' width='28' height='18' rx='4' fill='%@' opacity='0.35'/>"
             "    <rect x='36' y='18' width='28' height='26' rx='4' fill='%@' opacity='0.55'/>"
             "    <rect x='72' y='10' width='28' height='34' rx='4' fill='%@' opacity='0.75'/>"
             "    <rect x='108' y='4' width='28' height='40' rx='4' fill='%@'/>"
             "    <circle cx='182' cy='22' r='16' fill='none' stroke='%@' stroke-width='4'/>"
             "  </svg>"
             "  <p>Skia CPU rasterization at 2x backing scale over WPEBufferIOSurface.</p></div>"
             "  <div class='card'><h2>Full WebKit Stack</h2><div class='metric'>100%% Native</div>"
             "  <p>Content rule lists, Find-in-Page, CoreGraphics PDF export, and legacy "
             "WebView.</p></div>"
             "</div>"
             "<div class='action-bar'>"
             "  <div><div style='font-size:15px;font-weight:600;'>Interactive Pointer Test</div>"
             "  <div style='font-size:13px;color:%@;'>Click the button to verify live "
             "AppKit-to-WPE event routing.</div></div>"
             "  <div style='display:flex;align-items:center;gap:16px;'>"
             "    <span id='counter'>Clicks: 0</span>"
             "    <button id='cta' type='button'>Increment Counter</button>"
             "  </div>"
             "</div>"
             "<script>"
             "window.__clicks = 0;"
             "document.getElementById('cta').addEventListener('click', function(){"
             "  window.__clicks++;"
             "  document.getElementById('counter').textContent = 'Clicks: ' + window.__clicks;"
             "  if (window.webkit && window.webkit.messageHandlers && "
             "window.webkit.messageHandlers.guiClick) {"
             "    window.webkit.messageHandlers.guiClick.postMessage(window.__clicks);"
             "  }"
             "});"
             "</script></body></html>",
            bg, fg, card, border, muted, pillBg, pillFg, card, border, muted, accent, card, border,
            accent, accentHover, accent, accent, modeLabel, accent, accent, accent, accent, accent,
            muted];
}

#pragma mark - Live GUI Window Mode

static int runGuiWindowMode(BOOL darkMode) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];

        NSRect winRect = NSMakeRect(120, 120, 1040, 620);
        NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask |
                           NSResizableWindowMask;
        NSWindow *win = [[NSWindow alloc] initWithContentRect:winRect
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setTitle:darkMode ? @"EdenOS WebKit 2.54.5 - Dark Mode @2x"
                               : @"EdenOS WebKit 2.54.5 - Light Mode @2x"];

        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        P8Web3cClickHandler *clickHandler = [[P8Web3cClickHandler alloc] init];
        [cfg.userContentController addScriptMessageHandler:clickHandler name:@"guiClick"];

        WKWebView *wv = [[WKWebView alloc] initWithFrame:[[win contentView] bounds]
                                           configuration:cfg];
        [wv setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        P8Web3cNavDelegate *nav = [[P8Web3cNavDelegate alloc] init];
        wv.navigationDelegate = nav;
        [[win contentView] addSubview:wv];

        [win makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];

        [wv loadHTMLString:buildShowcaseHTML(darkMode) baseURL:nil];
        waitUntil(15.0, ^{
            return (BOOL)(nav.finishCount >= 1 && [wv _wpeFrameCount] >= 1);
        });
        [wv displayIfNeeded];
        pumpRunLoop(0.5);

        [@"READY\n" writeToFile:@"/tmp/p8_web_3c_gui_ready"
                     atomically:YES
                       encoding:NSUTF8StringEncoding
                          error:nil];
        printf("GUI_WINDOW_READY dark=%d frames=%llu\n", darkMode ? 1 : 0,
               (unsigned long long)[wv _wpeFrameCount]);
        fflush(stdout);

        [app run];
    }
    return 0;
}

#pragma mark - Headless Automated Probe

static int runHeadlessTests(void) {
    @autoreleasepool {
        /* Group 1: WKContentRuleListStore compile -> attach -> block -> remove -> unblock */
        LocalHttpServer srv;
        BOOL srvOK = startHttpServer(&srv);
        checkCond("rule_http_server", srvOK, srvOK ? "loopback server running" : "failed to start");

        NSString *storeDir = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString
                                               stringWithFormat:@"p8-web-3c-rules-%d", getpid()]];
        WKContentRuleListStore *store =
            [WKContentRuleListStore storeWithURL:[NSURL fileURLWithPath:storeDir]];

        NSString *ruleJSON = @"[{\"trigger\":{\"url-filter\":\".*blocked\\\\.js.*\"},\"action\":{"
                             @"\"type\":\"block\"}}]";
        __block WKContentRuleList *compiledRule = nil;
        __block NSError *compileErr = nil;
        __block BOOL compileDone = NO;
        [store compileContentRuleListForIdentifier:@"eden-block-test"
                            encodedContentRuleList:ruleJSON
                                 completionHandler:^(WKContentRuleList *rl, NSError *err) {
                                     compiledRule = rl;
                                     compileErr = err;
                                     compileDone = YES;
                                 }];
        waitUntil(15.0, ^{
            return compileDone;
        });
        checkCond("rule_compile",
                  compiledRule != nil && compileErr == nil &&
                      [compiledRule.identifier isEqualToString:@"eden-block-test"],
                  compileErr ? [compileErr.localizedDescription UTF8String]
                             : "compiled eden-block-test");

        __block WKContentRuleList *lookedUp = nil;
        __block BOOL lookupDone = NO;
        [store lookUpContentRuleListForIdentifier:@"eden-block-test"
                                completionHandler:^(WKContentRuleList *rl, NSError *err) {
                                    (void)err;
                                    lookedUp = rl;
                                    lookupDone = YES;
                                }];
        waitUntil(10.0, ^{
            return lookupDone;
        });
        checkCond("rule_lookup", lookedUp != nil, lookedUp ? "found in store" : "not found");

        __block NSArray *idsBefore = nil;
        __block BOOL idsDone = NO;
        [store getAvailableContentRuleListIdentifiers:^(NSArray *ids) {
            idsBefore = ids;
            idsDone = YES;
        }];
        waitUntil(10.0, ^{
            return idsDone;
        });
        checkCond("rule_identifiers", [idsBefore containsObject:@"eden-block-test"],
                  [[idsBefore componentsJoinedByString:@","] UTF8String] ?: "empty");

        WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
        if (compiledRule) {
            [cfg.userContentController addContentRuleList:compiledRule];
        }
        WKWebView *wv = [[WKWebView alloc] initWithFrame:NSMakeRect(0, 0, 800, 600)
                                           configuration:cfg];
        P8Web3cNavDelegate *nav = [[P8Web3cNavDelegate alloc] init];
        wv.navigationDelegate = nav;

        if (srvOK) {
            NSString *scheme = @"http";
            NSString *host = @"127.0.0.1";
            NSString *url1 =
                [NSString stringWithFormat:@"%@://%@:%u/page.html?step=1", scheme, host, srv.port];
            [wv loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:url1]]];
            waitUntil(15.0, ^{
                return (BOOL)(nav.finishCount >= 1);
            });
            waitUntil(8.0, ^{
                id d = evalJSSync(wv, @"window.__done", 2.0, NULL);
                return (BOOL)([d intValue] == 1);
            });

            id blocked1 = evalJSSync(wv, @"window.__blockedLoaded", 8.0, NULL);
            id allowed1 = evalJSSync(wv, @"window.__allowedLoaded", 8.0, NULL);
            BOOL didBlock =
                ([allowed1 intValue] == 1 && [blocked1 intValue] == 0 && srv.blockedHits == 0);
            char detail1[128];
            snprintf(detail1, sizeof(detail1), "allowed=%d blocked=%d srvBlockedHits=%d",
                     [allowed1 intValue], [blocked1 intValue], srv.blockedHits);
            checkCond("rule_blocks_subresource", didBlock, detail1);

            if (compiledRule) {
                [cfg.userContentController removeContentRuleList:compiledRule];
            }
            pumpRunLoop(0.15);

            NSInteger prevFin = nav.finishCount;
            NSString *url2 =
                [NSString stringWithFormat:@"%@://%@:%u/page.html?step=2", scheme, host, srv.port];
            [wv loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:url2]]];
            waitUntil(15.0, ^{
                return (BOOL)(nav.finishCount > prevFin);
            });
            waitUntil(8.0, ^{
                id d = evalJSSync(wv, @"window.__done", 2.0, NULL);
                return (BOOL)([d intValue] == 1);
            });

            id blocked2 = evalJSSync(wv, @"window.__blockedLoaded", 8.0, NULL);
            id allowed2 = evalJSSync(wv, @"window.__allowedLoaded", 8.0, NULL);
            BOOL didUnblock =
                ([allowed2 intValue] == 1 && [blocked2 intValue] == 1 && srv.blockedHits >= 1);
            char detail2[128];
            snprintf(detail2, sizeof(detail2), "allowed=%d blocked=%d srvBlockedHits=%d",
                     [allowed2 intValue], [blocked2 intValue], srv.blockedHits);
            checkCond("rule_unblocks_after_remove", didUnblock, detail2);
        }

        __block NSError *rmErr = nil;
        __block BOOL rmDone = NO;
        [store removeContentRuleListForIdentifier:@"eden-block-test"
                                completionHandler:^(NSError *err) {
                                    rmErr = err;
                                    rmDone = YES;
                                }];
        waitUntil(10.0, ^{
            return rmDone;
        });
        checkCond("rule_store_remove", rmErr == nil,
                  rmErr ? [rmErr.localizedDescription UTF8String] : "removed");

        stopHttpServer(&srv);

        /* Group 2: Find-in-Page */
        NSInteger prevFin = nav.finishCount;
        NSString *findHTML = @"<!doctype html><html><head><title>Find Probe</title></head>"
                              "<body style='font-size:20px;padding:24px;'>"
                              "<p>EdenOS WebKit 2.54.5 Find Test.</p>"
                              "<p>Second mention: edenOS engine.</p>"
                              "<p>Third mention: EDENOS platform.</p>"
                              "</body></html>";
        [wv loadHTMLString:findHTML baseURL:nil];
        waitUntil(15.0, ^{
            return (BOOL)(nav.finishCount > prevFin);
        });
        waitUntil(10.0, ^{
            return (BOOL)([wv _wpeFrameCount] >= 1);
        });
        pumpRunLoop(0.25);

        __block BOOL find1Done = NO;
        __block WKFindResult *find1Res = nil;
        WKFindConfiguration *fcInsensitive = [[WKFindConfiguration alloc] init];
        fcInsensitive.caseSensitive = NO;
        [wv findString:@"edenos"
            withConfiguration:fcInsensitive
            completionHandler:^(WKFindResult *res) {
                find1Res = res;
                find1Done = YES;
            }];
        waitUntil(10.0, ^{
            return find1Done;
        });
        char f1Det[64];
        snprintf(f1Det, sizeof(f1Det), "found=%d count=%lu", find1Res.matchFound ? 1 : 0,
                 (unsigned long)find1Res.matchCount);
        checkCond("find_case_insensitive", find1Res.matchFound && find1Res.matchCount == 3, f1Det);

        __block BOOL find2Done = NO;
        __block WKFindResult *find2Res = nil;
        WKFindConfiguration *fcSensitive = [[WKFindConfiguration alloc] init];
        fcSensitive.caseSensitive = YES;
        [wv findString:@"EdenOS"
            withConfiguration:fcSensitive
            completionHandler:^(WKFindResult *res) {
                find2Res = res;
                find2Done = YES;
            }];
        waitUntil(10.0, ^{
            return find2Done;
        });
        char f2Det[64];
        snprintf(f2Det, sizeof(f2Det), "found=%d count=%lu", find2Res.matchFound ? 1 : 0,
                 (unsigned long)find2Res.matchCount);
        checkCond("find_case_sensitive", find2Res.matchFound && find2Res.matchCount == 1, f2Det);

        __block BOOL find3Done = NO;
        __block WKFindResult *find3Res = nil;
        [wv findString:@"NonExistentTokenXYZ"
            withConfiguration:fcInsensitive
            completionHandler:^(WKFindResult *res) {
                find3Res = res;
                find3Done = YES;
            }];
        waitUntil(10.0, ^{
            return find3Done;
        });
        char f3Det[64];
        snprintf(f3Det, sizeof(f3Det), "found=%d count=%lu", find3Res.matchFound ? 1 : 0,
                 (unsigned long)find3Res.matchCount);
        checkCond("find_non_match", !find3Res.matchFound && find3Res.matchCount == 0, f3Det);

        /* Group 3: PDF Export */
        __block BOOL pdfDone = NO;
        __block NSData *pdfData = nil;
        __block NSError *pdfErr = nil;
        WKPDFConfiguration *pdfCfg = [[WKPDFConfiguration alloc] init];
        [wv createPDFWithConfiguration:pdfCfg
                     completionHandler:^(NSData *data, NSError *err) {
                         pdfData = data;
                         pdfErr = err;
                         pdfDone = YES;
                     }];
        waitUntil(15.0, ^{
            return pdfDone;
        });
        BOOL pdfHeaderOK = (pdfData.length >= 5 && memcmp(pdfData.bytes, "%PDF-", 5) == 0);
        char pdfDet[96];
        snprintf(pdfDet, sizeof(pdfDet), "bytes=%lu header=%s", (unsigned long)pdfData.length,
                 pdfHeaderOK ? "%PDF-" : "invalid");
        checkCond("pdf_export", pdfErr == nil && pdfData.length > 512 && pdfHeaderOK, pdfDet);

        /* Group 4: Legacy WebView routed through WPE WebKit */
        WebView *legacy = [[WebView alloc] initWithFrame:NSMakeRect(0, 0, 640, 400)
                                               frameName:@"main"
                                               groupName:@"probe"];
        [[legacy mainFrame]
            loadHTMLString:@"<!doctype html><html><head><title>Legacy WPE</title></head>"
                            "<body><h1 id='h'>Hello Legacy</h1><script>window.__legacyVal = 21 * "
                            "2;</script></body></html>"
                   baseURL:nil];
        waitUntil(12.0, ^{
            NSString *val = [legacy stringByEvaluatingJavaScriptFromString:
                                        @"window.__legacyVal ? String(window.__legacyVal) : ''"];
            return (BOOL)[val isEqualToString:@"42"];
        });
        NSString *legacyRes = [legacy
            stringByEvaluatingJavaScriptFromString:
                @"String(window.__legacyVal) + ':' + document.getElementById('h').textContent"];
        checkCond("legacy_webview_wpe", [legacyRes isEqualToString:@"42:Hello Legacy"],
                  [legacyRes UTF8String] ?: "nil");

        /* Group 5: Showcase Light + Dark render frame check */
        prevFin = nav.finishCount;
        uint64_t framesBefore = [wv _wpeFrameCount];
        [wv loadHTMLString:buildShowcaseHTML(NO) baseURL:nil];
        waitUntil(15.0, ^{
            return (BOOL)(nav.finishCount > prevFin && [wv _wpeFrameCount] > framesBefore);
        });
        id lightTitle = evalJSSync(wv, @"document.title", 8.0, NULL);
        checkCond("showcase_light_render",
                  [lightTitle isEqualToString:@"EdenOS WebKit 2.54.5 Showcase"] &&
                      [wv _wpeFrameCount] > framesBefore,
                  [lightTitle description].UTF8String ?: "nil");

        prevFin = nav.finishCount;
        framesBefore = [wv _wpeFrameCount];
        [wv loadHTMLString:buildShowcaseHTML(YES) baseURL:nil];
        waitUntil(15.0, ^{
            return (BOOL)(nav.finishCount > prevFin && [wv _wpeFrameCount] > framesBefore);
        });
        id darkBadge = evalJSSync(wv, @"document.querySelector('.pill').textContent", 8.0, NULL);
        checkCond("showcase_dark_render",
                  [darkBadge isEqualToString:@"Dark Mode @2x"] &&
                      [wv _wpeFrameCount] > framesBefore,
                  [darkBadge description].UTF8String ?: "nil");

        printf("P8-WEB-3c-PROBE-DONE FAILS=%d\n", gFails);
        fflush(stdout);
        return (gFails == 0) ? 0 : 1;
    }
}

int main(int argc, char **argv) {
    BOOL guiMode = NO;
    BOOL darkMode = NO;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--gui-window") == 0) {
            guiMode = YES;
        } else if (strcmp(argv[i], "--dark") == 0) {
            darkMode = YES;
        }
    }
    if (guiMode) {
        return runGuiWindowMode(darkMode);
    }
    return runHeadlessTests();
}
