/* SPDX-License-Identifier: MPL-2.0
 * B25-secprobe.c - SecureTransport trusted-roots probe (no network).
 * Golden is the Eden-on-host run; the guest gate diffs against it.
 * Usage: B25-secprobe <ca.pem> <srv.pem>
 */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <Security/SecureTransport.h>
#include <Security/SecTrust.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static SecCertificateRef load_cert(const char *path) {
    FILE *f = fopen(path, "rb");
    char *buf;
    long sz;
    const char *b, *e;
    unsigned char *der;
    size_t blen, dlen;
    SecCertificateRef cert;
    CFDataRef data;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    buf[sz] = 0;
    fclose(f);
    b = strstr(buf, "-----BEGIN CERTIFICATE-----");
    e = b ? strstr(b, "-----END CERTIFICATE-----") : NULL;
    if (!b || !e) { free(buf); return NULL; }
    b += strlen("-----BEGIN CERTIFICATE-----");
    blen = (size_t)(e - b);
    der = malloc(blen);
    if (!der) { free(buf); return NULL; }
    dlen = b64_decode(b, blen, der);
    data = CFDataCreate(kCFAllocatorDefault, der, (CFIndex)dlen);
    free(der);
    free(buf);
    cert = data ? SecCertificateCreateWithData(kCFAllocatorDefault, data) : NULL;
    if (data) CFRelease(data);
    return cert;
}

int main(int argc, char **argv) { sec_test_disable_ui();
    SecCertificateRef ca, leaf;
    CFArrayRef anchors, chain, roots;
    SSLContextRef ctx;
    SecTrustRef trust;
    SecPolicyRef pol;
    SecTrustResultType res;
    OSStatus st;
    if (argc < 3) {
        printf("usage: %s ca.pem srv.pem\n", argv[0]);
        return 2;
    }
    ca = load_cert(argv[1]);
    leaf = load_cert(argv[2]);
    printf("certs.ca=%d leaf=%d\n", ca != NULL, leaf != NULL);
    if (!ca || !leaf) return 1;
    {
        const void *vals[1] = { ca };
        anchors = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    }
    ctx = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    printf("ctx=%d\n", ctx != NULL);
    roots = (CFArrayRef)(intptr_t)1;
    st = SSLCopyTrustedRoots(ctx, &roots);
    printf("copy.initial=%d null=%d\n", (int)st, roots == NULL);
    st = SSLSetTrustedRoots(ctx, anchors, true);
    printf("set.roots=%d\n", (int)st);
    roots = NULL;
    st = SSLCopyTrustedRoots(ctx, &roots);
    printf("copy.after=%d count=%d\n", (int)st, roots ? (int)CFArrayGetCount(roots) : -1);
    if (roots) CFRelease(roots);
    st = SSLSetTrustedRoots(ctx, NULL, false);
    printf("set.null=%d\n", (int)st);
    roots = (CFArrayRef)(intptr_t)1;
    st = SSLCopyTrustedRoots(ctx, &roots);
    printf("copy.cleared=%d null=%d\n", (int)st, roots == NULL);
    CFRelease(ctx);

    {
        const void *vals[1] = { leaf };
        chain = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    }
    pol = SecPolicyCreateSSL(true, CFSTR("localhost"));
    trust = NULL;
    st = SecTrustCreateWithCertificates(chain, pol, &trust);
    printf("trust.create=%d\n", (int)st);
    if (trust) {
        printf("trust.setanchor=%d\n", (int)SecTrustSetAnchorCertificates(trust, anchors));
        printf("trust.only=%d\n", (int)SecTrustSetAnchorCertificatesOnly(trust, true));
        res = (SecTrustResultType)-1;
        st = SecTrustEvaluate(trust, &res);
        printf("trust.eval=%d result=%d\n", (int)st, (int)res);
        CFRelease(trust);
    }
    if (pol) CFRelease(pol);
    CFRelease(chain);
    CFRelease(anchors);
    CFRelease(ca);
    CFRelease(leaf);
    return 0;
}
