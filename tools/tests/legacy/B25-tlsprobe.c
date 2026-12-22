/* SPDX-License-Identifier: MPL-2.0
 * B25-tlsprobe.c - host-vs-eden SecureTransport differential probe.
 *
 * Same source for both builds: on the host it links Apple's
 * Security.framework; the "eden" build links the Eden SecureTransport and
 * trust sources so their symbols shadow the system ones.  Talks to a local
 * TLS 1.2 server (tools/tests/B25-tls-server.py) over 127.0.0.1.
 *
 * Sequence per run (each on a fresh connection):
 *   tls.noverify     handshake with certificate verification disabled,
 *                    negotiated version/cipher, request/reply round trip
 *   tls.trustok      handshake with verification and the test CA as the only
 *                    trusted root
 *   tls.trustbad     handshake with verification and an unrelated CA
 *   trust.ok         peer trust evaluated against the test CA
 *   trust.bad        peer trust evaluated against an unrelated CA
 *
 * SDK: MacOSX.sdk/System/Library/Frameworks/Security.framework/Headers/
 *      {SecureTransport,Security,SecTrust}.h
 */
#include <Security/SecureTransport.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <Security/SecTrust.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int g_fd = -1;
#define IO_ERR (-36) /* classic ioErr; MacErrors.h is no longer in the SDK */

static OSStatus rd_cb(SSLConnectionRef conn, void *data, size_t *len) {
    ssize_t r;
    (void)conn;
    r = read(g_fd, data, *len);
    if (r < 0) { *len = 0; return IO_ERR; }
    if (r == 0) { *len = 0; return errSSLClosedGraceful; }
    *len = (size_t)r;
    return noErr;
}

static OSStatus wr_cb(SSLConnectionRef conn, const void *data, size_t *len) {
    ssize_t r;
    (void)conn;
    r = write(g_fd, data, *len);
    if (r <= 0) { *len = 0; return IO_ERR; }
    *len = (size_t)r;
    return noErr;
}

static size_t b64_decode(const char *s, size_t len, unsigned char *out) {
    int val = 0, bits = 0;
    size_t i, n = 0;
    for (i = 0; i < len; i++) {
        char c = s[i];
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else if (c == '=') break;
        else continue;
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 8) { bits -= 8; out[n++] = (unsigned char)(val >> bits); }
    }
    return n;
}

static CFArrayRef load_anchors(const char *path) {
    FILE *f = fopen(path, "rb");
    char *buf;
    long sz;
    CFMutableArrayRef arr;
    const char *p, *end;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    buf[sz] = 0;
    fclose(f);
    arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    p = buf;
    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----")) != NULL) {
        unsigned char *der;
        size_t blen, dlen;
        SecCertificateRef cert;
        p += strlen("-----BEGIN CERTIFICATE-----");
        end = strstr(p, "-----END CERTIFICATE-----");
        if (!end) break;
        blen = (size_t)(end - p);
        der = malloc(blen);
        if (!der) break;
        dlen = b64_decode(p, blen, der);
        cert = SecCertificateCreateWithData(kCFAllocatorDefault,
                CFDataCreate(kCFAllocatorDefault, der, (CFIndex)dlen));
        free(der);
        if (cert) { CFArrayAppendValue(arr, cert); CFRelease(cert); }
        p = end;
    }
    free(buf);
    return arr;
}

static SSLContextRef connect_ctx(int port) {
    struct sockaddr_in sa;
    SSLContextRef ctx;
    g_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_fd < 0) return NULL;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(g_fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
        close(g_fd);
        g_fd = -1;
        return NULL;
    }
    ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    if (!ctx) { close(g_fd); g_fd = -1; return NULL; }
    SSLSetIOFuncs(ctx, rd_cb, wr_cb);
    SSLSetConnection(ctx, (SSLConnectionRef)(intptr_t)g_fd);
    SSLSetPeerDomainName(ctx, "localhost", 9);
    return ctx;
}

