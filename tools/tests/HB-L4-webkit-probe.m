/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L4-webkit-probe.m -- Stock-SDK differential parity probe for WebKit.framework (WKWebView).
 * Compiles unmodified against host MacOSX.sdk and EdenOS arm64 + amd64 sysroots.
 */
#import <Foundation/Foundation.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <WebKit/WebKit.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int gFails = 0;

static void check_pass(const char *tag, NSString *detail) {
    printf("PROBE_PASS %s %s\n", tag, [detail UTF8String]);
    fflush(stdout);
}

static void check_fail(const char *tag, NSString *detail) {
    printf("PROBE_FAIL %s %s\n", tag, [detail UTF8String]);
    fflush(stdout);
    gFails++;
}

static NSURL *make_url(NSString *scheme, NSString *host, unsigned int port, NSString *path) {
    NSString *s = (port > 0)
        ? [NSString stringWithFormat:@"%@://%@:%u%@", scheme, host, port, path]
        : [NSString stringWithFormat:@"%@://%@%@", scheme, host, path];
    return [NSURL URLWithString:s];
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

#pragma mark - Navigation Delegate

@interface ProbeNavDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, strong) NSMutableArray *events;
@property (nonatomic, assign) BOOL finished;
@property (nonatomic, assign) BOOL failed;
@property (nonatomic, assign) BOOL cancelledBlocked;
@property (nonatomic, copy) NSString *blockPathSubstring;
@end

@implementation ProbeNavDelegate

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
    NSString *urlStr = navigationAction.request.URL.absoluteString ?: @"";
    if (_blockPathSubstring.length > 0 && [urlStr rangeOfString:_blockPathSubstring].location != NSNotFound) {
        _cancelledBlocked = YES;
        [_events addObject:@"cancel"];
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }
    [_events addObject:@"allow"];
    decisionHandler(WKNavigationActionPolicyAllow);
}

- (void)webView:(WKWebView *)webView didStartProvisionalNavigation:(WKNavigation *)navigation {
    [_events addObject:@"start"];
}

- (void)webView:(WKWebView *)webView didCommitNavigation:(WKNavigation *)navigation {
    [_events addObject:@"commit"];
}

- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation {
    [_events addObject:@"finish"];
    _finished = YES;
}

- (void)webView:(WKWebView *)webView didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error {
    [_events addObject:@"failProv"];
    _failed = YES;
}

- (void)webView:(WKWebView *)webView didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error {
    [_events addObject:@"failNav"];
    _failed = YES;
}

@end

#pragma mark - Script Message Handler

@interface ProbeMessageHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, copy) NSString *lastName;
@property (nonatomic, strong) id lastBody;
@property (nonatomic, assign) NSInteger count;
@end

@implementation ProbeMessageHandler
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message {
    _lastName = [message.name copy];
    _lastBody = message.body;
    _count++;
}
@end

#pragma mark - Custom URL Scheme Handler

@interface ProbeSchemeHandler : NSObject <WKURLSchemeHandler>
@property (nonatomic, assign) NSInteger handledCount;
@end

@implementation ProbeSchemeHandler

- (void)webView:(WKWebView *)webView startURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
    _handledCount++;
    NSURL *url = urlSchemeTask.request.URL;
    NSString *html =
        @"<!doctype html><html><head><title>EdenCustomScheme</title></head>"
        @"<body><div id='scheme-msg'>served-from-eden-app</div>"
        @"<script>window.__schemeVal = 7 * 6;</script></body></html>";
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
}

@end

#pragma mark - Loopback HTTP Server

typedef struct {
    int listen_fd;
    uint16_t port;
    volatile int stop;
} LoopbackHTTPServer;

