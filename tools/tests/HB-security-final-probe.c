// SPDX-License-Identifier: MPL-2.0
/* HB-security-final-probe: Host-pinned differential probe closing remaining
 * Frameworks/Security/eden parity corners with strict $TMPDIR keychain
 * isolation and SecKeychainSetUserInteractionAllowed(false) (zero UI prompts).
 *
 * Groups:
 *   1. SecKeychain & SecKeychainItem (isolated $TMPDIR temp keychain, attrs,
 *      modify, lock/find-while-locked, unlock, delete, settings, UI flag, path)
 *   2. SecItem on isolated $TMPDIR file keychain (genp, inet, cert, dup,
 *      search list, update, delete, SecIdentityCreateWithCertificate)
 *   3. SecAccess / SecACL / SecAccessControl (flags, protection validation,
 *      SecACLCreateWithSimpleContents, authorizations, tags, SetContents, Remove)
 *   4. SecTrust / SecPolicy (count, chain, key, verify date, network fetch,
 *      anchor-only, SCT, policies single/array, EvaluateWithError, TrustResult)
 *   5. SecCertificate & SecKey (cert accessors, ephemeral EC/RSA keygen,
 *      sign/verify, encrypt/decrypt, ECDH exchange, CreateWithData)
 *   6. SecTransform (SHA-256/384/512, Base64/Base32 roundtrip, group execute)
 *   7. CMS (encoder supporting certs, signed attrs, detached, decoder
 *      encrypted/encapsulated OID/content/certs/reuse/refinal/truncated)
 *   8. Authorization (parameter error edges & non-interactive flags)
 */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/Authorization.h>
#include <Security/CMSDecoder.h>
#include <Security/CMSEncoder.h>
#include <Security/SecACL.h>
#include <Security/SecAccess.h>
#include <Security/SecAccessControl.h>
#include <Security/SecCertificate.h>
#include <Security/SecDecodeTransform.h>
#include <Security/SecDigestTransform.h>
#include <Security/SecEncodeTransform.h>
#include <Security/SecIdentity.h>
#include <Security/SecItem.h>
#include <Security/SecKey.h>
#include <Security/SecKeychain.h>
#include <Security/SecKeychainItem.h>
#include <Security/SecPolicy.h>
#include <Security/SecTransform.h>
#include <Security/SecTrust.h>
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "B84-certs.h"

static SecCertificateRef certs[4];

static SecCertificateRef make_cert(const uint8_t *der, size_t len) {
    CFDataRef d = CFDataCreate(NULL, der, (CFIndex)len);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}

static long errc(CFErrorRef e) { return e ? (long)CFErrorGetCode(e) : 0L; }

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}
static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static void hexout(const char *tag, const void *p, size_t n, size_t max) {
    printf("%s len=%zu hex=", tag, n);
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n && i < max; i++) printf("%02x", b[i]);
    putchar('\n');
}

static void run_case(const char *name, void (*fn)(void)) {
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) {
        sec_test_disable_ui();
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, 2); close(dn); }
        fn();
        fflush(stdout);
        _exit(0);
    }
    int st = 0, t = 0;
    pid_t w;
    while ((w = waitpid(p, &st, WNOHANG)) == 0 && t < 50) { usleep(50000); t++; }
    if (w == 0) {
        kill(p, SIGKILL);
        waitpid(p, &st, 0);
        printf("%s: child timeout\n", name);
        return;
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        printf("%s: child %s %d\n", name,
               WIFSIGNALED(st) ? "signal" : "exit",
               WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
    }
}

