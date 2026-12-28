/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #405 follow-up: HTTPS response framing for bodyless replies, interim
 * 1xx replies, and complete bodies on connections the server keeps open. */
#import <Foundation/Foundation.h>
#include "local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface FramingProbeDelegate : NSObject <NSURLConnectionDelegate> {
  @public
    NSMutableData *data;
    int done, failed;
    long status;
}
@end

@implementation FramingProbeDelegate
- (void)connection:(NSURLConnection *)c didReceiveResponse:(NSURLResponse *)r {
    (void)c;
    if ([r isKindOfClass:[NSHTTPURLResponse class]])
        status = (long)[(NSHTTPURLResponse *)r statusCode];
}
- (void)connection:(NSURLConnection *)c didReceiveData:(NSData *)d {
    (void)c;
    [data appendData:d];
}
- (void)connectionDidFinishLoading:(NSURLConnection *)c {
    (void)c;
    done = 1;
}
- (void)connection:(NSURLConnection *)c didFailWithError:(NSError *)e {
    (void)c;
    (void)e;
    failed = 1;
    done = 1;
}
- (void)connection:(NSURLConnection *)c
    willSendRequestForAuthenticationChallenge:(NSURLAuthenticationChallenge *)ch {
    (void)c;
    SecTrustRef trust = [[ch protectionSpace] serverTrust];
    NSURLCredential *cred = trust ? [NSURLCredential credentialForTrust:trust] : nil;
    [[ch sender] useCredential:cred forAuthenticationChallenge:ch];
}
@end

typedef struct {
    int done, failed, body_ok, body_empty;
    long status;
    size_t body_len;
    double elapsed;
} framing_result_t;

static framing_result_t run_case(const char *method, const char *response, size_t response_len,
                                 size_t prefix_len, int pause_ms, int truncate, double timeout,
                                 const char *expected, size_t expected_len) {
    framing_result_t res;
    memset(&res, 0, sizeof(res));
    eden_https_server_t srv;
    if (eden_https_server_start_raw(&srv, EDEN_TEST_CERT_CHAIN_VALID, EDEN_TEST_KEY_CHAIN_VALID,
                                    (const uint8_t *)response, response_len, prefix_len, pause_ms,
                                    truncate) != 0) {
        res.done = 1;
        res.failed = 1;
        return res;
    }
    setenv("EDEN_SSL_CERT_FILE", srv.ca_file, 1);
    NSURL *url =
        [NSURL URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/framing", srv.port]];
    NSMutableURLRequest *req =
        [NSMutableURLRequest requestWithURL:url
                                cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                            timeoutInterval:timeout];
    if (method)
        [req setHTTPMethod:[NSString stringWithUTF8String:method]];
    FramingProbeDelegate *del = [[FramingProbeDelegate alloc] init];
    del->data = [[NSMutableData alloc] init];
    NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                            delegate:del
                                                    startImmediately:NO];
    [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    double t0 = [NSDate timeIntervalSinceReferenceDate];
    [conn start];
    for (int i = 0; i < 400 && !del->done; i++) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    }
    double t1 = [NSDate timeIntervalSinceReferenceDate];
    res.done = del->done;
    res.failed = del->failed;
    res.status = del->status;
    res.elapsed = t1 - t0;
    res.body_len = (size_t)[del->data length];
    res.body_empty = !del->failed && res.body_len == 0;
    res.body_ok = !del->failed && res.body_len == expected_len &&
                  (expected_len == 0 || memcmp([del->data bytes], expected, expected_len) == 0);
    [conn cancel];
    eden_https_server_stop(&srv);
    [del->data release];
    [del release];
    return res;
}

static void check_no_body(const char *prefix, framing_result_t r, long status) {
    char name[96];
    snprintf(name, sizeof(name), "%s_completed", prefix);
    check(name, r.done && !r.failed);
    snprintf(name, sizeof(name), "%s_status", prefix);
    check(name, r.status == status);
    snprintf(name, sizeof(name), "%s_empty_body", prefix);
    check(name, r.body_empty);
}

int main(void) {
    @autoreleasepool {
        const char *head_plain = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                 "Content-Length: 11\r\nConnection: close\r\n\r\n";
        framing_result_t r =
            run_case("HEAD", head_plain, strlen(head_plain), 0, 0, 0, 5.0, NULL, 0);
        check_no_body("head_plain", r, 200);

        const char *head_gzip = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                "Content-Encoding: gzip\r\nContent-Length: 57\r\n"
                                "Connection: close\r\n\r\n";
        r = run_case("HEAD", head_gzip, strlen(head_gzip), 0, 0, 0, 5.0, NULL, 0);
        check_no_body("head_gzip", r, 200);

        const char *head_chunked = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                   "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
        r = run_case("HEAD", head_chunked, strlen(head_chunked), 0, 0, 0, 5.0, NULL, 0);
        check_no_body("head_chunked", r, 200);

        const char *no_content = "HTTP/1.1 204 No Content\r\nContent-Length: 5\r\n"
                                 "Connection: close\r\n\r\n";
        r = run_case(NULL, no_content, strlen(no_content), 0, 0, 0, 5.0, NULL, 0);
        check_no_body("status_204", r, 204);

        const char *not_modified = "HTTP/1.1 304 Not Modified\r\nContent-Length: 5\r\n"
                                   "Connection: close\r\n\r\n";
        r = run_case(NULL, not_modified, strlen(not_modified), 0, 0, 0, 5.0, NULL, 0);
        check_no_body("status_304", r, 304);

        const char *continue_then_ok =
            "HTTP/1.1 100 Continue\r\n\r\n"
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\n"
            "Connection: close\r\n\r\nOK";
        r = run_case(NULL, continue_then_ok, strlen(continue_then_ok), 0, 0, 0, 5.0, "OK", 2);
        check("continue_then_200_completed", r.done && !r.failed);
        check("continue_then_200_status", r.status == 200);
        check("continue_then_200_body", r.body_ok);

        const char *open_cl_body = "OK";
        const char *open_cl = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                              "Content-Length: 2\r\nConnection: keep-alive\r\n\r\nOK";
        r = run_case(NULL, open_cl, strlen(open_cl), strlen(open_cl), 5000, 0, 8.0, open_cl_body,
                     2);
        check("open_content_length_completed", r.done && !r.failed);
        check("open_content_length_body", r.body_ok);
        check("open_content_length_fast", r.elapsed < 3.0);

        const char *open_chunked_body = "OK";
        const char *open_chunked = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                                   "Transfer-Encoding: chunked\r\nConnection: keep-alive\r\n\r\n"
                                   "2\r\nOK\r\n0\r\nX-Trailer: done\r\n\r\n";
        r = run_case(NULL, open_chunked, strlen(open_chunked), strlen(open_chunked), 5000, 0, 8.0,
                     open_chunked_body, 2);
        check("open_chunked_completed", r.done && !r.failed);
        check("open_chunked_body", r.body_ok);
        check("open_chunked_fast", r.elapsed < 3.0);

        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-FRAMING-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
