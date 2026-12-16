// SPDX-License-Identifier: MPL-2.0
// B45 Security breadth probe: SecAccess / SecIdentity search / SecItem shims /
// SecTrustStore / SecTrustSettings / Authorization rights. Prints one
// "key=value" line per check.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "B45-cert.h"

typedef struct __SecTrustStore *SecTrustStoreRef;
extern SecTrustStoreRef SecTrustStoreForDomain(uint32_t domain);
extern Boolean SecTrustStoreContains(SecTrustStoreRef store, SecCertificateRef cert);
extern OSStatus SecTrustStoreCopyAll(SecTrustStoreRef ts, CFArrayRef *trustStoreContents);

extern OSStatus SecItemAdd_ios(CFDictionaryRef attributes, CFTypeRef *result);
extern OSStatus SecItemCopyMatching_ios(CFDictionaryRef query, CFTypeRef *result);
extern OSStatus SecItemUpdate_ios(CFDictionaryRef query, CFDictionaryRef attributesToUpdate);
extern OSStatus SecItemDelete_ios(CFDictionaryRef query);

extern CFArrayRef SecAccessCopyMatchingACLList(SecAccessRef access, CFTypeRef authorizationTag);
extern OSStatus SecAccessCopySelectedACLList(SecAccessRef access, CSSM_ACL_AUTHORIZATION_TAG action, CFArrayRef *aclList);
extern SecAccessRef SecAccessCreateWithOwnerAndACL(uid_t userId, gid_t groupId, uint32_t ownerType, CFArrayRef acls, CFErrorRef *error);
extern OSStatus SecAccessCreateWithTrustedApplications(CFStringRef trustedApplicationsPListPath, CFStringRef accessLabel, Boolean allowAny, SecAccessRef *returnedAccess);

extern OSStatus SecIdentitySearchCreate(CFTypeRef keychainOrArray, uint32_t keyUsage, SecIdentitySearchRef *searchRef);
extern OSStatus SecIdentitySearchCreateWithPolicy(SecPolicyRef policy, CFStringRef idString, uint32_t keyUsage, CFTypeRef keychainOrArray, Boolean returnOnlyValidIdentities, SecIdentitySearchRef *searchRef);
extern OSStatus SecIdentitySearchCopyNext(SecIdentitySearchRef searchRef, SecIdentityRef *identity);

extern OSStatus AuthorizationRightGet(const char *rightName, CFDictionaryRef *rightDefinition);
extern OSStatus AuthorizationRightSet(AuthorizationRef authRef, const char *rightName, CFTypeRef rightDefinition, CFStringRef description, CFBundleRef bundle, CFStringRef tableName);
extern OSStatus AuthorizationRightRemove(AuthorizationRef authRef, const char *rightName);

static int failures;
#define P(fmt, ...) printf(fmt "\n", ##__VA_ARGS__)

static void plist_count(const char *name, CFArrayRef a) {
    P("%s=%s", name, a ? "array" : "null");
    if (a) P("%s_count=%ld", name, (long)CFArrayGetCount(a));
}

