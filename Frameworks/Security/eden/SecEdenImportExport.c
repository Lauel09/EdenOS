// SPDX-License-Identifier: MPL-2.0
// SecItemImport / SecItemExport for the simple formats: X.509 certificates
// (DER with a format hint, or PEM) and keys (PEM or DER with a key format).
#include "SecEden.h"
#include "Security.h"
#include <stdlib.h>
#include <string.h>

#define IE_ERR_PARAM (-50)
#define IE_ERR_ALLOCATE (-108)
#define IE_ERR_DECODE (-26275)
#define IE_ERR_UNKNOWN_FORMAT (-25257)
#define IE_ERR_UNSUPPORTED_FORMAT (-25258)

extern size_t SecBase64Decode2(char const *src, size_t srcLen, void *dest, size_t destSize, unsigned flags, char const **badChar, uint32_t *rc);

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static CFDataRef pem_encode(const char *label, CFDataRef der) {
    const uint8_t *p = CFDataGetBytePtr(der);
    size_t n = (size_t)CFDataGetLength(der);
    size_t b64 = (n + 2) / 3 * 4;
    size_t lines = (b64 + 63) / 64;
    size_t total = 11 + strlen(label) + 6 + b64 + lines + 1 + 9 + strlen(label) + 6;
    char *buf = malloc(total + 1);
    if (!buf) return NULL;
    size_t o = 0;
    o += (size_t)sprintf(buf + o, "-----BEGIN %s-----\n", label);
    for (size_t i = 0, col = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)p[i] << 16;
        size_t rem = n - i;
        if (rem > 1) v |= (uint32_t)p[i + 1] << 8;
        if (rem > 2) v |= p[i + 2];
        char q[4] = { kB64[(v >> 18) & 63], kB64[(v >> 12) & 63], rem > 1 ? kB64[(v >> 6) & 63] : '=', rem > 2 ? kB64[v & 63] : '=' };
        for (int k = 0; k < 4; k++) {
            buf[o++] = q[k];
            if (++col == 64 && i + 3 < n) { buf[o++] = '\n'; col = 0; }
        }
    }
    buf[o++] = '\n';
    o += (size_t)sprintf(buf + o, "-----END %s-----\n", label);
    CFDataRef out = CFDataCreate(kCFAllocatorDefault, (const uint8_t *)buf, (CFIndex)o);
    free(buf);
    return out;
}

typedef struct {
    char label[64];
    CFDataRef der;
} PemBlock;

static int starts_with(const uint8_t *p, size_t n, const char *s) {
    size_t l = strlen(s);
    return n >= l && !memcmp(p, s, l);
}

// Parses the next PEM block at or after *off. Returns 0 at the end of data.
static int pem_next(CFDataRef data, size_t *off, PemBlock *out) {
    const uint8_t *p = CFDataGetBytePtr(data);
    size_t n = (size_t)CFDataGetLength(data);
    size_t i = *off;
    static const char begin[] = "-----BEGIN ";
    while (i + sizeof begin - 1 < n) {
        if (!memcmp(p + i, begin, sizeof begin - 1)) break;
        i++;
    }
    if (i + sizeof begin - 1 >= n) return 0;
    size_t ls = i + sizeof begin - 1;
    size_t le = ls;
    while (le + 5 < n && memcmp(p + le, "-----", 5)) le++;
    if (le + 5 > n || le - ls >= sizeof out->label) return 0;
    memcpy(out->label, p + ls, le - ls);
    out->label[le - ls] = 0;
    size_t body = le + 5;
    char endmark[96];
    snprintf(endmark, sizeof endmark, "-----END %s-----", out->label);
    size_t el = strlen(endmark);
    size_t j = body;
    while (j + el <= n && memcmp(p + j, endmark, el)) j++;
    if (j + el > n) return 0;
    size_t blen = j - body;
    char *b64 = malloc(blen + 1);
    if (!b64) return 0;
    memcpy(b64, p + body, blen);
    b64[blen] = 0;
    size_t cap = blen / 4 * 3 + 4;
    uint8_t *der = malloc(cap);
    if (!der) { free(b64); return 0; }
    uint32_t rc = 0;
    size_t dlen = SecBase64Decode2(b64, blen, der, cap, 0, NULL, &rc);
    free(b64);
    if (rc != 0 && rc != 2) { free(der); return 0; }
    out->der = CFDataCreate(kCFAllocatorDefault, der, (CFIndex)dlen);
    free(der);
    *off = j + el;
    return out->der != NULL;
}

