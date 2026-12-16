// SPDX-License-Identifier: MPL-2.0
/* B90 probe: Security breadth survey (successor of B84), one forked child per
 * case so a host crash or an Eden stub only fails that case. Sections:
 * SecCertificate accessors (B84 baseline), SecCertificateCopyKey + SecKey
 * properties, SecPolicy, SecTrust, SecBase64, SecRandomCopyBytes and the
 * digest/encode/decode transforms. Fixtures are self-signed DER certificates
 * with fixed validity windows (B84-certs.h). Every printed value is
 * deterministic: strings are UTF-8 hex-escaped, DER is hex, times are
 * CFAbsoluteTime integers, dictionaries are key-sorted. Host golden:
 * tools/tests/B90-probe.host.txt (two identical runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>

#include "B84-certs.h"

/* Private CSSM_X509_NAME layout (x509defs.h); the SDK defines it, our
 * Security.h only forward-declares it. */
typedef struct { uint32_t Length; uint8_t *Data; } b84_data;
typedef struct { b84_data type; uint8_t valueType; b84_data value; } b84_pair;
typedef struct { uint32_t numberOfPairs; b84_pair *pairs; } b84_rdn;
#ifdef EDEN_SECURITY_H
struct cssm_x509_name { uint32_t numberOfRDNs; b84_rdn *rdns; };
#define B84_RDNS(n) ((n)->rdns)
#else
#define B84_RDNS(n) ((b84_rdn *)(n)->RelativeDistinguishedName)
#endif
/* SPI declarations, same prototypes as the in-tree Apple private headers. */
extern OSStatus SecCertificateCopyCommonName(SecCertificateRef, CFStringRef *);
extern CFArrayRef SecCertificateCopyCommonNames(SecCertificateRef);
extern CFStringRef SecCertificateCopySubjectSummary(SecCertificateRef);
extern OSStatus SecCertificateCopyEmailAddresses(SecCertificateRef, CFArrayRef *);
extern CFArrayRef SecCertificateCopyOrganization(SecCertificateRef);
extern CFArrayRef SecCertificateCopyOrganizationalUnit(SecCertificateRef);
extern CFArrayRef SecCertificateCopyCountry(SecCertificateRef);
extern CFArrayRef SecCertificateCopyDNSNames(SecCertificateRef);
extern CFArrayRef SecCertificateCopyIPAddresses(SecCertificateRef);
extern CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef);
extern SecKeyUsage SecCertificateGetKeyUsage(SecCertificateRef);
extern bool SecCertificateIsCA(SecCertificateRef);
extern OSStatus SecCertificateIsSelfSigned(SecCertificateRef, Boolean *);
extern bool SecCertificateIsValid(SecCertificateRef, CFAbsoluteTime);
extern CFAbsoluteTime SecCertificateNotValidBefore(SecCertificateRef);
extern CFAbsoluteTime SecCertificateNotValidAfter(SecCertificateRef);
extern CFDataRef SecCertificateGetSHA1Digest(SecCertificateRef);
extern DERItem *SecCertificateGetExtensionValue(SecCertificateRef, CFTypeRef);
extern bool SecCertificateHasCriticalSubjectAltName(SecCertificateRef);
extern OSStatus SecCertificateGetSubject(SecCertificateRef, const CSSM_X509_NAME **);
extern CFDictionaryRef SecCertificateCopyValues(SecCertificateRef, CFArrayRef, CFErrorRef *);
/* SecBase64.h is not pulled in by Security.h; same prototypes as the SDK. */
extern size_t SecBase64Encode(void const *, size_t, char *, size_t);
extern size_t SecBase64Encode2(void const *, size_t, char *, size_t, unsigned, int, uint32_t *);
extern size_t SecBase64Decode(char const *, size_t, void *, size_t);
extern size_t SecBase64Decode2(char const *, size_t, void *, size_t, unsigned, char const **, uint32_t *);
/* SecBase64Flags values (SecBase64.h), named locally to avoid a header clash. */
enum { B90_B64_LINE_USE_PARAM = 0x0000, B90_B64_LINE_76 = 0x0003, B90_B64_STOP_ON_BAD_CHAR = 0x0300 };

/* 2026-06-01, 2019-06-01 and 2035-06-01 as CFAbsoluteTime. */
#define T_2026 801964800
#define T_2019 581040000
#define T_2035 1085961600

