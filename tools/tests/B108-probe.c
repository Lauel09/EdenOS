// SPDX-License-Identifier: MPL-2.0
/* B108 probe: Security breadth 46, new corners beyond B102/B104/B106.
 * Groups: certificate identity/equality/CreateWithData edges and summaries of
 * the extra test certs, trust setter roundtrips (network fetch, anchor-only,
 * pinning, keychains, certificate chain), policy OID string and
 * CreateWithProperties corners, generated-key attribute surface and algorithm
 * support matrix, ECDH standard/cofactor exchange, transform attribute get and
 * base32 decode plus digest/invalid-parameter errors, SecItem parameter errors.
 * One forked child per case; only coarse CF kinds, lengths, counts, hex and
 * equality booleans are printed.
 * Host golden: tools/tests/B108-probe.host.txt (two identical runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/SecKey.h>
#include <Security/SecPolicy.h>
#include <Security/SecTrust.h>
#include <Security/SecTransform.h>
#include <Security/SecDigestTransform.h>
#include <Security/SecEncodeTransform.h>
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

extern OSStatus SecTrustSetPinningPolicyName(SecTrustRef, CFStringRef);
extern OSStatus SecTrustSetPinningException(SecTrustRef);
extern CFStringRef SecPolicyGetStringForOID(CSSM_OID *);
extern void SecPolicySetOptionsValue(SecPolicyRef, CFStringRef, CFTypeRef);
extern SecTransformRef SecGroupTransformFindLastTransform(SecGroupTransformRef);

static SecCertificateRef certs[8];
static SecCertificateRef make(const uint8_t *der, size_t len) { CFDataRef d = CFDataCreate(NULL, der, len); SecCertificateRef c = SecCertificateCreateWithData(NULL, d); CFRelease(d); return c; }
static CFMutableDictionaryRef md(void) { return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static CFNumberRef num(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }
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
    if (t == CFDateGetTypeID()) return "date";
    return "other";
}
static void run(const char *n, void (*fn)(void)) {
    fflush(stdout); pid_t p = fork();
    if (p == 0) { sec_test_disable_ui(); int dn = open("/dev/null", 1); if (dn >= 0) dup2(dn, 2); fn(); fflush(stdout); _exit(0); }
    int st = 0, t = 0; pid_t w;
    while ((w = waitpid(p, &st, WNOHANG)) == 0 && t < 120) { usleep(100000); t++; }
    if (w == 0) { kill(p, SIGKILL); waitpid(p, &st, 0); printf("%s: child timeout\n", n); return; }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
        printf("%s: child %s %d\n", n, WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
}
static void hexdata(const char *tag, CFDataRef d) {
    printf("%s nn=%d len=%ld", tag, d ? 1 : 0, d ? (long)CFDataGetLength(d) : -1L);
    if (d) {
        const uint8_t *p = CFDataGetBytePtr(d); CFIndex n = CFDataGetLength(d);
        printf(" hex=");
        for (CFIndex i = 0; i < n && i < 16; i++) printf("%02x", p[i]);
    }
    putchar('\n');
}
static void strout(const char *tag, CFStringRef s) {
    printf("%s nn=%d", tag, s ? 1 : 0);
    if (s) { char b[200]; b[0] = 0; CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
    putchar('\n');
}
static void dateout(const char *tag, CFDateRef d) {
    printf("%s nn=%d", tag, d ? 1 : 0);
    if (d) printf(" t=%.0f", (double)CFDateGetAbsoluteTime(d));
    putchar('\n');
}
static void print_keys_sorted(const char *tag, CFDictionaryRef d) {
    if (!d) { printf("%s keys=NULL\n", tag); return; }
    CFIndex n = CFDictionaryGetCount(d);
    const void *ks[64]; if (n > 64) n = 64;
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

/* ---- certificate identity, equality, CreateWithData edges ---- */
static void cert_id(void) {
    printf("ci-tid %d\n", (int)(CFGetTypeID(certs[0]) == SecCertificateGetTypeID()));
    CFStringRef cn = NULL; OSStatus st = SecCertificateCopyCommonName(certs[0], &cn);
    printf("ci-cn st=%d nn=%d", (int)st, cn ? 1 : 0);
    if (cn) { char b[120]; b[0] = 0; CFStringGetCString(cn, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
    putchar('\n');
    if (cn) CFRelease(cn);
    SecCertificateRef same = make(cert_leaf_rsa, cert_leaf_rsa_len);
    printf("ci-eq same=%d diff=%d hash-same=%d\n", same && CFEqual(certs[0], same) ? 1 : 0,
           CFEqual(certs[0], certs[1]) ? 1 : 0, same && CFHash(certs[0]) == CFHash(same) ? 1 : 0);
    if (same) CFRelease(same);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0);
    CFDataRef junk = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)"junk", 4, kCFAllocatorNull);
    printf("ci-create empty=%d garbage=%d null=%d\n",
           SecCertificateCreateWithData(NULL, empty) ? 1 : 0,
           SecCertificateCreateWithData(NULL, junk) ? 1 : 0,
           SecCertificateCreateWithData(NULL, NULL) ? 1 : 0);
    CFRelease(empty); CFRelease(junk);
    for (int i = 3; i < 8; i++) {
        char tag[32]; snprintf(tag, sizeof tag, "ci-sum%d", i);
        strout(tag, SecCertificateCopySubjectSummary(certs[i]));
        char tag2[32]; snprintf(tag2, sizeof tag2, "ci-date%d", i);
        dateout(tag2, SecCertificateCopyNotValidBeforeDate(certs[i]));
        dateout(tag2, SecCertificateCopyNotValidAfterDate(certs[i]));
    }
    SecKeyRef ck = SecCertificateCopyKey(certs[1]);
    printf("ci-key-ca nn=%d\n", ck ? 1 : 0);
    if (ck) { CFDictionaryRef at = SecKeyCopyAttributes(ck); printf("ci-key-ca attrs=%ld\n", at ? (long)CFDictionaryGetCount(at) : -1L); if (at) CFRelease(at); CFRelease(ck); }
    CFDataRef cd = SecCertificateCopyData(certs[2]); hexdata("ci-data-san", cd); if (cd) CFRelease(cd);
}

