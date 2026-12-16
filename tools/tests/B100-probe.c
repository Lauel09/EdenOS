// SPDX-License-Identifier: MPL-2.0
/* B100 probe: Security breadth 42, new corners beyond B97 (item query/add/
 * update/delete type edges, policy creator/property edges, trust setter
 * edges, RSA encrypt/decrypt-tamper and key-gen/fromdata matrices, digest
 * transform types, identity/access/ACL entries, SecPKCS12Import fixture,
 * CMS encoder/decoder reuse edges, keychain search/open, SecStaticCode
 * paths). One forked child per case; only coarse CF kinds are printed
 * (type IDs differ host/Eden), ACL order is aggregated sorted (host order
 * is nondeterministic), persistent-ref length is reported as nonzero only.
 * Host golden: tools/tests/B100-probe.host.txt (two identical runs).
 * Dropped (host crashes, survey out/B100/scratch*.c): SecItemCopyMatching
 * search-list string element, SecPolicyCreateWithProperties ssl-host
 * property read in the combined certpol sequence, SecTrustCreate with NULL
 * certs, SecKeyCreateSignature/digest NULL data, SecKeyVerify NULL sig,
 * SecKeyCreateEncryptedData NULL data, SecAccessCreate string trusted app,
 * SecPKCS12Import NULL data, CMSEncoderSetSignerAlgorithm NULL,
 * SecKeychainOpen NULL path, SecKeyCreateRandomKey without size/type.
 * AuthorizationCreate is not pinned: the survey host returns -60008 for
 * every variant while Eden creates in-process refs (B45); see Docs. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/Authorization.h>
#include <Security/CMSDecoder.h>
#include <Security/CMSEncoder.h>
#include <Security/SecKey.h>
#include <Security/SecPolicy.h>
#include <Security/SecTransform.h>
#include <Security/SecTrust.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include "B84-certs.h"
#include "B97-cms.h"
#include "B100-p12.h"

static SecCertificateRef certs[2];
static SecCertificateRef make(const uint8_t *der, size_t len) { CFDataRef d = CFDataCreate(NULL, der, len); SecCertificateRef c = SecCertificateCreateWithData(NULL, d); CFRelease(d); return c; }
static CFMutableDictionaryRef md(void) { return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static long errc(CFErrorRef e) { return e ? (long)CFErrorGetCode(e) : 0L; }
static const char *kind(CFTypeRef v) {
    if (!v) return "null";
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) return "str";
    if (t == CFDataGetTypeID()) return "data";
    if (t == CFArrayGetTypeID()) return "arr";
    if (t == CFDictionaryGetTypeID()) return "dict";
    if (t == CFNumberGetTypeID()) return "num";
    if (t == CFBooleanGetTypeID()) return "bool";
    return "other";
}
static SecKeychainRef KC = NULL;
static void run(const char *n, void (*fn)(void)) {
    fflush(stdout); pid_t p = fork();
    if (p == 0) { sec_test_disable_ui(); int dn = open("/dev/null", 1); if (dn >= 0) dup2(dn, 2); fn(); if (KC) { SecKeychainDelete(KC); CFRelease(KC); KC = NULL; } fflush(stdout); _exit(0); }
    int st = 0, t = 0; pid_t w;
    while ((w = waitpid(p, &st, WNOHANG)) == 0 && t < 120) { usleep(100000); t++; }
    if (w == 0) { kill(p, SIGKILL); waitpid(p, &st, 0); printf("%s: child timeout\n", n); return; }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
        printf("%s: child %s %d\n", n, WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
}
static CFNumberRef num(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }
static void print_keys_sorted(const char *tag, CFDictionaryRef d) {
    if (!d) { printf("%s keys=NULL\n", tag); return; }
    CFIndex n = CFDictionaryGetCount(d);
    const void *ks[32]; if (n > 32) n = 32;
    CFDictionaryGetKeysAndValues(d, ks, NULL);
    for (CFIndex i = 1; i < n; i++) for (CFIndex j = i; j > 0; j--) {
        const void *a = ks[j - 1], *b = ks[j];
        int cmp = 0;
        if (a && b && CFGetTypeID(a) == CFStringGetTypeID() && CFGetTypeID(b) == CFStringGetTypeID())
            cmp = (int)CFStringCompare((CFStringRef)a, (CFStringRef)b, 0);
        if (cmp <= 0) break;
        ks[j] = a; ks[j - 1] = b;
    }
    printf("%s keys=", tag);
    for (CFIndex i = 0; i < n; i++) {
        char buf[160]; buf[0] = 0;
        if (ks[i] && CFGetTypeID(ks[i]) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)ks[i], buf, sizeof buf, kCFStringEncodingUTF8);
        else snprintf(buf, sizeof buf, "?");
        printf("%s%s", i ? "," : "", buf);
    }
    putchar('\n');
}

/* ---- keychain item edges (own keychain per case) ---- */

