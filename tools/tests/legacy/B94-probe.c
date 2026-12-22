// SPDX-License-Identifier: MPL-2.0
/* B94 probe: Security breadth survey (successor of B93), one forked child per
 * case so a host crash or an Eden stub only fails that case. Keeps the B93
 * sections (EC key properties/import, certificate normalized content, policy
 * creators, code requirement parsing, HMAC transforms, ASN.1 template
 * encode/decode, the errSec* message table, OID string conversion, an
 * extension matrix, certificate-key algorithm support, access-control flags)
 * and adds: certificate value/extension parsing, policy search lists, digest
 * and base64 transform edges, key attribute and import edges, and
 * SecCode/SecStaticCode signature reading of an embedded
 * ad-hoc signed fixture (validity is reported, never enforced). Fixtures are
 * the B84 self-signed DER certificates and B94-codesig.h. Every printed value
 * is deterministic: strings are UTF-8 hex-escaped, DER is hex, dictionaries
 * are key-sorted. Host golden: tools/tests/B94-probe.host.txt (two identical
 * runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H) && __has_include(<Security/SecAsn1Coder.h>)
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <zlib.h>

#include "B84-certs.h"
#include "B93-errs.h"
#include "B94-codesig.h"

/* SPI exported by the host Security framework; see Frameworks/Security/eden. */
extern DERItem *SecCertificateGetExtensionValue(SecCertificateRef, CFTypeRef);
extern CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef);
extern CFDataRef SecAccessControlCopyData(SecAccessControlRef);
extern bool SecCertificateIsOidString(CFStringRef);
extern CFDataRef SecCertificateCreateOidDataFromString(CFAllocatorRef, CFStringRef);
extern CFStringRef SecPolicyGetName(SecPolicyRef);
extern CFStringRef SecPolicyGetOidString(SecPolicyRef);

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

