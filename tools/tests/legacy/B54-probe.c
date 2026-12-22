// SPDX-License-Identifier: MPL-2.0
// B54 Security breadth probe: SecPolicy creation and properties, SecRandom,
// SecDigestTransform, SecCertificate extension accessors, SecTrust properties.
// One key=value line per check; deterministic (no raw random bytes printed).
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "B45-cert.h"

#if !defined(EDEN_BUILD)
// SPI on macOS: not in the public SDK headers, declared here like the framework does.
extern CFStringRef SecCertificateCopySubjectString(SecCertificateRef);
extern CFArrayRef SecCertificateCopyCountry(SecCertificateRef);
extern CFStringRef SecCertificateCopyCompanyName(SecCertificateRef);
extern CFArrayRef SecCertificateCopyDNSNamesFromSAN(SecCertificateRef);
extern CFStringRef SecPolicyGetName(SecPolicyRef);
extern CFStringRef SecPolicyGetOidString(SecPolicyRef);
extern void SecPolicySetName(SecPolicyRef, CFStringRef);
extern void SecPolicySetOptionsValue(SecPolicyRef, CFStringRef, CFTypeRef);
#endif

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static const char *s_buf[8];
static int s_ix;
static const char *s(CFStringRef str) {
    static char bufs[8][256];
    char *b = bufs[s_ix++ & 7];
    if (!str) return "(null)";
    if (CFGetTypeID(str) != CFStringGetTypeID()) return "(notstring)";
    if (!CFStringGetCString(str, b, 256, kCFStringEncodingUTF8)) return "(unconv)";
    return b;
}

static const char *data_desc(CFDataRef d, char *buf, size_t n) {
    if (!d) { snprintf(buf, n, "(null)"); return buf; }
    snprintf(buf, n, "%ld/%08x", (long)CFDataGetLength(d), fnv1a(CFDataGetBytePtr(d), CFDataGetLength(d)));
    return buf;
}

static SecCertificateRef make_cert(void) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, kB45CertDer, sizeof kB45CertDer);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}

static void show_props(const char *tag, CFDictionaryRef props) {
    if (!props) { printf("%s props=(null)\n", tag); return; }
    CFIndex n = CFDictionaryGetCount(props);
    CFStringRef keys[32];
    if (n > 32) n = 32;
    CFDictionaryGetKeysAndValues(props, (const void **)keys, NULL);
    // insertion order can vary across implementations; sort by key text
    char out[1024]; out[0] = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
        if (CFStringCompare(keys[i], keys[j], 0) == kCFCompareGreaterThan) {
            CFStringRef t = keys[i]; keys[i] = keys[j]; keys[j] = t;
        }
    for (int i = 0; i < n; i++) {
        char kb[128]; kb[0] = 0;
        CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
        CFTypeRef v = CFDictionaryGetValue(props, keys[i]);
        char vb[128] = "?";
        if (!v) snprintf(vb, sizeof vb, "(null)");
        else if (CFGetTypeID(v) == CFStringGetTypeID()) snprintf(vb, sizeof vb, "%s", s((CFStringRef)v));
        else if (CFGetTypeID(v) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x); snprintf(vb, sizeof vb, "%lld", x); }
        else if (CFGetTypeID(v) == CFBooleanGetTypeID()) snprintf(vb, sizeof vb, "%d", CFBooleanGetValue((CFBooleanRef)v));
        else if (CFGetTypeID(v) == CFDataGetTypeID()) { char db[64]; snprintf(vb, sizeof vb, "data:%s", data_desc((CFDataRef)v, db, sizeof db)); }
        else if (CFGetTypeID(v) == CFArrayGetTypeID()) snprintf(vb, sizeof vb, "array:%ld", (long)CFArrayGetCount((CFArrayRef)v));
        else if (CFGetTypeID(v) == CFDictionaryGetTypeID()) snprintf(vb, sizeof vb, "dict:%ld", (long)CFDictionaryGetCount((CFDictionaryRef)v));
        else snprintf(vb, sizeof vb, "type:%lu", (unsigned long)CFGetTypeID(v));
        size_t used = strlen(out);
        snprintf(out + used, sizeof out - used, "%s%s=%s", i ? "," : "", kb, vb);
    }
    printf("%s props=%ld {%s}\n", tag, (long)CFDictionaryGetCount(props), out);
}

