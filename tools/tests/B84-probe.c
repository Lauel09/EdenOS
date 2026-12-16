// SPDX-License-Identifier: MPL-2.0
/* B84 probe: SecCertificate* accessors, one forked child per case so a host
 * crash or an Eden stub only fails that case. The fixtures are self-signed
 * DER certificates with fixed validity windows (B84-certs.h). Every printed
 * value is deterministic: strings are UTF-8 hex-escaped, DER is hex, times
 * are CFAbsoluteTime integers, dictionaries are key-sorted. Host golden:
 * tools/tests/B84-probe.host.txt (two identical runs). */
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
        printf("values: key=%s ", kb);
        if (sub && CFGetTypeID(sub) == CFDictionaryGetTypeID())
            print_cf("value", CFDictionaryGetValue((CFDictionaryRef)sub, CFSTR("value")));
        else
            print_cf("raw", sub);
    }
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

static void
g_null_calls(void)
{
    CFStringRef s = NULL;
    CFArrayRef a = NULL;
    const CSSM_X509_NAME *n = NULL;
    printf("null-summary: %s\n", SecCertificateCopySubjectSummary(NULL) ? "nonnull" : "NULL");
    printf("null-cn: status=%d value=%s\n", (int)SecCertificateCopyCommonName(NULL, &s), s ? "nonnull" : "NULL");
    printf("null-emails: status=%d value=%s\n", (int)SecCertificateCopyEmailAddresses(NULL, &a), a ? "nonnull" : "NULL");
    printf("null-dns: %s\n", SecCertificateCopyDNSNames(NULL) ? "nonnull" : "NULL");
    printf("null-subject: status=%d value=%s\n", (int)SecCertificateGetSubject(NULL, &n), n ? "nonnull" : "NULL");
    s = NULL;
    printf("null-values: %s\n", SecCertificateCopyValues(NULL, NULL, NULL) ? "nonnull" : "NULL");
}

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
        c_san_critical, c_ext, c_values
    };
    static const char *op_names[] = {
        "create", "summary", "common-name", "common-names", "organization",
        "org-unit", "country", "emails", "rfc822", "dns", "ip", "subject",
        "key-usage", "is-ca", "self-signed", "valid", "dates", "sha1",
        "san-critical", "ext", "values"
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
    run("global/null-calls", g_null_calls);
    return 0;
}