static SecKeyRef key_from_der(CFDataRef der) {
    return SecKeyCreateWithData(der, NULL, NULL);
}

// ------------------------------------------------------------ DER walk
typedef struct {
    const uint8_t *p, *end;
} Der;

typedef struct {
    uint8_t tag;
    const uint8_t *tlv;
    size_t tlen;
    const uint8_t *content;
    size_t clen;
} DerTlv;

static int der_next(Der *d, DerTlv *out) {
    const uint8_t *start = d->p;
    if (d->p >= d->end) return 0;
    uint8_t t = *d->p++;
    if (d->p >= d->end) return 0;
    size_t len = *d->p++;
    if (len & 0x80) {
        int n = (int)(len & 0x7f);
        if (n == 0 || n > 4 || d->end - d->p < n) return 0;
        len = 0;
        for (int i = 0; i < n; i++) len = (len << 8) | *d->p++;
    }
    if ((size_t)(d->end - d->p) < len) return 0;
    out->tag = t;
    out->tlv = start;
    out->content = d->p;
    out->clen = len;
    d->p += len;
    out->tlen = (size_t)(d->p - start);
    return 1;
}

static OSStatus pkcs7_import(CFDataRef data, CFMutableArrayRef items) {
    static const uint8_t signedDataOid[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x02 };
    Der d = { CFDataGetBytePtr(data), CFDataGetBytePtr(data) + CFDataGetLength(data) };
    DerTlv t;
    if (!der_next(&d, &t) || t.tag != 0x30) return IE_ERR_DECODE;
    Der ci = { t.content, t.content + t.clen };
    if (!der_next(&ci, &t) || t.tag != 0x06) return IE_ERR_DECODE;
    if (t.clen != sizeof signedDataOid || memcmp(t.content, signedDataOid, t.clen)) return IE_ERR_DECODE;
    if (!der_next(&ci, &t) || t.tag != 0xa0) return IE_ERR_DECODE;
    Der wrap = { t.content, t.content + t.clen };
    if (!der_next(&wrap, &t) || t.tag != 0x30) return IE_ERR_DECODE;
    Der sd = { t.content, t.content + t.clen };
    // version, digestAlgorithms, contentInfo
    for (int i = 0; i < 3; i++) if (!der_next(&sd, &t)) return IE_ERR_DECODE;
    if (sd.p < sd.end) {
        Der save = sd;
        if (der_next(&save, &t) && t.tag == 0xa0) {
            sd = save;
            Der certs = { t.content, t.content + t.clen };
            while (certs.p < certs.end) {
                if (!der_next(&certs, &t) || t.tag != 0x30) return IE_ERR_DECODE;
                CFDataRef cd = CFDataCreate(kCFAllocatorDefault, t.tlv, (CFIndex)t.tlen);
                if (!cd) return IE_ERR_ALLOCATE;
                SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, cd);
                CFRelease(cd);
                if (!cert) return IE_ERR_DECODE;
                CFArrayAppendValue(items, cert);
                CFRelease(cert);
            }
        }
    }
    return 0;
}

typedef struct {
    uint8_t *p;
    size_t len, cap;
} Buf;

static int buf_put(Buf *b, const void *p, size_t n) {
    if (b->len + n > b->cap) {
        size_t cap = b->cap ? b->cap : 128;
        while (cap < b->len + n) cap *= 2;
        uint8_t *np = realloc(b->p, cap);
        if (!np) return 0;
        b->p = np;
        b->cap = cap;
    }
    if (n) memcpy(b->p + b->len, p, n);
    b->len += n;
    return 1;
}

