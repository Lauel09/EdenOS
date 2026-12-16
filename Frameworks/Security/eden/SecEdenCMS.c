/* SPDX-License-Identifier: MPL-2.0 */
/* CMS (RFC 5652) encoder/decoder: SignedData, detached content, cert bags,
   signer attributes and signature verification. */
#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <pthread.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);

#define CMS_MAGIC_ENC 0x5ec0c001u
#define CMS_MAGIC_DEC 0x5ec0c002u
#define CMS_ERR_PARAM -50
#define CMS_ERR_UNIMPL -4
#define CMS_ERR_FORMAT -25257
#define CMS_ERR_TIMESTAMP_MISSING -67882

typedef struct {
    uint8_t *buf;
    size_t len, cap;
} Buf;

static bool buf_put(Buf *b, const void *p, size_t n) {
    if (b->len + n > b->cap) {
        size_t cap = b->cap ? b->cap : 64;
        while (cap < b->len + n) cap *= 2;
        uint8_t *nb = realloc(b->buf, cap);
        if (!nb) return false;
        b->buf = nb;
        b->cap = cap;
    }
    if (n) memcpy(b->buf + b->len, p, n);
    b->len += n;
    return true;
}

static bool buf_len(Buf *b, size_t n) {
    if (n < 128) {
        uint8_t t = (uint8_t)n;
        return buf_put(b, &t, 1);
    }
    uint8_t tmp[8];
    int nt = 0;
    size_t v = n;
    while (v) { tmp[nt++] = (uint8_t)(v & 0xff); v >>= 8; }
    uint8_t hdr = (uint8_t)(0x80 | nt);
    if (!buf_put(b, &hdr, 1)) return false;
    for (int i = nt - 1; i >= 0; i--) if (!buf_put(b, &tmp[i], 1)) return false;
    return true;
}

static bool buf_tlv(Buf *b, uint8_t tag, const void *content, size_t n) {
    return buf_put(b, &tag, 1) && buf_len(b, n) && buf_put(b, content, n);
}

static bool buf_seq(Buf *out, Buf *inner) {
    bool ok = buf_tlv(out, 0x30, inner->buf, inner->len);
    free(inner->buf);
    inner->buf = NULL;
    inner->len = inner->cap = 0;
    return ok;
}

typedef struct {
    uint8_t tag;
    size_t hdrLen;
    const uint8_t *content;
    size_t contentLen;
    size_t totalLen;
} TLV;

static bool tlv_parse(const uint8_t *p, size_t len, TLV *out) {
    if (len < 2) return false;
    out->tag = p[0];
    size_t i = 1;
    uint8_t lb = p[i++];
    if ((lb & 0x80) == 0) {
        if (i + lb > len) return false;
        out->hdrLen = i;
        out->content = p + i;
        out->contentLen = lb;
        out->totalLen = i + lb;
        return true;
    }
    int nb = lb & 0x7f;
    if (nb == 0) {
        out->hdrLen = i;
        out->content = p + i;
        size_t pos = i;
        for (;;) {
            if (pos + 2 > len) return false;
            if (p[pos] == 0 && p[pos + 1] == 0) break;
            TLV child;
            if (!tlv_parse(p + pos, len - pos, &child)) return false;
            pos += child.totalLen;
        }
        out->contentLen = pos - i;
        out->totalLen = pos + 2;
        return true;
    }
    if (nb > 4 || i + (size_t)nb > len) return false;
    size_t clen = 0;
    for (int k = 0; k < nb; k++) clen = (clen << 8) | p[i++];
    if (i + clen > len) return false;
    out->hdrLen = i;
    out->content = p + i;
    out->contentLen = clen;
    out->totalLen = i + clen;
    return true;
}

static bool tlv_child(const uint8_t *p, size_t len, size_t *pos, TLV *out) {
    if (*pos + 2 > len) return false;
    if (p[*pos] == 0 && p[*pos + 1] == 0) return false;
    if (!tlv_parse(p + *pos, len - *pos, out)) return false;
    *pos += out->totalLen;
    return true;
}

