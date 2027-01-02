/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_sysconfig_test.c
 * Host-first differential parity probe for APP-SHARED-SYSCONFIG-1
 * (SystemConfiguration.framework APIs imported by Firefox, VSCodium/Electron,
 *  Sublime Text, CotEditor, MacVim, and iTerm2).
 */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

static void check_str(const char *key, const char *got, const char *expected) {
    const char *safe = (got != NULL) ? got : "(null)";

    g_checks++;
    printf("CHECK %s: %s\n", key, safe);
    if (strcmp(safe, expected) != 0) {
        fprintf(stderr, "FAIL %s: got='%s' expected='%s'\n", key, safe, expected);
        g_fails++;
    }
}

static void check_cfstr(const char *key, CFStringRef s, const char *expected) {
    char buf[256];

    if (s == NULL) {
        check_str(key, NULL, expected);
        return;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        check_str(key, "<non-utf8>", expected);
        return;
    }
    check_str(key, buf, expected);
}

static int g_ctx_retain_count = 0;
static int g_ctx_release_count = 0;

static const void *test_ctx_retain(const void *info) {
    g_ctx_retain_count++;
    return info;
}

static void test_ctx_release(const void *info) {
    (void)info;
    g_ctx_release_count++;
}

static void dummy_ds_callback(SCDynamicStoreRef store, CFArrayRef changedKeys, void *info) {
    (void)store;
    (void)changedKeys;
    (void)info;
}

static void dummy_reach_callback(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags,
                                 void *info) {
    (void)target;
    (void)flags;
    (void)info;
}

static void test_type_ids_and_errors(void) {
    CFTypeID ds_tid = SCDynamicStoreGetTypeID();
    CFTypeID reach_tid = SCNetworkReachabilityGetTypeID();
    CFTypeID dict_tid = CFDictionaryGetTypeID();

    check_int("tid_ds_nonzero", ds_tid != 0 ? 1 : 0, 1);
    check_int("tid_reach_nonzero", reach_tid != 0 ? 1 : 0, 1);
    check_int("tid_ds_not_dict", ds_tid != dict_tid ? 1 : 0, 1);
    check_int("tid_reach_not_dict", reach_tid != dict_tid ? 1 : 0, 1);
    check_int("tid_ds_ne_reach", ds_tid != reach_tid ? 1 : 0, 1);

    const char *s_ok = SCErrorString(kSCStatusOK);
    const char *s_inv = SCErrorString(kSCStatusInvalidArgument);
    const char *s_nokey = SCErrorString(kSCStatusNoKey);
    const char *s_nosess = SCErrorString(kSCStatusNoStoreSession);

    check_int("errstr_ok_nonnull", (s_ok != NULL && s_ok[0] != '\0') ? 1 : 0, 1);
    check_int("errstr_inv_nonnull", (s_inv != NULL && s_inv[0] != '\0') ? 1 : 0, 1);
    check_int("errstr_nokey_nonnull", (s_nokey != NULL && s_nokey[0] != '\0') ? 1 : 0, 1);
    check_int("errstr_nosess_nonnull", (s_nosess != NULL && s_nosess[0] != '\0') ? 1 : 0, 1);
    check_str("errstr_ok_val", s_ok, "Success!");
    check_str("errstr_inv_val", s_inv, "Invalid argument");
    check_str("errstr_nokey_val", s_nokey, "No such key");
}