static SecCertificateRef certs[9];
static const char *cert_names[9] = {
    "leaf-rsa", "ca-ec", "expired-rsa", "future-rsa",
    "nosan-cn", "multi-cn", "san-only", "desc-cn", "email-order"
};

static void
print_escaped(const char *s)
{
    for (const unsigned char *q = (const unsigned char *)s; *q; q++) {
        if (*q >= 0x20 && *q < 0x7f && *q != '%')
            putchar(*q);
        else
            printf("%%%02x", *q);
    }
}

static void
print_string(const char *tag, CFStringRef s)
{
    if (!s) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFIndex len = CFStringGetLength(s);
    CFIndex max = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    char *buf = malloc((size_t)max);
    if (buf && CFStringGetCString(s, buf, max, kCFStringEncodingUTF8)) {
        printf("%s: utf8[%zu]=", tag, strlen(buf));
        print_escaped(buf);
        putchar('\n');
    } else {
        printf("%s: <no-utf8> len=%ld\n", tag, (long)len);
    }
    free(buf);
}

static void
print_data(const char *tag, CFDataRef d)
{
    if (!d) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFIndex n = CFDataGetLength(d);
    const uint8_t *p = CFDataGetBytePtr(d);
    printf("%s: len=%ld hex=", tag, (long)n);
    for (CFIndex i = 0; i < n && i < 160; i++)
        printf("%02x", p[i]);
    if (n > 160)
        printf("...");
    putchar('\n');
}

static void
print_array(const char *tag, CFArrayRef a)
{
    if (!a) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFIndex n = CFArrayGetCount(a);
    printf("%s: count=%ld", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, i);
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            printf(" [%ld]=", (long)i);
            CFIndex len = CFStringGetLength((CFStringRef)v);
            CFIndex max = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
            char *buf = malloc((size_t)max);
            if (buf && CFStringGetCString((CFStringRef)v, buf, max, kCFStringEncodingUTF8))
                print_escaped(buf);
            else
                printf("<no-utf8>");
            free(buf);
        } else if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
            CFDictionaryRef ed = (CFDictionaryRef)v;
            printf(" [%ld]={", (long)i);
            CFStringRef lbl = (CFStringRef)CFDictionaryGetValue(ed, CFSTR("label"));
            printf("label=");
            if (lbl && CFGetTypeID(lbl) == CFStringGetTypeID()) {
                char lb[256];
                if (CFStringGetCString(lbl, lb, sizeof(lb), kCFStringEncodingUTF8))
                    print_escaped(lb);
                else
                    printf("<no-utf8>");
            } else {
                printf("-");
            }
            CFTypeRef ev = CFDictionaryGetValue(ed, CFSTR("value"));
            printf(" value=");
            if (ev && CFGetTypeID(ev) == CFStringGetTypeID()) {
                char eb[256];
                if (CFStringGetCString((CFStringRef)ev, eb, sizeof(eb), kCFStringEncodingUTF8))
                    print_escaped(eb);
                else
                    printf("<no-utf8>");
            } else if (ev && CFGetTypeID(ev) == CFDataGetTypeID()) {
                CFDataRef d = (CFDataRef)ev;
                printf("len=%ld hex=", (long)CFDataGetLength(d));
                for (CFIndex k = 0; k < CFDataGetLength(d) && k < 16; k++)
                    printf("%02x", CFDataGetBytePtr(d)[k]);
            } else if (ev) {
                printf("type%lu", (unsigned long)CFGetTypeID(ev));
            } else {
                printf("NULL");
            }
            printf("}");
        } else {
            printf(" [%ld]=type%lu", (long)i, v ? (unsigned long)CFGetTypeID(v) : 0UL);
        }
    }
    putchar('\n');
}

static void
print_cf(const char *tag, CFTypeRef v)
{
    if (!v) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        print_string(tag, (CFStringRef)v);
    } else if (t == CFDataGetTypeID()) {
        print_data(tag, (CFDataRef)v);
    } else if (t == CFNumberGetTypeID()) {
        long long n = 0;
        double d = 0;
        if (CFNumberIsFloatType((CFNumberRef)v)) {
            CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
            printf("%s: num=%.6f\n", tag, d);
        } else {
            CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n);
            printf("%s: num=%lld\n", tag, n);
        }
    } else if (t == CFBooleanGetTypeID()) {
        printf("%s: bool=%d\n", tag, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else if (t == CFDateGetTypeID()) {
        printf("%s: date=%.0f\n", tag, (double)CFDateGetAbsoluteTime((CFDateRef)v));
    } else if (t == CFArrayGetTypeID()) {
        print_array(tag, (CFArrayRef)v);
    } else if (t == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)v;
        CFIndex n = CFDictionaryGetCount(dict);
        printf("%s: dict count=%ld", tag, (long)n);
        CFStringRef keys[64];
        if (n > 64)
            n = 64;
        CFDictionaryGetKeysAndValues(dict, (const void **)keys, NULL);
        for (CFIndex i = 0; i < n; i++) {
            char kb[256];
            if (CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8))
                printf(" %s", kb);
            else
                printf(" ?");
        }
        putchar('\n');
    } else {
        printf("%s: type%lu\n", tag, (unsigned long)t);
    }
}