static const uint8_t OID_DATA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x01};
static const uint8_t OID_SIGNED_DATA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x02};
static const uint8_t OID_ENVELOPED_DATA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x03};
static const uint8_t OID_SHA1[] = {0x2b,0x0e,0x03,0x02,0x1a};
static const uint8_t OID_SHA256[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01};
static const uint8_t OID_RSA[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
static const uint8_t OID_ATTR_CONTENT_TYPE[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x03};
static const uint8_t OID_ATTR_MESSAGE_DIGEST[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x04};
static const uint8_t OID_ATTR_SIGNING_TIME[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x05};

static bool oid_eq(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen) {
    return alen == blen && memcmp(a, b, alen) == 0;
}

static bool oid_from_dotted(const char *s, Buf *out) {
    unsigned long val = 0;
    int first = 1;
    const char *p = s;
    if (!*p) return false;
    while (1) {
        char *end = NULL;
        unsigned long comp = strtoul(p, &end, 10);
        if (end == p) return false;
        if (first) {
            unsigned long a = comp;
            p = end;
            if (*p != '.') return false;
            p++;
            char *end2 = NULL;
            unsigned long b = strtoul(p, &end2, 10);
            if (end2 == p) return false;
            val = a * 40 + b;
            p = end2;
            first = 0;
        } else {
            val = comp;
            p = end;
        }
        uint8_t tmp[8];
        int nt = 0;
        do { tmp[nt++] = (uint8_t)(val & 0x7f); val >>= 7; } while (val);
        for (int i = nt - 1; i >= 0; i--) {
            uint8_t byte = tmp[i] | (i ? 0x80 : 0);
            if (!buf_put(out, &byte, 1)) return false;
        }
        if (!*p) break;
        if (*p != '.') return false;
        p++;
    }
    return true;
}

/* ---------------- encoder ---------------- */

struct __CMSEncoder {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableDataRef content;
    CFDataRef oid;
    Boolean oidSet;
    Boolean detached;
    Boolean contentUpdated;
    CFMutableArrayRef signers;
    CFMutableArrayRef recipients;
    CFMutableArrayRef certs;
    CMSSignedAttributes attrs;
    CMSCertificateChainMode chainMode;
    CFStringRef digestAlg;
    CFDataRef hashAgility;
    CFDictionaryRef hashAgilityV2;
    CFAbsoluteTime expirationTime;
    CFAbsoluteTime signingTime;
    Boolean hasExpiration;
    Boolean hasSigningTime;
};

static CFTypeID encTypeID = 0, decTypeID = 0;
static pthread_once_t cmsTypesOnce = PTHREAD_ONCE_INIT;

static void cms_enc_finalize(CFTypeRef cf) {
    struct __CMSEncoder *e = (struct __CMSEncoder *)cf;
    if (e->content) CFRelease(e->content);
    if (e->oid) CFRelease(e->oid);
    if (e->signers) CFRelease(e->signers);
    if (e->recipients) CFRelease(e->recipients);
    if (e->certs) CFRelease(e->certs);
    if (e->digestAlg) CFRelease(e->digestAlg);
    if (e->hashAgility) CFRelease(e->hashAgility);
    if (e->hashAgilityV2) CFRelease(e->hashAgilityV2);
}

static void cms_register_types(void) {
    static const SecRuntimeClass encClass = {0, "CMSEncoder", NULL, NULL, cms_enc_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass decClass = {0, "CMSDecoder", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    encTypeID = _CFRuntimeRegisterClass(&encClass);
    decTypeID = _CFRuntimeRegisterClass(&decClass);
}

static void cms_ensure_types(void) { pthread_once(&cmsTypesOnce, cms_register_types); }

CFTypeID CMSEncoderGetTypeID(void) { cms_ensure_types(); return encTypeID; }
CFTypeID CMSDecoderGetTypeID(void) { cms_ensure_types(); return decTypeID; }

static bool is_encoder(CFTypeRef o) {
    return o && CFGetTypeID(o) == encTypeID && ((struct __CMSEncoder *)o)->magic == CMS_MAGIC_ENC;
}

OSStatus CMSEncoderCreate(CMSEncoderRef *out) {
    if (!out) return CMS_ERR_PARAM;
    cms_ensure_types();
    struct __CMSEncoder *e = (struct __CMSEncoder *)_CFRuntimeCreateInstance(kCFAllocatorDefault, encTypeID, sizeof(struct __CMSEncoder) - sizeof(SecRuntimeBase), NULL);
    if (!e) return CMS_ERR_PARAM;
    e->magic = CMS_MAGIC_ENC;
    e->content = CFDataCreateMutable(kCFAllocatorDefault, 0);
    e->signers = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    e->recipients = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    e->certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    e->chainMode = kCMSCertificateChain;
    e->digestAlg = CFStringCreateCopy(kCFAllocatorDefault, kCMSEncoderDigestAlgorithmSHA256);
    *out = (CMSEncoderRef)e;
    return 0;
}

static OSStatus enc_check_ref(CMSEncoderRef e) { return is_encoder((CFTypeRef)e) ? 0 : CMS_ERR_PARAM; }

OSStatus CMSEncoderSetHasDetachedContent(CMSEncoderRef e, Boolean detached) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    e->detached = detached;
    return 0;
}

OSStatus CMSEncoderGetHasDetachedContent(CMSEncoderRef e, Boolean *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = e->detached;
    return 0;
}

OSStatus CMSEncoderSetEncapsulatedContentTypeOID(CMSEncoderRef e, CFTypeRef oid) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    if (!oid) return CMS_ERR_PARAM;
    Buf raw = {0};
    if (CFGetTypeID(oid) == CFStringGetTypeID()) {
        char s[256];
        if (!CFStringGetCString((CFStringRef)oid, s, sizeof s, kCFStringEncodingUTF8) || !oid_from_dotted(s, &raw)) {
            free(raw.buf);
            return CMS_ERR_PARAM;
        }
    } else if (CFGetTypeID(oid) == CFDataGetTypeID()) {
        CFDataRef d = (CFDataRef)oid;
        const uint8_t *p = CFDataGetBytePtr(d);
        CFIndex n = CFDataGetLength(d);
        if (n == 0) return CMS_ERR_PARAM;
        /* accept both the bare OID content and a full tag+length encoding */
        if (p[0] == 0x06 && n > 2) {
            TLV t;
            if (tlv_parse(p, (size_t)n, &t) && t.tag == 0x06 && t.totalLen == (size_t)n) {
                buf_put(&raw, t.content, t.contentLen);
            } else {
                free(raw.buf);
                return CMS_ERR_PARAM;
            }
        } else {
            buf_put(&raw, p, (size_t)n);
        }
    } else {
        return CMS_ERR_PARAM;
    }
    CFDataRef nd = CFDataCreate(kCFAllocatorDefault, raw.buf, (CFIndex)raw.len);
    free(raw.buf);
    if (!nd) return CMS_ERR_PARAM;
    if (e->oid) CFRelease(e->oid);
    e->oid = nd;
    e->oidSet = true;
    return 0;
}

OSStatus CMSEncoderSetEncapsulatedContentType(CMSEncoderRef e, const CSSM_OID *oid) {
    if (!oid || !oid->Data) return CMS_ERR_PARAM;
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, oid->Data, (CFIndex)oid->Length);
    if (!d) return CMS_ERR_PARAM;
    OSStatus st = CMSEncoderSetEncapsulatedContentTypeOID(e, d);
    CFRelease(d);
    return st;
}

OSStatus CMSEncoderCopyEncapsulatedContentType(CMSEncoderRef e, CFDataRef *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = NULL;
    if (!e->oidSet) return 0;
    Buf b = {0};
    if (!buf_tlv(&b, 0x06, CFDataGetBytePtr(e->oid), (size_t)CFDataGetLength(e->oid))) {
        free(b.buf);
        return CMS_ERR_PARAM;
    }
    *out = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
    free(b.buf);
    return *out ? 0 : CMS_ERR_PARAM;
}

static CFIndex array_add_objects(CFMutableArrayRef arr, CFTypeRef objOrArray, CFTypeID want) {
    if (!objOrArray) return 0;
    CFIndex added = 0;
    if (CFGetTypeID(objOrArray) == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)objOrArray;
        for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
            CFTypeRef o = CFArrayGetValueAtIndex(a, i);
            if (want && CFGetTypeID(o) != want) return -1;
            CFArrayAppendValue(arr, o);
            added++;
        }
        return added;
    }
    if (want && CFGetTypeID(objOrArray) != want) return -1;
    CFArrayAppendValue(arr, objOrArray);
    return 1;
}

OSStatus CMSEncoderAddSigners(CMSEncoderRef e, CFTypeRef signerOrArray) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    if (!signerOrArray) return 0;
    if (array_add_objects(e->signers, signerOrArray, SecIdentityGetTypeID()) < 0) return CMS_ERR_PARAM;
    return 0;
}

OSStatus CMSEncoderAddRecipients(CMSEncoderRef e, CFTypeRef recipientOrArray) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    if (!recipientOrArray) return 0;
    if (array_add_objects(e->recipients, recipientOrArray, SecCertificateGetTypeID()) < 0) return CMS_ERR_PARAM;
    return 0;
}

OSStatus CMSEncoderAddSupportingCerts(CMSEncoderRef e, CFTypeRef certOrArray) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    if (!certOrArray) return 0;
    if (array_add_objects(e->certs, certOrArray, SecCertificateGetTypeID()) < 0) return CMS_ERR_PARAM;
    return 0;
}

OSStatus CMSEncoderCopySigners(CMSEncoderRef e, CFArrayRef *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = NULL;
    *out = CFArrayCreateCopy(kCFAllocatorDefault, e->signers);
    return *out ? 0 : CMS_ERR_PARAM;
}

OSStatus CMSEncoderCopyRecipients(CMSEncoderRef e, CFArrayRef *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = NULL;
    if (CFArrayGetCount(e->recipients) == 0) return 0;
    *out = CFArrayCreateCopy(kCFAllocatorDefault, e->recipients);
    return *out ? 0 : CMS_ERR_PARAM;
}

OSStatus CMSEncoderCopySupportingCerts(CMSEncoderRef e, CFArrayRef *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = NULL;
    if (CFArrayGetCount(e->certs) == 0) return 0;
    *out = CFArrayCreateCopy(kCFAllocatorDefault, e->certs);
    return *out ? 0 : CMS_ERR_PARAM;
}

OSStatus CMSEncoderAddSignedAttributes(CMSEncoderRef e, CMSSignedAttributes attrs) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->contentUpdated) return CMS_ERR_PARAM;
    e->attrs |= attrs;
    return 0;
}

OSStatus CMSEncoderSetCertificateChainMode(CMSEncoderRef e, CMSCertificateChainMode mode) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (mode > kCMSCertificateChainWithRootOrFail) return CMS_ERR_PARAM;
    e->chainMode = mode;
    return 0;
}

OSStatus CMSEncoderGetCertificateChainMode(CMSEncoderRef e, CMSCertificateChainMode *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = e->chainMode;
    return 0;
}

