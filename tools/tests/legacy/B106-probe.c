// SPDX-License-Identifier: MPL-2.0
/* B106 probe: Security breadth 45, new corners beyond B104 (certificate
 * field getters and normalized sequences, multi-OID CopyValues with entry
 * labels, trust evaluation with anchors/exceptions/options/key, policy
 * creation with name/options and compatibility OID, key encrypt/decrypt
 * roundtrips and ECDH exchange plus CreateWithData, data-protection SecItem
 * key class, Authorization rights/external form, HMAC and base32 transforms,
 * transform group execution, legacy SecKey pair/encrypt/raw-sign).
 * One forked child per case; only coarse CF kinds, lengths, counts, hex and
 * equality booleans are printed.
 * Host golden: tools/tests/B106-probe.host.txt (two identical runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/Authorization.h>
#include <Security/SecKey.h>
#include <Security/SecPolicy.h>
#include <Security/SecRandom.h>
#include <Security/SecTrust.h>
#include <Security/SecTransform.h>
#include <Security/SecDigestTransform.h>
#include <Security/SecEncodeTransform.h>
#include <Security/SecEncryptTransform.h>
#include <Security/SecSignVerifyTransform.h>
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

#define CONNECT(src, sa, dst, da, grp, err) SecTransformConnectTransforms(src, sa, dst, da, grp, err)

extern CFStringRef SecCertificateCopySubjectString(SecCertificateRef);
extern CFArrayRef SecCertificateCopyExtendedKeyUsage(SecCertificateRef);
extern SecKeyUsage SecCertificateGetKeyUsage(SecCertificateRef);
extern CFDataRef SecCertificateGetAuthorityKeyID(SecCertificateRef);
extern CFDataRef SecCertificateGetSubjectKeyID(SecCertificateRef);
extern CFIndex SecCertificateVersion(SecCertificateRef);
extern CFIndex SecCertificateGetLength(SecCertificateRef);
extern CFStringRef SecPolicyGetName(SecPolicyRef);
extern void SecPolicySetName(SecPolicyRef, CFStringRef);
extern CFStringRef SecPolicyGetOidString(SecPolicyRef);
extern CFStringRef SecPolicyGetCompatibilityOidString(SecPolicyRef);
extern void SecPolicySetSSLHostname(SecPolicyRef, CFStringRef);
extern void SecPolicySetOptionsValue(SecPolicyRef, CFStringRef, CFTypeRef);
extern SecPolicyRef SecPolicyCreate(CFStringRef, CFStringRef, CFDictionaryRef);
extern OSStatus SecTrustAddToInputCertificates(SecTrustRef, CFTypeRef);
extern SecTransformRef SecGroupTransformFindLastTransform(SecGroupTransformRef);
extern bool SecGroupTransformHasMember(SecGroupTransformRef, SecTransformRef);
extern OSStatus SecKeyEncrypt(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
extern OSStatus SecKeyDecrypt(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
extern OSStatus SecKeyRawSign(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
extern OSStatus SecKeyRawVerify(SecKeyRef, SecPadding, const uint8_t *, size_t, const uint8_t *, size_t);

static SecCertificateRef certs[6];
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
static void arrout(const char *tag, CFArrayRef a) {
    printf("%s nn=%d cnt=%ld", tag, a ? 1 : 0, a ? (long)CFArrayGetCount(a) : -1L);
    if (a) for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 3; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, i);
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) { char b[120]; b[0] = 0; CFStringGetCString(v, b, sizeof b, kCFStringEncodingUTF8); printf(" [%ld]=%s", (long)i, b); }
        else printf(" [%ld]=%s", (long)i, kind(v));
    }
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
static void oidname(CFStringRef oid, char *b, size_t n) {
    b[0] = 0;
    if (oid) CFStringGetCString(oid, b, n, kCFStringEncodingUTF8);
}

/* ---- certificate field getters ---- */
static void cert_more(void) {
    const char *tags[] = {"leaf", "ca", "san", "email"};
    for (int i = 0; i < 4; i++) {
        char tag[32];
        snprintf(tag, sizeof tag, "cm-%s", tags[i]);
        strout(tag, SecCertificateCopySubjectSummary(certs[i]));
        CFDataRef d = SecCertificateCopyData(certs[i]); hexdata(tag, d); if (d) CFRelease(d);
        CFErrorRef e = NULL; d = SecCertificateCopySerialNumberData(certs[i], &e);
        hexdata(tag, d); printf("%s-serial err=%ld\n", tag, errc(e));
        if (d) CFRelease(d); if (e) CFRelease(e);
        dateout(tag, SecCertificateCopyNotValidBeforeDate(certs[i]));
        dateout(tag, SecCertificateCopyNotValidAfterDate(certs[i]));
        d = SecCertificateCopyNormalizedIssuerSequence(certs[i]); hexdata(tag, d); if (d) CFRelease(d);
        d = SecCertificateCopyNormalizedSubjectSequence(certs[i]); hexdata(tag, d); if (d) CFRelease(d);
    }
    for (int i = 0; i < 2; i++) {
        CFArrayRef a = NULL; OSStatus st = SecCertificateCopyEmailAddresses(certs[i], &a);
        printf("cm-mail%d st=%d", i, (int)st); arrout("", a); if (a) CFRelease(a);
    }
    arrout("cm-eku-ca", SecCertificateCopyExtendedKeyUsage(certs[1]));
    arrout("cm-eku-leaf", SecCertificateCopyExtendedKeyUsage(certs[0]));
    printf("cm-keyusage leaf=%u ca=%u\n", (unsigned)SecCertificateGetKeyUsage(certs[0]), (unsigned)SecCertificateGetKeyUsage(certs[1]));
    CFDataRef akid = SecCertificateGetAuthorityKeyID(certs[0]); hexdata("cm-akid-leaf", akid); if (akid) CFRelease(akid);
    CFDataRef skid = SecCertificateGetSubjectKeyID(certs[1]); hexdata("cm-skid-ca", skid); if (skid) CFRelease(skid);
    printf("cm-version leaf=%ld ca=%ld len leaf=%ld ca=%ld\n", (long)SecCertificateVersion(certs[0]), (long)SecCertificateVersion(certs[1]),
           (long)SecCertificateGetLength(certs[0]), (long)SecCertificateGetLength(certs[1]));
    strout("cm-subjstr", SecCertificateCopySubjectString(certs[0]));
}