static int buf_len(Buf *b, size_t len) {
    if (len < 0x80) return buf_put(b, &(uint8_t){ (uint8_t)len }, 1);
    uint8_t tmp[4];
    int n = 0;
    for (size_t v = len; v; v >>= 8) tmp[n++] = (uint8_t)(v & 0xff);
    uint8_t l = (uint8_t)(0x80 | n);
    if (!buf_put(b, &l, 1)) return 0;
    while (n) if (!buf_put(b, &tmp[--n], 1)) return 0;
    return 1;
}

static int buf_tlv(Buf *out, uint8_t tag, const Buf *content) {
    return buf_put(out, &tag, 1) && buf_len(out, content->len) && buf_put(out, content->p, content->len);
}

static CFDataRef pkcs7_export(CFArrayRef items) {
    static const uint8_t signedDataOid[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x02 };
    static const uint8_t dataOid[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x01 };
    Buf certs = { 0 }, sd = { 0 }, alg = { 0 }, ci = { 0 }, wrap = { 0 }, outer = { 0 };
    CFDataRef out = NULL;
    uint8_t one = 1;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFTypeRef it = CFArrayGetValueAtIndex(items, i);
        if (CFGetTypeID(it) != SecCertificateGetTypeID()) continue;
        CFDataRef der = SecCertificateCopyData((SecCertificateRef)it);
        if (!der) goto done;
        int ok = buf_put(&certs, CFDataGetBytePtr(der), (size_t)CFDataGetLength(der));
        CFRelease(der);
        if (!ok) goto done;
    }
    if (!buf_put(&sd, "\x02\x01", 2) || !buf_put(&sd, &one, 1)) goto done;
    if (!buf_tlv(&sd, 0x31, &alg)) goto done;          // digestAlgorithms
    if (!buf_put(&ci, "\x06\x09", 2) || !buf_put(&ci, dataOid, sizeof dataOid)) goto done;
    Buf ciSeq = { 0 };
    if (!buf_tlv(&ciSeq, 0x30, &ci) || !buf_put(&sd, ciSeq.p, ciSeq.len)) { free(ciSeq.p); goto done; }
    free(ciSeq.p);
    if (certs.len && !buf_tlv(&sd, 0xa0, &certs)) goto done;  // certificates
    if (!buf_tlv(&sd, 0x31, &alg)) goto done;          // signerInfos
    Buf sdSeq = { 0 };
    if (!buf_tlv(&sdSeq, 0x30, &sd) || !buf_tlv(&wrap, 0xa0, &sdSeq)) { free(sdSeq.p); goto done; }
    free(sdSeq.p);
    if (!buf_put(&outer, "\x06\x09", 2) || !buf_put(&outer, signedDataOid, sizeof signedDataOid)) goto done;
    if (!buf_put(&outer, wrap.p, wrap.len)) goto done;
    Buf final = { 0 };
    if (buf_tlv(&final, 0x30, &outer)) out = CFDataCreate(kCFAllocatorDefault, final.p, (CFIndex)final.len);
    free(final.p);
done:
    free(certs.p); free(sd.p); free(alg.p); free(ci.p); free(wrap.p); free(outer.p);
    return out;
}

