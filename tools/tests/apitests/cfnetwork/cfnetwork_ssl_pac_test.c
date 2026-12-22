/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cfnetwork_ssl_pac_test.c -- Differential parity probe for APP-VLC-CFNETWORK:
 *   1. Exact string values & non-NULL identity of all 5 kCFStreamSSL* constants:
 *        kCFStreamSSLAllowsAnyRoot
 *        kCFStreamSSLAllowsExpiredCertificates
 *        kCFStreamSSLAllowsExpiredRoots
 *        kCFStreamSSLCertificates
 *        kCFStreamSSLIsServer
 *   2. CFNetworkExecuteProxyAutoConfigurationURL:
 *        - Non-NULL CFRunLoopSourceRef & clientContext retain invocation
 *        - Callback fires on CFRunLoopRunInMode with expected client pointer
 *        - Missing file:// PAC URL delivers error != NULL && proxyList == NULL
 *        - Early CFRunLoopSourceInvalidate / cancellation cleans up safely
 *
 * Strictly macOS-clean: 100% identical CHECK output on host macOS and EdenOS.
 */

#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, CFStringRef val, const char *expected) {
    char buf[256] = {0};
    int non_null = (val != NULL) ? 1 : 0;
    int got = (val && CFStringGetCString(val, buf, sizeof(buf), kCFStringEncodingUTF8)) ? 1 : 0;
    int match = (non_null && got && strcmp(buf, expected) == 0) ? 1 : 0;
    g_checks++;
    if (!match) {
        g_fails++;
    }
    printf("CHECK %s: non_null=%d value=%s ok=%d\n", key, non_null, got ? buf : "(null)", match);
}

static CFURLRef make_target_url(const char *host, const char *path) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s://%s%s", "http", host, path);
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, buf, kCFStringEncodingUTF8);
    CFURLRef u = s ? CFURLCreateWithString(kCFAllocatorDefault, s, NULL) : NULL;
    if (s) {
        CFRelease(s);
    }
    return u;
}

typedef struct {
    int magic;
    int retain_count;
    int release_count;
    int cb_fired;
    int cb_magic_ok;
    int proxy_count;
    int has_error;
} pac_test_state_t;

static void *test_ctx_retain(void *info) {
    pac_test_state_t *st = (pac_test_state_t *)info;
    if (st) {
        st->retain_count++;
    }
    return info;
}

static void test_ctx_release(void *info) {
    pac_test_state_t *st = (pac_test_state_t *)info;
    if (st) {
        st->release_count++;
    }
}