static void section_access(void) {
    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(CFSTR("B45 access"), NULL, &acc);
    P("create_status=%d", (int)st);
    P("create_nonnull=%d", acc != NULL);
    if (acc) {
        CFArrayRef a = SecAccessCopyMatchingACLList(acc, kSecACLAuthorizationDecrypt);
        plist_count("match_decrypt", a);
        if (a) CFRelease(a);
        a = SecAccessCopyMatchingACLList(acc, kSecACLAuthorizationAny);
        plist_count("match_any", a);
        if (a) CFRelease(a);
        a = SecAccessCopyMatchingACLList(acc, kSecACLAuthorizationSign);
        plist_count("match_sign", a);
        if (a) CFRelease(a);
        a = SecAccessCopyMatchingACLList(acc, CFSTR("B45.not.a.tag"));
        plist_count("match_bogus", a);
        if (a) CFRelease(a);
        CFArrayRef sel = NULL;
        st = SecAccessCopySelectedACLList(acc, 0, &sel);
        P("selected0_status=%d", (int)st);
        plist_count("selected0", sel);
        if (sel) CFRelease(sel);
        sel = NULL;
        st = SecAccessCopySelectedACLList(acc, 115, &sel);
        P("selected_sign_status=%d", (int)st);
        plist_count("selected_sign", sel);
        if (sel) CFRelease(sel);
        CFRelease(acc);
    }
    const void *aclStrings[2] = { kSecACLAuthorizationDecrypt, kSecACLAuthorizationSign };
    CFArrayRef acls = CFArrayCreate(NULL, aclStrings, 2, &kCFTypeArrayCallBacks);
    CFErrorRef err = NULL;
    SecAccessRef acc2 = SecAccessCreateWithOwnerAndACL(getuid(), getgid(), 0, acls, &err);
    P("owner_create_nonnull=%d", acc2 != NULL);
    P("owner_create_error=%d", err != NULL);
    if (err) CFRelease(err);
    if (acc2) {
        CFArrayRef a = SecAccessCopyMatchingACLList(acc2, kSecACLAuthorizationSign);
        plist_count("owner_match_sign", a);
        if (a) CFRelease(a);
        a = SecAccessCopyMatchingACLList(acc2, kSecACLAuthorizationEncrypt);
        plist_count("owner_match_encrypt", a);
        if (a) CFRelease(a);
        CFRelease(acc2);
    }
    CFRelease(acls);
    SecAccessRef acc3 = NULL;
    st = SecAccessCreateWithTrustedApplications(CFSTR("/nonexistent/B45.plist"), CFSTR("B45 trusted"), true, &acc3);
    P("trusted_apps_status=%d", (int)st);
    P("trusted_apps_nonnull=%d", acc3 != NULL);
    if (acc3) CFRelease(acc3);
}

static void section_identity(void) {
    char path[256];
    sec_test_temp_kc_path(path, sizeof path, "B45");
    unlink(path);
    SecKeychainRef kc = NULL;
    OSStatus st = SecKeychainCreate(path, 8, "password", false, NULL, &kc);
    P("kc_create=%d", (int)st);
    if (st == 0 && kc) {
        SecIdentitySearchRef s = NULL;
        st = SecIdentitySearchCreate(kc, 0, &s);
        P("search_create=%d", (int)st);
        P("search_nonnull=%d", s != NULL);
        if (s) {
            SecIdentityRef id = NULL;
            OSStatus st2 = SecIdentitySearchCopyNext(s, &id);
            P("search_next=%d", (int)st2);
            P("search_next_null=%d", id == NULL);
            if (id) CFRelease(id);
            CFRelease(s);
        }
        s = NULL;
        st = SecIdentitySearchCreateWithPolicy(NULL, NULL, 0, kc, false, &s);
        P("search_policy_create=%d", (int)st);
        P("search_policy_nonnull=%d", s != NULL);
        if (s) {
            SecIdentityRef id = NULL;
            OSStatus st2 = SecIdentitySearchCopyNext(s, &id);
            P("search_policy_next=%d", (int)st2);
            P("search_policy_next_null=%d", id == NULL);
            if (id) CFRelease(id);
            CFRelease(s);
        }
        CFRelease(kc);
    }
    unlink(path);
}

static void section_truststore(void) {
    SecCertificateRef cert = SecCertificateCreateWithData(NULL, CFDataCreate(NULL, kB45CertDer, (CFIndex)kB45CertDerLen));
    P("cert_nonnull=%d", cert != NULL);
    SecTrustStoreRef ts = SecTrustStoreForDomain(2);
    P("user_nonnull=%d", ts != NULL);
    SecTrustStoreRef ts2 = SecTrustStoreForDomain(1);
    P("system_nonnull=%d", ts2 != NULL);
    if (ts && cert) P("user_contains_selfsigned=%d", (int)SecTrustStoreContains(ts, cert));
    if (ts2 && cert) P("system_contains_selfsigned=%d", (int)SecTrustStoreContains(ts2, cert));
    SecTrustStoreRef ts3 = SecTrustStoreForDomain(99);
    P("bogus_nonnull=%d", ts3 != NULL);
    CFArrayRef all = NULL;
    OSStatus st = ts ? SecTrustStoreCopyAll(ts, &all) : -1;
    P("user_all_status=%d", (int)st);
    P("user_all_count=%ld", all ? (long)CFArrayGetCount(all) : -1);
    if (all) CFRelease(all);
    if (cert) CFRelease(cert);
}

