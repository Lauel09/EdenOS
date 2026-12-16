// SPDX-License-Identifier: MPL-2.0
/* B96 probe: Security breadth survey (successor of B93), one forked child per
 * case so a host crash or an Eden stub only fails that case. Keeps the B93
 * sections (EC key properties/import, certificate normalized content, policy
 * creators, code requirement parsing, HMAC transforms, ASN.1 template
 * encode/decode, the errSec* message table, OID string conversion, an
 * extension matrix, certificate-key algorithm support, access-control flags)
 * and adds: certificate value/extension parsing, policy search lists, digest
 * and base64 transform edges, key attribute and import edges, and
 * SecCode/SecStaticCode signature reading of an embedded
 * ad-hoc signed fixture (validity is reported, never enforced). Fixtures are
 * the B84 self-signed DER certificates and B96-codesig.h. Every printed value
 * is deterministic: strings are UTF-8 hex-escaped, DER is hex, dictionaries
 * are key-sorted. Host golden: tools/tests/B96-probe.host.txt (two identical
 * runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H) && __has_include(<Security/SecAsn1Coder.h>)
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#endif
#if !defined(EDEN_SECURITY_H)
#include <Security/Authorization.h>
#include <Security/CMSDecoder.h>
#include <Security/CMSEncoder.h>
#include <Security/SecCertificateOIDs.h>
#include <Security/SecCustomTransform.h>
#include <Security/SecKey.h>
#include <Security/SecTransform.h>
#include <Security/SecTrust.h>
#endif
#include <Block.h>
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
#include "B96-codesig.h"
#include "B97-cms.h"

/* SPI exported by the host Security framework; see Frameworks/Security/eden. */
extern DERItem *SecCertificateGetExtensionValue(SecCertificateRef, CFTypeRef);
extern CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef);
extern CFDataRef SecAccessControlCopyData(SecAccessControlRef);
extern bool SecCertificateIsOidString(CFStringRef);
extern CFDataRef SecCertificateCreateOidDataFromString(CFAllocatorRef, CFStringRef);
extern CFStringRef SecPolicyGetName(SecPolicyRef);
extern CFStringRef SecPolicyGetOidString(SecPolicyRef);