static void print_cf(const char *tag, CFTypeRef v);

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
        CFArrayRef a = (CFArrayRef)v;
        printf("%s: array count=%ld", tag, (long)CFArrayGetCount(a));
        for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 16; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex(a, i);
            if (e && CFGetTypeID(e) == CFStringGetTypeID()) {
                char b[128];
                if (CFStringGetCString((CFStringRef)e, b, sizeof(b), kCFStringEncodingUTF8)) {
                    putchar(' ');
                    print_escaped(b);
                    continue;
                }
            }
            printf(" type%lu", e ? (unsigned long)CFGetTypeID(e) : 0UL);
        }
        putchar('\n');
    } else if (t == CFDictionaryGetTypeID()) {
        print_dict(tag, (CFDictionaryRef)v);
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
        if (devnull >= 0 && !getenv("B93_DEBUG_STDERR"))
            dup2(devnull, 2);
        fn();
        fflush(stdout);
        _exit(0);
    }
    int st = 0;
    /* A case that never returns must not take the whole probe down: wait up
       to 12s, then kill it so the remaining cases still report. */
    int ticks = 0;
    pid_t w;
    while ((w = waitpid(p, &st, WNOHANG)) == 0 && ticks < 120) {
        usleep(100000);
        ticks++;
    }
    if (w == 0) {
        kill(p, SIGKILL);
        waitpid(p, &st, 0);
        printf("%s: child timeout\n", name);
        return;
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        if (WIFSIGNALED(st))
            printf("%s: child signal %d\n", name, WTERMSIG(st));
        else
            printf("%s: child exit %d\n", name, WEXITSTATUS(st));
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

static CFStringRef
str(const char *s)
{
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}

/* ---- EC keys from the EC CA certificate ---- */

static void
k_ec_key(void)
{
    SecKeyRef k = SecCertificateCopyKey(certs[1]);
    printf("ec-key: %s\n", k ? "nonnull" : "NULL");
    if (!k)
        return;
    printf("ec-key: block=%zu\n", (size_t)SecKeyGetBlockSize(k));
    print_dict("ec-key-attrs", SecKeyCopyAttributes(k));
    print_data("ec-key-ext", SecKeyCopyExternalRepresentation(k, NULL));
    SecKeyRef pub = SecKeyCopyPublicKey(k);
    printf("ec-key-pub: %s\n", pub ? "nonnull" : "NULL");
    if (pub) {
        print_data("ec-key-pub-ext", SecKeyCopyExternalRepresentation(pub, NULL));
        print_dict("ec-key-pub-attrs", SecKeyCopyAttributes(pub));
    }
    const struct {
        const char *tag; SecKeyOperationType op; SecKeyAlgorithm alg;
    } algs[] = {
        { "verify-ecdsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256 },
        { "verify-ecdsa384", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA384 },
        { "sign-ecdsa256", kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256 },
        { "verify-rsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 },
        { "encrypt-rsa", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1 },
        { "keyexchange-ecdh", kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard },
    };
    for (unsigned i = 0; i < sizeof(algs) / sizeof(algs[0]); i++)
        printf("ec-key-alg[%s]: %d\n", algs[i].tag,
            SecKeyIsAlgorithmSupported(k, algs[i].op, algs[i].alg) ? 1 : 0);
    if (pub)
        CFRelease(pub);
    CFRelease(k);
}

static void
k_ec_import(void)
{
    SecKeyRef k = SecCertificateCopyKey(certs[1]);
    if (!k) {
        printf("ec-import: no-cert-key\n");
        return;
    }
    CFDataRef ext = SecKeyCopyExternalRepresentation(k, NULL);
    CFRelease(k);
    printf("ec-import-src: len=%ld\n", ext ? (long)CFDataGetLength(ext) : -1L);
    if (!ext)
        return;
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
    CFDictionarySetValue(attrs, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    CFErrorRef e = NULL;
    SecKeyRef k2 = SecKeyCreateWithData(ext, attrs, &e);
    printf("ec-import: %s err=%ld block=%zu\n", k2 ? "nonnull" : "NULL",
        e ? (long)CFErrorGetCode(e) : 0L, k2 ? (size_t)SecKeyGetBlockSize(k2) : 0);
    if (e)
        CFRelease(e);
    if (k2) {
        CFDataRef ext2 = SecKeyCopyExternalRepresentation(k2, NULL);
        printf("ec-import-roundtrip: match=%d\n", ext2 && CFEqual(ext, ext2) ? 1 : 0);
        if (ext2)
            CFRelease(ext2);
        CFRelease(k2);
    }
    CFRelease(attrs);
    CFRelease(ext);
}

/* ---- certificate normalized content ---- */

static void
n_norm_content(void)
{
    for (int i = 0; i < 9; i++) {
        printf("norm[%s]:\n", cert_names[i]);
        print_data("norm-issuer", SecCertificateCopyNormalizedIssuerContent(certs[i], NULL));
        print_data("norm-subject", SecCertificateCopyNormalizedSubjectContent(certs[i], NULL));
    }
}

/* ---- policy creators ---- */

static void
p_one(const char *tag, SecPolicyRef p)
{
    printf("policy[%s]: %s\n", tag, p ? "nonnull" : "NULL");
    if (!p)
        return;
    print_string("name", SecPolicyGetName(p));
    print_string("oid", SecPolicyGetOidString(p));
    print_dict("props", SecPolicyCopyProperties(p));
    CFRelease(p);
}

static void
p_policy_creators(void)
{
    p_one("ssl-server", SecPolicyCreateSSL(true, CFSTR("example.com")));
    p_one("ssl-client", SecPolicyCreateSSL(false, NULL));
    p_one("ssl-wildcard", SecPolicyCreateSSL(true, CFSTR("*.example.com")));
    p_one("ssl-empty-host", SecPolicyCreateSSL(true, CFSTR("")));
    static const CFOptionFlags revs[] = { 0, 1, 2, 4, 8, 16, 3, 15 };
    for (unsigned i = 0; i < sizeof(revs) / sizeof(revs[0]); i++) {
        char tag[32];
        snprintf(tag, sizeof(tag), "rev-%llu", (unsigned long long)revs[i]);
        p_one(tag, SecPolicyCreateRevocation(revs[i]));
    }
    p_one("oid-basic", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.1")));
    p_one("oid-ssl", SecPolicyCreateWithOID(CFSTR("1.2.840.113635.100.1.3")));
    p_one("oid-pkix", SecPolicyCreateWithOID(CFSTR("2.5.29.32")));
    p_one("props-basic", SecPolicyCreateWithProperties(kSecPolicyAppleX509Basic, NULL));
    p_one("props-ssl", SecPolicyCreateWithProperties(kSecPolicyAppleSSL, NULL));
    p_one("props-rev", SecPolicyCreateWithProperties(kSecPolicyAppleRevocation, NULL));
    p_one("props-mas", SecPolicyCreateWithProperties(kSecPolicyMacAppStoreReceipt, NULL));
}

/* ---- code requirement parsing ---- */

static void
r_requirement(void)
{
    static const char *reqs[] = {
        "identifier \"com.eden.test\"",
        "anchor apple generic",
        "certificate leaf[subject.CN] = \"Test\"",
        "info[CFBundleIdentifier] = \"x\" and anchor apple",
        "identifier \"x\" or anchor trusted",
        "notarized",
        "anchor apple generic and certificate 1[field.1.2.840.113635.100.6.2.6] exists",
        "cdhash H\"0123456789abcdef0123456789abcdef01234567\"",
        "garbage",
        "",
        "identifier",
        "anchor",
        "identifier \"x\" and",
    };
    for (unsigned i = 0; i < sizeof(reqs) / sizeof(reqs[0]); i++) {
        CFStringRef s = str(reqs[i]);
        SecRequirementRef req = NULL;
        OSStatus st = SecRequirementCreateWithString(s, 0, &req);
        printf("req[%s]: status=%d nonnull=%d\n", reqs[i], (int)st, req ? 1 : 0);
        CFRelease(s);
        if (!req)
            continue;
        CFStringRef rs = NULL;
        OSStatus sst = SecRequirementCopyString(req, 0, &rs);
        printf("req-str-status: %d\n", (int)sst);
        print_string("req-str", rs);
        if (rs)
            CFRelease(rs);
        CFDataRef rd = NULL;
        sst = SecRequirementCopyData(req, 0, &rd);
        printf("req-data-status: %d\n", (int)sst);
        print_data("req-data", rd);
        if (rd)
            CFRelease(rd);
        CFRelease(req);
    }
}

/* ---- HMAC and AES transforms ---- */

static void
h_hmac(void)
{
    static const uint8_t key[16] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
    };
    static const uint8_t msg[32] = {
        'e', 'd', 'e', 'n', ' ', 'h', 'm', 'a', 'c', ' ', 'b', '9', '3', ' ', 'm', 's',
        'g', ' ', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd'
    };
    const struct { const char *tag; CFStringRef type; CFIndex len; } cases[] = {
        { "hmac-md5", kSecDigestHMACMD5, 0 },
        { "hmac-sha1", kSecDigestHMACSHA1, 0 },
        { "hmac-sha256", kSecDigestHMACSHA2, 256 },
        { "hmac-sha384", kSecDigestHMACSHA2, 384 },
    };
    CFDataRef kd = CFDataCreate(NULL, key, sizeof(key));
    CFDataRef md = CFDataCreate(NULL, msg, sizeof(msg));
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SecTransformRef t = SecDigestTransformCreate(cases[i].type, cases[i].len, NULL);
        printf("%s: %s\n", cases[i].tag, t ? "nonnull" : "NULL");
        if (!t)
            continue;
        SecTransformSetAttribute(t, kSecDigestHMACKeyAttribute, kd, NULL);
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, md, NULL);
        CFTypeRef r = SecTransformExecute(t, NULL);
        print_data(cases[i].tag, (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(t);
    }
    CFRelease(kd);
    CFRelease(md);
}


/* ---- ASN.1 template encode/decode ---- */

static void
a_asn1(void)
{
    static const uint8_t oid_der[] = {
        0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x05
    };
    static const uint8_t int_der[] = { 0x02, 0x03, 0x01, 0x00, 0x01 };
    static const uint8_t ia5_der[] = { 0x16, 0x05, 'e', 'd', 'e', 'n', '1' };
    SecAsn1CoderRef c = NULL;
    OSStatus st = SecAsn1CoderCreate(&c);
    printf("asn1-create: status=%d nonnull=%d\n", (int)st, c ? 1 : 0);
    if (!c)
        return;
    struct { const char *tag; const uint8_t *der; size_t len; const SecAsn1Template *tpl; } dec[] = {
        { "oid", oid_der, sizeof(oid_der), kSecAsn1ObjectIDTemplate },
        { "int", int_der, sizeof(int_der), kSecAsn1IntegerTemplate },
        { "ia5", ia5_der, sizeof(ia5_der), kSecAsn1IA5StringTemplate },
    };
    for (unsigned i = 0; i < sizeof(dec) / sizeof(dec[0]); i++) {
        SecAsn1Item it = { 0, NULL };
        st = SecAsn1Decode(c, dec[i].der, dec[i].len, dec[i].tpl, &it);
        printf("asn1-decode[%s]: status=%d len=%u hex=", dec[i].tag, (int)st, (unsigned)it.Length);
        for (uint32_t k = 0; k < it.Length && k < 24; k++)
            printf("%02x", it.Data[k]);
        putchar('\n');
        SecAsn1Item out = { 0, NULL };
        st = SecAsn1EncodeItem(c, &it, dec[i].tpl, &out);
        printf("asn1-encode[%s]: status=%d len=%u hex=", dec[i].tag, (int)st, (unsigned)out.Length);
        for (uint32_t k = 0; k < out.Length && k < 24; k++)
            printf("%02x", out.Data[k]);
        putchar('\n');
    }
    st = SecAsn1CoderRelease(c);
    printf("asn1-release: status=%d\n", (int)st);
}

/* ---- full error string table ---- */

static void
e_errors(void)
{
    for (unsigned i = 0; i < sizeof(b93_errs) / sizeof(b93_errs[0]); i++) {
        CFStringRef s = SecCopyErrorMessageString(b93_errs[i].code, NULL);
        printf("err[%s]: ", b93_errs[i].name);
        print_string("msg", s);
        if (s)
            CFRelease(s);
    }
}

/* ---- OID strings ---- */

static void
o_oid_strings(void)
{
    static const char *oids[] = {
        "1.2.840.113635.100.1.1", "1.2.840.113635.100.1.2", "1.2.840.113635.100.1.3",
        "1.2.840.113635.100.2.1", "1.2.840.113635.100.6.1.13", "1.2.840.113635.100.6.2.1",
        "1.2.840.113549.1.1.1", "1.2.840.113549.1.1.5", "1.2.840.113549.1.1.11",
        "1.2.840.113549.1.9.1", "1.2.840.10045.2.1", "1.2.840.10045.4.3.2",
        "2.5.29.14", "2.5.29.15", "2.5.29.17", "2.5.29.19", "2.5.29.31",
        "2.5.29.32", "2.5.29.35", "2.5.29.37", "2.5.4.3", "2.5.4.6",
        "2.5.4.10", "2.5.4.11", "1.3.6.1.5.5.7.1.1", "1.3.6.1.4.1.11129.2.4.2",
        "0.9.2342.19200300.100.1.25", "1.2.3.4.5.6.7.8.9", "2.16.840.1.101.3.4.2.1",
        "1", "1.2", "1.2.3", "2.999.1", "1..2", "1.2.", ".1", "abc",
        "1.2.840.113635.100", "1.2.840.113635.100.6", "3.0.1"
    };
    for (unsigned i = 0; i < sizeof(oids) / sizeof(oids[0]); i++) {
        CFStringRef s = str(oids[i]);
        printf("oid[%s]: is=%d ", oids[i], SecCertificateIsOidString(s) ? 1 : 0);
        print_data("data", SecCertificateCreateOidDataFromString(NULL, s));
        CFRelease(s);
    }
}

/* ---- extension matrix ---- */

static void
x_ext_matrix(void)
{
    static const char *oids[] = {
        "2.5.29.14", "2.5.29.15", "2.5.29.17", "2.5.29.19", "2.5.29.31",
        "2.5.29.32", "2.5.29.35", "2.5.29.37", "1.3.6.1.5.5.7.1.1"
    };
    static const int which[] = { 0, 1, 4 };
    for (unsigned c = 0; c < sizeof(which) / sizeof(which[0]); c++) {
        printf("ext-cert[%s]:\n", cert_names[which[c]]);
        for (unsigned i = 0; i < sizeof(oids) / sizeof(oids[0]); i++) {
            CFStringRef oid = str(oids[i]);
            DERItem *d = SecCertificateGetExtensionValue(certs[which[c]], oid);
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
}

/* ---- algorithm support matrix over certificate keys ---- */

static void
k_alg_matrix(void)
{
    const struct {
        const char *tag; SecKeyOperationType op; SecKeyAlgorithm alg;
    } algs[] = {
        { "verify-rsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 },
        { "verify-rsa1", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1 },
        { "encrypt-rsa", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1 },
        { "verify-ecdsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256 },
        { "verify-ecdsa384", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA384 },
        { "keyexchange-ecdh", kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard },
        { "sign-rsa256", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 },
        { "decrypt-rsa", kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1 },
    };
    for (int i = 0; i < 9; i++) {
        SecKeyRef k = SecCertificateCopyKey(certs[i]);
        printf("alg-cert[%s]: %s", cert_names[i], k ? "nonnull" : "NULL");
        if (k) {
            for (unsigned a = 0; a < sizeof(algs) / sizeof(algs[0]); a++)
                printf(" %s=%d", algs[a].tag,
                    SecKeyIsAlgorithmSupported(k, algs[a].op, algs[a].alg) ? 1 : 0);
            CFRelease(k);
        }
        putchar('\n');
    }
}

/* ---- password key derivation ---- */


/* ---- access control flag combinations ---- */

static void
g_access_more(void)
{
    static const struct { const char *tag; SecAccessControlCreateFlags flags; } cases[] = {
        { "app-password", kSecAccessControlApplicationPassword },
        { "device-passcode", kSecAccessControlDevicePasscode },
        { "watch", kSecAccessControlCompanion },
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFErrorRef e = NULL;
        SecAccessControlRef a = SecAccessControlCreateWithFlags(NULL,
            kSecAttrAccessibleWhenUnlocked, cases[i].flags, &e);
        printf("access2[%s]: %s err=%ld\n", cases[i].tag, a ? "nonnull" : "NULL",
            e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        if (!a)
            continue;
        print_dict("access2-constraints", SecAccessControlGetConstraints(a));
        print_data("access2-data", SecAccessControlCopyData(a));
        CFRelease(a);
    }
}

/* ---- certificate value / extension parsing ---- */

static void
x_cert_values(void)
{
    static const int which[] = { 0, 1, 8 };
    for (unsigned c = 0; c < sizeof(which) / sizeof(which[0]); c++) {
        printf("values-cert[%s]:\n", cert_names[which[c]]);
        CFErrorRef e = NULL;
        CFDictionaryRef d = SecCertificateCopyValues(certs[which[c]], NULL, &e);
        printf("values-status: %s err=%ld\n", d ? "nonnull" : "NULL",
            e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        if (!d)
            continue;
        print_dict("values", d);
        CFRelease(d);
    }
}

/* ---- policy search lists ---- */

static void
p_policy_search(void)
{
    static const char *oids[] = {
        "1.2.840.113635.100.1.1", "1.2.840.113635.100.1.3",
        "2.5.29.32", "1.2.840.113635.100.1.19",
        "1.2", "1.3.1", "1", "1.2.840.113635.100.1"
    };
    for (unsigned i = 0; i < sizeof(oids) / sizeof(oids[0]); i++) {
        CFStringRef s = str(oids[i]);
        CFDataRef d = SecCertificateCreateOidDataFromString(NULL, s);
        CSSM_OID oid = { 0, NULL };
        if (d) {
            oid.Length = (unsigned)CFDataGetLength(d);
            oid.Data = (uint8_t *)CFDataGetBytePtr(d);
        }
        printf("search[%s]: oidlen=%u\n", oids[i], (unsigned)oid.Length);
        SecPolicySearchRef search = NULL;
        OSStatus st = SecPolicySearchCreate(CSSM_CERT_X_509v3, &oid, NULL, &search);
        printf("search-create: status=%d nonnull=%d\n", (int)st, search ? 1 : 0);
        for (int n = 0; search && n < 6; n++) {
            SecPolicyRef p = NULL;
            st = SecPolicySearchCopyNext(search, &p);
            printf("search-next[%d]: status=%d nonnull=%d\n", n, (int)st, p ? 1 : 0);
            if (!p)
                break;
            print_string("search-name", SecPolicyGetName(p));
            print_string("search-oid", SecPolicyGetOidString(p));
            print_dict("search-props", SecPolicyCopyProperties(p));
            CFRelease(p);
        }
        if (search)
            CFRelease(search);
        if (d)
            CFRelease(d);
        CFRelease(s);
    }
}

/* ---- transform edges ---- */

static uint8_t t_msg[64];

static void
t_digest(const char *tag, CFStringRef type, CFIndex len, CFIndex keyLen)
{
    SecTransformRef t = SecDigestTransformCreate(type, len, NULL);
    printf("tx[%s]: %s\n", tag, t ? "nonnull" : "NULL");
    if (!t)
        return;
    if (keyLen >= 0) {
        CFDataRef k = CFDataCreate(NULL, t_msg, keyLen);
        printf("tx-key[%s]: set=%d\n", tag,
            SecTransformSetAttribute(t, kSecDigestHMACKeyAttribute, k, NULL) ? 1 : 0);
        CFRelease(k);
    }
    CFDataRef m = CFDataCreate(NULL, t_msg, sizeof(t_msg));
    printf("tx-input[%s]: set=%d\n", tag,
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, m, NULL) ? 1 : 0);
    CFRelease(m);
    CFErrorRef e = NULL;
    CFTypeRef r = SecTransformExecute(t, &e);
    printf("tx-exec[%s]: %s err=%ld\n", tag, r ? "nonnull" : "NULL",
        e ? (long)CFErrorGetCode(e) : 0L);
    print_data(tag, (CFDataRef)r);
    if (e)
        CFRelease(e);
    if (r)
        CFRelease(r);
    CFRelease(t);
}

static void
t_transforms(void)
{
    for (unsigned i = 0; i < sizeof(t_msg); i++)
        t_msg[i] = (uint8_t)(i * 7 + 1);
    t_digest("md5", kSecDigestMD5, 0, -1);
    t_digest("sha1", kSecDigestSHA1, 0, -1);
    t_digest("sha224", kSecDigestSHA2, 224, -1);
    t_digest("sha256", kSecDigestSHA2, 256, -1);
    t_digest("sha384", kSecDigestSHA2, 384, -1);
    t_digest("sha512", kSecDigestSHA2, 512, -1);
    t_digest("sha2-len0", kSecDigestSHA2, 0, -1);
    static const CFIndex keyLens[] = { 0, 1, 16, 33, 64, 65, 128 };
    for (unsigned i = 0; i < sizeof(keyLens) / sizeof(keyLens[0]); i++) {
        char tag[32];
        snprintf(tag, sizeof(tag), "hmac256-k%ld", (long)keyLens[i]);
        t_digest(tag, kSecDigestSHA2, 256, keyLens[i]);
    }
    t_digest("hmac-md5-k16", kSecDigestMD5, 0, 16);
    SecTransformRef t = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    if (t) {
        printf("tx-unknown-attr: %d\n",
            SecTransformSetAttribute(t, CFSTR("no-such-attribute"), CFSTR("x"), NULL) ? 1 : 0);
        CFErrorRef e = NULL;
        CFTypeRef r = SecTransformExecute(t, &e);
        printf("tx-no-input: %s err=%ld\n", r ? "nonnull" : "NULL",
            e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        if (r)
            CFRelease(r);
        CFRelease(t);
    }
    CFDataRef raw = CFDataCreate(NULL, t_msg, 33);
    SecTransformRef enc = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    printf("b64-enc: %s\n", enc ? "nonnull" : "NULL");
    if (enc) {
        SecTransformSetAttribute(enc, kSecTransformInputAttributeName, raw, NULL);
        CFTypeRef r = SecTransformExecute(enc, NULL);
        print_cf("b64-enc-out", r);
        if (r)
            CFRelease(r);
        CFRelease(enc);
    }
    SecTransformRef enc2 = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    printf("b64-enc-str: %s\n", enc2 ? "nonnull" : "NULL");
    if (enc2) {
        SecTransformSetAttribute(enc2, kSecTransformInputAttributeName, CFSTR("eden"), NULL);
        CFTypeRef r = SecTransformExecute(enc2, NULL);
        print_cf("b64-enc-str-out", r);
        if (r)
            CFRelease(r);
        CFRelease(enc2);
    }
    SecTransformRef dec = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
    printf("b64-dec: %s\n", dec ? "nonnull" : "NULL");
    if (dec) {
        CFStringRef b64 = CFSTR("ZWRlbiBiOTQgcHJvYmU=");
        SecTransformSetAttribute(dec, kSecTransformInputAttributeName, b64, NULL);
        CFTypeRef r = SecTransformExecute(dec, NULL);
        print_data("b64-dec-out", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(dec);
    }
    SecTransformRef dec2 = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
    printf("b64-dec-data: %s\n", dec2 ? "nonnull" : "NULL");
    if (dec2) {
        static const char b64[] = "ZWRlbiBiOTQgcHJvYmU=";
        CFDataRef bd = CFDataCreate(NULL, (const uint8_t *)b64, (CFIndex)strlen(b64));
        SecTransformSetAttribute(dec2, kSecTransformInputAttributeName, bd, NULL);
        CFTypeRef r = SecTransformExecute(dec2, NULL);
        print_data("b64-dec-data-out", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(bd);
        CFRelease(dec2);
    }
    CFRelease(raw);
}

/* ---- key attribute and import edges ---- */

static void
k_import(const char *tag, CFDataRef data, CFDictionaryRef attrs)
{
    CFErrorRef e = NULL;
    SecKeyRef k = SecKeyCreateWithData(data, attrs, &e);
    printf("kimp[%s]: %s err=%ld block=%zu\n", tag, k ? "nonnull" : "NULL",
        e ? (long)CFErrorGetCode(e) : 0L, k ? (size_t)SecKeyGetBlockSize(k) : 0);
    if (e)
        CFRelease(e);
    if (k) {
        print_dict("kimp-attrs", SecKeyCopyAttributes(k));
        CFRelease(k);
    }
}

static void
k_key_edges(void)
{
    for (int i = 0; i < 9; i++) {
        SecKeyRef k = SecCertificateCopyKey(certs[i]);
        printf("kedge-cert[%s]: %s", cert_names[i], k ? "nonnull" : "NULL");
        if (!k) {
            putchar('\n');
            continue;
        }
        printf(" block=%zu\n", (size_t)SecKeyGetBlockSize(k));
        print_dict("kedge-attrs", SecKeyCopyAttributes(k));
        SecKeyRef pub = SecKeyCopyPublicKey(k);
        printf("kedge-pub: %s\n", pub ? "nonnull" : "NULL");
        if (pub) {
            print_dict("kedge-pub-attrs", SecKeyCopyAttributes(pub));
            CFRelease(pub);
        }
        CFRelease(k);
    }
    static const uint8_t junk[32] = {
        0x30, 0x2a, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70,
        0x03, 0x21, 0x00, 0xde, 0xad, 0xbe, 0xef, 0xde, 0xad, 0xbe, 0xef, 0x00,
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08
    };
    CFDataRef junkd = CFDataCreate(NULL, junk, sizeof(junk));
    CFDataRef empty = CFDataCreate(NULL, NULL, 0);
    CFMutableDictionaryRef a = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
    CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    k_import("ec-empty", empty, a);
    k_import("ec-junk", junkd, a);
    k_import("null-data", NULL, a);
    CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    k_import("ec-junk-private", junkd, a);
    CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    k_import("rsa-junk", junkd, a);
    CFMutableDictionaryRef b = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(b, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    k_import("no-class", junkd, b);
    CFDictionarySetValue(b, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    CFDictionaryRemoveValue(b, kSecAttrKeyType);
    k_import("no-type", junkd, b);
    CFDictionarySetValue(b, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(b, kSecAttrKeySizeInBits, CFNumberCreate(NULL, kCFNumberIntType, (int[]){ 2048 }));
    k_import("rsa-junk-size", junkd, b);
    SecKeyRef rsa = SecCertificateCopyKey(certs[0]);
    if (rsa) {
        CFDataRef ext = SecKeyCopyExternalRepresentation(rsa, NULL);
        printf("kimp-rsa-ext: len=%ld\n", ext ? (long)CFDataGetLength(ext) : -1L);
        CFMutableDictionaryRef c = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(c, kSecAttrKeyType, kSecAttrKeyTypeRSA);
        CFDictionarySetValue(c, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        k_import("rsa-roundtrip", ext, c);
        CFDictionarySetValue(c, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
        k_import("rsa-as-ec", ext, c);
        CFRelease(c);
        if (ext)
            CFRelease(ext);
        CFRelease(rsa);
    }
    SecKeyRef ec = SecCertificateCopyKey(certs[1]);
    if (ec) {
        CFDataRef ext = SecKeyCopyExternalRepresentation(ec, NULL);
        printf("kimp-ec-ext: len=%ld\n", ext ? (long)CFDataGetLength(ext) : -1L);
        CFMutableDictionaryRef c = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(c, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
        CFDictionarySetValue(c, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        k_import("ec-roundtrip-public", ext, c);
        CFDictionarySetValue(c, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
        k_import("ec-roundtrip-private", ext, c);
        static const uint8_t spki_hdr[] = {
            0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01,
            0x06, 0x08, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07, 0x03, 0x42, 0x00
        };
        if (ext && CFDataGetLength(ext) == 65) {
            CFMutableDataRef spki = CFDataCreateMutable(NULL, 0);
            CFDataAppendBytes(spki, spki_hdr, sizeof(spki_hdr));
            CFDataAppendBytes(spki, CFDataGetBytePtr(ext), 65);
            CFDictionarySetValue(c, kSecAttrKeyClass, kSecAttrKeyClassPublic);
            k_import("ec-spki-public", spki, c);
            CFRelease(spki);
        }
        CFDictionarySetValue(c, kSecAttrKeyType, kSecAttrKeyTypeRSA);
        CFDictionarySetValue(c, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        k_import("ec-as-rsa", ext, c);
        CFRelease(c);
        if (ext)
            CFRelease(ext);
        CFRelease(ec);
    }
    CFRelease(a);
    CFRelease(b);
    CFRelease(junkd);
    CFRelease(empty);
}

/* ---- SecCode / SecStaticCode signature reading ---- */

static int
gunzip_to(const unsigned char *src, unsigned int srclen, const char *path,
    unsigned int outlen)
{
    uint8_t *out = malloc(outlen);
    if (!out)
        return -1;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, 15 + 32) != Z_OK) {
        free(out);
        return -2;
    }
    zs.next_in = (Bytef *)src;
    zs.avail_in = srclen;
    zs.next_out = out;
    zs.avail_out = outlen;
    int rc = inflate(&zs, Z_FINISH);
    unsigned int got = outlen - zs.avail_out;
    inflateEnd(&zs);
    if (rc != Z_STREAM_END || got != outlen) {
        free(out);
        return -3;
    }
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0) {
        free(out);
        return -4;
    }
    ssize_t w = write(fd, out, outlen);
    close(fd);
    free(out);
    return w == (ssize_t)outlen ? 0 : -5;
}

static void
print_data_array(const char *tag, CFArrayRef a)
{
    if (!a) {
        printf("%s: NULL\n", tag);
        return;
    }
    printf("%s: count=%ld", tag, (long)CFArrayGetCount(a));
    for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 8; i++) {
        CFTypeRef e = CFArrayGetValueAtIndex(a, i);
        if (e && CFGetTypeID(e) == CFDataGetTypeID()) {
            CFDataRef d = (CFDataRef)e;
            printf(" [%ld]=", (long)i);
            for (CFIndex j = 0; j < CFDataGetLength(d) && j < 32; j++)
                printf("%02x", CFDataGetBytePtr(d)[j]);
        } else {
            printf(" [%ld]=type%lu", (long)i, e ? (unsigned long)CFGetTypeID(e) : 0UL);
        }
    }
    putchar('\n');
}

static void
sc_info_print(const char *tag, CFDictionaryRef info)
{
    printf("sc-info[%s]: %s\n", tag, info ? "nonnull" : "NULL");
    if (!info)
        return;
    print_cf("sc-info-format", CFDictionaryGetValue(info, kSecCodeInfoFormat));
    print_cf("sc-info-flags", CFDictionaryGetValue(info, kSecCodeInfoFlags));
    print_cf("sc-info-digest-alg", CFDictionaryGetValue(info, kSecCodeInfoDigestAlgorithm));
    print_cf("sc-info-identifier", CFDictionaryGetValue(info, kSecCodeInfoIdentifier));
    print_cf("sc-info-team", CFDictionaryGetValue(info, kSecCodeInfoTeamIdentifier));
    print_cf("sc-info-platform", CFDictionaryGetValue(info, kSecCodeInfoPlatformIdentifier));
    print_cf("sc-info-runtime", CFDictionaryGetValue(info, kSecCodeInfoRuntimeVersion));
    print_cf("sc-info-source", CFDictionaryGetValue(info, kSecCodeInfoSource));
    print_cf("sc-info-unique", CFDictionaryGetValue(info, kSecCodeInfoUnique));
    print_data_array("sc-info-cdhashes", CFDictionaryGetValue(info, kSecCodeInfoCdHashes));
    CFArrayRef certsInfo = CFDictionaryGetValue(info, kSecCodeInfoCertificates);
    printf("sc-info-cert-count: %ld\n", certsInfo ? (long)CFArrayGetCount(certsInfo) : -1L);
    SecRequirementRef dr = (SecRequirementRef)CFDictionaryGetValue(info, kSecCodeInfoDesignatedRequirement);
    CFStringRef drs = NULL;
    if (dr && SecRequirementCopyString(dr, 0, &drs) == 0)
        print_string("sc-info-designated", drs);
    else
        printf("sc-info-designated: none\n");
    if (drs)
        CFRelease(drs);
    print_data("sc-info-reqdata", (CFDataRef)CFDictionaryGetValue(info, kSecCodeInfoRequirementData));
}

static CFStringRef
cdhash_requirement(CFDataRef unique)
{
    if (!unique || CFDataGetLength(unique) > 32)
        return NULL;
    char buf[96];
    strcpy(buf, "cdhash H\"");
    for (CFIndex i = 0; i < CFDataGetLength(unique); i++)
        sprintf(buf + strlen(buf), "%02x", CFDataGetBytePtr(unique)[i]);
    strcat(buf, "\"");
    return CFStringCreateWithCString(NULL, buf, kCFStringEncodingUTF8);
}

static void
sc_fixture(void)
{
    const char *path = "/tmp/B94-probe-fixture";
    unlink(path);
    int rc = gunzip_to(b94_fixture_gz, b94_fixture_gz_len, path, b94_fixture_len);
    printf("sc-fixture-write: rc=%d\n", rc);
    if (rc != 0)
        return;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path,
        strlen(path), false);
    SecStaticCodeRef sc = NULL;
    OSStatus st = SecStaticCodeCreateWithPath(url, 0, &sc);
    printf("sc-create: status=%d nonnull=%d\n", (int)st, sc ? 1 : 0);
    if (sc) {
        CFURLRef cp = NULL;
        st = SecCodeCopyPath(sc, 0, &cp);
        printf("sc-path: status=%d\n", (int)st);
        if (cp) {
            print_string("sc-path-url", CFURLGetString(cp));
            CFRelease(cp);
        }
        CFDictionaryRef info = NULL;
        st = SecCodeCopySigningInformation(sc, kSecCSSigningInformation, &info);
        printf("sc-signing-info: status=%d\n", (int)st);
        sc_info_print("fixture", info);
        CFDataRef uniq = info ? (CFDataRef)CFDictionaryGetValue(info, kSecCodeInfoUnique) : NULL;
        CFStringRef reqstr = cdhash_requirement(uniq);
        if (info)
            CFRelease(info);
        st = SecStaticCodeCheckValidity(sc, 0, NULL);
        printf("sc-valid-no-req: status=%d\n", (int)st);
        if (reqstr) {
            SecRequirementRef req = NULL;
            OSStatus rs = SecRequirementCreateWithString(reqstr, 0, &req);
            printf("sc-cdhash-req: status=%d nonnull=%d\n", (int)rs, req ? 1 : 0);
            if (req) {
                printf("sc-valid-cdhash: status=%d\n",
                    (int)SecStaticCodeCheckValidity(sc, 0, req));
                CFRelease(req);
            }
            CFRelease(reqstr);
        }
        CFStringRef idreq = CFSTR("identifier \"com.eden.no-such\"");
        SecRequirementRef req2 = NULL;
        if (SecRequirementCreateWithString(idreq, 0, &req2) == 0 && req2) {
            printf("sc-valid-wrong-id: status=%d\n",
                (int)SecStaticCodeCheckValidity(sc, 0, req2));
            CFRelease(req2);
        }
        CFRelease(sc);
    }
    CFRelease(url);
    unlink(path);
}

static void
sc_plain(void)
{
    const char *path = "/tmp/B94-probe-plain";
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, "not a mach-o\n", 13);
        close(fd);
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path,
        strlen(path), false);
    SecStaticCodeRef sc = NULL;
    OSStatus st = SecStaticCodeCreateWithPath(url, 0, &sc);
    printf("scplain-create: status=%d nonnull=%d\n", (int)st, sc ? 1 : 0);
    if (sc) {
        CFDictionaryRef info = NULL;
        st = SecCodeCopySigningInformation(sc, kSecCSSigningInformation, &info);
        printf("scplain-info: status=%d nonnull=%d\n", (int)st, info ? 1 : 0);
        if (info)
            CFRelease(info);
        printf("scplain-valid: status=%d\n", (int)SecStaticCodeCheckValidity(sc, 0, NULL));
        CFRelease(sc);
    }
    CFRelease(url);
    unlink(path);
}

static void
sc_self(void)
{
    SecCodeRef self = NULL;
    OSStatus st = SecCodeCopySelf(0, &self);
    printf("self-code: status=%d nonnull=%d\n", (int)st, self ? 1 : 0);
    if (!self)
        return;
    SecStaticCodeRef ss = NULL;
    st = SecCodeCopyStaticCode(self, 0, &ss);
    printf("self-static: status=%d nonnull=%d\n", (int)st, ss ? 1 : 0);
    if (ss) {
        CFDictionaryRef info = NULL;
        st = SecCodeCopySigningInformation(ss, kSecCSSigningInformation, &info);
        printf("self-info: status=%d\n", (int)st);
        if (info) {
            print_cf("self-format", CFDictionaryGetValue(info, kSecCodeInfoFormat));
            print_cf("self-digest-alg", CFDictionaryGetValue(info, kSecCodeInfoDigestAlgorithm));
            printf("self-has-identifier: %d\n",
                CFDictionaryGetValue(info, kSecCodeInfoIdentifier) ? 1 : 0);
            CFArrayRef ci = CFDictionaryGetValue(info, kSecCodeInfoCertificates);
            printf("self-cert-count: %ld\n", ci ? (long)CFArrayGetCount(ci) : -1L);
            CFRelease(info);
        }
        printf("self-valid: status=%d\n", (int)SecStaticCodeCheckValidity(ss, 0, NULL));
        CFRelease(ss);
    }
    CFRelease(self);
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

    run("ec-key", k_ec_key);
    run("ec-key-import", k_ec_import);
    run("norm-content", n_norm_content);
    run("policy-creators", p_policy_creators);
    run("requirement", r_requirement);
    run("hmac-transform", h_hmac);
    run("asn1-template", a_asn1);
    run("errors", e_errors);
    run("oid-strings", o_oid_strings);
    run("ext-matrix", x_ext_matrix);
    run("alg-matrix", k_alg_matrix);
    run("access-more", g_access_more);
    run("cert-values", x_cert_values);
    run("policy-search", p_policy_search);
    run("transform-edges", t_transforms);
    run("key-edges", k_key_edges);
    run("static-code", sc_fixture);
    run("static-code-plain", sc_plain);
    run("self-code", sc_self);
    return 0;
}