/* ---- 1. SecKeychain & SecKeychainItem (isolated $TMPDIR keychain) ---- */
static void group_keychain(void) {
    char path[512];
    SecKeychainRef kc = NULL;
    OSStatus st = sec_test_create_temp_keychain(path, sizeof path, "hb-sec-kc", "hbpass", &kc);
    printf("kc-create st=%d nn=%d\n", (int)st, kc ? 1 : 0);
    if (!kc) return;

    Boolean ui = true;
    st = SecKeychainGetUserInteractionAllowed(&ui);
    printf("kc-ui-disabled st=%d v=%d\n", (int)st, ui ? 1 : 0);

    SecKeychainStatus ks = 0;
    st = SecKeychainGetStatus(kc, &ks);
    printf("kc-status st=%d unlocked=%d\n", (int)st, (ks & kSecUnlockStateStatus) ? 1 : 0);

    SecKeychainItemRef item = NULL;
    st = SecKeychainAddGenericPassword(kc, 4, "svcA", 5, "acctA", 3, "pwA", &item);
    printf("kc-add st=%d nn=%d\n", (int)st, item ? 1 : 0);
    if (item) {
        SecKeychainAttributeList *al = NULL;
        UInt32 dl = 0; void *dd = NULL; SecItemClass cls = 0;
        UInt32 want[2] = { kSecServiceItemAttr, kSecAccountItemAttr };
        SecKeychainAttributeInfo info = { 2, want, NULL };
        st = SecKeychainItemCopyAttributesAndData(item, &info, &cls, &al, &dl, &dd);
        printf("kc-copy st=%d cls=%u dlen=%u deq=%d nattrs=%u\n",
               (int)st, (unsigned)cls, (unsigned)dl,
               (dd && dl == 3 && memcmp(dd, "pwA", 3) == 0) ? 1 : 0,
               al ? (unsigned)al->count : 0U);
        SecKeychainItemFreeAttributesAndData(al, dd);

        SecKeychainAttribute at[2];
        at[0].tag = kSecServiceItemAttr; at[0].length = 4; at[0].data = (void *)"svcB";
        at[1].tag = kSecAccountItemAttr; at[1].length = 5; at[1].data = (void *)"acctB";
        SecKeychainAttributeList setl = { 2, at };
        st = SecKeychainItemModifyAttributesAndData(item, &setl, 3, "pwB");
        printf("kc-modify st=%d\n", (int)st);

        UInt32 pl = 0; void *pd = NULL; SecKeychainItemRef found = NULL;
        st = SecKeychainFindGenericPassword(kc, 4, "svcA", 5, "acctA", &pl, &pd, &found);
        printf("kc-find-old st=%d nn=%d\n", (int)st, found ? 1 : 0);
        if (pd) SecKeychainItemFreeContent(NULL, pd);
        if (found) CFRelease(found);

        pl = 0; pd = NULL; found = NULL;
        st = SecKeychainFindGenericPassword(kc, 4, "svcB", 5, "acctB", &pl, &pd, &found);
        printf("kc-find-new st=%d nn=%d peq=%d\n", (int)st, found ? 1 : 0,
               (pd && pl == 3 && memcmp(pd, "pwB", 3) == 0) ? 1 : 0);
        if (pd) SecKeychainItemFreeContent(NULL, pd);
        if (found) CFRelease(found);

        st = SecKeychainLock(kc);
        ks = 0; SecKeychainGetStatus(kc, &ks);
        printf("kc-lock st=%d unlocked=%d\n", (int)st, (ks & kSecUnlockStateStatus) ? 1 : 0);

        /* With UI disabled, finding secret data in locked keychain must fail without prompt */
        pl = 0; pd = NULL; found = NULL;
        st = SecKeychainFindGenericPassword(kc, 4, "svcB", 5, "acctB", &pl, &pd, &found);
        printf("kc-find-locked st=%d nn=%d\n", (int)st, found ? 1 : 0);
        if (pd) SecKeychainItemFreeContent(NULL, pd);
        if (found) CFRelease(found);

        st = SecKeychainUnlock(kc, 6, "hbpass", true);
        ks = 0; SecKeychainGetStatus(kc, &ks);
        printf("kc-unlock st=%d unlocked=%d\n", (int)st, (ks & kSecUnlockStateStatus) ? 1 : 0);

        st = SecKeychainItemDelete(item);
        printf("kc-delete st=%d\n", (int)st);
        pl = 0; pd = NULL; found = NULL;
        st = SecKeychainFindGenericPassword(kc, 4, "svcB", 5, "acctB", &pl, &pd, &found);
        printf("kc-find-deleted st=%d nn=%d\n", (int)st, found ? 1 : 0);
        if (pd) SecKeychainItemFreeContent(NULL, pd);
        if (found) CFRelease(found);
        CFRelease(item);
    }

    /* Settings roundtrip on temp keychain */
    SecKeychainSettings orig; memset(&orig, 0, sizeof orig);
    orig.version = SEC_KEYCHAIN_SETTINGS_VERS1;
    st = SecKeychainCopySettings(kc, &orig);
    printf("kc-settings-copy st=%d\n", (int)st);
    SecKeychainSettings set = orig;
    set.version = SEC_KEYCHAIN_SETTINGS_VERS1;
    set.lockOnSleep = !orig.lockOnSleep;
    set.useLockInterval = 1;
    set.lockInterval = 123;
    st = SecKeychainSetSettings(kc, &set);
    SecKeychainSettings back; memset(&back, 0, sizeof back);
    back.version = SEC_KEYCHAIN_SETTINGS_VERS1;
    OSStatus st2 = SecKeychainCopySettings(kc, &back);
    printf("kc-settings-rt st=%d,%d sleep-same=%d useint-same=%d int-same=%d\n",
           (int)st, (int)st2,
           back.lockOnSleep == set.lockOnSleep ? 1 : 0,
           back.useLockInterval == set.useLockInterval ? 1 : 0,
           back.lockInterval == set.lockInterval ? 1 : 0);

    UInt32 vers = 0;
    st = SecKeychainGetVersion(&vers);
    printf("kc-version st=%d nonzero=%d\n", (int)st, vers ? 1 : 0);
    char pbuf[512]; UInt32 plen = sizeof pbuf;
    st = SecKeychainGetPath(kc, &plen, pbuf);
    printf("kc-path st=%d nonzero=%d\n", (int)st, plen ? 1 : 0);

    sec_test_cleanup_temp_keychain(&kc, path);
}

