/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <Security/SecureTransport.h>
#import <Security/SecTrust.h>
#import <dispatch/dispatch.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

static void record(const char *name, BOOL ok, const char *detail) {
    if (ok) g_pass++; else g_fail++;
    printf("HB_L3_TLS_%s %s (%s)\n", ok ? "PASS" : "FAIL", name, detail ? detail : "");
    fflush(stdout);
}

static OSStatus probe_read(SSLConnectionRef conn, void *data, size_t *len) {
    int fd = (int)(intptr_t)conn;
    size_t want = *len, done = 0;
    uint8_t *dst = (uint8_t *)data;
    while (done < want) {
        ssize_t r = read(fd, dst + done, want - done);
        if (r > 0) { done += (size_t)r; continue; }
        if (r == 0) { *len = done; return done ? 0 : errSSLClosedGraceful; }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            struct pollfd p = { fd, POLLIN, 0 };
            if (poll(&p, 1, 15000) > 0) continue;
        }
        *len = done;
        return errSSLClosedAbort;
    }
    *len = done;
    return 0;
}

static OSStatus probe_write(SSLConnectionRef conn, const void *data, size_t *len) {
    int fd = (int)(intptr_t)conn;
    size_t want = *len, done = 0;
    const uint8_t *src = (const uint8_t *)data;
    while (done < want) {
        ssize_t w = write(fd, src + done, want - done);
        if (w > 0) { done += (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd p = { fd, POLLOUT, 0 };
            if (poll(&p, 1, 15000) > 0) continue;
        }
        *len = done;
        return errSSLClosedAbort;
    }
    *len = done;
    return 0;
}

static void test_direct_tls13(void) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    int fd = -1, gerr = getaddrinfo("example.com", "443", &hints, &res);
    int cerr = 0;
    if (gerr == 0 && res != NULL) {
        fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (fd >= 0) {
            int fl = fcntl(fd, F_GETFL, 0);
            if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
            int rc = connect(fd, res->ai_addr, res->ai_addrlen);
            if (rc != 0 && errno == EINPROGRESS) {
                struct pollfd p = { fd, POLLOUT, 0 };
                int pr = poll(&p, 1, 10000);
                int soe = 0; socklen_t sl = sizeof(soe);
                if (pr > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &soe, &sl) == 0 && soe == 0)
                    rc = 0;
                else
                    cerr = (pr <= 0) ? ETIMEDOUT : soe;
            } else if (rc != 0) {
                cerr = errno;
            }
            if (fl >= 0) fcntl(fd, F_SETFL, fl);
            if (rc != 0) { close(fd); fd = -1; }
        }
        freeaddrinfo(res);
    }
    if (fd < 0) {
        char det[96];
        snprintf(det, sizeof(det), "connect example.com:443 failed gerr=%d cerr=%d", gerr, cerr);
        record("TLS13-DIRECT", NO, det);
        return;
    }
    SSLContextRef ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    SSLSetIOFuncs(ctx, probe_read, probe_write);
    SSLSetConnection(ctx, (SSLConnectionRef)(intptr_t)fd);
    SSLSetPeerDomainName(ctx, "example.com", strlen("example.com"));
    OSStatus hs = SSLHandshake(ctx);
    SSLProtocol ver = kSSLProtocolUnknown;
    SSLGetNegotiatedProtocolVersion(ctx, &ver);
    SecTrustRef trust = NULL;
    BOOL trustOK = NO;
    if (hs == 0 && SSLCopyPeerTrust(ctx, &trust) == 0 && trust != NULL) {
        CFErrorRef err = NULL;
        trustOK = SecTrustEvaluateWithError(trust, &err) ? YES : NO;
        if (err) CFRelease(err);
        CFRelease(trust);
    }
    SSLClose(ctx);
    SSLDisposeContext(ctx);
    close(fd);
    char det[128];
    snprintf(det, sizeof(det), "hs=%d proto=%d trust=%d", (int)hs, (int)ver, (int)trustOK);
    record("TLS13-DIRECT", hs == 0 && ver == kTLSProtocol13 && trustOK, det);
}

