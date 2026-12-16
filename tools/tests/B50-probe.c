// SPDX-License-Identifier: MPL-2.0
// B50 Security breadth probe: SecAsn1 SKIP/SAVE/high tag numbers and the
// aggregate SecImportExport formats (PKCS7, PKCS12, PEM sequence).
// One key=value line per check; deterministic.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if __has_include(<Security/SecAsn1Coder.h>)
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#endif
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "B45-cert.h"
#include "B50-fixtures.h"

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static void dump_item(const char *k, const SecAsn1Item *it) {
    printf("%s.len=%ld\n", k, it ? (long)it->Length : -1L);
    if (it && it->Data) printf("%s.hash=%08x\n", k, fnv1a(it->Data, it->Length));
    else printf("%s.data=%s\n", k, it ? "NULL" : "noitem");
}

static void decode_check(const char *k, SecAsn1CoderRef c, const uint8_t *der, size_t n, const SecAsn1Template *t, void *dst, size_t dstlen) {
    memset(dst, 0, dstlen);
    OSStatus st = SecAsn1Decode(c, der, n, t, dst);
    printf("%s.decode=%d\n", k, (int)st);
}

static void dump_cfdata(const char *k, CFDataRef d) {
    if (!d) { printf("%s=NULL\n", k); return; }
    CFIndex l = CFDataGetLength(d);
    printf("%s.len=%ld hash=%08x\n", k, (long)l, fnv1a(CFDataGetBytePtr(d), (size_t)l));
    const unsigned char *p = CFDataGetBytePtr(d);
    int text = 1;
    for (CFIndex i = 0; i < l && i < 64 && p[i] != '\n'; i++)
        if (p[i] < 0x20 || p[i] > 0x7e) { text = 0; break; }
    if (text) {
        char line[80] = "";
        for (CFIndex i = 0; i < l && i < (CFIndex)sizeof line - 1 && p[i] != '\n'; i++) line[i] = (char)p[i];
        printf("%s.head=%s\n", k, line);
    } else {
        printf("%s.first=", k);
        for (CFIndex i = 0; i < l && i < 16; i++) printf("%02x", p[i]);
        printf("\n");
    }
}

static char item_kind(CFTypeRef it) {
    if (!it) return '?';
    if (CFGetTypeID(it) == SecCertificateGetTypeID()) return 'C';
    if (CFGetTypeID(it) == SecKeyGetTypeID()) return 'K';
    if (CFGetTypeID(it) == SecIdentityGetTypeID()) return 'I';
    return 'O';
}

static void dump_items(const char *k, CFArrayRef a) {
    printf("%s.count=%ld\n", k, a ? (long)CFArrayGetCount(a) : -1L);
    if (!a) return;
    char kinds[32];
    CFIndex n = CFArrayGetCount(a);
    if (n > 31) n = 31;
    for (CFIndex i = 0; i < n; i++) kinds[i] = item_kind(CFArrayGetValueAtIndex(a, i));
    kinds[n] = 0;
    printf("%s.kinds=%s\n", k, kinds);
}

// ---------------------------------------------------------------- SecAsn1
struct Asn1Skip { SecAsn1Item skipped; SecAsn1Item num; };
static const SecAsn1Template skipTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1Skip) },
    { SEC_ASN1_SKIP, 0, NULL, 0 },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Skip, num), NULL, 0 },
    { 0, 0, NULL, 0 }
};

struct Asn1Rest { SecAsn1Item first; };
static const SecAsn1Template restTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1Rest) },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Rest, first), NULL, 0 },
    { SEC_ASN1_SKIP_REST, 0, NULL, 0 },
    { 0, 0, NULL, 0 }
};

struct Asn1Save { SecAsn1Item saved; SecAsn1Item num; };
static const SecAsn1Template saveTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1Save) },
    { SEC_ASN1_SAVE, offsetof(struct Asn1Save, saved), NULL, 0 },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Save, num), NULL, 0 },
    { 0, 0, NULL, 0 }
};

static const SecAsn1Template hiTagTemplate[] = {
    { SEC_ASN1_CONTEXT_SPECIFIC | 31, 0, NULL, sizeof(SecAsn1Item) },
    { 0, 0, NULL, 0 }
};

struct Asn1HiSeq { SecAsn1Item hi; SecAsn1Item num; };
static const SecAsn1Template hiSeqTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1HiSeq) },
    { SEC_ASN1_ANY, offsetof(struct Asn1HiSeq, hi), NULL, 0 },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1HiSeq, num), NULL, 0 },
    { 0, 0, NULL, 0 }
};