static CFArrayRef SEARCH;
static void kcsetup(void) {
    static char kcpath[512]; sec_test_temp_kc_path(kcpath, sizeof kcpath, "B100"); unlink(kcpath);
    SecKeychainCreate(kcpath, 4, "pass", false, NULL, &KC);
    CFMutableDictionaryRef add = md();
    CFDictionarySetValue(add, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("svc"));
    CFDictionarySetValue(add, kSecAttrAccount, CFSTR("acct"));
    CFDataRef pw = CFDataCreate(NULL, (const uint8_t *)"secret", 6);
    CFDictionarySetValue(add, kSecValueData, pw); CFDictionarySetValue(add, kSecUseKeychain, KC);
    SecItemAdd(add, NULL); CFRelease(pw); CFRelease(add);
    SEARCH = CFArrayCreate(NULL, (const void **)&KC, 1, &kCFTypeArrayCallBacks);
}
static CFMutableDictionaryRef baseq(void) { CFMutableDictionaryRef q = md(); CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword); CFDictionarySetValue(q, kSecAttrService, CFSTR("svc")); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); return q; }
static void qprint(const char *tag, OSStatus st, CFTypeRef r) {
    long len = (r && CFGetTypeID(r) == CFDataGetTypeID()) ? (long)CFDataGetLength((CFDataRef)r) : -1L;
    long cnt = (r && CFGetTypeID(r) == CFArrayGetTypeID()) ? (long)CFArrayGetCount((CFArrayRef)r) : -1L;
    printf("%s st=%d kind=%s len=%ld cnt=%ld\n", tag, (int)st, kind(r), len, cnt);
    if (r) CFRelease(r);
}
static void q_svcnum(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFNumberRef nb = num(42); CFDictionarySetValue(q, kSecAttrService, nb); CFRelease(nb); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("svc-num", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_acctdata(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"acct", 4); CFDictionarySetValue(q, kSecAttrAccount, d); CFRelease(d); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("acct-data", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_svcempty(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecAttrService, CFSTR("")); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("svc-empty", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_limitnum(const char *tag, int v, int retdata) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFNumberRef nb = num(v); CFDictionarySetValue(q, kSecMatchLimit, nb); CFRelease(nb); if (retdata) CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint(tag, SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_limitzero(void) { q_limitnum("limit-zero", 0, 1); }
static void q_limitneg(void) { q_limitnum("limit-neg1", -1, 1); }
static void q_limittwo(void) { q_limitnum("limit-num2", 2, 1); }
static void q_limit99(void) { q_limitnum("limit-num99", 99, 1); }
static void q_limitstr(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecMatchLimit, CFSTR("bogus")); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("limit-str", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_limitall_noret(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll); CFTypeRef r = NULL; qprint("limit-all-noret", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_limitone_attrs(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue); CFTypeRef r = NULL; qprint("limit-one-attrs", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_nullresult(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); printf("null-result st=%d\n", (int)SecItemCopyMatching(q, NULL)); CFRelease(q); }
static void q_persist(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecReturnPersistentRef, kCFBooleanTrue); CFTypeRef r = NULL; OSStatus st = SecItemCopyMatching(q, &r); printf("persist st=%d kind=%s nonzero=%d\n", (int)st, kind(r), r && CFGetTypeID(r) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)r) > 0); if (r) CFRelease(r); CFRelease(q); }
static void q_sync(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecAttrSynchronizable, kCFBooleanTrue); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("q-sync-true", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_retdata_str(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecReturnData, CFSTR("yes")); CFTypeRef r = NULL; qprint("retdata-str", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_searchempty(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFArrayRef e = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks); CFDictionarySetValue(q, kSecMatchSearchList, e); CFRelease(e); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("search-empty", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void q_searchstr(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecMatchSearchList, CFSTR("nope")); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFTypeRef r = NULL; qprint("search-str", SecItemCopyMatching(q, &r), r); CFRelease(q); }
static void add_common(CFMutableDictionaryRef a, const char *tag) { CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"x", 1); CFDictionarySetValue(a, kSecValueData, d); CFDictionarySetValue(a, kSecUseKeychain, KC); printf("%s st=%d\n", tag, (int)SecItemAdd(a, NULL)); CFRelease(d); CFRelease(a); }
static void add_noclass(void) { kcsetup(); CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrService, CFSTR("s2")); add_common(a, "add-noclass"); }
static void add_nosvc(void) { kcsetup(); CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassGenericPassword); add_common(a, "add-nosvc-acct"); }
static void add_inetbare(void) { kcsetup(); CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassInternetPassword); add_common(a, "add-internet-bare"); }
static void add_syncstr(void) { kcsetup(); CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassGenericPassword); CFDictionarySetValue(a, kSecAttrService, CFSTR("s3")); CFDictionarySetValue(a, kSecAttrAccount, CFSTR("a")); CFDictionarySetValue(a, kSecAttrSynchronizable, CFSTR("yes")); add_common(a, "add-sync-str"); }
static void add_accessnum(void) { kcsetup(); CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassGenericPassword); CFDictionarySetValue(a, kSecAttrService, CFSTR("s4")); CFDictionarySetValue(a, kSecAttrAccount, CFSTR("a")); CFNumberRef nb = num(7); CFDictionarySetValue(a, kSecAttrAccessible, nb); CFRelease(nb); add_common(a, "add-accessible-num"); }
static void upd_emptyq(void) { kcsetup(); CFMutableDictionaryRef q = md(), u = md(); CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"y", 1); CFDictionarySetValue(u, kSecValueData, d); printf("upd-emptyq st=%d\n", (int)SecItemUpdate(q, u)); CFRelease(d); CFRelease(u); CFRelease(q); }
static void upd_emptyattrs(void) { kcsetup(); CFMutableDictionaryRef q = baseq(), u = md(); printf("upd-emptyattrs st=%d\n", (int)SecItemUpdate(q, u)); CFRelease(u); CFRelease(q); }
static void upd_badlimit(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecMatchLimit, CFSTR("bogus")); CFMutableDictionaryRef u = md(); CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"y", 1); CFDictionarySetValue(u, kSecValueData, d); printf("upd-badlimit st=%d\n", (int)SecItemUpdate(q, u)); CFRelease(d); CFRelease(u); CFRelease(q); }
static void del_emptyq(void) { kcsetup(); CFMutableDictionaryRef q = md(); printf("del-emptyq st=%d\n", (int)SecItemDelete(q)); CFRelease(q); }
static void del_badlimit(void) { kcsetup(); CFMutableDictionaryRef q = baseq(); CFDictionarySetValue(q, kSecAttrService, CFSTR("nope")); CFDictionarySetValue(q, kSecMatchLimit, CFSTR("bogus")); printf("del-badlimit st=%d\n", (int)SecItemDelete(q)); CFRelease(q); }