static void ios_one(const char *tag, CFDictionaryRef d) {
    CFTypeRef r = (CFTypeRef)0x1234;
    OSStatus st = SecItemAdd_ios(d, &r);
    P("%s_add=%d", tag, (int)st);
    P("%s_add_null=%d", tag, r == NULL);
    r = (CFTypeRef)0x1234;
    st = SecItemCopyMatching_ios(d, &r);
    P("%s_copy=%d", tag, (int)st);
    P("%s_copy_null=%d", tag, r == NULL);
    st = SecItemUpdate_ios(d, d);
    P("%s_update=%d", tag, (int)st);
    st = SecItemDelete_ios(d);
    P("%s_delete=%d", tag, (int)st);
}

static void section_ios(void) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    ios_one("empty", d);
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    ios_one("genp", d);
    CFDictionarySetValue(d, kSecAttrService, CFSTR("B45-service"));
    CFDictionarySetValue(d, kSecValueData, CFDataCreate(NULL, "x", 1));
    ios_one("genp_data", d);
    CFRelease(d);
}

static void section_trustsettings(void) {
    SecCertificateRef cert = SecCertificateCreateWithData(NULL, CFDataCreate(NULL, kB45CertDer, (CFIndex)kB45CertDerLen));
    P("ts_cert_nonnull=%d", cert != NULL);
    if (!cert) return;
    CFArrayRef ts = NULL;
    OSStatus st = SecTrustSettingsCopyTrustSettings(cert, 0, &ts);
    P("ts_user_copy=%d", (int)st);
    P("ts_user_null=%d", ts == NULL);
    if (ts) { CFRelease(ts); ts = NULL; }
    st = SecTrustSettingsCopyTrustSettings(cert, 2, &ts);
    P("ts_system_copy=%d", (int)st);
    P("ts_system_null=%d", ts == NULL);
    if (ts) { CFRelease(ts); ts = NULL; }
    CFArrayRef certs = NULL;
    st = SecTrustSettingsCopyCertificates(0, &certs);
    P("ts_user_certs=%d", (int)st);
    P("ts_user_certs_null=%d", certs == NULL);
    if (certs) CFRelease(certs);
    CFDateRef date = NULL;
    st = SecTrustSettingsCopyModificationDate(cert, 0, &date);
    P("ts_user_date=%d", (int)st);
    P("ts_user_date_null=%d", date == NULL);
    if (date) CFRelease(date);
    st = SecTrustSettingsSetTrustSettings(cert, 2, NULL);
    P("ts_system_set=%d", (int)st);
    st = SecTrustSettingsRemoveTrustSettings(cert, 2);
    P("ts_system_remove=%d", (int)st);
    if (getenv("B45_TRUST_RW")) {
        CFMutableDictionaryRef entry = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        long result = 2;
        CFNumberRef rn = CFNumberCreate(NULL, kCFNumberLongType, &result);
        if (rn) { CFDictionarySetValue(entry, CFSTR("kSecTrustSettingsResult"), rn); CFRelease(rn); }
        const void *vals[1] = { entry };
        CFArrayRef arr = CFArrayCreate(NULL, vals, 1, &kCFTypeArrayCallBacks);
        st = SecTrustSettingsSetTrustSettings(cert, 0, arr);
        P("ts_user_set=%d", (int)st);
        ts = NULL;
        st = SecTrustSettingsCopyTrustSettings(cert, 0, &ts);
        P("ts_user_copy_after_set=%d", (int)st);
        P("ts_user_copy_after_set_count=%ld", ts ? (long)CFArrayGetCount(ts) : -1);
        if (ts) { CFRelease(ts); ts = NULL; }
        SecTrustStoreRef user = SecTrustStoreForDomain(2);
        P("ts_user_store_contains=%d", user ? (int)SecTrustStoreContains(user, cert) : -1);
        CFArrayRef all = NULL;
        st = user ? SecTrustStoreCopyAll(user, &all) : -1;
        P("ts_user_store_all=%d", (int)st);
        P("ts_user_store_all_count=%ld", all ? (long)CFArrayGetCount(all) : -1);
        if (all) CFRelease(all);
        st = SecTrustSettingsRemoveTrustSettings(cert, 0);
        P("ts_user_remove=%d", (int)st);
        st = SecTrustSettingsCopyTrustSettings(cert, 0, &ts);
        P("ts_user_copy_after_remove=%d", (int)st);
        if (ts) CFRelease(ts);
        if (arr) CFRelease(arr);
        if (entry) CFRelease(entry);
    }
    CFRelease(cert);
}