static void
run(const char *name, void (*fn)(void))
{
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) { sec_test_disable_ui();
        int devnull = open("/dev/null", 1);
        if (devnull >= 0)
            dup2(devnull, 2);
        fn();
        fflush(stdout);
        _exit(0);
    }
    int st = 0;
    waitpid(p, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        if (WIFSIGNALED(st))
            printf("%s: child signal %d\n", name, WTERMSIG(st));
        else
            printf("%s: child exit %d\n", name, WEXITSTATUS(st));
    }
}

static int cur;

static void
c_create(void)
{
    CFDataRef data = SecCertificateCopyData(certs[cur]);
    printf("create: nonnull=%d ", certs[cur] != NULL);
    print_data("data", data);
}

static void
c_summary(void) { print_string("summary", SecCertificateCopySubjectSummary(certs[cur])); }

static void
c_common_name(void)
{
    CFStringRef s = NULL;
    OSStatus st = SecCertificateCopyCommonName(certs[cur], &s);
    printf("common-name: status=%d ", (int)st);
    print_string("cn", s);
}

static void
c_common_names(void) { print_array("common-names", SecCertificateCopyCommonNames(certs[cur])); }

static void
c_organization(void) { print_array("organization", SecCertificateCopyOrganization(certs[cur])); }

static void
c_org_unit(void) { print_array("org-unit", SecCertificateCopyOrganizationalUnit(certs[cur])); }

static void
c_country(void) { print_array("country", SecCertificateCopyCountry(certs[cur])); }

static void
c_emails(void)
{
    CFArrayRef a = NULL;
    OSStatus st = SecCertificateCopyEmailAddresses(certs[cur], &a);
    printf("emails: status=%d ", (int)st);
    print_array("emails", a);
}

static void
c_rfc822(void) { print_array("rfc822", SecCertificateCopyRFC822Names(certs[cur])); }

static void
c_dns(void) { print_array("dns", SecCertificateCopyDNSNames(certs[cur])); }

static void
c_ip(void) { print_array("ip", SecCertificateCopyIPAddresses(certs[cur])); }

static void
c_subject(void)
{
    const CSSM_X509_NAME *n = NULL;
    OSStatus st = SecCertificateGetSubject(certs[cur], &n);
    printf("subject: status=%d ", (int)st);
    if (!n) {
        printf("NULL\n");
        return;
    }
    printf("rdns=%u\n", n->numberOfRDNs);
    for (uint32_t r = 0; r < n->numberOfRDNs; r++) {
        b84_rdn *rdn = &B84_RDNS(n)[r];
        for (uint32_t i = 0; i < rdn->numberOfPairs; i++) {
            b84_pair *p = &rdn->pairs[i];
            printf("subject: rdn=%u pair=%u oid=", r, i);
            for (uint32_t k = 0; k < p->type.Length; k++)
                printf("%02x", p->type.Data[k]);
            printf(" tag=%u value=", p->valueType);
            for (uint32_t k = 0; k < p->value.Length; k++)
                printf("%02x", p->value.Data[k]);
            putchar('\n');
        }
    }
}

static void
c_key_usage(void) { printf("key-usage: 0x%08x\n", (unsigned)SecCertificateGetKeyUsage(certs[cur])); }

static void
c_is_ca(void) { printf("is-ca: %d\n", SecCertificateIsCA(certs[cur]) ? 1 : 0); }

static void
c_self_signed(void)
{
    Boolean b = 0;
    OSStatus st = SecCertificateIsSelfSigned(certs[cur], &b);
    printf("self-signed: status=%d value=%d\n", (int)st, b ? 1 : 0);
}