static void test_proxy_constants_and_keys(void) {
    /* Key proxy property constants imported by Firefox / VSCodium / Sublime Text */
    check_cfstr("prop_http_enable", kSCPropNetProxiesHTTPEnable, "HTTPEnable");
    check_cfstr("prop_http_proxy", kSCPropNetProxiesHTTPProxy, "HTTPProxy");
    check_cfstr("prop_http_port", kSCPropNetProxiesHTTPPort, "HTTPPort");
    check_cfstr("prop_https_enable", kSCPropNetProxiesHTTPSEnable, "HTTPSEnable");
    check_cfstr("prop_https_proxy", kSCPropNetProxiesHTTPSProxy, "HTTPSProxy");
    check_cfstr("prop_https_port", kSCPropNetProxiesHTTPSPort, "HTTPSPort");
    check_cfstr("prop_socks_enable", kSCPropNetProxiesSOCKSEnable, "SOCKSEnable");
    check_cfstr("prop_socks_proxy", kSCPropNetProxiesSOCKSProxy, "SOCKSProxy");
    check_cfstr("prop_socks_port", kSCPropNetProxiesSOCKSPort, "SOCKSPort");
    check_cfstr("prop_pac_enable", kSCPropNetProxiesProxyAutoConfigEnable, "ProxyAutoConfigEnable");
    check_cfstr("prop_pac_url", kSCPropNetProxiesProxyAutoConfigURLString,
                "ProxyAutoConfigURLString");
    check_cfstr("prop_exceptions", kSCPropNetProxiesExceptionsList, "ExceptionsList");
    check_cfstr("prop_excl_simple", kSCPropNetProxiesExcludeSimpleHostnames,
                "ExcludeSimpleHostnames");

    /* SCDynamicStoreKeyCreate* exact formatting */
    CFStringRef k_proxies = SCDynamicStoreKeyCreateProxies(NULL);
    check_cfstr("key_proxies", k_proxies, "State:/Network/Global/Proxies");
    if (k_proxies != NULL)
        CFRelease(k_proxies);

    CFStringRef k_proxies_def = SCDynamicStoreKeyCreateProxies(kCFAllocatorDefault);
    check_cfstr("key_proxies_def_alloc", k_proxies_def, "State:/Network/Global/Proxies");
    if (k_proxies_def != NULL)
        CFRelease(k_proxies_def);

    CFStringRef k_glob_state =
        SCDynamicStoreKeyCreateNetworkGlobalEntity(NULL, kSCDynamicStoreDomainState, kSCEntNetIPv4);
    check_cfstr("key_global_state_ipv4", k_glob_state, "State:/Network/Global/IPv4");
    if (k_glob_state != NULL)
        CFRelease(k_glob_state);

    CFStringRef k_glob_setup =
        SCDynamicStoreKeyCreateNetworkGlobalEntity(NULL, kSCDynamicStoreDomainSetup, kSCEntNetDNS);
    check_cfstr("key_global_setup_dns", k_glob_setup, "Setup:/Network/Global/DNS");
    if (k_glob_setup != NULL)
        CFRelease(k_glob_setup);

    CFStringRef k_glob_proxies = SCDynamicStoreKeyCreateNetworkGlobalEntity(
        NULL, kSCDynamicStoreDomainState, kSCEntNetProxies);
    check_cfstr("key_global_state_proxies", k_glob_proxies, "State:/Network/Global/Proxies");
    if (k_glob_proxies != NULL)
        CFRelease(k_glob_proxies);

    CFStringRef k_iface = SCDynamicStoreKeyCreateNetworkInterface(NULL, kSCDynamicStoreDomainState);
    check_cfstr("key_iface_state", k_iface, "State:/Network/Interface");
    if (k_iface != NULL)
        CFRelease(k_iface);

    CFStringRef k_if_ent = SCDynamicStoreKeyCreateNetworkInterfaceEntity(
        NULL, kSCDynamicStoreDomainState, CFSTR("en0"), kSCEntNetLink);
    check_cfstr("key_iface_ent_link", k_if_ent, "State:/Network/Interface/en0/Link");
    if (k_if_ent != NULL)
        CFRelease(k_if_ent);

    CFStringRef k_if_noent = SCDynamicStoreKeyCreateNetworkInterfaceEntity(
        NULL, kSCDynamicStoreDomainState, CFSTR("en0"), NULL);
    check_cfstr("key_iface_ent_null", k_if_noent, "State:/Network/Interface/en0");
    if (k_if_noent != NULL)
        CFRelease(k_if_noent);

    CFStringRef k_if_regex = SCDynamicStoreKeyCreateNetworkInterfaceEntity(
        NULL, kSCDynamicStoreDomainState, kSCCompAnyRegex, kSCEntNetIPv4);
    check_cfstr("key_iface_ent_regex", k_if_regex, "State:/Network/Interface/[^/]+/IPv4");
    if (k_if_regex != NULL)
        CFRelease(k_if_regex);

    CFStringRef k_svc_ent = SCDynamicStoreKeyCreateNetworkServiceEntity(
        NULL, kSCDynamicStoreDomainSetup, CFSTR("SVC-1"), kSCEntNetIPv4);
    check_cfstr("key_svc_ent_ipv4", k_svc_ent, "Setup:/Network/Service/SVC-1/IPv4");
    if (k_svc_ent != NULL)
        CFRelease(k_svc_ent);

    CFStringRef k_svc_noent = SCDynamicStoreKeyCreateNetworkServiceEntity(
        NULL, kSCDynamicStoreDomainState, CFSTR("SVC-1"), NULL);
    check_cfstr("key_svc_ent_null", k_svc_noent, "State:/Network/Service/SVC-1");
    if (k_svc_noent != NULL)
        CFRelease(k_svc_noent);

    CFStringRef k_svc_regex = SCDynamicStoreKeyCreateNetworkServiceEntity(
        NULL, kSCDynamicStoreDomainState, kSCCompAnyRegex, kSCEntNetDNS);
    check_cfstr("key_svc_ent_regex", k_svc_regex, "State:/Network/Service/[^/]+/DNS");
    if (k_svc_regex != NULL)
        CFRelease(k_svc_regex);

    CFStringRef k_console = SCDynamicStoreKeyCreateConsoleUser(NULL);
    check_cfstr("key_console_user", k_console, "State:/Users/ConsoleUser");
    if (k_console != NULL)
        CFRelease(k_console);

    CFStringRef k_hostnames = SCDynamicStoreKeyCreateHostNames(NULL);
    check_cfstr("key_hostnames", k_hostnames, "Setup:/Network/HostNames");
    if (k_hostnames != NULL)
        CFRelease(k_hostnames);
}