static void pac_result_cb(void *client, CFArrayRef proxyList, CFErrorRef error) {
    pac_test_state_t *st = (pac_test_state_t *)client;
    if (st) {
        st->cb_fired++;
        st->cb_magic_ok = (st->magic == 0x50414321) ? 1 : 0;
        st->has_error = (error != NULL) ? 1 : 0;
        st->proxy_count = proxyList ? (int)CFArrayGetCount(proxyList) : -1;
    }
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void run_pac_case(CFURLRef pacURL, CFURLRef targetURL, pac_test_state_t *st,
                         int *rls_non_null) {
    memset(st, 0, sizeof(*st));
    st->magic = 0x50414321;
    st->proxy_count = -1;

    CFStreamClientContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.version = 0;
    ctx.info = st;
    ctx.retain = test_ctx_retain;
    ctx.release = test_ctx_release;

    CFRunLoopSourceRef rls =
        CFNetworkExecuteProxyAutoConfigurationURL(pacURL, targetURL, pac_result_cb, &ctx);
    *rls_non_null = (rls != NULL) ? 1 : 0;
    if (!rls) {
        return;
    }

    CFRunLoopRef rl = CFRunLoopGetCurrent();
    CFRunLoopAddSource(rl, rls, kCFRunLoopDefaultMode);
    for (int i = 0; i < 50 && !st->cb_fired; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    }
    CFRunLoopRemoveSource(rl, rls, kCFRunLoopDefaultMode);
    CFRunLoopSourceInvalidate(rls);
    CFRelease(rls);
    usleep(50000);
}

int main(void) {
    /* 1. Verify all 5 kCFStreamSSL* constants */
    check_str("ssl_allows_any_root", kCFStreamSSLAllowsAnyRoot, "kCFStreamSSLAllowsAnyRoot");
    check_str("ssl_allows_expired_certs", kCFStreamSSLAllowsExpiredCertificates,
              "kCFStreamSSLAllowsExpiredCertificates");
    check_str("ssl_allows_expired_roots", kCFStreamSSLAllowsExpiredRoots,
              "kCFStreamSSLAllowsExpiredRoots");
    check_str("ssl_certificates", kCFStreamSSLCertificates, "kCFStreamSSLCertificates");
    check_str("ssl_is_server", kCFStreamSSLIsServer, "kCFStreamSSLIsServer");

    /* 2. Prepare local file:// PAC script and target URL */
    char pac_path[128];
    snprintf(pac_path, sizeof(pac_path), "/tmp/eden_cfn_pac_%d.pac", (int)getpid());
    FILE *fp = fopen(pac_path, "wb");
    if (fp) {
        fputs("function FindProxyForURL(url, host) {\n"
              "    if (host == \"proxy.example.com\") {\n"
              "        return \"PROXY 127.0.0.1:8080; DIRECT\";\n"
              "    }\n"
              "    return \"DIRECT\";\n"
              "}\n",
              fp);
        fclose(fp);
    }

    CFStringRef pacPathCF =
        CFStringCreateWithCString(kCFAllocatorDefault, pac_path, kCFStringEncodingUTF8);
    CFURLRef pacURL =
        CFURLCreateWithFileSystemPath(kCFAllocatorDefault, pacPathCF, kCFURLPOSIXPathStyle, false);
    CFRelease(pacPathCF);

    CFURLRef proxyTarget = make_target_url("proxy.example.com", "/index.html");

    /* Case A: Non-NULL CFRunLoopSourceRef, clientContext retain, and runloop callback dispatch */
    pac_test_state_t st_proxy;
    int rls_ok_a = 0;
    run_pac_case(pacURL, proxyTarget, &st_proxy, &rls_ok_a);

    int dispatch_ok =
        (rls_ok_a && st_proxy.retain_count >= 1 && st_proxy.cb_fired == 1 && st_proxy.cb_magic_ok);
    g_checks++;
    if (!dispatch_ok) {
        g_fails++;
    }
    printf("CHECK pac_dispatch_and_retain: rls=%d retained=%d fired=%d magic=%d ok=%d\n", rls_ok_a,
           st_proxy.retain_count >= 1 ? 1 : 0, st_proxy.cb_fired, st_proxy.cb_magic_ok,
           dispatch_ok);

    /* Case B: Missing file:// URL delivers error != NULL && proxyList == NULL */
    CFURLRef missingFileURL = CFURLCreateWithFileSystemPath(
        kCFAllocatorDefault, CFSTR("/tmp/nonexistent_eden_pac_file_98765.pac"),
        kCFURLPOSIXPathStyle, false);
    pac_test_state_t st_missing;
    int rls_ok_b = 0;
    run_pac_case(missingFileURL, proxyTarget, &st_missing, &rls_ok_b);
    int case_b_ok = (rls_ok_b && st_missing.cb_fired == 1 && st_missing.has_error == 1 &&
                     st_missing.proxy_count == -1);
    g_checks++;
    if (!case_b_ok) {
        g_fails++;
    }
    printf("CHECK pac_missing_file_error: rls=%d fired=%d err=%d proxies_null=%d ok=%d\n", rls_ok_b,
           st_missing.cb_fired, st_missing.has_error, st_missing.proxy_count == -1 ? 1 : 0,
           case_b_ok);

    /* Case C: Early invalidation / cancellation safety */
    pac_test_state_t st_cancel;
    memset(&st_cancel, 0, sizeof(st_cancel));
    st_cancel.magic = 0x50414321;
    CFStreamClientContext cancel_ctx;
    memset(&cancel_ctx, 0, sizeof(cancel_ctx));
    cancel_ctx.info = &st_cancel;
    cancel_ctx.retain = test_ctx_retain;
    cancel_ctx.release = test_ctx_release;
    CFRunLoopSourceRef rls_cancel =
        CFNetworkExecuteProxyAutoConfigurationURL(pacURL, proxyTarget, pac_result_cb, &cancel_ctx);
    int cancel_rls_ok = (rls_cancel != NULL) ? 1 : 0;
    if (rls_cancel) {
        CFRunLoopAddSource(CFRunLoopGetCurrent(), rls_cancel, kCFRunLoopDefaultMode);
        CFRunLoopSourceInvalidate(rls_cancel);
        CFRunLoopRemoveSource(CFRunLoopGetCurrent(), rls_cancel, kCFRunLoopDefaultMode);
        CFRelease(rls_cancel);
        usleep(50000);
    }
    g_checks++;
    if (!cancel_rls_ok) {
        g_fails++;
    }
    printf("CHECK pac_cancel_safe: rls=%d retained=%d ok=%d\n", cancel_rls_ok,
           st_cancel.retain_count >= 1 ? 1 : 0, cancel_rls_ok);

    remove(pac_path);
    CFRelease(missingFileURL);
    CFRelease(proxyTarget);
    CFRelease(pacURL);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-CFNETWORK-PROBE-DONE\n");
    return g_fails ? 1 : 0;
}