static void
c_valid(void)
{
    printf("valid: t2019=%d t2026=%d t2035=%d\n",
        SecCertificateIsValid(certs[cur], T_2019) ? 1 : 0,
        SecCertificateIsValid(certs[cur], T_2026) ? 1 : 0,
        SecCertificateIsValid(certs[cur], T_2035) ? 1 : 0);
}

static void
c_dates(void)
{
    printf("dates: not-before=%.0f not-after=%.0f\n",
        (double)SecCertificateNotValidBefore(certs[cur]),
        (double)SecCertificateNotValidAfter(certs[cur]));
}

static void
c_sha1(void) { print_data("sha1", SecCertificateGetSHA1Digest(certs[cur])); }

static void
c_san_critical(void) { printf("san-critical: %d\n", SecCertificateHasCriticalSubjectAltName(certs[cur]) ? 1 : 0); }

static void
c_ext(void)
{
    static const char *oids[] = { "2.5.29.17", "2.5.29.19", "2.5.29.15" };
    for (unsigned i = 0; i < 3; i++) {
        CFStringRef oid = CFStringCreateWithCString(NULL, oids[i], kCFStringEncodingUTF8);
        DERItem *d = SecCertificateGetExtensionValue(certs[cur], oid);
        printf("ext[%s]: ", oids[i]);
        if (!d)
            printf("NULL\n");
        else {
            printf("len=%zu hex=", d->length);
            for (size_t k = 0; k < d->length && k < 80; k++)
                printf("%02x", d->data[k]);
            putchar('\n');
        }
        CFRelease(oid);
    }
}

static int key_cmp(CFTypeRef a, CFTypeRef b);

static void
c_values(void)
{
    CFDictionaryRef v = SecCertificateCopyValues(certs[cur], NULL, NULL);
    if (!v) {
        printf("values: NULL\n");
        return;
    }
    CFIndex n = CFDictionaryGetCount(v);
    CFStringRef keys[64];
    if (n > 64)
        n = 64;
    CFDictionaryGetKeysAndValues(v, (const void **)keys, NULL);
    /* insertion sort the key names for stable output */
    for (CFIndex i = 1; i < n; i++)
        for (CFIndex j = i; j > 0 && CFStringCompare(keys[j - 1], keys[j], 0) > 0; j--) {
            CFStringRef t = keys[j]; keys[j] = keys[j - 1]; keys[j - 1] = t;
        }
    printf("values: count=%ld\n", (long)n);
    for (CFIndex i = 0; i < n; i++) {
        char kb[256];
        if (!CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8))
            strcpy(kb, "?");
        CFTypeRef sub = CFDictionaryGetValue(v, keys[i]);
        if (sub && CFGetTypeID(sub) == CFDictionaryGetTypeID()) {
            CFDictionaryRef sd = (CFDictionaryRef)sub;
            CFIndex sn = CFDictionaryGetCount(sd);
            CFStringRef skeys[16];
            if (sn > 16)
                sn = 16;
            CFDictionaryGetKeysAndValues(sd, (const void **)skeys, NULL);
            for (CFIndex a = 1; a < sn; a++)
                for (CFIndex b = a; b > 0 && key_cmp(skeys[b - 1], skeys[b]) > 0; b--) {
                    CFStringRef t = skeys[b]; skeys[b] = skeys[b - 1]; skeys[b - 1] = t;
                }
            for (CFIndex a = 0; a < sn; a++) {
                char skb[128];
                if (CFGetTypeID(skeys[a]) == CFStringGetTypeID() &&
                    CFStringGetCString(skeys[a], skb, sizeof(skb), kCFStringEncodingUTF8))
                    printf("values: key=%s sub=%s ", kb, skb);
                else
                    printf("values: key=%s sub=? ", kb);
                print_cf("v", CFDictionaryGetValue(sd, skeys[a]));
            }
        } else {
            printf("values: key=%s ", kb);
            print_cf("raw", sub);
        }
    }
}

static int
key_cmp(CFTypeRef a, CFTypeRef b)
{
    if (!a || !b || CFGetTypeID(a) != CFStringGetTypeID() || CFGetTypeID(b) != CFStringGetTypeID())
        return 0;
    return (int)CFStringCompare((CFStringRef)a, (CFStringRef)b, 0);
}