static void test_dynamic_store(void) {
    CFStringRef null_str = NULL;
    SCDynamicStoreRef null_store = NULL;

    /* NULL name is valid on macOS and returns a live SCDynamicStoreRef */
    SCDynamicStoreRef null_name_store = SCDynamicStoreCreate(NULL, null_str, NULL, NULL);
    check_int("ds_create_null_name", null_name_store != NULL ? 1 : 0, 1);
    check_int("ds_create_null_name_type",
              (null_name_store != NULL && CFGetTypeID(null_name_store) == SCDynamicStoreGetTypeID())
                  ? 1
                  : 0,
              1);
    check_int("ds_create_null_name_err", SCError(), kSCStatusOK);
    if (null_name_store != NULL)
        CFRelease(null_name_store);

    /* Valid store with context retain/release */
    int dummy_info = 42;
    g_ctx_retain_count = 0;
    g_ctx_release_count = 0;
    SCDynamicStoreContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.version = 0;
    ctx.info = &dummy_info;
    ctx.retain = test_ctx_retain;
    ctx.release = test_ctx_release;

    SCDynamicStoreRef store =
        SCDynamicStoreCreate(NULL, CFSTR("app_shared_sysconfig_test"), dummy_ds_callback, &ctx);
    check_int("ds_create_nonnull", store != NULL ? 1 : 0, 1);
    check_int("ds_create_type_match",
              (store != NULL && CFGetTypeID(store) == SCDynamicStoreGetTypeID()) ? 1 : 0, 1);
    check_int("ds_ctx_retained", g_ctx_retain_count, 1);

    /* SCDynamicStoreCopyProxies with valid store and NULL store */
    CFDictionaryRef proxies = SCDynamicStoreCopyProxies(store);
    check_int("ds_copy_proxies_nonnull", proxies != NULL ? 1 : 0, 1);
    check_int("ds_copy_proxies_is_dict",
              (proxies != NULL && CFGetTypeID(proxies) == CFDictionaryGetTypeID()) ? 1 : 0, 1);
    if (proxies != NULL)
        CFRelease(proxies);

    CFDictionaryRef proxies_null = SCDynamicStoreCopyProxies(NULL);
    check_int("ds_copy_proxies_null_store_nonnull", proxies_null != NULL ? 1 : 0, 1);
    check_int(
        "ds_copy_proxies_null_store_is_dict",
        (proxies_null != NULL && CFGetTypeID(proxies_null) == CFDictionaryGetTypeID()) ? 1 : 0, 1);
    if (proxies_null != NULL)
        CFRelease(proxies_null);

    /* SCDynamicStoreCopyConsoleUser with valid store and NULL store */
    uid_t uid1 = (uid_t)-1;
    gid_t gid1 = (gid_t)-1;
    CFStringRef user1 = SCDynamicStoreCopyConsoleUser(store, &uid1, &gid1);
    check_int("ds_console_user_nonnull", user1 != NULL ? 1 : 0, 1);
    check_int("ds_console_user_is_str",
              (user1 != NULL && CFGetTypeID(user1) == CFStringGetTypeID()) ? 1 : 0, 1);
    check_int("ds_console_user_nonempty", (user1 != NULL && CFStringGetLength(user1) > 0) ? 1 : 0,
              1);
    check_int("ds_console_user_uid_set", uid1 != (uid_t)-1 ? 1 : 0, 1);
    check_int("ds_console_user_gid_set", gid1 != (gid_t)-1 ? 1 : 0, 1);
    if (user1 != NULL)
        CFRelease(user1);

    CFStringRef user_null = SCDynamicStoreCopyConsoleUser(NULL, NULL, NULL);
    check_int("ds_console_user_null_store_nonnull", user_null != NULL ? 1 : 0, 1);
    check_int("ds_console_user_null_store_is_str",
              (user_null != NULL && CFGetTypeID(user_null) == CFStringGetTypeID()) ? 1 : 0, 1);
    if (user_null != NULL)
        CFRelease(user_null);

    /* SCDynamicStoreCopyLocalHostName with valid store and NULL store */
    CFStringRef lhn1 = SCDynamicStoreCopyLocalHostName(store);
    check_int("ds_local_hostname_nonnull", lhn1 != NULL ? 1 : 0, 1);
    check_int("ds_local_hostname_is_str",
              (lhn1 != NULL && CFGetTypeID(lhn1) == CFStringGetTypeID()) ? 1 : 0, 1);
    check_int("ds_local_hostname_nonempty", (lhn1 != NULL && CFStringGetLength(lhn1) > 0) ? 1 : 0,
              1);
    if (lhn1 != NULL)
        CFRelease(lhn1);

    CFStringRef lhn_null = SCDynamicStoreCopyLocalHostName(NULL);
    check_int("ds_local_hostname_null_store_nonnull", lhn_null != NULL ? 1 : 0, 1);
    check_int("ds_local_hostname_null_store_is_str",
              (lhn_null != NULL && CFGetTypeID(lhn_null) == CFStringGetTypeID()) ? 1 : 0, 1);
    if (lhn_null != NULL)
        CFRelease(lhn_null);

    /* SCDynamicStoreSetNotificationKeys + CreateRunLoopSource */
    CFStringRef watch_key = SCDynamicStoreKeyCreateProxies(NULL);
    CFArrayRef keys_arr = CFArrayCreate(NULL, (const void **)&watch_key, 1, &kCFTypeArrayCallBacks);
    Boolean set_ok = SCDynamicStoreSetNotificationKeys(store, keys_arr, NULL);
    check_int("ds_set_notif_keys_ok", set_ok ? 1 : 0, 1);
    Boolean set_null_store = SCDynamicStoreSetNotificationKeys(null_store, keys_arr, NULL);
    check_int("ds_set_notif_keys_null_store", set_null_store ? 1 : 0, 0);
    check_int("ds_set_notif_keys_null_store_err", SCError(), kSCStatusNoStoreSession);
    if (keys_arr != NULL)
        CFRelease(keys_arr);
    if (watch_key != NULL)
        CFRelease(watch_key);

    CFRunLoopSourceRef rls = SCDynamicStoreCreateRunLoopSource(NULL, store, 0);
    check_int("ds_create_rls_nonnull", rls != NULL ? 1 : 0, 1);
    check_int("ds_create_rls_is_rls",
              (rls != NULL && CFGetTypeID(rls) == CFRunLoopSourceGetTypeID()) ? 1 : 0, 1);
    if (rls != NULL) {
        CFRunLoopRef rl = CFRunLoopGetCurrent();
        CFRunLoopAddSource(rl, rls, kCFRunLoopCommonModes);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
        CFRunLoopRemoveSource(rl, rls, kCFRunLoopCommonModes);
        CFRelease(rls);
    }

    CFRunLoopSourceRef rls_null = SCDynamicStoreCreateRunLoopSource(NULL, null_store, 0);
    check_int("ds_create_rls_null_store", rls_null == NULL ? 1 : 0, 1);
    check_int("ds_create_rls_null_store_err", SCError(), kSCStatusNoStoreSession);

    if (store != NULL)
        CFRelease(store);
    check_int("ds_ctx_released", g_ctx_release_count, 1);
}