/* ---- 2. SecItem on isolated $TMPDIR file keychain ---- */
static void group_secitem(void) {
    char path[512];
    SecKeychainRef kc = NULL;
    OSStatus st = sec_test_create_temp_keychain(path, sizeof path, "hb-sec-item", "hbpass", &kc);
    printf("si-kc st=%d nn=%d\n", (int)st, kc ? 1 : 0);
    if (!kc) return;
    CFArrayRef sl = sec_test_make_search_list(kc);

    /* Generic password add / dup / copy / update / delete */
    CFMutableDictionaryRef add = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(add, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("hb.svc"));
    CFDictionarySetValue(add, kSecAttrAccount, CFSTR("hb.acct"));
    CFDictionarySetValue(add, kSecUseKeychain, kc);
    CFDataRef d1 = CFDataCreate(NULL, (const UInt8 *)"val1", 4);
    CFDictionarySetValue(add, kSecValueData, d1);
    printf("si-gp-add st=%d\n", (int)SecItemAdd(add, NULL));
    printf("si-gp-dup st=%d\n", (int)SecItemAdd(add, NULL));
    CFRelease(d1); CFRelease(add);

    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("hb.svc"));
    CFDictionarySetValue(q, kSecAttrAccount, CFSTR("hb.acct"));
    CFDictionarySetValue(q, kSecMatchSearchList, sl);
    CFMutableDictionaryRef qd = CFDictionaryCreateMutableCopy(NULL, 0, q);
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    CFTypeRef out = NULL;
    st = SecItemCopyMatching(qd, &out);
    printf("si-gp-find st=%d eq=%d\n", (int)st,
           (out && CFGetTypeID(out) == CFDataGetTypeID() &&
            CFDataGetLength((CFDataRef)out) == 4 &&
            memcmp(CFDataGetBytePtr((CFDataRef)out), "val1", 4) == 0) ? 1 : 0);
    if (out) { CFRelease(out); out = NULL; }

    CFDataRef d2 = CFDataCreate(NULL, (const UInt8 *)"val2", 4);
    CFMutableDictionaryRef upd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(upd, kSecValueData, d2);
    printf("si-gp-upd st=%d\n", (int)SecItemUpdate(q, upd));
    CFRelease(d2); CFRelease(upd);

    st = SecItemCopyMatching(qd, &out);
    printf("si-gp-find2 st=%d eq=%d\n", (int)st,
           (out && CFGetTypeID(out) == CFDataGetTypeID() &&
            CFDataGetLength((CFDataRef)out) == 4 &&
            memcmp(CFDataGetBytePtr((CFDataRef)out), "val2", 4) == 0) ? 1 : 0);
    if (out) { CFRelease(out); out = NULL; }

    printf("si-gp-del st=%d\n", (int)SecItemDelete(q));
    printf("si-gp-del2 st=%d\n", (int)SecItemDelete(q));
    CFRelease(qd); CFRelease(q);

    /* Certificate add / dup / find / identity miss */
    CFMutableDictionaryRef cq = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(cq, kSecClass, kSecClassCertificate);
    CFDictionarySetValue(cq, kSecValueRef, certs[0]);
    CFDictionarySetValue(cq, kSecUseKeychain, kc);
    CFDictionarySetValue(cq, kSecAttrLabel, CFSTR("hb-cert"));
    printf("si-cert-add st=%d\n", (int)SecItemAdd(cq, NULL));
    printf("si-cert-dup st=%d\n", (int)SecItemAdd(cq, NULL));
    CFDictionaryRemoveValue(cq, kSecUseKeychain);
    CFDictionarySetValue(cq, kSecMatchSearchList, sl);
    CFDictionarySetValue(cq, kSecReturnRef, kCFBooleanTrue);
    CFDictionarySetValue(cq, kSecMatchLimit, kSecMatchLimitOne);
    out = NULL;
    st = SecItemCopyMatching(cq, &out);
    printf("si-cert-find st=%d eq=%d\n", (int)st, (out && CFEqual(out, certs[0])) ? 1 : 0);
    if (out) CFRelease(out);
    CFRelease(cq);

    SecIdentityRef id = NULL;
    st = SecIdentityCreateWithCertificate(kc, certs[0], &id);
    printf("si-id-miss st=%d nn=%d\n", (int)st, id ? 1 : 0);
    if (id) CFRelease(id);

    /* Internet password add / find via search list */
    CFMutableDictionaryRef ip = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(ip, kSecClass, kSecClassInternetPassword);
    CFDictionarySetValue(ip, kSecAttrServer, CFSTR("hb.example"));
    CFDictionarySetValue(ip, kSecAttrAccount, CFSTR("alice"));
    CFDictionarySetValue(ip, kSecAttrProtocol, kSecAttrProtocolHTTPS);
    CFDictionarySetValue(ip, kSecUseKeychain, kc);
    CFDataRef spw = CFDataCreate(NULL, (const UInt8 *)"s3cret", 6);
    CFDictionarySetValue(ip, kSecValueData, spw);
    printf("si-ip-add st=%d\n", (int)SecItemAdd(ip, NULL));
    CFRelease(spw); CFRelease(ip);

    CFMutableDictionaryRef fq = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(fq, kSecClass, kSecClassInternetPassword);
    CFDictionarySetValue(fq, kSecAttrServer, CFSTR("hb.example"));
    CFDictionarySetValue(fq, kSecMatchSearchList, sl);
    CFDictionarySetValue(fq, kSecReturnData, kCFBooleanTrue);
    out = NULL;
    st = SecItemCopyMatching(fq, &out);
    printf("si-ip-find st=%d eq=%d\n", (int)st,
           (out && CFGetTypeID(out) == CFDataGetTypeID() &&
            CFDataGetLength((CFDataRef)out) == 6 &&
            memcmp(CFDataGetBytePtr((CFDataRef)out), "s3cret", 6) == 0) ? 1 : 0);
    if (out) CFRelease(out);
    CFRelease(fq);

    CFRelease(sl);
    sec_test_cleanup_temp_keychain(&kc, path);
}