static void
print_dict(const char *tag, CFDictionaryRef d)
{
    if (!d) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFIndex n = CFDictionaryGetCount(d);
    printf("%s: count=%ld\n", tag, (long)n);
    CFStringRef keys[64];
    if (n > 64)
        n = 64;
    CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
    for (CFIndex i = 1; i < n; i++)
        for (CFIndex j = i; j > 0 && key_cmp(keys[j - 1], keys[j]) > 0; j--) {
            CFStringRef t = keys[j]; keys[j] = keys[j - 1]; keys[j - 1] = t;
        }
    for (CFIndex i = 0; i < n; i++) {
        char kb[256];
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID() &&
            CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8))
            printf("%s: key=%s ", tag, kb);
        else
            printf("%s: key=? ", tag);
        print_cf("value", CFDictionaryGetValue(d, keys[i]));
    }
}

static void
c_key(void)
{
    SecKeyRef k = SecCertificateCopyKey(certs[cur]);
    printf("key: %s\n", k ? "nonnull" : "NULL");
    if (!k)
        return;
    printf("key: block=%zu\n", (size_t)SecKeyGetBlockSize(k));
    printf("key: rsa-verify=%d ec-verify=%d\n",
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256) ? 1 : 0,
        SecKeyIsAlgorithmSupported(k, kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256) ? 1 : 0);
    print_data("key-ext", SecKeyCopyExternalRepresentation(k, NULL));
    print_dict("key-attrs", SecKeyCopyAttributes(k));
}

static void
c_serial(void)
{
    CFErrorRef err = NULL;
    CFDataRef d = SecCertificateCopySerialNumberData(certs[cur], &err);
    printf("serial: err=%ld ", err ? (long)CFErrorGetCode(err) : 0L);
    print_data("serial", d);
}

static void
c_norm(void)
{
    print_data("norm-subject", SecCertificateCopyNormalizedSubjectSequence(certs[cur]));
    print_data("norm-issuer", SecCertificateCopyNormalizedIssuerSequence(certs[cur]));
}

static void
c_values_oid(void)
{
    CFStringRef oids[2] = { CFSTR("2.5.29.15"), CFSTR("2.5.29.19") };
    CFArrayRef want = CFArrayCreate(NULL, (const void **)oids, 2, &kCFTypeArrayCallBacks);
    CFDictionaryRef v = SecCertificateCopyValues(certs[cur], want, NULL);
    CFRelease(want);
    if (!v) {
        printf("values-oid: NULL\n");
        return;
    }
    CFIndex n = CFDictionaryGetCount(v);
    CFStringRef keys[64];
    if (n > 64)
        n = 64;
    CFDictionaryGetKeysAndValues(v, (const void **)keys, NULL);
    for (CFIndex i = 1; i < n; i++)
        for (CFIndex j = i; j > 0 && key_cmp(keys[j - 1], keys[j]) > 0; j--) {
            CFStringRef t = keys[j]; keys[j] = keys[j - 1]; keys[j - 1] = t;
        }
    printf("values-oid: count=%ld\n", (long)n);
    for (CFIndex i = 0; i < n; i++) {
        char kb[256];
        if (!CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8))
            strcpy(kb, "?");
        CFTypeRef sub = CFDictionaryGetValue(v, keys[i]);
        printf("values-oid: key=%s ", kb);
        if (sub && CFGetTypeID(sub) == CFDictionaryGetTypeID()) {
            CFDictionaryRef sd = (CFDictionaryRef)sub;
            print_cf("label", CFDictionaryGetValue(sd, CFSTR("label")));
            print_cf("value", CFDictionaryGetValue(sd, CFSTR("value")));
        } else {
            print_cf("raw", sub);
        }
    }
}

static void
print_trust_props(const char *tag, CFArrayRef a)
{
    if (!a) {
        printf("%s-props: NULL\n", tag);
        return;
    }
    CFIndex n = CFArrayGetCount(a);
    printf("%s-props: count=%ld\n", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, i);
        if (v && CFGetTypeID(v) == CFDictionaryGetTypeID())
            print_dict(tag, (CFDictionaryRef)v);
        else
            print_cf(tag, v);
    }
}