static void test_reachability(void) {
    const struct sockaddr *null_sa = NULL;
    const char *null_cstr = NULL;
    SCNetworkReachabilityRef null_reach = NULL;
    SCNetworkReachabilityFlags *null_flags = NULL;
    CFRunLoopRef null_rl = NULL;
    CFStringRef null_mode = NULL;

    /* Invalid CreateWithAddress inputs */
    SCNetworkReachabilityRef bad_null = SCNetworkReachabilityCreateWithAddress(NULL, null_sa);
    check_int("reach_addr_null", bad_null == NULL ? 1 : 0, 1);
    check_int("reach_addr_null_err", SCError(), kSCStatusInvalidArgument);

    struct sockaddr sa_unspec;
    memset(&sa_unspec, 0, sizeof(sa_unspec));
    sa_unspec.sa_len = sizeof(sa_unspec);
    sa_unspec.sa_family = AF_UNSPEC;
    SCNetworkReachabilityRef bad_unspec = SCNetworkReachabilityCreateWithAddress(NULL, &sa_unspec);
    check_int("reach_addr_unspec", bad_unspec == NULL ? 1 : 0, 1);
    check_int("reach_addr_unspec_err", SCError(), kSCStatusInvalidArgument);

    struct sockaddr_un sa_unix;
    memset(&sa_unix, 0, sizeof(sa_unix));
    sa_unix.sun_len = sizeof(sa_unix);
    sa_unix.sun_family = AF_UNIX;
    SCNetworkReachabilityRef bad_unix =
        SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&sa_unix);
    check_int("reach_addr_unix", bad_unix == NULL ? 1 : 0, 1);
    check_int("reach_addr_unix_err", SCError(), kSCStatusInvalidArgument);

    /* Valid IPv4 loopback 127.0.0.1 */
    struct sockaddr_in sin_lo;
    memset(&sin_lo, 0, sizeof(sin_lo));
    sin_lo.sin_len = sizeof(sin_lo);
    sin_lo.sin_family = AF_INET;
    sin_lo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    SCNetworkReachabilityRef r_lo4 =
        SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&sin_lo);
    check_int("reach_lo4_nonnull", r_lo4 != NULL ? 1 : 0, 1);
    check_int("reach_lo4_type_match",
              (r_lo4 != NULL && CFGetTypeID(r_lo4) == SCNetworkReachabilityGetTypeID()) ? 1 : 0, 1);

    SCNetworkReachabilityFlags flags = 0;
    Boolean ok = SCNetworkReachabilityGetFlags(r_lo4, &flags);
    check_int("reach_lo4_getflags_ok", ok ? 1 : 0, 1);
    check_int("reach_lo4_reachable", (flags & kSCNetworkReachabilityFlagsReachable) ? 1 : 0, 1);
    check_int("reach_lo4_local", (flags & kSCNetworkReachabilityFlagsIsLocalAddress) ? 1 : 0, 1);
    check_int("reach_lo4_direct", (flags & kSCNetworkReachabilityFlagsIsDirect) ? 1 : 0, 1);

    /* Valid IPv6 loopback ::1 */
    struct sockaddr_in6 sin6_lo;
    memset(&sin6_lo, 0, sizeof(sin6_lo));
    sin6_lo.sin6_len = sizeof(sin6_lo);
    sin6_lo.sin6_family = AF_INET6;
    sin6_lo.sin6_addr = in6addr_loopback;

    SCNetworkReachabilityRef r_lo6 =
        SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&sin6_lo);
    check_int("reach_lo6_nonnull", r_lo6 != NULL ? 1 : 0, 1);
    flags = 0;
    ok = SCNetworkReachabilityGetFlags(r_lo6, &flags);
    check_int("reach_lo6_getflags_ok", ok ? 1 : 0, 1);
    check_int("reach_lo6_reachable", (flags & kSCNetworkReachabilityFlagsReachable) ? 1 : 0, 1);
    check_int("reach_lo6_local", (flags & kSCNetworkReachabilityFlagsIsLocalAddress) ? 1 : 0, 1);
    check_int("reach_lo6_direct", (flags & kSCNetworkReachabilityFlagsIsDirect) ? 1 : 0, 1);
    if (r_lo6 != NULL)
        CFRelease(r_lo6);

    /* Valid IPv4 0.0.0.0 (INADDR_ANY) */
    struct sockaddr_in sin_any;
    memset(&sin_any, 0, sizeof(sin_any));
    sin_any.sin_len = sizeof(sin_any);
    sin_any.sin_family = AF_INET;
    sin_any.sin_addr.s_addr = htonl(INADDR_ANY);

    SCNetworkReachabilityRef r_any =
        SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&sin_any);
    check_int("reach_any4_nonnull", r_any != NULL ? 1 : 0, 1);
    flags = 0;
    ok = SCNetworkReachabilityGetFlags(r_any, &flags);
    check_int("reach_any4_getflags_ok", ok ? 1 : 0, 1);
    if (r_any != NULL)
        CFRelease(r_any);

    /* CreateWithAddressPair: both NULL -> NULL, invalid family -> NULL, valid pair -> non-NULL */
    SCNetworkReachabilityRef pair_both_null =
        SCNetworkReachabilityCreateWithAddressPair(NULL, NULL, NULL);
    check_int("reach_pair_both_null", pair_both_null == NULL ? 1 : 0, 1);
    check_int("reach_pair_both_null_err", SCError(), kSCStatusInvalidArgument);

    SCNetworkReachabilityRef pair_bad_local = SCNetworkReachabilityCreateWithAddressPair(
        NULL, &sa_unspec, (const struct sockaddr *)&sin_lo);
    check_int("reach_pair_bad_local", pair_bad_local == NULL ? 1 : 0, 1);
    check_int("reach_pair_bad_local_err", SCError(), kSCStatusInvalidArgument);

    SCNetworkReachabilityRef pair_bad_remote = SCNetworkReachabilityCreateWithAddressPair(
        NULL, (const struct sockaddr *)&sin_lo, &sa_unspec);
    check_int("reach_pair_bad_remote", pair_bad_remote == NULL ? 1 : 0, 1);
    check_int("reach_pair_bad_remote_err", SCError(), kSCStatusInvalidArgument);

    SCNetworkReachabilityRef pair_valid = SCNetworkReachabilityCreateWithAddressPair(
        NULL, (const struct sockaddr *)&sin_lo, (const struct sockaddr *)&sin_lo);
    check_int("reach_pair_valid_nonnull", pair_valid != NULL ? 1 : 0, 1);
    flags = 0;
    ok = SCNetworkReachabilityGetFlags(pair_valid, &flags);
    check_int("reach_pair_valid_getflags_ok", ok ? 1 : 0, 1);
    check_int("reach_pair_valid_reachable", (flags & kSCNetworkReachabilityFlagsReachable) ? 1 : 0,
              1);
    if (pair_valid != NULL)
        CFRelease(pair_valid);

    /* CreateWithName: NULL / empty -> NULL, "localhost" -> non-NULL */
    SCNetworkReachabilityRef name_null = SCNetworkReachabilityCreateWithName(NULL, null_cstr);
    check_int("reach_name_null", name_null == NULL ? 1 : 0, 1);
    check_int("reach_name_null_err", SCError(), kSCStatusInvalidArgument);

    SCNetworkReachabilityRef name_empty = SCNetworkReachabilityCreateWithName(NULL, "");
    check_int("reach_name_empty", name_empty == NULL ? 1 : 0, 1);
    check_int("reach_name_empty_err", SCError(), kSCStatusInvalidArgument);

    SCNetworkReachabilityRef name_lo = SCNetworkReachabilityCreateWithName(NULL, "localhost");
    check_int("reach_name_lo_nonnull", name_lo != NULL ? 1 : 0, 1);
    flags = 0;
    ok = SCNetworkReachabilityGetFlags(name_lo, &flags);
    check_int("reach_name_lo_getflags_ok", ok ? 1 : 0, 1);
    check_int("reach_name_lo_reachable", (flags & kSCNetworkReachabilityFlagsReachable) ? 1 : 0, 1);
    if (name_lo != NULL)
        CFRelease(name_lo);

    /* GetFlags invalid / NULL target */
    check_int("reach_getflags_null_target",
              SCNetworkReachabilityGetFlags(null_reach, &flags) ? 1 : 0, 0);
    check_int("reach_getflags_null_target_err", SCError(), kSCStatusInvalidArgument);
    (void)null_flags;

    /* SetCallback + ScheduleWithRunLoop + UnscheduleFromRunLoop + CFRelease lifecycle */
    int reach_info = 99;
    g_ctx_retain_count = 0;
    g_ctx_release_count = 0;
    SCNetworkReachabilityContext rctx;
    memset(&rctx, 0, sizeof(rctx));
    rctx.version = 0;
    rctx.info = &reach_info;
    rctx.retain = test_ctx_retain;
    rctx.release = test_ctx_release;

    check_int("reach_setcb_ok",
              SCNetworkReachabilitySetCallback(r_lo4, dummy_reach_callback, &rctx) ? 1 : 0, 1);
    check_int("reach_ctx_retained", g_ctx_retain_count, 1);

    CFRunLoopRef rl = CFRunLoopGetCurrent();
    check_int("reach_sched_ok",
              SCNetworkReachabilityScheduleWithRunLoop(r_lo4, rl, kCFRunLoopCommonModes) ? 1 : 0,
              1);

    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);

    check_int("reach_unsched_ok",
              SCNetworkReachabilityUnscheduleFromRunLoop(r_lo4, rl, kCFRunLoopCommonModes) ? 1 : 0,
              1);
    (void)null_rl;
    (void)null_mode;

    /* Clear callback via NULL callout -> releases context */
    check_int("reach_clearcb_ok", SCNetworkReachabilitySetCallback(r_lo4, NULL, NULL) ? 1 : 0, 1);
    check_int("reach_ctx_released_on_clear", g_ctx_release_count, 1);

    if (r_lo4 != NULL)
        CFRelease(r_lo4);

    /* Fresh unscheduled reachability with context -> verify release on CFRelease */
    SCNetworkReachabilityRef r_cb =
        SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&sin_lo);
    check_int("reach_setcb2_ok",
              (r_cb != NULL && SCNetworkReachabilitySetCallback(r_cb, dummy_reach_callback, &rctx))
                  ? 1
                  : 0,
              1);
    check_int("reach_ctx_retained2", g_ctx_retain_count, 2);
    if (r_cb != NULL)
        CFRelease(r_cb);
    check_int("reach_ctx_released_on_cfrelease", g_ctx_release_count, 2);
}

