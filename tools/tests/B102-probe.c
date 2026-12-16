// SPDX-License-Identifier: MPL-2.0
/* B102 probe: Security breadth 43, new corners beyond B100 (policy
 * CreateWithProperties known-OID matrix and property type edges, trust
 * remaining getters/settings, certificate CopyValues/description edges,
 * SecItem certificate/key/internet/identity classes plus old-API internet
 * password find/add, SecKeyGenerateSymmetric, ECDH exchange result, RSA/EC
 * CreateFromData, generated-key block sizes, digest NULL type and length
 * attributes, transform group connect/find-last/disconnect edges and sign
 * transform execution, authorization external-form/right-get errors).
 * One forked child per case; only coarse CF kinds, lengths, counts and
 * equality booleans are printed.
 * Host golden: tools/tests/B102-probe.host.txt (two identical runs).
 * Dropped (host crashes or the symbol is not exported by the host
 * framework, survey out/B102/survey*.c): SecTrustGetCertificateAtIndex
 * out of range, SecKeyGenerateSymmetric with NULL parameters, ECDH exchange
 * with NULL public key, SecTransformConnectTransforms with NULL source or
 * bogus destination attribute, Authorization bogus reference 0x1234,
 * SecKeyCreateFromData with empty EC data, and SPI declarations
 * SecTrustGetAnchorCertificatesOnly / SecKeychainFindCertificate. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/Authorization.h>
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

extern CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef, SecCertificateRef, CFErrorRef *);
extern CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef, SecCertificateRef, CFErrorRef *);
extern SecTransformRef SecGroupTransformFindLastTransform(SecGroupTransformRef);
extern CFErrorRef SecTransformDisconnectTransforms(SecTransformRef, CFStringRef, SecTransformRef, CFStringRef);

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

/* ---- policy CreateWithProperties matrix ---- */
static void polwp(const char *tag, CFTypeRef oid, CFTypeRef props) {
    SecPolicyRef p = SecPolicyCreateWithProperties(oid, (CFDictionaryRef)props);
    printf("%s nn=%d", tag, p ? 1 : 0);
    if (p) { CFDictionaryRef d = SecPolicyCopyProperties(p); printf(" cnt=%ld", d ? (long)CFDictionaryGetCount(d) : -1L); print_keys_sorted(tag, d); if (d) CFRelease(d); CFRelease(p); }
    else putchar('\n');
}
static void pol_matrix(void) {
    struct { const char *tag; CFStringRef oid; } cs[] = {
        {"x509basic", kSecPolicyAppleX509Basic}, {"ssl", kSecPolicyAppleSSL}, {"smime", kSecPolicyAppleSMIME},
        {"eap", kSecPolicyAppleEAP}, {"codesign", kSecPolicyAppleCodeSigning}, {"timestamp", kSecPolicyAppleTimeStamping},
        {"revocation", kSecPolicyAppleRevocation}, {"ssl-named", kSecPolicyAppleSSLServer},
        {"sslclient-named", kSecPolicyAppleSSLClient}, {"passbook-null", kSecPolicyApplePassbookSigning},
    };
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) polwp(cs[i].tag, cs[i].oid, NULL);
    CFMutableDictionaryRef d = md(); CFNumberRef n31 = num(31); CFDictionarySetValue(d, kSecPolicyRevocationFlags, n31); CFRelease(n31); polwp("rev-flags31", kSecPolicyAppleRevocation, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, kSecPolicyRevocationFlags, CFSTR("31")); polwp("rev-flagsstr", kSecPolicyAppleRevocation, d); CFRelease(d);
    d = md(); CFNumberRef n128 = num(128); CFDictionarySetValue(d, kSecPolicyRevocationFlags, n128); CFRelease(n128); polwp("rev-flags128", kSecPolicyAppleRevocation, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, kSecPolicyName, CFSTR("h.example")); polwp("ssl-name-str", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFTypeRef nm[] = {CFSTR("a.example"), CFSTR("b.example")}; CFArrayRef na = CFArrayCreate(NULL, nm, 2, &kCFTypeArrayCallBacks); CFDictionarySetValue(d, kSecPolicyName, na); CFRelease(na); polwp("ssl-name-arr", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFNumberRef n5 = num(5); CFDictionarySetValue(d, kSecPolicyName, n5); CFRelease(n5); polwp("ssl-name-num", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, kSecPolicyClient, kCFBooleanTrue); polwp("ssl-client-true", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, kSecPolicyClient, CFSTR("yes")); polwp("ssl-client-str", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, CFSTR("BogusKey"), CFSTR("v")); polwp("ssl-boguskey", kSecPolicyAppleSSL, d); CFRelease(d);
    d = md(); CFDictionarySetValue(d, kSecPolicyTeamIdentifier, CFSTR("TEAM123")); polwp("passbook-team", kSecPolicyApplePassbookSigning, d); CFRelease(d);
    d = md(); CFNumberRef n5b = num(5); CFDictionarySetValue(d, kSecPolicyTeamIdentifier, n5b); CFRelease(n5b); polwp("passbook-teamnum", kSecPolicyApplePassbookSigning, d); CFRelease(d);
    CFStringRef oids[] = {CFSTR(""), CFSTR("bogus"), CFSTR("1.2.3"), CFSTR("2.999.3")};
    const char *tags[] = {"oid-empty", "oid-bogus", "oid-short", "oid-big2nd"};
    for (unsigned i = 0; i < 4; i++) polwp(tags[i], oids[i], NULL);
}

/* ---- trust remaining getters ---- */
static SecTrustRef mktrust(void) { SecTrustRef t = NULL; SecTrustCreateWithCertificates(certs[0], NULL, &t); return t; }
static void trust_safe(void) {
    SecTrustRef t = mktrust(); printf("tc nn=%d\n", t ? 1 : 0); if (!t) return;
    printf("setonly-t %d\n", (int)SecTrustSetAnchorCertificatesOnly(t, true));
    printf("setonly-f %d\n", (int)SecTrustSetAnchorCertificatesOnly(t, false));
    Boolean nf = true;
    printf("fetch-before st=%d val=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &nf), nf ? 1 : 0);
    printf("fetch-settrue %d st=%d val=%d\n", (int)SecTrustSetNetworkFetchAllowed(t, true), (int)SecTrustGetNetworkFetchAllowed(t, &nf), nf ? 1 : 0);
    printf("fetch-nullout %d\n", (int)SecTrustGetNetworkFetchAllowed(t, NULL));
    SecKeyRef pk = SecTrustCopyPublicKey(t); printf("trustpubkey nn=%d\n", pk ? 1 : 0);
    if (pk) {
        CFErrorRef e = NULL; CFDataRef ext = SecKeyCopyExternalRepresentation(pk, &e);
        SecKeyRef ck = SecCertificateCopyKey(certs[0]); CFDataRef ext2 = ck ? SecKeyCopyExternalRepresentation(ck, NULL) : NULL;
        printf(" pubkey-extlen=%ld eq=%d err=%ld block=%zu\n", ext ? (long)CFDataGetLength(ext) : -1L, ext && ext2 && CFEqual(ext, ext2) ? 1 : 0, errc(e), (size_t)SecKeyGetBlockSize(pk));
        if (ext) CFRelease(ext); if (ext2) CFRelease(ext2); if (ck) CFRelease(ck); if (e) CFRelease(e); CFRelease(pk);
    }
    CFTypeRef els[] = {certs[1]}; CFArrayRef arr = CFArrayCreate(NULL, els, 1, &kCFTypeArrayCallBacks);
    printf("setanchors %d\n", (int)SecTrustSetAnchorCertificates(t, arr)); CFRelease(arr);
    CFArrayRef got = NULL; OSStatus st = SecTrustCopyCustomAnchorCertificates(t, &got);
    printf("copyanchors st=%d cnt=%ld eq0=%d\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L, got && CFArrayGetCount(got) > 0 && CFEqual(CFArrayGetValueAtIndex(got, 0), certs[1]) ? 1 : 0);
    if (got) CFRelease(got);
    CFDataRef exc = SecTrustCopyExceptions(t); printf("exc-before nn=%d len=%ld\n", exc ? 1 : 0, exc ? (long)CFDataGetLength(exc) : -1L); if (exc) CFRelease(exc);
    CFDataRef ed = CFDataCreate(NULL, NULL, 0); printf("setexc-empty %d\n", SecTrustSetExceptions(t, ed) ? 1 : 0); CFRelease(ed);
    printf("setexc-null %d\n", SecTrustSetExceptions(t, NULL) ? 1 : 0);
    CFDataRef junk = CFDataCreate(NULL, (const uint8_t *)"junk", 4); printf("setexc-junk %d\n", SecTrustSetExceptions(t, junk) ? 1 : 0); CFRelease(junk);
    exc = SecTrustCopyExceptions(t); printf("exc-after nn=%d len=%ld\n", exc ? 1 : 0, exc ? (long)CFDataGetLength(exc) : -1L); if (exc) CFRelease(exc);
    CFRelease(t);
    for (int dom = 0; dom < 4; dom++) { CFArrayRef ts = NULL; OSStatus s = SecTrustSettingsCopyTrustSettings(certs[0], dom, &ts); printf("tset dom%d st=%d nn=%d cnt=%ld\n", dom, (int)s, ts ? 1 : 0, ts ? (long)CFArrayGetCount(ts) : -1L); if (ts) CFRelease(ts); }
    CFArrayRef ca = NULL; OSStatus s = SecTrustSettingsCopyCertificates(kSecTrustSettingsDomainUser, &ca);
    printf("tsetcerts-user st=%d cnt=%ld\n", (int)s, ca ? (long)CFArrayGetCount(ca) : -1L); if (ca) CFRelease(ca);
}

/* ---- certificate values/description edges ---- */
static void cert_edges2(void) {
    CFStringRef oids[] = {CFSTR("1.2.3.4.5"), CFSTR("bogus-not-oid"), CFSTR("2.5.29.19")};
    CFArrayRef oa = CFArrayCreate(NULL, (const void **)oids, 3, &kCFTypeArrayCallBacks);
    CFErrorRef e = NULL; CFDictionaryRef v = SecCertificateCopyValues(certs[0], oa, &e);
    printf("cv-unk nn=%d err=%ld cnt=%ld\n", v ? 1 : 0, errc(e), v ? (long)CFDictionaryGetCount(v) : -1L);
    if (v) { for (int i = 0; i < 3; i++) printf(" cv[%d] kind=%s\n", i, kind(CFDictionaryGetValue(v, oids[i]))); CFRelease(v); }
    if (e) CFRelease(e); CFRelease(oa);
    CFTypeRef els2[] = {(CFTypeRef)num(5)}; CFArrayRef oa2 = CFArrayCreate(NULL, els2, 1, &kCFTypeArrayCallBacks);
    e = NULL; v = SecCertificateCopyValues(certs[0], oa2, &e);
    printf("cv-numkey nn=%d err=%ld cnt=%ld\n", v ? 1 : 0, errc(e), v ? (long)CFDictionaryGetCount(v) : -1L);
    if (v) CFRelease(v); if (e) CFRelease(e); CFRelease(oa2);
    CFStringRef s = SecCertificateCopyLongDescription(NULL, certs[0], NULL);
    printf("longdesc nn=%d len=%ld eqcn=%d\n", s ? 1 : 0, s ? (long)CFStringGetLength(s) : -1L, s && CFEqual(s, CFSTR("leaf.example.com")) ? 1 : 0); if (s) CFRelease(s);
    s = SecCertificateCopyShortDescription(NULL, certs[0], NULL);
    printf("shortdesc nn=%d len=%ld eqcn=%d\n", s ? 1 : 0, s ? (long)CFStringGetLength(s) : -1L, s && CFEqual(s, CFSTR("leaf.example.com")) ? 1 : 0); if (s) CFRelease(s);
    s = SecCertificateCopyLongDescription(NULL, certs[1], NULL);
    printf("longdesc-ec nn=%d len=%ld eqname=%d\n", s ? 1 : 0, s ? (long)CFStringGetLength(s) : -1L, s && CFEqual(s, CFSTR("Eden Test CA")) ? 1 : 0); if (s) CFRelease(s);
}

/* ---- SecItem classes ---- */

static CFArrayRef SEARCH;
static void kcsetup(void) {
    static char kcpath[512]; sec_test_temp_kc_path(kcpath, sizeof kcpath, "B102"); unlink(kcpath);
    SecKeychainCreate(kcpath, 4, "pass", false, NULL, &KC);
    SEARCH = CFArrayCreate(NULL, (const void **)&KC, 1, &kCFTypeArrayCallBacks);
}
static void qr(const char *tag, OSStatus st, CFTypeRef r) {
    long len = (r && CFGetTypeID(r) == CFDataGetTypeID()) ? (long)CFDataGetLength((CFDataRef)r) : -1L;
    printf("%s st=%d kind=%s len=%ld\n", tag, (int)st, kind(r), len);
    if (r && CFGetTypeID(r) == CFDictionaryGetTypeID()) print_keys_sorted(tag, (CFDictionaryRef)r);
    if (r) CFRelease(r);
}
static void item_cert(void) {
    kcsetup();
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassCertificate); CFDictionarySetValue(a, kSecValueRef, certs[0]); CFDictionarySetValue(a, kSecUseKeychain, KC);
    CFTypeRef res = NULL; printf("addcert st=%d nn=%d\n", (int)SecItemAdd(a, &res), res ? 1 : 0); if (res) CFRelease(res); CFRelease(a);
    CFMutableDictionaryRef q = md(); CFDictionarySetValue(q, kSecClass, kSecClassCertificate); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef r = NULL; qr("qcert-attrs", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassCertificate); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    r = NULL; qr("qcert-data", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassCertificate); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue);
    r = NULL; OSStatus st = SecItemCopyMatching(q, &r);
    printf("qcert-ref st=%d kind=%s eqcert=%d\n", (int)st, kind(r), r && CFEqual(r, certs[0]) ? 1 : 0); if (r) CFRelease(r); CFRelease(q);
}
static void item_inet(void) {
    kcsetup();
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassInternetPassword); CFDictionarySetValue(a, kSecAttrServer, CFSTR("example.com")); CFDictionarySetValue(a, kSecAttrAccount, CFSTR("bob"));
    CFNumberRef port = num(8443); CFDictionarySetValue(a, kSecAttrPort, port); CFRelease(port);
    CFDictionarySetValue(a, kSecAttrProtocol, CFSTR("https")); CFDictionarySetValue(a, kSecAttrAuthenticationType, CFSTR("default"));
    CFDataRef pw = CFDataCreate(NULL, (const uint8_t *)"s3cret", 6); CFDictionarySetValue(a, kSecValueData, pw); CFDictionarySetValue(a, kSecUseKeychain, KC);
    printf("addinet st=%d\n", (int)SecItemAdd(a, NULL)); CFRelease(pw); CFRelease(a);
    CFMutableDictionaryRef q = md(); CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecAttrServer, CFSTR("example.com")); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef r = NULL; qr("qinet-attrs", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecAttrServer, CFSTR("example.com"));
    CFNumberRef p2 = num(443); CFDictionarySetValue(q, kSecAttrPort, p2); CFRelease(p2); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    r = NULL; qr("qinet-port443", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecAttrProtocol, CFSTR("http")); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    r = NULL; qr("qinet-protohttp", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecAttrServer, CFSTR("example.com")); CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    r = NULL; qr("qinet-both", SecItemCopyMatching(q, &r), r); CFRelease(q);
}
static void inet_old(void) {
    kcsetup();
    SecKeychainItemRef item = NULL;
    OSStatus st = SecKeychainAddInternetPassword(KC, 11, "example.com", 0, NULL, 3, "bob", 0, NULL, 8443, kSecProtocolTypeHTTPS, kSecAuthenticationTypeDefault, 6, "s3cret", &item);
    printf("addinet-old st=%d nn=%d\n", (int)st, item ? 1 : 0); if (item) CFRelease(item);
    UInt32 plen = 0; void *pd = NULL; item = NULL;
    st = SecKeychainFindInternetPassword(KC, 11, "example.com", 0, NULL, 3, "bob", 0, NULL, 8443, kSecProtocolTypeHTTPS, kSecAuthenticationTypeDefault, &plen, &pd, &item);
    printf("findinet-full st=%d plen=%u eq=%d itemnn=%d\n", (int)st, (unsigned)plen, pd && plen == 6 && memcmp(pd, "s3cret", 6) == 0 ? 1 : 0, item ? 1 : 0);
    if (pd) SecKeychainItemFreeContent(NULL, pd); if (item) CFRelease(item);
    plen = 0; pd = NULL; item = NULL;
    st = SecKeychainFindInternetPassword(KC, 11, "example.com", 0, NULL, 0, NULL, 0, NULL, 0, 0, 0, &plen, &pd, &item);
    printf("findinet-srvonly st=%d plen=%u eq=%d\n", (int)st, (unsigned)plen, pd && plen == 6 && memcmp(pd, "s3cret", 6) == 0 ? 1 : 0);
    if (pd) SecKeychainItemFreeContent(NULL, pd); if (item) CFRelease(item);
    plen = 0; pd = NULL; item = NULL;
    st = SecKeychainFindInternetPassword(KC, 11, "example.com", 0, NULL, 3, "bob", 0, NULL, 443, kSecProtocolTypeHTTPS, kSecAuthenticationTypeDefault, &plen, &pd, &item);
    printf("findinet-wrongport st=%d nn=%d\n", (int)st, item ? 1 : 0);
    if (pd) SecKeychainItemFreeContent(NULL, pd); if (item) CFRelease(item);
}
static void item_key(void) {
    kcsetup();
    CFMutableDictionaryRef ga = md(); CFDictionarySetValue(ga, kSecAttrKeyType, kSecAttrKeyTypeRSA); CFNumberRef nb = num(1024); CFDictionarySetValue(ga, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFErrorRef e = NULL; SecKeyRef k = SecKeyCreateRandomKey(ga, &e); printf("genkey nn=%d err=%ld\n", k ? 1 : 0, errc(e)); if (e) CFRelease(e); CFRelease(ga); if (!k) return;
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecClass, kSecClassKey); CFDictionarySetValue(a, kSecValueRef, k);
    CFDataRef lbl = CFDataCreate(NULL, (const uint8_t *)"mylabel", 7); CFDictionarySetValue(a, kSecAttrApplicationLabel, lbl); CFRelease(lbl); CFDictionarySetValue(a, kSecUseKeychain, KC);
    CFTypeRef res = NULL; printf("addkey st=%d nn=%d\n", (int)SecItemAdd(a, &res), res ? 1 : 0); if (res) CFRelease(res); CFRelease(a);
    CFMutableDictionaryRef q = md(); CFDictionarySetValue(q, kSecClass, kSecClassKey); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef r = NULL; qr("qkey-attrs", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassKey); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH);
    CFDataRef lbl2 = CFDataCreate(NULL, (const uint8_t *)"mylabel", 7); CFDictionarySetValue(q, kSecAttrApplicationLabel, lbl2); CFRelease(lbl2);
    CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue); r = NULL; qr("qkey-label-ref", SecItemCopyMatching(q, &r), r); CFRelease(q);
    CFRelease(k);
}
static void item_identity(void) {
    kcsetup();
    CFMutableDictionaryRef q = md(); CFDictionarySetValue(q, kSecClass, kSecClassIdentity); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef r = NULL; qr("qident-empty", SecItemCopyMatching(q, &r), r); CFRelease(q);
    q = md(); CFDictionarySetValue(q, kSecClass, kSecClassIdentity); CFDictionarySetValue(q, kSecMatchSearchList, SEARCH); CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue);
    r = NULL; qr("qident-ref", SecItemCopyMatching(q, &r), r); CFRelease(q);
}