static void
trust_case(const char *tag, SecCertificateRef leaf, SecCertificateRef anchor)
{
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecCertificateRef one[1] = { leaf };
    CFArrayRef certs_a = CFArrayCreate(NULL, (const void **)one, 1, &kCFTypeArrayCallBacks);
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs_a, pol, &trust);
    printf("%s: create=%d nonnull=%d\n", tag, (int)st, trust ? 1 : 0);
    CFRelease(certs_a);
    CFRelease(pol);
    if (!trust)
        return;
    if (anchor) {
        SecCertificateRef a1[1] = { anchor };
        CFArrayRef anchors = CFArrayCreate(NULL, (const void **)a1, 1, &kCFTypeArrayCallBacks);
        OSStatus as = SecTrustSetAnchorCertificates(trust, anchors);
        OSStatus ao = SecTrustSetAnchorCertificatesOnly(trust, true);
        printf("%s: anchor-set=%d only=%d\n", tag, (int)as, (int)ao);
        CFRelease(anchors);
    }
    printf("%s: count=%ld\n", tag, (long)SecTrustGetCertificateCount(trust));
    CFArrayRef chain = SecTrustCopyCertificateChain(trust);
    printf("%s: chain-count=%ld\n", tag, chain ? (long)CFArrayGetCount(chain) : -1L);
    print_trust_props(tag, SecTrustCopyProperties(trust));
    CFArrayRef pols = NULL;
    OSStatus ps = SecTrustCopyPolicies(trust, &pols);
    printf("%s: policies=%d count=%ld\n", tag, (int)ps, pols ? (long)CFArrayGetCount(pols) : -1L);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(trust, &err);
    printf("%s: eval=%d err=%ld\n", tag, ok ? 1 : 0, err ? (long)CFErrorGetCode(err) : 0L);
    print_string("trust-err-domain", err ? CFErrorGetDomain(err) : NULL);
}

static void g_trust_mismatch(void) { trust_case("trust-mismatch", certs[0], certs[1]); }
static void g_trust_self(void) { trust_case("trust-self", certs[1], certs[1]); }

static void
g_policy(void)
{
    printf("policy: typeid=%d\n", SecPolicyGetTypeID() != 0 ? 1 : 0);
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    printf("policy-basic: %s\n", basic ? "nonnull" : "NULL");
    if (basic)
        print_dict("policy-basic-props", SecPolicyCopyProperties(basic));
    SecPolicyRef ssl = SecPolicyCreateSSL(true, CFSTR("example.com"));
    printf("policy-ssl: %s\n", ssl ? "nonnull" : "NULL");
    if (ssl)
        print_dict("policy-ssl-props", SecPolicyCopyProperties(ssl));
    SecPolicyRef ssl0 = SecPolicyCreateSSL(false, NULL);
    printf("policy-ssl-null: %s\n", ssl0 ? "nonnull" : "NULL");
    if (ssl0)
        print_dict("policy-ssl-null-props", SecPolicyCopyProperties(ssl0));
    SecPolicyRef oid = SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.1"));
    printf("policy-oid: %s\n", oid ? "nonnull" : "NULL");
    if (oid)
        print_dict("policy-oid-props", SecPolicyCopyProperties(oid));
}

