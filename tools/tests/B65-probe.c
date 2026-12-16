// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#if !defined(EDEN_BUILD)
#include <Security/SecureTransport.h>
#include <Security/cssmapple.h>
#include <Security/SecCertificateOIDs.h>
#include <Security/CSCommon.h>
#endif
#include "B65Consts.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "B57-certs.h"

static SecCertificateRef cert_ref(void) {
    CFDataRef d = CFDataCreate(NULL, kB57PkCertDer, sizeof kB57PkCertDer);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}

static void p_consts(void) {
#define X(n, v) do { CFStringRef s = n; char buf[512] = "?"; if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8); printf("%s=%s\n", #n, buf); } while (0);
    B65_CONSTS(X)
#undef X
}

static void perr(const char *tag, int e) {
    int saved = dup(2);
    fflush(stderr);
    dup2(1, 2);
    cssmPerror(tag, e);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
}

static void p_cssm(void) {
    static const int codes[] = {
        0, 1, 0x80010000,              /* CSSM_BASE_ERROR */
        0x80010910,                   /* CSSMERR_CSP_INVALID_KEY */
        0x8001212a,                   /* CSSMERR_TP_NOT_TRUSTED */
        0x8001104a,                   /* CSSMERR_DL_INVALID_DB_HANDLE */
        0x80010001,                   /* CSSMERR_CSSM_INTERNAL_ERROR */
        0x8007ffff
    };
    for (unsigned i = 0; i < sizeof codes / sizeof codes[0]; i++) {
        printf("perr %08x:\n", (unsigned)codes[i]);
        perr("b65", codes[i]);
    }
}

static void p_sslcfg(void) {
    SecCertificateRef c1 = cert_ref();
    printf("cert=%d\n", c1 != NULL);
    SSLContextRef ctx = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
    SSLContextRef dctx = SSLCreateContext(NULL, kSSLServerSide, kSSLDatagramType);
    printf("ctx=%d dctx=%d\n", ctx != NULL, dctx != NULL);
    printf("enccert=%d\n", (int)SSLSetEncryptionCertificate(ctx, c1));
    printf("enccert.nullctx=%d\n", (int)SSLSetEncryptionCertificate(NULL, c1));
    char cookie[40];
    memset(cookie, 0x41, sizeof cookie);
    printf("cookie.0=%d\n", (int)SSLSetDatagramHelloCookie(dctx, NULL, 0));
    printf("cookie.1=%d\n", (int)SSLSetDatagramHelloCookie(dctx, cookie, 1));
    printf("cookie.8=%d\n", (int)SSLSetDatagramHelloCookie(dctx, cookie, 8));
    printf("cookie.32=%d\n", (int)SSLSetDatagramHelloCookie(dctx, cookie, 32));
    printf("cookie.33=%d\n", (int)SSLSetDatagramHelloCookie(dctx, cookie, 33));
    printf("cookie.stream=%d\n", (int)SSLSetDatagramHelloCookie(ctx, cookie, 8));
    printf("cookie.nullctx=%d\n", (int)SSLSetDatagramHelloCookie(NULL, cookie, 8));
    CFRelease(dctx);
    CFRelease(ctx);
    CFRelease(c1);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *one = argc > 1 ? argv[1] : "all";
    if (!strcmp(one, "all") || !strcmp(one, "consts")) p_consts();
    if (!strcmp(one, "all") || !strcmp(one, "cssm")) p_cssm();
    if (!strcmp(one, "all") || !strcmp(one, "sslcfg")) p_sslcfg();
    return 0;
}
