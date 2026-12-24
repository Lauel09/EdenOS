/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_keychain_test.c — Differential parity test for APP-SHARED-KEYCHAIN-1
 * Covers Security.framework Keychain & SecItem* APIs imported by VSCodium
 * (Chromium/Electron safeStorage), Firefox, iTerm2, Transmission, and VLC.
 *
 * Runs headlessly against an isolated temporary file-backed keychain in /tmp
 * created via SecKeychainCreate and removed via SecKeychainDelete on exit.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long long got, long long want) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, got);
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%lld want=%lld\n", key, got, want);
        g_fails++;
    }
}

static void check_bool(const char *key, bool got, bool want) {
    check_int(key, got ? 1 : 0, want ? 1 : 0);
}

static CFDataRef make_data(const char *s) {
    return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)s, (CFIndex)strlen(s));
}

static bool cfdata_eq_str(CFTypeRef obj, const char *want) {
    if (!obj || CFGetTypeID(obj) != CFDataGetTypeID())
        return false;
    CFDataRef d = (CFDataRef)obj;
    size_t wlen = strlen(want);
    if ((size_t)CFDataGetLength(d) != wlen)
        return false;
    return memcmp(CFDataGetBytePtr(d), want, wlen) == 0;
}

static bool cfstring_eq_str(CFTypeRef obj, const char *want) {
    if (!obj || CFGetTypeID(obj) != CFStringGetTypeID())
        return false;
    CFStringRef w = CFStringCreateWithCString(kCFAllocatorDefault, want, kCFStringEncodingUTF8);
    if (!w)
        return false;
    bool eq = CFEqual(obj, w);
    CFRelease(w);
    return eq;
}

static CFArrayRef make_search_list(SecKeychainRef kc) {
    const void *vals[1] = {kc};
    return CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
}

static CFMutableDictionaryRef make_gen_query(SecKeychainRef kc, CFStringRef service,
                                             CFStringRef account, bool for_add) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    if (service)
        CFDictionarySetValue(d, kSecAttrService, service);
    if (account)
        CFDictionarySetValue(d, kSecAttrAccount, account);
    if (kc) {
        if (for_add) {
            CFDictionarySetValue(d, kSecUseKeychain, kc);
        } else {
            CFArrayRef sl = make_search_list(kc);
            CFDictionarySetValue(d, kSecMatchSearchList, sl);
            CFRelease(sl);
        }
    }
    return d;
}

