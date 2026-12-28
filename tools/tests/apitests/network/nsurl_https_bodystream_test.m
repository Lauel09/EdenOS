/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #206: HTTPS NSURLConnection streams HTTPBodyStream in chunks without
 * loading the whole body, using chunked encoding or an app Content-Length. */
#import <Foundation/Foundation.h>
#include "local_https_server.h"
#include <sys/resource.h>

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface StreamProbeDelegate : NSObject <NSURLConnectionDelegate> {
  @public
    NSMutableData *data;
    int done, failed;
}
@end

@implementation StreamProbeDelegate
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

static uint64_t fnv1a_update(uint64_t h, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t rss_now(void) {
    struct rusage ru;
    memset(&ru, 0, sizeof(ru));
    if (getrusage(RUSAGE_SELF, &ru) != 0)
        return 0;
    return (uint64_t)ru.ru_maxrss;
}

static void run_upload(const char *prefix, const char *path, uint64_t body_size,
                       uint64_t expected_hash, int with_content_length) {
    eden_https_server_t srv;
    if (eden_https_server_start_ex(&srv, EDEN_TEST_CERT_CHAIN_VALID, EDEN_TEST_KEY_CHAIN_VALID, 0,
                                   1, 1) != 0) {
        check(prefix, 0);
        return;
    }
    setenv("EDEN_SSL_CERT_FILE", srv.ca_file, 1);
    NSURL *url =
        [NSURL URLWithString:[NSString stringWithFormat:@"https://127.0.0.1:%u/upload", srv.port]];
    NSMutableURLRequest *req =
        [NSMutableURLRequest requestWithURL:url
                                cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                            timeoutInterval:300.0];
    [req setHTTPMethod:@"POST"];
    [req setValue:@"application/octet-stream" forHTTPHeaderField:@"Content-Type"];
    if (with_content_length) {
        NSString *cl = [NSString stringWithFormat:@"%llu", (unsigned long long)body_size];
        [req setValue:cl forHTTPHeaderField:@"Content-Length"];
    }
    NSInputStream *stream =
        [NSInputStream inputStreamWithFileAtPath:[NSString stringWithUTF8String:path]];
    [req setHTTPBodyStream:stream];

    StreamProbeDelegate *del = [[StreamProbeDelegate alloc] init];
    del->data = [[NSMutableData alloc] init];
    NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                            delegate:del
                                                    startImmediately:NO];
    [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    [conn start];
    for (int i = 0; i < 1200 && !del->done; i++)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    int completed = del->done && !del->failed;
    NSString *resp = [[NSString alloc] initWithData:del->data encoding:NSUTF8StringEncoding];
    int response_ok = resp != nil && [resp isEqualToString:@"OK"];
    [resp release];
    [conn cancel];
    eden_https_server_stop(&srv);

    char name[96];
    snprintf(name, sizeof(name), "%s_request_completed", prefix);
    check(name, completed);
    snprintf(name, sizeof(name), "%s_response_ok", prefix);
    check(name, response_ok);
    snprintf(name, sizeof(name), "%s_transfer_mode", prefix);
    if (with_content_length) {
        check(name, srv.sink_had_content_length && !srv.sink_chunked &&
                        srv.sink_content_length == body_size);
    } else {
        check(name, srv.sink_chunked && !srv.sink_had_content_length);
    }
    snprintf(name, sizeof(name), "%s_body_length", prefix);
    check(name, srv.sink_bytes == body_size);
    snprintf(name, sizeof(name), "%s_body_checksum", prefix);
    check(name, srv.sink_hash == expected_hash);

    [del->data release];
    [del release];
}

int main(void) {
    @autoreleasepool {
        const uint64_t body_size = 200ULL * 1024ULL * 1024ULL;
        const size_t block_size = 65536;
        uint8_t *block = (uint8_t *)malloc(block_size);
        uint64_t expected_hash = 1469598103934665603ULL;
        char path[256];
        snprintf(path, sizeof(path), "/tmp/eden-bodystream-%d.bin", (int)getpid());
        if (!block) {
            printf("FAIL block_alloc\nFAILS=1\nNET-HTTPS-BODYSTREAM-PROBE-DONE\n");
            return 1;
        }
        for (size_t i = 0; i < block_size; i++)
            block[i] = (uint8_t)((i * 31 + (i >> 8) + 7) & 0xff);
        FILE *f = fopen(path, "wb");
        uint64_t written = 0;
        while (f && written < body_size) {
            size_t take =
                (size_t)((body_size - written < block_size) ? (body_size - written) : block_size);
            if (fwrite(block, 1, take, f) != take)
                break;
            expected_hash = fnv1a_update(expected_hash, block, take);
            written += take;
        }
        if (f)
            fclose(f);
        free(block);
        check("payload_written", written == body_size);

        uint64_t base_rss = rss_now();
        run_upload("chunked", path, body_size, expected_hash, 0);
        run_upload("content_length", path, body_size, expected_hash, 1);
        uint64_t peak_rss = rss_now();
        uint64_t delta = peak_rss > base_rss ? peak_rss - base_rss : 0;
        printf("RSS_BASE_BYTES=%llu\nRSS_PEAK_BYTES=%llu\nRSS_DELTA_BYTES=%llu\n",
               (unsigned long long)base_rss, (unsigned long long)peak_rss,
               (unsigned long long)delta);
        check("upload_peak_rss_flat", base_rss > 0 && delta < 64ULL * 1024ULL * 1024ULL);

        unlink(path);
        printf("CHECKS=%d\nFAILS=%d\nNET-HTTPS-BODYSTREAM-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