static void
g_base64(void)
{
    uint8_t in[64];
    for (int i = 0; i < 64; i++)
        in[i] = (uint8_t)(i * 4 + 1);
    char buf[512];
    size_t need = SecBase64Encode(in, sizeof(in), NULL, 0);
    size_t n = SecBase64Encode(in, sizeof(in), buf, sizeof(buf));
    printf("base64: need=%zu n=%zu out=%.*s\n", need, n, (int)n, buf);
    uint32_t rc = 0;
    n = SecBase64Encode2(in, sizeof(in), buf, sizeof(buf), B90_B64_LINE_USE_PARAM, 64, &rc);
    printf("base64-line64: n=%zu rc=%u out=%.*s\n", n, rc, (int)n, buf);
    rc = 0;
    n = SecBase64Encode2(in, sizeof(in), buf, sizeof(buf), B90_B64_LINE_76, 0, &rc);
    printf("base64-line76: n=%zu rc=%u out=%.*s\n", n, rc, (int)n, buf);
    uint8_t out[128];
    size_t dn = SecBase64Decode(buf, n, out, sizeof(out));
    printf("base64-decode: n=%zu match=%d\n", dn,
        dn == sizeof(in) && memcmp(out, in, sizeof(in)) == 0 ? 1 : 0);
    static const char junk[] = "QQ==! Q= =";
    const char *bad = NULL;
    rc = 0;
    dn = SecBase64Decode2(junk, strlen(junk), out, sizeof(out), B90_B64_STOP_ON_BAD_CHAR, &bad, &rc);
    printf("base64-junk: n=%zu rc=%u bad=%ld hex=", dn, rc, bad ? (long)(bad - junk) : -1L);
    for (size_t i = 0; i < dn && i < 16; i++)
        printf("%02x", out[i]);
    putchar('\n');
    static const struct { const char *in; unsigned flags; } badcases[] = {
        { "QQ==!", 0x0100 }, { "QQ==!", 0x0200 }, { "QQ==!", 0x0400 }, { "QQ==!", 0x0300 },
        { "QUJD!", 0x0300 }, { "Q!UJD", 0x0300 }, { "QQ= =", 0x0300 }, { "QUJD", 0x0300 },
        { "QQ==!QUJD", 0x0300 }, { "QQ==!QUJD", 0x0000 }, { "QQ== =", 0x0300 },
        { "QUJD!", 0x0000 }, { "QUJD!", 0x0100 }, { "QUJD!", 0x0200 }, { "QUJD!", 0x0400 },
        { "Q!UJD", 0x0000 }, { "QQ= =", 0x0000 }, { "QQ= =", 0x0200 }, { "QQ= =", 0x0400 },
        { "QQ=", 0x0000 }, { "QQ", 0x0000 }, { "QUJ", 0x0000 },
    };
    for (unsigned bi = 0; bi < sizeof(badcases) / sizeof(badcases[0]); bi++) {
        const char *in = badcases[bi].in;
        const char *bc = NULL;
        rc = 0;
        memset(out, 0, sizeof(out));
        dn = SecBase64Decode2(in, strlen(in), out, sizeof(out), badcases[bi].flags, &bc, &rc);
        printf("base64-bad[%s,%x]: n=%zu rc=%u bad=%ld hex=", in, badcases[bi].flags, dn, rc,
            bc ? (long)(bc - in) : -1L);
        for (size_t i = 0; i < dn && i < 16; i++)
            printf("%02x", out[i]);
        putchar('\n');
    }
}

static void
g_random(void)
{
    static const uint8_t zero[32];
    uint8_t a[32], b[32];
    memset(a, 0, sizeof(a));
    memset(b, 0, sizeof(b));
    int r1 = SecRandomCopyBytes(kSecRandomDefault, sizeof(a), a);
    int r2 = SecRandomCopyBytes(kSecRandomDefault, sizeof(b), b);
    printf("random: status=%d,%d nonzero=%d,%d differ=%d\n", r1, r2,
        memcmp(a, zero, sizeof(a)) != 0 ? 1 : 0,
        memcmp(b, zero, sizeof(b)) != 0 ? 1 : 0,
        memcmp(a, b, sizeof(a)) != 0 ? 1 : 0);
}

static void
g_transform(void)
{
    UInt8 bytes[10] = { 'h', 'e', 'l', 'l', 'o', ' ', 'e', 'd', 'e', 'n' };
    CFDataRef in = CFDataCreate(NULL, bytes, sizeof(bytes));
    SecTransformRef dg = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    printf("transform-digest: %s\n", dg ? "nonnull" : "NULL");
    if (dg) {
        SecTransformSetAttribute(dg, kSecTransformInputAttributeName, in, NULL);
        print_data("digest-sha256", (CFDataRef)SecTransformExecute(dg, NULL));
    }
    SecTransformRef enc = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    printf("transform-encode: %s\n", enc ? "nonnull" : "NULL");
    if (enc) {
        SecTransformSetAttribute(enc, kSecTransformInputAttributeName, in, NULL);
        print_cf("encode-b64", SecTransformExecute(enc, NULL));
    }
    CFDataRef b64 = CFDataCreate(NULL, (const UInt8 *)"aGVsbG8gZWRlbg==", 16);
    SecTransformRef dec = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
    printf("transform-decode: %s\n", dec ? "nonnull" : "NULL");
    if (dec) {
        SecTransformSetAttribute(dec, kSecTransformInputAttributeName, b64, NULL);
        print_data("decode-b64", (CFDataRef)SecTransformExecute(dec, NULL));
    }
}

static void
g_type_ids(void)
{
    printf("type-ids: cert=%d key=%d policy=%d trust=%d identity=%d\n",
        SecCertificateGetTypeID() != 0 ? 1 : 0,
        SecKeyGetTypeID() != 0 ? 1 : 0,
        SecPolicyGetTypeID() != 0 ? 1 : 0,
        SecTrustGetTypeID() != 0 ? 1 : 0,
        SecIdentityGetTypeID() != 0 ? 1 : 0);
}