OSStatus CMSEncoderSetSignerAlgorithm(CMSEncoderRef e, CFStringRef digestAlgorithm) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!digestAlgorithm) {
        CFStringRef def = CFStringCreateCopy(kCFAllocatorDefault, kCMSEncoderDigestAlgorithmSHA256);
        if (e->digestAlg) CFRelease(e->digestAlg);
        e->digestAlg = def;
        return 0;
    }
    if (CFGetTypeID(digestAlgorithm) != CFStringGetTypeID()) return CMS_ERR_PARAM;
    if (!CFEqual(digestAlgorithm, kCMSEncoderDigestAlgorithmSHA1) && !CFEqual(digestAlgorithm, kCMSEncoderDigestAlgorithmSHA256)) return CMS_ERR_PARAM;
    CFStringRef copy = CFStringCreateCopy(kCFAllocatorDefault, digestAlgorithm);
    if (!copy) return CMS_ERR_PARAM;
    if (e->digestAlg) CFRelease(e->digestAlg);
    e->digestAlg = copy;
    return 0;
}

OSStatus CMSEncoderUpdateContent(CMSEncoderRef e, const void *content, size_t len) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!content) return CMS_ERR_PARAM;
    if (CFArrayGetCount(e->signers) == 0 && CFArrayGetCount(e->recipients) == 0) return CMS_ERR_PARAM;
    if (!e->content) return CMS_ERR_PARAM;
    CFDataAppendBytes(e->content, content, (CFIndex)len);
    e->contentUpdated = true;
    return 0;
}

static bool digest_for_alg(CFStringRef alg, const uint8_t *data, size_t len, uint8_t *out, size_t *outLen) {
    if (alg && CFEqual(alg, kCMSEncoderDigestAlgorithmSHA1)) {
        CC_SHA1(data, (uint32_t)len, out);
        *outLen = 20;
        return true;
    }
    CC_SHA256(data, (uint32_t)len, out);
    *outLen = 32;
    return true;
}

static int cms_attr_cmp(const void *a, const void *b) {
    const Buf *x = a, *y = b;
    size_t m = x->len < y->len ? x->len : y->len;
    int c = m ? memcmp(x->buf, y->buf, m) : 0;
    if (c) return c;
    return (int)(x->len > y->len) - (int)(x->len < y->len);
}

static bool cms_build_attrs(Buf *out, const uint8_t *oid, size_t oidlen, const uint8_t *hash, size_t hlen, bool signingTime, time_t when) {
    Buf attrs[3];
    int n = 0;
    bool ok = false;
    memset(attrs, 0, sizeof attrs);
    Buf val = {0};
    Buf inner = {0};
    if (!buf_tlv(&val, 0x06, oid, oidlen)) goto done;
    if (!buf_tlv(&inner, 0x06, OID_ATTR_CONTENT_TYPE, sizeof OID_ATTR_CONTENT_TYPE) ||
        !buf_tlv(&inner, 0x31, val.buf, val.len) ||
        !buf_tlv(&attrs[n], 0x30, inner.buf, inner.len)) goto done;
    free(val.buf); val.buf = NULL; val.len = val.cap = 0;
    free(inner.buf); inner.buf = NULL; inner.len = inner.cap = 0;
    n++;
    if (!buf_tlv(&val, 0x04, hash, hlen)) goto done;
    if (!buf_tlv(&inner, 0x06, OID_ATTR_MESSAGE_DIGEST, sizeof OID_ATTR_MESSAGE_DIGEST) ||
        !buf_tlv(&inner, 0x31, val.buf, val.len) ||
        !buf_tlv(&attrs[n], 0x30, inner.buf, inner.len)) goto done;
    free(val.buf); val.buf = NULL; val.len = val.cap = 0;
    free(inner.buf); inner.buf = NULL; inner.len = inner.cap = 0;
    n++;
    if (signingTime) {
        struct tm tmv;
        char tt[32];
        gmtime_r(&when, &tmv);
        size_t tn = strftime(tt, sizeof tt, "%Y%m%d%H%M%SZ", &tmv);
        if (!buf_tlv(&val, 0x17, tt, tn)) goto done;
        if (!buf_tlv(&inner, 0x06, OID_ATTR_SIGNING_TIME, sizeof OID_ATTR_SIGNING_TIME) ||
            !buf_tlv(&inner, 0x31, val.buf, val.len) ||
            !buf_tlv(&attrs[n], 0x30, inner.buf, inner.len)) goto done;
        free(val.buf); val.buf = NULL; val.len = val.cap = 0;
        free(inner.buf); inner.buf = NULL; inner.len = inner.cap = 0;
        n++;
    }
    qsort(attrs, (size_t)n, sizeof attrs[0], cms_attr_cmp);
    ok = true;
    for (int i = 0; i < n; i++) {
        if (!buf_put(out, attrs[i].buf, attrs[i].len)) { ok = false; break; }
    }
done:
    free(val.buf);
    free(inner.buf);
    for (int i = 0; i < 3; i++) free(attrs[i].buf);
    return ok;
}