/* ---- 3. SecAccess / SecACL / SecAccessControl ---- */
static void group_access_acl(void) {
    CFErrorRef e = NULL;
    SecAccessControlRef ac = SecAccessControlCreateWithFlags(NULL, kSecAttrAccessibleWhenUnlocked, kSecAccessControlUserPresence, &e);
    printf("ac-create nn=%d err=%ld tid=%d\n", ac ? 1 : 0, errc(e),
           (ac && CFGetTypeID(ac) == SecAccessControlGetTypeID()) ? 1 : 0);
    if (e) CFRelease(e); if (ac) CFRelease(ac);

    e = NULL;
    ac = SecAccessControlCreateWithFlags(NULL, kSecAttrAccessibleWhenUnlocked,
                                         kSecAccessControlOr | kSecAccessControlDevicePasscode | kSecAccessControlUserPresence, &e);
    printf("ac-or nn=%d err=%ld\n", ac ? 1 : 0, errc(e));
    if (e) CFRelease(e); if (ac) CFRelease(ac);

    e = NULL;
    ac = SecAccessControlCreateWithFlags(NULL, kSecAttrAccessibleWhenUnlocked,
                                         kSecAccessControlAnd | kSecAccessControlUserPresence, &e);
    printf("ac-and1 nn=%d err=%ld\n", ac ? 1 : 0, errc(e));
    if (e) CFRelease(e); if (ac) CFRelease(ac);

    e = NULL;
    ac = SecAccessControlCreateWithFlags(NULL, CFSTR("junk-protection"), kSecAccessControlUserPresence, &e);
    printf("ac-badprot nn=%d err=%ld\n", ac ? 1 : 0, errc(e));
    if (e) CFRelease(e); if (ac) CFRelease(ac);

    e = NULL;
    ac = SecAccessControlCreateWithFlags(NULL, kSecAttrAccessibleWhenUnlocked, kSecAccessControlApplicationPassword, &e);
    printf("ac-apppw nn=%d err=%ld\n", ac ? 1 : 0, errc(e));
    if (e) CFRelease(e); if (ac) CFRelease(ac);

    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(CFSTR("HBacl"), NULL, &acc);
    printf("acc-create st=%d nn=%d\n", (int)st, acc ? 1 : 0);
    if (!acc) return;
    CFArrayRef acls = NULL;
    SecAccessCopyACLList(acc, &acls);
    printf("acc-acls cnt=%ld\n", acls ? (long)CFArrayGetCount(acls) : -1L);
    if (acls) CFRelease(acls);

    SecACLRef acl = NULL;
    st = SecACLCreateWithSimpleContents(acc, NULL, CFSTR("hb acl"), 0, &acl);
    printf("acl-create st=%d nn=%d\n", (int)st, acl ? 1 : 0);
    if (acl) {
        uint32_t an = 0;
        st = SecACLGetAuthorizations(acl, NULL, &an);
        printf("acl-get0 st=%d n=%u\n", (int)st, (unsigned)an);

        CFStringRef av[2] = { kSecACLAuthorizationDecrypt, kSecACLAuthorizationEncrypt };
        CFArrayRef aal = CFArrayCreate(NULL, (const void **)av, 2, &kCFTypeArrayCallBacks);
        st = SecACLUpdateAuthorizations(acl, aal);
        printf("acl-update st=%d\n", (int)st);

        an = 0;
        st = SecACLGetAuthorizations(acl, NULL, &an);
        printf("acl-get1 st=%d n=%u\n", (int)st, (unsigned)an);
        if (an > 0 && an < 16) {
            CSSM_ACL_AUTHORIZATION_TAG tags[16];
            st = SecACLGetAuthorizations(acl, tags, &an);
            uint32_t sorted[16];
            for (uint32_t i = 0; i < an; i++) sorted[i] = (uint32_t)tags[i];
            qsort(sorted, an, sizeof sorted[0], cmp_u32);
            printf("acl-tags st=%d n=%u:", (int)st, (unsigned)an);
            for (uint32_t i = 0; i < an; i++) printf(" %u", sorted[i]);
            putchar('\n');
        }
        st = SecACLSetContents(acl, NULL, CFSTR("hb replaced"), 0);
        printf("acl-set st=%d\n", (int)st);
        an = 0;
        st = SecACLGetAuthorizations(acl, NULL, &an);
        printf("acl-get2 st=%d n=%u\n", (int)st, (unsigned)an);
        st = SecACLRemove(acl);
        printf("acl-remove st=%d\n", (int)st);
        acls = NULL;
        SecAccessCopyACLList(acc, &acls);
        printf("acc-after cnt=%ld\n", acls ? (long)CFArrayGetCount(acls) : -1L);
        if (acls) CFRelease(acls);
        CFRelease(aal);
        CFRelease(acl);
    }
    CFRelease(acc);
}

