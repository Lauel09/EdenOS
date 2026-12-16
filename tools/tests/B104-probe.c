// SPDX-License-Identifier: MPL-2.0
/* B104 probe: Security breadth 44, new corners beyond B102 (policy getters
 * and setters on every created policy kind, trust info getters plus
 * certificate chain and policies, certificate CopyValues standard OIDs,
 * SecRandomCopyBytes edges, SecKey attributes on certificate keys and
 * generated keys, algorithm-support matrix, RSA/EC sign+verify, exact
 * base64 and digest bytes, transform execute-twice).
 * One forked child per case; only coarse CF kinds, lengths, counts, hex and
 * equality booleans are printed.
 * Host golden: tools/tests/B104-probe.host.txt (two identical runs).
 * Dropped: keychain and authorization cases. In this host session
 * SecKeychainCreate/GetStatus fail with errSecParam (-50) and
 * AuthorizationCreate with -60008 (services unavailable to the sandboxed
 * process), so SecItem/SecKeychainItem/Authorization corners have no host
 * golden; SecTrustCopyAnchorCertificates is dropped for the same reason
 * (host errSecParam, eden reads its own anchor store). Key generation
 * passes kSecUseDataProtectionKeychain to work in this environment. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/SecKey.h>
#include <Security/SecPolicy.h>
#include <Security/SecRandom.h>
#include <Security/SecTrust.h>
#include <Security/SecTransform.h>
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

/* SecPolicyGetName is exported but no longer declared by the current SDK. */
extern CFStringRef SecPolicyGetName(SecPolicyRef);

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
static CFNumberRef num(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }
static void print_keys_sorted(const char *tag, CFDictionaryRef d) {
    if (!d) { printf("%s keys=NULL\n", tag); return; }
    CFIndex n = CFDictionaryGetCount(d);
    const void *ks[40]; if (n > 40) n = 40;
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
        char buf[120]; buf[0] = 0;
        if (ks[i] && CFGetTypeID(ks[i]) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)ks[i], buf, sizeof buf, kCFStringEncodingUTF8);
        else snprintf(buf, sizeof buf, "?");
        printf("%s%s", i ? "," : "", buf);
    }
    putchar('\n');
}
static void hexdata(const char *tag, CFDataRef d) {
    printf("%s len=%ld hex=", tag, d ? (long)CFDataGetLength(d) : -1L);
    if (d) { const uint8_t *p = CFDataGetBytePtr(d); CFIndex n = CFDataGetLength(d); for (CFIndex i = 0; i < n && i < 64; i++) printf("%02x", p[i]); }
    putchar('\n');
}