static OSStatus encode_signed_data(CMSEncoderRef e, CFDataRef *out) {
    Buf sd = {0};
    uint8_t one = 1;
    if (!buf_tlv(&sd, 0x02, &one, 1)) goto fail;

    /* digestAlgorithms */
    {
        Buf algs = {0};
        if (CFArrayGetCount(e->signers) > 0) {
            Buf alg = {0};
            const uint8_t *oid = OID_SHA256;
            size_t oidlen = sizeof OID_SHA256;
            if (e->digestAlg && CFEqual(e->digestAlg, kCMSEncoderDigestAlgorithmSHA1)) { oid = OID_SHA1; oidlen = sizeof OID_SHA1; }
            if (!buf_tlv(&alg, 0x06, oid, oidlen) || !buf_tlv(&alg, 0x05, NULL, 0) || !buf_seq(&algs, &alg)) { free(alg.buf); free(algs.buf); goto fail; }
        }
        if (!buf_tlv(&sd, 0x31, algs.buf, algs.len)) { free(algs.buf); goto fail; }
        free(algs.buf);
    }

    /* encapContentInfo */
    {
        Buf eci = {0};
        const uint8_t *oid = e->oidSet ? CFDataGetBytePtr(e->oid) : OID_DATA;
        size_t oidlen = e->oidSet ? (size_t)CFDataGetLength(e->oid) : sizeof OID_DATA;
        if (!buf_tlv(&eci, 0x06, oid, oidlen)) { free(eci.buf); goto fail; }
        if (!e->detached && e->contentUpdated && e->content) {
            Buf oct = {0};
            if (!buf_tlv(&oct, 0x04, CFDataGetBytePtr(e->content), (size_t)CFDataGetLength(e->content)) || !buf_tlv(&eci, 0xa0, oct.buf, oct.len)) {
                free(oct.buf);
                free(eci.buf);
                goto fail;
            }
            free(oct.buf);
        }
        if (!buf_seq(&sd, &eci)) goto fail;
    }

    /* certificates */
    {
        Buf certs = {0};
        CFIndex nc = CFArrayGetCount(e->certs);
        CFIndex ns = CFArrayGetCount(e->signers);
        for (CFIndex i = 0; i < nc; i++) {
            SecCertificateRef c = (SecCertificateRef)CFArrayGetValueAtIndex(e->certs, i);
            CFDataRef d = SecCertificateCopyData(c);
            if (d) {
                bool ok = buf_put(&certs, CFDataGetBytePtr(d), (size_t)CFDataGetLength(d));
                CFRelease(d);
                if (!ok) { free(certs.buf); goto fail; }
            }
        }
        if (e->chainMode != kCMSCertificateNone) {
            for (CFIndex i = 0; i < ns; i++) {
                SecIdentityRef id = (SecIdentityRef)CFArrayGetValueAtIndex(e->signers, i);
                SecCertificateRef c = NULL;
                if (SecIdentityCopyCertificate(id, &c) == 0 && c) {
                    CFDataRef d = SecCertificateCopyData(c);
                    if (d) {
                        bool ok = buf_put(&certs, CFDataGetBytePtr(d), (size_t)CFDataGetLength(d));
                        CFRelease(d);
                        if (!ok) { CFRelease(c); free(certs.buf); goto fail; }
                    }
                    CFRelease(c);
                }
            }
        }
        if (certs.len > 0 && !buf_tlv(&sd, 0xa0, certs.buf, certs.len)) { free(certs.buf); goto fail; }
        free(certs.buf);
    }

    /* signerInfos */
    {
        Buf sis = {0};
        CFIndex ns = CFArrayGetCount(e->signers);
        for (CFIndex i = 0; i < ns; i++) {
            SecIdentityRef id = (SecIdentityRef)CFArrayGetValueAtIndex(e->signers, i);
            SecCertificateRef cert = NULL;
            SecKeyRef key = NULL;
            if (SecIdentityCopyCertificate(id, &cert) != 0 || !cert) goto fail_si;
            if (SecIdentityCopyPrivateKey(id, &key) != 0 || !key) { CFRelease(cert); goto fail_si; }
            struct __SecCertificate *c = (struct __SecCertificate *)cert;
            Buf si = {0};
            Buf attrs = {0};
            uint8_t hash[64];
            size_t hlen = 0;
            if (!digest_for_alg(e->digestAlg, e->content ? CFDataGetBytePtr(e->content) : (const uint8_t *)"", e->content ? (size_t)CFDataGetLength(e->content) : 0, hash, &hlen)) {
                CFRelease(key); CFRelease(cert); goto fail_si;
            }
            if (!cms_build_attrs(&attrs, e->oidSet ? CFDataGetBytePtr(e->oid) : OID_DATA,
                                 e->oidSet ? (size_t)CFDataGetLength(e->oid) : sizeof OID_DATA, hash, hlen,
                                 (e->attrs & kCMSAttrSigningTime) != 0,
                                 e->hasSigningTime ? (time_t)(e->signingTime + kCFAbsoluteTimeIntervalSince1970) : time(NULL))) {
                CFRelease(key);
                CFRelease(cert);
                goto fail_si;
            }
            if (!buf_tlv(&si, 0x02, &one, 1)) { free(attrs.buf); CFRelease(key); CFRelease(cert); goto fail_si; }
            {
                Buf ias = {0};
                bool ok = buf_put(&ias, c->issuer, (size_t)c->issuerLen) &&
                          buf_tlv(&ias, 0x02, c->serial, (size_t)c->serialLen) &&
                          buf_tlv(&si, 0x30, ias.buf, ias.len);
                free(ias.buf);
                if (!ok) { free(attrs.buf); CFRelease(key); CFRelease(cert); goto fail_si; }
            }
            {
                const uint8_t *oid = OID_SHA256;
                size_t oidlen = sizeof OID_SHA256;
                if (e->digestAlg && CFEqual(e->digestAlg, kCMSEncoderDigestAlgorithmSHA1)) { oid = OID_SHA1; oidlen = sizeof OID_SHA1; }
                Buf da = {0};
                if (!buf_tlv(&da, 0x06, oid, oidlen) || !buf_tlv(&da, 0x05, NULL, 0) || !buf_seq(&si, &da)) { free(da.buf); free(attrs.buf); CFRelease(key); CFRelease(cert); goto fail_si; }
            }
            if (!buf_tlv(&si, 0xa0, attrs.buf, attrs.len)) { free(attrs.buf); CFRelease(key); CFRelease(cert); goto fail_si; }
            {
                Buf signedSet = {0};
                CFDataRef ad = NULL;
                if (buf_tlv(&signedSet, 0x31, attrs.buf, attrs.len)) {
                    ad = CFDataCreate(kCFAllocatorDefault, signedSet.buf, (CFIndex)signedSet.len);
                }
                free(signedSet.buf);
                CFErrorRef err = NULL;
                CFDataRef sig = NULL;
                if (ad) {
                    uint8_t sdg[32];
                    CC_SHA256(CFDataGetBytePtr(ad), (uint32_t)CFDataGetLength(ad), sdg);
                    CFDataRef sdd = CFDataCreate(kCFAllocatorDefault, sdg, 32);
                    if (sdd) {
                        sig = SecKeyCreateSignature(key, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, sdd, &err);
                        CFRelease(sdd);
                    }
                    CFRelease(ad);
                }
                if (err) CFRelease(err);
                free(attrs.buf);
                if (!sig) { CFRelease(key); CFRelease(cert); goto fail_si; }
                Buf sa = {0};
                bool saOk = buf_tlv(&sa, 0x06, OID_RSA, sizeof OID_RSA) && buf_tlv(&sa, 0x05, NULL, 0);
                bool putOk = saOk && buf_seq(&si, &sa);
                if (!saOk) free(sa.buf);
                if (!putOk || !buf_tlv(&si, 0x04, CFDataGetBytePtr(sig), (size_t)CFDataGetLength(sig))) {
                    CFRelease(sig);
                    CFRelease(key);
                    CFRelease(cert);
                    goto fail_si;
                }
                CFRelease(sig);
            }
            {
                Buf siOut = {0};
                bool ok = buf_tlv(&siOut, 0x30, si.buf, si.len) && buf_put(&sis, siOut.buf, siOut.len);
                free(siOut.buf);
                free(si.buf);
                if (!ok) { CFRelease(key); CFRelease(cert); goto fail_si; }
            }
            CFRelease(key);
            CFRelease(cert);
            continue;
        fail_si:
            free(sis.buf);
            goto fail;
        }
        if (!buf_tlv(&sd, 0x31, sis.buf, sis.len)) { free(sis.buf); goto fail; }
        free(sis.buf);
    }

    {
        Buf ci = {0}, inner = {0}, body = {0}, final = {0}, sdSeq = {0};
        if (!buf_tlv(&sdSeq, 0x30, sd.buf, sd.len) ||
            !buf_tlv(&ci, 0x06, OID_SIGNED_DATA, sizeof OID_SIGNED_DATA) ||
            !buf_tlv(&inner, 0xa0, sdSeq.buf, sdSeq.len) ||
            !buf_put(&body, ci.buf, ci.len) || !buf_put(&body, inner.buf, inner.len) ||
            !buf_tlv(&final, 0x30, body.buf, body.len)) {
            free(ci.buf); free(inner.buf); free(body.buf); free(final.buf); free(sdSeq.buf);
            goto fail;
        }
        free(ci.buf); free(inner.buf); free(body.buf); free(sdSeq.buf);
        *out = CFDataCreate(kCFAllocatorDefault, final.buf, (CFIndex)final.len);
        free(final.buf);
        return *out ? 0 : CMS_ERR_PARAM;
    }
fail:
    free(sd.buf);
    return CMS_ERR_PARAM;
}

OSStatus CMSEncoderCopyEncodedContent(CMSEncoderRef e, CFDataRef *out) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = NULL;
    if (CFArrayGetCount(e->recipients) > 0) {
        sec_unimpl_once("CMSEncoderAddRecipients encryption");
        return CMS_ERR_UNIMPL;
    }
    CFIndex ns = CFArrayGetCount(e->signers);
    CFIndex nc = CFArrayGetCount(e->certs);
    if (ns == 0 && nc == 0) return CMS_ERR_PARAM;
    if (ns > 0 && !e->contentUpdated) return CMS_ERR_PARAM;
    if (ns == 0 && e->contentUpdated) return CMS_ERR_PARAM;
    return encode_signed_data(e, out);
}

/* ---------------- decoder ---------------- */

#define CMS_MAX_SIGNERS 8

typedef struct {
    Boolean present;
    CFDataRef issuer;
    CFDataRef serial;
    CFDataRef signedAttrs; /* full SET content, tag 0x31 re-added for hashing */
    CFDataRef signature;
    CFDataRef digestOID;
} CmsSigner;