/* ---- multi-OID CopyValues with entry labels ---- */
static void cv_one(const char *tag, SecCertificateRef c, CFArrayRef oids) {
    CFErrorRef e = NULL; CFDictionaryRef v = SecCertificateCopyValues(c, oids, &e);
    printf("cv-%s nn=%d cnt=%ld err=%ld\n", tag, v ? 1 : 0, v ? (long)CFDictionaryGetCount(v) : -1L, errc(e));
    if (e) CFRelease(e);
    if (!v) return;
    for (CFIndex i = 0; i < CFArrayGetCount(oids); i++) {
        CFStringRef oid = (CFStringRef)CFArrayGetValueAtIndex(oids, i);
        char on[120]; oidname(oid, on, sizeof on);
        CFTypeRef ent = CFDictionaryGetValue(v, oid);
        printf(" cv-%s[%s] kind=%s", tag, on, kind(ent));
        if (ent && CFGetTypeID(ent) == CFDictionaryGetTypeID()) {
            CFDictionaryRef ed = (CFDictionaryRef)ent;
            CFTypeRef lab = CFDictionaryGetValue(ed, CFSTR("label"));
            CFTypeRef val = CFDictionaryGetValue(ed, CFSTR("value"));
            printf(" label=%s val=%s", kind(lab), kind(val));
            if (lab && CFGetTypeID(lab) == CFStringGetTypeID()) { char b[120]; b[0] = 0; CFStringGetCString((CFStringRef)lab, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
            if (val && CFGetTypeID(val) == CFStringGetTypeID()) { char b[120]; b[0] = 0; CFStringGetCString((CFStringRef)val, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
            if (val && CFGetTypeID(val) == CFNumberGetTypeID()) { long n = 0; CFNumberGetValue((CFNumberRef)val, kCFNumberLongType, &n); printf("(%ld)", n); }
            printf(" ekeys=");
            CFIndex ec = CFDictionaryGetCount(ed);
            const void *eks[8]; if (ec > 8) ec = 8;
            CFDictionaryGetKeysAndValues(ed, eks, NULL);
            for (CFIndex j = 0; j < ec; j++) {
                char b[80]; b[0] = 0;
                if (eks[j] && CFGetTypeID(eks[j]) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)eks[j], b, sizeof b, kCFStringEncodingUTF8);
                printf("%s%s", j ? "," : "", b);
            }
        }
        putchar('\n');
    }
    CFRelease(v);
}
static CFArrayRef oidarr(CFStringRef *oids, int n) { return CFArrayCreate(NULL, (const void **)oids, n, &kCFTypeArrayCallBacks); }
static void cert_values_multi(void) {
    CFStringRef o1[] = {kSecOIDX509V1SubjectName, kSecOIDX509V1IssuerName, kSecOIDX509V1SerialNumber, kSecOIDX509V1ValidityNotBefore, kSecOIDX509V1ValidityNotAfter, kSecOIDCommonName};
    CFArrayRef a = oidarr(o1, 6); cv_one("six", certs[0], a); CFRelease(a);
    CFStringRef o2[] = {kSecOIDSubjectAltName, kSecOIDKeyUsage, kSecOIDExtendedKeyUsage, kSecOIDBasicConstraints, kSecOIDSubjectKeyIdentifier, kSecOIDAuthorityKeyIdentifier};
    a = oidarr(o2, 6); cv_one("ext", certs[1], a); CFRelease(a);
    CFStringRef o3[] = {CFSTR("1.2.3.4.5"), kSecOIDX509V1SubjectName, kSecOIDCommonName};
    a = oidarr(o3, 3); cv_one("unknown", certs[0], a); CFRelease(a);
    CFStringRef o4[] = {kSecOIDSubjectAltName};
    a = oidarr(o4, 1); cv_one("san", certs[2], a); CFRelease(a);
    a = oidarr(o4, 1); cv_one("san-none", certs[0], a); CFRelease(a);
    CFStringRef o5[] = {kSecOIDX509V1SubjectName};
    a = oidarr(o5, 1); cv_one("empty", certs[0], a); CFRelease(a);
}

/* ---- trust: evaluation, anchors, exceptions, options, key ---- */
static SecTrustRef mktrust2(CFTypeRef cs, CFTypeRef pol) { SecTrustRef t = NULL; OSStatus st = SecTrustCreateWithCertificates(cs, pol, &t); printf("tm-create st=%d nn=%d\n", (int)st, t ? 1 : 0); return t; }
static void trust_more(void) {
    SecTrustRef t = mktrust2(certs[0], NULL);
    if (!t) return;
    SecKeyRef k1 = SecTrustCopyKey(t);
    printf("tm-key nn=%d\n", k1 ? 1 : 0);
    if (k1) CFRelease(k1);
    CFTypeRef anchors[1] = {certs[0]};
    CFArrayRef aa = CFArrayCreate(NULL, anchors, 1, &kCFTypeArrayCallBacks);
    printf("tm-setanchors %d\n", (int)SecTrustSetAnchorCertificates(t, aa));
    printf("tm-setonly1 %d\n", (int)SecTrustSetAnchorCertificatesOnly(t, true));
    CFArrayRef got = NULL; OSStatus st = SecTrustCopyCustomAnchorCertificates(t, &got);
    printf("tm-copyanchors st=%d cnt=%ld eq0=%d\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L, got && CFArrayGetCount(got) > 0 && CFEqual(CFArrayGetValueAtIndex(got, 0), certs[0]) ? 1 : 0);
    if (got) CFRelease(got);
    printf("tm-setoptions %d\n", (int)SecTrustSetOptions(t, kSecTrustOptionAllowExpired | kSecTrustOptionImplicitAnchors));
    SecTrustResultType res = (SecTrustResultType)99;
    st = SecTrustGetTrustResult(t, &res);
    printf("tm-result st=%d res=%d\n", (int)st, (int)res);
    CFDataRef exc = SecTrustCopyExceptions(t);
    printf("tm-exc-before nn=%d\n", exc ? 1 : 0);
    if (exc) CFRelease(exc);
    SecPolicyRef sp = SecPolicyCreateBasicX509();
    printf("tm-setpol-single %d\n", (int)SecTrustSetPolicies(t, sp));
    CFArrayRef pols = NULL; st = SecTrustCopyPolicies(t, &pols);
    printf("tm-pols st=%d cnt=%ld\n", (int)st, pols ? (long)CFArrayGetCount(pols) : -1L);
    if (pols) CFRelease(pols);
    CFRelease(sp);
    CFArrayRef extra[1] = {certs[1]};
    CFArrayRef ea = CFArrayCreate(NULL, extra, 1, &kCFTypeArrayCallBacks);
    printf("tm-addinput %d count=%ld\n", (int)SecTrustAddToInputCertificates(t, ea), (long)SecTrustGetCertificateCount(t));
    CFRelease(ea);
    printf("tm-setsct %d\n", (int)SecTrustSetSignedCertificateTimestamps(t, NULL));
    printf("tm-setanchors-null %d\n", (int)SecTrustSetAnchorCertificates(t, NULL));
    CFArrayRef props = SecTrustCopyProperties(t);
    printf("tm-props nn=%d cnt=%ld\n", props ? 1 : 0, props ? (long)CFArrayGetCount(props) : -1L);
    if (props) { print_keys_sorted("tm-prop", (CFDictionaryRef)CFArrayGetValueAtIndex(props, 0)); CFRelease(props); }
    CFRelease(t);
    CFTypeRef two[2] = {certs[0], certs[1]};
    CFArrayRef ca = CFArrayCreate(NULL, two, 2, &kCFTypeArrayCallBacks);
    t = mktrust2(ca, NULL); CFRelease(ca);
    if (t) { printf("tm-chaincount=%ld\n", (long)SecTrustGetCertificateCount(t)); CFRelease(t); }
}

/* ---- policy: create with name/options, compatibility OID ---- */
static void polget2(const char *tag, SecPolicyRef p) {
    printf("pm-%s nn=%d tid=%d\n", tag, p ? 1 : 0, p && CFGetTypeID(p) == SecPolicyGetTypeID() ? 1 : 0);
    if (!p) return;
    CSSM_OID oid; memset(&oid, 0, sizeof oid);
    OSStatus st = SecPolicyGetOID(p, &oid);
    printf("pm-%s oid st=%d len=%u hex=", tag, (int)st, (unsigned)oid.Length);
    for (uint32_t i = 0; oid.Data && i < oid.Length && i < 12; i++) printf("%02x", oid.Data[i]);
    putchar('\n');
    strout("pm-name", SecPolicyGetName(p));
    strout("pm-oidstr", SecPolicyGetOidString(p));
    strout("pm-compat", SecPolicyGetCompatibilityOidString(p));
    CFDictionaryRef d = SecPolicyCopyProperties(p);
    printf("pm-props cnt=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L);
    if (d) { print_keys_sorted("pm", d); CFRelease(d); }
}
static void policy_more(void) {
    SecPolicyRef p = SecPolicyCreate(CFSTR("1.2.840.113635.100.1.19"), CFSTR("B106"), NULL);
    polget2("create", p);
    if (p) {
        SecPolicySetName(p, CFSTR("renamed"));
        strout("pm-renamed", SecPolicyGetName(p));
        CFMutableDictionaryRef o = md(); CFDictionarySetValue(o, CFSTR("B106Opt"), CFSTR("v"));
        SecPolicySetOptionsValue(p, CFSTR("B106Opt"), CFSTR("v"));
        CFDictionaryRef pd = SecPolicyCopyProperties(p);
        printf("pm-optset cnt=%ld\n", pd ? (long)CFDictionaryGetCount(pd) : -1L);
        if (pd) { print_keys_sorted("pmopt", pd); CFRelease(pd); }
        CFRelease(o); CFRelease(p);
    }
    polget2("nulloid", SecPolicyCreate(NULL, NULL, NULL));
    p = SecPolicyCreateSSL(true, CFSTR("a.example"));
    if (p) { SecPolicySetSSLHostname(p, CFSTR("b.example")); CFDictionaryRef d = SecPolicyCopyProperties(p); printf("pm-sslname cnt=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L); if (d) CFRelease(d); CFRelease(p); }
    p = SecPolicyCreateWithOID(CFSTR("bogus"));
    polget2("bogus", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateRevocation(3);
    polget2("rev3", p);
    if (p) CFRelease(p);
}

/* ---- keys: encrypt/decrypt, exchange, CreateWithData ---- */
static SecKeyRef gen_key(CFStringRef type, int bits) {
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, type);
    CFNumberRef nb = num(bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFDictionarySetValue(a, kSecUseDataProtectionKeychain, kCFBooleanTrue);
    SecKeyRef k = SecKeyCreateRandomKey(a, NULL); CFRelease(a); return k;
}
static void key_crypt(void) {
    SecKeyRef k = gen_key(kSecAttrKeyTypeRSA, 1024);
    printf("kx-gen nn=%d\n", k ? 1 : 0); if (!k) return;
    CFDataRef msg = CFDataCreate(NULL, (const uint8_t *)"hello world", 11);
    CFErrorRef e = NULL;
    CFDataRef ext = SecKeyCopyExternalRepresentation(k, &e);
    printf("kx-ext-priv nn=%d err=%ld\n", ext ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    SecKeyRef pub = SecKeyCopyPublicKey(k);
    CFDataRef extp = pub ? SecKeyCopyExternalRepresentation(pub, &e) : NULL;
    printf("kx-ext-pub nn=%d err=%ld len=%ld\n", extp ? 1 : 0, errc(e), extp ? (long)CFDataGetLength(extp) : -1L);
    if (e) { CFRelease(e); e = NULL; }
    if (pub) { printf("kx-block priv=%zu pub=%zu\n", SecKeyGetBlockSize(k), SecKeyGetBlockSize(pub)); }
    SecKeyRef rpub = NULL, rpriv = NULL;
    if (extp) {
        CFMutableDictionaryRef a = md();
        CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA);
        CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        rpub = SecKeyCreateWithData(extp, a, &e);
        printf("kx-recon-pub nn=%d err=%ld eq=%d\n", rpub ? 1 : 0, errc(e), rpub && pub && CFEqual(rpub, pub) ? 1 : 0);
        if (e) { CFRelease(e); e = NULL; }
        CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
        if (ext) { rpriv = SecKeyCreateWithData(ext, a, &e); printf("kx-recon-priv nn=%d err=%ld\n", rpriv ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; } }
        CFRelease(a);
    }
    if (rpub) {
        CFDataRef enc = SecKeyCreateEncryptedData(rpub, kSecKeyAlgorithmRSAEncryptionPKCS1, msg, &e);
        printf("kx-pkcs1-enc nn=%d err=%ld len=%ld\n", enc ? 1 : 0, errc(e), enc ? (long)CFDataGetLength(enc) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        if (enc && rpriv) {
            CFDataRef dec = SecKeyCreateDecryptedData(rpriv, kSecKeyAlgorithmRSAEncryptionPKCS1, enc, &e);
            printf("kx-pkcs1-dec nn=%d err=%ld eq=%d\n", dec ? 1 : 0, errc(e), dec && CFEqual(dec, msg) ? 1 : 0);
            if (e) { CFRelease(e); e = NULL; }
            if (dec) CFRelease(dec);
            dec = SecKeyCreateDecryptedData(rpriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, enc, &e);
            printf("kx-wrongalg-dec nn=%d err=%ld\n", dec ? 1 : 0, errc(e));
            if (e) { CFRelease(e); e = NULL; }
            if (dec) CFRelease(dec);
        }
        if (enc) CFRelease(enc);
        enc = SecKeyCreateEncryptedData(rpub, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, msg, &e);
        printf("kx-oaep-enc nn=%d err=%ld len=%ld\n", enc ? 1 : 0, errc(e), enc ? (long)CFDataGetLength(enc) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        if (enc && rpriv) {
            CFDataRef dec = SecKeyCreateDecryptedData(rpriv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, enc, &e);
            printf("kx-oaep-dec nn=%d err=%ld eq=%d\n", dec ? 1 : 0, errc(e), dec && CFEqual(dec, msg) ? 1 : 0);
            if (e) { CFRelease(e); e = NULL; }
            if (dec) CFRelease(dec);
        }
        if (enc) CFRelease(enc);
    }
    SecCertificateRef c = certs[0];
    SecKeyRef ck = SecCertificateCopyKey(c);
    if (ck) {
        CFDataRef en = SecKeyCreateEncryptedData(ck, kSecKeyAlgorithmRSAEncryptionPKCS1, msg, &e);
        printf("kx-certkey-enc nn=%d err=%ld len=%ld\n", en ? 1 : 0, errc(e), en ? (long)CFDataGetLength(en) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        if (en) CFRelease(en);
        CFRelease(ck);
    }
    if (rpub) {
        CFDataRef sig = SecKeyCreateSignature(k, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &e);
        Boolean vok = sig ? SecKeyVerifySignature(rpub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig, &e) : false;
        printf("kx-recreate-verify sig=%d ok=%d err=%ld\n", sig ? 1 : 0, vok ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; }
        if (sig) CFRelease(sig);
    }
    if (rpub) CFRelease(rpub);
    if (rpriv) CFRelease(rpriv);
    if (ext) CFRelease(ext);
    if (extp) CFRelease(extp);
    if (pub) CFRelease(pub);
    SecKeyRef ec1 = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    SecKeyRef ec2 = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    printf("kx-ec-gen %d %d\n", ec1 ? 1 : 0, ec2 ? 1 : 0);
    if (ec1 && ec2) {
        SecKeyRef ep1 = SecKeyCopyPublicKey(ec1), ep2 = SecKeyCopyPublicKey(ec2);
        CFDataRef s1 = SecKeyCopyKeyExchangeResult(ec1, kSecKeyAlgorithmECDHKeyExchangeStandard, ep2, NULL, &e);
        printf("kx-ecdh-1 nn=%d err=%ld len=%ld\n", s1 ? 1 : 0, errc(e), s1 ? (long)CFDataGetLength(s1) : -1L);
        if (e) { CFRelease(e); e = NULL; }
        CFDataRef s2 = SecKeyCopyKeyExchangeResult(ec2, kSecKeyAlgorithmECDHKeyExchangeStandard, ep1, NULL, &e);
        printf("kx-ecdh-2 nn=%d err=%ld eq=%d\n", s2 ? 1 : 0, errc(e), s1 && s2 && CFEqual(s1, s2) ? 1 : 0);
        if (e) { CFRelease(e); e = NULL; }
        printf("kx-ec-block=%zu\n", SecKeyGetBlockSize(ec1));
        CFDataRef bad = SecKeyCreateSignature(ec1, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &e);
        printf("kx-ec-rsa-alg nn=%d err=%ld\n", bad ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; }
        if (bad) CFRelease(bad);
        if (s1) CFRelease(s1); if (s2) CFRelease(s2);
        if (ep1) CFRelease(ep1); if (ep2) CFRelease(ep2);
    }
    if (ec1) CFRelease(ec1); if (ec2) CFRelease(ec2);
    CFRelease(msg); CFRelease(k);
}

/* ---- transforms: HMAC and base32 ---- */
static void hmac(const char *tag, CFTypeRef type, CFIndex len, CFDataRef key) {
    CFErrorRef e = NULL;
    SecTransformRef t = SecDigestTransformCreate(type, len, &e);
    printf("th-%s create nn=%d err=%ld\n", tag, t ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (!t) return;
    CFDataRef in = CFDataCreate(NULL, (const uint8_t *)"abc", 3);
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, NULL);
    if (key) SecTransformSetAttribute(t, kSecDigestHMACKeyAttribute, key, NULL);
    CFTypeRef r = SecTransformExecute(t, &e);
    printf("th-%s exec nn=%d err=%ld kind=%s", tag, r ? 1 : 0, errc(e), kind(r));
    if (r && CFGetTypeID(r) == CFDataGetTypeID()) { const uint8_t *p = CFDataGetBytePtr((CFDataRef)r); printf(" hex="); for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) printf("%02x", p[i]); }
    putchar('\n');
    if (e) CFRelease(e);
    if (r) CFRelease(r);
    CFRelease(in); CFRelease(t);
}
static void encode_out(const char *tag, CFTypeRef enc, CFDataRef in) {
    CFErrorRef e = NULL;
    SecTransformRef t = SecEncodeTransformCreate(enc, &e);
    printf("te-%s create nn=%d err=%ld\n", tag, t ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (!t) return;
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef r = SecTransformExecute(t, &e);
    printf("te-%s exec nn=%d err=%ld kind=%s", tag, r ? 1 : 0, errc(e), kind(r));
    if (r && CFGetTypeID(r) == CFDataGetTypeID()) { const uint8_t *p = CFDataGetBytePtr((CFDataRef)r); printf(" txt="); for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) putchar(p[i]); }
    putchar('\n');
    if (e) CFRelease(e);
    if (r) CFRelease(r);
    CFRelease(t);
}
static void tr_hmore(void) {
    CFDataRef hk = CFDataCreate(NULL, (const uint8_t *)"secret", 6);
    hmac("sha1", kSecDigestHMACSHA1, 0, hk);
    hmac("sha256", kSecDigestHMACSHA2, 256, hk);
    hmac("sha256-nokey", kSecDigestHMACSHA2, 256, NULL);
    hmac("md5", kSecDigestHMACMD5, 0, hk);
    CFRelease(hk);
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"hello world", 11);
    encode_out("b32", kSecBase32Encoding, d);
    encode_out("b64", kSecBase64Encoding, d);
    CFRelease(d);
    CFDataRef bad = CFDataCreate(NULL, (const uint8_t *)"!!!!not-base64!!!!", 18);
    CFErrorRef e = NULL;
    SecTransformRef t = SecDecodeTransformCreate(kSecBase64Encoding, &e);
    printf("td-bad create nn=%d err=%ld\n", t ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (t) {
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, bad, NULL);
        CFTypeRef r = SecTransformExecute(t, &e);
        printf("td-bad exec nn=%d err=%ld\n", r ? 1 : 0, errc(e));
        if (e) CFRelease(e);
        if (r) CFRelease(r);
        CFRelease(t);
    }
    CFRelease(bad);
}

/* ---- transforms: group execution ---- */
static void tr_group(void) {
    CFErrorRef e = NULL;
    SecGroupTransformRef g = SecTransformCreateGroupTransform();
    SecTransformRef d = SecDigestTransformCreate(kSecDigestSHA2, 256, &e);
    SecTransformRef b = SecEncodeTransformCreate(kSecBase64Encoding, &e);
    printf("tg-create g=%d d=%d b=%d err=%ld\n", g ? 1 : 0, d ? 1 : 0, b ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    if (!g || !d || !b) return;
    printf("tg-name-set %d\n", (int)SecTransformSetAttribute(d, kSecTransformTransformName, CFSTR("B106digest"), NULL));
    SecGroupTransformRef cg = CONNECT(d, kSecTransformOutputAttributeName, b, kSecTransformInputAttributeName, g, &e);
    printf("tg-connect nn=%d same=%d err=%ld\n", cg ? 1 : 0, cg && CFEqual(cg, g) ? 1 : 0, errc(e));
    if (e) { CFRelease(e); e = NULL; }
    SecTransformRef last = SecGroupTransformFindLastTransform(g);
    printf("tg-last nn=%d eqb=%d\n", last ? 1 : 0, last && CFEqual(last, b) ? 1 : 0);
    CFDataRef in = CFDataCreate(NULL, (const uint8_t *)"abc", 3);
    SecTransformSetAttribute(d, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef r1 = SecTransformExecute(g, &e);
    printf("tg-exec1 nn=%d err=%ld kind=%s", r1 ? 1 : 0, errc(e), kind(r1));
    if (r1 && CFGetTypeID(r1) == CFDataGetTypeID()) { const uint8_t *p = CFDataGetBytePtr((CFDataRef)r1); printf(" txt="); for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r1); i++) putchar(p[i]); }
    putchar('\n');
    if (e) { CFRelease(e); e = NULL; }
    CFTypeRef r2 = SecTransformExecute(g, &e);
    printf("tg-exec2 nn=%d err=%ld eq=%d\n", r2 ? 1 : 0, errc(e), r1 && r2 && CFEqual(r1, r2) ? 1 : 0);
    if (e) { CFRelease(e); e = NULL; }
    SecTransformRef f = SecTransformFindByName(g, CFSTR("B106digest"));
    printf("tg-find nn=%d eq=%d\n", f ? 1 : 0, f && CFEqual(f, d) ? 1 : 0);
    printf("tg-has d=%d b=%d\n", SecGroupTransformHasMember(g, d) ? 1 : 0, SecGroupTransformHasMember(g, b) ? 1 : 0);
    printf("tg-bogus-attr %d\n", (int)SecTransformSetAttribute(b, CFSTR("BogusAttr"), CFSTR("x"), &e));
    printf("tg-bogus err=%ld\n", errc(e));
    if (e) CFRelease(e);
    if (r1) CFRelease(r1); if (r2) CFRelease(r2);
    CFRelease(in); CFRelease(b); CFRelease(d); CFRelease(g);
}

/* ---- legacy key API ---- */
static void key_legacy(void) {
    CFMutableDictionaryRef a = md();
    CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFNumberRef nb = num(1024); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFDictionarySetValue(a, kSecUseDataProtectionKeychain, kCFBooleanTrue);
    SecKeyRef pub = NULL, priv = NULL;
    OSStatus st = SecKeyGeneratePair(a, &pub, &priv);
    printf("kl-genpair st=%d pub=%d priv=%d\n", (int)st, pub ? 1 : 0, priv ? 1 : 0);
    CFRelease(a);
    if (!pub || !priv) { if (pub) CFRelease(pub); if (priv) CFRelease(priv); return; }
    const char *pt = "legacy hello";
    uint8_t ct[256]; size_t ctlen = sizeof ct;
    st = SecKeyEncrypt(pub, kSecPaddingPKCS1, (const uint8_t *)pt, strlen(pt) + 1, ct, &ctlen);
    printf("kl-enc st=%d len=%zu\n", (int)st, ctlen);
    uint8_t out[256]; size_t outlen = sizeof out;
    OSStatus st2 = SecKeyDecrypt(priv, kSecPaddingPKCS1, ct, ctlen, out, &outlen);
    printf("kl-dec st=%d len=%zu eq=%d\n", (int)st2, outlen, st == 0 && st2 == 0 && outlen == strlen(pt) + 1 && memcmp(out, pt, outlen) == 0 ? 1 : 0);
    uint8_t digest[32]; memset(digest, 0x42, sizeof digest);
    uint8_t sig[256]; size_t siglen = sizeof sig;
    st = SecKeyRawSign(priv, kSecPaddingPKCS1SHA256, digest, sizeof digest, sig, &siglen);
    printf("kl-rawsign st=%d len=%zu\n", (int)st, siglen);
    st2 = SecKeyRawVerify(pub, kSecPaddingPKCS1SHA256, digest, sizeof digest, sig, siglen);
    printf("kl-rawverify st=%d\n", (int)st2);
    uint8_t bad[32]; memset(bad, 0x43, sizeof bad);
    st2 = SecKeyRawVerify(pub, kSecPaddingPKCS1SHA256, bad, sizeof bad, sig, siglen);
    printf("kl-rawverify-bad st=%d\n", (int)st2);
    CFRelease(pub); CFRelease(priv);
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    certs[2] = make(cert_san_only, cert_san_only_len);
    certs[3] = make(cert_email_order, cert_email_order_len);
    run("cert-more", cert_more);
    run("cert-values-multi", cert_values_multi);
    run("trust-more", trust_more);
    run("policy-more", policy_more);
    run("key-crypt", key_crypt);
    run("tr-hmac", tr_hmore);
    run("tr-group", tr_group);
    run("key-legacy", key_legacy);
    return 0;
}
