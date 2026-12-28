/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #205: HTTPS NSURLConnection and NSURLSession requests keep app headers,
 * session configuration headers, and cookie-store cookies. */
#import <Foundation/Foundation.h>
#include "local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface HeaderProbeDelegate : NSObject <NSURLConnectionDelegate, NSURLSessionDelegate> {
  @public
    NSMutableData *connData;
    int connDone, connFailed;
    int sessDone, sessFailed;
    NSMutableData *sessData;
}
@end

@implementation HeaderProbeDelegate
- (void)connection:(NSURLConnection *)c didReceiveData:(NSData *)d {
    (void)c;
    [connData appendData:d];
}
- (void)connectionDidFinishLoading:(NSURLConnection *)c {
    (void)c;
    connDone = 1;
}
- (void)connection:(NSURLConnection *)c didFailWithError:(NSError *)e {
    (void)c;
    (void)e;
    connFailed = 1;
    connDone = 1;
}
- (void)connection:(NSURLConnection *)c
    willSendRequestForAuthenticationChallenge:(NSURLAuthenticationChallenge *)ch {
    (void)c;
    SecTrustRef trust = [[ch protectionSpace] serverTrust];
    NSURLCredential *cred = trust ? [NSURLCredential credentialForTrust:trust] : nil;
    [[ch sender] useCredential:cred forAuthenticationChallenge:ch];
}
- (void)URLSession:(NSURLSession *)s
    didReceiveChallenge:(NSURLAuthenticationChallenge *)ch
      completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))h {
    (void)s;
    SecTrustRef trust = [[ch protectionSpace] serverTrust];
    NSURLCredential *cred = trust ? [NSURLCredential credentialForTrust:trust] : nil;
    h(NSURLSessionAuthChallengeUseCredential, cred);
}
@end