OSStatus SecItemImport(CFDataRef importedData, CFStringRef fileNameOrExtension, SecExternalFormat *inputFormat, SecExternalItemType *itemType, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, SecKeychainRef importKeychain, CFArrayRef *outItems) {
    (void)fileNameOrExtension; (void)flags;
    if (!importedData || CFGetTypeID(importedData) != CFDataGetTypeID()) return IE_ERR_PARAM;
    if (outItems) *outItems = NULL;
    CFMutableArrayRef items = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!items) return IE_ERR_ALLOCATE;
    SecExternalFormat fmt = inputFormat ? *inputFormat : kSecFormatUnknown;
    SecExternalItemType type = kSecItemTypeUnknown;
    SecExternalFormat outFmt = fmt;
    OSStatus st = 0;
    const uint8_t *p = CFDataGetBytePtr(importedData);
    size_t n = (size_t)CFDataGetLength(importedData);

    if (starts_with(p, n, "-----BEGIN ")) {
        size_t off = 0;
        PemBlock b;
        while (pem_next(importedData, &off, &b)) {
            if (!strcmp(b.label, "CERTIFICATE")) {
                SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, b.der);
                if (cert) { CFArrayAppendValue(items, cert); CFRelease(cert); type = kSecItemTypeCertificate; outFmt = kSecFormatX509Cert; }
                else st = IE_ERR_DECODE;
            } else if (!strcmp(b.label, "RSA PRIVATE KEY") || !strcmp(b.label, "EC PRIVATE KEY") || !strcmp(b.label, "PUBLIC KEY")) {
                int priv = !strstr(b.label, "PUBLIC");
                if (priv && !importKeychain) {
                    // Host macOS cannot import a private key without a keychain.
                    st = -67711;
                } else {
                    SecKeyRef key = key_from_der(b.der);
                    if (key) {
                        CFArrayAppendValue(items, key);
                        CFRelease(key);
                        type = priv ? kSecItemTypePrivateKey : kSecItemTypePublicKey;
                        outFmt = !priv ? kSecFormatOpenSSL : kSecFormatWrappedOpenSSL;
                    } else st = IE_ERR_DECODE;
                }
            } else st = IE_ERR_UNKNOWN_FORMAT;
            CFRelease(b.der);
            if (st) break;
        }
        CFIndex count = CFArrayGetCount(items);
        if (!st && count == 0) st = IE_ERR_UNKNOWN_FORMAT;
        if (!st && count > 1) { outFmt = kSecFormatPEMSequence; type = kSecItemTypeAggregate; }
    } else if (fmt == kSecFormatPKCS7) {
        st = pkcs7_import(importedData, items);
        if (!st) { type = kSecItemTypeAggregate; outFmt = kSecFormatPKCS7; }
    } else if (fmt == kSecFormatPKCS12) {
        if (!keyParams || !keyParams->passphrase) st = -25260;
        else {
            sec_unimpl_once("SecItemImport(PKCS12)");
            st = -67711;
        }
    } else if (fmt == kSecFormatX509Cert) {
        SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, importedData);
        if (cert) { CFArrayAppendValue(items, cert); CFRelease(cert); type = kSecItemTypeCertificate; }
        else st = IE_ERR_DECODE;
    } else if (fmt == kSecFormatOpenSSL || fmt == kSecFormatWrappedOpenSSL || fmt == kSecFormatWrappedPKCS8 || fmt == kSecFormatRawKey) {
        SecKeyRef key = key_from_der(importedData);
        if (key) { CFArrayAppendValue(items, key); CFRelease(key); type = kSecItemTypePrivateKey; }
        else st = IE_ERR_DECODE;
    } else {
        st = IE_ERR_UNKNOWN_FORMAT;
    }
    if (st) { CFRelease(items); return st; }
    if (inputFormat) *inputFormat = outFmt;
    if (itemType) *itemType = type;
    if (outItems) *outItems = items;
    else CFRelease(items);
    return 0;
}