static void section_asn1(void) {
    SecAsn1CoderRef c = NULL;
    OSStatus st = SecAsn1CoderCreate(&c);
    printf("asn1.create=%d\n", (int)st);
    if (!c) return;

    // SKIP consumes one TLV; the next field decodes after it.
    uint8_t sk[] = { 0x30, 0x07, 0x0c, 0x02, 'h', 'i', 0x02, 0x01, 0x05 };
    struct Asn1Skip s;
    decode_check("asn1.skip", c, sk, sizeof sk, skipTemplate, &s, sizeof s);
    dump_item("asn1.skip.num", &s.num);
    dump_item("asn1.skip.skipped", &s.skipped);
    // SKIP with nothing left: the following INTEGER must fail.
    uint8_t sk2[] = { 0x30, 0x03, 0x02, 0x01, 0x05 };
    struct Asn1Skip s2;
    decode_check("asn1.skip.missing", c, sk2, sizeof sk2, skipTemplate, &s2, sizeof s2);

    // SKIP_REST ignores every following field.
    uint8_t sr[] = { 0x30, 0x08, 0x02, 0x01, 0x07, 0x0c, 0x01, 'x', 0x02, 0x01, 0x09 };
    struct Asn1Rest r;
    decode_check("asn1.skiprest", c, sr, sizeof sr, restTemplate, &r, sizeof r);
    dump_item("asn1.skiprest.first", &r.first);

    // SAVE stashes the encoded bytes of the next field, which still decodes.
    uint8_t sv[] = { 0x30, 0x03, 0x02, 0x01, 0x2a };
    struct Asn1Save v;
    decode_check("asn1.save", c, sv, sizeof sv, saveTemplate, &v, sizeof v);
    dump_item("asn1.save.saved", &v.saved);
    dump_item("asn1.save.num", &v.num);

    // High tag numbers: context [31] is two identifier bytes 9f 1f.
    uint8_t ht[] = { 0x9f, 0x1f, 0x03, 'a', 'b', 'c' };
    SecAsn1Item hi = { 0, NULL };
    decode_check("asn1.hitag31", c, ht, sizeof ht, hiTagTemplate, &hi, sizeof hi);
    dump_item("asn1.hitag31.item", &hi);
    // Context [128] cannot be expressed in a template; ANY must still take it.
    uint8_t ht2[] = { 0x9f, 0x81, 0x00, 0x02, 'h', 'i' };
    SecAsn1Item hi2 = { 0, NULL };
    decode_check("asn1.hitag128.any", c, ht2, sizeof ht2, kSecAsn1AnyTemplate, &hi2, sizeof hi2);
    dump_item("asn1.hitag128.item", &hi2);
    // A high-tag field inside a SEQUENCE, then an INTEGER.
    uint8_t ht3[] = { 0x30, 0x07, 0x9f, 0x1f, 0x01, 'x', 0x02, 0x01, 0x07 };
    struct Asn1HiSeq hs;
    decode_check("asn1.hitag.seq", c, ht3, sizeof ht3, hiSeqTemplate, &hs, sizeof hs);
    dump_item("asn1.hitag.seq.hi", &hs.hi);
    dump_item("asn1.hitag.seq.num", &hs.num);
    // SKIP consumes a multi-byte identifier whole.
    uint8_t ht4[] = { 0x30, 0x07, 0x9f, 0x1f, 0x01, 'x', 0x02, 0x01, 0x07 };
    struct Asn1Skip hk;
    decode_check("asn1.hitag.skip", c, ht4, sizeof ht4, skipTemplate, &hk, sizeof hk);
    dump_item("asn1.hitag.skip.num", &hk.num);
    // Truncated identifier: 9f with no continuation byte.
    uint8_t ht5[] = { 0x9f };
    SecAsn1Item hi5 = { 0, NULL };
    decode_check("asn1.hitag.trunc", c, ht5, sizeof ht5, kSecAsn1AnyTemplate, &hi5, sizeof hi5);

    SecAsn1CoderRelease(c);
}

// ------------------------------------------------------- SecImportExport
static void import_check(const char *k, CFDataRef data, SecExternalFormat fmtIn, SecItemImportExportFlags flags,
                         const SecItemImportExportKeyParameters *kp, SecKeychainRef kc) {
    SecExternalFormat fmt = fmtIn;
    SecExternalItemType type = kSecItemTypeUnknown;
    CFArrayRef items = NULL;
    OSStatus st = SecItemImport(data, NULL, &fmt, &type, flags, kp, kc, &items);
    printf("%s=%d fmt=%u type=%u\n", k, (int)st, (unsigned)fmt, (unsigned)type);
    dump_items(k, items);
    if (items) CFRelease(items);
}

static void export_check(const char *k, CFTypeRef items, SecExternalFormat fmt, SecItemImportExportFlags flags,
                         const SecItemImportExportKeyParameters *kp) {
    CFDataRef out = NULL;
    OSStatus st = SecItemExport(items, fmt, flags, kp, &out);
    printf("%s=%d\n", k, (int)st);
    dump_cfdata(k, out);
    if (out) CFRelease(out);
}

