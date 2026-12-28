/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #208: match macOS kCFStreamSSL* relaxations: AllowsAnyRoot or
 * ValidatesCertificateChain=false bypass the chain/host checks, while
 * AllowsExpiredCertificates alone only relaxes expiry. */
#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include "../network/local_https_server.h"

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static int run_https_case(uint16_t port, int any_root, int expired, int validates_chain,
                          int *body_ok) {
    char ubuf[128];
    snprintf(ubuf, sizeof(ubuf), "https://127.0.0.1:%u/", (unsigned)port);
    CFStringRef us = CFStringCreateWithCString(kCFAllocatorDefault, ubuf, kCFStringEncodingUTF8);
    CFURLRef u = CFURLCreateWithString(kCFAllocatorDefault, us, NULL);
    CFRelease(us);
    CFHTTPMessageRef req =
        CFHTTPMessageCreateRequest(kCFAllocatorDefault, CFSTR("GET"), u, kCFHTTPVersion1_1);
    CFRelease(u);
    CFReadStreamRef st = CFReadStreamCreateForHTTPRequest(kCFAllocatorDefault, req);
    CFRelease(req);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (any_root)
        CFDictionarySetValue(d, kCFStreamSSLAllowsAnyRoot, kCFBooleanTrue);
    if (expired)
        CFDictionarySetValue(d, kCFStreamSSLAllowsExpiredCertificates, kCFBooleanTrue);
    if (!validates_chain)
        CFDictionarySetValue(d, kCFStreamSSLValidatesCertificateChain, kCFBooleanFalse);
    CFReadStreamSetProperty(st, kCFStreamPropertySSLSettings, d);
    CFRelease(d);

    int got = 0;
    char buf[64] = {0};
    if (CFReadStreamOpen(st)) {
        for (;;) {
            CFIndex n =
                CFReadStreamRead(st, (UInt8 *)buf + got, (CFIndex)(sizeof(buf) - (size_t)got));
            if (n <= 0)
                break;
            got += (int)n;
            if (got >= 2)
                break;
        }
        CFReadStreamClose(st);
    }
    CFRelease(st);
    *body_ok = (got == 2 && buf[0] == 'O' && buf[1] == 'K');
    return *body_ok;
}

int main(void) {
    eden_https_server_t untrusted, valid, expired, wrong;
    if (eden_https_server_start(&untrusted, EDEN_TEST_CERT_VALID, EDEN_TEST_KEY_VALID, 0, 1) != 0 ||
        eden_https_server_start(&valid, EDEN_TEST_CERT_CHAIN_VALID, EDEN_TEST_KEY_CHAIN_VALID, 0,
                                1) != 0 ||
        eden_https_server_start(&expired, EDEN_TEST_CERT_CHAIN_EXPIRED, EDEN_TEST_KEY_CHAIN_EXPIRED,
                                0, 1) != 0 ||
        eden_https_server_start(&wrong, EDEN_TEST_CERT_CHAIN_WRONG_HOST,
                                EDEN_TEST_KEY_CHAIN_WRONG_HOST, 0, 1) != 0) {
        printf("FAIL server_start\nFAILS=1\nCFNET-SSL-SETTINGS-PROBE-DONE\n");
        return 1;
    }
    setenv("EDEN_SSL_CERT_FILE", valid.ca_file, 1);

    int ok = 0;
    run_https_case(untrusted.port, 0, 0, 1, &ok);
    check("default_rejects_untrusted", !ok);
    run_https_case(valid.port, 1, 0, 1, &ok);
    check("allows_any_root_accepts_valid", ok);
    run_https_case(expired.port, 1, 0, 1, &ok);
    check("allows_any_root_accepts_expired", ok);
    run_https_case(wrong.port, 1, 0, 1, &ok);
    check("allows_any_root_accepts_wrong_host", ok);
    run_https_case(wrong.port, 0, 0, 0, &ok);
    check("validates_chain_false_accepts_wrong_host", ok);
    run_https_case(untrusted.port, 0, 1, 1, &ok);
    check("allows_expired_only_keeps_root_check", !ok);
    run_https_case(wrong.port, 0, 1, 1, &ok);
    check("allows_expired_only_rejects_wrong_host", !ok);

    /* On EdenOS the test root is trusted through EDEN_SSL_CERT_FILE; macOS
     * host tests do not install a temporary trust root. */
    run_https_case(valid.port, 0, 0, 1, &ok);
    int test_root_trusted = ok;
    printf("TEST_ROOT_TRUSTED=%d\n", test_root_trusted);
    if (test_root_trusted) {
        check("default_accepts_trusted_root", ok);
        run_https_case(expired.port, 0, 1, 1, &ok);
        check("allows_expired_only_accepts_expired", ok);
    }

    eden_https_server_stop(&untrusted);
    eden_https_server_stop(&valid);
    eden_https_server_stop(&expired);
    eden_https_server_stop(&wrong);
    printf("CHECKS=%d\nFAILS=%d\nCFNET-SSL-SETTINGS-PROBE-DONE\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