/* ---- policy getters/setters ---- */
static void polget(const char *tag, SecPolicyRef p) {
    printf("%s nn=%d", tag, p ? 1 : 0);
    if (!p) { putchar('\n'); return; }
    printf(" tid=%d", CFGetTypeID(p) == SecPolicyGetTypeID() ? 1 : 0);
    CSSM_OID o; memset(&o, 0, sizeof o);
    OSStatus st = SecPolicyGetOID(p, &o);
    printf(" oidst=%d oidlen=%u oid=", (int)st, (unsigned)o.Length);
    for (uint32_t i = 0; o.Data && i < o.Length && i < 32; i++) printf("%02x", o.Data[i]);
    CFStringRef n = SecPolicyGetName(p);
    printf(" name=%s", n ? "str" : "null");
    if (n && CFGetTypeID(n) == CFStringGetTypeID()) { char b[80]; b[0] = 0; CFStringGetCString(n, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
    CSSM_DATA v; memset(&v, 0, sizeof v);
    st = SecPolicyGetValue(p, &v);
    printf(" valst=%d vallen=%u val=", (int)st, (unsigned)v.Length);
    for (uint32_t i = 0; v.Data && i < v.Length && i < 32; i++) printf("%02x", v.Data[i]);
    CSSM_TP_HANDLE tp = 0;
    printf(" tpst=%d tpnn=%d", (int)SecPolicyGetTPHandle(p, &tp), tp ? 1 : 0);
    CFDictionaryRef d = SecPolicyCopyProperties(p);
    printf(" propcnt=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L);
    if (d) { print_keys_sorted(tag, d); CFRelease(d); }
    CFRelease(p);
}
static void pol_getters(void) {
    polget("pg-basic", SecPolicyCreateBasicX509());
    polget("pg-ssl-srv", SecPolicyCreateSSL(true, CFSTR("h.example")));
    polget("pg-ssl-cli-null", SecPolicyCreateSSL(false, NULL));
    polget("pg-rev-1", SecPolicyCreateRevocation(1));
    polget("pg-rev-2", SecPolicyCreateRevocation(2));
    polget("pg-oid", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.19")));
    polget("pg-props", SecPolicyCreateWithProperties(kSecPolicyAppleSSL, NULL));
    printf("pg-nulloid st=%d\n", (int)SecPolicyGetOID(NULL, NULL));
    SecPolicyRef p = SecPolicyCreateBasicX509();
    printf("pg-nullout st=%d\n", (int)SecPolicyGetOID(p, NULL));
    CSSM_DATA v; memset(&v, 0, sizeof v);
    printf("pg-getvalue-null st=%d\n", (int)SecPolicyGetValue(NULL, &v));
    if (p) CFRelease(p);
}
static void pol_setprops(void) {
    SecPolicyRef p = SecPolicyCreateBasicX509();
    printf("psp-create nn=%d\n", p ? 1 : 0); if (!p) return;
    CFMutableDictionaryRef d = md(); CFDictionarySetValue(d, CFSTR("B104Custom"), CFSTR("v"));
    printf("psp-set %d\n", (int)SecPolicySetProperties(p, d));
    CFDictionaryRef got = SecPolicyCopyProperties(p);
    printf("psp-props cnt=%ld\n", got ? (long)CFDictionaryGetCount(got) : -1L);
    if (got) { print_keys_sorted("psp", got); CFRelease(got); }
    printf("psp-set-null %d\n", (int)SecPolicySetProperties(p, NULL));
    got = SecPolicyCopyProperties(p);
    printf("psp-props2 cnt=%ld\n", got ? (long)CFDictionaryGetCount(got) : -1L);
    if (got) { print_keys_sorted("psp2", got); CFRelease(got); }
    CFRelease(d); CFRelease(p);
}

/* ---- trust info getters/setters ---- */
static void trust_info(void) {
    SecPolicyRef sp = SecPolicyCreateSSL(true, CFSTR("h.example"));
    CFTypeRef pels[1] = {sp}; CFArrayRef parr = CFArrayCreate(NULL, pels, 1, &kCFTypeArrayCallBacks);
    SecTrustRef t = NULL; OSStatus st = SecTrustCreateWithCertificates(certs[0], parr, &t);
    printf("ti-create st=%d nn=%d\n", (int)st, t ? 1 : 0);
    CFRelease(parr); CFRelease(sp);
    if (!t) return;
    printf("ti-tid=%d cert-tid=%d key-tid=%d pol-tid=%d\n", CFGetTypeID(t) == SecTrustGetTypeID() ? 1 : 0,
           CFGetTypeID(certs[0]) == SecCertificateGetTypeID() ? 1 : 0,
           CFGetTypeID(certs[0]) == SecKeyGetTypeID() ? 1 : 0,
           CFGetTypeID(certs[0]) == SecPolicyGetTypeID() ? 1 : 0);
    printf("ti-count=%ld\n", (long)SecTrustGetCertificateCount(t));
    SecCertificateRef c0 = SecTrustGetCertificateAtIndex(t, 0);
    printf("ti-at0 nn=%d eq=%d\n", c0 ? 1 : 0, c0 && CFEqual(c0, certs[0]) ? 1 : 0);
    CFArrayRef chain = SecTrustCopyCertificateChain(t);
    printf("ti-chain nn=%d cnt=%ld eq0=%d\n", chain ? 1 : 0, chain ? (long)CFArrayGetCount(chain) : -1L,
           chain && CFArrayGetCount(chain) > 0 && CFEqual(CFArrayGetValueAtIndex(chain, 0), certs[0]) ? 1 : 0);
    if (chain) CFRelease(chain);
    CFArrayRef pols = NULL; st = SecTrustCopyPolicies(t, &pols);
    printf("ti-pols st=%d cnt=%ld\n", (int)st, pols ? (long)CFArrayGetCount(pols) : -1L);
    if (pols) CFRelease(pols);
    SecPolicyRef p1 = SecPolicyCreateBasicX509(), p2 = SecPolicyCreateSSL(true, CFSTR("h.example"));
    CFTypeRef els[2] = {p1, p2}; CFArrayRef pa = CFArrayCreate(NULL, els, 2, &kCFTypeArrayCallBacks);
    printf("ti-setpol2 %d\n", (int)SecTrustSetPolicies(t, pa));
    CFRelease(pa); CFRelease(p1); CFRelease(p2);
    pols = NULL; st = SecTrustCopyPolicies(t, &pols);
    printf("ti-pols2 st=%d cnt=%ld\n", (int)st, pols ? (long)CFArrayGetCount(pols) : -1L);
    if (pols) CFRelease(pols);
    CFArrayRef props = SecTrustCopyProperties(t);
    printf("ti-props nn=%d cnt=%ld\n", props ? 1 : 0, props ? (long)CFArrayGetCount(props) : -1L);
    if (props) {
        for (CFIndex i = 0; i < CFArrayGetCount(props) && i < 3; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex(props, i);
            printf(" ti-prop[%ld] kind=%s\n", (long)i, kind(e));
            if (e && CFGetTypeID(e) == CFDictionaryGetTypeID()) print_keys_sorted("ti-prop", (CFDictionaryRef)e);
        }
        CFRelease(props);
    }
    printf("ti-vtime-unset-nonzero=%d\n", (double)SecTrustGetVerifyTime(t) != 0.0 ? 1 : 0);
    CFDateRef dt = CFDateCreate(NULL, 500000000.0);
    printf("ti-setdate %d\n", (int)SecTrustSetVerifyDate(t, dt));
    printf("ti-vtime2=%.0f\n", (double)SecTrustGetVerifyTime(t));
    CFRelease(dt);
    printf("ti-setkc-null %d\n", (int)SecTrustSetKeychains(t, NULL));
    SecTrustResultType res = (SecTrustResultType)99; st = SecTrustGetTrustResult(t, &res);
    printf("ti-result st=%d res=%d\n", (int)st, (int)res);
    CFRelease(t);
}

/* ---- certificate types and values ---- */
static void cert_val(const char *tag, SecCertificateRef c, CFStringRef oid) {
    CFTypeRef els[1] = {oid}; CFArrayRef oa = CFArrayCreate(NULL, els, 1, &kCFTypeArrayCallBacks);
    CFErrorRef e = NULL; CFDictionaryRef v = SecCertificateCopyValues(c, oa, &e);
    CFTypeRef ent = v ? CFDictionaryGetValue(v, oid) : NULL;
    printf("cv-%s nn=%d err=%ld ent=%s", tag, v ? 1 : 0, errc(e), kind(ent));
    if (ent && CFGetTypeID(ent) == CFDictionaryGetTypeID()) {
        CFTypeRef val = CFDictionaryGetValue((CFDictionaryRef)ent, CFSTR("value"));
        printf(" val=%s", kind(val));
        if (val && CFGetTypeID(val) == CFStringGetTypeID()) { char b[160]; b[0] = 0; CFStringGetCString((CFStringRef)val, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
        if (val && CFGetTypeID(val) == CFNumberGetTypeID()) { long n = 0; CFNumberGetValue((CFNumberRef)val, kCFNumberLongType, &n); printf("(%ld)", n); }
    }
    putchar('\n');
    if (v) { print_keys_sorted(tag, v); CFRelease(v); }
    if (e) CFRelease(e); CFRelease(oa);
}
static void cert_types(void) {
    CFDataRef junk = CFDataCreate(NULL, (const uint8_t *)"not-a-cert-0123456789abcdefghij", 30);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, junk);
    printf("ct-junk nn=%d\n", c ? 1 : 0); if (c) CFRelease(c); CFRelease(junk);
    printf("ct-tid=%d\n", CFGetTypeID(certs[0]) == SecCertificateGetTypeID() ? 1 : 0);
    printf("ct-leaf-tid=%d\n", CFGetTypeID(certs[1]) == SecCertificateGetTypeID() ? 1 : 0);
    cert_val("version", certs[0], kSecOIDX509V1Version);
    cert_val("serial", certs[0], kSecOIDX509V1SerialNumber);
    cert_val("subject", certs[0], kSecOIDX509V1SubjectName);
    cert_val("issuer", certs[0], kSecOIDX509V1IssuerName);
    cert_val("notbefore", certs[0], kSecOIDX509V1ValidityNotBefore);
    cert_val("notafter", certs[0], kSecOIDX509V1ValidityNotAfter);
    cert_val("cn", certs[0], kSecOIDCommonName);
    cert_val("ca-basic", certs[1], kSecOIDBasicConstraints);
}

/* ---- random ---- */
static void rnd(void) {
    uint8_t b[16]; memset(b, 0, sizeof b);
    printf("rnd-ok st=%d nonzero=", (int)SecRandomCopyBytes(kSecRandomDefault, sizeof b, b));
    int nz = 0; for (unsigned i = 0; i < sizeof b; i++) nz |= b[i];
    printf("%d\n", nz ? 1 : 0);
    printf("rnd-zero st=%d\n", (int)SecRandomCopyBytes(kSecRandomDefault, 0, b));
    printf("rnd-nullrng st=%d\n", (int)SecRandomCopyBytes(NULL, sizeof b, b));
}

/* ---- keys ---- */
static void keyval(const char *tag, CFDictionaryRef d, CFStringRef key) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, key) : NULL;
    printf(" %s kind=%s", tag, kind(v));
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) { char b[80]; b[0] = 0; CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { int n = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n); printf("(%d)", n); }
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) printf("(%d)", CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    putchar('\n');
}
static void keydump(const char *tag, SecKeyRef k) {
    printf("%s nn=%d tid=%d\n", tag, k ? 1 : 0, k && CFGetTypeID(k) == SecKeyGetTypeID() ? 1 : 0);
    if (!k) return;
    CFDictionaryRef at = SecKeyCopyAttributes(k);
    printf("%s-attrs nn=%d cnt=%ld\n", tag, at ? 1 : 0, at ? (long)CFDictionaryGetCount(at) : -1L);
    if (at) {
        print_keys_sorted(tag, at);
        keyval("type", at, kSecAttrKeyType); keyval("class", at, kSecAttrKeyClass);
        keyval("bits", at, kSecAttrKeySizeInBits); keyval("cansign", at, kSecAttrCanSign);
        keyval("canenc", at, kSecAttrCanEncrypt); keyval("canverify", at, kSecAttrCanVerify);
        keyval("isext", at, kSecAttrIsExtractable);
        CFRelease(at);
    }
    SecKeyRef pub = SecKeyCopyPublicKey(k);
    printf("%s-pub nn=%d eqself=%d\n", tag, pub ? 1 : 0, pub && CFEqual(pub, k) ? 1 : 0);
    if (pub) CFRelease(pub);
}
static void key_cert(void) {
    SecKeyRef rsa = SecCertificateCopyKey(certs[0]);
    SecKeyRef ec = SecCertificateCopyKey(certs[1]);
    keydump("kc-rsa", rsa); keydump("kc-ec", ec);
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"eden-b104", 9);
    if (rsa) {
        CFErrorRef e = NULL; CFDataRef sig = SecKeyCreateSignature(rsa, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, d, &e);
        printf("kc-sign-pub nn=%d err=%ld\n", sig ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; } if (sig) CFRelease(sig);
        CFDataRef junk = CFDataCreate(NULL, (const uint8_t *)"junk", 4);
        Boolean ok = SecKeyVerifySignature(rsa, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, d, junk, &e);
        printf("kc-verify-junk ok=%d err=%ld\n", ok ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; } CFRelease(junk);
    }
    if (ec) {
        CFErrorRef e = NULL; CFDataRef sig = SecKeyCreateSignature(ec, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, d, &e);
        printf("kc-ec-sign-pub nn=%d err=%ld\n", sig ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; } if (sig) CFRelease(sig);
    }
    CFRelease(d);
    if (rsa) CFRelease(rsa); if (ec) CFRelease(ec);
}
static SecKeyRef gen_key(CFStringRef type, int bits) {
    CFMutableDictionaryRef a = md(); CFDictionarySetValue(a, kSecAttrKeyType, type);
    CFNumberRef nb = num(bits); CFDictionarySetValue(a, kSecAttrKeySizeInBits, nb); CFRelease(nb);
    CFDictionarySetValue(a, kSecUseDataProtectionKeychain, kCFBooleanTrue);
    SecKeyRef k = SecKeyCreateRandomKey(a, NULL); CFRelease(a); return k;
}
static void key_gen_sign(void) {
    SecKeyRef k = gen_key(kSecAttrKeyTypeRSA, 1024);
    printf("kg-gen nn=%d\n", k ? 1 : 0); if (!k) return;
    CFDictionaryRef at = SecKeyCopyAttributes(k);
    printf("kg-attrs cnt=%ld\n", at ? (long)CFDictionaryGetCount(at) : -1L);
    if (at) { print_keys_sorted("kg", at); keyval("bits", at, kSecAttrKeySizeInBits); keyval("cansign", at, kSecAttrCanSign); CFRelease(at); }
    struct { const char *tag; SecKeyOperationType op; SecKeyAlgorithm alg; } cs[] = {
        {"rsa-pkcs1-sha256-sign", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256},
        {"rsa-pkcs1-sha1-sign", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1},
        {"rsa-pss-sha256-sign", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePSSSHA256},
        {"rsa-oaep-enc", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256},
        {"rsa-raw-enc", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionRaw},
        {"ecdsa-sign-on-rsa", kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256},
        {"rsa-verify", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256},
    };
    for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++)
        printf("kg-isa[%s]=%d\n", cs[i].tag, SecKeyIsAlgorithmSupported(k, cs[i].op, cs[i].alg) ? 1 : 0);
    CFDataRef msg = CFDataCreate(NULL, (const uint8_t *)"eden-b104", 9);
    CFErrorRef e = NULL; CFDataRef sig = SecKeyCreateSignature(k, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &e);
    printf("kg-sign nn=%d err=%ld len=%ld\n", sig ? 1 : 0, errc(e), sig ? (long)CFDataGetLength(sig) : -1L);
    if (e) { CFRelease(e); e = NULL; }
    SecKeyRef pub = SecKeyCopyPublicKey(k);
    if (sig && pub) {
        Boolean ok = SecKeyVerifySignature(pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig, &e);
        printf("kg-verify ok=%d err=%ld\n", ok ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; }
        CFDataRef bad = CFDataCreate(NULL, (const uint8_t *)"eden-b105", 9);
        ok = SecKeyVerifySignature(pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, bad, sig, &e);
        printf("kg-verify-bad ok=%d err=%ld\n", ok ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; }
        CFRelease(bad);
    }
    if (pub) CFRelease(pub);
    if (sig) CFRelease(sig);
    CFRelease(msg);
    SecKeyRef ek = gen_key(kSecAttrKeyTypeECSECPrimeRandom, 256);
    printf("kg-ec-gen nn=%d\n", ek ? 1 : 0);
    if (ek) {
        CFDataRef m2 = CFDataCreate(NULL, (const uint8_t *)"eden-b104", 9);
        e = NULL; CFDataRef es = SecKeyCreateSignature(ek, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, m2, &e);
        printf("kg-ec-sign nn=%d err=%ld\n", es ? 1 : 0, errc(e));
        if (e) { CFRelease(e); e = NULL; }
        SecKeyRef ep = SecKeyCopyPublicKey(ek);
        if (es && ep) {
            Boolean eok = SecKeyVerifySignature(ep, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, m2, es, &e);
            printf("kg-ec-verify ok=%d err=%ld\n", eok ? 1 : 0, errc(e));
            if (e) { CFRelease(e); e = NULL; }
        }
        if (ep) CFRelease(ep);
        if (es) CFRelease(es);
        CFRelease(m2); CFRelease(ek);
    }
    CFRelease(k);
}

