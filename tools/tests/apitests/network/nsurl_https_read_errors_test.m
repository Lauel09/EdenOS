/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #405 follow-up: HTTPS read loop reports timeout and lost-connection
 * errors instead of returning a truncated partial body. */
#import <Foundation/Foundation.h>
#include "local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface ReadErrorProbeDelegate : NSObject <NSURLConnectionDelegate> {
  @public
    NSMutableData *data;
    int done, failed;
    long errorCode;
    int errorIsNSURLError;
}
@end

@implementation ReadErrorProbeDelegate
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
    failed = 1;
    done = 1;
    errorCode = (long)[e code];
    errorIsNSURLError = [[e domain] isEqualToString:NSURLErrorDomain] ? 1 : 0;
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
    int done, failed, error_is_nsurl, body_ok;
    long error_code;
    size_t body_len;
} read_error_result_t;

static read_error_result_t run_raw(NSData *response, size_t prefix, int pause_ms, int truncate,
                                   double timeout, const char *expected, size_t expected_len) {
    read_error_result_t res;
    memset(&res, 0, sizeof(res));
    eden_https_server_t srv;
    if (eden_https_server_start_raw(&srv, EDEN_TEST_CERT_CHAIN_VALID, EDEN_TEST_KEY_CHAIN_VALID,
                                    (const uint8_t *)[response bytes], (size_t)[response length],
                                    prefix, pause_ms, truncate) != 0) {
        res.done = 1;
        res.failed = 1;
        res.error_code = -9999;
        return res;
    }
    setenv("EDEN_SSL_CERT_FILE", srv.ca_file, 1);
    NSURL *url = [NSURL
        URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/read-error", srv.port]];
    NSMutableURLRequest *req =
        [NSMutableURLRequest requestWithURL:url
                                cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                            timeoutInterval:timeout];
    ReadErrorProbeDelegate *del = [[ReadErrorProbeDelegate alloc] init];
    del->data = [[NSMutableData alloc] init];
    NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                            delegate:del
                                                    startImmediately:NO];
    [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    [conn start];
    for (int i = 0; i < 400 && !del->done; i++) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    }
    res.done = del->done;
    res.failed = del->failed;
    res.error_code = del->errorCode;
    res.error_is_nsurl = del->errorIsNSURLError;
    res.body_len = (size_t)[del->data length];
    if (expected) {
        res.body_ok = !del->failed && res.body_len == expected_len &&
                      memcmp([del->data bytes], expected, expected_len) == 0;
    }
    [conn cancel];
    eden_https_server_stop(&srv);
    [del->data release];
    [del release];
    return res;
}

int main(void) {
    @autoreleasepool {
        char hdr[256];
        char body[200];
        memset(body, 'A', sizeof(body));
        int hn = snprintf(hdr, sizeof(hdr),
                          "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                          "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                          sizeof(body));
        NSMutableData *half = [NSMutableData data];
        [half appendBytes:hdr length:(NSUInteger)hn];
        [half appendBytes:body length:sizeof(body)];
        size_t part = (size_t)hn + sizeof(body) / 2;

        read_error_result_t r = run_raw(half, part, 2000, 0, 0.5, NULL, 0);
        check("stall_half_failed", r.done && r.failed);
        check("stall_half_error_code", r.failed && r.error_is_nsurl && r.error_code == -1001);
        check("stall_half_no_partial", r.body_len == 0);

        r = run_raw(half, part, 0, 1, 5.0, NULL, 0);
        check("disconnect_half_failed", r.done && r.failed);
        check("disconnect_half_error_code", r.failed && r.error_is_nsurl && r.error_code == -1005);
        check("disconnect_half_no_partial", r.body_len == 0);

        const char *missing = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                              "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
                              "20\r\n0123456789abcdef0123456789abcdef\r\n";
        NSData *missing_data = [NSData dataWithBytes:missing length:strlen(missing)];
        r = run_raw(missing_data, 0, 0, 1, 5.0, NULL, 0);
        check("missing_final_chunk_failed", r.done && r.failed);
        check("missing_final_chunk_error_code",
              r.failed && r.error_is_nsurl && r.error_code == -1005);
        check("missing_final_chunk_no_partial", r.body_len == 0);

        const char *close_body = "close-delimited-body";
        char close_resp[512];
        int cn = snprintf(close_resp, sizeof(close_resp),
                          "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                          "Connection: close\r\n\r\n%s",
                          close_body);
        NSData *close_data = [NSData dataWithBytes:close_resp length:(NSUInteger)cn];
        r = run_raw(close_data, 0, 0, 0, 5.0, close_body, strlen(close_body));
        check("close_delimited_completed", r.done && !r.failed);
        check("close_delimited_body", r.body_ok);

        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-READ-ERRORS-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