static SecCertificateRef load_der_cert(const char *path) {
    NSData *d = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:path]];
    if (!d || [d length] == 0) return NULL;
    return SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)d);
}

static void test_sectrust_certs(const char *certDir) {
    char pCA[256], pValid[256], pWrong[256], pSelf[256];
    snprintf(pCA, sizeof(pCA), "%s/ca.der", certDir);
    snprintf(pValid, sizeof(pValid), "%s/valid.der", certDir);
    snprintf(pWrong, sizeof(pWrong), "%s/wronghost.der", certDir);
    snprintf(pSelf, sizeof(pSelf), "%s/selfsigned.der", certDir);

    SecCertificateRef cCA = load_der_cert(pCA);
    SecCertificateRef cValid = load_der_cert(pValid);
    SecCertificateRef cWrong = load_der_cert(pWrong);
    SecCertificateRef cSelf = load_der_cert(pSelf);

    /* 1. Valid CA-signed cert -> PASS */
    {
        BOOL ok = NO;
        long code = 0;
        if (cCA && cValid) {
            SecPolicyRef pol = SecPolicyCreateSSL(true, CFSTR("localhost"));
            CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cValid}, 1, &kCFTypeArrayCallBacks);
            CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cCA}, 1, &kCFTypeArrayCallBacks);
            SecTrustRef tr = NULL;
            if (SecTrustCreateWithCertificates(certs, pol, &tr) == 0 && tr) {
                SecTrustSetAnchorCertificates(tr, anchors);
                SecTrustSetAnchorCertificatesOnly(tr, true);
                CFErrorRef err = NULL;
                ok = SecTrustEvaluateWithError(tr, &err) ? YES : NO;
                if (err) { code = (long)CFErrorGetCode(err); CFRelease(err); }
                CFRelease(tr);
            }
            if (certs) CFRelease(certs);
            if (anchors) CFRelease(anchors);
            if (pol) CFRelease(pol);
        }
        char det[96];
        snprintf(det, sizeof(det), "ok=%d err=%ld", (int)ok, code);
        record("SECTRUST-VALID", ok, det);
    }

    /* 2. Self-signed cert against default /etc/ssl/cert.pem -> REJECT */
    {
        BOOL rejected = NO;
        long code = 0;
        if (cSelf) {
            SecPolicyRef pol = SecPolicyCreateSSL(true, CFSTR("localhost"));
            CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cSelf}, 1, &kCFTypeArrayCallBacks);
            SecTrustRef tr = NULL;
            if (SecTrustCreateWithCertificates(certs, pol, &tr) == 0 && tr) {
                CFErrorRef err = NULL;
                bool res = SecTrustEvaluateWithError(tr, &err);
                if (!res && err != NULL) {
                    rejected = YES;
                    code = (long)CFErrorGetCode(err);
                }
                if (err) CFRelease(err);
                CFRelease(tr);
            }
            if (certs) CFRelease(certs);
            if (pol) CFRelease(pol);
        }
        char det[96];
        snprintf(det, sizeof(det), "rejected=%d err=%ld", (int)rejected, code);
        record("SECTRUST-REJECT-SELFSIGNED", rejected, det);
    }

    /* 3. Hostname-mismatch cert (SAN=wrong.eden.test, eval=localhost) -> REJECT */
    {
        BOOL rejected = NO;
        long code = 0;
        if (cCA && cWrong) {
            SecPolicyRef pol = SecPolicyCreateSSL(true, CFSTR("localhost"));
            CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cWrong}, 1, &kCFTypeArrayCallBacks);
            CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, (const void *[]){cCA}, 1, &kCFTypeArrayCallBacks);
            SecTrustRef tr = NULL;
            if (SecTrustCreateWithCertificates(certs, pol, &tr) == 0 && tr) {
                SecTrustSetAnchorCertificates(tr, anchors);
                SecTrustSetAnchorCertificatesOnly(tr, true);
                CFErrorRef err = NULL;
                bool res = SecTrustEvaluateWithError(tr, &err);
                if (!res && err != NULL) {
                    rejected = YES;
                    code = (long)CFErrorGetCode(err);
                }
                if (err) CFRelease(err);
                CFRelease(tr);
            }
            if (certs) CFRelease(certs);
            if (anchors) CFRelease(anchors);
            if (pol) CFRelease(pol);
        }
        char det[96];
        snprintf(det, sizeof(det), "rejected=%d err=%ld", (int)rejected, code);
        record("SECTRUST-REJECT-HOSTMISMATCH", rejected, det);
    }

    if (cCA) CFRelease(cCA);
    if (cValid) CFRelease(cValid);
    if (cWrong) CFRelease(cWrong);
    if (cSelf) CFRelease(cSelf);
}