static SecCertificateRef
make(const uint8_t *der, size_t len)
{
    CFDataRef d = CFDataCreate(NULL, der, (CFIndex)len);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}

static void
g_create_null(void)
{
    SecCertificateRef c = SecCertificateCreateWithData(NULL, NULL);
    printf("create-null: %s\n", c ? "nonnull" : "NULL");
}

static void
g_create_garbage(void)
{
    uint8_t junk[64];
    memset(junk, 0xaa, sizeof(junk));
    SecCertificateRef c = make(junk, sizeof(junk));
    printf("create-garbage: %s\n", c ? "nonnull" : "NULL");
}

static void
g_create_truncated(void)
{
    SecCertificateRef c = make(cert_leaf_rsa, cert_leaf_rsa_len - 30);
    printf("create-truncated: %s\n", c ? "nonnull" : "NULL");
}

static void
g_type_id(void)
{
    printf("type-id: %d\n", SecCertificateGetTypeID() != 0 ? 1 : 0);
}

static void g_null_summary(void) { printf("null-summary: %s\n", SecCertificateCopySubjectSummary(NULL) ? "nonnull" : "NULL"); }
static void g_null_cn(void) { CFStringRef s = NULL; printf("null-cn: status=%d value=%s\n", (int)SecCertificateCopyCommonName(NULL, &s), s ? "nonnull" : "NULL"); }
static void g_null_emails(void) { CFArrayRef a = NULL; printf("null-emails: status=%d value=%s\n", (int)SecCertificateCopyEmailAddresses(NULL, &a), a ? "nonnull" : "NULL"); }
static void g_null_dns(void) { printf("null-dns: %s\n", SecCertificateCopyDNSNames(NULL) ? "nonnull" : "NULL"); }
static void g_null_subject(void) { const CSSM_X509_NAME *n = NULL; printf("null-subject: status=%d value=%s\n", (int)SecCertificateGetSubject(NULL, &n), n ? "nonnull" : "NULL"); }
static void g_null_values(void) { printf("null-values: %s\n", SecCertificateCopyValues(NULL, NULL, NULL) ? "nonnull" : "NULL"); }

int
main(void)
{ 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    certs[2] = make(cert_expired_rsa, cert_expired_rsa_len);
    certs[3] = make(cert_future_rsa, cert_future_rsa_len);
    certs[4] = make(cert_nosan_cn, cert_nosan_cn_len);
    certs[5] = make(cert_multi_cn, cert_multi_cn_len);
    certs[6] = make(cert_san_only, cert_san_only_len);
    certs[7] = make(cert_desc_cn, cert_desc_cn_len);
    certs[8] = make(cert_email_order, cert_email_order_len);

    static void (*ops[])(void) = {
        c_create, c_summary, c_common_name, c_common_names, c_organization,
        c_org_unit, c_country, c_emails, c_rfc822, c_dns, c_ip, c_subject,
        c_key_usage, c_is_ca, c_self_signed, c_valid, c_dates, c_sha1,
        c_san_critical, c_ext, c_values, c_key, c_serial, c_norm, c_values_oid
    };
    static const char *op_names[] = {
        "create", "summary", "common-name", "common-names", "organization",
        "org-unit", "country", "emails", "rfc822", "dns", "ip", "subject",
        "key-usage", "is-ca", "self-signed", "valid", "dates", "sha1",
        "san-critical", "ext", "values", "key", "serial", "norm", "values-oid"
    };
    for (cur = 0; cur < 9; cur++) {
        for (unsigned o = 0; o < sizeof(ops) / sizeof(ops[0]); o++) {
            char name[64];
            snprintf(name, sizeof(name), "%s/%s", cert_names[cur], op_names[o]);
            run(name, ops[o]);
        }
    }
    run("global/create-null", g_create_null);
    run("global/create-garbage", g_create_garbage);
    run("global/create-truncated", g_create_truncated);
    run("global/type-id", g_type_id);
    run("global/null-summary", g_null_summary);
    run("global/null-cn", g_null_cn);
    run("global/null-emails", g_null_emails);
    run("global/null-dns", g_null_dns);
    run("global/null-subject", g_null_subject);
    run("global/null-values", g_null_values);
    run("global/type-ids", g_type_ids);
    run("global/policy", g_policy);
    run("global/trust-mismatch", g_trust_mismatch);
    run("global/trust-self", g_trust_self);
    run("global/base64", g_base64);
    run("global/random", g_random);
    run("global/transform", g_transform);
    return 0;
}