/* ---- key generation/exchange/fromdata ---- */
static void gensym(void) {
    struct { const char *tag; CFStringRef type; int bits; } cs[] = {
        {"aes128", kSecAttrKeyTypeAES, 128}, {"aes256", kSecAttrKeyTypeAES, 256},
        {"aes100", kSecAttrKeyTypeAES, 100}, {"des", kSecAttrKeyTypeDES, 56}, {"bogus", CFSTR("bogus"), 128},
    };
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
        CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, cs[i].type); CFNumberRef nb = num(cs[i].bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
        CFErrorRef e = NULL; SecKeyRef k = SecKeyGenerateSymmetric(a, &e); SecKeyRef pk = k ? SecKeyCopyPublicKey(k) : NULL;
        printf("gensym[%s] nn=%d err=%ld block=%zu pubnn=%d\n", cs[i].tag, k ? 1 : 0, errc(e), k ? (size_t)SecKeyGetBlockSize(k) : 0, pk ? 1 : 0);
        if (pk) CFRelease(pk); if (e) CFRelease(e);
        if (k) { CFErrorRef e2 = NULL; CFDataRef ext = SecKeyCopyExternalRepresentation(k, &e2); printf(" gensym[%s] extlen=%ld err=%ld\n", cs[i].tag, ext ? (long)CFDataGetLength(ext) : -1L, errc(e2)); if (ext) CFRelease(ext); if (e2) CFRelease(e2); CFRelease(k); }
        CFRelease(a);
    }
}
static SecKeyRef gen_ec256(void) {
    CFMutableDictionaryRef ga = md(); CFDictionarySetValue(ga, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom); CFNumberRef nb = num(256); CFDictionarySetValue(ga, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    SecKeyRef k = SecKeyCreateRandomKey(ga, NULL); CFRelease(ga); return k;
}
static void ecdh(void) {
    SecKeyRef priv = gen_ec256(); SecKeyRef pub = priv ? SecKeyCopyPublicKey(priv) : NULL;
    printf("ecdh-gen nn=%d pub=%d\n", priv ? 1 : 0, pub ? 1 : 0);
    if (priv && pub) {
        CFErrorRef e = NULL; CFDataRef s = SecKeyCopyKeyExchangeResult(priv, kSecKeyAlgorithmECDHKeyExchangeStandard, pub, NULL, &e);
        printf("ecdh-self nn=%d err=%ld len=%ld\n", s ? 1 : 0, errc(e), s ? (long)CFDataGetLength(s) : -1L); if (e) CFRelease(e); if (s) CFRelease(s);
        e = NULL; s = SecKeyCopyKeyExchangeResult(priv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, pub, NULL, &e);
        printf("ecdh-wrongalg nn=%d err=%ld len=%ld\n", s ? 1 : 0, errc(e), s ? (long)CFDataGetLength(s) : -1L); if (e) CFRelease(e); if (s) CFRelease(s);
        e = NULL; s = SecKeyCopyKeyExchangeResult(pub, kSecKeyAlgorithmECDHKeyExchangeStandard, pub, NULL, &e);
        printf("ecdh-pubpriv nn=%d err=%ld len=%ld\n", s ? 1 : 0, errc(e), s ? (long)CFDataGetLength(s) : -1L); if (e) CFRelease(e); if (s) CFRelease(s);
    }
    if (pub) CFRelease(pub); if (priv) CFRelease(priv);
}
static void fromec(const char *tag, CFIndex cutlen) {
    SecKeyRef eck = SecCertificateCopyKey(certs[1]); CFDataRef ext = eck ? SecKeyCopyExternalRepresentation(eck, NULL) : NULL;
    if (!ext) { printf("%s noext\n", tag); if (eck) CFRelease(eck); return; }
    CFMutableDataRef m = CFDataCreateMutableCopy(NULL, 0, ext); if (cutlen >= 0) CFDataSetLength(m, cutlen);
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom); CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    CFErrorRef e = NULL; SecKeyRef kk = SecKeyCreateFromData(a, m, &e);
    printf("%s nn=%d err=%ld block=%zu\n", tag, kk ? 1 : 0, errc(e), kk ? (size_t)SecKeyGetBlockSize(kk) : 0);
    if (e) CFRelease(e); if (kk) CFRelease(kk); CFRelease(a); CFRelease(m); CFRelease(ext); if (eck) CFRelease(eck);
}
static void fromec1(void) { fromec("fromec1", 1); }
static void fromec32(void) { fromec("fromec32", 32); }
static void fromec64(void) { fromec("fromec64", 64); }
static void fromecfull(void) { fromec("fromecfull", -1); }
static void fromrsa(void) {
    SecKeyRef rk = SecCertificateCopyKey(certs[0]); CFDataRef rext = rk ? SecKeyCopyExternalRepresentation(rk, NULL) : NULL;
    if (rext) {
        CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA); CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        CFErrorRef e = NULL; SecKeyRef kk = SecKeyCreateFromData(a, rext, &e);
        printf("fromrsa-pub nn=%d err=%ld block=%zu\n", kk ? 1 : 0, errc(e), kk ? (size_t)SecKeyGetBlockSize(kk) : 0);
        if (kk) { CFDataRef ext2 = SecKeyCopyExternalRepresentation(kk, NULL); printf(" fromrsa-extlen=%ld eq=%d\n", ext2 ? (long)CFDataGetLength(ext2) : -1L, ext2 && CFEqual(ext2, rext) ? 1 : 0); if (ext2) CFRelease(ext2); }
        if (e) CFRelease(e); if (kk) CFRelease(kk); CFRelease(a); CFRelease(rext);
    } else printf("fromrsa-pub noext\n");
    if (rk) CFRelease(rk);
}
static void genblock(void) {
    struct { const char *tag; CFStringRef type; int bits; } gs[] = {
        {"ec384", kSecAttrKeyTypeECSECPrimeRandom, 384}, {"ec521", kSecAttrKeyTypeECSECPrimeRandom, 521}, {"rsa2048", kSecAttrKeyTypeRSA, 2048},
    };
    for (unsigned i = 0; i < 3; i++) {
        CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, gs[i].type); CFNumberRef b = num(gs[i].bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, b); CFRelease(b);
        CFErrorRef e = NULL; SecKeyRef kk = SecKeyCreateRandomKey(a, &e);
        printf("genblock[%s] nn=%d err=%ld block=%zu\n", gs[i].tag, kk ? 1 : 0, errc(e), kk ? (size_t)SecKeyGetBlockSize(kk) : 0);
        if (e) CFRelease(e); if (kk) CFRelease(kk); CFRelease(a);
    }
}

