/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #207: NSURLConnection honours timeoutInterval values above 120 seconds. */
#import <Foundation/Foundation.h>
#include "local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface TimeoutProbeDelegate : NSObject <NSURLConnectionDelegate> {
  @public
    NSMutableData *data;
    int done, failed;
}
@end

@implementation TimeoutProbeDelegate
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
        eden_https_server_t srv;
        if (eden_https_server_start(&srv, EDEN_TEST_CERT_VALID, EDEN_TEST_KEY_VALID, 31500, 1) !=
            0) {
            printf("FAIL server_start\nFAILS=1\nNET-HTTPS-TIMEOUT-PROBE-DONE\n");
            return 1;
        }
        setenv("EDEN_SSL_CERT_FILE", srv.cert_file, 1);
        NSURL *url = [NSURL
            URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/slow", srv.port]];
        NSMutableURLRequest *req =
            [NSMutableURLRequest requestWithURL:url
                                    cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                timeoutInterval:300.0];
        TimeoutProbeDelegate *del = [[TimeoutProbeDelegate alloc] init];
        del->data = [[NSMutableData alloc] init];
        NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                delegate:del
                                                        startImmediately:NO];
        [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [conn start];
        for (int i = 0; i < 900 && !del->done; i++)
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("slow_request_completed", del->done && !del->failed);
        NSString *slow_body = [[NSString alloc] initWithData:del->data
                                                    encoding:NSUTF8StringEncoding];
        check("slow_request_body_ok", slow_body != nil && [slow_body isEqualToString:@"OK"]);
        [slow_body release];
        [conn cancel];
        [del->data release];
        [del release];
        eden_https_server_stop(&srv);

        eden_https_server_t fast;
        if (eden_https_server_start(&fast, EDEN_TEST_CERT_VALID, EDEN_TEST_KEY_VALID, 0, 1) != 0) {
            check("huge_timeout_completed", 0);
        } else {
            setenv("EDEN_SSL_CERT_FILE", fast.cert_file, 1);
            NSURL *fastUrl = [NSURL
                URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/fast", fast.port]];
            NSMutableURLRequest *fastReq =
                [NSMutableURLRequest requestWithURL:fastUrl
                                        cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                    timeoutInterval:1000000000000000.0];
            TimeoutProbeDelegate *fastDel = [[TimeoutProbeDelegate alloc] init];
            fastDel->data = [[NSMutableData alloc] init];
            NSURLConnection *fastConn = [[NSURLConnection alloc] initWithRequest:fastReq
                                                                        delegate:fastDel
                                                                startImmediately:NO];
            [fastConn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
            [fastConn start];
            for (int i = 0; i < 200 && !fastDel->done; i++)
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            check("huge_timeout_completed", fastDel->done && !fastDel->failed);
            [fastConn cancel];
            [fastDel->data release];
            [fastDel release];
            eden_https_server_stop(&fast);
        }
        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-TIMEOUT-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