static void section_import(void) {
    CFDataRef cert = CFDataCreate(NULL, kB45CertDer, sizeof kB45CertDer);
    CFDataRef p7 = CFDataCreate(NULL, kB50Pkcs7Der, kB50Pkcs7DerLen);
    CFDataRef p12 = CFDataCreate(NULL, kB50Pkcs12Der, kB50Pkcs12DerLen);
    CFDataRef seq = CFDataCreate(NULL, kB50PemSeq, kB50PemSeqLen);

    SecItemImportExportKeyParameters kp;
    memset(&kp, 0, sizeof kp);
    kp.version = 0;
    kp.passphrase = CFSTR("b50pass");

    import_check("imp.pkcs7.hint", p7, kSecFormatPKCS7, 0, NULL, NULL);
    import_check("imp.pkcs7.sniff", p7, kSecFormatUnknown, 0, NULL, NULL);

    // No keychain: the host has no default keychain in this environment, so a
    // private-key container is refused; a certificate-only one still parses.
    import_check("imp.pkcs12.hint", p12, kSecFormatPKCS12, 0, &kp, NULL);
    CFDataRef p12c = CFDataCreate(NULL, kB50Pkcs12CertOnly, kB50Pkcs12CertOnlyLen);
    import_check("imp.pkcs12.certonly", p12c, kSecFormatPKCS12, 0, &kp, NULL);
    import_check("imp.pkcs12.certonly.sniff", p12c, kSecFormatUnknown, 0, &kp, NULL);
    import_check("imp.pkcs12.certonly.nopass", p12c, kSecFormatPKCS12, 0, NULL, NULL);
    SecItemImportExportKeyParameters bad;
    memset(&bad, 0, sizeof bad);
    bad.version = 0;
    bad.passphrase = CFSTR("wrong");
    import_check("imp.pkcs12.badpass", p12c, kSecFormatPKCS12, 0, &bad, NULL);
    CFRelease(p12c);

    // PEM sequence: cert + private key in one blob.
    import_check("imp.pemseq", seq, kSecFormatUnknown, 0, NULL, NULL);
    import_check("imp.pemseq.hint", seq, kSecFormatPEMSequence, 0, NULL, NULL);
    // Two certificates, concatenated.
    CFMutableDataRef two = CFDataCreateMutable(NULL, 0);
    CFDataRef certPem = NULL;
    SecCertificateRef c0 = SecCertificateCreateWithData(NULL, cert);
    if (c0) {
        OSStatus st = SecItemExport(c0, kSecFormatX509Cert, kSecItemPemArmour, NULL, &certPem);
        printf("imp.two.export=%d\n", (int)st);
        if (certPem) {
            CFDataAppendBytes(two, CFDataGetBytePtr(certPem), CFDataGetLength(certPem));
            CFDataAppendBytes(two, CFDataGetBytePtr(certPem), CFDataGetLength(certPem));
            CFRelease(certPem);
        }
        CFRelease(c0);
    }
    import_check("imp.pemseq.certs", two, kSecFormatUnknown, 0, NULL, NULL);
    import_check("imp.pemseq.certs.hint", two, kSecFormatPEMSequence, 0, NULL, NULL);

    // Aggregates out: PKCS7 of two certificates and a PEM sequence of two.
    CFMutableArrayRef certs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    SecCertificateRef c1 = SecCertificateCreateWithData(NULL, cert);
    if (c1) {
        CFArrayAppendValue(certs, c1);
        CFArrayAppendValue(certs, c1);
        CFDataRef p7out = NULL;
        OSStatus st7 = SecItemExport(certs, kSecFormatPKCS7, 0, NULL, &p7out);
        printf("exp.pkcs7=%d\n", (int)st7);
        if (p7out) {
            import_check("imp.pkcs7.roundtrip", p7out, kSecFormatPKCS7, 0, NULL, NULL);
            CFRelease(p7out);
        }
        CFDataRef seqout = NULL;
        OSStatus sts = SecItemExport(certs, kSecFormatPEMSequence, 0, NULL, &seqout);
        printf("exp.pemseq=%d\n", (int)sts);
        dump_cfdata("exp.pemseq", seqout);
        if (seqout) {
            import_check("imp.pemseq.roundtrip", seqout, kSecFormatPEMSequence, 0, NULL, NULL);
            CFRelease(seqout);
        }
        CFRelease(c1);
    }
    CFRelease(certs);



    CFRelease(two);
    CFRelease(seq);
    CFRelease(p12);
    CFRelease(p7);
    CFRelease(cert);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *what = argc > 1 ? argv[1] : "all";
    if (!strcmp(what, "all") || !strcmp(what, "asn1")) section_asn1();
    if (!strcmp(what, "all") || !strcmp(what, "imp")) section_import();
    fflush(stdout);
    return 0;
}