#if !defined(EDEN_SECURITY_H)
/* Host SPI the macOS SDK headers do not declare. */
typedef uint32_t SecSignatureHashAlgorithm;
enum {
    kSecSignatureHashAlgorithmUnknown = 0,
    kSecSignatureHashAlgorithmMD2 = 1,
    kSecSignatureHashAlgorithmMD4 = 2,
    kSecSignatureHashAlgorithmMD5 = 3,
    kSecSignatureHashAlgorithmSHA1 = 4,
    kSecSignatureHashAlgorithmSHA224 = 5,
    kSecSignatureHashAlgorithmSHA256 = 6,
    kSecSignatureHashAlgorithmSHA384 = 7,
    kSecSignatureHashAlgorithmSHA512 = 8
};
extern CFIndex SecCertificateVersion(SecCertificateRef);
extern CFIndex SecCertificateGetLength(SecCertificateRef);
extern const CFStringRef kSecTrustResultDetails;
extern SecSignatureHashAlgorithm SecCertificateGetSignatureHashAlgorithm(SecCertificateRef);
extern bool SecCertificateIsWeakHash(SecCertificateRef);
extern bool SecCertificateIsWeakKey(SecCertificateRef);
extern bool SecCertificateIsStrongKey(SecCertificateRef);
extern SecKeyUsage SecCertificateGetKeyUsage(SecCertificateRef);
extern CFArrayRef SecCertificateCopyDNSNamesFromSAN(SecCertificateRef);
extern CFArrayRef SecCertificateCopyRFC822NamesFromSAN(SecCertificateRef);
extern CFArrayRef SecCertificateCopyRFC822NamesFromSubject(SecCertificateRef);
extern CFArrayRef SecCertificateCopyExtendedKeyUsage(SecCertificateRef);
extern CFDataRef SecCertificateGetAuthorityKeyID(SecCertificateRef);
extern CFDataRef SecCertificateCopyPublicKeySHA1Digest(SecCertificateRef);
extern CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA1Digest(SecCertificateRef);
extern CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA256Digest(SecCertificateRef);
extern CFDataRef SecCertificateCopyIssuerSHA1Digest(SecCertificateRef);
extern bool SecCertificateHasSubject(SecCertificateRef);
extern bool SecCertificateIsValid(SecCertificateRef, CFAbsoluteTime);
extern bool SecCertificateHasCriticalSubjectAltName(SecCertificateRef);
extern const DERItem *SecCertificateGetSubjectAltName(SecCertificateRef);
extern CFArrayRef SecCertificateCopyOrganizationFromX501NameContent(const DERItem *);
extern CFStringRef SecCertificateCopySubjectString(SecCertificateRef);
extern CFArrayRef SecCertificateCopyCountry(SecCertificateRef);
extern CFStringRef SecCertificateCopyCompanyName(SecCertificateRef);
extern CFErrorRef SecTransformDisconnectTransforms(SecTransformRef, CFStringRef, SecTransformRef, CFStringRef);
#endif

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
print_keys(const char *tag, CFDictionaryRef d)
{
    if (!d) {
        printf("%s: NULL\n", tag);
        return;
    }
    CFIndex n = CFDictionaryGetCount(d);
    CFStringRef keys[64];
    if (n > 64)
        n = 64;
    CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
    for (CFIndex i = 1; i < n; i++)
        for (CFIndex j = i; j > 0 && key_cmp(keys[j - 1], keys[j]) > 0; j--) {
            CFStringRef t = keys[j]; keys[j] = keys[j - 1]; keys[j - 1] = t;
        }
    printf("%s:", tag);
    for (CFIndex i = 0; i < n; i++) {
        char kb[256];
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID() &&
            CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8)) {
            putchar(' ');
            print_escaped(kb);
        } else {
            printf(" ?");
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
    static const int which[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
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
    const char *path = "/tmp/B96-probe-fixture";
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
        SecRequirementRef dr = NULL;
        st = SecCodeCopyDesignatedRequirement(sc, 0, &dr);
        printf("sc-designated: status=%d nonnull=%d\n", (int)st, dr ? 1 : 0);
        if (dr) {
            CFStringRef drs = NULL;
            if (SecRequirementCopyString(dr, 0, &drs) == 0)
                print_string("sc-designated-str", drs);
            if (drs)
                CFRelease(drs);
            CFRelease(dr);
        }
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
    const char *path = "/tmp/B96-probe-plain";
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

/* ---- certificate metadata SPI ---- */

static void
c_meta(void)
{
    for (int i = 0; i < 9; i++) {
        SecCertificateRef c = certs[i];
        printf("cmeta[%s]:\n", cert_names[i]);
        print_string("summary", SecCertificateCopySubjectSummary(c));
        CFStringRef cn = NULL;
        OSStatus st = SecCertificateCopyCommonName(c, &cn);
        printf("cn-status: %d\n", (int)st);
        print_string("cn", cn);
        if (cn)
            CFRelease(cn);
        CFArrayRef emails = NULL;
        st = SecCertificateCopyEmailAddresses(c, &emails);
        printf("email-status: %d\n", (int)st);
        print_cf("emails", emails);
        if (emails)
            CFRelease(emails);
        print_cf("not-before", SecCertificateCopyNotValidBeforeDate(c));
        print_cf("not-after", SecCertificateCopyNotValidAfterDate(c));
        print_data("serial", SecCertificateCopySerialNumberData(c, NULL));
        printf("version: %ld\n", (long)SecCertificateVersion(c));
        printf("sighash: %d\n", (int)SecCertificateGetSignatureHashAlgorithm(c));
        printf("weak-hash: %d weak-key: %d strong-key: %d\n",
            SecCertificateIsWeakHash(c) ? 1 : 0, SecCertificateIsWeakKey(c) ? 1 : 0,
            SecCertificateIsStrongKey(c) ? 1 : 0);
        printf("key-usage: 0x%x critical-san: %d has-subject: %d\n",
            (unsigned)SecCertificateGetKeyUsage(c),
            SecCertificateHasCriticalSubjectAltName(c) ? 1 : 0,
            SecCertificateHasSubject(c) ? 1 : 0);
        print_cf("dns-san", SecCertificateCopyDNSNamesFromSAN(c));
        print_cf("email-san", SecCertificateCopyRFC822NamesFromSAN(c));
        print_cf("email-subject", SecCertificateCopyRFC822NamesFromSubject(c));
        print_cf("eku", SecCertificateCopyExtendedKeyUsage(c));
        print_data("akid", SecCertificateGetAuthorityKeyID(c));
        print_data("pk-sha1", SecCertificateCopyPublicKeySHA1Digest(c));
        print_data("spki-sha1", SecCertificateCopySubjectPublicKeyInfoSHA1Digest(c));
        print_data("spki-sha256", SecCertificateCopySubjectPublicKeyInfoSHA256Digest(c));
        print_data("issuer-sha1", SecCertificateCopyIssuerSHA1Digest(c));
        const DERItem *san = SecCertificateGetSubjectAltName(c);
        printf("san: ");
        if (!san) {
            printf("NULL\n");
        } else {
            printf("len=%zu hex=", san->length);
            for (size_t k = 0; k < san->length && k < 60; k++)
                printf("%02x", san->data[k]);
            putchar('\n');
        }
        print_string("subject-string", SecCertificateCopySubjectString(c));
        print_cf("country", SecCertificateCopyCountry(c));
        print_string("company", SecCertificateCopyCompanyName(c));
        static const CFAbsoluteTime times[] = { 0.0, 700000000.0, 760000000.0, 790000000.0, 820000000.0 };
        printf("valid:");
        for (unsigned k = 0; k < sizeof(times) / sizeof(times[0]); k++)
            printf(" %.0f=%d", (double)times[k], SecCertificateIsValid(c, times[k]) ? 1 : 0);
        putchar('\n');
        CFDataRef subj = SecCertificateCopyNormalizedSubjectContent(c, NULL);
        if (subj) {
            const uint8_t *sp = CFDataGetBytePtr(subj);
            CFIndex sn = CFDataGetLength(subj);
            DERItem d = { .length = (size_t)sn, .data = (uint8_t *)sp };
            print_cf("org-from-subject", SecCertificateCopyOrganizationFromX501NameContent(&d));
            if (sn > 2 && sp[0] == 0x30) {
                CFIndex hl = 2;
                if (sp[1] & 0x80)
                    hl = 2 + (sp[1] & 0x7f);
                DERItem inner = { .length = (size_t)(sn - hl), .data = (uint8_t *)(sp + hl) };
                print_cf("org-from-subject-inner", SecCertificateCopyOrganizationFromX501NameContent(&inner));
            }
            CFRelease(subj);
        }
        printf("length: %ld\n", (long)SecCertificateGetLength(c));
    }
}

/* ---- trust metadata, before any evaluation ---- */

static void
tr_meta(void)
{
    SecPolicyRef ssl = SecPolicyCreateSSL(true, CFSTR("example.com"));
    SecTrustRef t = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs[0], ssl, &t);
    printf("trust-create: status=%d nonnull=%d\n", (int)st, t ? 1 : 0);
    if (ssl)
        CFRelease(ssl);
    if (!t)
        return;
    CFIndex tcount = SecTrustGetCertificateCount(t);
    printf("trust-cert-count: %ld\n", (long)tcount);
    for (CFIndex ix = 0; ix <= 1; ix++) {
        if (ix >= tcount) {
            printf("trust-cert[%ld]: skip\n", (long)ix);
            continue;
        }
        SecCertificateRef c = SecTrustGetCertificateAtIndex(t, ix);
        printf("trust-cert[%ld]: %s\n", (long)ix, c ? "nonnull" : "NULL");
    }
    CFArrayRef chain = SecTrustCopyCertificateChain(t);
    printf("trust-chain: count=%ld first-eq=%d\n", chain ? (long)CFArrayGetCount(chain) : -1L,
        chain && CFArrayGetCount(chain) > 0 && CFEqual(CFArrayGetValueAtIndex(chain, 0), certs[0]) ? 1 : 0);
    if (chain)
        CFRelease(chain);
    CFArrayRef props = SecTrustCopyProperties(t);
    printf("trust-props: count=%ld\n", props ? (long)CFArrayGetCount(props) : -1L);
    if (props) {
        for (CFIndex i = 0; i < CFArrayGetCount(props); i++)
            print_dict("trust-prop", (CFDictionaryRef)CFArrayGetValueAtIndex(props, i));
        CFRelease(props);
    }
    CFDictionaryRef res = SecTrustCopyResult(t);
    printf("trust-result: count=%ld\n", res ? (long)CFDictionaryGetCount(res) : -1L);
    if (res) {
        print_cf("trust-result-value", CFDictionaryGetValue(res, kSecTrustResultValue));
        print_cf("trust-result-details", CFDictionaryGetValue(res, kSecTrustResultDetails));
        printf("trust-result-has-date: %d\n", CFDictionaryGetValue(res, kSecTrustEvaluationDate) ? 1 : 0);
        CFRelease(res);
    }
    CFArrayRef pol = NULL;
    st = SecTrustCopyPolicies(t, &pol);
    printf("trust-copy-policies: status=%d count=%ld\n", (int)st, pol ? (long)CFArrayGetCount(pol) : -1L);
    if (pol)
        CFRelease(pol);
    SecTrustResultType rt = (SecTrustResultType)-1;
    st = SecTrustGetTrustResult(t, &rt);
    printf("trust-get-result-pre: status=%d result=%d\n", (int)st, (int)rt);
    CFDateRef d = CFDateCreate(NULL, 750000000.0);
    st = SecTrustSetVerifyDate(t, d);
    printf("trust-set-date: status=%d get=%.0f\n", (int)st, (double)SecTrustGetVerifyTime(t));
    CFRelease(d);
    CFArrayRef anchors = CFArrayCreate(NULL, (const void **)&certs[1], 1, &kCFTypeArrayCallBacks);
    st = SecTrustSetAnchorCertificates(t, anchors);
    printf("trust-set-anchors: status=%d\n", (int)st);
    CFRelease(anchors);
    CFArrayRef got = NULL;
    st = SecTrustCopyCustomAnchorCertificates(t, &got);
    printf("trust-copy-anchors: status=%d count=%ld\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L);
    if (got)
        CFRelease(got);
    st = SecTrustSetAnchorCertificatesOnly(t, true);
    printf("trust-set-anchors-only: status=%d\n", (int)st);
    st = SecTrustSetNetworkFetchAllowed(t, false);
    Boolean nf = true;
    OSStatus st2 = SecTrustGetNetworkFetchAllowed(t, &nf);
    printf("trust-fetch: set=%d get=%d allow=%d\n", (int)st, (int)st2, nf ? 1 : 0);
    st = SecTrustSetOptions(t, kSecTrustOptionAllowExpired | kSecTrustOptionImplicitAnchors);
    printf("trust-set-options: status=%d\n", (int)st);
    CFDataRef exc = SecTrustCopyExceptions(t);
    print_data("trust-exceptions", exc);
    if (exc) {
        printf("trust-set-exceptions: %d\n", SecTrustSetExceptions(t, exc) ? 1 : 0);
        CFRelease(exc);
    } else {
        printf("trust-set-exceptions: skip\n");
    }
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    st = SecTrustSetPolicies(t, basic);
    printf("trust-set-policies: status=%d\n", (int)st);
    if (basic)
        CFRelease(basic);
    CFRelease(t);

    SecTrustRef bad = NULL;
    st = SecTrustCreateWithCertificates(CFSTR("not a cert"), NULL, &bad);
    printf("trust-create-bad: status=%d nonnull=%d\n", (int)st, bad ? 1 : 0);
    if (bad)
        CFRelease(bad);
    SecTrustRef t2 = NULL;
    st = SecTrustCreateWithCertificates(certs[1], NULL, &t2);
    printf("trust-create-nopolicy: status=%d nonnull=%d\n", (int)st, t2 ? 1 : 0);
    if (t2) {
        printf("trust-nopolicy-count: %ld\n", (long)SecTrustGetCertificateCount(t2));
        CFRelease(t2);
    }
    CFTypeRef pair[] = { certs[0], certs[1] };
    CFArrayRef pairArr = CFArrayCreate(NULL, pair, 2, &kCFTypeArrayCallBacks);
    SecPolicyRef ssl2 = SecPolicyCreateSSL(false, NULL);
    SecTrustRef t3 = NULL;
    st = SecTrustCreateWithCertificates(pairArr, ssl2, &t3);
    printf("trust-create-pair: status=%d nonnull=%d\n", (int)st, t3 ? 1 : 0);
    if (ssl2)
        CFRelease(ssl2);
    CFRelease(pairArr);
    if (t3) {
        printf("trust-pair-count: %ld\n", (long)SecTrustGetCertificateCount(t3));
        CFArrayRef pc = SecTrustCopyCertificateChain(t3);
        printf("trust-pair-chain: count=%ld\n", pc ? (long)CFArrayGetCount(pc) : -1L);
        if (pc)
            CFRelease(pc);
        CFRelease(t3);
    }
}

/* ---- requirement data round trip ---- */

static void
r_req_data(void)
{
    static const char *reqs[] = {
        "identifier \"com.eden.b96\"",
        "anchor apple generic and identifier \"x\"",
        "cdhash H\"0123456789abcdef0123456789abcdef01234567\"",
        "certificate leaf[subject.CN] = \"Test\" or anchor trusted",
    };
    for (unsigned i = 0; i < sizeof(reqs) / sizeof(reqs[0]); i++) {
        CFStringRef s = str(reqs[i]);
        SecRequirementRef req = NULL;
        OSStatus st = SecRequirementCreateWithString(s, 0, &req);
        printf("reqdata[%s]: create=%d nonnull=%d\n", reqs[i], (int)st, req ? 1 : 0);
        CFRelease(s);
        if (!req)
            continue;
        CFDataRef d = NULL;
        st = SecRequirementCopyData(req, 0, &d);
        printf("reqdata-copy: status=%d\n", (int)st);
        print_data("reqdata-bytes", d);
        SecRequirementRef req2 = NULL;
        OSStatus st2 = d ? SecRequirementCreateWithData(d, 0, &req2) : (OSStatus)-1;
        printf("reqdata-from-data: status=%d nonnull=%d\n", (int)st2, req2 ? 1 : 0);
        if (req2) {
            CFStringRef s2 = NULL;
            OSStatus st3 = SecRequirementCopyString(req2, 0, &s2);
            printf("reqdata-str-status: %d\n", (int)st3);
            print_string("reqdata-str", s2);
            if (s2)
                CFRelease(s2);
            CFRelease(req2);
        }
        if (d)
            CFRelease(d);
        CFRelease(req);
    }
    static const uint8_t garbage[] = { 'g', 'a', 'r', 'b', 'a', 'g', 'e' };
    CFDataRef g = CFDataCreate(NULL, garbage, sizeof(garbage));
    SecRequirementRef bad = NULL;
    OSStatus st = SecRequirementCreateWithData(g, 0, &bad);
    printf("reqdata-garbage: status=%d nonnull=%d\n", (int)st, bad ? 1 : 0);
    if (bad)
        CFRelease(bad);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0);
    bad = NULL;
    st = SecRequirementCreateWithData(empty, 0, &bad);
    printf("reqdata-empty: status=%d nonnull=%d\n", (int)st, bad ? 1 : 0);
    if (bad)
        CFRelease(bad);
    CFRelease(empty);
    CFRelease(g);
}

/* ---- static code flags and designated requirement ---- */

static void
sc_flags(void)
{
    SecCodeRef self = NULL;
    OSStatus st = SecCodeCopySelf(0, &self);
    printf("scf-self: status=%d nonnull=%d\n", (int)st, self ? 1 : 0);
    if (!self)
        return;
    SecStaticCodeRef ss = NULL;
    st = SecCodeCopyStaticCode(self, 0, &ss);
    printf("scf-static: status=%d nonnull=%d\n", (int)st, ss ? 1 : 0);
    if (!ss) {
        CFRelease(self);
        return;
    }
    static const struct { const char *tag; SecCSFlags flags; } infos[] = {
        { "default", 0 },
        { "signing", kSecCSSigningInformation },
        { "requirement", kSecCSRequirementInformation },
        { "content", kSecCSContentInformation },
        { "internal", kSecCSInternalInformation },
        { "all", kSecCSSigningInformation | kSecCSRequirementInformation | kSecCSContentInformation },
    };
    for (unsigned i = 0; i < sizeof(infos) / sizeof(infos[0]); i++) {
        CFDictionaryRef info = NULL;
        st = SecCodeCopySigningInformation(ss, infos[i].flags, &info);
        printf("scf-info[%s]: status=%d count=%ld keys:", infos[i].tag, (int)st,
            info ? (long)CFDictionaryGetCount(info) : -1L);
        if (info) {
            print_keys("scf-keys", info);
            const struct { const char *name; CFStringRef key; } sel[] = {
                { "format", kSecCodeInfoFormat },
                { "identifier", kSecCodeInfoIdentifier },
                { "flags", kSecCodeInfoFlags },
                { "unique", kSecCodeInfoUnique },
                { "cdhashes", kSecCodeInfoCdHashes },
                { "digest-alg", kSecCodeInfoDigestAlgorithm },
                { "designated", kSecCodeInfoDesignatedRequirement },
                { "reqdata", kSecCodeInfoRequirementData },
                { "certs", kSecCodeInfoCertificates },
                { "platform", kSecCodeInfoPlatformIdentifier },
                { "source", kSecCodeInfoSource },
                { "runtime", kSecCodeInfoRuntimeVersion },
                { "team", kSecCodeInfoTeamIdentifier },
                { "entitlements", kSecCodeInfoEntitlementsDict },
                { "entitlements-der", kSecCodeInfoEntitlements },
            };
            for (unsigned j = 0; j < sizeof(sel) / sizeof(sel[0]); j++)
                printf(" %s=%d", sel[j].name, CFDictionaryGetValue(info, sel[j].key) ? 1 : 0);
            CFRelease(info);
        }
        putchar('\n');
    }
    SecRequirementRef dr = NULL;
    st = SecCodeCopyDesignatedRequirement(ss, 0, &dr);
    printf("scf-designated: status=%d nonnull=%d\n", (int)st, dr ? 1 : 0);
    if (dr)
        CFRelease(dr);
    static const struct { const char *tag; SecCSFlags flags; } checks[] = {
        { "default", 0 },
        { "all-arch", kSecCSCheckAllArchitectures },
        { "no-resources", kSecCSDoNotValidateResources },
        { "basic", kSecCSBasicValidateOnly },
    };
    for (unsigned i = 0; i < sizeof(checks) / sizeof(checks[0]); i++)
        printf("scf-valid[%s]: status=%d\n", checks[i].tag,
            (int)SecStaticCodeCheckValidity(ss, checks[i].flags, NULL));
    SecRequirementRef idreq = NULL;
    CFStringRef is = CFSTR("identifier \"com.eden.no-such\"");
    if (SecRequirementCreateWithString(is, 0, &idreq) == 0 && idreq) {
        printf("scf-valid-wrong-id: status=%d\n", (int)SecStaticCodeCheckValidity(ss, 0, idreq));
        printf("scf-dyn-valid-wrong-id: status=%d\n", (int)SecCodeCheckValidity(self, 0, idreq));
        CFRelease(idreq);
    }
    printf("scf-dyn-valid: status=%d\n", (int)SecCodeCheckValidity(self, 0, NULL));
    CFRelease(ss);
    CFRelease(self);
}

/* ---- transform edges ---- */

static void
t_more(void)
{
    static uint8_t big[100];
    for (unsigned i = 0; i < sizeof(big); i++)
        big[i] = (uint8_t)(i * 13 + 5);
    CFDataRef d = CFDataCreate(NULL, big, sizeof(big));

    SecTransformRef enc = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    printf("txm-b64-lines: %s\n", enc ? "nonnull" : "NULL");
    if (enc) {
        SecTransformSetAttribute(enc, kSecEncodeLineLengthAttribute, kSecLineLength64, NULL);
        SecTransformSetAttribute(enc, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r = SecTransformExecute(enc, NULL);
        print_data("txm-b64-lines-out", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(enc);
    }
    SecTransformRef b32 = SecEncodeTransformCreate(kSecBase32Encoding, NULL);
    printf("txm-b32: %s\n", b32 ? "nonnull" : "NULL");
    if (b32) {
        CFDataRef small = CFDataCreate(NULL, big, 33);
        SecTransformSetAttribute(b32, kSecTransformInputAttributeName, small, NULL);
        CFTypeRef r = SecTransformExecute(b32, NULL);
        print_data("txm-b32-out", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(small);
        CFRelease(b32);
    }
    static const struct { const char *tag; const char *text; } decs[] = {
        { "invalid-chars", "!!!!" },
        { "short", "A" },
        { "two", "AA" },
        { "three", "AAA" },
        { "newline", "ZWRlbiBi\nOTQ=" },
        { "no-pad", "ZWRlbiBiOTQ" },
    };
    for (unsigned i = 0; i < sizeof(decs) / sizeof(decs[0]); i++) {
        SecTransformRef dec = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
        printf("txm-dec[%s]: %s\n", decs[i].tag, dec ? "nonnull" : "NULL");
        if (!dec) continue;
        CFStringRef s = CFStringCreateWithCString(NULL, decs[i].text, kCFStringEncodingUTF8);
        SecTransformSetAttribute(dec, kSecTransformInputAttributeName, s, NULL);
        CFErrorRef e = NULL;
        CFTypeRef r = SecTransformExecute(dec, &e);
        printf("txm-dec-exec[%s]: %s err=%ld\n", decs[i].tag, r ? "nonnull" : "NULL",
            e ? (long)CFErrorGetCode(e) : 0L);
        print_data("txm-dec-out", (CFDataRef)r);
        if (e)
            CFRelease(e);
        if (r)
            CFRelease(r);
        CFRelease(s);
        CFRelease(dec);
    }
    SecTransformRef decEmpty = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
    if (decEmpty) {
        CFDataRef e0 = CFDataCreate(NULL, NULL, 0);
        SecTransformSetAttribute(decEmpty, kSecTransformInputAttributeName, e0, NULL);
        CFTypeRef r = SecTransformExecute(decEmpty, NULL);
        printf("txm-dec-empty: %s\n", r ? "nonnull" : "NULL");
        print_data("txm-dec-empty-out", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(e0);
        CFRelease(decEmpty);
    }
    SecTransformRef dig = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    if (dig) {
        SecTransformSetAttribute(dig, kSecTransformInputAttributeName, CFSTR("eden"), NULL);
        CFTypeRef r = SecTransformExecute(dig, NULL);
        print_cf("txm-digest-str", r);
        if (r)
            CFRelease(r);
        CFRelease(dig);
    }
    SecTransformRef unk = SecDigestTransformCreate(CFSTR("no-such-digest"), 0, NULL);
    printf("txm-unknown-digest: %s\n", unk ? "nonnull" : "NULL");
    if (unk) {
        SecTransformSetAttribute(unk, kSecTransformInputAttributeName, d, NULL);
        CFErrorRef e = NULL;
        CFTypeRef r = SecTransformExecute(unk, &e);
        printf("txm-unknown-exec: %s err=%ld\n", r ? "nonnull" : "NULL", e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        if (r)
            CFRelease(r);
        CFRelease(unk);
    }
    SecTransformRef hk = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    if (hk) {
        SecTransformSetAttribute(hk, kSecDigestHMACKeyAttribute, CFSTR("key"), NULL);
        SecTransformSetAttribute(hk, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r = SecTransformExecute(hk, NULL);
        print_data("txm-hmac-strkey", (CFDataRef)r);
        if (r)
            CFRelease(r);
        CFRelease(hk);
    }
    SecTransformRef twice = SecDigestTransformCreate(kSecDigestSHA1, 0, NULL);
    if (twice) {
        SecTransformSetAttribute(twice, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r1 = SecTransformExecute(twice, NULL);
        CFTypeRef r2 = SecTransformExecute(twice, NULL);
        printf("txm-twice: first=%s second=%s eq=%d\n", r1 ? "nonnull" : "NULL",
            r2 ? "nonnull" : "NULL", r1 && r2 && CFEqual(r1, r2) ? 1 : 0);
        if (r1)
            CFRelease(r1);
        if (r2)
            CFRelease(r2);
        CFRelease(twice);
    }
    CFRelease(d);
}

/* ---- policy search list edges ---- */

static void
p_policy_search2(void)
{
    static const struct { const char *oid; int type; } cases[] = {
        { "1.2.840.113635.100.1.1", CSSM_CERT_X_509v3 },
        { "1.2.840.113635.100.1.2", CSSM_CERT_X_509v3 },
        { "1.2.840.113635.100.1.4", CSSM_CERT_X_509v3 },
        { "1.2.840.113635.100.1.3", CSSM_CERT_X_509v1 },
        { "1.2.840.113635.100.1.3", CSSM_CERT_X_509v2 },
        { "1.2.840.113635.100.1.3", 999 },
        { "2.5.29.32", CSSM_CERT_X_509v1 },
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFStringRef s = str(cases[i].oid);
        CFDataRef d = SecCertificateCreateOidDataFromString(NULL, s);
        CSSM_OID oid = { 0, NULL };
        if (d) {
            oid.Length = (unsigned)CFDataGetLength(d);
            oid.Data = (uint8_t *)CFDataGetBytePtr(d);
        }
        printf("search2[%s type=%d]: oidlen=%u\n", cases[i].oid, cases[i].type, (unsigned)oid.Length);
        SecPolicySearchRef search = NULL;
        OSStatus st = SecPolicySearchCreate((CSSM_CERT_TYPE)cases[i].type, &oid, NULL, &search);
        printf("search2-create: status=%d nonnull=%d\n", (int)st, search ? 1 : 0);
        for (int n = 0; search && n < 3; n++) {
            SecPolicyRef p = NULL;
            st = SecPolicySearchCopyNext(search, &p);
            printf("search2-next[%d]: status=%d nonnull=%d\n", n, (int)st, p ? 1 : 0);
            if (!p)
                break;
            print_string("search2-name", SecPolicyGetName(p));
            print_string("search2-oid", SecPolicyGetOidString(p));
            CFRelease(p);
        }
        if (search)
            CFRelease(search);
        if (d)
            CFRelease(d);
        CFRelease(s);
    }
}

/* ---- key operation edges ---- */

static void
k_more(void)
{
    SecKeyRef keys[] = { SecCertificateCopyKey(certs[0]), SecCertificateCopyKey(certs[1]) };
    static const char *key_names[] = { "rsa", "ec" };
    const struct { const char *tag; SecKeyOperationType op; SecKeyAlgorithm alg; } algs[] = {
        { "encrypt-oaep256", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256 },
        { "encrypt-oaep1", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA1 },
        { "verify-pss256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePSSSHA256 },
        { "verify-digest-pkcs1", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256 },
        { "verify-ecdsa-digest", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureDigestX962SHA256 },
        { "sign-ecdsa-digest", kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureDigestX962SHA256 },
        { "decrypt-oaep256", kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256 },
    };
    for (int i = 0; i < 2; i++) {
        printf("km[%s]: %s", key_names[i], keys[i] ? "nonnull" : "NULL");
        if (!keys[i]) {
            putchar('\n');
            continue;
        }
        printf(" block=%zu", (size_t)SecKeyGetBlockSize(keys[i]));
        for (unsigned a = 0; a < sizeof(algs) / sizeof(algs[0]); a++)
            printf(" %s=%d", algs[a].tag,
                SecKeyIsAlgorithmSupported(keys[i], algs[a].op, algs[a].alg) ? 1 : 0);
        putchar('\n');
        SecKeyRef pub = SecKeyCopyPublicKey(keys[i]);
        printf("km-pub[%s]: %s\n", key_names[i], pub ? "nonnull" : "NULL");
        if (pub) {
            printf("km-pub-again[%s]: %s\n", key_names[i], SecKeyCopyPublicKey(pub) ? "nonnull" : "NULL");
            CFRelease(pub);
        }
        CFDataRef msg = CFDataCreate(NULL, (const uint8_t *)"eden", 4);
        uint8_t zeros[512] = { 0 };
        CFDataRef bogus = CFDataCreate(NULL, zeros, 256);
        CFErrorRef e = NULL;
        Boolean ok = SecKeyVerifySignature(keys[i], kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, bogus, &e);
        printf("km-verify-bogus[%s]: ok=%d err=%ld\n", key_names[i], ok ? 1 : 0, e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        e = NULL;
        CFDataRef sig = SecKeyCreateSignature(keys[i], kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &e);
        printf("km-sign-pub[%s]: %s err=%ld\n", key_names[i], sig ? "nonnull" : "NULL", e ? (long)CFErrorGetCode(e) : 0L);
        if (e)
            CFRelease(e);
        if (sig)
            CFRelease(sig);
        CFRelease(msg);
        CFRelease(bogus);
        CFRelease(keys[i]);
    }
}

/* ---- keychain surface that does not depend on stored items ---- */

static void
kc_lite(void)
{
    Boolean ui = false;
    OSStatus st = SecKeychainGetUserInteractionAllowed(&ui);
    printf("kc-ui: status=%d allowed=%d\n", (int)st, ui ? 1 : 0);
    uint32_t ver = 0;
    st = SecKeychainGetVersion(&ver);
    printf("kc-version: status=%d vers=%u\n", (int)st, (unsigned)ver);
    SecKeychainRef d = NULL;
    st = SecKeychainCopyDefault(&d);
    printf("kc-default: status=%d nonnull=%d\n", (int)st, d ? 1 : 0);
    if (d) {
        printf("kc-default-typeid: %d\n", CFGetTypeID(d) == SecKeychainGetTypeID() ? 1 : 0);
        SecKeychainStatus ks = 0;
        OSStatus st2 = SecKeychainGetStatus(d, &ks);
        printf("kc-status: status=%d value=0x%x\n", (int)st2, (unsigned)ks);
        CFRelease(d);
    }
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFTypeRef r = NULL;
    OSStatus s = SecItemCopyMatching(q, &r);
    printf("kc-item-noclass: status=%d result=%d\n", (int)s, r ? 1 : 0);
    CFDictionarySetValue(q, kSecClass, CFSTR("no-such-class"));
    s = SecItemCopyMatching(q, &r);
    printf("kc-item-badclass: status=%d result=%d\n", (int)s, r ? 1 : 0);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("B96-no-such-service"));
    s = SecItemCopyMatching(q, &r);
    printf("kc-item-missing: status=%d result=%d\n", (int)s, r ? 1 : 0);
    CFRelease(q);
}

/* ---- keychain lifecycle, item CRUD and attribute edges ---- */

static void
kc_rw(void)
{
    char path[256];
    sec_test_temp_kc_path(path, sizeof(path), "B97-kc");
    unlink(path);
    SecKeychainRef kc = NULL;
    OSStatus st = SecKeychainCreate(path, 4, "pass", false, NULL, &kc);
    printf("kcrw-create: status=%d nonnull=%d\n", (int)st, kc ? 1 : 0);
    if (!kc)
        return;
    SecKeychainStatus ks = 0;
    st = SecKeychainGetStatus(kc, &ks);
    printf("kcrw-status: status=%d value=0x%x\n", (int)st, (unsigned)ks);
    char got[1024];
    UInt32 gotLen = sizeof(got);
    st = SecKeychainGetPath(kc, &gotLen, got);
    printf("kcrw-path: status=%d len-positive=%d\n", (int)st, gotLen > 0 ? 1 : 0);
    CFMutableDictionaryRef add = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(add, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("B97-svc"));
    CFDictionarySetValue(add, kSecAttrAccount, CFSTR("acct"));
    CFDataRef pw = CFDataCreate(NULL, (const UInt8 *)"secret", 6);
    CFDictionarySetValue(add, kSecValueData, pw);
    CFDictionarySetValue(add, kSecUseKeychain, kc);
    CFTypeRef res = NULL;
    st = SecItemAdd(add, &res);
    printf("kcrw-add: status=%d result=%d is-item=%d\n", (int)st, res ? 1 : 0,
        res && CFGetTypeID(res) == SecKeychainItemGetTypeID() ? 1 : 0);
    if (res) {
        CFRelease(res);
        res = NULL;
    }
    st = SecItemAdd(add, NULL);
    printf("kcrw-add-dup: status=%d\n", (int)st);
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("B97-svc"));
    CFArrayRef search = CFArrayCreate(NULL, (const void **)&kc, 1, &kCFTypeArrayCallBacks);
    CFDictionarySetValue(q, kSecMatchSearchList, search);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    st = SecItemCopyMatching(q, &res);
    printf("kcrw-copy-data: status=%d result=%d eq=%d\n", (int)st, res ? 1 : 0,
        res && CFGetTypeID(res) == CFDataGetTypeID() && CFEqual(res, pw) ? 1 : 0);
    if (res) {
        CFRelease(res);
        res = NULL;
    }
    CFDictionaryRemoveValue(q, kSecReturnData);
    CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    st = SecItemCopyMatching(q, &res);
    printf("kcrw-copy-attrs: status=%d\n", (int)st);
    if (res && CFGetTypeID(res) == CFDictionaryGetTypeID()) {
        CFDictionaryRef ad = res;
        print_keys("kcrw-attr-keys", ad);
        CFTypeRef sv = CFDictionaryGetValue(ad, kSecAttrService);
        CFTypeRef av = CFDictionaryGetValue(ad, kSecAttrAccount);
        printf("kcrw-attr-values: service-eq=%d account-eq=%d has-label=%d\n",
            sv && CFEqual(sv, CFSTR("B97-svc")) ? 1 : 0,
            av && CFEqual(av, CFSTR("acct")) ? 1 : 0,
            CFDictionaryGetValue(ad, kSecAttrLabel) ? 1 : 0);
    } else {
        printf("kcrw-attrs-type: %d\n", res ? 1 : 0);
    }
    if (res) {
        CFRelease(res);
        res = NULL;
    }
    CFDictionaryRemoveValue(q, kSecReturnAttributes);
    CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue);
    st = SecItemCopyMatching(q, &res);
    printf("kcrw-copy-ref: status=%d result=%d is-item=%d\n", (int)st, res ? 1 : 0,
        res && CFGetTypeID(res) == SecKeychainItemGetTypeID() ? 1 : 0);
    if (res) {
        CFRelease(res);
        res = NULL;
    }
    CFDictionaryRemoveValue(q, kSecReturnRef);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll);
    CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    st = SecItemCopyMatching(q, &res);
    printf("kcrw-copy-all: status=%d result=%d is-array=%d count=%ld\n", (int)st, res ? 1 : 0,
        res && CFGetTypeID(res) == CFArrayGetTypeID() ? 1 : 0,
        res && CFGetTypeID(res) == CFArrayGetTypeID() ? (long)CFArrayGetCount(res) : -1L);
    if (res) {
        CFRelease(res);
        res = NULL;
    }
    CFMutableDictionaryRef upd = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef pw2 = CFDataCreate(NULL, (const UInt8 *)"new", 3);
    CFDictionarySetValue(upd, kSecValueData, pw2);
    st = SecItemUpdate(q, upd);
    printf("kcrw-update: status=%d\n", (int)st);
    st = SecItemDelete(q);
    printf("kcrw-delete: status=%d\n", (int)st);
    st = SecItemDelete(q);
    printf("kcrw-delete2: status=%d\n", (int)st);
    CFDictionarySetValue(q, kSecClass, CFSTR("no-such-class"));
    st = SecItemCopyMatching(q, &res);
    printf("kcrw-bad-class: status=%d\n", (int)st);
    st = SecItemCopyMatching(NULL, &res);
    printf("kcrw-null-query: status=%d\n", (int)st);
    CFDictionarySetValue(add, kSecAttrAccessible, CFSTR("bogus-accessible"));
    st = SecItemAdd(add, NULL);
    printf("kcrw-add-bad-accessible: status=%d\n", (int)st);
    CFDictionaryRemoveValue(add, kSecAttrAccessible);
    CFDictionaryRemoveValue(add, kSecValueData);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("B97-svc2"));
    st = SecItemAdd(add, NULL);
    printf("kcrw-add-no-data: status=%d\n", (int)st);
    CFRelease(upd);
    CFRelease(pw2);
    CFRelease(search);
    CFRelease(q);
    CFRelease(add);
    CFRelease(pw);

    SecKeychainItemRef item = NULL;
    st = SecKeychainAddGenericPassword(kc, 4, "svc2", 5, "acct2", 5, "pass2", &item);
    printf("kcrw-classic-add: status=%d item=%d\n", (int)st, item ? 1 : 0);
    UInt32 outLen = 0;
    void *outData = NULL;
    SecKeychainItemRef found = NULL;
    st = SecKeychainFindGenericPassword(kc, 4, "svc2", 5, "acct2", &outLen, &outData, &found);
    printf("kcrw-classic-find: status=%d len=%u eq=%d item=%d\n", (int)st, (unsigned)outLen,
        outData && outLen == 5 && memcmp(outData, "pass2", 5) == 0 ? 1 : 0, found ? 1 : 0);
    if (outData)
        SecKeychainItemFreeContent(NULL, outData);
    st = SecKeychainFindGenericPassword(kc, 4, "svc2", 4, "nope", NULL, NULL, NULL);
    printf("kcrw-classic-missing: status=%d\n", (int)st);
    if (found) {
        st = SecKeychainItemModifyContent(found, NULL, 3, "new");
        printf("kcrw-classic-modify: status=%d\n", (int)st);
        st = SecKeychainItemDelete(found);
        printf("kcrw-classic-delete: status=%d\n", (int)st);
        CFRelease(found);
    }
    if (item)
        CFRelease(item);

    st = SecKeychainLock(kc);
    printf("kcrw-lock: status=%d\n", (int)st);
    st = SecKeychainUnlock(kc, 3, "bad", true);
    printf("kcrw-unlock-bad: status=%d\n", (int)st);
    st = SecKeychainUnlock(kc, 4, "pass", true);
    printf("kcrw-unlock: status=%d\n", (int)st);
    SecKeychainDelete(kc);
    CFRelease(kc);
    unlink(path);
}

/* ---- certificate DER parsing matrix ---- */

static void
cert_der(void)
{
    const struct { const char *name; const uint8_t *der; size_t len; } all[] = {
        { "leaf-rsa", cert_leaf_rsa, cert_leaf_rsa_len },
        { "ca-ec", cert_ca_ec, cert_ca_ec_len },
        { "expired", cert_expired_rsa, cert_expired_rsa_len },
        { "nosan", cert_nosan_cn, cert_nosan_cn_len },
        { "multi-cn", cert_multi_cn, cert_multi_cn_len },
    };
    static const char *modes[] = {
        "empty", "trunc1", "trunc2", "trunc5", "trunc-half", "trunc-last",
        "flip-half", "flip-len", "trailing",
    };
    for (unsigned c = 0; c < sizeof(all) / sizeof(all[0]); c++) {
        for (unsigned m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
            uint8_t buf[4096];
            size_t n = 0;
            const uint8_t *src = all[c].der;
            size_t len = all[c].len;
            if (strcmp(modes[m], "empty") == 0) {
                n = 0;
            } else if (strncmp(modes[m], "trunc", 5) == 0) {
                size_t cut = 0;
                if (strcmp(modes[m], "trunc1") == 0) cut = 1;
                else if (strcmp(modes[m], "trunc2") == 0) cut = 2;
                else if (strcmp(modes[m], "trunc5") == 0) cut = 5;
                else if (strcmp(modes[m], "trunc-half") == 0) cut = len / 2;
                else cut = len - 1;
                if (cut > len) cut = len;
                memcpy(buf, src, cut);
                n = cut;
            } else if (strcmp(modes[m], "flip-half") == 0) {
                memcpy(buf, src, len);
                buf[len / 2] ^= 0xff;
                n = len;
            } else if (strcmp(modes[m], "flip-len") == 0) {
                memcpy(buf, src, len);
                buf[1] ^= 0xff;
                n = len;
            } else {
                memcpy(buf, src, len);
                buf[len] = 0;
                n = len + 1;
            }
            CFDataRef d = CFDataCreate(NULL, buf, (CFIndex)n);
            SecCertificateRef cert = SecCertificateCreateWithData(NULL, d);
            if (cert) {
                printf("certder[%s %s]: nonnull len=%ld version=%ld\n", all[c].name, modes[m],
                    (long)SecCertificateGetLength(cert), (long)SecCertificateVersion(cert));
                CFRelease(cert);
            } else {
                printf("certder[%s %s]: NULL\n", all[c].name, modes[m]);
            }
            CFRelease(d);
        }
    }
}

/* ---- trust metadata edges ---- */

static void
tr_more(void)
{
    CFArrayRef anchors = NULL;
    OSStatus st = SecTrustCopyAnchorCertificates(&anchors);
    printf("trustm-anchors: status=%d nonnull=%d count-positive=%d\n", (int)st, anchors ? 1 : 0,
        anchors && CFArrayGetCount(anchors) > 0 ? 1 : 0);
    if (anchors)
        CFRelease(anchors);
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef ssl = SecPolicyCreateSSL(true, CFSTR("example.com"));
    SecPolicyRef pols[] = { basic, ssl };
    CFArrayRef parr = CFArrayCreate(NULL, (const void **)pols, 2, &kCFTypeArrayCallBacks);
    SecTrustRef t = NULL;
    st = SecTrustCreateWithCertificates(certs[0], parr, &t);
    printf("trustm-create: status=%d nonnull=%d\n", (int)st, t ? 1 : 0);
    if (t) {
        CFArrayRef got = NULL;
        st = SecTrustCopyPolicies(t, &got);
        printf("trustm-policies: status=%d count=%ld\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L);
        if (got)
            CFRelease(got);
        printf("trustm-cert[0]: %s\n", SecTrustGetCertificateAtIndex(t, 0) ? "nonnull" : "NULL");
        SecKeyRef pk = SecTrustCopyPublicKey(t);
        printf("trustm-public: %s block=%zu\n", pk ? "nonnull" : "NULL", pk ? (size_t)SecKeyGetBlockSize(pk) : (size_t)0);
        if (pk)
            CFRelease(pk);
        st = SecTrustSetPolicies(t, basic);
        printf("trustm-set-policy: status=%d\n", (int)st);
        st = SecTrustCopyPolicies(t, &got);
        printf("trustm-policies2: status=%d count=%ld\n", (int)st, got ? (long)CFArrayGetCount(got) : -1L);
        if (got)
            CFRelease(got);
        CFDateRef date = CFDateCreate(NULL, 760000000.0);
        st = SecTrustSetVerifyDate(t, date);
        printf("trustm-date: status=%d get=%.0f\n", (int)st, (double)SecTrustGetVerifyTime(t));
        CFRelease(date);
        st = SecTrustSetAnchorCertificatesOnly(t, false);
        printf("trustm-anchors-not-only: status=%d\n", (int)st);
        st = SecTrustSetOptions(t, 0);
        printf("trustm-options0: status=%d\n", (int)st);
        st = SecTrustSetNetworkFetchAllowed(t, true);
        Boolean nf = false;
        OSStatus st2 = SecTrustGetNetworkFetchAllowed(t, &nf);
        printf("trustm-fetch: set=%d get=%d allow=%d\n", (int)st, (int)st2, nf ? 1 : 0);
        SecTrustSetNetworkFetchAllowed(t, false);
        CFDictionaryRef res = SecTrustCopyResult(t);
        printf("trustm-result: count=%ld\n", res ? (long)CFDictionaryGetCount(res) : -1L);
        if (res) {
            print_keys("trustm-result-keys", res);
            CFRelease(res);
        }
        CFRelease(t);
    }
    CFArrayRef empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    SecTrustRef te = NULL;
    st = SecTrustCreateWithCertificates(empty, NULL, &te);
    printf("trustm-create-empty: status=%d nonnull=%d\n", (int)st, te ? 1 : 0);
    if (te)
        CFRelease(te);
    CFRelease(empty);
    CFRelease(parr);
    CFRelease(ssl);
    CFRelease(basic);
}

/* ---- generated key algorithm/attribute matrix ---- */

static void
key_gen(void)
{
    const struct { const char *tag; CFStringRef type; int bits; } cases[] = {
        { "rsa1024", kSecAttrKeyTypeRSA, 1024 },
        { "rsa2048", kSecAttrKeyTypeRSA, 2048 },
        { "ec256", kSecAttrKeyTypeECSECPrimeRandom, 256 },
        { "ec384", kSecAttrKeyTypeECSECPrimeRandom, 384 },
        { "ec521", kSecAttrKeyTypeECSECPrimeRandom, 521 },
    };
    const struct { const char *tag; SecKeyOperationType op; SecKeyAlgorithm alg; } algs[] = {
        { "sign-rsa256", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 },
        { "verify-rsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 },
        { "sign-pss256", kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePSSSHA256 },
        { "encrypt-oaep256", kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256 },
        { "decrypt-oaep256", kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256 },
        { "sign-ecdsa256", kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256 },
        { "verify-ecdsa256", kSecKeyOperationTypeVerify, kSecKeyAlgorithmECDSASignatureMessageX962SHA256 },
        { "keyexchange-ecdh", kSecKeyOperationTypeKeyExchange, kSecKeyAlgorithmECDHKeyExchangeStandard },
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFMutableDictionaryRef a = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int bits = cases[i].bits;
        CFNumberRef bn = CFNumberCreate(NULL, kCFNumberIntType, &bits);
        CFDictionarySetValue(a, kSecAttrKeyType, cases[i].type);
        CFDictionarySetValue(a, kSecAttrKeySizeInBits, bn);
        CFErrorRef e = NULL;
        SecKeyRef k = SecKeyCreateRandomKey(a, &e);
        printf("kg[%s]: nonnull=%d err=%ld", cases[i].tag, k ? 1 : 0,
            e ? (long)CFErrorGetCode(e) : 0L);
        if (e) {
            CFRelease(e);
            e = NULL;
        }
        if (k) {
            printf(" block=%zu", (size_t)SecKeyGetBlockSize(k));
            int size = 0;
            CFStringRef cls = NULL;
            CFDictionaryRef at = SecKeyCopyAttributes(k);
            if (at) {
                CFNumberRef num = CFDictionaryGetValue(at, kSecAttrKeySizeInBits);
                if (num)
                    CFNumberGetValue(num, kCFNumberIntType, &size);
                cls = CFDictionaryGetValue(at, kSecAttrKeyClass);
                printf(" size=%d priv=%d attrs=%ld", size,
                    cls && CFEqual(cls, kSecAttrKeyClassPrivate) ? 1 : 0, (long)CFDictionaryGetCount(at));
                CFRelease(at);
            }
            SecKeyRef pub = SecKeyCopyPublicKey(k);
            printf(" pub=%d", pub ? 1 : 0);
            if (pub) {
                printf(" pub-block=%zu", (size_t)SecKeyGetBlockSize(pub));
                CFDictionaryRef pa = SecKeyCopyAttributes(pub);
                if (pa) {
                    CFStringRef pc = CFDictionaryGetValue(pa, kSecAttrKeyClass);
                    printf(" pubclass=%d", pc && CFEqual(pc, kSecAttrKeyClassPublic) ? 1 : 0);
                    CFRelease(pa);
                }
                if (cases[i].type == kSecAttrKeyTypeECSECPrimeRandom) {
                    CFDataRef pe = SecKeyCopyExternalRepresentation(pub, NULL);
                    printf(" pubext=%ld", pe ? (long)CFDataGetLength(pe) : -1L);
                    if (pe)
                        CFRelease(pe);
                }
                CFRelease(pub);
            }
            printf("\nkg-alg[%s]:", cases[i].tag);
            for (unsigned j = 0; j < sizeof(algs) / sizeof(algs[0]); j++)
                printf(" %s=%d", algs[j].tag,
                    SecKeyIsAlgorithmSupported(k, algs[j].op, algs[j].alg) ? 1 : 0);
            putchar('\n');
            CFDataRef msg = CFDataCreate(NULL, (const UInt8 *)"eden", 4);
            e = NULL;
            CFDataRef sig = SecKeyCreateSignature(k, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &e);
            printf("kg-sign[%s]: nonnull=%d err=%ld\n", cases[i].tag, sig ? 1 : 0,
                e ? (long)CFErrorGetCode(e) : 0L);
            if (sig) {
                SecKeyRef pv = SecKeyCopyPublicKey(k);
                Boolean ok = pv ? SecKeyVerifySignature(pv, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig, NULL) : false;
                printf("kg-verify[%s]: ok=%d\n", cases[i].tag, ok ? 1 : 0);
                if (pv)
                    CFRelease(pv);
                CFRelease(sig);
            }
            if (e) {
                CFRelease(e);
                e = NULL;
            }
            CFDataRef sig2 = SecKeyCreateSignature(k, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, msg, &e);
            printf("kg-sign-wrongalg[%s]: nonnull=%d err=%ld\n", cases[i].tag, sig2 ? 1 : 0,
                e ? (long)CFErrorGetCode(e) : 0L);
            if (sig2)
                CFRelease(sig2);
            if (e) {
                CFRelease(e);
                e = NULL;
            }
            CFRelease(msg);
            CFRelease(k);
        } else {
            putchar('\n');
        }
        CFRelease(bn);
        CFRelease(a);
    }
    uint8_t raw[32];
    for (int i = 0; i < 32; i++)
        raw[i] = (uint8_t)(i * 7 + 1);
    CFDataRef kd = CFDataCreate(NULL, raw, 32);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kSecAttrKeyType, kSecAttrKeyTypeAES);
    CFDictionarySetValue(attrs, kSecAttrKeyClass, kSecAttrKeyClassSymmetric);
    int bits = 256;
    CFNumberRef bn = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    CFDictionarySetValue(attrs, kSecAttrKeySizeInBits, bn);
    CFErrorRef e = NULL;
    SecKeyRef ak = SecKeyCreateWithData(kd, attrs, &e);
    printf("kg-aes-import: nonnull=%d err=%ld\n", ak ? 1 : 0, e ? (long)CFErrorGetCode(e) : 0L);
    if (ak)
        CFRelease(ak);
    if (e)
        CFRelease(e);
    CFRelease(bn);
    CFRelease(attrs);
    CFRelease(kd);
}

/* ---- transform chaining, custom transforms, external form ---- */

static SecTransformInstanceBlock
tc_factory(CFStringRef name, SecTransformRef newTransform, SecTransformImplementationRef ref)
{
    (void)newTransform;
    printf("tc-factory: name-eq=%d\n", CFEqual(name, CFSTR("com.eden.b97.reverse")) ? 1 : 0);
    SecTransformInstanceBlock b = ^{
        CFErrorRef r = SecTransformSetDataAction(ref, kSecTransformActionProcessData,
            ^(CFTypeRef d) {
                printf("tc-data-action: %s\n", d ? "nonnull" : "NULL");
                if (!d)
                    return (CFTypeRef)NULL;
                if (CFGetTypeID(d) != CFDataGetTypeID())
                    return (CFTypeRef)CFErrorCreate(NULL, kSecTransformErrorDomain,
                        kSecTransformErrorInvalidInput, NULL);
                CFIndex n = CFDataGetLength((CFDataRef)d);
                uint8_t *buf = malloc((size_t)n);
                const uint8_t *p = CFDataGetBytePtr((CFDataRef)d);
                for (CFIndex i = 0; i < n; i++)
                    buf[i] = p[n - 1 - i];
                return (CFTypeRef)CFDataCreateWithBytesNoCopy(NULL, buf, n, kCFAllocatorMalloc);
            });
        return r;
    };
    return Block_copy(b);
}

static void
t_chain(void)
{
    CFDataRef d = CFDataCreate(NULL, (const UInt8 *)"eden-chain", 10);
    SecTransformRef sha = SecDigestTransformCreate(kSecDigestSHA1, 0, NULL);
    SecTransformRef b64 = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
    SecTransformRef other = SecDigestTransformCreate(kSecDigestMD5, 0, NULL);
    SecGroupTransformRef g = SecTransformCreateGroupTransform();
    printf("tc-create: sha=%d b64=%d other=%d group=%d\n", sha ? 1 : 0, b64 ? 1 : 0,
        other ? 1 : 0, g ? 1 : 0);
    if (sha && b64 && g) {
        CFErrorRef e = NULL;
        SecTransformRef conn = SecTransformConnectTransforms(sha, kSecTransformOutputAttributeName,
            b64, kSecTransformInputAttributeName, g, &e);
        printf("tc-connect: nonnull=%d err=%ld\n", conn ? 1 : 0, e ? (long)CFErrorGetCode(e) : 0L);
        if (e) {
            CFRelease(e);
            e = NULL;
        }
        SecTransformSetAttribute(sha, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r = SecTransformExecute(b64, &e);
        printf("tc-exec: nonnull=%d err=%ld\n", r ? 1 : 0, e ? (long)CFErrorGetCode(e) : 0L);
        if (r) {
            if (CFGetTypeID(r) == CFDataGetTypeID())
                print_data("tc-out", (CFDataRef)r);
            else
                printf("tc-out-type: %d\n", CFGetTypeID(r) == CFStringGetTypeID() ? 1 : 0);
            CFRelease(r);
        }
        if (e) {
            CFRelease(e);
            e = NULL;
        }
        printf("tc-find-sha1: %d\n", SecTransformFindByName(g, kSecDigestSHA1) ? 1 : 0);
        printf("tc-find-nope: %d\n", SecTransformFindByName(g, CFSTR("no-such-transform")) ? 1 : 0);
        CFErrorRef de = SecTransformDisconnectTransforms(sha, kSecTransformOutputAttributeName,
            b64, kSecTransformInputAttributeName);
        printf("tc-disconnect: err=%d code=%ld\n", de ? 1 : 0, de ? (long)CFErrorGetCode(de) : 0L);
        if (de)
            CFRelease(de);
    }
    if (g)
        CFRelease(g);
    if (other)
        CFRelease(other);
    if (b64)
        CFRelease(b64);
    if (sha)
        CFRelease(sha);
    SecTransformRef d1 = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    if (d1) {
        SecTransformSetAttribute(d1, kSecTransformInputAttributeName, d, NULL);
        CFDictionaryRef ext = SecTransformCopyExternalRepresentation(d1);
        printf("tc-ext: is-dict=%d count=%ld\n",
            ext && CFGetTypeID(ext) == CFDictionaryGetTypeID() ? 1 : 0,
            ext && CFGetTypeID(ext) == CFDictionaryGetTypeID() ? (long)CFDictionaryGetCount(ext) : -1L);
        if (ext) {
            CFRelease(ext);
        }
        CFErrorRef e3 = NULL;
        Boolean ok = SecTransformSetAttribute(d1, CFSTR("NO-SUCH-ATTR"), CFSTR("x"), &e3);
        printf("tc-set-unknown: ok=%d err=%ld\n", ok ? 1 : 0, e3 ? (long)CFErrorGetCode(e3) : 0L);
        if (e3)
            CFRelease(e3);
        CFRelease(d1);
    }
    CFTypeRef nd = SecTransformNoData();
    printf("tc-nodata: nonnull=%d eq=%d\n", nd ? 1 : 0,
        nd && SecTransformNoData() && CFEqual(nd, SecTransformNoData()) ? 1 : 0);
    CFErrorRef e4 = NULL;
    Boolean reg = SecTransformRegister(CFSTR("com.eden.b97.reverse"), &tc_factory, &e4);
    printf("tc-register: ok=%d err=%ld\n", reg ? 1 : 0, e4 ? (long)CFErrorGetCode(e4) : 0L);
    if (e4) {
        CFRelease(e4);
        e4 = NULL;
    }
    SecTransformRef t = SecTransformCreate(CFSTR("com.eden.b97.reverse"), &e4);
    printf("tc-custom-create: nonnull=%d err=%ld\n", t ? 1 : 0, e4 ? (long)CFErrorGetCode(e4) : 0L);
    if (e4) {
        CFRelease(e4);
        e4 = NULL;
    }
    if (t) {
        SecTransformSetAttribute(t, kSecTransformInputAttributeName, d, NULL);
        CFTypeRef r = SecTransformExecute(t, &e4);
        CFDataRef want = CFDataCreate(NULL, (const UInt8 *)"niahc-nede", 10);
        printf("tc-custom-exec: nonnull=%d err=%ld eq=%d\n", r ? 1 : 0,
            e4 ? (long)CFErrorGetCode(e4) : 0L, r && CFEqual(r, want) ? 1 : 0);
        if (r)
            CFRelease(r);
        if (e4) {
            CFRelease(e4);
            e4 = NULL;
        }
        CFRelease(want);
        CFDictionaryRef ext = SecTransformCopyExternalRepresentation(t);
        printf("tc-custom-ext: nonnull=%d", ext ? 1 : 0);
        if (!ext)
            printf(" null");
        else if (CFGetTypeID(ext) == CFDictionaryGetTypeID())
            printf(" dict count=%ld", (long)CFDictionaryGetCount(ext));
        else if (CFGetTypeID(ext) == CFErrorGetTypeID())
            printf(" error domain-eq=%d code=%ld",
                CFEqual(CFErrorGetDomain((CFErrorRef)ext), kSecTransformErrorDomain) ? 1 : 0,
                (long)CFErrorGetCode((CFErrorRef)ext));
        else
            printf(" other");
        printf("\n");
        if (ext)
            CFRelease(ext);
        CFRelease(t);
    }
    CFRelease(d);
}

/* ---- certificate OID value matrix ---- */

static const char *
cv_type_name(CFTypeRef v)
{
    if (!v)
        return "null";
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) return "string";
    if (t == CFNumberGetTypeID()) return "number";
    if (t == CFDataGetTypeID()) return "data";
    if (t == CFDateGetTypeID()) return "date";
    if (t == CFArrayGetTypeID()) return "array";
    if (t == CFDictionaryGetTypeID()) return "dict";
    if (t == CFBooleanGetTypeID()) return "bool";
    return "other";
}

static void
cv_print_value(const char *tag, CFTypeRef v)
{
    printf("%s: type=%s ", tag, cv_type_name(v));
    if (!v) {
        putchar('\n');
        return;
    }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        CFIndex max = CFStringGetMaximumSizeForEncoding(CFStringGetLength(v), kCFStringEncodingUTF8) + 1;
        char *b = malloc((size_t)max);
        if (b && CFStringGetCString(v, b, max, kCFStringEncodingUTF8))
            print_escaped(b);
        free(b);
    } else if (t == CFNumberGetTypeID()) {
        long long n = 0;
        CFNumberGetValue(v, kCFNumberLongLongType, &n);
        printf("num=%lld", n);
    } else if (t == CFDataGetTypeID()) {
        printf("len=%ld", (long)CFDataGetLength(v));
    } else if (t == CFDateGetTypeID()) {
        printf("abs=%.0f", (double)CFDateGetAbsoluteTime(v));
    } else if (t == CFArrayGetTypeID()) {
        CFArrayRef a = v;
        printf("count=%ld", (long)CFArrayGetCount(a));
        for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 8; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex(a, i);
            printf(" [%ld]=%s", (long)i, cv_type_name(e));
            if (e && CFGetTypeID(e) == CFDictionaryGetTypeID())
                printf("/%ld", (long)CFDictionaryGetCount(e));
            else if (e && CFGetTypeID(e) == CFStringGetTypeID()) {
                char b[128];
                if (CFStringGetCString(e, b, sizeof(b), kCFStringEncodingUTF8)) {
                    putchar('/');
                    print_escaped(b);
                }
            }
        }
    } else if (t == CFDictionaryGetTypeID()) {
        printf("count=%ld ", (long)CFDictionaryGetCount(v));
        print_keys("keys", v);
        cv_print_value("label", CFDictionaryGetValue(v, CFSTR("label")));
        cv_print_value("value", CFDictionaryGetValue(v, CFSTR("value")));
        return;
    }
    putchar('\n');
}

static void
cert_values(void)
{
    const struct { const char *name; const uint8_t *der; size_t len; } all[] = {
        { "leaf-rsa", cert_leaf_rsa, cert_leaf_rsa_len },
        { "ca-ec", cert_ca_ec, cert_ca_ec_len },
        { "multi-cn", cert_multi_cn, cert_multi_cn_len },
    };
    CFStringRef oids[] = {
        kSecOIDX509V1Version, kSecOIDX509V1SerialNumber, kSecOIDX509V1SubjectName,
        kSecOIDX509V1ValidityNotBefore, kSecOIDX509V1ValidityNotAfter,
        kSecOIDX509V1SignatureAlgorithm, kSecOIDSubjectAltName, kSecOIDBasicConstraints,
        kSecOIDKeyUsage, kSecOIDX509V1IssuerName,
    };
    CFArrayRef oa = CFArrayCreate(NULL, (const void **)oids, sizeof(oids) / sizeof(oids[0]),
        &kCFTypeArrayCallBacks);
    for (unsigned c = 0; c < sizeof(all) / sizeof(all[0]); c++) {
        CFDataRef d = CFDataCreate(NULL, all[c].der, (CFIndex)all[c].len);
        SecCertificateRef cert = SecCertificateCreateWithData(NULL, d);
        printf("cv[%s]: cert=%d\n", all[c].name, cert ? 1 : 0);
        if (cert) {
            CFErrorRef e = NULL;
            CFDictionaryRef v = SecCertificateCopyValues(cert, oa, &e);
            printf("cv-values: nonnull=%d err=%ld count=%ld\n", v ? 1 : 0,
                e ? (long)CFErrorGetCode(e) : 0L, v ? (long)CFDictionaryGetCount(v) : -1L);
            if (v) {
                for (unsigned i = 0; i < sizeof(oids) / sizeof(oids[0]); i++) {
                    char tag[64];
                    snprintf(tag, sizeof(tag), "cv[%s oid%u]", all[c].name, i);
                    CFTypeRef x = CFDictionaryGetValue(v, oids[i]);
                    cv_print_value(tag, x);
                }
                CFRelease(v);
            }
            if (e)
                CFRelease(e);
            CFRelease(cert);
        }
        CFRelease(d);
    }
    CFRelease(oa);
}

/* ---- dynamic code info and validity edges ---- */

static void
sc_dynamic(void)
{
    SecCodeRef self = NULL;
    OSStatus st = SecCodeCopySelf(0, &self);
    printf("scd-self: status=%d nonnull=%d\n", (int)st, self ? 1 : 0);
    if (!self)
        return;
    CFURLRef path = NULL;
    st = SecCodeCopyPath(self, 0, &path);
    char pbuf[1024];
    Boolean isPath = path ? CFURLGetFileSystemRepresentation(path, false, (UInt8 *)pbuf, sizeof(pbuf)) : false;
    printf("scd-path: status=%d nonnull=%d file-url=%d\n", (int)st, path ? 1 : 0, isPath ? 1 : 0);
    if (path)
        CFRelease(path);
    CFDictionaryRef info = NULL;
    st = SecCodeCopySigningInformation(self, kSecCSSigningInformation | kSecCSDynamicInformation, &info);
    printf("scd-info: status=%d nonnull=%d count=%ld\n", (int)st, info ? 1 : 0,
        info ? (long)CFDictionaryGetCount(info) : -1L);
    if (info) {
        static const char *keys[] = {
            "format", "identifier", "flags", "unique", "cdhashes", "cdhashes-full",
            "digest-algorithm", "digest-algorithms", "designated", "reqdata", "certs",
            "platform", "source", "runtime", "team", "entitlements", "status", "main-executable",
        };
        for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
            CFStringRef k = CFStringCreateWithCString(NULL, keys[i], kCFStringEncodingUTF8);
            printf("scd-key[%s]: present=%d\n", keys[i],
                k && CFDictionaryGetValue(info, k) ? 1 : 0);
            if (k)
                CFRelease(k);
        }
        print_cf("scd-format", CFDictionaryGetValue(info, kSecCodeInfoFormat));
        print_cf("scd-digest-alg", CFDictionaryGetValue(info, kSecCodeInfoDigestAlgorithm));
        CFRelease(info);
    }
    printf("scd-valid: status=%d\n", (int)SecCodeCheckValidity(self, 0, NULL));
    SecStaticCodeRef ss = NULL;
    st = SecCodeCopyStaticCode(self, 0, &ss);
    printf("scd-static: status=%d nonnull=%d\n", (int)st, ss ? 1 : 0);
    if (ss)
        CFRelease(ss);
    CFRelease(self);
}

/* ---- authorization NULL/invalid argument edges ---- */

static void
authz_errs(void)
{
    printf("authz-free-null: %d\n", (int)AuthorizationFree(NULL, kAuthorizationFlagDefaults));
    CFDictionaryRef d = NULL;
    OSStatus st = AuthorizationRightGet(NULL, &d);
    printf("authz-right-null: status=%d result=%d\n", (int)st, d ? 1 : 0);
    if (d)
        CFRelease(d);
    printf("authz-info-null: %d\n", (int)AuthorizationCopyInfo(NULL, NULL, NULL));
    printf("authz-freeset-null: %d\n", (int)AuthorizationFreeItemSet(NULL));
}

/* ---- CMS decode matrix ---- */

static void
cms_matrix(void)
{
    CMSDecoderRef dec = NULL;
    OSStatus st = CMSDecoderCreate(&dec);
    printf("cms-create: status=%d nonnull=%d\n", (int)st, dec ? 1 : 0);
    if (dec) {
        st = CMSDecoderUpdateMessage(dec, b97_cms, b97_cms_len);
        printf("cms-update: status=%d\n", (int)st);
        st = CMSDecoderFinalizeMessage(dec);
        printf("cms-final: status=%d\n", (int)st);
        size_t n = 0;
        st = CMSDecoderGetNumSigners(dec, &n);
        printf("cms-signers: status=%d count=%zu\n", (int)st, n);
        CFDataRef content = NULL;
        st = CMSDecoderCopyContent(dec, &content);
        printf("cms-content: status=%d nonnull=%d eq=%d\n", (int)st, content ? 1 : 0,
            content && CFDataGetLength(content) == 5 &&
            memcmp(CFDataGetBytePtr(content), "hello", 5) == 0 ? 1 : 0);
        if (content)
            CFRelease(content);
        CFArrayRef certs = NULL;
        st = CMSDecoderCopyAllCerts(dec, &certs);
        printf("cms-certs: status=%d count=%ld\n", (int)st,
            certs ? (long)CFArrayGetCount(certs) : -1L);
        if (certs)
            CFRelease(certs);
        SecCertificateRef signer = NULL;
        st = CMSDecoderCopySignerCert(dec, 0, &signer);
        printf("cms-signer-cert: status=%d nonnull=%d\n", (int)st, signer ? 1 : 0);
        if (signer)
            CFRelease(signer);
        CMSSignerStatus signerStatus = (CMSSignerStatus)0;
        OSStatus verifyCode = 0;
        SecTrustRef trust = NULL;
        SecPolicyRef pol = SecPolicyCreateBasicX509();
        st = CMSDecoderCopySignerStatus(dec, 0, pol, false, &signerStatus, &trust, &verifyCode);
        printf("cms-signer-status: status=%d signer=%d trust=%d verify=%d\n", (int)st,
            (int)signerStatus, trust ? 1 : 0, (int)verifyCode);
        if (trust)
            CFRelease(trust);
        if (pol)
            CFRelease(pol);
        signer = NULL;
        st = CMSDecoderCopySignerCert(dec, 5, &signer);
        printf("cms-signer-cert-oob: status=%d nonnull=%d\n", (int)st, signer ? 1 : 0);
        if (signer)
            CFRelease(signer);
        CFRelease(dec);
    }
    const struct { const char *tag; const uint8_t *p; size_t n; } bad[] = {
        { "trunc-half", b97_cms, b97_cms_len / 2 },
        { "trunc-last", b97_cms, b97_cms_len - 1 },
        { "garbage", (const uint8_t *)"garbage", 7 },
        { "empty", b97_cms, 0 },
    };
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CMSDecoderRef bd = NULL;
        st = CMSDecoderCreate(&bd);
        OSStatus up = bd ? CMSDecoderUpdateMessage(bd, bad[i].p, bad[i].n) : (OSStatus)-999;
        OSStatus fin = bd ? CMSDecoderFinalizeMessage(bd) : (OSStatus)-999;
        size_t bn = 0;
        OSStatus sn = bd ? CMSDecoderGetNumSigners(bd, &bn) : (OSStatus)-999;
        printf("cms-bad[%s]: create=%d update=%d final=%d signers=%d/%zu\n", bad[i].tag,
            (int)st, (int)up, (int)fin, (int)sn, bn);
        if (bd)
            CFRelease(bd);
    }
    CMSEncoderRef enc = NULL;
    st = CMSEncoderCreate(&enc);
    printf("cms-enc-create: status=%d nonnull=%d\n", (int)st, enc ? 1 : 0);
    if (enc) {
        printf("cms-enc-detached: status=%d\n", (int)CMSEncoderSetHasDetachedContent(enc, true));
        printf("cms-enc-update: status=%d\n", (int)CMSEncoderUpdateContent(enc, "hello", 5));
        CFDataRef out = NULL;
        st = CMSEncoderCopyEncodedContent(enc, &out);
        printf("cms-enc-copy: status=%d nonnull=%d\n", (int)st, out ? 1 : 0);
        if (out)
            CFRelease(out);
        CFRelease(enc);
    }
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
    run("cert-meta", c_meta);
    run("trust-meta", tr_meta);
    run("requirement-data", r_req_data);
    run("static-code-flags", sc_flags);
    run("transform-more", t_more);
    run("policy-search2", p_policy_search2);
    run("key-more", k_more);
    run("keychain-lite", kc_lite);
    run("keychain-rw", kc_rw);
    run("cert-der", cert_der);
    run("trust-more", tr_more);
    run("key-gen", key_gen);
    run("transform-chain", t_chain);
    run("cert-values", cert_values);
    run("code-dynamic", sc_dynamic);
    run("authz-errs", authz_errs);
    run("cms-matrix", cms_matrix);
    return 0;
}