/* ---- 4. SecTrust & SecPolicy ---- */
static void print_dict_keys(const char *pre, CFDictionaryRef d) {
    if (!d) { printf("%s nn=0\n", pre); return; }
    CFIndex n = CFDictionaryGetCount(d);
    CFStringRef *keys = (CFStringRef *)calloc((size_t)(n ? n : 1), sizeof *keys);
    CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
    char *lines[64]; CFIndex nl = 0;
    for (CFIndex i = 0; i < n && nl < 64; i++) {
        char b[120] = {0};
        CFStringGetCString(keys[i], b, sizeof b, kCFStringEncodingUTF8);
        lines[nl++] = strdup(b);
    }
    qsort(lines, (size_t)nl, sizeof lines[0], cmp_str);
    printf("%s nn=1 cnt=%ld:", pre, (long)n);
    for (CFIndex i = 0; i < nl; i++) { printf(" %s", lines[i]); free(lines[i]); }
    putchar('\n');
    free(keys);
}

static void print_policy_oids(const char *pre, CFArrayRef pols) {
    char *lines[16]; CFIndex nl = 0;
    for (CFIndex i = 0; pols && i < CFArrayGetCount(pols) && nl < 16; i++) {
        SecPolicyRef p = (SecPolicyRef)CFArrayGetValueAtIndex(pols, i);
        CSSM_DATA oid = { 0, NULL };
        OSStatus st = SecPolicyGetOID(p, &oid);
        char line[128]; size_t off = (size_t)snprintf(line, sizeof line, "st=%d oid=", (int)st);
        for (uint32_t j = 0; j < oid.Length && j < 20; j++)
            off += (size_t)snprintf(line + off, sizeof line - off, "%02x", oid.Data[j]);
        lines[nl++] = strdup(line);
    }
    qsort(lines, (size_t)nl, sizeof lines[0], cmp_str);
    for (CFIndex i = 0; i < nl; i++) { printf("%s %s\n", pre, lines[i]); free(lines[i]); }
}