static void show_policy(const char *tag, SecPolicyRef p) {
    if (!p) { printf("%s p=0\n", tag); return; }
    CSSM_OID oid = { 0, NULL };
    OSStatus sto = SecPolicyGetOID(p, &oid);
    CSSM_DATA val = { 0, NULL };
    OSStatus stv = SecPolicyGetValue(p, &val);
    printf("%s p=1 type=%d name=%s oidstr=%s oid=%d/%ld/%08x val=%d/%ld/%08x\n",
           tag, CFGetTypeID(p) == SecPolicyGetTypeID(), s(SecPolicyGetName(p)), s(SecPolicyGetOidString(p)),
           (int)sto, (long)oid.Length, oid.Data ? fnv1a(oid.Data, oid.Length) : 0u,
           (int)stv, (long)val.Length, val.Data ? fnv1a(val.Data, val.Length) : 0u);
    show_props(tag, SecPolicyCopyProperties(p));
}

static void policy_checks(void) {
    show_policy("pol.x509", SecPolicyCreateBasicX509());
    show_policy("pol.ssl.s", SecPolicyCreateSSL(true, NULL));
    show_policy("pol.ssl.c", SecPolicyCreateSSL(false, CFSTR("example.com")));
    show_policy("pol.ssl.s.host", SecPolicyCreateSSL(true, CFSTR("example.com")));
    show_policy("pol.rev0", SecPolicyCreateRevocation(0));
    show_policy("pol.rev", SecPolicyCreateRevocation(1));
    show_policy("pol.oid.x509", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.2")));
    show_policy("pol.oid.ssl", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.3.2")));
    show_policy("pol.oid.rev", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.21")));
    show_policy("pol.oid.bad", SecPolicyCreateWithOID(CFSTR("1.2.3.4")));
    show_policy("pol.oid.sslbase", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.3")));
    show_policy("pol.oid.ssl31", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.3.1")));
    CFMutableDictionaryRef pd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(pd, CFSTR("SecPolicyName"), CFSTR("MyName"));
    CFDictionarySetValue(pd, CFSTR("SecPolicyClient"), kCFBooleanTrue);
    show_policy("pol.dict.ssl", SecPolicyCreateWithProperties(CFSTR("1.2.840.113635.100.1.3"), pd));
    CFDictionarySetValue(pd, CFSTR("SecPolicyRevocationFlags"), CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, (int[]){ 3 }));
    show_policy("pol.dict.rev", SecPolicyCreateWithProperties(CFSTR("1.2.840.113635.100.1.21"), pd));
    show_policy("pol.dict.bad", SecPolicyCreateWithProperties(CFSTR("1.2.3.4"), pd));
    CFDictionarySetValue(pd, CFSTR("SecPolicyClient"), kCFBooleanFalse);
    show_policy("pol.dict.ssl.srv", SecPolicyCreateWithProperties(CFSTR("1.2.840.113635.100.1.3"), pd));
    CFDictionaryRemoveValue(pd, CFSTR("SecPolicyClient"));
    CFDictionarySetValue(pd, CFSTR("SecPolicyName"), CFSTR("example.com"));
    show_policy("pol.dict.ssl.host", SecPolicyCreateWithProperties(CFSTR("1.2.840.113635.100.1.3"), pd));
    CFRelease(pd);
    SecPolicyRef p = SecPolicyCreateBasicX509();
    SecPolicySetName(p, CFSTR("Renamed"));
    SecPolicySetOptionsValue(p, CFSTR("OptKey"), CFSTR("OptVal"));
    printf("pol.set name=%s\n", s(SecPolicyGetName(p)));
    show_props("pol.set", SecPolicyCopyProperties(p));
    CFRelease(p);
    p = SecPolicyCreateSSL(true, NULL);
    SecPolicySetName(p, CFSTR("N2"));
    CSSM_DATA v2 = { 0, NULL };
    OSStatus sv2 = SecPolicyGetValue(p, &v2);
    printf("pol.setname.ssl val=%d/%ld/%08x\n", (int)sv2, (long)v2.Length, v2.Data ? fnv1a(v2.Data, v2.Length) : 0u);
    CFRelease(p);
}

static void random_checks(void) {
    uint8_t a[32], b[32], zero[32];
    memset(a, 0, sizeof a); memset(b, 0, sizeof b); memset(zero, 0, sizeof zero);
    OSStatus r1 = SecRandomCopyBytes(kSecRandomDefault, sizeof a, a);
    OSStatus r2 = SecRandomCopyBytes(kSecRandomDefault, sizeof b, b);
    printf("rnd.16 rc=%d,%d changed=%d distinct=%d\n", (int)r1, (int)r2, memcmp(a, zero, sizeof a) != 0, memcmp(a, b, sizeof a) != 0);
    OSStatus r3 = SecRandomCopyBytes(NULL, 8, a);
    printf("rnd.nullref rc=%d\n", (int)r3);
    memset(a, 0x55, sizeof a);
    OSStatus r4 = SecRandomCopyBytes(kSecRandomDefault, 0, a);
    int untouched = 1;
    for (size_t i = 0; i < sizeof a; i++) if (a[i] != 0x55) untouched = 0;
    printf("rnd.zero rc=%d untouched=%d\n", (int)r4, untouched);
    printf("rnd.default nonnull=%d\n", kSecRandomDefault != NULL);
}

static void digest_checks(void) {
    const struct { const char *tag; CFStringRef alg; CFIndex len; } cases[] = {
        { "sha1", kSecDigestSHA1, 0 },
        { "sha256", kSecDigestSHA2, 256 },
        { "sha384", kSecDigestSHA2, 384 },
        { "md5", kSecDigestMD5, 0 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CFErrorRef err = NULL;
        SecTransformRef t = SecDigestTransformCreate(cases[i].alg, cases[i].len, &err);
        if (!t) { printf("dig.%s t=0 err=%ld\n", cases[i].tag, err ? (long)CFErrorGetCode(err) : -1L); if (err) CFRelease(err); continue; }
        CFDataRef in = CFDataCreate(kCFAllocatorDefault, (const uint8_t *)"abc", 3);
        Boolean ok = SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, &err);
        CFTypeRef out = SecTransformExecute(t, &err);
        CFTypeRef attr = SecTransformGetAttribute(t, kSecTransformOutputAttributeName);
        char ob[64] = "(null)", ab[64] = "(null)";
        if (out && CFGetTypeID(out) == CFDataGetTypeID()) data_desc((CFDataRef)out, ob, sizeof ob);
        if (attr && CFGetTypeID(attr) == CFDataGetTypeID()) data_desc((CFDataRef)attr, ab, sizeof ab);
        printf("dig.%s t=1 type=%d set=%d out=%s attr=%s same=%d\n", cases[i].tag,
               CFGetTypeID(t) == SecDigestTransformGetTypeID(), ok, ob, ab, out == attr);
        if (out) CFRelease(out);
        CFRelease(in);
        CFRelease(t);
    }
    CFErrorRef err = NULL;
    SecTransformRef t = SecDigestTransformCreate(CFSTR("bogus"), 0, &err);
    printf("dig.bogus t=%d err=%ld\n", t != NULL, err ? (long)CFErrorGetCode(err) : -1L);
    if (err) CFRelease(err);
    if (t) CFRelease(t);
}

static void cert_checks(void) {
    SecCertificateRef c = make_cert();
    if (!c) { printf("cert.create=0\n"); return; }
    printf("cert.type=%d\n", CFGetTypeID(c) == SecCertificateGetTypeID());
    printf("cert.summary=%s\n", s(SecCertificateCopySubjectSummary(c)));
    CFStringRef cn = NULL;
    OSStatus st = SecCertificateCopyCommonName(c, &cn);
    printf("cert.cn st=%d v=%s\n", (int)st, s(cn));
    if (cn) CFRelease(cn);
    printf("cert.subjstr=%s\n", s(SecCertificateCopySubjectString(c)));
    CFDataRef d = SecCertificateCopyNormalizedSubjectSequence(c);
    char b1[64]; printf("cert.normsubj=%s\n", data_desc(d, b1, sizeof b1));
    if (d) CFRelease(d);
    d = SecCertificateCopyNormalizedIssuerSequence(c);
    char b2[64]; printf("cert.normiss=%s\n", data_desc(d, b2, sizeof b2));
    if (d) CFRelease(d);
    CFErrorRef err = NULL;
    d = SecCertificateCopySerialNumberData(c, &err);
    char b3[64]; printf("cert.serial=%s err=%d\n", data_desc(d, b3, sizeof b3), err != NULL);
    if (d) CFRelease(d);
    if (err) CFRelease(err);
    CFArrayRef ea = NULL;
    OSStatus est = SecCertificateCopyEmailAddresses(c, &ea);
    printf("cert.email st=%d n=%ld", (int)est, ea ? (long)CFArrayGetCount(ea) : -1L);
    if (ea) for (CFIndex i = 0; i < CFArrayGetCount(ea) && i < 3; i++) printf(" %s", s((CFStringRef)CFArrayGetValueAtIndex(ea, i)));
    printf("\n");
    if (ea) CFRelease(ea);
    CFArrayRef ca = SecCertificateCopyCountry(c);
    printf("cert.country n=%ld", ca ? (long)CFArrayGetCount(ca) : -1L);
    if (ca) for (CFIndex i = 0; i < CFArrayGetCount(ca) && i < 3; i++) printf(" %s", s((CFStringRef)CFArrayGetValueAtIndex(ca, i)));
    printf("\n");
    if (ca) CFRelease(ca);
    printf("cert.company=%s\n", s(SecCertificateCopyCompanyName(c)));
    CFArrayRef da = SecCertificateCopyDNSNamesFromSAN(c);
    printf("cert.dns n=%ld", da ? (long)CFArrayGetCount(da) : -1L);
    if (da) for (CFIndex i = 0; i < CFArrayGetCount(da) && i < 3; i++) printf(" %s", s((CFStringRef)CFArrayGetValueAtIndex(da, i)));
    printf("\n");
    if (da) CFRelease(da);
    CFRelease(c);
}

static void trust_checks(void) {
    SecCertificateRef cert = make_cert();
    if (!cert) { printf("trust.cert=0\n"); return; }
    const void *vals[1] = { cert };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs, pol, &trust);
    printf("trust.create st=%d t=%d count=%ld\n", (int)st, trust != NULL,
           trust ? (long)SecTrustGetCertificateCount(trust) : -1L);
    if (trust) {
        SecTrustResultType res = 0;
        OSStatus g = SecTrustGetTrustResult(trust, &res);
        printf("trust.result st=%d res=%d\n", (int)g, (int)res);
        CFArrayRef props = SecTrustCopyProperties(trust);
        printf("trust.props n=%ld\n", props ? (long)CFArrayGetCount(props) : -1L);
        if (props) {
            for (CFIndex i = 0; i < CFArrayGetCount(props) && i < 4; i++) {
                CFTypeRef e = CFArrayGetValueAtIndex(props, i);
                char tag[32]; snprintf(tag, sizeof tag, "trust.p%ld", (long)i);
                if (e && CFGetTypeID(e) == CFDictionaryGetTypeID()) show_props(tag, (CFDictionaryRef)e);
                else printf("%s type=%lu\n", tag, e ? (unsigned long)CFGetTypeID(e) : 0UL);
            }
            CFRelease(props);
        }
        SecTrustResultType eres = 0;
        OSStatus est = SecTrustEvaluate(trust, &eres);
        printf("trust.eval st=%d res=%d\n", (int)est, (int)eres);
        Boolean fetch = true;
        printf("trust.fetch st=%d v=%d\n", (int)SecTrustGetNetworkFetchAllowed(trust, &fetch), fetch);
        printf("trust.verifytime=%d\n", SecTrustGetVerifyTime(trust) != 0);
        CFRelease(trust);
    }
    CFRelease(pol);
    CFRelease(certs);
    CFRelease(cert);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = strcmp(sel, "all") == 0;
    if (all || strcmp(sel, "policy") == 0) policy_checks();
    if (all || strcmp(sel, "random") == 0) random_checks();
    if (all || strcmp(sel, "digest") == 0) digest_checks();
    if (all || strcmp(sel, "cert") == 0) cert_checks();
    if (all || strcmp(sel, "trust") == 0) trust_checks();
    return 0;
}
