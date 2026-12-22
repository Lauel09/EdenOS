/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cfnetwork_pac_freedom_test.c -- EdenOS unit test for local file:// PAC
 * evaluation and deterministic clientContext.release teardown in
 * CFNetworkExecuteProxyAutoConfigurationURL.
 */

#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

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
    char p0_type[64];
    char p0_host[64];
    int p0_port;
    char p1_type[64];
} pac_unit_state_t;

static void *unit_ctx_retain(void *info) {
    pac_unit_state_t *st = (pac_unit_state_t *)info;
    if (st) {
        st->retain_count++;
    }
    return info;
}

static void unit_ctx_release(void *info) {
    pac_unit_state_t *st = (pac_unit_state_t *)info;
    if (st) {
        st->release_count++;
    }
}

static void unit_pac_cb(void *client, CFArrayRef proxyList, CFErrorRef error) {
    pac_unit_state_t *st = (pac_unit_state_t *)client;
    if (st) {
        st->cb_fired++;
        st->cb_magic_ok = (st->magic == 0x50414321) ? 1 : 0;
        st->has_error = (error != NULL) ? 1 : 0;
        st->proxy_count = proxyList ? (int)CFArrayGetCount(proxyList) : -1;
        if (proxyList && CFArrayGetCount(proxyList) >= 1) {
            CFDictionaryRef d0 = (CFDictionaryRef)CFArrayGetValueAtIndex(proxyList, 0);
            CFStringRef t0 = (CFStringRef)CFDictionaryGetValue(d0, kCFProxyTypeKey);
            CFStringRef h0 = (CFStringRef)CFDictionaryGetValue(d0, kCFProxyHostNameKey);
            CFNumberRef p0 = (CFNumberRef)CFDictionaryGetValue(d0, kCFProxyPortNumberKey);
            if (t0) {
                CFStringGetCString(t0, st->p0_type, sizeof(st->p0_type), kCFStringEncodingUTF8);
            }
            if (h0) {
                CFStringGetCString(h0, st->p0_host, sizeof(st->p0_host), kCFStringEncodingUTF8);
            }
            if (p0) {
                CFNumberGetValue(p0, kCFNumberIntType, &st->p0_port);
            }
        }
        if (proxyList && CFArrayGetCount(proxyList) >= 2) {
            CFDictionaryRef d1 = (CFDictionaryRef)CFArrayGetValueAtIndex(proxyList, 1);
            CFStringRef t1 = (CFStringRef)CFDictionaryGetValue(d1, kCFProxyTypeKey);
            if (t1) {
                CFStringGetCString(t1, st->p1_type, sizeof(st->p1_type), kCFStringEncodingUTF8);
            }
        }
    }
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void run_unit_case(CFURLRef pacURL, CFURLRef targetURL, pac_unit_state_t *st,
                          int *rls_non_null) {
    memset(st, 0, sizeof(*st));
    st->magic = 0x50414321;
    st->proxy_count = -1;

    CFStreamClientContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.version = 0;
    ctx.info = st;
    ctx.retain = unit_ctx_retain;
    ctx.release = unit_ctx_release;

    CFRunLoopSourceRef rls =
        CFNetworkExecuteProxyAutoConfigurationURL(pacURL, targetURL, unit_pac_cb, &ctx);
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
    for (int i = 0; i < 10 && st->release_count == 0; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
        usleep(10000);
    }
}

int main(void) {
    char pac_path[128];
    snprintf(pac_path, sizeof(pac_path), "/tmp/eden_cfn_unit_pac_%d.pac", (int)getpid());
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
    CFURLRef directTarget = make_target_url("direct.example.com", "/index.html");

    /* 1. Local file:// PAC script -> PROXY 127.0.0.1:8080; DIRECT */
    pac_unit_state_t st_proxy;
    int rls_ok_a = 0;
    run_unit_case(pacURL, proxyTarget, &st_proxy, &rls_ok_a);
    int proxy_ok = (rls_ok_a && st_proxy.cb_fired == 1 && st_proxy.cb_magic_ok == 1 &&
                    st_proxy.has_error == 0 && st_proxy.proxy_count == 2 &&
                    strcmp(st_proxy.p0_type, "kCFProxyTypeHTTP") == 0 &&
                    strcmp(st_proxy.p0_host, "127.0.0.1") == 0 && st_proxy.p0_port == 8080 &&
                    strcmp(st_proxy.p1_type, "kCFProxyTypeNone") == 0);
    g_checks++;
    if (!proxy_ok) {
        g_fails++;
    }
    printf("UNIT pac_file_proxy_match: err=%d count=%d p0=%s:%s:%d p1=%s ok=%d\n",
           st_proxy.has_error, st_proxy.proxy_count, st_proxy.p0_type, st_proxy.p0_host,
           st_proxy.p0_port, st_proxy.p1_type, proxy_ok);

    /* 2. Local file:// PAC script -> DIRECT */
    pac_unit_state_t st_direct;
    int rls_ok_b = 0;
    run_unit_case(pacURL, directTarget, &st_direct, &rls_ok_b);
    int direct_ok =
        (rls_ok_b && st_direct.cb_fired == 1 && st_direct.has_error == 0 &&
         st_direct.proxy_count == 1 && strcmp(st_direct.p0_type, "kCFProxyTypeNone") == 0);
    g_checks++;
    if (!direct_ok) {
        g_fails++;
    }
    printf("UNIT pac_file_direct_match: err=%d count=%d p0=%s ok=%d\n", st_direct.has_error,
           st_direct.proxy_count, st_direct.p0_type, direct_ok);

    /* 3. Deterministic clientContext retain & release on source teardown */
    int release_ok = (st_proxy.retain_count >= 1 && st_proxy.release_count >= 1 &&
                      st_direct.retain_count >= 1 && st_direct.release_count >= 1);
    g_checks++;
    if (!release_ok) {
        g_fails++;
    }
    printf("UNIT pac_client_context_release: retained=%d released=%d ok=%d\n",
           (st_proxy.retain_count >= 1 && st_direct.retain_count >= 1) ? 1 : 0,
           (st_proxy.release_count >= 1 && st_direct.release_count >= 1) ? 1 : 0, release_ok);

    remove(pac_path);
    CFRelease(proxyTarget);
    CFRelease(directTarget);
    CFRelease(pacURL);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-CFNETWORK-UNIT-DONE\n");
    return g_fails ? 1 : 0;
}
