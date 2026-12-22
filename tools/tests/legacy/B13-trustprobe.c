#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifdef EDEN_BUILD
#include "Security.h"
#else
#include <Security/Security.h>
#include "sec_test_isolate.h"
#endif
static OSStatus rd(const void *conn, void *data, size_t *len) {
    int fd = (int)(intptr_t)conn;
    ssize_t r = recv(fd, data, *len, 0);
    if (r < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; } *len = 0; return errSSLClosedAbort; }
    if (r == 0) { *len = 0; return errSSLClosedNoNotify; }
    *len = (size_t)r;
    return 0;
}
static OSStatus wr(const void *conn, const void *data, size_t *len) {
    int fd = (int)(intptr_t)conn;
    ssize_t r = send(fd, data, *len, 0);
    if (r < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) { *len = 0; return errSSLWouldBlock; } *len = 0; return errSSLClosedAbort; }
    *len = (size_t)r;
    return 0;
}
static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static CFArrayRef load_bundle(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(sz + 1);
    if (!buf || fread(buf, 1, sz, f) != (size_t)sz) { fclose(f); free(buf); return NULL; }
    fclose(f);
    buf[sz] = 0;
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    char *p = buf;
    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----")) != NULL) {
        p += strlen("-----BEGIN CERTIFICATE-----");
        char *e = strstr(p, "-----END CERTIFICATE-----");
        if (!e) break;
        size_t cap = 8192, n = 0;
        unsigned char *der = malloc(cap);
        unsigned acc = 0;
        int nbits = 0;
        for (char *q = p; q < e; q++) {
            int v = b64val((unsigned char)*q);
            if (v < 0) continue;
            acc = (acc << 6) | (unsigned)v;
            nbits += 6;
            if (nbits >= 8) {
                nbits -= 8;
                if (n >= cap) { cap *= 2; der = realloc(der, cap); }
                der[n++] = (unsigned char)((acc >> nbits) & 0xff);
                acc &= nbits ? ((1u << nbits) - 1u) : 0u;
            }
        }
        SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, CFDataCreate(kCFAllocatorDefault, der, n));
        if (cert) { CFArrayAppendValue(arr, cert); CFRelease(cert); }
        free(der);
        p = e;
    }
    free(buf);
    return arr;
}
int main(int argc, char **argv) { sec_test_disable_ui();
    if (argc < 5) { printf("usage: %s <ip> <port> <peername> <cafile>\n", argv[0]); return 2; }
    const char *ip = argv[1];
    int port = atoi(argv[2]);
    const char *peer = argv[3];
    const char *cafile = argv[4];
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    inet_pton(AF_INET, ip, &sa.sin_addr);
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) { printf("B13-TLS connect=FAIL errno=%d\n", errno); return 1; }
    SSLContextRef ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    SSLSetIOFuncs(ctx, rd, wr);
    SSLSetConnection(ctx, (SSLConnectionRef)(intptr_t)fd);
    SSLSetPeerDomainName(ctx, peer, strlen(peer));
    SSLSetEnableCertVerify(ctx, true);
    SSLSetSessionOption(ctx, kSSLSessionOptionBreakOnServerAuth, true);
    OSStatus st = SSLHandshake(ctx);
    long hs1 = (long)st;
    long eval = -999;
    int tries = 0;
    while (st == errSSLWouldBlock && ++tries < 10000) { usleep(1000); st = SSLHandshake(ctx); }
    if (st == errSSLPeerAuthCompleted) {
        SecTrustRef trust = NULL;
        OSStatus st2 = SSLCopyPeerTrust(ctx, &trust);
        if (st2 == 0 && trust) {
            CFArrayRef anchors = load_bundle(cafile);
            if (anchors) {
                SecTrustSetAnchorCertificates(trust, anchors);
                SecTrustSetAnchorCertificatesOnly(trust, true);
            }
            SecTrustResultType res = 0;
            OSStatus st3 = SecTrustEvaluate(trust, &res);
            eval = (st3 == 0) ? (long)res : -1000 - (long)st3;
            if (anchors) CFRelease(anchors);
            CFRelease(trust);
        } else {
            eval = -2000 - (long)st2;
        }
        st = SSLHandshake(ctx);
        tries = 0;
        while (st == errSSLWouldBlock && ++tries < 10000) { usleep(1000); st = SSLHandshake(ctx); }
    }
    long hs2 = (long)st;
    int ok = 0;
    if (st == 0 && eval == 4) {
        const char *req = "GET / HTTP/1.0\r\nHost: x\r\n\r\n";
        size_t proc = 0;
        if (SSLWrite(ctx, req, strlen(req), &proc) == 0) {
            char buf[1024];
            size_t n = 0;
            if (SSLRead(ctx, buf, sizeof buf - 1, &n) == 0 || n > 0) {
                buf[n] = 0;
                ok = strstr(buf, "B13OK") != NULL;
            }
        }
    }
    printf("B13-TLS hs1=%ld eval=%ld hs2=%ld ok=%d\n", hs1, eval, hs2, ok);
    return ok ? 0 : 1;
}
