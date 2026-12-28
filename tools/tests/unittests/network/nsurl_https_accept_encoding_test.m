/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #405 follow-up: EdenOS filters outgoing Accept-Encoding to encodings the
 * HTTPS bridge can decode; macOS forwards the app-set header verbatim. */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include "../../apitests/network/local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface AcceptEncodingDelegate : NSObject <NSURLConnectionDelegate> {
  @public
    NSMutableData *data;
    int done, failed;
}
@end

@implementation AcceptEncodingDelegate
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

int main(void) {
    @autoreleasepool {
        int isEden = objc_getClass("EdenHTTPSURLProtocol") != NULL;
        const char *body = "plain-response";
        NSMutableData *resp = [NSMutableData data];
        char hdr[256];
        int hn = snprintf(hdr, sizeof(hdr),
                          "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                          "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                          strlen(body));
        [resp appendBytes:hdr length:(NSUInteger)hn];
        [resp appendBytes:body length:strlen(body)];
        eden_https_server_t srv;
        int started = eden_https_server_start_raw(
                          &srv, EDEN_TEST_CERT_CHAIN_VALID, EDEN_TEST_KEY_CHAIN_VALID,
                          (const uint8_t *)[resp bytes], (size_t)[resp length], 0, 0, 0) == 0;
        check("server_started", started);
        if (!started) {
            printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-ACCEPT-ENCODING-PROBE-DONE\n", g_checks,
                   g_fails);
            return 1;
        }
        setenv("EDEN_SSL_CERT_FILE", srv.ca_file, 1);
        NSURL *url = [NSURL
            URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/encoding", srv.port]];
        NSMutableURLRequest *req =
            [NSMutableURLRequest requestWithURL:url
                                    cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                timeoutInterval:5.0];
        [req setValue:@"gzip, br, x-weird, deflate, identity"
            forHTTPHeaderField:@"Accept-Encoding"];
        AcceptEncodingDelegate *del = [[AcceptEncodingDelegate alloc] init];
        del->data = [[NSMutableData alloc] init];
        NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                delegate:del
                                                        startImmediately:NO];
        [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [conn start];
        for (int i = 0; i < 200 && !del->done; i++) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
        check("request_completed", del->done && !del->failed);
        check("response_body", [del->data length] == strlen(body) &&
                                   memcmp([del->data bytes], body, strlen(body)) == 0);
        [conn cancel];

        const char *ae = NULL;
        size_t ae_len = 0;
        const char *p = srv.req_headers;
        while (p && *p) {
            const char *eol = strstr(p, "\r\n");
            size_t llen = eol ? (size_t)(eol - p) : strlen(p);
            if (llen > 15 && strncasecmp(p, "Accept-Encoding:", 16) == 0) {
                ae = p + 16;
                ae_len = llen - 16;
                break;
            }
            if (!eol)
                break;
            p = eol + 2;
        }
        int has_gzip = 0, has_deflate = 0, has_identity = 0;
        int has_br = 0, has_xweird = 0;
        size_t i = 0;
        while (ae && i < ae_len) {
            while (i < ae_len && (ae[i] == ' ' || ae[i] == '\t' || ae[i] == ','))
                i++;
            size_t start = i;
            while (i < ae_len && ae[i] != ',')
                i++;
            size_t end = i;
            while (start < end && (ae[start] == ' ' || ae[start] == '\t'))
                start++;
            while (end > start && (ae[end - 1] == ' ' || ae[end - 1] == '\t'))
                end--;
            size_t tlen = end - start;
            if (tlen == 4 && strncasecmp(ae + start, "gzip", 4) == 0)
                has_gzip = 1;
            else if (tlen == 7 && strncasecmp(ae + start, "deflate", 7) == 0)
                has_deflate = 1;
            else if (tlen == 8 && strncasecmp(ae + start, "identity", 8) == 0)
                has_identity = 1;
            else if (tlen == 2 && strncasecmp(ae + start, "br", 2) == 0)
                has_br = 1;
            else if (tlen == 7 && strncasecmp(ae + start, "x-weird", 7) == 0)
                has_xweird = 1;
        }
        check("accept_encoding_present", ae != NULL);
        /* Only EdenOS filters the header; macOS forwards it verbatim, so this
         * extra check is emitted on EdenOS alone. */
        if (isEden) {
            int filtered = has_gzip && has_deflate && has_identity && !has_br && !has_xweird;
            check("accept_encoding_filters_unsupported", filtered);
        }
        eden_https_server_stop(&srv);
        [del->data release];
        [del release];
        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-ACCEPT-ENCODING-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