static int body_has(NSData *data, NSString *needle) {
    if (!data || !needle)
        return 0;
    NSString *s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (!s)
        s = [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
    BOOL found =
        s && [s rangeOfString:needle options:NSCaseInsensitiveSearch].location != NSNotFound;
    [s release];
    return found ? 1 : 0;
}

static int header_count(NSData *data, NSString *name) {
    if (!data || !name)
        return 0;
    const char *p = (const char *)[data bytes];
    size_t n = (size_t)[data length];
    size_t hdr_end = n;
    for (size_t i = 0; i + 3 < n; i++) {
        if (p[i] == '\r' && p[i + 1] == '\n' && p[i + 2] == '\r' && p[i + 3] == '\n') {
            hdr_end = i;
            break;
        }
    }
    const char *ns = [name UTF8String];
    if (!ns)
        return 0;
    size_t nl = strlen(ns);
    int count = 0;
    size_t pos = 0;
    while (pos < hdr_end) {
        size_t line_end = pos;
        while (line_end + 1 < hdr_end && !(p[line_end] == '\r' && p[line_end + 1] == '\n'))
            line_end++;
        size_t line_len = line_end - pos;
        if (line_len > nl && strncasecmp(p + pos, ns, nl) == 0 && p[pos + nl] == ':')
            count++;
        if (line_end + 1 >= hdr_end)
            break;
        pos = line_end + 2;
    }
    return count;
}

int main(void) {
    @autoreleasepool {
        eden_https_server_t srv;
        if (eden_https_server_start(&srv, EDEN_TEST_CERT_VALID, EDEN_TEST_KEY_VALID, 0, 0) != 0) {
            printf("FAIL server_start\nFAILS=1\nNET-HTTPS-HEADERS-PROBE-DONE\n");
            return 1;
        }
        setenv("EDEN_SSL_CERT_FILE", srv.cert_file, 1);
        NSString *urlStr = [NSString stringWithFormat:@"https://127.0.0.1:%u/headers", srv.port];
        NSURL *url = [NSURL URLWithString:urlStr];

        NSDictionary *cookieProps = [NSDictionary
            dictionaryWithObjectsAndKeys:@"edencookie", NSHTTPCookieName, @"cookie123",
                                         NSHTTPCookieValue, @"127.0.0.1", NSHTTPCookieDomain, @"/",
                                         NSHTTPCookiePath, @"0", NSHTTPCookieVersion, nil];
        NSHTTPCookie *cookie = [NSHTTPCookie cookieWithProperties:cookieProps];
        check("cookie_created", cookie != nil);
        if (cookie)
            [[NSHTTPCookieStorage sharedHTTPCookieStorage] setCookie:cookie];

        /* NSURLConnection path (EdenHTTPSURLProtocol). */
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:url];
        [req setValue:@"Bearer secret-123" forHTTPHeaderField:@"Authorization"];
        [req setValue:@"header-val" forHTTPHeaderField:@"X-Test"];
        [req setValue:@"application/json" forHTTPHeaderField:@"Accept"];
        [req setValue:@"text/plain" forHTTPHeaderField:@"Content-Type"];
        [req setValue:@"EdenHeaderProbe/1.0" forHTTPHeaderField:@"User-Agent"];
        [req setValue:@"bad\r\nX-Injected: yes" forHTTPHeaderField:@"X-Bad"];
        HeaderProbeDelegate *del = [[HeaderProbeDelegate alloc] init];
        del->connData = [[NSMutableData alloc] init];
        NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                delegate:del
                                                        startImmediately:NO];
        [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [conn start];
        for (int i = 0; i < 200 && !del->connDone; i++)
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("connection_completed", del->connDone && !del->connFailed);
        check("connection_authorization",
              body_has(del->connData, @"Authorization: Bearer secret-123"));
        check("connection_xtest", body_has(del->connData, @"X-Test: header-val"));
        check("connection_accept", body_has(del->connData, @"Accept: application/json"));
        check("connection_content_type", body_has(del->connData, @"Content-Type: text/plain"));
        check("connection_user_agent", body_has(del->connData, @"User-Agent: EdenHeaderProbe/1.0"));
        check("connection_cookie", body_has(del->connData, @"Cookie: edencookie=cookie123"));
        check("connection_bad_header_dropped", !body_has(del->connData, @"X-Bad:"));
        check("connection_bad_header_not_injected", !body_has(del->connData, @"X-Injected:"));
        check("connection_authorization_once", header_count(del->connData, @"Authorization") == 1);
        check("connection_xtest_once", header_count(del->connData, @"X-Test") == 1);
        check("connection_accept_once", header_count(del->connData, @"Accept") == 1);
        check("connection_content_type_once", header_count(del->connData, @"Content-Type") == 1);
        check("connection_user_agent_once", header_count(del->connData, @"User-Agent") == 1);
        check("connection_cookie_once", header_count(del->connData, @"Cookie") == 1);
        [conn cancel];

        /* A request without User-Agent gets exactly one default header. */
        NSMutableURLRequest *dreq = [NSMutableURLRequest requestWithURL:url];
        HeaderProbeDelegate *ddel = [[HeaderProbeDelegate alloc] init];
        ddel->connData = [[NSMutableData alloc] init];
        NSURLConnection *dconn = [[NSURLConnection alloc] initWithRequest:dreq
                                                                 delegate:ddel
                                                         startImmediately:NO];
        [dconn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [dconn start];
        for (int i = 0; i < 200 && !ddel->connDone; i++)
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("default_user_agent_once", ddel->connDone && !ddel->connFailed &&
                                             header_count(ddel->connData, @"User-Agent") == 1);
        [dconn cancel];
        [ddel->connData release];
        [ddel release];

        /* NSURLSession path with configuration headers and cookie store. */
        NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.HTTPAdditionalHeaders = [NSDictionary dictionaryWithObject:@"session-val"
                                                                forKey:@"X-Session"];
        cfg.HTTPCookieStorage = [NSHTTPCookieStorage sharedHTTPCookieStorage];
        NSMutableURLRequest *sreq = [NSMutableURLRequest requestWithURL:url];
        [sreq setValue:@"Bearer session-secret" forHTTPHeaderField:@"Authorization"];
        [sreq setValue:@"session-test" forHTTPHeaderField:@"X-Test"];
        [sreq setValue:@"EdenSessionProbe/1.0" forHTTPHeaderField:@"User-Agent"];
        HeaderProbeDelegate *sdel = [[HeaderProbeDelegate alloc] init];
        sdel->sessData = [[NSMutableData alloc] init];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:cfg
                                                              delegate:sdel
                                                         delegateQueue:nil];
        NSURLSessionDataTask *task =
            [session dataTaskWithRequest:sreq
                       completionHandler:^(NSData *d, NSURLResponse *r, NSError *e) {
                           (void)r;
                           if (d)
                               [sdel->sessData appendData:d];
                           if (e)
                               sdel->sessFailed = 1;
                           sdel->sessDone = 1;
                       }];
        [task resume];
        for (int i = 0; i < 200 && !sdel->sessDone; i++)
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("session_completed", sdel->sessDone && !sdel->sessFailed);
        check("session_extra_header", body_has(sdel->sessData, @"X-Session: session-val"));
        check("session_authorization",
              body_has(sdel->sessData, @"Authorization: Bearer session-secret"));
        check("session_xtest", body_has(sdel->sessData, @"X-Test: session-test"));
        check("session_cookie", body_has(sdel->sessData, @"Cookie: edencookie=cookie123"));
        check("session_extra_header_once", header_count(sdel->sessData, @"X-Session") == 1);
        check("session_authorization_once", header_count(sdel->sessData, @"Authorization") == 1);
        check("session_xtest_once", header_count(sdel->sessData, @"X-Test") == 1);
        check("session_cookie_once", header_count(sdel->sessData, @"Cookie") == 1);
        check("session_user_agent_once", header_count(sdel->sessData, @"User-Agent") == 1);
        [session invalidateAndCancel];
        [session release];
        [del->connData release];
        [del release];
        [sdel->sessData release];
        [sdel release];
        eden_https_server_stop(&srv);
        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-HEADERS-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