extern Boolean SCPreferencesSetHostName(SCPreferencesRef prefs, CFStringRef name);

static void test_preferences_system_names(void) {
    char pathbuf[128];
    snprintf(pathbuf, sizeof(pathbuf), "/tmp/eden_sc_prefs_%d.plist", (int)getpid());
    unlink(pathbuf);

    CFStringRef prefsId = CFStringCreateWithCString(NULL, pathbuf, kCFStringEncodingUTF8);
    SCPreferencesRef prefs = SCPreferencesCreate(NULL, CFSTR("sysconfig_test"), prefsId);
    check_int("prefs_create_nonnull", prefs != NULL ? 1 : 0, 1);

    if (prefs != NULL) {
        /* Order 1: ComputerName then HostName -> both must survive */
        check_int("prefs_set_comp1",
                  SCPreferencesSetComputerName(prefs, CFSTR("EdenBox"), kCFStringEncodingUTF8) ? 1
                                                                                               : 0,
                  1);
        check_int("prefs_set_host1", SCPreferencesSetHostName(prefs, CFSTR("edenbox.lan")) ? 1 : 0,
                  1);
        CFDictionaryRef sys1 = SCPreferencesPathGetValue(prefs, CFSTR("/System/System"));
        check_int("prefs_sys1_nonnull", sys1 != NULL ? 1 : 0, 1);
        check_cfstr("prefs_sys1_comp",
                    sys1 != NULL ? (CFStringRef)CFDictionaryGetValue(sys1, CFSTR("ComputerName"))
                                 : NULL,
                    "EdenBox");
        check_cfstr("prefs_sys1_host",
                    sys1 != NULL ? (CFStringRef)CFDictionaryGetValue(sys1, CFSTR("HostName"))
                                 : NULL,
                    "edenbox.lan");

        /* Order 2: HostName then ComputerName -> both must survive */
        check_int("prefs_set_host2", SCPreferencesSetHostName(prefs, CFSTR("newhost.lan")) ? 1 : 0,
                  1);
        check_int(
            "prefs_set_comp2",
            SCPreferencesSetComputerName(prefs, CFSTR("NewBox"), kCFStringEncodingUTF8) ? 1 : 0, 1);
        CFDictionaryRef sys2 = SCPreferencesPathGetValue(prefs, CFSTR("/System/System"));
        check_int("prefs_sys2_nonnull", sys2 != NULL ? 1 : 0, 1);
        check_cfstr("prefs_sys2_comp",
                    sys2 != NULL ? (CFStringRef)CFDictionaryGetValue(sys2, CFSTR("ComputerName"))
                                 : NULL,
                    "NewBox");
        check_cfstr("prefs_sys2_host",
                    sys2 != NULL ? (CFStringRef)CFDictionaryGetValue(sys2, CFSTR("HostName"))
                                 : NULL,
                    "newhost.lan");

        /* Clearing HostName via NULL must keep ComputerName intact */
        check_int("prefs_clear_host", SCPreferencesSetHostName(prefs, NULL) ? 1 : 0, 1);
        CFDictionaryRef sys3 = SCPreferencesPathGetValue(prefs, CFSTR("/System/System"));
        check_cfstr("prefs_sys3_comp",
                    sys3 != NULL ? (CFStringRef)CFDictionaryGetValue(sys3, CFSTR("ComputerName"))
                                 : NULL,
                    "NewBox");
        check_int("prefs_sys3_host_gone",
                  (sys3 != NULL && CFDictionaryGetValue(sys3, CFSTR("HostName")) == NULL) ? 1 : 0,
                  1);

        CFRelease(prefs);
    }
    if (prefsId != NULL)
        CFRelease(prefsId);
    unlink(pathbuf);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_type_ids_and_errors();
    test_proxy_constants_and_keys();
    test_dynamic_store();
    test_reachability();
    test_preferences_system_names();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-SYSCONFIG-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}

#pragma clang diagnostic pop