struct __CMSDecoder {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableDataRef msg;
    CFDataRef detached;
    Boolean sawMessage;
    Boolean finalized;
    Boolean parsed;
    Boolean isEncrypted;
    Boolean updateFailed;
    CFDataRef content;
    CFDataRef eContentType;
    CFMutableArrayRef certs;
    CmsSigner signers[CMS_MAX_SIGNERS];
    size_t nSigners;
};

static bool is_decoder(CFTypeRef o) {
    return o && CFGetTypeID(o) == decTypeID && ((struct __CMSDecoder *)o)->magic == CMS_MAGIC_DEC;
}

static void cms_dec_finalize(CFTypeRef cf) {
    struct __CMSDecoder *d = (struct __CMSDecoder *)cf;
    if (d->msg) CFRelease(d->msg);
    if (d->detached) CFRelease(d->detached);
    if (d->content) CFRelease(d->content);
    if (d->eContentType) CFRelease(d->eContentType);
    if (d->certs) CFRelease(d->certs);
    for (size_t i = 0; i < CMS_MAX_SIGNERS; i++) {
        if (d->signers[i].issuer) CFRelease(d->signers[i].issuer);
        if (d->signers[i].serial) CFRelease(d->signers[i].serial);
        if (d->signers[i].signedAttrs) CFRelease(d->signers[i].signedAttrs);
        if (d->signers[i].signature) CFRelease(d->signers[i].signature);
        if (d->signers[i].digestOID) CFRelease(d->signers[i].digestOID);
    }
}

OSStatus CMSDecoderCreate(CMSDecoderRef *out) {
    if (!out) return CMS_ERR_PARAM;
    cms_ensure_types();
    struct __CMSDecoder *d = (struct __CMSDecoder *)_CFRuntimeCreateInstance(kCFAllocatorDefault, decTypeID, sizeof(struct __CMSDecoder) - sizeof(SecRuntimeBase), NULL);
    if (!d) return CMS_ERR_PARAM;
    d->magic = CMS_MAGIC_DEC;
    d->msg = CFDataCreateMutable(kCFAllocatorDefault, 0);
    d->certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    *out = (CMSDecoderRef)d;
    return 0;
}

static OSStatus dec_check_ref(CMSDecoderRef d) { return is_decoder((CFTypeRef)d) ? 0 : CMS_ERR_PARAM; }

OSStatus CMSDecoderUpdateMessage(CMSDecoderRef d, const void *bytes, size_t len) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!bytes) return CMS_ERR_PARAM;
    if (d->finalized) return CMS_ERR_PARAM;
    CFDataAppendBytes(d->msg, bytes, (CFIndex)len);
    d->sawMessage = true;
    if (CFDataGetLength(d->msg) > 0 && CFDataGetBytePtr(d->msg)[0] != 0x30) {
        d->updateFailed = true;
        return CMS_ERR_FORMAT;
    }
    return 0;
}

static void dec_clear_parsed(struct __CMSDecoder *d) {
    if (d->content) { CFRelease(d->content); d->content = NULL; }
    if (d->eContentType) { CFRelease(d->eContentType); d->eContentType = NULL; }
    if (d->certs) CFArrayRemoveAllValues(d->certs);
    for (size_t i = 0; i < CMS_MAX_SIGNERS; i++) {
        if (d->signers[i].issuer) CFRelease(d->signers[i].issuer);
        if (d->signers[i].serial) CFRelease(d->signers[i].serial);
        if (d->signers[i].signedAttrs) CFRelease(d->signers[i].signedAttrs);
        if (d->signers[i].signature) CFRelease(d->signers[i].signature);
        if (d->signers[i].digestOID) CFRelease(d->signers[i].digestOID);
        memset(&d->signers[i], 0, sizeof d->signers[i]);
    }
    d->nSigners = 0;
    d->isEncrypted = false;
    d->parsed = false;
}

static bool octets_concat(const TLV *t, Buf *out) {
    if (t->tag == 0x04) return buf_put(out, t->content, t->contentLen);
    if (t->tag == 0x24) {
        size_t pos = 0;
        TLV c;
        while (tlv_child(t->content, t->contentLen, &pos, &c)) {
            if (!octets_concat(&c, out)) return false;
        }
        return true;
    }
    return false;
}

static bool dec_parse(struct __CMSDecoder *d) {
    const uint8_t *msg = CFDataGetBytePtr(d->msg);
    size_t len = (size_t)CFDataGetLength(d->msg);
    TLV top, oid, explicit;
    size_t pos = 0;
    if (!tlv_parse(msg, len, &top) || top.tag != 0x30) return false;
    if (!tlv_child(top.content, top.contentLen, &pos, &oid) || oid.tag != 0x06) return false;
    if (oid_eq(oid.content, oid.contentLen, OID_ENVELOPED_DATA, sizeof OID_ENVELOPED_DATA)) {
        d->isEncrypted = true;
        d->parsed = true;
        return true;
    }
    if (oid_eq(oid.content, oid.contentLen, OID_DATA, sizeof OID_DATA)) {
        d->eContentType = CFDataCreate(kCFAllocatorDefault, oid.content, (CFIndex)oid.contentLen);
        TLV econt;
        if (tlv_child(top.content, top.contentLen, &pos, &econt) && econt.tag == 0xa0) {
            TLV oct;
            if (tlv_parse(econt.content, econt.contentLen, &oct)) {
                Buf b = {0};
                if (octets_concat(&oct, &b) && b.len > 0) d->content = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
                free(b.buf);
            }
        }
        d->parsed = true;
        return true;
    }
    if (!oid_eq(oid.content, oid.contentLen, OID_SIGNED_DATA, sizeof OID_SIGNED_DATA)) return false;
    if (!tlv_child(top.content, top.contentLen, &pos, &explicit) || explicit.tag != 0xa0) return false;
    TLV sd;
    if (!tlv_parse(explicit.content, explicit.contentLen, &sd) || sd.tag != 0x30) return false;
    size_t sp = 0;
    TLV c;
    if (!tlv_child(sd.content, sd.contentLen, &sp, &c) || c.tag != 0x02) return false;
    if (!tlv_child(sd.content, sd.contentLen, &sp, &c) || c.tag != 0x31) return false;
    /* encapContentInfo */
    if (!tlv_child(sd.content, sd.contentLen, &sp, &c) || c.tag != 0x30) return false;
    {
        size_t ep = 0;
        TLV eoid, econt;
        if (!tlv_child(c.content, c.contentLen, &ep, &eoid) || eoid.tag != 0x06) return false;
        d->eContentType = CFDataCreate(kCFAllocatorDefault, eoid.content, (CFIndex)eoid.contentLen);
        if (tlv_child(c.content, c.contentLen, &ep, &econt) && econt.tag == 0xa0) {
            TLV oct;
            if (tlv_parse(econt.content, econt.contentLen, &oct)) {
                Buf b = {0};
                if (octets_concat(&oct, &b) && b.len > 0) {
                    d->content = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
                }
                free(b.buf);
            }
        }
    }
    /* optional certificates [0], crls [1], then signerInfos SET */
    TLV signerSet;
    bool gotSignerSet = false;
    while (tlv_child(sd.content, sd.contentLen, &sp, &c)) {
        if (c.tag == 0xa0) {
            size_t cp = 0;
            TLV cert;
            while (tlv_child(c.content, c.contentLen, &cp, &cert)) {
                if (cert.tag != 0x30) continue;
                CFDataRef cd = CFDataCreate(kCFAllocatorDefault, cert.content - cert.hdrLen, (CFIndex)cert.totalLen);
                if (cd) {
                    SecCertificateRef cr = SecCertificateCreateWithData(kCFAllocatorDefault, cd);
                    if (cr) { CFArrayAppendValue(d->certs, cr); CFRelease(cr); }
                    CFRelease(cd);
                }
            }
        } else if (c.tag == 0x31) {
            signerSet = c;
            gotSignerSet = true;
            break;
        }
    }
    if (!gotSignerSet) return false;
    {
        size_t sip = 0;
        TLV si;
        while (tlv_child(signerSet.content, signerSet.contentLen, &sip, &si) && d->nSigners < CMS_MAX_SIGNERS) {
            if (si.tag != 0x30) continue;
            CmsSigner *sg = &d->signers[d->nSigners];
            size_t ip = 0;
            TLV f;
            if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x02) continue;
            if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x30) continue;
            {
                size_t idp = 0;
                TLV issuer, serial;
                if (!tlv_child(f.content, f.contentLen, &idp, &issuer) || issuer.tag != 0x30) continue;
                if (!tlv_child(f.content, f.contentLen, &idp, &serial) || serial.tag != 0x02) continue;
                sg->issuer = CFDataCreate(kCFAllocatorDefault, issuer.content - issuer.hdrLen, (CFIndex)issuer.totalLen);
                sg->serial = CFDataCreate(kCFAllocatorDefault, serial.content, (CFIndex)serial.contentLen);
            }
            if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x30) continue;
            {
                size_t dp = 0;
                TLV doid;
                if (tlv_child(f.content, f.contentLen, &dp, &doid) && doid.tag == 0x06) {
                    sg->digestOID = CFDataCreate(kCFAllocatorDefault, doid.content, (CFIndex)doid.contentLen);
                }
            }
            if (!tlv_child(si.content, si.contentLen, &ip, &f)) continue;
            if (f.tag == 0xa0) {
                Buf b = {0};
                if (buf_tlv(&b, 0x31, f.content, f.contentLen)) {
                    sg->signedAttrs = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
                }
                free(b.buf);
                if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x30) continue;
                if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x04) continue;
                sg->signature = CFDataCreate(kCFAllocatorDefault, f.content, (CFIndex)f.contentLen);
            } else {
                /* signatureAlgorithm follows the digest algorithm directly */
                if (f.tag != 0x30) continue;
                if (!tlv_child(si.content, si.contentLen, &ip, &f) || f.tag != 0x04) continue;
                sg->signature = CFDataCreate(kCFAllocatorDefault, f.content, (CFIndex)f.contentLen);
            }
            if (!sg->issuer || !sg->serial || !sg->signature) continue;
            sg->present = true;
            d->nSigners++;
        }
    }
    d->parsed = true;
    return true;
}