static void group_trust_policy(void) {
    SecCertificateRef carr[2] = { certs[0], certs[1] };
    CFArrayRef ca = CFArrayCreate(NULL, (const void **)carr, 2, &kCFTypeArrayCallBacks);
    SecTrustRef t = NULL;
    OSStatus st = SecTrustCreateWithCertificates(ca, NULL, &t);
    printf("tr-create st=%d nn=%d\n", (int)st, t ? 1 : 0);
    if (t) {
        CFIndex n = SecTrustGetCertificateCount(t);
        printf("tr-count n=%ld eq0=%d\n", (long)n,
               (n > 0 && CFEqual(SecTrustGetCertificateAtIndex(t, 0), certs[0])) ? 1 : 0);
        CFArrayRef ch = SecTrustCopyCertificateChain(t);
        printf("tr-chain nn=%d cnt=%ld\n", ch ? 1 : 0, ch ? (long)CFArrayGetCount(ch) : -1L);
        if (ch) CFRelease(ch);
        SecKeyRef k = SecTrustCopyKey(t);
        printf("tr-key nn=%d\n", k ? 1 : 0);
        if (k) CFRelease(k);

        CFDateRef d = CFDateCreate(NULL, 700000000.0);
        st = SecTrustSetVerifyDate(t, d);
        printf("tr-date st=%d same=%d\n", (int)st, SecTrustGetVerifyTime(t) == 700000000.0 ? 1 : 0);
        CFRelease(d);

        Boolean b = true;
        st = SecTrustGetNetworkFetchAllowed(t, &b);
        printf("tr-fetch0 st=%d v=%d\n", (int)st, b ? 1 : 0);
        st = SecTrustSetNetworkFetchAllowed(t, false);
        SecTrustGetNetworkFetchAllowed(t, &b);
        printf("tr-fetch-off st=%d v=%d\n", (int)st, b ? 1 : 0);
        st = SecTrustSetNetworkFetchAllowed(t, true);
        SecTrustGetNetworkFetchAllowed(t, &b);
        printf("tr-fetch-on st=%d v=%d\n", (int)st, b ? 1 : 0);
        printf("tr-aonly st=%d\n", (int)SecTrustSetAnchorCertificatesOnly(t, true));
        printf("tr-sct-null st=%d\n", (int)SecTrustSetSignedCertificateTimestamps(t, NULL));

        SecPolicyRef p1 = SecPolicyCreateBasicX509();
        SecPolicyRef p2 = SecPolicyCreateSSL(true, CFSTR("example.com"));
        SecPolicyRef parr[2] = { p1, p2 };
        CFArrayRef pols = CFArrayCreate(NULL, (const void **)parr, 2, &kCFTypeArrayCallBacks);
        printf("tr-pol-set st=%d\n", (int)SecTrustSetPolicies(t, pols));
        CFArrayRef got = NULL;
        st = SecTrustCopyPolicies(t, &got);
        printf("tr-pol-copy st=%d cnt=%ld\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L);
        print_policy_oids("tr-pol", got);
        if (got) CFRelease(got);
        printf("tr-pol-single st=%d\n", (int)SecTrustSetPolicies(t, p1));
        got = NULL;
        SecTrustCopyPolicies(t, &got);
        print_policy_oids("tr-pol1", got);
        if (got) CFRelease(got);
        CFRelease(pols); CFRelease(p1); CFRelease(p2);

        CFDateRef ev = CFDateCreate(NULL, 800000000.0);
        SecTrustSetVerifyDate(t, ev);
        CFRelease(ev);
        SecTrustSetNetworkFetchAllowed(t, false);
        CFErrorRef e = NULL;
        Boolean ok = SecTrustEvaluateWithError(t, &e);
        printf("tr-eval ok=%d err=%ld\n", ok ? 1 : 0, errc(e));
        if (e) CFRelease(e);
        SecTrustResultType tr = (SecTrustResultType)99;
        st = SecTrustGetTrustResult(t, &tr);
        printf("tr-result st=%d r=%d\n", (int)st, (int)tr);
        CFDictionaryRef res = SecTrustCopyResult(t);
        print_dict_keys("tr-resdict", res);
        if (res) CFRelease(res);
        CFRelease(t);
    }
    CFRelease(ca);
}

/* ---- 5. SecCertificate & SecKey (ephemeral, zero keychain touch) ---- */
static void group_cert_key(void) {
    CFStringRef sum = SecCertificateCopySubjectSummary(certs[0]);
    char sb[128] = {0};
    if (sum) { CFStringGetCString(sum, sb, sizeof sb, kCFStringEncodingUTF8); CFRelease(sum); }
    printf("ck-summary=%s\n", sb);
    CFErrorRef err = NULL;
    CFDataRef ser = SecCertificateCopySerialNumberData(certs[0], &err);
    printf("ck-serial nn=%d err=%ld len=%ld\n", ser ? 1 : 0, errc(err), ser ? (long)CFDataGetLength(ser) : -1L);
    if (err) CFRelease(err); if (ser) CFRelease(ser);

    /* Ephemeral EC P-256 keypair: sign + verify + ECDH */
    CFMutableDictionaryRef kp = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int bits = 256;
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    CFDictionarySetValue(kp, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
    CFDictionarySetValue(kp, kSecAttrKeySizeInBits, nb);
    CFDictionarySetValue(kp, kSecAttrIsPermanent, kCFBooleanFalse);
    CFDictionarySetValue(kp, kSecUseDataProtectionKeychain, kCFBooleanTrue);
    CFRelease(nb);
    err = NULL;
    SecKeyRef priv = SecKeyCreateRandomKey(kp, &err);
    SecKeyRef priv2 = SecKeyCreateRandomKey(kp, NULL);
    CFRelease(kp);
    printf("ck-ec-gen nn=%d err=%ld blk=%zu\n", priv ? 1 : 0, errc(err), priv ? SecKeyGetBlockSize(priv) : 0);
    if (err) CFRelease(err);
    if (priv && priv2) {
        SecKeyRef pub = SecKeyCopyPublicKey(priv);
        SecKeyRef pub2 = SecKeyCopyPublicKey(priv2);
        CFDataRef msg = CFDataCreate(NULL, (const UInt8 *)"hello-eden", 10);
        err = NULL;
        CFDataRef sig = SecKeyCreateSignature(priv, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, &err);
        Boolean vok = sig ? SecKeyVerifySignature(pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, sig, NULL) : false;
        printf("ck-ec-sign nn=%d err=%ld verify=%d\n", sig ? 1 : 0, errc(err), vok ? 1 : 0);
        if (err) CFRelease(err); if (sig) CFRelease(sig); CFRelease(msg);

        CFMutableDictionaryRef xp = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDataRef s1 = SecKeyCopyKeyExchangeResult(priv, kSecKeyAlgorithmECDHKeyExchangeStandard, pub2, xp, NULL);
        CFDataRef s2 = SecKeyCopyKeyExchangeResult(priv2, kSecKeyAlgorithmECDHKeyExchangeStandard, pub, xp, NULL);
        printf("ck-ecdh nn=%d,%d eq=%d len=%ld\n", s1 ? 1 : 0, s2 ? 1 : 0,
               (s1 && s2 && CFEqual(s1, s2)) ? 1 : 0, s1 ? (long)CFDataGetLength(s1) : -1L);
        if (s1) CFRelease(s1); if (s2) CFRelease(s2); CFRelease(xp);

        CFDataRef ext = SecKeyCopyExternalRepresentation(pub, NULL);
        CFMutableDictionaryRef rp = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(rp, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
        CFDictionarySetValue(rp, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        SecKeyRef pub_rt = ext ? SecKeyCreateWithData(ext, rp, NULL) : NULL;
        printf("ck-ec-rt nn=%d eq=%d\n", pub_rt ? 1 : 0, (pub_rt && CFEqual(pub, pub_rt)) ? 1 : 0);
        if (pub_rt) CFRelease(pub_rt); if (ext) CFRelease(ext); CFRelease(rp);
        if (pub) CFRelease(pub); if (pub2) CFRelease(pub2);
    }
    if (priv) CFRelease(priv);
    if (priv2) CFRelease(priv2);
}

/* ---- 6. SecTransform ---- */
static void group_transform(void) {
    CFDataRef in = CFDataCreate(NULL, (const UInt8 *)"eden-security", 13);
    CFErrorRef err = NULL;
    SecTransformRef d = SecDigestTransformCreate(kSecDigestSHA2, 256, &err);
    if (d) {
        SecTransformSetAttribute(d, kSecTransformInputAttributeName, in, NULL);
        CFDataRef out = (CFDataRef)SecTransformExecute(d, &err);
        if (out && CFGetTypeID(out) == CFDataGetTypeID())
            hexout("tx-sha256", CFDataGetBytePtr(out), (size_t)CFDataGetLength(out), 32);
        else
            printf("tx-sha256 err=%ld\n", errc(err));
        if (out) CFRelease(out);
        CFRelease(d);
    }
    if (err) { CFRelease(err); err = NULL; }

    SecTransformRef enc = SecEncodeTransformCreate(kSecBase64Encoding, &err);
    SecTransformRef dec = SecDecodeTransformCreate(kSecBase64Encoding, &err);
    SecGroupTransformRef grp = SecTransformCreateGroupTransform();
    if (enc && dec && grp) {
        SecTransformSetAttribute(enc, kSecTransformInputAttributeName, in, NULL);
        SecTransformConnectTransforms(enc, kSecTransformOutputAttributeName, dec, kSecTransformInputAttributeName, grp, &err);
        CFDataRef rt = (CFDataRef)SecTransformExecute(grp, &err);
        printf("tx-b64-grp nn=%d eq=%d\n", rt ? 1 : 0, (rt && CFEqual(rt, in)) ? 1 : 0);
        if (rt) CFRelease(rt);
    }
    if (enc) CFRelease(enc); if (dec) CFRelease(dec); if (grp) CFRelease(grp);
    if (err) CFRelease(err);
    CFRelease(in);
}

/* ---- 7. CMS ---- */
static void group_cms(void) {
    CMSEncoderRef enc = NULL;
    OSStatus st = CMSEncoderCreate(&enc);
    printf("cm-create st=%d nn=%d\n", (int)st, enc ? 1 : 0);
    if (!enc) return;
    SecCertificateRef sup[2] = { certs[0], certs[2] };
    CFArrayRef supa = CFArrayCreate(NULL, (const void **)sup, 2, &kCFTypeArrayCallBacks);
    printf("cm-sup st=%d\n", (int)CMSEncoderAddSupportingCerts(enc, supa));
    printf("cm-sup-null st=%d\n", (int)CMSEncoderAddSupportingCerts(enc, NULL));
    printf("cm-signattr st=%d\n", (int)CMSEncoderAddSignedAttributes(enc, kCMSAttrSigningTime));
    printf("cm-update st=%d,%d\n", (int)CMSEncoderUpdateContent(enc, "hel", 3), (int)CMSEncoderUpdateContent(enc, "lo", 2));
    printf("cm-detached st=%d\n", (int)CMSEncoderSetHasDetachedContent(enc, true));
    CFDataRef out = NULL;
    st = CMSEncoderCopyEncodedContent(enc, &out);
    printf("cm-encode st=%d nn=%d\n", (int)st, out ? 1 : 0);
    CFRelease(enc);
    CFRelease(supa);
    if (!out) return;

    const UInt8 *p = CFDataGetBytePtr(out);
    CFIndex len = CFDataGetLength(out);
    CMSDecoderRef dec = NULL;
    st = CMSDecoderCreate(&dec);
    printf("cm-dec-create st=%d nn=%d\n", (int)st, dec ? 1 : 0);
    if (dec) {
        printf("cm-dec-update st=%d\n", (int)CMSDecoderUpdateMessage(dec, p, (size_t)len));
        printf("cm-dec-final st=%d\n", (int)CMSDecoderFinalizeMessage(dec));
        Boolean en = true;
        st = CMSDecoderIsContentEncrypted(dec, &en);
        printf("cm-dec-enc st=%d v=%d\n", (int)st, en ? 1 : 0);
        CFDataRef ect = NULL;
        st = CMSDecoderCopyEncapsulatedContentType(dec, &ect);
        printf("cm-dec-ect st=%d nn=%d\n", (int)st, ect ? 1 : 0);
        if (ect) { hexout("cm-dec-ect-oid", CFDataGetBytePtr(ect), (size_t)CFDataGetLength(ect), 16); CFRelease(ect); }
        CFDataRef c = NULL;
        st = CMSDecoderCopyContent(dec, &c);
        printf("cm-dec-content st=%d nn=%d len=%ld\n", (int)st, c ? 1 : 0, c ? (long)CFDataGetLength(c) : -1L);
        if (c) CFRelease(c);
        size_t ns = 99;
        st = CMSDecoderGetNumSigners(dec, &ns);
        printf("cm-dec-signers st=%d n=%zu\n", (int)st, ns);
        CFArrayRef cc = NULL;
        st = CMSDecoderCopyAllCerts(dec, &cc);
        printf("cm-dec-certs st=%d cnt=%ld\n", (int)st, cc ? (long)CFArrayGetCount(cc) : -1L);
        if (cc) CFRelease(cc);
        SecCertificateRef sc = NULL;
        st = CMSDecoderCopySignerCert(dec, 0, &sc);
        printf("cm-dec-signercert st=%d nn=%d\n", (int)st, sc ? 1 : 0);
        if (sc) CFRelease(sc);
        printf("cm-dec-reuse st=%d\n", (int)CMSDecoderUpdateMessage(dec, p, 4));
        printf("cm-dec-refinal st=%d\n", (int)CMSDecoderFinalizeMessage(dec));
        CFRelease(dec);
    }
    CMSDecoderRef trunc = NULL;
    CMSDecoderCreate(&trunc);
    if (trunc) {
        printf("cm-trunc-update st=%d\n", (int)CMSDecoderUpdateMessage(trunc, p, (size_t)(len / 2)));
        printf("cm-trunc-final st=%d\n", (int)CMSDecoderFinalizeMessage(trunc));
        CFRelease(trunc);
    }
    CFRelease(out);
}

/* ---- 8. Authorization parameter/non-interactive edges ---- */
static void group_auth(void) {
    AuthorizationExternalForm ext;
    memset(&ext, 0, sizeof ext);
    printf("au-ext-null st=%d\n", (int)AuthorizationMakeExternalForm(NULL, &ext));
    printf("au-fromext-null st=%d\n", (int)AuthorizationCreateFromExternalForm(NULL, NULL));
    printf("au-free-null st=%d\n", (int)AuthorizationFree(NULL, kAuthorizationFlagDefaults));
}

int main(void) {
    
    setbuf(stdout, NULL);
    certs[0] = make_cert(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make_cert(cert_ca_ec, cert_ca_ec_len);
    certs[2] = make_cert(cert_san_only, cert_san_only_len);
    certs[3] = make_cert(cert_email_order, cert_email_order_len);
    run_case("keychain", group_keychain);
    run_case("secitem", group_secitem);
    run_case("access-acl", group_access_acl);
    run_case("trust-policy", group_trust_policy);
    run_case("cert-key", group_cert_key);
    run_case("transform", group_transform);
    run_case("cms", group_cms);
    run_case("auth", group_auth);
    return 0;
}