static void *http_server_thread(void *arg) {
    LoopbackHTTPServer *srv = (LoopbackHTTPServer *)arg;
    while (!srv->stop) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv->listen_fd, &rfds);
        struct timeval tv = { 0, 100000 };
        int sel = select(srv->listen_fd + 1, &rfds, NULL, NULL, &tv);
        if (sel <= 0) continue;

        int cfd = accept(srv->listen_fd, NULL, NULL);
        if (cfd < 0) continue;

        char req[2048];
        ssize_t n = recv(cfd, req, sizeof(req) - 1, 0);
        if (n > 0) {
            req[n] = '\0';
            const char *body = "<html><head><title>NotFound</title></head><body>404</body></html>";
            if (strstr(req, "GET /page1") != NULL) {
                body = "<!doctype html><html><head><title>LoopPage1</title></head>"
                       "<body><h1 id='p'>page-one</h1></body></html>";
            } else if (strstr(req, "GET /page2") != NULL) {
                body = "<!doctype html><html><head><title>LoopPage2</title></head>"
                       "<body><h1 id='p'>page-two</h1></body></html>";
            } else if (strstr(req, "GET /blocked") != NULL) {
                body = "<!doctype html><html><head><title>BlockedPage</title></head>"
                       "<body><h1 id='p'>should-not-load</h1></body></html>";
            }
            char hdr[512];
            int hlen = snprintf(hdr, sizeof(hdr),
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "Content-Length: %zu\r\n"
                "Connection: close\r\n\r\n",
                strlen(body));
            (void)send(cfd, hdr, (size_t)hlen, 0);
            (void)send(cfd, body, strlen(body), 0);
        }
        close(cfd);
    }
    return NULL;
}

static int start_loopback_server(LoopbackHTTPServer *srv, pthread_t *tid) {
    memset(srv, 0, sizeof(*srv));
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    socklen_t alen = sizeof(addr);
    if (getsockname(fd, (struct sockaddr *)&addr, &alen) != 0) {
        close(fd);
        return -1;
    }
    if (listen(fd, 8) != 0) {
        close(fd);
        return -1;
    }
    srv->listen_fd = fd;
    srv->port = ntohs(addr.sin_port);
    srv->stop = 0;
    if (pthread_create(tid, NULL, http_server_thread, srv) != 0) {
        close(fd);
        return -1;
    }
    return 0;
}

static void stop_loopback_server(LoopbackHTTPServer *srv, pthread_t tid) {
    srv->stop = 1;
    close(srv->listen_fd);
    pthread_join(tid, NULL);
}

#pragma mark - Synchronous JS Helper

static id eval_js_sync(WKWebView *wv, NSString *js, NSError **outErr) {
    __block BOOL done = NO;
    __block id res = nil;
    __block NSError *err = nil;
    [wv evaluateJavaScript:js completionHandler:^(id val, NSError *e) {
        res = val;
        err = e;
        done = YES;
    }];
    pump_until(^BOOL{ return done; }, 10.0);
    if (outErr) *outErr = err;
    return res;
}