static CFDataRef pem_sequence_export(CFArrayRef items) {
    CFMutableDataRef out = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!out) return NULL;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFTypeRef it = CFArrayGetValueAtIndex(items, i);
        CFDataRef der = NULL;
        const char *label = NULL;
        if (CFGetTypeID(it) == SecCertificateGetTypeID()) {
            der = SecCertificateCopyData((SecCertificateRef)it);
            label = "CERTIFICATE";
        } else if (CFGetTypeID(it) == SecKeyGetTypeID()) {
            der = SecKeyCopyExternalRepresentation((SecKeyRef)it, NULL);
            CFDictionaryRef attrs = SecKeyCopyAttributes((SecKeyRef)it);
            CFStringRef cls = attrs ? (CFStringRef)CFDictionaryGetValue(attrs, kSecAttrKeyClass) : NULL;
            int isPub = cls && CFEqual(cls, kSecAttrKeyClassPublic);
            if (attrs) CFRelease(attrs);
            label = isPub ? "PUBLIC KEY" : "RSA PRIVATE KEY";
        }
        if (!der || !label) { if (der) CFRelease(der); CFRelease(out); return NULL; }
        CFDataRef pem = pem_encode(label, der);
        CFRelease(der);
        if (!pem) { CFRelease(out); return NULL; }
        CFDataAppendBytes(out, CFDataGetBytePtr(pem), CFDataGetLength(pem));
        CFRelease(pem);
    }
    return out;
}

OSStatus SecItemExport(CFTypeRef secItemOrArray, SecExternalFormat outputFormat, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, CFDataRef *exportedData) {
    (void)keyParams; (void)flags;
    if (!exportedData || !secItemOrArray) return IE_ERR_PARAM;
    *exportedData = NULL;
    if (CFGetTypeID(secItemOrArray) == CFArrayGetTypeID()) {
        if (outputFormat == kSecFormatPKCS7) {
            CFDataRef out = pkcs7_export((CFArrayRef)secItemOrArray);
            if (!out) return IE_ERR_DECODE;
            *exportedData = out;
            return 0;
        }
        if (outputFormat == kSecFormatPEMSequence || outputFormat == kSecFormatUnknown) {
            CFDataRef out = pem_sequence_export((CFArrayRef)secItemOrArray);
            if (!out) return IE_ERR_DECODE;
            *exportedData = out;
            return 0;
        }
        return IE_ERR_UNSUPPORTED_FORMAT;
    }
    if (CFGetTypeID(secItemOrArray) == SecCertificateGetTypeID()) {
        if (outputFormat != kSecFormatX509Cert && outputFormat != kSecFormatUnknown) return IE_ERR_UNSUPPORTED_FORMAT;
        CFDataRef der = SecCertificateCopyData((SecCertificateRef)secItemOrArray);
        if (!der) return IE_ERR_DECODE;
        if (flags & kSecItemPemArmour) {
            CFDataRef pem = pem_encode("CERTIFICATE", der);
            CFRelease(der);
            if (!pem) return IE_ERR_ALLOCATE;
            *exportedData = pem;
            return 0;
        }
        *exportedData = der;
        return 0;
    }
    if (CFGetTypeID(secItemOrArray) == SecKeyGetTypeID()) {
        if (outputFormat != kSecFormatOpenSSL && outputFormat != kSecFormatWrappedOpenSSL && outputFormat != kSecFormatWrappedPKCS8) return IE_ERR_UNSUPPORTED_FORMAT;
        CFDataRef der = SecKeyCopyExternalRepresentation((SecKeyRef)secItemOrArray, NULL);
        if (!der) return IE_ERR_DECODE;
        if (flags & kSecItemPemArmour) {
            CFDictionaryRef attrs = SecKeyCopyAttributes((SecKeyRef)secItemOrArray);
            CFStringRef cls = attrs ? (CFStringRef)CFDictionaryGetValue(attrs, kSecAttrKeyClass) : NULL;
            int isPub = cls && CFEqual(cls, kSecAttrKeyClassPublic);
            if (attrs) CFRelease(attrs);
            CFDataRef pem = pem_encode(isPub ? "PUBLIC KEY" : "RSA PRIVATE KEY", der);
            CFRelease(der);
            if (!pem) return IE_ERR_ALLOCATE;
            *exportedData = pem;
            return 0;
        }
        *exportedData = der;
        return 0;
    }
    return IE_ERR_UNSUPPORTED_FORMAT;
}