static void test_live_https(const char *label, NSString *urlStr, NSString *mustContain) {
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block NSInteger status = 0;
    __block NSUInteger len = 0;
    __block NSInteger errCode = 0;
    __block BOOL hasNeedle = NO;
    NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:urlStr]];
    [req setValue:@"EdenOS-HB-L3-TLS/1.0" forHTTPHeaderField:@"User-Agent"];
    NSURLSessionDataTask *task = [[NSURLSession sharedSession] dataTaskWithRequest:req
        completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            if ([response isKindOfClass:[NSHTTPURLResponse class]])
                status = [(NSHTTPURLResponse *)response statusCode];
            if (error) errCode = [error code];
            if (data) {
                len = [data length];
                NSString *s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
                if (s && (!mustContain || [s rangeOfString:mustContain].location != NSNotFound))
                    hasNeedle = YES;
                [s release];
            }
            dispatch_semaphore_signal(sem);
        }];
    [task resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 30LL * NSEC_PER_SEC));
    char det[128];
    snprintf(det, sizeof(det), "status=%ld len=%lu err=%ld match=%d", (long)status, (unsigned long)len, (long)errCode, (int)hasNeedle);
    record(label, status == 200 && errCode == 0 && len > 100 && hasNeedle, det);
}

typedef struct { int lfd; int done; } local_srv_t;

static void *local_http_thread(void *arg) {
    local_srv_t *s = (local_srv_t *)arg;
    for (int i = 0; i < 4 && !s->done; i++) {
        struct pollfd p = { s->lfd, POLLIN, 0 };
        if (poll(&p, 1, 15000) <= 0) break;
        int cfd = accept(s->lfd, NULL, NULL);
        if (cfd < 0) break;
        char buf[2048];
        ssize_t n = read(cfd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            if (strncmp(buf, "GET /redir ", 11) == 0) {
                const char *r = "HTTP/1.1 302 Found\r\nLocation: /final\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                write(cfd, r, strlen(r));
            } else {
                char body[512];
                int has1 = (strstr(buf, "X-Eden-Probe: 42") != NULL);
                int has2 = (strstr(buf, "X-Custom-Token: tls13-ok") != NULL);
                int blen = snprintf(body, sizeof(body), "REDIRECT_FINAL hdr1=%d hdr2=%d\n", has1, has2);
                char hdr[256];
                int hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", blen);
                write(cfd, hdr, (size_t)hlen);
                write(cfd, body, (size_t)blen);
            }
        }
        close(cfd);
    }
    return NULL;
}