/* ---- certificate/policy edges ---- */
static void cert_edges(void) {
    SecCertificateRef c = SecCertificateCreateWithData(NULL, NULL); printf("cert-nulldata nn=%d\n", c ? 1 : 0); if (c) CFRelease(c);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0); c = SecCertificateCreateWithData(NULL, empty); printf("cert-empty nn=%d\n", c ? 1 : 0); if (c) CFRelease(c); CFRelease(empty);
}
static void polprops(const char *tag, SecPolicyRef p) {
    printf("%s nn=%d", tag, p ? 1 : 0);
    if (p) { CFDictionaryRef d = SecPolicyCopyProperties(p); printf(" propcnt=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L); print_keys_sorted(tag, d); if (d) CFRelease(d); CFRelease(p); }
    else putchar('\n');
}
static void pol_ssl(void) {
    polprops("ssl-empty", SecPolicyCreateSSL(true, CFSTR("")));
    polprops("ssl-client", SecPolicyCreateSSL(false, CFSTR("example.com")));
    CFNumberRef nb = num(5); polprops("ssl-numhost", SecPolicyCreateSSL(true, (CFStringRef)nb)); CFRelease(nb);
    polprops("ssl-nullhost", SecPolicyCreateSSL(false, NULL));
}
static void pol_rev(void) {
    CFOptionFlags fl[] = {0, 31, 32, 33, 64, 127, 128, 65535};
    for (unsigned i = 0; i < sizeof(fl) / sizeof(fl[0]); i++) {
        SecPolicyRef p = SecPolicyCreateRevocation(fl[i]);
        printf("rev[%llu] nn=%d\n", (unsigned long long)fl[i], p ? 1 : 0);
        if (p) CFRelease(p);
    }
}
static void pol_withprops(void) {
    polprops("wp-ssl-null", SecPolicyCreateWithProperties(kSecPolicyAppleSSL, NULL));
    CFMutableDictionaryRef d = md(); CFDictionarySetValue(d, CFSTR("SSL.HostName"), CFSTR("h.example"));
    polprops("wp-ssl-host", SecPolicyCreateWithProperties(kSecPolicyAppleSSL, d)); CFRelease(d);
    polprops("wp-oid12345", SecPolicyCreateWithProperties(CFSTR("1.2.3.4.5"), NULL));
    polprops("wp-nullid", SecPolicyCreateWithProperties(NULL, NULL));
    CFNumberRef nb = num(5); SecPolicyRef p = SecPolicyCreateWithProperties((CFTypeRef)nb, NULL); printf("wp-num nn=%d\n", p ? 1 : 0); if (p) CFRelease(p); CFRelease(nb);
}
static void pol_withoid(void) {
    polprops("withoid-std", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.19")));
    SecPolicyRef p = SecPolicyCreateWithOID(NULL); printf("withoid-null nn=%d\n", p ? 1 : 0); if (p) CFRelease(p);
    polprops("basic", SecPolicyCreateBasicX509());
}

/* ---- trust edges ---- */
static void tr_arrstr(void) { CFTypeRef els[] = {CFSTR("notcert")}; CFArrayRef a = CFArrayCreate(NULL, els, 1, &kCFTypeArrayCallBacks); SecTrustRef t = NULL; printf("tr-arrstr st=%d nn=%d\n", (int)SecTrustCreateWithCertificates(a, NULL, &t), t ? 1 : 0); if (t) CFRelease(t); CFRelease(a); }
static void tr_polstr(void) { CFTypeRef els[] = {CFSTR("notpolicy")}; CFArrayRef a = CFArrayCreate(NULL, els, 1, &kCFTypeArrayCallBacks); SecTrustRef t = NULL; printf("tr-polstr st=%d nn=%d\n", (int)SecTrustCreateWithCertificates(certs[0], a, &t), t ? 1 : 0); if (t) CFRelease(t); CFRelease(a); }
static void tr_nullout(void) { printf("tr-nullout st=%d\n", (int)SecTrustCreateWithCertificates(certs[0], NULL, NULL)); }
static void tr_emptycerts(void) { CFArrayRef a = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks); SecTrustRef t = NULL; printf("tr-emptycerts st=%d nn=%d\n", (int)SecTrustCreateWithCertificates(a, NULL, &t), t ? 1 : 0); if (t) CFRelease(t); CFRelease(a); }
static void tr_setters(void) {
    SecTrustRef t = NULL; OSStatus st = SecTrustCreateWithCertificates(certs[0], NULL, &t);
    printf("tr-create st=%d nn=%d\n", (int)st, t ? 1 : 0); if (!t) return;
    CFArrayRef got = NULL; st = SecTrustCopyCustomAnchorCertificates(t, &got);
    printf(" anchors-before st=%d nn=%d cnt=%ld\n", (int)st, got ? 1 : 0, got ? (long)CFArrayGetCount(got) : -1L); if (got) CFRelease(got);
    printf(" setanchors-null %d\n", (int)SecTrustSetAnchorCertificates(t, NULL));
    printf(" setanchors-str %d\n", (int)SecTrustSetAnchorCertificates(t, (CFArrayRef)CFSTR("x")));
    printf(" setpol-null %d\n", (int)SecTrustSetPolicies(t, NULL));
    CFArrayRef e = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks); printf(" setpol-emptyarr %d\n", (int)SecTrustSetPolicies(t, (SecPolicyRef)e)); CFRelease(e);
    printf(" setdate-null %d\n", (int)SecTrustSetVerifyDate(t, NULL));
    printf(" setopts-ffffffff %d\n", (int)SecTrustSetOptions(t, 0xffffffffu));
    printf(" getresult-nullout %d\n", (int)SecTrustGetTrustResult(t, NULL));
    got = NULL; st = SecTrustCopyCustomAnchorCertificates(t, &got);
    printf(" anchors-after-nullset st=%d nn=%d cnt=%ld\n", (int)st, got ? 1 : 0, got ? (long)CFArrayGetCount(got) : -1L); if (got) CFRelease(got);
    CFRelease(t);
}

/* ---- key edges ---- */
static void key_enc(void) {
    SecKeyRef rsa = SecCertificateCopyKey(certs[0]), ec = SecCertificateCopyKey(certs[1]);
    CFDataRef msg = CFDataCreate(NULL, (const uint8_t *)"eden", 4), empty = CFDataCreate(NULL, NULL, 0);
    uint8_t bigbuf[300]; memset(bigbuf, 'A', sizeof bigbuf); CFDataRef big = CFDataCreate(NULL, bigbuf, sizeof bigbuf);
    CFErrorRef e = NULL; CFDataRef ct;
    struct { const char *tag; SecKeyRef k; CFStringRef alg; CFDataRef d; } cs[] = {
        {"enc-rsa-pub", rsa, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, msg},
        {"enc-rsa-empty", rsa, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, empty},
        {"enc-rsa-toolong", rsa, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, big},
        {"enc-ec-rsaalg", ec, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, msg},
        {"enc-rsa-ecalg", rsa, kSecKeyAlgorithmECDHKeyExchangeStandard, msg},
    };
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
        ct = cs[i].k ? SecKeyCreateEncryptedData(cs[i].k, cs[i].alg, cs[i].d, &e) : NULL;
        printf("%s nn=%d err=%ld len=%ld\n", cs[i].tag, ct ? 1 : 0, errc(e), ct ? (long)CFDataGetLength(ct) : -1L);
        if (e) { CFRelease(e); e = NULL; } if (ct) CFRelease(ct);
    }
    if (rsa) CFRelease(rsa); if (ec) CFRelease(ec);
    CFRelease(msg); CFRelease(empty); CFRelease(big);
}
static void key_dec_tamper(void) {
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA); CFNumberRef nb = num(1024); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFDataRef msg = CFDataCreate(NULL, (const uint8_t *)"eden", 4); CFErrorRef e = NULL;
    SecKeyRef k = SecKeyCreateRandomKey(a, &e); CFRelease(a);
    printf("gen-rsa1024 nn=%d err=%ld\n", k ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
    if (!k) { CFRelease(msg); return; }
    SecKeyRef pub = SecKeyCopyPublicKey(k);
    CFDataRef c2 = pub ? SecKeyCreateEncryptedData(pub, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, msg, &e) : NULL;
    printf(" gen-enc nn=%d err=%ld\n", c2 ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
    if (c2) {
        CFDataRef pt = SecKeyCreateDecryptedData(k, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, c2, &e);
        printf(" gen-dec nn=%d eq=%d err=%ld\n", pt ? 1 : 0, pt && CFEqual(pt, msg) ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (pt) CFRelease(pt);
        CFMutableDataRef m = CFDataCreateMutableCopy(NULL, 0, c2); uint8_t *bp = CFDataGetMutableBytePtr(m); bp[0] ^= 0xff;
        pt = SecKeyCreateDecryptedData(k, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, m, &e);
        printf(" gen-dec-tamper nn=%d err=%ld\n", pt ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (pt) CFRelease(pt); CFRelease(m); CFRelease(c2);
    }
    if (pub) CFRelease(pub); CFRelease(k); CFRelease(msg);
}
static void key_sign(void) {
    SecKeyRef ec = SecCertificateCopyKey(certs[1]);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0), msg = CFDataCreate(NULL, (const uint8_t *)"eden", 4);
    CFErrorRef e = NULL;
    CFDataRef sig = ec ? SecKeyCreateSignature(ec, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, empty, &e) : NULL;
    printf("sign-ec-empty nn=%d err=%ld len=%ld\n", sig ? 1 : 0, errc(e), sig ? (long)CFDataGetLength(sig) : -1L);
    if (e) { CFRelease(e); e = NULL; } if (sig) CFRelease(sig);
    if (ec) { CFDataRef bogus = CFDataCreate(NULL, (const uint8_t *)"x", 1); Boolean ok = SecKeyVerifySignature(ec, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, bogus, &e); printf("verify-ec-short-sig ok=%d err=%ld\n", ok ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } CFRelease(bogus); }
    /* RSA sign/verify of empty data with a generated key */
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA); CFNumberRef nb = num(1024); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    SecKeyRef k = SecKeyCreateRandomKey(a, &e); CFRelease(a);
    if (k) {
        sig = SecKeyCreateSignature(k, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, empty, &e);
        printf("rsa-sign-empty nn=%d err=%ld len=%ld\n", sig ? 1 : 0, errc(e), sig ? (long)CFDataGetLength(sig) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        if (sig) { SecKeyRef pub = SecKeyCopyPublicKey(k); Boolean ok = pub ? SecKeyVerifySignature(pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, empty, sig, &e) : false; printf(" rsa-verify-empty ok=%d err=%ld\n", ok ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (pub) CFRelease(pub); CFRelease(sig); }
        CFRelease(k);
    } else printf("rsa-sign-empty gen nn=0 err=%ld\n", errc(e));
    if (e) CFRelease(e);
    CFRelease(empty); CFRelease(msg); if (ec) CFRelease(ec);
}
static void key_aesimp(void) {
    uint8_t raw[64]; for (int i = 0; i < 64; i++) raw[i] = (uint8_t)i; CFDataRef kd = CFDataCreate(NULL, raw, 64);
    int sizes[] = {0, 16, 32, 33, 64};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeAES); CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassSymmetric);
        CFNumberRef nb = num(sizes[i]); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
        CFErrorRef e = NULL; SecKeyRef kk = SecKeyCreateWithData(kd, a, &e);
        printf("aesimp[%d] nn=%d err=%ld\n", sizes[i], kk ? 1 : 0, errc(e));
        if (e) CFRelease(e); if (kk) CFRelease(kk); CFRelease(a);
    }
    CFRelease(kd);
}
static void key_fromdata(void) {
    SecKeyRef ec = SecCertificateCopyKey(certs[1]);
    CFDataRef ext = ec ? SecKeyCopyExternalRepresentation(ec, NULL) : NULL;
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom); CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    CFErrorRef e = NULL; SecKeyRef kk = ext ? SecKeyCreateFromData(a, ext, &e) : NULL;
    printf("fromdata-ecpub nn=%d err=%ld block=%zu\n", kk ? 1 : 0, errc(e), kk ? (size_t)SecKeyGetBlockSize(kk) : 0);
    if (e) { CFRelease(e); e = NULL; } if (kk) CFRelease(kk); CFRelease(a); if (ext) CFRelease(ext); if (ec) CFRelease(ec);
    uint8_t raw[32]; for (int i = 0; i < 32; i++) raw[i] = (uint8_t)(i + 1); CFDataRef kd = CFDataCreate(NULL, raw, 32);
    a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeAES);
    kk = SecKeyCreateFromData(a, kd, &e);
    printf("fromdata-aes nn=%d err=%ld block=%zu\n", kk ? 1 : 0, errc(e), kk ? (size_t)SecKeyGetBlockSize(kk) : 0);
    if (e) CFRelease(e); if (kk) CFRelease(kk); CFRelease(a); CFRelease(kd);
}
static void key_genbad(void) {
    struct { const char *tag; CFStringRef type; int bits; } cs[] = {
        {"rsa0", kSecAttrKeyTypeRSA, 0}, {"rsa-neg", kSecAttrKeyTypeRSA, -1},
        {"rsa512", kSecAttrKeyTypeRSA, 512}, {"ec224", kSecAttrKeyTypeECSECPrimeRandom, 224},
        {"bogus-type", CFSTR("bogus"), 256},
    };
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
        CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, cs[i].type);
        CFNumberRef nb = num(cs[i].bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
        CFErrorRef e = NULL; SecKeyRef k = SecKeyCreateRandomKey(a, &e);
        printf("genbad[%s] nn=%d err=%ld\n", cs[i].tag, k ? 1 : 0, errc(e));
        if (e) CFRelease(e); if (k) CFRelease(k); CFRelease(a);
    }
    CFErrorRef e = NULL; SecKeyRef k = SecKeyCreateRandomKey(NULL, &e);
    printf("gen-nullparams nn=%d err=%ld\n", k ? 1 : 0, errc(e)); if (e) CFRelease(e); if (k) CFRelease(k);
}