static void exchange(const char *tag, SSLContextRef ctx) {
    static const char req[] = "GET / HTTP/1.0\r\n\r\n";
    char buf[1024];
    size_t total = 0, got = 0, done = 0;
    OSStatus st = SSLWrite(ctx, req, sizeof req - 1, &done);
    printf("%s.write=%d,%u\n", tag, (int)st, (unsigned)done);
    for (;;) {
        got = 0;
        st = SSLRead(ctx, buf + total, sizeof buf - 1 - total, &got);
        total += got;
        if (st != 0 || got == 0 || total >= sizeof buf - 1) break;
    }
    printf("%s.read=%d,%u\n", tag, (int)st, (unsigned)total);
    buf[total] = 0;
    {
        char *nl = strchr(buf, '\n');
        if (nl) *nl = 0;
    }
    printf("%s.data=%s\n", tag, buf);
}

static void run_case(const char *tag, int port, CFArrayRef anchors, int verify) {
    SSLContextRef ctx = connect_ctx(port);
    if (!ctx) { printf("%s.connect=0\n", tag); return; }
    printf("%s.connect=1\n", tag);
    if (!verify) {
        SSLSetEnableCertVerify(ctx, false);
    } else {
        printf("%s.verify_on=%d\n", tag, (int)SSLSetEnableCertVerify(ctx, true));
        if (anchors) printf("%s.setroots=%d\n", tag, (int)SSLSetTrustedRoots(ctx, anchors, true));
    }
    {
        OSStatus st = SSLHandshake(ctx);
        printf("%s.hs=%d\n", tag, (int)st);
        if (st == 0) {
            SSLProtocol v = (SSLProtocol)-1;
            SSLCipherSuite cs = (SSLCipherSuite)-1;
            SSLGetNegotiatedProtocolVersion(ctx, &v);
            SSLGetNegotiatedCipher(ctx, &cs);
            printf("%s.proto=%d cipher=%d\n", tag, (int)v, (int)cs);
            exchange(tag, ctx);
            SSLClose(ctx);
        }
    }
    CFRelease(ctx);
    close(g_fd);
    g_fd = -1;
}

static void trust_case(const char *tag, int port, CFArrayRef anchors) {
    SSLContextRef ctx = connect_ctx(port);
    if (!ctx) { printf("%s.connect=0\n", tag); return; }
    SSLSetEnableCertVerify(ctx, false);
    {
        OSStatus st = SSLHandshake(ctx);
        printf("%s.hs=%d\n", tag, (int)st);
        if (st == 0) {
            SecTrustRef trust = NULL;
            st = SSLCopyPeerTrust(ctx, &trust);
            printf("%s.copy=%d\n", tag, (int)st);
            if (trust) {
                if (anchors) {
                    printf("%s.anchors=%d\n", tag, (int)SecTrustSetAnchorCertificates(trust, anchors));
                    printf("%s.only=%d\n", tag, (int)SecTrustSetAnchorCertificatesOnly(trust, true));
                }
                {
                    SecTrustResultType res = (SecTrustResultType)-1;
                    st = SecTrustEvaluate(trust, &res);
                    printf("%s.eval=%d result=%d\n", tag, (int)st, (int)res);
                }
                CFRelease(trust);
            }
            SSLClose(ctx);
        }
    }
    CFRelease(ctx);
    close(g_fd);
    g_fd = -1;
}

int main(int argc, char **argv) { sec_test_disable_ui();
    int port;
    CFArrayRef ca, wrong;
    if (argc < 4) {
        printf("usage: %s port ca.pem wrong-ca.pem\n", argv[0]);
        return 2;
    }
    port = atoi(argv[1]);
    ca = load_anchors(argv[2]);
    wrong = load_anchors(argv[3]);
    printf("anchors.ok=%d bad=%d\n", ca ? (int)CFArrayGetCount(ca) : -1,
           wrong ? (int)CFArrayGetCount(wrong) : -1);
    run_case("tls.noverify", port, NULL, 0);
    run_case("tls.trustok", port, ca, 1);
    run_case("tls.trustbad", port, wrong, 1);
    trust_case("trust.ok", port, ca);
    trust_case("trust.bad", port, wrong);
    if (ca) CFRelease(ca);
    if (wrong) CFRelease(wrong);
    return 0;
}