/* ---- transform edges ---- */
static void dig_null(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"eden", 4);
    CFErrorRef e = NULL; SecTransformRef t = SecDigestTransformCreate(NULL, 0, &e);
    printf("dig-nulltype nn=%d err=%ld\n", t ? 1 : 0, errc(e)); if (e) CFRelease(e);
    if (t) {
        CFTypeRef ga = SecTransformGetAttribute(t, kSecDigestTypeAttribute); printf(" dig-typeattr-pre kind=%s\n", kind(ga)); if (ga) CFRelease(ga);
        ga = SecTransformGetAttribute(t, kSecDigestLengthAttribute); printf(" dig-lenattr-pre kind=%s", kind(ga));
        if (ga && CFGetTypeID(ga) == CFNumberGetTypeID()) { long v = 0; CFNumberGetValue((CFNumberRef)ga, kCFNumberLongType, &v); printf(" val=%ld", v); }
        putchar('\n'); if (ga) CFRelease(ga);
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL);
        e = NULL; CFTypeRef r = SecTransformExecute(t, &e);
        printf(" dig-null-exec nn=%d err=%ld len=%ld\n", r ? 1 : 0, errc(e), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L);
        if (e) CFRelease(e); if (r) CFRelease(r); CFRelease(t);
    }
    t = SecDigestTransformCreate(kSecDigestSHA2, 512, NULL);
    if (t) {
        CFTypeRef ga = SecTransformGetAttribute(t, kSecDigestLengthAttribute); printf(" sha512-lenattr kind=%s", kind(ga));
        if (ga && CFGetTypeID(ga) == CFNumberGetTypeID()) { long v = 0; CFNumberGetValue((CFNumberRef)ga, kCFNumberLongType, &v); printf(" val=%ld", v); }
        putchar('\n'); if (ga) CFRelease(ga); CFRelease(t);
    }
    CFRelease(d);
}
static void tr_bogus_src(void) {
    SecTransformRef sha = SecDigestTransformCreate(kSecDigestSHA1, 0, NULL);
    SecTransformRef b64 = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    SecGroupTransformRef g = SecTransformCreateGroupTransform();
    CFErrorRef e = NULL; SecTransformRef conn = SecTransformConnectTransforms(sha, CFSTR("bogus-attr"), b64, kSecTransformInputAttributeName, g, &e);
    printf("conn-bogus-src nn=%d err=%ld\n", conn ? 1 : 0, errc(e)); if (e) CFRelease(e);
    SecTransformRef last = g ? SecGroupTransformFindLastTransform(g) : NULL;
    printf("findlast-after-bogus nn=%d eqb64=%d eqsha=%d\n", last ? 1 : 0, last && b64 && CFEqual(last, b64) ? 1 : 0, last && sha && CFEqual(last, sha) ? 1 : 0);
    if (g) CFRelease(g); if (b64) CFRelease(b64); if (sha) CFRelease(sha);
}
static void tr_findlast(void) {
    SecGroupTransformRef g = SecTransformCreateGroupTransform();
    SecTransformRef last = g ? SecGroupTransformFindLastTransform(g) : NULL;
    printf("findlast-empty nn=%d\n", last ? 1 : 0);
    SecTransformRef sha = SecDigestTransformCreate(kSecDigestSHA1, 0, NULL);
    SecTransformRef b64 = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    if (g && sha && b64) {
        SecTransformConnectTransforms(sha, kSecTransformOutputAttributeName, b64, kSecTransformInputAttributeName, g, NULL);
        last = SecGroupTransformFindLastTransform(g);
        printf("findlast-conn nn=%d eqb64=%d\n", last ? 1 : 0, last && CFEqual(last, b64) ? 1 : 0);
    }
    if (g) CFRelease(g); if (b64) CFRelease(b64); if (sha) CFRelease(sha);
}
static void tr_disconn(void) {
    SecTransformRef sha = SecDigestTransformCreate(kSecDigestSHA1, 0, NULL);
    SecTransformRef b64 = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    SecTransformRef other = SecDigestTransformCreate(kSecDigestMD5, 0, NULL);
    SecGroupTransformRef g = SecTransformCreateGroupTransform();
    SecTransformConnectTransforms(sha, kSecTransformOutputAttributeName, b64, kSecTransformInputAttributeName, g, NULL);
    CFErrorRef de = SecTransformDisconnectTransforms(sha, kSecTransformOutputAttributeName, b64, kSecTransformInputAttributeName);
    printf("disconn-conn nn=%d code=%ld\n", de ? 1 : 0, de ? (long)CFErrorGetCode(de) : 0L); if (de) CFRelease(de);
    de = SecTransformDisconnectTransforms(other, kSecTransformOutputAttributeName, b64, kSecTransformInputAttributeName);
    printf("disconn-unconn nn=%d code=%ld\n", de ? 1 : 0, de ? (long)CFErrorGetCode(de) : 0L); if (de) CFRelease(de);
    if (g) CFRelease(g); if (other) CFRelease(other); if (b64) CFRelease(b64); if (sha) CFRelease(sha);
}
static void signT(void) {
    SecKeyRef eck = SecCertificateCopyKey(certs[1]);
    CFErrorRef e = NULL; SecTransformRef stt = eck ? SecSignTransformCreate(eck, &e) : NULL;
    printf("signT-create nn=%d err=%ld\n", stt ? 1 : 0, errc(e)); if (e) CFRelease(e);
    if (stt) {
        CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"eden", 4);
        SecTransformSetAttribute(stt, kSecTransformInputAttributeName, d, NULL); CFRelease(d);
        e = NULL; CFTypeRef r = SecTransformExecute(stt, &e);
        printf("signT-exec nn=%d err=%ld len=%ld kind=%s\n", r ? 1 : 0, errc(e), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L, kind(r));
        if (e) CFRelease(e); if (r) CFRelease(r); CFRelease(stt);
    }
    if (eck) CFRelease(eck);
}