OSStatus CMSDecoderFinalizeMessage(CMSDecoderRef d) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!d->sawMessage) return CMS_ERR_PARAM;
    if (d->finalized) return CMS_ERR_PARAM;
    d->finalized = true;
    dec_clear_parsed(d);
    if (d->updateFailed) return 0;
    if (!dec_parse(d)) return CMS_ERR_FORMAT;
    return 0;
}

OSStatus CMSDecoderSetDetachedContent(CMSDecoderRef d, CFDataRef content) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (d->detached) CFRelease(d->detached);
    d->detached = content ? CFDataCreateCopy(kCFAllocatorDefault, content) : NULL;
    return 0;
}

OSStatus CMSDecoderCopyDetachedContent(CMSDecoderRef d, CFDataRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out) return CMS_ERR_PARAM;
    *out = d->detached ? CFDataCreateCopy(kCFAllocatorDefault, d->detached) : NULL;
    return 0;
}

OSStatus CMSDecoderSetSearchKeychain(CMSDecoderRef d, CFTypeRef keychainOrArray) {
    (void)keychainOrArray;
    return dec_check_ref(d);
}

OSStatus CMSDecoderGetNumSigners(CMSDecoderRef d, size_t *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized) return CMS_ERR_PARAM;
    *out = d->nSigners;
    return 0;
}

OSStatus CMSDecoderIsContentEncrypted(CMSDecoderRef d, Boolean *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = d->isEncrypted;
    return 0;
}

OSStatus CMSDecoderCopyContent(CMSDecoderRef d, CFDataRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = d->content ? CFDataCreateCopy(kCFAllocatorDefault, d->content) : NULL;
    return 0;
}

OSStatus CMSDecoderCopyEncapsulatedContentType(CMSDecoderRef d, CFDataRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = d->eContentType ? CFDataCreateCopy(kCFAllocatorDefault, d->eContentType) : NULL;
    return 0;
}

OSStatus CMSDecoderCopyAllCerts(CMSDecoderRef d, CFArrayRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = CFArrayGetCount(d->certs) ? CFArrayCreateCopy(kCFAllocatorDefault, d->certs) : NULL;
    return 0;
}

static SecCertificateRef dec_find_signer_cert(struct __CMSDecoder *d, CmsSigner *sg) {
    for (CFIndex i = 0; i < CFArrayGetCount(d->certs); i++) {
        SecCertificateRef c = (SecCertificateRef)CFArrayGetValueAtIndex(d->certs, i);
        struct __SecCertificate *cc = (struct __SecCertificate *)c;
        if (!cc->issuer || !cc->serial) continue;
        CFDataRef issuer = CFDataCreate(kCFAllocatorDefault, cc->issuer, cc->issuerLen);
        bool issuerMatch = issuer && CFEqual(issuer, sg->issuer);
        if (issuer) CFRelease(issuer);
        if (!issuerMatch) continue;
        CFDataRef serial = CFDataCreate(kCFAllocatorDefault, cc->serial, cc->serialLen);
        bool serialMatch = serial && CFEqual(serial, sg->serial);
        if (serial) CFRelease(serial);
        if (serialMatch) return c;
    }
    return NULL;
}

OSStatus CMSDecoderCopySignerCert(CMSDecoderRef d, size_t index, SecCertificateRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = NULL;
    if (index >= d->nSigners) return CMS_ERR_PARAM;
    SecCertificateRef c = dec_find_signer_cert(d, &d->signers[index]);
    if (!c) return CMS_ERR_PARAM;
    *out = (SecCertificateRef)CFRetain(c);
    return 0;
}

OSStatus CMSDecoderCopySignerEmailAddress(CMSDecoderRef d, size_t index, CFStringRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = NULL;
    if (index >= d->nSigners) return CMS_ERR_PARAM;
    SecCertificateRef c = dec_find_signer_cert(d, &d->signers[index]);
    if (!c) return 0;
    CFArrayRef emails = NULL;
    if (SecCertificateCopyEmailAddresses(c, &emails) == 0 && emails) {
        if (CFArrayGetCount(emails) > 0) *out = (CFStringRef)CFRetain(CFArrayGetValueAtIndex(emails, 0));
        CFRelease(emails);
    }
    return 0;
}