static void authz_write_checks(AuthorizationRef a) {
    OSStatus st = AuthorizationRightSet(a, NULL, CFSTR("deny"), NULL, NULL, NULL);
    P("set_null_name=%d", (int)st);
    st = AuthorizationRightSet(a, "B45.probe.right", CFSTR("deny"), CFSTR("B45 probe"), NULL, NULL);
    P("set_new=%d", (int)st);
    CFDictionaryRef dict = NULL;
    st = AuthorizationRightGet("B45.probe.right", &dict);
    P("get_new=%d", (int)st);
    P("get_new_null=%d", dict == NULL);
    if (dict) CFRelease(dict);
    st = AuthorizationRightRemove(a, "B45.probe.right");
    P("remove_new=%d", (int)st);
}

static void section_authz(void) {
    AuthorizationRef a = NULL;
    OSStatus st = AuthorizationCreate(NULL, NULL, 0, &a);
    P("create=%d", (int)st);
    P("create_nonnull=%d", a != NULL);
    CFDictionaryRef dict = (CFDictionaryRef)0x1234;
    st = AuthorizationRightGet("B45.probe.missing", &dict);
    P("get_missing=%d", (int)st);
    P("get_missing_null=%d", dict == NULL);
    if (a) {
        st = AuthorizationRightRemove(a, "B45.probe.missing");
        P("remove_missing=%d", (int)st);
        // Unprivileged view even when the guest runs as root, so the golden is
        // the same on the host (a normal user) and in the guest.
        uid_t saved = (uid_t)-1;
        if (geteuid() == 0) { saved = 0; if (seteuid(501) != 0) saved = (uid_t)-1; }
        authz_write_checks(a);
        if (saved != (uid_t)-1) seteuid(saved);
        AuthorizationFree(a, 0);
    }
}

static void run_section(const char *s) {
    P("== %s", s);
    if (!strcmp(s, "access")) section_access();
    else if (!strcmp(s, "identity")) section_identity();
    else if (!strcmp(s, "truststore")) section_truststore();
    else if (!strcmp(s, "ios")) section_ios();
    else if (!strcmp(s, "trustsettings")) section_trustsettings();
    else if (!strcmp(s, "authz")) section_authz();
    else P("unknown section");
}

static void rm_rf(const char *path) {
    struct stat sb;
    if (lstat(path, &sb) != 0) return;
    if (S_ISDIR(sb.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                char sub[1024];
                snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
                rm_rf(sub);
            }
            closedir(d);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setbuf(stdout, NULL);
    char tmp[] = "/tmp/B45-probe-XXXXXX";
    char *dir = mkdtemp(tmp);
    if (dir) setenv("HOME", dir, 1);
    if (argc < 2 || (argc == 2 && !strcmp(argv[1], "all"))) {
        run_section("access");
        run_section("identity");
        run_section("truststore");
        run_section("ios");
        run_section("trustsettings");
        run_section("authz");
    } else {
        for (int i = 1; i < argc; i++) run_section(argv[i]);
    }
    if (dir) rm_rf(dir);
    return failures;
}