/* ---- authorization errors ---- */
static void az_makeext_null(void) {
    AuthorizationExternalForm ext; memset(&ext, 0, sizeof(ext));
    printf("az-makeext-nullref st=%d\n", (int)AuthorizationMakeExternalForm(NULL, &ext));
}
static void az_makeext_bothnull(void) {
    printf("az-makeext-bothnull st=%d\n", (int)AuthorizationMakeExternalForm(NULL, NULL));
}
static void az_fromext_zero(void) {
    AuthorizationExternalForm ext; memset(&ext, 0, sizeof(ext)); AuthorizationRef out = NULL;
    OSStatus st = AuthorizationCreateFromExternalForm(&ext, &out);
    printf("az-fromext-zero st=%d nn=%d\n", (int)st, out ? 1 : 0); if (out) CFRelease(out);
}
static void az_fromext_null(void) {
    AuthorizationRef out = NULL; OSStatus st = AuthorizationCreateFromExternalForm(NULL, &out);
    printf("az-fromext-null st=%d nn=%d\n", (int)st, out ? 1 : 0); if (out) CFRelease(out);
}
static void az_copyrights_null(void) {
    AuthorizationRights *out = NULL; OSStatus st = AuthorizationCopyRights(NULL, NULL, NULL, kAuthorizationFlagDefaults, &out);
    printf("az-copyrights-nullref st=%d nn=%d\n", (int)st, out ? 1 : 0); if (out) AuthorizationFreeItemSet(out);
}
static void az_rightget(void) {
    printf("az-rightget-bogus-nullout st=%d\n", (int)AuthorizationRightGet("bogus.right.xyz", NULL));
    CFDictionaryRef d = NULL; OSStatus st = AuthorizationRightGet("bogus.right.xyz", &d);
    printf("az-rightget-bogus st=%d nn=%d\n", (int)st, d ? 1 : 0); if (d) CFRelease(d);
    d = NULL; st = AuthorizationRightGet(NULL, &d);
    printf("az-rightget-nullname st=%d nn=%d\n", (int)st, d ? 1 : 0); if (d) CFRelease(d);
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    run("pol-matrix", pol_matrix);
    run("trust-safe", trust_safe);
    run("cert-edges2", cert_edges2);
    run("item-cert", item_cert); run("item-inet", item_inet); run("inet-old", inet_old);
    run("item-key", item_key); run("item-identity", item_identity);
    run("gensym", gensym); run("ecdh", ecdh);
    run("fromec1", fromec1); run("fromec32", fromec32); run("fromec64", fromec64); run("fromecfull", fromecfull);
    run("fromrsa", fromrsa); run("genblock", genblock);
    run("dig-null", dig_null); run("tr-bogus-src", tr_bogus_src); run("tr-findlast", tr_findlast);
    run("tr-disconn", tr_disconn); run("signT", signT);
    /* Authz cases run unfoked: AuthorizationRightGet/CreateFromExternalForm
     * reach securityd over mach, and a forked child inherits broken ports
     * (host gives -60008 there, -60005 unfoked; out/B102/az3.c, az4.c). */
    az_makeext_null(); az_makeext_bothnull();
    az_fromext_zero(); az_fromext_null();
    az_copyrights_null(); az_rightget();
    return 0;
}