static void test_redirect_and_headers(void) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    if (bind(lfd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(lfd, 4) != 0) {
        close(lfd);
        record("REDIRECT-HEADERS", NO, "bind/listen failed");
        return;
    }
    socklen_t slen = sizeof(sa);
    getsockname(lfd, (struct sockaddr *)&sa, &slen);
    int port = ntohs(sa.sin_port);
    local_srv_t ctx = { lfd, 0 };
    pthread_t th;
    pthread_create(&th, NULL, local_http_thread, &ctx);

    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block NSInteger status = 0;
    __block NSString *body = nil;
    __block NSInteger errCode = 0;
    NSString *u = [NSString stringWithFormat:@"%s://127.0.0.1:%d/redir", "http", port];
    NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:u]];
    [req setValue:@"42" forHTTPHeaderField:@"X-Eden-Probe"];
    [req setValue:@"tls13-ok" forHTTPHeaderField:@"X-Custom-Token"];
    NSURLSessionDataTask *task = [[NSURLSession sharedSession] dataTaskWithRequest:req
        completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            if ([response isKindOfClass:[NSHTTPURLResponse class]])
                status = [(NSHTTPURLResponse *)response statusCode];
            if (error) errCode = [error code];
            if (data) body = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
            dispatch_semaphore_signal(sem);
        }];
    [task resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 15LL * NSEC_PER_SEC));
    ctx.done = 1;
    close(lfd);
    pthread_join(th, NULL);
    BOOL ok = (status == 200 && errCode == 0 && body != nil &&
               [body rangeOfString:@"REDIRECT_FINAL hdr1=1 hdr2=1"].location != NSNotFound);
    char det[128];
    snprintf(det, sizeof(det), "status=%ld err=%ld body=%s", (long)status, (long)errCode, body ? [body UTF8String] : "nil");
    [body release];
    record("REDIRECT-HEADERS", ok, det);
}

static void test_concurrent_batch4(void) {
    NSArray *urls = [NSArray arrayWithObjects:
        @"https://example.com",
        @"https://api.github.com",
        @"https://example.com",
        @"https://api.github.com",
        nil];
    dispatch_group_t grp = dispatch_group_create();
    __block int okCount = 0;
    long sts[4] = {0,0,0,0}, errs[4] = {0,0,0,0}, lens[4] = {0,0,0,0};
    long *stsP = sts, *errsP = errs, *lensP = lens;
    NSURLSession *sess = [NSURLSession sharedSession];
    for (NSUInteger i = 0; i < 4; i++) {
        dispatch_group_enter(grp);
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:[urls objectAtIndex:i]]];
        [req setValue:@"EdenOS-HB-L3-Batch/1.0" forHTTPHeaderField:@"User-Agent"];
        NSURLSessionDataTask *t = [sess dataTaskWithRequest:req
            completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
                NSInteger st = [response isKindOfClass:[NSHTTPURLResponse class]] ? [(NSHTTPURLResponse *)response statusCode] : 0;
                stsP[i] = (long)st;
                errsP[i] = error ? (long)[error code] : 0;
                lensP[i] = data ? (long)[data length] : 0;
                if (st == 200 && error == nil && [data length] > 0) {
                    __sync_fetch_and_add(&okCount, 1);
                }
                dispatch_group_leave(grp);
            }];
        [t resume];
    }
    dispatch_group_wait(grp, dispatch_time(DISPATCH_TIME_NOW, 45LL * NSEC_PER_SEC));
    char det[192];
    if (okCount == 4)
        snprintf(det, sizeof(det), "ok=%d/4", okCount);
    else
        snprintf(det, sizeof(det), "ok=%d/4 [%ld/%ld/%ld %ld/%ld/%ld %ld/%ld/%ld %ld/%ld/%ld]", okCount,
            sts[0], lens[0], errs[0], sts[1], lens[1], errs[1], sts[2], lens[2], errs[2], sts[3], lens[3], errs[3]);
    record("CONCURRENT-BATCH-4", okCount == 4, det);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    const char *certDir = (argc > 1) ? argv[1] : "/usr/local/share/HB-L3-tls";
    test_direct_tls13();
    test_live_https("LIVE-EXAMPLE", @"https://example.com", @"Example Domain");
    test_live_https("LIVE-GITHUB", @"https://api.github.com", @"current_user_url");
    test_sectrust_certs(certDir);
    test_redirect_and_headers();
    test_concurrent_batch4();
    printf("HB_L3_TLS_PROBE_%s checks=%d/%d\n", (g_fail == 0) ? "PASS" : "FAIL", g_pass, g_pass + g_fail);
    fflush(stdout);
    [pool release];
    return g_fail ? 1 : 0;
}