OSStatus CMSDecoderCopySignerSigningTime(CMSDecoderRef d, size_t index, CFAbsoluteTime *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = 0;
    if (index >= d->nSigners) return CMS_ERR_PARAM;
    CmsSigner *sg = &d->signers[index];
    if (!sg->signedAttrs) return CMS_ERR_PARAM;
    const uint8_t *p = CFDataGetBytePtr(sg->signedAttrs);
    size_t len = (size_t)CFDataGetLength(sg->signedAttrs);
    TLV set;
    if (!tlv_parse(p, len, &set) || set.tag != 0x31) return CMS_ERR_PARAM;
    size_t pos = 0;
    TLV attr;
    while (tlv_child(set.content, set.contentLen, &pos, &attr)) {
        size_t ap = 0;
        TLV aoid, vals;
        if (!tlv_child(attr.content, attr.contentLen, &ap, &aoid) || aoid.tag != 0x06) continue;
        if (!oid_eq(aoid.content, aoid.contentLen, OID_ATTR_SIGNING_TIME, sizeof OID_ATTR_SIGNING_TIME)) continue;
        if (!tlv_child(attr.content, attr.contentLen, &ap, &vals) || vals.tag != 0x31) continue;
        TLV tv;
        if (!tlv_parse(vals.content, vals.contentLen, &tv)) continue;
        char buf[32] = {0};
        size_t n = tv.contentLen < sizeof buf - 1 ? tv.contentLen : sizeof buf - 1;
        memcpy(buf, tv.content, n);
        struct tm tmv;
        memset(&tmv, 0, sizeof tmv);
        char *r = strptime(buf, tv.tag == 0x17 ? "%y%m%d%H%M%SZ" : "%Y%m%d%H%M%SZ", &tmv);
        if (!r) return CMS_ERR_PARAM;
        *out = (CFAbsoluteTime)timegm(&tmv) - kCFAbsoluteTimeIntervalSince1970;
        return 0;
    }
    return CMS_ERR_PARAM;
}

OSStatus CMSDecoderCopySignerTimestamp(CMSDecoderRef d, size_t index, CFAbsoluteTime *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = 0;
    if (index >= d->nSigners) return CMS_ERR_PARAM;
    return CMS_ERR_TIMESTAMP_MISSING;
}

OSStatus CMSDecoderCopySignerTimestampWithPolicy(CMSDecoderRef d, CFTypeRef policy, size_t index, CFAbsoluteTime *out) {
    (void)policy;
    return CMSDecoderCopySignerTimestamp(d, index, out);
}

OSStatus CMSDecoderCopySignerTimestampCertificates(CMSDecoderRef d, size_t index, CFArrayRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    *out = NULL;
    if (index >= d->nSigners) return CMS_ERR_PARAM;
    return CMS_ERR_TIMESTAMP_MISSING;
}

static bool signer_verify(struct __CMSDecoder *d, CmsSigner *sg, SecCertificateRef cert, CFDataRef content) {
    if (!cert || !content) return false;
    CFDataRef signedData = sg->signedAttrs;
    if (signedData) {
        /* messageDigest attribute must match the content digest */
        const uint8_t *p = CFDataGetBytePtr(signedData);
        size_t len = (size_t)CFDataGetLength(signedData);
        TLV set;
        if (!tlv_parse(p, len, &set) || set.tag != 0x31) return false;
        size_t pos = 0;
        TLV attr;
        bool digestOk = false;
        uint8_t md[64];
        size_t mdlen = 0;
        while (tlv_child(set.content, set.contentLen, &pos, &attr)) {
            size_t ap = 0;
            TLV aoid, vals;
            if (!tlv_child(attr.content, attr.contentLen, &ap, &aoid) || aoid.tag != 0x06) continue;
            if (!oid_eq(aoid.content, aoid.contentLen, OID_ATTR_MESSAGE_DIGEST, sizeof OID_ATTR_MESSAGE_DIGEST)) continue;
            if (!tlv_child(attr.content, attr.contentLen, &ap, &vals) || vals.tag != 0x31) continue;
            TLV oct;
            if (!tlv_parse(vals.content, vals.contentLen, &oct) || oct.tag != 0x04) continue;
            if (oct.contentLen > sizeof md) continue;
            mdlen = oct.contentLen;
            memcpy(md, oct.content, mdlen);
            digestOk = true;
        }
        if (!digestOk) return false;
        uint8_t hash[64];
        size_t hlen = 0;
        if (sg->digestOID && oid_eq(CFDataGetBytePtr(sg->digestOID), (size_t)CFDataGetLength(sg->digestOID), OID_SHA1, sizeof OID_SHA1)) {
            CC_SHA1(CFDataGetBytePtr(content), (uint32_t)CFDataGetLength(content), hash);
            hlen = 20;
        } else {
            CC_SHA256(CFDataGetBytePtr(content), (uint32_t)CFDataGetLength(content), hash);
            hlen = 32;
        }
        if (hlen != mdlen || memcmp(hash, md, hlen) != 0) return false;
    } else {
        signedData = content;
    }
    struct __SecCertificate *c = (struct __SecCertificate *)cert;
    CFDataRef sig = sg->signature;
    if (c->spkiType == 1 && c->rsaN && c->rsaE) {
        uint8_t hash[64];
        size_t hlen = 0;
        int alg = SEC_HASH_SHA256;
        if (sg->digestOID && oid_eq(CFDataGetBytePtr(sg->digestOID), (size_t)CFDataGetLength(sg->digestOID), OID_SHA1, sizeof OID_SHA1)) { alg = SEC_HASH_SHA1; }
        if (alg == SEC_HASH_SHA1) { CC_SHA1(CFDataGetBytePtr(signedData), (uint32_t)CFDataGetLength(signedData), hash); hlen = 20; }
        else { CC_SHA256(CFDataGetBytePtr(signedData), (uint32_t)CFDataGetLength(signedData), hash); hlen = 32; }
        int vr = sec_rsa_pkcs1_verify(c->rsaN, c->rsaNLen, c->rsaE, c->rsaELen, alg, hash, (CFIndex)hlen,
                                   CFDataGetBytePtr(sig), CFDataGetLength(sig));
        return vr == 1;
    }
    if (c->spkiType == 2 && c->ecX && c->ecY) {
        uint8_t hash[64];
        size_t hlen = 0;
        if (sg->digestOID && oid_eq(CFDataGetBytePtr(sg->digestOID), (size_t)CFDataGetLength(sg->digestOID), OID_SHA1, sizeof OID_SHA1)) { CC_SHA1(CFDataGetBytePtr(signedData), (uint32_t)CFDataGetLength(signedData), hash); hlen = 20; }
        else { CC_SHA256(CFDataGetBytePtr(signedData), (uint32_t)CFDataGetLength(signedData), hash); hlen = 32; }
        const uint8_t *sp = CFDataGetBytePtr(sig);
        size_t sl = (size_t)CFDataGetLength(sig);
        if (sl < 8 || sp[0] != 0x30) return false;
        size_t pos = 2;
        if (sp[1] & 0x80) pos += (sp[1] & 0x7f);
        if (pos + 2 > sl) return false;
        size_t rl = sp[pos + 1];
        const uint8_t *r = sp + pos + 2;
        size_t qpos = pos + 2 + rl;
        if (qpos + 2 > sl) return false;
        size_t sl2 = sp[qpos + 1];
        const uint8_t *s = sp + qpos + 2;
        while (rl > 1 && *r == 0) { r++; rl--; }
        while (sl2 > 1 && *s == 0) { s++; sl2--; }
        return sec_ecdsa_verify(c->ecCurve, c->ecX, c->ecY, hash, (CFIndex)hlen, r, s) == 1;
    }
    return false;
}