static CFMutableDictionaryRef make_inet_query(SecKeychainRef kc, CFStringRef server,
                                              CFStringRef account, int port, CFStringRef path,
                                              bool for_add) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassInternetPassword);
    if (server)
        CFDictionarySetValue(d, kSecAttrServer, server);
    if (account)
        CFDictionarySetValue(d, kSecAttrAccount, account);
    if (port > 0) {
        CFNumberRef pnum = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
        CFDictionarySetValue(d, kSecAttrPort, pnum);
        CFRelease(pnum);
    }
    if (path)
        CFDictionarySetValue(d, kSecAttrPath, path);
    CFDictionarySetValue(d, kSecAttrProtocol, kSecAttrProtocolHTTPS);
    CFDictionarySetValue(d, kSecAttrAuthenticationType, kSecAttrAuthenticationTypeDefault);
    if (kc) {
        if (for_add) {
            CFDictionarySetValue(d, kSecUseKeychain, kc);
        } else {
            CFArrayRef sl = make_search_list(kc);
            CFDictionarySetValue(d, kSecMatchSearchList, sl);
            CFRelease(sl);
        }
    }
    return d;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int main(void) {
    char kc_path[256];
    char missing_path[256];
    pid_t pid = getpid();
    snprintf(kc_path, sizeof(kc_path), "/tmp/eden_kc_parity_%ld.keychain-db", (long)pid);
    snprintf(missing_path, sizeof(missing_path), "/tmp/eden_kc_missing_%ld.keychain-db", (long)pid);
    unlink(kc_path);
    unlink(missing_path);

    const char *kc_pass = "eden-parity-pass-42";

    /* ---- 0. In-process parameter validation & safe-free invariants ---- */
    CFDictionaryRef empty_dict =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    check_int("secitem_add_empty_status", SecItemAdd(empty_dict, NULL), errSecParam);
    check_int("secitem_copy_empty_status", SecItemCopyMatching(empty_dict, NULL), errSecParam);
    check_int("secitem_update_empty_status", SecItemUpdate(empty_dict, empty_dict), errSecParam);
    check_int("secitem_delete_empty_status", SecItemDelete(empty_dict), errSecParam);
    CFRelease(empty_dict);

    SecKeychainRef bad_kc = NULL;
    check_int("kc_create_empty_path_status",
              SecKeychainCreate("", (UInt32)strlen(kc_pass), kc_pass, false, NULL, &bad_kc),
              errSecParam);
    check_bool("kc_create_empty_path_null", bad_kc == NULL, true);

    /* Null free content must be safe and succeed. */
    check_int("legacy_free_null_status", SecKeychainItemFreeContent(NULL, NULL), errSecSuccess);

    /* Open missing keychain path: SecKeychainOpen succeeds lazily, GetStatus fails. */
    SecKeychainRef kc_missing = NULL;
    OSStatus st = SecKeychainOpen(missing_path, &kc_missing);
    check_int("kc_open_missing_status", st, errSecSuccess);
    check_bool("kc_open_missing_nonnull", kc_missing != NULL, true);
    SecKeychainStatus missing_stat = 0;
    st = kc_missing ? SecKeychainGetStatus(kc_missing, &missing_stat) : -1;
    check_int("kc_missing_getstatus", st, errSecNoSuchKeychain);
    if (kc_missing)
        CFRelease(kc_missing);

    /* ---- 1. Temporary file-backed keychain lifecycle ---- */
    SecKeychainRef kc = NULL;
    st = SecKeychainCreate(kc_path, (UInt32)strlen(kc_pass), kc_pass, false, NULL, &kc);
    check_int("kc_create_status", st, errSecSuccess);
    check_bool("kc_create_nonnull", kc != NULL, true);

    struct stat sb;
    check_bool("kc_create_file_exists", stat(kc_path, &sb) == 0, true);

    /* Duplicate create at same path must fail with errSecDuplicateKeychain (-25296). */
    SecKeychainRef dup_kc = NULL;
    st = SecKeychainCreate(kc_path, (UInt32)strlen(kc_pass), kc_pass, false, NULL, &dup_kc);
    check_int("kc_create_dup_status", st, errSecDuplicateKeychain);
    check_bool("kc_create_dup_null", dup_kc == NULL, true);

    if (!kc) {
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-KEYCHAIN-PROBE-DONE\n");
        return 1;
    }

    /* Status of freshly created keychain: unlocked, readable, writable. */
    SecKeychainStatus kc_stat = 0;
    st = SecKeychainGetStatus(kc, &kc_stat);
    check_int("kc_status_ok", st, errSecSuccess);
    check_bool("kc_status_unlocked", (kc_stat & kSecUnlockStateStatus) != 0, true);
    check_bool("kc_status_readable", (kc_stat & kSecReadPermStatus) != 0, true);
    check_bool("kc_status_writable", (kc_stat & kSecWritePermStatus) != 0, true);

    /* Open existing keychain path. */
    SecKeychainRef kc_opened = NULL;
    st = SecKeychainOpen(kc_path, &kc_opened);
    check_int("kc_open_existing_status", st, errSecSuccess);
    check_bool("kc_open_existing_nonnull", kc_opened != NULL, true);
    SecKeychainStatus opened_stat = 0;
    st = kc_opened ? SecKeychainGetStatus(kc_opened, &opened_stat) : -1;
    check_int("kc_open_existing_getstatus", st, errSecSuccess);
    if (kc_opened)
        CFRelease(kc_opened);

    /* ---- 2. SecItem* Generic Password lifecycle ---- */
    CFStringRef svc1 = CFSTR("org.edenos.parity.svc");
    CFStringRef acct1 = CFSTR("alice@example.test");
    CFStringRef acct2 = CFSTR("bob@example.test");

    /* Missing item lookup -> errSecItemNotFound (-25300). */
    CFMutableDictionaryRef q_miss = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_miss, kSecReturnData, kCFBooleanTrue);
    CFTypeRef res = NULL;
    check_int("gen_missing_copy_status", SecItemCopyMatching(q_miss, &res), errSecItemNotFound);
    check_bool("gen_missing_copy_null", res == NULL, true);
    check_int("gen_missing_null_res_status", SecItemCopyMatching(q_miss, NULL), errSecItemNotFound);
    CFRelease(q_miss);

    /* Add generic password #1 with NULL result pointer. */
    CFMutableDictionaryRef add1 = make_gen_query(kc, svc1, acct1, true);
    CFDataRef pw1 = make_data("secret-alpha-1");
    CFDictionarySetValue(add1, kSecValueData, pw1);
    CFDictionarySetValue(add1, kSecAttrLabel, CFSTR("Alpha Label"));
    CFDictionarySetValue(add1, kSecAttrComment, CFSTR("Initial comment"));
    check_int("gen_add1_status", SecItemAdd(add1, NULL), errSecSuccess);

    /* Duplicate add -> errSecDuplicateItem (-25299). */
    check_int("gen_add1_dup_status", SecItemAdd(add1, NULL), errSecDuplicateItem);
    CFRelease(pw1);
    CFRelease(add1);

    /* CopyMatching: kSecReturnData only. */
    CFMutableDictionaryRef q_data = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_data, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q_data, kSecMatchLimit, kSecMatchLimitOne);
    res = NULL;
    check_int("gen_copy_data_status", SecItemCopyMatching(q_data, &res), errSecSuccess);
    check_bool("gen_copy_data_match", cfdata_eq_str(res, "secret-alpha-1"), true);
    if (res)
        CFRelease(res);
    /* NULL result pointer on matching query -> errSecSuccess. */
    check_int("gen_copy_null_res_status", SecItemCopyMatching(q_data, NULL), errSecSuccess);
    CFRelease(q_data);

    /* CopyMatching: kSecReturnAttributes only. */
    CFMutableDictionaryRef q_attr = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_attr, kSecReturnAttributes, kCFBooleanTrue);
    CFDictionarySetValue(q_attr, kSecMatchLimit, kSecMatchLimitOne);
    res = NULL;
    check_int("gen_copy_attrs_status", SecItemCopyMatching(q_attr, &res), errSecSuccess);
    bool attrs_is_dict = (res && CFGetTypeID(res) == CFDictionaryGetTypeID());
    check_bool("gen_copy_attrs_is_dict", attrs_is_dict, true);
    if (attrs_is_dict) {
        CFDictionaryRef rd = (CFDictionaryRef)res;
        check_bool(
            "gen_copy_attrs_svc",
            cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrService), "org.edenos.parity.svc"),
            true);
        check_bool("gen_copy_attrs_acct",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrAccount), "alice@example.test"),
                   true);
        check_bool("gen_copy_attrs_label",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrLabel), "Alpha Label"), true);
        check_bool("gen_copy_attrs_comment",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrComment), "Initial comment"),
                   true);
        check_bool("gen_copy_attrs_no_data", CFDictionaryGetValue(rd, kSecValueData) == NULL, true);
    } else {
        check_bool("gen_copy_attrs_svc", false, true);
        check_bool("gen_copy_attrs_acct", false, true);
        check_bool("gen_copy_attrs_label", false, true);
        check_bool("gen_copy_attrs_comment", false, true);
        check_bool("gen_copy_attrs_no_data", false, true);
    }
    if (res)
        CFRelease(res);
    CFRelease(q_attr);

    /* CopyMatching: combined kSecReturnData | kSecReturnAttributes. */
    CFMutableDictionaryRef q_both = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_both, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q_both, kSecReturnAttributes, kCFBooleanTrue);
    CFDictionarySetValue(q_both, kSecMatchLimit, kSecMatchLimitOne);
    res = NULL;
    check_int("gen_copy_both_status", SecItemCopyMatching(q_both, &res), errSecSuccess);
    bool both_is_dict = (res && CFGetTypeID(res) == CFDictionaryGetTypeID());
    check_bool("gen_copy_both_is_dict", both_is_dict, true);
    if (both_is_dict) {
        CFDictionaryRef rd = (CFDictionaryRef)res;
        check_bool("gen_copy_both_data",
                   cfdata_eq_str(CFDictionaryGetValue(rd, kSecValueData), "secret-alpha-1"), true);
        check_bool("gen_copy_both_label",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrLabel), "Alpha Label"), true);
    } else {
        check_bool("gen_copy_both_data", false, true);
        check_bool("gen_copy_both_label", false, true);
    }
    if (res)
        CFRelease(res);
    CFRelease(q_both);

    /* CopyMatching: kSecReturnRef. */
    CFMutableDictionaryRef q_ref = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_ref, kSecReturnRef, kCFBooleanTrue);
    CFDictionarySetValue(q_ref, kSecMatchLimit, kSecMatchLimitOne);
    res = NULL;
    check_int("gen_copy_ref_status", SecItemCopyMatching(q_ref, &res), errSecSuccess);
    bool ref_ok = (res && CFGetTypeID(res) == SecKeychainItemGetTypeID());
    check_bool("gen_copy_ref_type", ref_ok, true);
    if (res)
        CFRelease(res);
    CFRelease(q_ref);

    /* Add generic password #2 under same service to test kSecMatchLimitOne vs kSecMatchLimitAll. */
    CFMutableDictionaryRef add2 = make_gen_query(kc, svc1, acct2, true);
    CFDataRef pw2 = make_data("secret-beta-2");
    CFDictionarySetValue(add2, kSecValueData, pw2);
    CFDictionarySetValue(add2, kSecAttrLabel, CFSTR("Beta Label"));
    CFDictionarySetValue(add2, kSecReturnRef, kCFBooleanTrue);
    CFTypeRef add2_res = NULL;
    check_int("gen_add2_ref_status", SecItemAdd(add2, &add2_res), errSecSuccess);
    check_bool("gen_add2_ref_type", add2_res && CFGetTypeID(add2_res) == SecKeychainItemGetTypeID(),
               true);
    if (add2_res)
        CFRelease(add2_res);
    CFRelease(pw2);
    CFRelease(add2);

    /* kSecMatchLimitOne on service with 2 items -> single CFDataRef. */
    CFMutableDictionaryRef q_lim1 = make_gen_query(kc, svc1, NULL, false);
    CFDictionarySetValue(q_lim1, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q_lim1, kSecMatchLimit, kSecMatchLimitOne);
    res = NULL;
    check_int("gen_limit_one_status", SecItemCopyMatching(q_lim1, &res), errSecSuccess);
    check_bool("gen_limit_one_is_data", res && CFGetTypeID(res) == CFDataGetTypeID(), true);
    if (res)
        CFRelease(res);
    CFRelease(q_lim1);

    /* kSecMatchLimitAll on service with 2 items -> CFArrayRef of count 2. */
    CFMutableDictionaryRef q_limall = make_gen_query(kc, svc1, NULL, false);
    CFDictionarySetValue(q_limall, kSecReturnAttributes, kCFBooleanTrue);
    CFDictionarySetValue(q_limall, kSecMatchLimit, kSecMatchLimitAll);
    res = NULL;
    check_int("gen_limit_all_status", SecItemCopyMatching(q_limall, &res), errSecSuccess);
    bool all_is_arr = (res && CFGetTypeID(res) == CFArrayGetTypeID());
    check_bool("gen_limit_all_is_array", all_is_arr, true);
    check_int("gen_limit_all_count", all_is_arr ? CFArrayGetCount((CFArrayRef)res) : -1, 2);
    if (res)
        CFRelease(res);
    CFRelease(q_limall);

    /* SecItemUpdate: update data, label, and comment on item #1. */
    CFMutableDictionaryRef upd_q = make_gen_query(kc, svc1, acct1, false);
    CFMutableDictionaryRef upd_v = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef pw1_new = make_data("secret-alpha-updated");
    CFDictionarySetValue(upd_v, kSecValueData, pw1_new);
    CFDictionarySetValue(upd_v, kSecAttrLabel, CFSTR("Alpha Updated"));
    CFDictionarySetValue(upd_v, kSecAttrComment, CFSTR("Updated comment"));
    check_int("gen_update1_status", SecItemUpdate(upd_q, upd_v), errSecSuccess);
    CFRelease(pw1_new);
    CFRelease(upd_v);
    CFRelease(upd_q);

    /* Verify updated readback. */
    CFMutableDictionaryRef q_upd = make_gen_query(kc, svc1, acct1, false);
    CFDictionarySetValue(q_upd, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q_upd, kSecReturnAttributes, kCFBooleanTrue);
    res = NULL;
    check_int("gen_update1_readback_status", SecItemCopyMatching(q_upd, &res), errSecSuccess);
    if (res && CFGetTypeID(res) == CFDictionaryGetTypeID()) {
        CFDictionaryRef rd = (CFDictionaryRef)res;
        check_bool("gen_update1_data",
                   cfdata_eq_str(CFDictionaryGetValue(rd, kSecValueData), "secret-alpha-updated"),
                   true);
        check_bool("gen_update1_label",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrLabel), "Alpha Updated"), true);
        check_bool("gen_update1_comment",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrComment), "Updated comment"),
                   true);
    } else {
        check_bool("gen_update1_data", false, true);
        check_bool("gen_update1_label", false, true);
        check_bool("gen_update1_comment", false, true);
    }
    if (res)
        CFRelease(res);
    CFRelease(q_upd);

    /* SecItemUpdate on nonexistent item -> errSecItemNotFound. */
    CFMutableDictionaryRef upd_miss_q =
        make_gen_query(kc, svc1, CFSTR("nobody@example.test"), false);
    CFMutableDictionaryRef upd_miss_v = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(upd_miss_v, kSecAttrLabel, CFSTR("Nope"));
    check_int("gen_update_missing_status", SecItemUpdate(upd_miss_q, upd_miss_v),
              errSecItemNotFound);
    CFRelease(upd_miss_v);
    CFRelease(upd_miss_q);

    /* SecItemDelete item #1 and verify errSecItemNotFound afterward. */
    CFMutableDictionaryRef del1 = make_gen_query(kc, svc1, acct1, false);
    check_int("gen_delete1_status", SecItemDelete(del1), errSecSuccess);
    check_int("gen_delete1_again_status", SecItemDelete(del1), errSecItemNotFound);
    CFDictionarySetValue(del1, kSecReturnData, kCFBooleanTrue);
    res = NULL;
    check_int("gen_after_delete1_status", SecItemCopyMatching(del1, &res), errSecItemNotFound);
    if (res)
        CFRelease(res);
    CFRelease(del1);

    /* Delete item #2 as well. */
    CFMutableDictionaryRef del2 = make_gen_query(kc, svc1, acct2, false);
    check_int("gen_delete2_status", SecItemDelete(del2), errSecSuccess);
    CFRelease(del2);

    /* ---- 3. SecItem* Internet Password lifecycle ---- */
    CFStringRef host1 = CFSTR("vault.example.test");
    CFStringRef path1 = CFSTR("/api/v1");
    CFMutableDictionaryRef iadd = make_inet_query(kc, host1, acct1, 443, path1, true);
    CFDataRef ipw = make_data("inet-secret-1");
    CFDictionarySetValue(iadd, kSecValueData, ipw);
    CFDictionarySetValue(iadd, kSecAttrLabel, CFSTR("Vault Login"));
    check_int("inet_add_status", SecItemAdd(iadd, NULL), errSecSuccess);
    check_int("inet_add_dup_status", SecItemAdd(iadd, NULL), errSecDuplicateItem);
    CFRelease(ipw);
    CFRelease(iadd);

    CFMutableDictionaryRef iq = make_inet_query(kc, host1, acct1, 443, path1, false);
    CFDictionarySetValue(iq, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(iq, kSecReturnAttributes, kCFBooleanTrue);
    res = NULL;
    check_int("inet_copy_status", SecItemCopyMatching(iq, &res), errSecSuccess);
    if (res && CFGetTypeID(res) == CFDictionaryGetTypeID()) {
        CFDictionaryRef rd = (CFDictionaryRef)res;
        check_bool("inet_copy_data",
                   cfdata_eq_str(CFDictionaryGetValue(rd, kSecValueData), "inet-secret-1"), true);
        check_bool("inet_copy_server",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrServer), "vault.example.test"),
                   true);
        check_bool("inet_copy_path",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrPath), "/api/v1"), true);
        check_bool("inet_copy_label",
                   cfstring_eq_str(CFDictionaryGetValue(rd, kSecAttrLabel), "Vault Login"), true);
    } else {
        check_bool("inet_copy_data", false, true);
        check_bool("inet_copy_server", false, true);
        check_bool("inet_copy_path", false, true);
        check_bool("inet_copy_label", false, true);
    }
    if (res)
        CFRelease(res);
    CFRelease(iq);

    CFMutableDictionaryRef iupd_q = make_inet_query(kc, host1, acct1, 443, path1, false);
    CFMutableDictionaryRef iupd_v = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef ipw2 = make_data("inet-secret-2");
    CFDictionarySetValue(iupd_v, kSecValueData, ipw2);
    CFDictionarySetValue(iupd_v, kSecAttrLabel, CFSTR("Vault Login v2"));
    check_int("inet_update_status", SecItemUpdate(iupd_q, iupd_v), errSecSuccess);
    CFRelease(ipw2);
    CFRelease(iupd_v);
    CFRelease(iupd_q);

    CFMutableDictionaryRef iq2 = make_inet_query(kc, host1, acct1, 443, path1, false);
    CFDictionarySetValue(iq2, kSecReturnData, kCFBooleanTrue);
    res = NULL;
    check_int("inet_update_readback_status", SecItemCopyMatching(iq2, &res), errSecSuccess);
    check_bool("inet_update_readback_data", cfdata_eq_str(res, "inet-secret-2"), true);
    if (res)
        CFRelease(res);
    CFRelease(iq2);

    CFMutableDictionaryRef idel = make_inet_query(kc, host1, acct1, 443, path1, false);
    check_int("inet_delete_status", SecItemDelete(idel), errSecSuccess);
    check_int("inet_after_delete_status", SecItemCopyMatching(idel, NULL), errSecItemNotFound);
    CFRelease(idel);

    /* ---- 4. Legacy SecKeychain* APIs + cross-visibility with SecItem* ---- */
    const char *l_svc = "VSCodium Safe Storage";
    const char *l_acct = "VSCodium";
    const char *l_pw1 = "chromium-master-key-v1";
    const char *l_pw2 = "chromium-master-key-v2";
    SecKeychainItemRef l_ref = NULL;

    st = SecKeychainAddGenericPassword(kc, (UInt32)strlen(l_svc), l_svc, (UInt32)strlen(l_acct),
                                       l_acct, (UInt32)strlen(l_pw1), l_pw1, &l_ref);
    check_int("legacy_gen_add_status", st, errSecSuccess);
    check_bool("legacy_gen_add_ref", l_ref != NULL, true);

    /* Duplicate legacy add -> errSecDuplicateItem. */
    st = SecKeychainAddGenericPassword(kc, (UInt32)strlen(l_svc), l_svc, (UInt32)strlen(l_acct),
                                       l_acct, (UInt32)strlen(l_pw1), l_pw1, NULL);
    check_int("legacy_gen_add_dup_status", st, errSecDuplicateItem);

    /* Find via legacy API. */
    UInt32 out_len = 0;
    void *out_data = NULL;
    SecKeychainItemRef found_ref = NULL;
    st = SecKeychainFindGenericPassword(kc, (UInt32)strlen(l_svc), l_svc, (UInt32)strlen(l_acct),
                                        l_acct, &out_len, &out_data, &found_ref);
    check_int("legacy_gen_find_status", st, errSecSuccess);
    check_bool("legacy_gen_find_match",
               out_data && out_len == strlen(l_pw1) && memcmp(out_data, l_pw1, out_len) == 0, true);
    check_bool("legacy_gen_find_ref", found_ref != NULL, true);
    check_int("legacy_gen_free_status", SecKeychainItemFreeContent(NULL, out_data), errSecSuccess);

    /* Cross-visibility: legacy-added item visible to SecItemCopyMatching. */
    CFMutableDictionaryRef xq =
        make_gen_query(kc, CFSTR("VSCodium Safe Storage"), CFSTR("VSCodium"), false);
    CFDictionarySetValue(xq, kSecReturnData, kCFBooleanTrue);
    res = NULL;
    check_int("xvis_legacy_to_secitem_status", SecItemCopyMatching(xq, &res), errSecSuccess);
    check_bool("xvis_legacy_to_secitem_data", cfdata_eq_str(res, l_pw1), true);
    if (res)
        CFRelease(res);

    /* Modify content via legacy API and verify via both legacy and SecItem*. */
    st = found_ref ? SecKeychainItemModifyContent(found_ref, NULL, (UInt32)strlen(l_pw2), l_pw2)
                   : -1;
    check_int("legacy_gen_modify_status", st, errSecSuccess);

    out_len = 0;
    out_data = NULL;
    st = SecKeychainFindGenericPassword(kc, (UInt32)strlen(l_svc), l_svc, (UInt32)strlen(l_acct),
                                        l_acct, &out_len, &out_data, NULL);
    check_int("legacy_gen_after_mod_find", st, errSecSuccess);
    check_bool("legacy_gen_after_mod_data",
               out_data && out_len == strlen(l_pw2) && memcmp(out_data, l_pw2, out_len) == 0, true);
    SecKeychainItemFreeContent(NULL, out_data);

    res = NULL;
    check_int("xvis_after_mod_secitem_status", SecItemCopyMatching(xq, &res), errSecSuccess);
    check_bool("xvis_after_mod_secitem_data", cfdata_eq_str(res, l_pw2), true);
    if (res)
        CFRelease(res);

    /* Delete via legacy API and verify gone from both APIs. */
    st = found_ref ? SecKeychainItemDelete(found_ref) : -1;
    check_int("legacy_gen_delete_status", st, errSecSuccess);
    st = SecKeychainFindGenericPassword(kc, (UInt32)strlen(l_svc), l_svc, (UInt32)strlen(l_acct),
                                        l_acct, NULL, NULL, NULL);
    check_int("legacy_gen_after_del_find", st, errSecItemNotFound);
    check_int("xvis_after_del_secitem", SecItemCopyMatching(xq, NULL), errSecItemNotFound);
    CFRelease(xq);
    if (found_ref)
        CFRelease(found_ref);
    if (l_ref)
        CFRelease(l_ref);

    /* Cross-visibility reverse: SecItemAdd -> SecKeychainFindGenericPassword + SecItem
     * kSecReturnRef -> SecKeychainItemModifyContent/Delete. */
    CFMutableDictionaryRef xadd =
        make_gen_query(kc, CFSTR("org.edenos.xvis"), CFSTR("vlc-user"), true);
    CFDataRef xpw = make_data("vlc-secret-1");
    CFDictionarySetValue(xadd, kSecValueData, xpw);
    check_int("xvis_secitem_add_status", SecItemAdd(xadd, NULL), errSecSuccess);
    CFRelease(xpw);
    CFRelease(xadd);

    out_len = 0;
    out_data = NULL;
    st = SecKeychainFindGenericPassword(kc, (UInt32)strlen("org.edenos.xvis"), "org.edenos.xvis",
                                        (UInt32)strlen("vlc-user"), "vlc-user", &out_len, &out_data,
                                        NULL);
    check_int("xvis_secitem_to_legacy_find", st, errSecSuccess);
    check_bool("xvis_secitem_to_legacy_data",
               out_data && out_len == strlen("vlc-secret-1") &&
                   memcmp(out_data, "vlc-secret-1", out_len) == 0,
               true);
    SecKeychainItemFreeContent(NULL, out_data);

    /* Fetch SecKeychainItemRef via SecItemCopyMatching and modify + delete via legacy APIs. */
    CFMutableDictionaryRef xref_q =
        make_gen_query(kc, CFSTR("org.edenos.xvis"), CFSTR("vlc-user"), false);
    CFDictionarySetValue(xref_q, kSecReturnRef, kCFBooleanTrue);
    CFTypeRef xref_res = NULL;
    check_int("xvis_copy_ref_status", SecItemCopyMatching(xref_q, &xref_res), errSecSuccess);
    SecKeychainItemRef xref_item = (xref_res && CFGetTypeID(xref_res) == SecKeychainItemGetTypeID())
                                       ? (SecKeychainItemRef)xref_res
                                       : NULL;
    const char *xpw2 = "vlc-secret-2";
    st = xref_item ? SecKeychainItemModifyContent(xref_item, NULL, (UInt32)strlen(xpw2), xpw2) : -1;
    check_int("xvis_ref_modify_status", st, errSecSuccess);

    out_len = 0;
    out_data = NULL;
    st = SecKeychainFindGenericPassword(kc, (UInt32)strlen("org.edenos.xvis"), "org.edenos.xvis",
                                        (UInt32)strlen("vlc-user"), "vlc-user", &out_len, &out_data,
                                        NULL);
    check_int("xvis_ref_modify_readback_status", st, errSecSuccess);
    check_bool("xvis_ref_modify_readback_data",
               out_data && out_len == strlen(xpw2) && memcmp(out_data, xpw2, out_len) == 0, true);
    SecKeychainItemFreeContent(NULL, out_data);

    st = xref_item ? SecKeychainItemDelete(xref_item) : -1;
    check_int("xvis_ref_delete_status", st, errSecSuccess);
    check_int("xvis_ref_after_del_status", SecItemCopyMatching(xref_q, NULL), errSecItemNotFound);
    if (xref_res)
        CFRelease(xref_res);
    CFRelease(xref_q);

    /* Legacy Internet Password (all 7 attributes populated) + cross-visibility. */
    const char *li_srv = "media.example.test";
    const char *li_dom = "realm1";
    const char *li_acct = "streamer";
    const char *li_path = "/live";
    const char *li_pw1 = "stream-pass-1";
    const char *li_pw2 = "stream-pass-2";
    SecKeychainItemRef li_ref = NULL;

    st = SecKeychainAddInternetPassword(
        kc, (UInt32)strlen(li_srv), li_srv, (UInt32)strlen(li_dom), li_dom, (UInt32)strlen(li_acct),
        li_acct, (UInt32)strlen(li_path), li_path, 8443, kSecProtocolTypeHTTPS,
        kSecAuthenticationTypeDefault, (UInt32)strlen(li_pw1), li_pw1, &li_ref);
    check_int("legacy_inet_add_status", st, errSecSuccess);
    check_bool("legacy_inet_add_ref", li_ref != NULL, true);

    out_len = 0;
    out_data = NULL;
    SecKeychainItemRef li_found = NULL;
    st = SecKeychainFindInternetPassword(
        kc, (UInt32)strlen(li_srv), li_srv, (UInt32)strlen(li_dom), li_dom, (UInt32)strlen(li_acct),
        li_acct, (UInt32)strlen(li_path), li_path, 8443, kSecProtocolTypeHTTPS,
        kSecAuthenticationTypeDefault, &out_len, &out_data, &li_found);
    check_int("legacy_inet_find_status", st, errSecSuccess);
    check_bool("legacy_inet_find_data",
               out_data && out_len == strlen(li_pw1) && memcmp(out_data, li_pw1, out_len) == 0,
               true);
    check_bool("legacy_inet_find_ref", li_found != NULL, true);
    SecKeychainItemFreeContent(NULL, out_data);

    /* Cross-visibility: legacy internet password visible to SecItemCopyMatching. */
    CFMutableDictionaryRef xiq = make_inet_query(kc, CFSTR("media.example.test"), CFSTR("streamer"),
                                                 8443, CFSTR("/live"), false);
    CFDictionarySetValue(xiq, kSecAttrSecurityDomain, CFSTR("realm1"));
    CFDictionarySetValue(xiq, kSecReturnData, kCFBooleanTrue);
    res = NULL;
    check_int("xvis_legacy_inet_to_secitem_status", SecItemCopyMatching(xiq, &res), errSecSuccess);
    check_bool("xvis_legacy_inet_to_secitem_data", cfdata_eq_str(res, li_pw1), true);
    if (res)
        CFRelease(res);

    /* Modify & delete legacy internet password. */
    st = li_found ? SecKeychainItemModifyContent(li_found, NULL, (UInt32)strlen(li_pw2), li_pw2)
                  : -1;
    check_int("legacy_inet_modify_status", st, errSecSuccess);
    res = NULL;
    check_int("xvis_legacy_inet_mod_secitem_status", SecItemCopyMatching(xiq, &res), errSecSuccess);
    check_bool("xvis_legacy_inet_mod_secitem_data", cfdata_eq_str(res, li_pw2), true);
    if (res)
        CFRelease(res);

    st = li_found ? SecKeychainItemDelete(li_found) : -1;
    check_int("legacy_inet_delete_status", st, errSecSuccess);
    check_int("legacy_inet_after_del_status", SecItemCopyMatching(xiq, NULL), errSecItemNotFound);
    CFRelease(xiq);
    if (li_found)
        CFRelease(li_found);
    if (li_ref)
        CFRelease(li_ref);

    /* ---- 5. Delete temporary keychain & verify file removed ---- */
    st = SecKeychainDelete(kc);
    check_int("kc_delete_status", st, errSecSuccess);
    CFRelease(kc);
    check_bool("kc_delete_file_gone", stat(kc_path, &sb) != 0, true);
    unlink(kc_path);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-KEYCHAIN-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

#pragma clang diagnostic pop