/* ---- transforms: exact bytes ---- */
static CFDataRef digest_of(CFStringRef type, CFIndex len, CFDataRef in, CFErrorRef *e) {
    SecTransformRef t = SecDigestTransformCreate(type, len, e);
    if (!t) return NULL;
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef r = SecTransformExecute(t, e);
    CFDataRef out = r && CFGetTypeID(r) == CFDataGetTypeID() ? (CFDataRef)CFRetain(r) : NULL;
    if (r) CFRelease(r);
    CFRelease(t);
    return out;
}
static void tr_digest_hex(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"abc", 3);
    CFErrorRef e = NULL;
    CFDataRef r = digest_of(kSecDigestSHA1, 0, d, &e); hexdata("td-sha1", r); if (e) { printf(" td-sha1 err=%ld\n", errc(e)); CFRelease(e); e = NULL; } if (r) CFRelease(r);
    r = digest_of(kSecDigestSHA2, 256, d, &e); hexdata("td-sha256", r); if (e) { printf(" td-sha256 err=%ld\n", errc(e)); CFRelease(e); e = NULL; } if (r) CFRelease(r);
    r = digest_of(kSecDigestSHA2, 384, d, &e); hexdata("td-sha384", r); if (e) { printf(" td-sha384 err=%ld\n", errc(e)); CFRelease(e); e = NULL; } if (r) CFRelease(r);
    r = digest_of(kSecDigestSHA2, 512, d, &e); hexdata("td-sha512", r); if (e) { printf(" td-sha512 err=%ld\n", errc(e)); CFRelease(e); e = NULL; } if (r) CFRelease(r);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0);
    r = digest_of(kSecDigestSHA2, 256, empty, &e); hexdata("td-sha256-empty", r); if (e) { printf(" td-empty err=%ld\n", errc(e)); CFRelease(e); e = NULL; } if (r) CFRelease(r);
    CFRelease(empty); CFRelease(d);
}
static void tr_b64(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"hello world", 11);
    SecTransformRef enc = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    printf("tb-enc-create nn=%d\n", enc ? 1 : 0);
    if (enc) {
        SecTransformSetAttribute(enc, kSecTransformInputAttributeName, d, NULL);
        CFErrorRef e = NULL; CFTypeRef r = SecTransformExecute(enc, &e);
        printf("tb-enc nn=%d err=%ld kind=%s len=%ld", r ? 1 : 0, errc(e), kind(r), r && CFGetTypeID(r) == CFDataGetTypeID() ? (long)CFDataGetLength((CFDataRef)r) : -1L);
        if (r && CFGetTypeID(r) == CFDataGetTypeID()) { const uint8_t *p = CFDataGetBytePtr((CFDataRef)r); printf(" txt="); for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) putchar(p[i]); }
        putchar('\n');
        if (e) CFRelease(e);
        if (r) {
            SecTransformRef dec = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
            printf("tb-dec-create nn=%d\n", dec ? 1 : 0);
            if (dec) {
                SecTransformSetAttribute(dec, kSecTransformInputAttributeName, r, NULL);
                e = NULL; CFTypeRef rr = SecTransformExecute(dec, &e);
                printf("tb-dec nn=%d err=%ld eq=%d\n", rr ? 1 : 0, errc(e), rr && CFEqual(rr, d) ? 1 : 0);
                if (e) CFRelease(e); if (rr) CFRelease(rr); CFRelease(dec);
            }
            CFRelease(r);
        }
        CFRelease(enc);
    }
    CFRelease(d);
}
static void tr_twice(void) {
    CFDataRef d = CFDataCreate(NULL, (const uint8_t *)"twice", 5);
    SecTransformRef t = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    printf("tt-create nn=%d\n", t ? 1 : 0);
    if (!t) { CFRelease(d); return; }
    SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL);
    CFErrorRef e = NULL; CFTypeRef r1 = SecTransformExecute(t, &e);
    printf("tt-1 nn=%d err=%ld\n", r1 ? 1 : 0, errc(e)); if (e) { CFRelease(e); e = NULL; }
    CFTypeRef r2 = SecTransformExecute(t, &e);
    printf("tt-2 nn=%d err=%ld eq=%d\n", r2 ? 1 : 0, errc(e), r1 && r2 && CFEqual(r1, r2) ? 1 : 0);
    if (e) CFRelease(e);
    CFDataRef newd = CFDataCreate(NULL, (const uint8_t *)"other", 5);
    printf("tt-setattr-after=%d\n", (int)SecTransformSetAttribute(t, kSecTransformInputAttributeName, newd, NULL));
    CFRelease(newd);
    if (r1) CFRelease(r1); if (r2) CFRelease(r2); CFRelease(t); CFRelease(d);
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    run("pol-getters", pol_getters);
    run("pol-setprops", pol_setprops);
    run("trust-info", trust_info);
    run("cert-types", cert_types);
    run("rnd", rnd);
    run("key-cert", key_cert);
    run("key-gen-sign", key_gen_sign);
    run("tr-digest-hex", tr_digest_hex);
    run("tr-b64", tr_b64);
    run("tr-twice", tr_twice);
    return 0;
}