/* ---- trust setter roundtrips ---- */
static SecTrustRef mktrust(CFTypeRef cs) { SecTrustRef t = NULL; OSStatus st = SecTrustCreateWithCertificates(cs, NULL, &t); printf("ts-create st=%d nn=%d\n", (int)st, t ? 1 : 0); return t; }
static CFArrayRef arr1(CFTypeRef a) { return CFArrayCreate(NULL, &a, 1, &kCFTypeArrayCallBacks); }
static void trust_set(void) {
    CFArrayRef in = arr1(certs[0]); SecTrustRef t = mktrust(in); CFRelease(in); if (!t) return;
    Boolean b = 9;
    printf("ts-get-nf st=%d b=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &b), b ? 1 : 0);
    printf("ts-set-nf0 %d\n", (int)SecTrustSetNetworkFetchAllowed(t, false));
    printf("ts-get-nf0 st=%d b=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &b), b ? 1 : 0);
    printf("ts-set-nf1 %d\n", (int)SecTrustSetNetworkFetchAllowed(t, true));
    printf("ts-get-nf1 st=%d b=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &b), b ? 1 : 0);
    printf("ts-only1 %d\n", (int)SecTrustSetAnchorCertificatesOnly(t, true));
    printf("ts-only0 %d\n", (int)SecTrustSetAnchorCertificatesOnly(t, false));
    printf("ts-pinname %d\n", (int)SecTrustSetPinningPolicyName(t, CFSTR("B108pin")));
    printf("ts-pinexc %d\n", (int)SecTrustSetPinningException(t));
    printf("ts-keychains-null %d\n", (int)SecTrustSetKeychains(t, NULL));
    SecKeyRef k = SecTrustCopyKey(t);
    printf("ts-copy-key nn=%d block=%zu\n", k ? 1 : 0, k ? SecKeyGetBlockSize(k) : (size_t)0);
    if (k) CFRelease(k);
    CFArrayRef ch = SecTrustCopyCertificateChain(t);
    printf("ts-chain nn=%d cnt=%ld\n", ch ? 1 : 0, ch ? (long)CFArrayGetCount(ch) : -1L);
    if (ch) CFRelease(ch);
    CFRelease(t);
    CFTypeRef two[2] = {certs[0], certs[1]};
    CFArrayRef ca = CFArrayCreate(NULL, two, 2, &kCFTypeArrayCallBacks);
    t = mktrust(ca); CFRelease(ca);
    if (t) {
        CFArrayRef ch2 = SecTrustCopyCertificateChain(t);
        printf("ts-chain2 nn=%d cnt=%ld count=%ld\n", ch2 ? 1 : 0, ch2 ? (long)CFArrayGetCount(ch2) : -1L, (long)SecTrustGetCertificateCount(t));
        if (ch2) CFRelease(ch2);
        CFRelease(t);
    }
}

/* ---- policy OID string and CreateWithProperties corners ---- */
static void pol_oid(void) {
    SecPolicyRef p = SecPolicyCreateBasicX509();
    printf("po-tid %d\n", (int)(CFGetTypeID(p) == SecPolicyGetTypeID()));
    CSSM_OID oid; memset(&oid, 0, sizeof oid);
    OSStatus st = SecPolicyGetOID(p, &oid);
    printf("po-getoid st=%d len=%u\n", (int)st, (unsigned)oid.Length);
    CFStringRef s = SecPolicyGetStringForOID(&oid);
    strout("po-oidstr", s);
    if (s) CFRelease(s);
    CFRelease(p);
    CFMutableDictionaryRef d = md();
    CFDictionarySetValue(d, kSecPolicyName, CFSTR("host.example"));
    p = SecPolicyCreateWithProperties(kSecPolicyAppleSSL, d);
    printf("po-props-ssl nn=%d\n", p ? 1 : 0);
    if (p) {
        CFDictionaryRef pd = SecPolicyCopyProperties(p);
        printf("po-props cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L);
        print_keys_sorted("po-prop", pd);
        if (pd) CFRelease(pd);
        SecPolicySetOptionsValue(p, CFSTR("B108Opt"), CFSTR("v"));
        pd = SecPolicyCopyProperties(p);
        printf("po-opt-set cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L);
        if (pd) { print_keys_sorted("po-opt", pd); CFRelease(pd); }
        SecPolicySetOptionsValue(p, CFSTR("B108Opt"), NULL);
        pd = SecPolicyCopyProperties(p);
        printf("po-opt-null cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L);
        if (pd) CFRelease(pd);
        CFRelease(p);
    }
    CFRelease(d);
    p = SecPolicyCreateSSL(false, NULL);
    printf("po-ssl-noname nn=%d\n", p ? 1 : 0);
    if (p) { CFDictionaryRef pd = SecPolicyCopyProperties(p); printf("po-ssl-noname cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L); if (pd) CFRelease(pd); CFRelease(p); }
    p = SecPolicyCreateRevocation(0);
    printf("po-rev0 nn=%d\n", p ? 1 : 0);
    if (p) CFRelease(p);
    p = SecPolicyCreateRevocation(0x7);
    printf("po-rev7 nn=%d\n", p ? 1 : 0);
    if (p) { CFDictionaryRef pd = SecPolicyCopyProperties(p); printf("po-rev7 cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L); if (pd) CFRelease(pd); CFRelease(p); }
}

/* ---- generated key attributes and algorithm support ---- */
static SecKeyRef gen_key(CFStringRef type, int bits) {
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, type);
    CFNumberRef nb = num(bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFDictionarySetValue(a, kSecUseDataProtectionKeychain, kCFBooleanTrue);
    SecKeyRef k = SecKeyCreateRandomKey(a, NULL); CFRelease(a); return k;
}
static void bool_attr(CFDictionaryRef at, CFStringRef key, const char *tag) {
    CFTypeRef v = CFDictionaryGetValue(at, key);
    printf("ka-%s %d\n", tag, v == kCFBooleanTrue ? 1 : v == kCFBooleanFalse ? 0 : 9);
}
static void key_attrs(void) {
    SecKeyRef k = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    printf("ka-gen nn=%d tid=%d\n", k ? 1 : 0, k && CFGetTypeID(k) == SecKeyGetTypeID() ? 1 : 0);
    if (!k) return;
    CFDictionaryRef at = SecKeyCopyAttributes(k);
    printf("ka-attrs nn=%d cnt=%ld\n", at ? 1 : 0, at ? (long)CFDictionaryGetCount(at) : -1L);
    if (at) {
        print_keys_sorted("ka", at);
        bool_attr(at, kSecAttrCanDerive, "derive");
        bool_attr(at, kSecAttrCanWrap, "wrap");
        bool_attr(at, kSecAttrCanUnwrap, "unwrap");
        bool_attr(at, kSecAttrCanSign, "sign");
        bool_attr(at, kSecAttrCanVerify, "verify");
        bool_attr(at, kSecAttrCanEncrypt, "encrypt");
        bool_attr(at, kSecAttrCanDecrypt, "decrypt");
        CFTypeRef v = CFDictionaryGetValue(at, kSecAttrKeyClass);
        printf("ka-class %d\n", v && CFEqual(v, kSecAttrKeyClassPrivate) ? 1 : v && CFEqual(v, kSecAttrKeyClassPublic) ? 2 : 9);
        CFRelease(at);
    }
    printf("ka-alg ecdh=%d cof=%d x963=%d x963cof=%d ecdsa=%d rsa=%d\n",
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeCofactor) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA256) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256) ? 1 : 0);
    CFRelease(k);
}

/* ---- ECDH standard and cofactor exchange ---- */
static void kdf_side(const char *tag, SecKeyRef priv, SecKeyRef peer, CFStringRef alg) {
    CFErrorRef e = NULL;
    CFDataRef d = SecKeyCopyKeyExchangeResult(priv, alg, peer, NULL, &e);
    printf("kd-%s nn=%d err=%ld len=%ld\n", tag, d ? 1 : 0, errc(e), d ? (long)CFDataGetLength(d) : -1L);
    if (e) CFRelease(e);
    if (d) CFRelease(d);
}
static void kdf_std(void) {
    SecKeyRef a = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    SecKeyRef b = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    printf("kd-gen %d %d\n", a ? 1 : 0, b ? 1 : 0);
    if (!a || !b) return;
    SecKeyRef ap = SecKeyCopyPublicKey(a), bp = SecKeyCopyPublicKey(b);
    kdf_side("std-1", a, bp, kSecKeyAlgorithmECDHKeyExchangeStandard);
    kdf_side("std-2", b, ap, kSecKeyAlgorithmECDHKeyExchangeStandard);
    kdf_side("cof-1", a, bp, kSecKeyAlgorithmECDHKeyExchangeCofactor);
    kdf_side("cof-2", b, ap, kSecKeyAlgorithmECDHKeyExchangeCofactor);
    CFErrorRef e = NULL;
    CFDataRef s1 = SecKeyCopyKeyExchangeResult(a, kSecKeyAlgorithmECDHKeyExchangeStandard, bp, NULL, &e);
    if (e) { CFRelease(e); e = NULL; }
    CFDataRef s2 = SecKeyCopyKeyExchangeResult(b, kSecKeyAlgorithmECDHKeyExchangeStandard, ap, NULL, &e);
    if (e) { CFRelease(e); e = NULL; }
    printf("kd-std-eq %d\n", s1 && s2 && CFEqual(s1, s2) ? 1 : 0);
    if (s1) CFRelease(s1); if (s2) CFRelease(s2);
    if (ap) CFRelease(ap); if (bp) CFRelease(bp);
    CFRelease(a); CFRelease(b);
}

/* ---- transform attribute get, digest, base32 decode, errors ---- */
static void digest_out(const char *tag, int len) {
    CFErrorRef e = NULL;
    SecTransformRef d = SecDigestTransformCreate(kSecDigestSHA2, len, &e);
    printf("tr-%s-create nn=%d err=%ld\n", tag, d ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (!d) return;
    CFDataRef in = CFDataCreate(NULL, (const uint8_t *)"abc", 3);
    SecTransformSetAttribute(d, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef g = SecTransformGetAttribute(d, kSecTransformInputAttributeName);
    printf("tr-%s-getattr nn=%d eq=%d\n", tag, g ? 1 : 0, g && CFEqual(g, in) ? 1 : 0);
    CFTypeRef r = SecTransformExecute(d, &e);
    printf("tr-%s-exec nn=%d err=%ld kind=%s", tag, r ? 1 : 0, errc(e), kind(r));
    if (r && CFGetTypeID(r) == CFDataGetTypeID()) {
        const uint8_t *p = CFDataGetBytePtr((CFDataRef)r);
        printf(" hex=");
        for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) printf("%02x", p[i]);
    }
    putchar('\n');
    if (e) CFRelease(e);
    if (r) CFRelease(r);
    CFRelease(in);
    CFRelease(d);
}
static void tr_more(void) {
    digest_out("sha384", 384);
    digest_out("sha512", 512);
    CFErrorRef e = NULL;
    SecTransformRef d = SecDigestTransformCreate(kSecDigestSHA2, 123, &e);
    printf("tr-create123 nn=%d err=%ld\n", d ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (d) CFRelease(d);
    d = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    CFTypeRef r = SecTransformExecute(d, &e);
    printf("tr-exec-noinput nn=%d err=%ld\n", r ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (r) CFRelease(r);
    SecGroupTransformRef grp = SecTransformCreateGroupTransform();
    printf("tr-find-none=%d last-empty=%d\n", SecTransformFindByName(grp, CFSTR("nope")) ? 1 : 0,
           SecGroupTransformFindLastTransform(grp) ? 1 : 0);
    CFRelease(grp);
    CFRelease(d);
    CFDataRef b32 = CFDataCreate(NULL, (const uint8_t *)"MZXW6YTBOI======", 16);
    e = NULL; SecTransformRef dec = SecDecodeTransformCreate(kSecBase32Encoding, &e);
    printf("tr-b32dec-create nn=%d err=%ld\n", dec ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (dec) {
        SecTransformSetAttribute(dec, kSecTransformInputAttributeName, b32, NULL);
        r = SecTransformExecute(dec, &e);
        printf("tr-b32dec-exec nn=%d err=%ld", r ? 1 : 0, errc(e));
        if (r && CFGetTypeID(r) == CFDataGetTypeID()) {
            const uint8_t *p = CFDataGetBytePtr((CFDataRef)r);
            printf(" hex=");
            for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) printf("%02x", p[i]);
        }
        putchar('\n');
        if (e) CFRelease(e);
        if (r) CFRelease(r);
        CFRelease(dec);
    }
    CFRelease(b32);
}

/* ---- SecItem parameter errors (no keychain item is touched) ---- */
static void item_param(void) {
    CFMutableDictionaryRef q = md();
    printf("ip-copy-empty %d\n", (int)SecItemCopyMatching(q, NULL));
    CFDataRef v = CFDataCreate(NULL, (const uint8_t *)"x", 1);
    CFDictionarySetValue(q, kSecValueData, v);
    printf("ip-add-noclass %d\n", (int)SecItemAdd(q, NULL));
    CFRelease(v); CFRelease(q);
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    certs[2] = make(cert_san_only, cert_san_only_len);
    certs[3] = make(cert_email_order, cert_email_order_len);
    certs[4] = make(cert_expired_rsa, cert_expired_rsa_len);
    certs[5] = make(cert_future_rsa, cert_future_rsa_len);
    certs[6] = make(cert_multi_cn, cert_multi_cn_len);
    certs[7] = make(cert_desc_cn, cert_desc_cn_len);
    run("cert-id", cert_id);
    run("trust-set", trust_set);
    run("pol-oid", pol_oid);
    run("key-attrs", key_attrs);
    run("kdf-std", kdf_std);
    run("tr-more", tr_more);
    run("item-param", item_param);
    return 0;
}