#pragma mark - Main

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        @try {
        /* ----------------------------------------------------------------
         * Check 1: LOAD_HTML_TITLE_DOM
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 400, 300) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSString *html =
                @"<!doctype html><html><head><title>EdenTitle</title>"
                @"<style>.item { color: #224466; }</style></head>"
                @"<body>"
                @"<h1 id='heading' data-role='main'>Initial</h1>"
                @"<ul id='list'><li class='item'>A</li><li class='item'>B</li></ul>"
                @"<script>"
                @"  var h = document.getElementById('heading');"
                @"  h.textContent = 'Mutated & Ready';"
                @"  h.setAttribute('data-state', 'ok');"
                @"  var li = document.createElement('li');"
                @"  li.className = 'item';"
                @"  li.textContent = 'C';"
                @"  document.getElementById('list').appendChild(li);"
                @"</script>"
                @"</body></html>";

            NSURL *base = make_url(@"http", @"localhost", 0, @"/demo.html");
            [wv loadHTMLString:html baseURL:base];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished; }, 10.0);

            NSError *jsErr = nil;
            NSString *domCheck = eval_js_sync(wv,
                @"(function(){"
                @"  var h = document.getElementById('heading');"
                @"  var items = document.querySelectorAll('.item');"
                @"  return h.textContent + '|' + h.getAttribute('data-role') + '|' + h.getAttribute('data-state') + '|' + items.length;"
                @"})()", &jsErr);

            NSString *seq = [nav.events componentsJoinedByString:@","];
            BOOL lifecycleOK = ([nav.events containsObject:@"start"] &&
                                [nav.events containsObject:@"commit"] &&
                                [nav.events containsObject:@"finish"]);
            BOOL titleOK = [wv.title isEqualToString:@"EdenTitle"];
            BOOL urlOK = [wv.URL.absoluteString isEqualToString:base.absoluteString];
            BOOL domOK = (!jsErr && [domCheck isEqualToString:@"Mutated & Ready|main|ok|3"]);

            if (okLoad && lifecycleOK && titleOK && urlOK && domOK) {
                check_pass("LOAD_HTML_TITLE_DOM",
                           [NSString stringWithFormat:@"title=%@ url=%@ dom=%@ seq=%@", wv.title, wv.URL.absoluteString, domCheck, seq]);
            } else {
                check_fail("LOAD_HTML_TITLE_DOM",
                           [NSString stringWithFormat:@"okLoad=%d title=%@ url=%@ dom=%@ err=%@ seq=%@", okLoad, wv.title, wv.URL.absoluteString, domCheck, jsErr, seq]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 2: JS_EVAL_TYPES_AND_ERROR
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 240) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;
            [wv loadHTMLString:@"<html><body>ok</body></html>" baseURL:nil];
            pump_until(^BOOL{ return nav.finished; }, 10.0);

            NSError *e1 = nil, *e2 = nil, *e3 = nil, *e4 = nil, *e5 = nil, *e6 = nil, *e7 = nil;
            id vStr  = eval_js_sync(wv, @"'hello-eden'", &e1);
            id vNum  = eval_js_sync(wv, @"123.5", &e2);
            id vBool = eval_js_sync(wv, @"true", &e3);
            id vArr  = eval_js_sync(wv, @"[1, 'two', 3]", &e4);
            id vDict = eval_js_sync(wv, @"({a: 10, b: 'xyz'})", &e5);
            id vNull = eval_js_sync(wv, @"null", &e6);
            id vErr  = eval_js_sync(wv, @"(function(){ throw new Error('boom-test'); })()", &e7);

            BOOL strOK  = (!e1 && [vStr isKindOfClass:[NSString class]] && [vStr isEqualToString:@"hello-eden"]);
            BOOL numOK  = (!e2 && [vNum isKindOfClass:[NSNumber class]] && fabs([vNum doubleValue] - 123.5) < 1e-6);
            BOOL boolOK = (!e3 && [vBool isKindOfClass:[NSNumber class]] && [vBool boolValue] == YES);
            BOOL arrOK  = (!e4 && [vArr isKindOfClass:[NSArray class]] && [(NSArray *)vArr count] == 3 &&
                           [[(NSArray *)vArr objectAtIndex:1] isEqualToString:@"two"]);
            BOOL dictOK = (!e5 && [vDict isKindOfClass:[NSDictionary class]] &&
                           [[(NSDictionary *)vDict objectForKey:@"a"] integerValue] == 10 &&
                           [[(NSDictionary *)vDict objectForKey:@"b"] isEqualToString:@"xyz"]);
            BOOL nullOK = (!e6 && (vNull == nil || [vNull isKindOfClass:[NSNull class]]));
            BOOL errOK  = (vErr == nil && e7 != nil && [e7.domain isEqualToString:WKErrorDomain]);

            if (strOK && numOK && boolOK && arrOK && dictOK && nullOK && errOK) {
                check_pass("JS_EVAL_TYPES_AND_ERROR",
                           [NSString stringWithFormat:@"str=%@ num=%.1f arr=%lu dictA=%ld errDomain=%@ code=%ld",
                            vStr, [vNum doubleValue], (unsigned long)[(NSArray *)vArr count],
                            (long)[[(NSDictionary *)vDict objectForKey:@"a"] integerValue],
                            e7.domain, (long)e7.code]);
            } else {
                check_fail("JS_EVAL_TYPES_AND_ERROR",
                           [NSString stringWithFormat:@"str=%d num=%d bool=%d arr=%d dict=%d null=%d err=%d(domain=%@)",
                            strOK, numOK, boolOK, arrOK, dictOK, nullOK, errOK, e7.domain]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 3: USERSCRIPT_AND_MESSAGE_HANDLER
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKUserContentController *ucc = [[WKUserContentController alloc] init];
            ProbeMessageHandler *mh = [[ProbeMessageHandler alloc] init];
            [ucc addScriptMessageHandler:mh name:@"edenBridge"];

            WKUserScript *usStart = [[WKUserScript alloc] initWithSource:@"window.__trace = ['start'];"
                                                           injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                        forMainFrameOnly:YES];
            WKUserScript *usEnd = [[WKUserScript alloc] initWithSource:
                @"window.__trace.push('end');"
                @"window.webkit.messageHandlers.edenBridge.postMessage({op: 'ping', n: 42});"
                                                         injectionTime:WKUserScriptInjectionTimeAtDocumentEnd
                                                      forMainFrameOnly:YES];
            [ucc addUserScript:usStart];
            [ucc addUserScript:usEnd];
            cfg.userContentController = ucc;

            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 240) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSString *html = @"<html><body><script>window.__trace.push('doc');</script></body></html>";
            [wv loadHTMLString:html baseURL:make_url(@"http", @"localhost", 0, @"/bridge")];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished && mh.count > 0; }, 10.0);

            NSError *jsErr = nil;
            NSString *trace = eval_js_sync(wv, @"window.__trace.join(',')", &jsErr);

            BOOL traceOK = (!jsErr && [trace isEqualToString:@"start,doc,end"]);
            BOOL nameOK = [mh.lastName isEqualToString:@"edenBridge"];
            BOOL bodyOK = ([mh.lastBody isKindOfClass:[NSDictionary class]] &&
                           [[(NSDictionary *)mh.lastBody objectForKey:@"op"] isEqualToString:@"ping"] &&
                           [[(NSDictionary *)mh.lastBody objectForKey:@"n"] integerValue] == 42);

            if (okLoad && traceOK && nameOK && bodyOK) {
                check_pass("USERSCRIPT_AND_MESSAGE_HANDLER",
                           [NSString stringWithFormat:@"trace=%@ handler=%@ op=%@ n=%@",
                            trace, mh.lastName, [(NSDictionary *)mh.lastBody objectForKey:@"op"],
                            [(NSDictionary *)mh.lastBody objectForKey:@"n"]]);
            } else {
                check_fail("USERSCRIPT_AND_MESSAGE_HANDLER",
                           [NSString stringWithFormat:@"okLoad=%d trace=%@ name=%@ body=%@",
                            okLoad, trace, mh.lastName, mh.lastBody]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 4: CUSTOM_SCHEME_HANDLER
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            ProbeSchemeHandler *sh = [[ProbeSchemeHandler alloc] init];
            [cfg setURLSchemeHandler:sh forURLScheme:@"eden-app"];

            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 240) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSURLRequest *req = [NSURLRequest requestWithURL:make_url(@"eden-app", @"local", 0, @"/index.html")];
            [wv loadRequest:req];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished; }, 10.0);

            NSError *jsErr = nil;
            NSString *res = eval_js_sync(wv, @"document.getElementById('scheme-msg').textContent + ':' + window.__schemeVal", &jsErr);

            if (okLoad && sh.handledCount >= 1 && !jsErr &&
                [wv.title isEqualToString:@"EdenCustomScheme"] &&
                [res isEqualToString:@"served-from-eden-app:42"]) {
                check_pass("CUSTOM_SCHEME_HANDLER",
                           [NSString stringWithFormat:@"title=%@ res=%@ handled=%ld", wv.title, res, (long)sh.handledCount]);
            } else {
                check_fail("CUSTOM_SCHEME_HANDLER",
                           [NSString stringWithFormat:@"okLoad=%d handled=%ld title=%@ res=%@ err=%@",
                            okLoad, (long)sh.handledCount, wv.title, res, jsErr]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 5: HTTP_LOOPBACK_AND_POLICY
         * ---------------------------------------------------------------- */
        {
            LoopbackHTTPServer srv;
            pthread_t tid;
            if (start_loopback_server(&srv, &tid) != 0) {
                check_fail("HTTP_LOOPBACK_AND_POLICY", @"failed to start loopback HTTP server");
            } else {
                WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
                WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 240) configuration:cfg];
                ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
                nav.blockPathSubstring = @"/blocked";
                wv.navigationDelegate = nav;

                NSURL *u1 = make_url(@"http", @"127.0.0.1", srv.port, @"/page1");
                NSURL *u2 = make_url(@"http", @"127.0.0.1", srv.port, @"/page2");
                NSURL *ub = make_url(@"http", @"127.0.0.1", srv.port, @"/blocked");

                [wv loadRequest:[NSURLRequest requestWithURL:u1]];
                BOOL ok1 = pump_until(^BOOL{ return nav.finished; }, 10.0);
                NSString *t1 = [wv.title copy];

                [nav reset];
                [wv loadRequest:[NSURLRequest requestWithURL:ub]];
                pump_until(^BOOL{ return nav.cancelledBlocked || nav.failed || nav.finished; }, 5.0);
                BOOL blockedOK = (nav.cancelledBlocked && !nav.finished && [wv.title isEqualToString:@"LoopPage1"]);

                [nav reset];
                [wv loadRequest:[NSURLRequest requestWithURL:u2]];
                BOOL ok2 = pump_until(^BOOL{ return nav.finished; }, 10.0);
                NSString *t2 = [wv.title copy];
                BOOL canBack1 = wv.canGoBack;

                [nav reset];
                [wv goBack];
                BOOL okBack = pump_until(^BOOL{ return nav.finished; }, 10.0);
                NSString *tBack = [wv.title copy];
                BOOL canFwd1 = wv.canGoForward;

                [nav reset];
                [wv goForward];
                BOOL okFwd = pump_until(^BOOL{ return nav.finished; }, 10.0);
                NSString *tFwd = [wv.title copy];

                stop_loopback_server(&srv, tid);

                if (ok1 && ok2 && okBack && okFwd && blockedOK && canBack1 && canFwd1 &&
                    [t1 isEqualToString:@"LoopPage1"] && [t2 isEqualToString:@"LoopPage2"] &&
                    [tBack isEqualToString:@"LoopPage1"] && [tFwd isEqualToString:@"LoopPage2"]) {
                    check_pass("HTTP_LOOPBACK_AND_POLICY",
                               [NSString stringWithFormat:@"p1=%@ p2=%@ blocked=cancelled back=%@ fwd=%@", t1, t2, tBack, tFwd]);
                } else {
                    check_fail("HTTP_LOOPBACK_AND_POLICY",
                               [NSString stringWithFormat:@"ok1=%d(%@) blocked=%d ok2=%d(%@) canBack=%d back=%d(%@) canFwd=%d fwd=%d(%@)",
                                ok1, t1, blockedOK, ok2, t2, canBack1, okBack, tBack, canFwd1, okFwd, tFwd]);
                }
            }
        }

        /* ----------------------------------------------------------------
         * Check 6: SNAPSHOT_RENDER
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 320, 200) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSString *html =
                @"<!doctype html><html><head><style>"
                @"body { margin: 0; padding: 16px; background-color: #f0f4ff; color: #111111; }"
                @"#box { width: 200px; height: 80px; background-color: #d9381e; color: #ffffff; padding: 12px; border: 3px solid #1a237e; }"
                @"</style></head>"
                @"<body><div id='box'><h1>EdenOS WebKit</h1></div></body></html>";

            [wv loadHTMLString:html baseURL:make_url(@"http", @"localhost", 0, @"/render")];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished; }, 10.0);

            WKSnapshotConfiguration *sc = [[WKSnapshotConfiguration alloc] init];
            sc.rect = CGRectMake(0, 0, 320, 200);
            sc.snapshotWidth = @(320);

            __block BOOL snapDone = NO;
            __block NSImage *snapImg = nil;
            __block NSError *snapErr = nil;
            [wv takeSnapshotWithConfiguration:sc completionHandler:^(NSImage *img, NSError *err) {
                snapImg = img;
                snapErr = err;
                snapDone = YES;
            }];
            BOOL okSnap = pump_until(^BOOL{ return snapDone; }, 10.0);

            NSBitmapImageRep *rep = nil;
            if (snapImg) {
                for (id r in snapImg.representations) {
                    if ([r isKindOfClass:[NSBitmapImageRep class]]) {
                        rep = (NSBitmapImageRep *)r;
                        break;
                    }
                }
                if (!rep) {
                    NSData *tiff = [snapImg TIFFRepresentation];
                    if (tiff) rep = [NSBitmapImageRep imageRepWithData:tiff];
                }
            }

            NSInteger pw = rep ? rep.pixelsWide : 0;
            NSInteger ph = rep ? rep.pixelsHigh : 0;
            int distinctBuckets = 0;
            if (rep && pw > 0 && ph > 0 && rep.bitmapData) {
                unsigned char *bytes = rep.bitmapData;
                NSInteger bpr = rep.bytesPerRow;
                NSInteger spp = rep.samplesPerPixel;
                uint32_t seen[64];
                int nSeen = 0;
                for (NSInteger y = 0; y < ph; y += 4) {
                    for (NSInteger x = 0; x < pw; x += 4) {
                        unsigned char *px = bytes + y * bpr + x * spp;
                        uint32_t bucket = ((uint32_t)(px[0] >> 4) << 8) |
                                          ((uint32_t)(px[1] >> 4) << 4) |
                                          ((uint32_t)(px[2] >> 4));
                        int dup = 0;
                        for (int k = 0; k < nSeen; k++) {
                            if (seen[k] == bucket) { dup = 1; break; }
                        }
                        if (!dup && nSeen < 64) {
                            seen[nSeen++] = bucket;
                        }
                    }
                }
                distinctBuckets = nSeen;
            }

            if (okLoad && okSnap && !snapErr && snapImg && pw >= 320 && ph >= 200 && distinctBuckets >= 2) {
                check_pass("SNAPSHOT_RENDER",
                           [NSString stringWithFormat:@"w=%ld h=%ld colors=%d", (long)pw, (long)ph, distinctBuckets]);
            } else {
                check_fail("SNAPSHOT_RENDER",
                           [NSString stringWithFormat:@"okLoad=%d okSnap=%d err=%@ w=%ld h=%ld colors=%d",
                            okLoad, okSnap, snapErr, (long)pw, (long)ph, distinctBuckets]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 7: HTML5_GUMBO_RECOVERY
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 400, 300) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSString *html =
                @"<!doctype html><html><head><title>GumboSpec</title></head><body>"
                @"<div id='g'><p>First<p>Second</div>"
                @"<div id='fmt'><b><i>Both</b>OnlyI</i></div>"
                @"<div id='ent'>A&mdash;B&copy;</div>"
                @"</body></html>";

            [wv loadHTMLString:html baseURL:make_url(@"http", @"localhost", 0, @"/gumbo.html")];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished; }, 10.0);

            NSError *jsErr = nil;
            NSString *res = eval_js_sync(wv,
                @"(function(){"
                @"  var ps = document.querySelectorAll('#g p');"
                @"  var p0 = ps.length > 0 ? ps[0].textContent : '';"
                @"  var p1 = ps.length > 1 ? ps[1].textContent : '';"
                @"  var fmtText = document.getElementById('fmt').textContent;"
                @"  var iCount = document.querySelectorAll('#fmt i').length;"
                @"  var ent = document.getElementById('ent').textContent;"
                @"  var entOK = (ent === 'A\\u2014B\\u00A9') ? '1' : '0';"
                @"  return ps.length + '|' + p0 + '|' + p1 + '|' + fmtText + '|' + (iCount >= 1 ? '1' : '0') + '|' + entOK;"
                @"})()", &jsErr);

            if (okLoad && !jsErr && [res isEqualToString:@"2|First|Second|BothOnlyI|1|1"]) {
                check_pass("HTML5_GUMBO_RECOVERY",
                           [NSString stringWithFormat:@"res=%@", res]);
            } else {
                check_fail("HTML5_GUMBO_RECOVERY",
                           [NSString stringWithFormat:@"okLoad=%d res=%@ err=%@", okLoad, res, jsErr]);
            }
        }

        /* ----------------------------------------------------------------
         * Check 8: CSS3_SPECIFICITY_AND_LAYOUT
         * ---------------------------------------------------------------- */
        {
            WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
            cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            WKWebView *wv = [[WKWebView alloc] initWithFrame:CGRectMake(0, 0, 400, 300) configuration:cfg];
            ProbeNavDelegate *nav = [[ProbeNavDelegate alloc] init];
            wv.navigationDelegate = nav;

            NSString *html =
                @"<!doctype html><html><head><style>"
                @"body { margin: 0; padding: 0; }"
                @"#spec.hi { color: rgb(220, 20, 60); }"
                @".hi { color: rgb(0, 128, 0); }"
                @"p { color: rgb(0, 0, 255); }"
                @"#flex { display: flex; flex-direction: row; width: 300px; }"
                @".fx { width: 100px; height: 40px; }"
                @"table { border-collapse: collapse; }"
                @"td { width: 80px; height: 30px; }"
                @"</style></head><body>"
                @"<p id='spec' class='hi'>Spec</p>"
                @"<div id='flex'><div id='fx1' class='fx'>One</div><div id='fx2' class='fx'>Two</div></div>"
                @"<table><tr><td id='td1'>R1C1</td><td id='td2'>R1C2</td></tr>"
                @"<tr><td id='td3'>R2C1</td><td id='td4'>R2C2</td></tr></table>"
                @"</body></html>";

            [wv loadHTMLString:html baseURL:make_url(@"http", @"localhost", 0, @"/layout.html")];
            BOOL okLoad = pump_until(^BOOL{ return nav.finished; }, 10.0);

            NSError *jsErr = nil;
            NSString *res = eval_js_sync(wv,
                @"(function(){"
                @"  var col = getComputedStyle(document.getElementById('spec')).color;"
                @"  var f1 = document.getElementById('fx1').getBoundingClientRect();"
                @"  var f2 = document.getElementById('fx2').getBoundingClientRect();"
                @"  var t1 = document.getElementById('td1').getBoundingClientRect();"
                @"  var t2 = document.getElementById('td2').getBoundingClientRect();"
                @"  var t3 = document.getElementById('td3').getBoundingClientRect();"
                @"  var flexOK = (f2.left >= f1.left + 80 && Math.abs(f2.top - f1.top) < 5) ? 1 : 0;"
                @"  var tblOK  = (t2.left >= t1.left + 60 && Math.abs(t2.top - t1.top) < 5 && t3.top >= t1.top + 20) ? 1 : 0;"
                @"  return col + '|flex=' + flexOK + '(' + Math.round(f1.left) + ',' + Math.round(f2.left) + ')' + '|tbl=' + tblOK + '(' + Math.round(t1.left) + ',' + Math.round(t2.left) + ',' + Math.round(t3.top) + ')';"
                @"})()", &jsErr);

            BOOL specOK = (!jsErr && [res hasPrefix:@"rgb(220, 20, 60)|flex=1("] &&
                           [res rangeOfString:@"|tbl=1("].location != NSNotFound);
            if (okLoad && specOK) {
                check_pass("CSS3_SPECIFICITY_AND_LAYOUT",
                           [NSString stringWithFormat:@"res=%@", res]);
            } else {
                check_fail("CSS3_SPECIFICITY_AND_LAYOUT",
                           [NSString stringWithFormat:@"okLoad=%d res=%@ err=%@", okLoad, res, jsErr]);
            }
        }

        printf("HB_L4_WEBKIT_PROBE_DONE fails=%d\n", gFails);
        fflush(stdout);
        return (gFails == 0) ? 0 : 1;
        } @catch (NSException *ex) {
            printf("PROBE_FAIL UNCAUGHT_EXCEPTION name=%s reason=%s\n",
                   [[ex name] UTF8String] ?: "(null)",
                   [[ex reason] UTF8String] ?: "(null)");
            fflush(stdout);
            printf("HB_L4_WEBKIT_PROBE_DONE fails=%d\n", gFails + 1);
            fflush(stdout);
            return 1;
        }
    }
}