/* ---- transform edges ---- */
static void tr_digest_create(void) {
    CFErrorRef e = NULL; SecTransformRef t;
    t = SecDigestTransformCreate(CFSTR("bogus-digest"), 0, &e); printf("digest-bogus nn=%d err=%ld\n", t ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (t) CFRelease(t);
    t = SecDigestTransformCreate(kSecDigestSHA2, 999, &e); printf("digest-len999 nn=%d err=%ld\n", t ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (t) CFRelease(t);
    t = SecDigestTransformCreate(kSecDigestSHA2, (CFIndex)-1, &e); printf("digest-len-neg nn=%d err=%ld\n", t ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (t) CFRelease(t);
    t = SecEncodeTransformCreate(CFSTR("bogus-enc"), &e); printf("encode-bogus nn=%d err=%ld\n", t ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (t) CFRelease(t);
}
static void tr_decode_invalid(void) {
    SecTransformRef t = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
    printf("decode-create nn=%d\n", t ? 1 : 0); if (!t) return;
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, CFSTR("!!!notb64!!!"), NULL);
    CFErrorRef e = NULL; CFTypeRef r = SecTransformExecute(t, &e);
    printf("decode-invalid nn=%d err=%ld kind=%s len=%ld\n", r ? 1 : 0, errc(e), kind(r), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L);
    if (e) CFRelease(e); if (r) CFRelease(r); CFRelease(t);
}
static void tr_getattr(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"hello-transform", 15);
    SecTransformRef t = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    printf("getattr-create nn=%d\n", t ? 1 : 0); if (!t) { CFRelease(d); return; }
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL);
    CFTypeRef ga = SecTransformGetAttribute(t, kSecTransformInputAttributeName);
    printf("getattr-input nn=%d kind=%s\n", ga ? 1 : 0, kind(ga));
    CFTypeRef gb = SecTransformGetAttribute(t, CFSTR("no-such-attr"));
    printf("getattr-unknown nn=%d kind=%s\n", gb ? 1 : 0, kind(gb));
    CFTypeRef gc = SecTransformGetAttribute(t, kSecDigestTypeAttribute);
    printf("getattr-digesttype nn=%d kind=%s\n", gc ? 1 : 0, kind(gc));
    CFRelease(t); CFRelease(d);
}
static void tr_enctransform(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"hello-transform", 15);
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA); CFNumberRef nb = num(1024); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFErrorRef e = NULL; SecKeyRef k = SecKeyCreateRandomKey(a, &e); CFRelease(a);
    SecKeyRef pub = k ? SecKeyCopyPublicKey(k) : NULL;
    printf("encT-gen nn=%d pub=%d\n", k ? 1 : 0, pub ? 1 : 0);
    SecTransformRef et = pub ? SecEncryptTransformCreate(pub, &e) : NULL;
    printf(" encT-create nn=%d err=%ld\n", et ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
    if (et) {
        SecTransformSetAttribute(et, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r = SecTransformExecute(et, &e);
        printf(" encT-exec nn=%d err=%ld kind=%s len=%ld\n", r ? 1 : 0, errc(e), kind(r), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        if (r && k) {
            SecTransformRef dt = SecDecryptTransformCreate(k, &e);
            if (dt) { SecTransformSetAttribute(dt, kSecTransformInputAttributeName, r, NULL); CFTypeRef pt = SecTransformExecute(dt, &e); printf(" decT-exec nn=%d eq=%d err=%ld\n", pt ? 1 : 0, pt && CFEqual(pt, d) ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (pt) CFRelease(pt); CFRelease(dt); }
            else printf(" decT-create nn=0 err=%ld\n", errc(e));
            if (e) { CFRelease(e); e = NULL; }
        }
        if (r) CFRelease(r); CFRelease(et);
    }
    SecTransformRef et2 = SecEncryptTransformCreate(NULL, &e); printf(" encT-nullkey nn=%d err=%ld\n", et2 ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (et2) CFRelease(et2);
    SecKeyRef eck = SecCertificateCopyKey(certs[1]);
    SecTransformRef et3 = eck ? SecEncryptTransformCreate(eck, &e) : NULL;
    printf(" encT-eckey nn=%d err=%ld\n", et3 ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
    if (et3) { SecTransformSetAttribute(et3, kSecTransformInputAttributeName, d, NULL); CFTypeRef r = SecTransformExecute(et3, &e); printf(" encT-ec-exec nn=%d err=%ld\n", r ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } if (r) CFRelease(r); CFRelease(et3); }
    if (eck) CFRelease(eck); if (pub) CFRelease(pub); if (k) CFRelease(k); CFRelease(d);
}
static void tr_digest_types(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"eden", 4);
    struct { const char *tag; CFStringRef t; } cs[] = {{"md2", kSecDigestMD2}, {"md4", kSecDigestMD4}, {"hmacsha1", kSecDigestHMACSHA1}, {"hmacsha2", kSecDigestHMACSHA2}};
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
        CFErrorRef e = NULL; SecTransformRef t = SecDigestTransformCreate(cs[i].t, 0, &e);
        printf("dig[%s] nn=%d err=%ld", cs[i].tag, t ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
        if (t) { SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL); CFTypeRef r = SecTransformExecute(t, &e); printf(" execnn=%d err=%ld len=%ld", r ? 1 : 0, errc(e), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L); if (e) { CFRelease(e); e = NULL; } if (r) CFRelease(r); CFRelease(t); }
        putchar('\n');
    }
    SecTransformRef t = SecDigestTransformCreate(kSecDigestHMACSHA2, 256, NULL);
    if (t) {
        CFDataRef kk = CFDataCreate(NULL, (const uint8_t *)"keykeykeykeykey!", 16);
        printf("hmac256-keyset=%d\n", SecTransformSetAttribute(t, kSecDigestHMACKeyAttribute, kk, NULL) ? 1 : 0); CFRelease(kk);
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL);
        CFErrorRef e = NULL; CFTypeRef r = SecTransformExecute(t, &e);
        printf(" hmac256-exec nn=%d err=%ld len=%ld\n", r ? 1 : 0, errc(e), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L);
        if (e) CFRelease(e); if (r) CFRelease(r); CFRelease(t);
    } else printf("hmac256-create nn=0\n");
    CFRelease(d);
}

/* ---- identity/access/ACL ---- */
static void id_edges(void) {
    SecIdentityRef id = NULL; OSStatus st;
    st = SecIdentityCreateWithCertificate(NULL, certs[0], &id); printf("id-create-default st=%d nn=%d\n", (int)st, id ? 1 : 0); if (id) CFRelease(id); id = NULL;
    st = SecIdentityCreateWithCertificate(NULL, NULL, &id); printf("id-create-nullcert st=%d nn=%d\n", (int)st, id ? 1 : 0); if (id) CFRelease(id); id = NULL;
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B100-id"); unlink(path);
    SecKeychainRef kc = NULL; SecKeychainCreate(path, 4, "pass", false, NULL, &kc);
    if (kc) { st = SecIdentityCreateWithCertificate(kc, certs[0], &id); printf("id-create-customkc st=%d nn=%d\n", (int)st, id ? 1 : 0); if (id) CFRelease(id); id = NULL; SecKeychainDelete(kc); CFRelease(kc); }
    unlink(path);
}
static void access_edges(void) {
    SecAccessRef acc = NULL; OSStatus st;
    st = SecAccessCreate(CFSTR("desc"), NULL, &acc); printf("access-create st=%d nn=%d\n", (int)st, acc ? 1 : 0);
    if (acc) {
        CFArrayRef lst = NULL; st = SecAccessCopyACLList(acc, &lst);
        printf(" access-trusted st=%d cnt=%ld", (int)st, lst ? (long)CFArrayGetCount(lst) : -1L);
        long apps[16]; long napp = 0, descsum = 0, selver = 0;
        if (lst) for (CFIndex i = 0; i < CFArrayGetCount(lst) && napp < 16; i++) {
            SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(lst, i);
            CFArrayRef appsArr = NULL; CFStringRef desc = NULL; CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR sel; sel.version = 0; sel.flags = 0;
            SecACLCopySimpleContents(acl, &appsArr, &desc, &sel);
            apps[napp++] = appsArr ? (long)CFArrayGetCount(appsArr) : -1L;
            descsum += desc ? (long)CFStringGetLength(desc) : -1L; selver += (long)sel.version;
            if (appsArr) CFRelease(appsArr); if (desc) CFRelease(desc);
        }
        for (long i = 1; i < napp; i++) for (long j = i; j > 0 && apps[j - 1] > apps[j]; j--) { long t = apps[j]; apps[j] = apps[j - 1]; apps[j - 1] = t; }
        printf(" apps-sorted=");
        for (long i = 0; i < napp; i++) printf("%s%ld", i ? "," : "", apps[i]);
        printf(" descsum=%ld selversum=%ld\n", descsum, selver);
        if (lst) CFRelease(lst); CFRelease(acc); acc = NULL;
    }
    st = SecAccessCreate(NULL, NULL, &acc); printf("access-nulldesc st=%d nn=%d\n", (int)st, acc ? 1 : 0); if (acc) CFRelease(acc); acc = NULL;
    CFArrayRef e2 = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    st = SecAccessCreate(CFSTR(""), e2, &acc); printf("access-empty st=%d nn=%d\n", (int)st, acc ? 1 : 0); if (acc) CFRelease(acc); acc = NULL; CFRelease(e2);
}
static void acl_edges(void) {
    SecAccessRef a2 = NULL; SecAccessCreate(CFSTR("acltest"), NULL, &a2);
    SecACLRef acl = NULL; SecKeychainPromptSelector sel = 0;
    OSStatus st = SecACLCreateWithSimpleContents(a2, NULL, CFSTR("acl-desc"), sel, &acl);
    printf("acl-simple st=%d nn=%d\n", (int)st, acl ? 1 : 0); if (acl) CFRelease(acl); if (a2) CFRelease(a2);
    acl = NULL; st = SecACLCreateWithSimpleContents(NULL, NULL, CFSTR("d"), sel, &acl);
    printf("acl-nullacc st=%d nn=%d\n", (int)st, acl ? 1 : 0); if (acl) CFRelease(acl);
}

/* ---- PKCS12 ---- */
static void p12_edges(void) {
    CFDataRef junk = CFDataCreate(NULL, (const uint8_t *)"garbage-data", 12), empty = CFDataCreate(NULL, NULL, 0);
    CFArrayRef items = NULL;
    CFMutableDictionaryRef o = md(); CFDictionarySetValue(o, kSecImportExportPassphrase, CFSTR("eden100"));
    printf("p12-junk st=%d nn=%d\n", (int)SecPKCS12Import(junk, o, &items), items ? 1 : 0); if (items) CFRelease(items); items = NULL;
    printf("p12-empty st=%d nn=%d\n", (int)SecPKCS12Import(empty, o, &items), items ? 1 : 0); if (items) CFRelease(items); items = NULL;
    printf("p12-junk-nullopts st=%d nn=%d\n", (int)SecPKCS12Import(junk, NULL, &items), items ? 1 : 0); if (items) CFRelease(items); items = NULL;
    CFRelease(junk); CFRelease(empty); CFRelease(o);
}
static void p12_valid(void) {
    CFDataRef d = CFDataCreate(NULL, b100_p12, b100_p12_len);
    CFMutableDictionaryRef o = md(); CFDictionarySetValue(o, kSecImportExportPassphrase, CFSTR("eden100"));
    CFArrayRef items = NULL; OSStatus st = SecPKCS12Import(d, o, &items);
    printf("p12-valid st=%d nn=%d cnt=%ld\n", (int)st, items ? 1 : 0, items ? (long)CFArrayGetCount(items) : -1L);
    if (items && CFArrayGetCount(items) > 0) {
        CFTypeRef it = CFArrayGetValueAtIndex(items, 0);
        printf(" p12-item0 kind=%s\n", kind(it));
        if (it && CFGetTypeID(it) == CFDictionaryGetTypeID()) {
            print_keys_sorted("p12-item0", (CFDictionaryRef)it);
            CFTypeRef cls = CFDictionaryGetValue((CFDictionaryRef)it, kSecClass);
            printf(" p12-class kind=%s eq-generic=%d valueref=%s label=%s\n", kind(cls), cls && CFEqual(cls, kSecClassGenericPassword) ? 1 : 0,
                kind(CFDictionaryGetValue((CFDictionaryRef)it, kSecValueRef)), kind(CFDictionaryGetValue((CFDictionaryRef)it, kSecAttrLabel)));
        }
    }
    if (items) CFRelease(items);
    CFRelease(o);
    items = NULL; CFMutableDictionaryRef w = md(); CFDictionarySetValue(w, kSecImportExportPassphrase, CFSTR("wrong"));
    printf("p12-wrongpw st=%d nn=%d\n", (int)SecPKCS12Import(d, w, &items), items ? 1 : 0); if (items) CFRelease(items); CFRelease(w);
    items = NULL;
    printf("p12-noopts st=%d nn=%d cnt=%ld\n", (int)SecPKCS12Import(d, NULL, &items), items ? 1 : 0, items ? (long)CFArrayGetCount(items) : -1L); if (items) CFRelease(items);
    CFRelease(d);
}

/* ---- CMS encoder/decoder reuse ---- */
static void cms_enc_edges(void) {
    CMSEncoderRef enc = NULL; OSStatus st = CMSEncoderCreate(&enc);
    printf("cmsenc-create st=%d nn=%d\n", (int)st, enc ? 1 : 0); if (!enc) return;
    printf(" cmsenc-add-cert st=%d\n", (int)CMSEncoderAddSigners(enc, certs[0]));
    printf(" cmsenc-add-str st=%d\n", (int)CMSEncoderAddSigners(enc, CFSTR("nope")));
    printf(" cmsenc-add-null st=%d\n", (int)CMSEncoderAddSigners(enc, NULL));
    printf(" cmsenc-addrecip-cert st=%d\n", (int)CMSEncoderAddRecipients(enc, certs[0]));
    printf(" cmsenc-addrecip-str st=%d\n", (int)CMSEncoderAddRecipients(enc, CFSTR("nope")));
    CFArrayRef signers = NULL; st = CMSEncoderCopySigners(enc, &signers);
    printf(" cmsenc-copysigners st=%d nn=%d cnt=%ld\n", (int)st, signers ? 1 : 0, signers ? (long)CFArrayGetCount(signers) : -1L); if (signers) CFRelease(signers);
    printf(" cmsenc-setalg-bogus st=%d\n", (int)CMSEncoderSetSignerAlgorithm(enc, CFSTR("bogusalg")));
    printf(" cmsenc-setalg-sha256 st=%d\n", (int)CMSEncoderSetSignerAlgorithm(enc, kCMSEncoderDigestAlgorithmSHA256));
    CFRelease(enc);
}
static void cms_dec_reuse(void) {
    CMSDecoderRef dec = NULL; OSStatus st = CMSDecoderCreate(&dec);
    printf("cmsdec-create st=%d nn=%d\n", (int)st, dec ? 1 : 0); if (!dec) return;
    printf("cmsdec-update st=%d\n", (int)CMSDecoderUpdateMessage(dec, b97_cms, b97_cms_len));
    printf("cmsdec-final st=%d\n", (int)CMSDecoderFinalizeMessage(dec));
    CFDataRef content = NULL; st = CMSDecoderCopyContent(dec, &content);
    printf("cmsdec-content st=%d nn=%d len=%ld eqhello=%d\n", (int)st, content ? 1 : 0, content ? (long)CFDataGetLength(content) : -1L,
        content && CFDataGetLength(content) == 5 && memcmp(CFDataGetBytePtr(content), "hello", 5) == 0 ? 1 : 0);
    if (content) CFRelease(content);
    printf("cmsdec-final2 st=%d\n", (int)CMSDecoderFinalizeMessage(dec));
    printf("cmsdec-update-after st=%d\n", (int)CMSDecoderUpdateMessage(dec, (const uint8_t *)"x", 1));
    CFRelease(dec);
}

/* ---- keychain search/open ---- */
static void kc_createdup(void) {
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B100-dup"); unlink(path);
    SecKeychainRef kc = NULL; printf("kc-create1 st=%d nn=%d\n", (int)SecKeychainCreate(path, 4, "pass", false, NULL, &kc), kc ? 1 : 0);
    SecKeychainRef d2 = NULL; printf("kc-create-dup st=%d nn=%d\n", (int)SecKeychainCreate(path, 4, "pass", false, NULL, &d2), d2 ? 1 : 0);
    if (d2) CFRelease(d2); if (kc) { SecKeychainDelete(kc); CFRelease(kc); } unlink(path);
}
static void kc_opennope(void) {
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B100-nope"); unlink(path);
    SecKeychainRef o = NULL; OSStatus st = SecKeychainOpen(path, &o);
    printf("kc-open-nope st=%d nn=%d\n", (int)st, o ? 1 : 0);
    if (o) { SecKeychainStatus ks = 0; OSStatus s2 = SecKeychainGetStatus(o, &ks); printf(" open-nope-status st=%d val=0x%x\n", (int)s2, (unsigned)ks); CFRelease(o); }
    unlink(path);
}
static void kc_search(void) {
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B100-srch"); unlink(path);
    SecKeychainRef kc = NULL; SecKeychainCreate(path, 4, "pass", false, NULL, &kc);
    printf("kcs-create st=%d nn=%d\n", (int)(kc ? 0 : -1), kc ? 1 : 0); if (!kc) return;
    SecKeychainItemRef item = NULL;
    OSStatus st = SecKeychainAddGenericPassword(kc, 4, "svcS", 5, "acctS", 3, "pwS", &item);
    printf("kcs-add st=%d nn=%d\n", (int)st, item ? 1 : 0); if (item) CFRelease(item);
    SecKeychainAttributeList list; SecKeychainAttribute attrs[1];
    attrs[0].tag = kSecServiceItemAttr; attrs[0].length = 4; attrs[0].data = (void *)"svcS"; list.count = 1; list.attr = attrs;
    SecKeychainSearchRef srch = NULL; st = SecKeychainSearchCreateFromAttributes(kc, kSecGenericPasswordItemClass, &list, &srch);
    printf("kcs-search-create st=%d nn=%d\n", (int)st, srch ? 1 : 0);
    if (srch) {
        int n = 0; SecKeychainItemRef f = NULL;
        while ((st = SecKeychainSearchCopyNext(srch, &f)) == 0 && f && n < 5) {
            n++; SecItemClass cls = 0; SecKeychainAttributeList *al = NULL; uint32_t dlen = 0; void *ddata = NULL;
            OSStatus st2 = SecKeychainItemCopyContent(f, &cls, al, &dlen, &ddata);
            printf(" kcs-found[%d] clseq=%d content-st=%d dlen=%u attrcnt=%u\n", n, cls == kSecGenericPasswordItemClass ? 1 : 0, (int)st2, (unsigned)dlen, al ? (unsigned)al->count : 0);
            if (ddata) SecKeychainItemFreeContent(al, ddata); else if (al) SecKeychainItemFreeContent(al, NULL);
            CFRelease(f); f = NULL;
        }
        printf("kcs-search-end st=%d n=%d\n", (int)st, n); CFRelease(srch);
    }
    SecKeychainDelete(kc); CFRelease(kc); unlink(path);
}

/* ---- SecStaticCode paths ---- */
static void static_edges(void) {
    SecStaticCodeRef sc = NULL; OSStatus st;
    st = SecStaticCodeCreateWithPath(NULL, 0, &sc); printf("static-nullurl st=%d nn=%d\n", (int)st, sc ? 1 : 0); if (sc) CFRelease(sc); sc = NULL;
    CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent-xyz-123"), kCFURLPOSIXPathStyle, false);
    st = SecStaticCodeCreateWithPath(u, 0, &sc); printf("static-nope st=%d nn=%d\n", (int)st, sc ? 1 : 0); if (sc) CFRelease(sc); sc = NULL; CFRelease(u);
    u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp"), kCFURLPOSIXPathStyle, false);
    st = SecStaticCodeCreateWithPath(u, 0, &sc); printf("static-dir st=%d nn=%d\n", (int)st, sc ? 1 : 0); if (sc) CFRelease(sc); sc = NULL; CFRelease(u);
    u = CFURLCreateWithFileSystemPath(NULL, CFSTR(""), kCFURLPOSIXPathStyle, false);
    st = SecStaticCodeCreateWithPath(u, 0, &sc); printf("static-empty st=%d nn=%d\n", (int)st, sc ? 1 : 0); if (sc) CFRelease(sc); sc = NULL; if (u) CFRelease(u);
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    run("q-svcnum", q_svcnum); run("q-acctdata", q_acctdata); run("q-svcempty", q_svcempty);
    run("q-limitzero", q_limitzero); run("q-limitneg", q_limitneg); run("q-limittwo", q_limittwo);
    run("q-limit99", q_limit99); run("q-limitstr", q_limitstr); run("q-limitall-noret", q_limitall_noret);
    run("q-limitone-attrs", q_limitone_attrs); run("q-nullresult", q_nullresult); run("q-persist", q_persist);
    run("q-sync", q_sync); run("q-retdata-str", q_retdata_str); run("q-searchempty", q_searchempty); run("q-searchstr", q_searchstr);
    run("add-noclass", add_noclass); run("add-nosvc", add_nosvc); run("add-inetbare", add_inetbare);
    run("add-syncstr", add_syncstr); run("add-accessnum", add_accessnum);
    run("upd-emptyq", upd_emptyq); run("upd-emptyattrs", upd_emptyattrs); run("upd-badlimit", upd_badlimit);
    run("del-emptyq", del_emptyq); run("del-badlimit", del_badlimit);
    run("cert-edges", cert_edges); run("pol-ssl", pol_ssl); run("pol-rev", pol_rev);
    run("pol-withprops", pol_withprops); run("pol-withoid", pol_withoid);
    run("tr-arrstr", tr_arrstr); run("tr-polstr", tr_polstr); run("tr-nullout", tr_nullout);
    run("tr-emptycerts", tr_emptycerts); run("tr-setters", tr_setters);
    run("key-enc", key_enc); run("key-dec-tamper", key_dec_tamper); run("key-sign", key_sign);
    run("key-aesimp", key_aesimp); run("key-fromdata", key_fromdata); run("key-genbad", key_genbad);
    run("tr-digest-create", tr_digest_create); run("tr-decode-invalid", tr_decode_invalid);
    run("tr-getattr", tr_getattr); run("tr-enctransform", tr_enctransform); run("tr-digest-types", tr_digest_types);
    run("id-edges", id_edges); run("access-edges", access_edges); run("acl-edges", acl_edges);
    run("p12-edges", p12_edges); run("p12-valid", p12_valid);
    run("cms-enc-edges", cms_enc_edges); run("cms-dec-reuse", cms_dec_reuse);
    run("kc-createdup", kc_createdup); run("kc-opennope", kc_opennope); run("kc-search", kc_search);
    run("static-edges", static_edges);
    return 0;
}