OSStatus CMSDecoderCopySignerStatus(CMSDecoderRef d, size_t index, CFTypeRef policyOrArray, Boolean evaluateSecTrust,
                                    CMSSignerStatus *statusOut, SecTrustRef *trustOut, OSStatus *certVerifyResultCodeOut) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (statusOut) *statusOut = kCMSSignerUnsigned;
    if (trustOut) *trustOut = NULL;
    if (certVerifyResultCodeOut) *certVerifyResultCodeOut = 0;
    if (!policyOrArray || !d->finalized || !d->parsed) return CMS_ERR_PARAM;
    if (index >= d->nSigners) {
        if (statusOut) *statusOut = kCMSSignerInvalidIndex;
        return 0;
    }
    CmsSigner *sg = &d->signers[index];
    SecCertificateRef cert = dec_find_signer_cert(d, sg);
    CFDataRef content = d->content ? d->content : d->detached;
    CMSSignerStatus status = kCMSSignerUnsigned;
    if (!content) {
        status = kCMSSignerNeedsDetachedContent;
    } else if (!cert) {
        status = kCMSSignerInvalidCert;
    } else if (!signer_verify(d, sg, cert, content)) {
        status = kCMSSignerInvalidSignature;
    } else {
        status = kCMSSignerValid;
    }
    SecTrustRef trust = NULL;
    if (cert && SecTrustCreateWithCertificates(cert, policyOrArray, &trust) == 0 && trust) {
        if (evaluateSecTrust) {
            SecTrustResultType tr = 0;
            OSStatus est = SecTrustEvaluate(trust, &tr);
            if (est != 0 || (tr != kSecTrustResultProceed && tr != kSecTrustResultUnspecified)) {
                status = kCMSSignerInvalidCert;
                if (certVerifyResultCodeOut) *certVerifyResultCodeOut = est != 0 ? est : -67843;
            }
        }
        if (trustOut) *trustOut = trust;
        else CFRelease(trust);
    }
    if (statusOut) *statusOut = status;
    return 0;
}

OSStatus CMSDecoderCopySignerAppleCodesigningHashAgility(CMSDecoderRef d, size_t index, CFDataRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || index >= d->nSigners) return CMS_ERR_PARAM;
    *out = NULL;
    return CMS_ERR_PARAM;
}

OSStatus CMSDecoderCopySignerAppleCodesigningHashAgilityV2(CMSDecoderRef d, size_t index, CFDictionaryRef *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || index >= d->nSigners) return CMS_ERR_PARAM;
    *out = NULL;
    return CMS_ERR_PARAM;
}

OSStatus CMSDecoderCopySignerAppleExpirationTime(CMSDecoderRef d, size_t index, CFAbsoluteTime *out) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!out || index >= d->nSigners) return CMS_ERR_PARAM;
    *out = 0;
    return CMS_ERR_PARAM;
}


const CFStringRef kCMSEncoderDigestAlgorithmSHA1 = CFSTR("sha1");
const CFStringRef kCMSEncoderDigestAlgorithmSHA256 = CFSTR("sha256");

OSStatus CMSEncoderCopySignerTimestamp(CMSEncoderRef e, size_t index, CFAbsoluteTime *timestamp) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!timestamp) return CMS_ERR_PARAM;
    *timestamp = 0;
    (void)index;
    return CMS_ERR_TIMESTAMP_MISSING;
}

OSStatus CMSEncoderCopySignerTimestampWithPolicy(CMSEncoderRef e, CFTypeRef policy, size_t index, CFAbsoluteTime *timestamp) {
    (void)policy;
    return CMSEncoderCopySignerTimestamp(e, index, timestamp);
}

OSStatus CMSEncoderSetSigningTime(CMSEncoderRef e, CFAbsoluteTime time) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    e->signingTime = time;
    e->hasSigningTime = true;
    return 0;
}

OSStatus CMSEncoderSetAppleCodesigningHashAgility(CMSEncoderRef e, CFDataRef agility) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->hashAgility) CFRelease(e->hashAgility);
    e->hashAgility = agility ? CFDataCreateCopy(kCFAllocatorDefault, agility) : NULL;
    return 0;
}

OSStatus CMSEncoderSetAppleCodesigningHashAgilityV2(CMSEncoderRef e, CFDictionaryRef agility) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (e->hashAgilityV2) CFRelease(e->hashAgilityV2);
    e->hashAgilityV2 = agility ? CFDictionaryCreateCopy(kCFAllocatorDefault, agility) : NULL;
    return 0;
}

OSStatus CMSEncoderSetAppleExpirationTime(CMSEncoderRef e, CFAbsoluteTime time) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    e->expirationTime = time;
    e->hasExpiration = true;
    return 0;
}

OSStatus CMSEncoderGetCmsMessage(CMSEncoderRef e, void **cmsMessage) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!cmsMessage) return CMS_ERR_PARAM;
    *cmsMessage = NULL;
    return CMS_ERR_UNIMPL;
}

OSStatus CMSEncoderGetEncoder(CMSEncoderRef e, void **encoder) {
    OSStatus st = enc_check_ref(e);
    if (st) return st;
    if (!encoder) return CMS_ERR_PARAM;
    *encoder = NULL;
    return CMS_ERR_UNIMPL;
}

OSStatus CMSEncoderSetEncoder(CMSEncoderRef e, void *encoder) {
    (void)encoder;
    return enc_check_ref(e) ? CMS_ERR_PARAM : CMS_ERR_UNIMPL;
}

OSStatus CMSDecoderGetCmsMessage(CMSDecoderRef d, void **cmsMessage) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!cmsMessage) return CMS_ERR_PARAM;
    *cmsMessage = NULL;
    return CMS_ERR_UNIMPL;
}

OSStatus CMSDecoderGetDecoder(CMSDecoderRef d, void **decoder) {
    OSStatus st = dec_check_ref(d);
    if (st) return st;
    if (!decoder) return CMS_ERR_PARAM;
    *decoder = NULL;
    return CMS_ERR_UNIMPL;
}

OSStatus CMSDecoderSetDecoder(CMSDecoderRef d, void *decoder) {
    (void)decoder;
    return dec_check_ref(d) ? CMS_ERR_PARAM : CMS_ERR_UNIMPL;
}

OSStatus CMSEncode(CFTypeRef signers, CFTypeRef recipients, const CSSM_OID *eContentType, Boolean detachedContent,
                   CMSSignedAttributes signedAttributes, const void *content, size_t contentLen, CFDataRef *encodedContentOut) {
    if (!encodedContentOut) return CMS_ERR_PARAM;
    *encodedContentOut = NULL;
    if (!signers && !recipients) return CMS_ERR_PARAM;
    CMSEncoderRef e = NULL;
    OSStatus st = CMSEncoderCreate(&e);
    if (st) return st;
    if (eContentType && eContentType->Data) st = CMSEncoderSetEncapsulatedContentType(e, eContentType);
    if (!st && detachedContent) st = CMSEncoderSetHasDetachedContent(e, true);
    if (!st && signedAttributes) st = CMSEncoderAddSignedAttributes(e, signedAttributes);
    if (!st && signers) st = CMSEncoderAddSigners(e, signers);
    if (!st && recipients) st = CMSEncoderAddRecipients(e, recipients);
    if (!st && content) st = CMSEncoderUpdateContent(e, content, contentLen);
    if (!st) st = CMSEncoderCopyEncodedContent(e, encodedContentOut);
    CFRelease(e);
    return st;
}

OSStatus CMSEncodeContent(CFTypeRef signers, CFTypeRef recipients, CFTypeRef eContentTypeOID, Boolean detachedContent,
                          CMSSignedAttributes signedAttributes, const void *content, size_t contentLen, CFDataRef *encodedContentOut) {
    if (!encodedContentOut) return CMS_ERR_PARAM;
    *encodedContentOut = NULL;
    if (!signers && !recipients) return CMS_ERR_PARAM;
    CMSEncoderRef e = NULL;
    OSStatus st = CMSEncoderCreate(&e);
    if (st) return st;
    if (eContentTypeOID) st = CMSEncoderSetEncapsulatedContentTypeOID(e, eContentTypeOID);
    if (!st && detachedContent) st = CMSEncoderSetHasDetachedContent(e, true);
    if (!st && signedAttributes) st = CMSEncoderAddSignedAttributes(e, signedAttributes);
    if (!st && signers) st = CMSEncoderAddSigners(e, signers);
    if (!st && recipients) st = CMSEncoderAddRecipients(e, recipients);
    if (!st && content) st = CMSEncoderUpdateContent(e, content, contentLen);
    if (!st) st = CMSEncoderCopyEncodedContent(e, encodedContentOut);
    CFRelease(e);
    return st;
}
