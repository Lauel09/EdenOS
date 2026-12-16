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
#define IE_ERR_NOT_FOUND (-25300)
#define IE_ERR_INVALID_ITEM (-25304)
#define IE_ERR_PASSPHRASE_REQUIRED (-25260)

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

static int buf_tlv_indef(Buf *out, uint8_t tag, const Buf *content) {
    static const uint8_t eoc[2] = { 0, 0 };
    return buf_put(out, &tag, 1) && buf_put(out, "\x80", 1) && buf_put(out, content->p, content->len) && buf_put(out, eoc, 2);
}

static CFDataRef pkcs7_export(CFArrayRef items) {
    static const uint8_t signedDataOid[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x02 };
    static const uint8_t dataOid[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x01 };
    Buf certs = { 0 }, ci = { 0 }, sd = { 0 }, oid = { 0 }, wrap1 = { 0 }, wrap2 = { 0 }, outer = { 0 };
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
    if (!buf_put(&oid, "\x06\x09", 2) || !buf_put(&oid, dataOid, sizeof dataOid)) goto done;
    Buf os = { 0 }, oct = { 0 }, ciSeq = { 0 };
    if (!buf_tlv_indef(&os, 0x24, &oct) || !buf_tlv_indef(&oct, 0xa0, &os)) { free(os.p); free(oct.p); goto done; }
    free(os.p);
    if (!buf_put(&ci, oid.p, oid.len) || !buf_put(&ci, oct.p, oct.len)) { free(oct.p); goto done; }
    free(oct.p);
    if (!buf_tlv_indef(&ciSeq, 0x30, &ci)) { free(ciSeq.p); goto done; }
    if (!buf_put(&sd, "\x02\x01", 2) || !buf_put(&sd, &one, 1)) { free(ciSeq.p); goto done; }
    if (!buf_put(&sd, "\x31\x00", 2)) { free(ciSeq.p); goto done; }
    if (!buf_put(&sd, ciSeq.p, ciSeq.len)) { free(ciSeq.p); goto done; }
    free(ciSeq.p);
    if (certs.len && !buf_tlv(&sd, 0xa0, &certs)) goto done;
    if (!buf_put(&sd, "\x31\x00", 2)) goto done;
    Buf sdSeq = { 0 };
    if (!buf_tlv_indef(&sdSeq, 0x30, &sd) || !buf_tlv_indef(&wrap1, 0xa0, &sdSeq)) { free(sdSeq.p); goto done; }
    free(sdSeq.p);
    if (!buf_put(&outer, "\x06\x09", 2) || !buf_put(&outer, signedDataOid, sizeof signedDataOid)) goto done;
    if (!buf_put(&outer, wrap1.p, wrap1.len)) goto done;
    if (buf_tlv_indef(&wrap2, 0x30, &outer)) out = CFDataCreate(kCFAllocatorDefault, wrap2.p, (CFIndex)wrap2.len);
done:
    free(certs.p); free(ci.p); free(sd.p); free(oid.p); free(wrap1.p); free(wrap2.p); free(outer.p);
    return out;
}


/* ---- SecPKCS12Import: PFx parsing, PBES2 + legacy PBE decryption, MAC check ---- */

extern unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
extern unsigned char *CC_SHA224(const void *data, uint32_t len, unsigned char *md);
extern unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
extern unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
extern unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);
extern int CCCryptorCreate(uint32_t op, uint32_t alg, uint32_t options, const void *key, size_t keyLength, const void *iv, void **ref);
extern int CCCryptorUpdate(void *ref, const void *dataIn, size_t dataInLen, void *dataOut, size_t dataOutAvailable, size_t *dataOutMoved);
extern int CCCryptorFinal(void *ref, void *dataOut, size_t dataOutAvailable, size_t *dataOutMoved);
extern int CCCryptorRelease(void *ref);

#define P12_OK 0
#define P12_DECODE (-26275)
#define P12_AUTH (-25293)

typedef enum { HK_SHA1, HK_SHA224, HK_SHA256, HK_SHA384, HK_SHA512 } HashKind;

static int hk_len(HashKind k) { return k == HK_SHA1 ? 20 : k == HK_SHA224 ? 28 : k == HK_SHA256 ? 32 : k == HK_SHA384 ? 48 : 64; }
static int hk_block(HashKind k) { return (k == HK_SHA384 || k == HK_SHA512) ? 128 : 64; }

static void hk_once(HashKind k, const uint8_t *d, size_t n, uint8_t *out) {
    switch (k) {
        case HK_SHA1: CC_SHA1(d, (uint32_t)n, out); break;
        case HK_SHA224: CC_SHA224(d, (uint32_t)n, out); break;
        case HK_SHA256: CC_SHA256(d, (uint32_t)n, out); break;
        case HK_SHA384: CC_SHA384(d, (uint32_t)n, out); break;
        case HK_SHA512: CC_SHA512(d, (uint32_t)n, out); break;
    }
}

static int hk_oid_kind(const uint8_t *oid, size_t n, HashKind *out) {
    static const uint8_t sha1[] = {0x2b,0x0e,0x03,0x02,0x1a};
    static const uint8_t sha224[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x04};
    static const uint8_t sha256[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01};
    static const uint8_t sha384[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02};
    static const uint8_t sha512[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03};
    if (n == sizeof sha1 && !memcmp(oid, sha1, n)) *out = HK_SHA1;
    else if (n == sizeof sha224 && !memcmp(oid, sha224, n)) *out = HK_SHA224;
    else if (n == sizeof sha256 && !memcmp(oid, sha256, n)) *out = HK_SHA256;
    else if (n == sizeof sha384 && !memcmp(oid, sha384, n)) *out = HK_SHA384;
    else if (n == sizeof sha512 && !memcmp(oid, sha512, n)) *out = HK_SHA512;
    else return 0;
    return 1;
}

static int hk_prf_oid_kind(const uint8_t *oid, size_t n, HashKind *out) {
    static const uint8_t p1[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x07};
    static const uint8_t p224[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x08};
    static const uint8_t p256[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x09};
    static const uint8_t p384[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x0a};
    static const uint8_t p512[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x0b};
    if (n == sizeof p1 && !memcmp(oid, p1, n)) *out = HK_SHA1;
    else if (n == sizeof p224 && !memcmp(oid, p224, n)) *out = HK_SHA224;
    else if (n == sizeof p256 && !memcmp(oid, p256, n)) *out = HK_SHA256;
    else if (n == sizeof p384 && !memcmp(oid, p384, n)) *out = HK_SHA384;
    else if (n == sizeof p512 && !memcmp(oid, p512, n)) *out = HK_SHA512;
    else return 0;
    return 1;
}

static void hk_hmac(HashKind k, const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t *out) {
    int bs = hk_block(k), hl = hk_len(k);
    uint8_t k0[128];
    memset(k0, 0, sizeof k0);
    if (klen > (size_t)bs) hk_once(k, key, klen, k0);
    else if (klen) memcpy(k0, key, klen);
    uint8_t *inner = malloc((size_t)bs + mlen);
    uint8_t ihash[64];
    if (!inner) return;
    for (int i = 0; i < bs; i++) inner[i] = (uint8_t)(k0[i] ^ 0x36);
    if (mlen) memcpy(inner + bs, msg, mlen);
    hk_once(k, inner, (size_t)bs + mlen, ihash);
    free(inner);
    uint8_t outer[128 + 64];
    for (int i = 0; i < bs; i++) outer[i] = (uint8_t)(k0[i] ^ 0x5c);
    memcpy(outer + bs, ihash, (size_t)hl);
    hk_once(k, outer, (size_t)bs + (size_t)hl, out);
}

static int pbkdf2_derive(HashKind k, const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t saltlen, long iter, uint8_t *out, size_t outlen) {
    int hl = hk_len(k);
    if (iter < 1) return 0;
    uint32_t blocks = (uint32_t)((outlen + hl - 1) / hl);
    uint8_t *msg = malloc(saltlen + 4);
    if (!msg) return 0;
    memcpy(msg, salt, saltlen);
    for (uint32_t b = 1; b <= blocks; b++) {
        msg[saltlen] = (uint8_t)(b >> 24); msg[saltlen + 1] = (uint8_t)(b >> 16); msg[saltlen + 2] = (uint8_t)(b >> 8); msg[saltlen + 3] = (uint8_t)b;
        uint8_t u[64], t[64];
        hk_hmac(k, pw, pwlen, msg, saltlen + 4, u);
        memcpy(t, u, (size_t)hl);
        for (long i = 1; i < iter; i++) {
            hk_hmac(k, pw, pwlen, u, (size_t)hl, u);
            for (int j = 0; j < hl; j++) t[j] ^= u[j];
        }
        size_t take = outlen - (size_t)(b - 1) * hl;
        if (take > (size_t)hl) take = (size_t)hl;
        memcpy(out + (size_t)(b - 1) * hl, t, take);
    }
    free(msg);
    return 1;
}

static int pkcs12_kdf(HashKind k, int id, const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t saltlen, long iter, uint8_t *out, size_t outlen) {
    int v = hk_block(k), u = hk_len(k);
    if (iter < 1) return 0;
    size_t slen = saltlen ? (size_t)v * ((saltlen + v - 1) / v) : 0;
    size_t plen = pwlen ? (size_t)v * ((pwlen + v - 1) / v) : 0;
    uint8_t *D = malloc((size_t)v);
    uint8_t *I = malloc(slen + plen ? slen + plen : 1);
    uint8_t *A = malloc((size_t)v);
    uint8_t *B = malloc((size_t)v);
    uint8_t *tmp = malloc((size_t)v + slen + plen);
    if (!D || !I || !A || !B || !tmp) { free(D); free(I); free(A); free(B); free(tmp); return 0; }
    memset(D, id, (size_t)v);
    for (size_t i = 0; i < slen; i++) I[i] = salt[i % saltlen];
    for (size_t i = 0; i < plen; i++) I[slen + i] = pw[i % pwlen];
    size_t ilen = slen + plen;
    int c = (int)((outlen + u - 1) / u);
    for (int i = 1; i <= c; i++) {
        memcpy(tmp, D, (size_t)v);
        if (ilen) memcpy(tmp + v, I, ilen);
        hk_once(k, tmp, (size_t)v + ilen, A);
        for (long r = 1; r < iter; r++) hk_once(k, A, (size_t)u, A);
        for (int j = 0; j < v; j++) B[j] = A[j % u];
        for (size_t blk = 0; blk + (size_t)v <= ilen; blk += (size_t)v) {
            int carry = 1;
            for (int j = v - 1; j >= 0; j--) {
                int s = I[blk + j] + B[j] + carry;
                I[blk + j] = (uint8_t)(s & 0xff);
                carry = s >> 8;
            }
        }
        size_t take = outlen - (size_t)(i - 1) * u;
        if (take > (size_t)u) take = (size_t)u;
        memcpy(out + (size_t)(i - 1) * u, A, take);
    }
    free(D); free(I); free(A); free(B); free(tmp);
    return 1;
}

static int p12_unpad(uint8_t *buf, size_t len, size_t block, size_t *outlen) {
    if (!len || len % block) return 0;
    uint8_t pad = buf[len - 1];
    if (pad < 1 || pad > block || pad > len) return 0;
    for (size_t i = 0; i < pad; i++) if (buf[len - 1 - i] != pad) return 0;
    *outlen = len - pad;
    return 1;
}

static int cc_cbc_decrypt(uint32_t ccAlg, const uint8_t *key, size_t klen, const uint8_t *iv, const uint8_t *in, size_t inlen, uint8_t **out, size_t *outlen) {
    void *ref = NULL;
    if (CCCryptorCreate(1, ccAlg, 0, key, klen, iv, &ref) != 0 || !ref) return 0;
    uint8_t *buf = malloc(inlen + 16);
    if (!buf) { CCCryptorRelease(ref); return 0; }
    size_t done = 0, moved = 0, fin = 0;
    int ok = CCCryptorUpdate(ref, in, inlen, buf, inlen + 16, &moved) == 0;
    done = moved;
    if (ok) ok = CCCryptorFinal(ref, buf + done, inlen + 16 - done, &fin) == 0;
    CCCryptorRelease(ref);
    if (!ok) { free(buf); return 0; }
    *out = buf;
    *outlen = done + fin;
    return 1;
}

static int rc4_crypt(const uint8_t *key, size_t klen, const uint8_t *in, size_t inlen, uint8_t *out) {
    uint8_t s[256];
    for (int i = 0; i < 256; i++) s[i] = (uint8_t)i;
    int j = 0;
    for (int i = 0; i < 256; i++) { j = (j + s[i] + key[i % klen]) & 0xff; uint8_t t = s[i]; s[i] = s[j]; s[j] = t; }
    int a = 0, b = 0;
    for (size_t i = 0; i < inlen; i++) {
        a = (a + 1) & 0xff; b = (b + s[a]) & 0xff;
        uint8_t t = s[a]; s[a] = s[b]; s[b] = t;
        out[i] = (uint8_t)(in[i] ^ s[(s[a] + s[b]) & 0xff]);
    }
    return 1;
}

static long der_int(const uint8_t *b, size_t n) {
    long v = 0;
    for (size_t i = 0; i < n; i++) v = (v << 8) | b[i];
    return v;
}

static int oid_is(const uint8_t *oid, size_t n, const uint8_t *expect, size_t elen) {
    return n == elen && !memcmp(oid, expect, n);
}

/* Decrypt a bag value using the AlgorithmIdentifier (SEQ content) and encrypted bytes. */
static int p12_decrypt_bag(const uint8_t *algContent, size_t algLen, const uint8_t *enc, size_t enclen,
                           const uint8_t *pw, size_t pwlen, const uint8_t *pwRaw, size_t pwRawLen, uint8_t **out, size_t *outlen) {
    static const uint8_t oidPBES2[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x05,0x0d};
    static const uint8_t oidPBKDF2[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x05,0x0c};
    static const uint8_t oidAES128[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x02};
    static const uint8_t oidAES192[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x16};
    static const uint8_t oidAES256[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x2a};
    static const uint8_t oidEDE3[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x03,0x07};
    static const uint8_t oidDES[] = {0x2b,0x0e,0x03,0x02,0x07};
    static const uint8_t pbeRC4_128[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x01};
    static const uint8_t pbeRC4_40[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x02};
    static const uint8_t pbe3DES[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x03};
    static const uint8_t pbe2DES[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x04};
    static const uint8_t pbeRC2_128[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x05};
    static const uint8_t pbeRC2_40[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x01,0x06};
    Der ad = { algContent, algContent + algLen };
    DerTlv ot;
    if (!der_next(&ad, &ot) || ot.tag != 0x06) return 0;
    const uint8_t *oid = ot.content;
    size_t olen = ot.clen;
    DerTlv pt;
    const uint8_t *pc = NULL;
    size_t pcl = 0;
    int haveParams = der_next(&ad, &pt);
    if (haveParams) { pc = pt.content; pcl = pt.clen; }
    if (oid_is(oid, olen, oidPBES2, sizeof oidPBES2)) {
        if (!haveParams || pt.tag != 0x30) return 0;
        Der pd = { pc, pc + pcl };
        DerTlv kdfT, encT;
        if (!der_next(&pd, &kdfT) || kdfT.tag != 0x30) return 0;
        if (!der_next(&pd, &encT) || encT.tag != 0x30) return 0;
        Der kd = { kdfT.content, kdfT.content + kdfT.clen };
        DerTlv kt;
        if (!der_next(&kd, &kt) || kt.tag != 0x06 || !oid_is(kt.content, kt.clen, oidPBKDF2, sizeof oidPBKDF2)) return 0;
        DerTlv kp;
        if (!der_next(&kd, &kp) || kp.tag != 0x30) return 0;
        Der kpd = { kp.content, kp.content + kp.clen };
        DerTlv sp, it2;
        const uint8_t *salt = NULL;
        size_t saltlen = 0;
        long iter = 0;
        long keylenOpt = 0;
        HashKind prf = HK_SHA1;
        if (der_next(&kpd, &sp) && sp.tag == 0x04) { salt = sp.content; saltlen = sp.clen; }
        else if (sp.tag == 0x30) {
            Der sd = { sp.content, sp.content + sp.clen };
            DerTlv so;
            if (der_next(&sd, &so) && so.tag == 0x04) { salt = so.content; saltlen = so.clen; }
        }
        if (!salt || !der_next(&kpd, &it2) || it2.tag != 0x02) return 0;
        iter = der_int(it2.content, it2.clen);
        DerTlv extra;
        while (der_next(&kpd, &extra)) {
            if (extra.tag == 0x02) keylenOpt = der_int(extra.content, extra.clen);
            else if (extra.tag == 0x30) {
                Der ed2 = { extra.content, extra.content + extra.clen };
                DerTlv eo;
                if (der_next(&ed2, &eo) && eo.tag == 0x06) hk_prf_oid_kind(eo.content, eo.clen, &prf);
            }
        }
        Der ed = { encT.content, encT.content + encT.clen };
        DerTlv et;
        if (!der_next(&ed, &et) || et.tag != 0x06) return 0;
        DerTlv ep;
        const uint8_t *iv = NULL;
        size_t ivlen = 0;
        if (der_next(&ed, &ep) && ep.tag == 0x04) { iv = ep.content; ivlen = ep.clen; }
        uint32_t ccAlg = 0;
        size_t klen = 0, block = 16;
        if (oid_is(et.content, et.clen, oidAES128, sizeof oidAES128)) { ccAlg = 0; klen = 16; }
        else if (oid_is(et.content, et.clen, oidAES192, sizeof oidAES192)) { ccAlg = 0; klen = 24; }
        else if (oid_is(et.content, et.clen, oidAES256, sizeof oidAES256)) { ccAlg = 0; klen = 32; }
        else if (oid_is(et.content, et.clen, oidEDE3, sizeof oidEDE3)) { ccAlg = 2; klen = 24; block = 8; }
        else if (oid_is(et.content, et.clen, oidDES, sizeof oidDES)) { ccAlg = 1; klen = 8; block = 8; }
        else return 0;
        if (keylenOpt > 0) klen = (size_t)keylenOpt;
        if (!iv || ivlen != block) return 0;
        uint8_t *key = malloc(klen ? klen : 1);
        if (!key) return 0;
        int ok = pbkdf2_derive(prf, pwRaw, pwRawLen, salt, saltlen, iter, key, klen);
        if (ok) ok = cc_cbc_decrypt(ccAlg, key, klen, iv, enc, enclen, out, outlen);
        free(key);
        if (!ok) return 0;
        if (!p12_unpad(*out, *outlen, block, outlen)) { free(*out); *out = NULL; return 0; }
        return 1;
    }
    /* Legacy PBE: params SEQ { salt OCTET, iter INT }, PKCS12 KDF SHA1. */
    if (!haveParams || pt.tag != 0x30) return 0;
    Der pd = { pc, pc + pcl };
    DerTlv sp, it2;
    if (!der_next(&pd, &sp) || sp.tag != 0x04) return 0;
    if (!der_next(&pd, &it2) || it2.tag != 0x02) return 0;
    long iter = der_int(it2.content, it2.clen);
    size_t dkLen = 0, ivLen = 0, block = 8;
    uint32_t ccAlg = 0;
    int isRC4 = 0, isRC2 = 0, twoKey = 0;
    if (oid_is(oid, olen, pbe3DES, sizeof pbe3DES)) { dkLen = 24; ivLen = 8; ccAlg = 2; }
    else if (oid_is(oid, olen, pbe2DES, sizeof pbe2DES)) { dkLen = 16; ivLen = 8; ccAlg = 2; twoKey = 1; }
    else if (oid_is(oid, olen, pbeRC4_128, sizeof pbeRC4_128)) { dkLen = 16; ivLen = 0; isRC4 = 1; }
    else if (oid_is(oid, olen, pbeRC4_40, sizeof pbeRC4_40)) { dkLen = 5; ivLen = 0; isRC4 = 1; }
    else if (oid_is(oid, olen, pbeRC2_128, sizeof pbeRC2_128)) { dkLen = 16; ivLen = 8; isRC2 = 1; }
    else if (oid_is(oid, olen, pbeRC2_40, sizeof pbeRC2_40)) { dkLen = 5; ivLen = 8; isRC2 = 1; }
    else return 0;
    if (isRC2) return 0;
    uint8_t key[32], iv[16];
    if (!pkcs12_kdf(HK_SHA1, 1, pw, pwlen, sp.content, sp.clen, iter, key, dkLen)) return 0;
    if (twoKey) { memcpy(key + 16, key, 8); dkLen = 24; }
    if (isRC4) {
        uint8_t *buf = malloc(enclen ? enclen : 1);
        if (!buf) return 0;
        rc4_crypt(key, dkLen, enc, enclen, buf);
        *out = buf;
        *outlen = enclen;
        return 1;
    }
    if (!pkcs12_kdf(HK_SHA1, 2, pw, pwlen, sp.content, sp.clen, iter, iv, ivLen)) return 0;
    if (!cc_cbc_decrypt(ccAlg, key, dkLen, iv, enc, enclen, out, outlen)) return 0;
    if (!p12_unpad(*out, *outlen, block, outlen)) { free(*out); *out = NULL; return 0; }
    return 1;
}

typedef struct {
    SecKeyRef key;
    CFDataRef localKeyID;
} P12KeyEnt;

typedef struct {
    SecCertificateRef cert;
    CFDataRef localKeyID;
    bool used;
} P12CertEnt;

static OSStatus p12_add_bag(const uint8_t *bag, size_t baglen, const uint8_t *pw, size_t pwlen, const uint8_t *pwRaw, size_t pwRawLen,
                            CFMutableArrayRef keys, CFMutableArrayRef keyIDs, CFMutableArrayRef keyLabels,
                            CFMutableArrayRef certs, CFMutableArrayRef certIDs, CFMutableArrayRef certLabels) {
    static const uint8_t oidKeyBag[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x0a,0x01,0x01};
    static const uint8_t oidShrouded[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x0a,0x01,0x02};
    static const uint8_t oidCertBag[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x0c,0x0a,0x01,0x03};
    static const uint8_t oidLocalKeyID[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x15};
    static const uint8_t oidFriendlyName[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x09,0x14};
    Der d = { bag, bag + baglen };
    DerTlv bt;
    if (!der_next(&d, &bt) || bt.tag != 0x30) return P12_DECODE;
    Der bd = { bt.content, bt.content + bt.clen };
    DerTlv idt, valt;
    if (!der_next(&bd, &idt) || idt.tag != 0x06) return P12_DECODE;
    if (!der_next(&bd, &valt) || valt.tag != 0xa0) return P12_DECODE;
    CFDataRef localKeyID = NULL;
    CFStringRef friendlyName = NULL;
    DerTlv at;
    if (der_next(&bd, &at) && at.tag == 0x31) {
        Der ad = { at.content, at.content + at.clen };
        DerTlv attr;
        while (der_next(&ad, &attr) && attr.tag == 0x30) {
            Der ac = { attr.content, attr.content + attr.clen };
            DerTlv ao, av;
            if (!der_next(&ac, &ao) || ao.tag != 0x06) continue;
            if (!der_next(&ac, &av) || av.tag != 0x31) continue;
            Der vc = { av.content, av.content + av.clen };
            DerTlv vv;
            if (!der_next(&vc, &vv)) continue;
            if (!localKeyID && oid_is(ao.content, ao.clen, oidLocalKeyID, sizeof oidLocalKeyID) && vv.tag == 0x04) {
                localKeyID = CFDataCreate(kCFAllocatorDefault, vv.content, (CFIndex)vv.clen);
            } else if (!friendlyName && oid_is(ao.content, ao.clen, oidFriendlyName, sizeof oidFriendlyName) && vv.tag == 0x1e && (vv.clen % 2) == 0) {
                CFIndex nch = (CFIndex)(vv.clen / 2);
                UniChar *uc = malloc((size_t)(nch ? nch : 1) * sizeof(UniChar));
                if (uc) {
                    for (CFIndex i = 0; i < nch; i++) uc[i] = (UniChar)(((uint32_t)vv.content[2 * i] << 8) | vv.content[2 * i + 1]);
                    friendlyName = CFStringCreateWithCharacters(kCFAllocatorDefault, uc, nch);
                    free(uc);
                }
            }
        }
    }
    Der vd = { valt.content, valt.content + valt.clen };
    DerTlv inner;
    if (!der_next(&vd, &inner)) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
    if (oid_is(idt.content, idt.clen, oidKeyBag, sizeof oidKeyBag)) {
        CFDataRef kd = CFDataCreate(kCFAllocatorDefault, inner.tlv, (CFIndex)inner.tlen);
        SecKeyRef key = kd ? SecKeyCreateWithData(kd, NULL, NULL) : NULL;
        if (kd) CFRelease(kd);
        if (!key) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        CFArrayAppendValue(keys, key);
        CFRelease(key);
        CFArrayAppendValue(keyIDs, localKeyID ? (CFTypeRef)localKeyID : (CFTypeRef)kCFNull);
        CFArrayAppendValue(keyLabels, friendlyName ? (CFTypeRef)friendlyName : (CFTypeRef)kCFNull);
        if (localKeyID) CFRelease(localKeyID);
        if (friendlyName) CFRelease(friendlyName);
        return P12_OK;
    }
    if (oid_is(idt.content, idt.clen, oidShrouded, sizeof oidShrouded) && inner.tag == 0x30) {
        Der sd = { inner.content, inner.content + inner.clen };
        DerTlv algt, oct;
        if (!der_next(&sd, &algt) || algt.tag != 0x30 || !der_next(&sd, &oct) || oct.tag != 0x04) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        uint8_t *plain = NULL;
        size_t plen = 0;
        if (!p12_decrypt_bag(algt.content, algt.clen, oct.content, oct.clen, pw, pwlen, pwRaw, pwRawLen, &plain, &plen)) {
            if (localKeyID) CFRelease(localKeyID);
            if (friendlyName) CFRelease(friendlyName);
            return P12_AUTH;
        }
        CFDataRef kd = CFDataCreate(kCFAllocatorDefault, plain, (CFIndex)plen);
        free(plain);
        SecKeyRef key = kd ? SecKeyCreateWithData(kd, NULL, NULL) : NULL;
        if (kd) CFRelease(kd);
        if (!key) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        CFArrayAppendValue(keys, key);
        CFRelease(key);
        CFArrayAppendValue(keyIDs, localKeyID ? (CFTypeRef)localKeyID : (CFTypeRef)kCFNull);
        CFArrayAppendValue(keyLabels, friendlyName ? (CFTypeRef)friendlyName : (CFTypeRef)kCFNull);
        if (localKeyID) CFRelease(localKeyID);
        if (friendlyName) CFRelease(friendlyName);
        return P12_OK;
    }
    if (oid_is(idt.content, idt.clen, oidCertBag, sizeof oidCertBag) && inner.tag == 0x30) {
        Der cd = { inner.content, inner.content + inner.clen };
        DerTlv coid, cval;
        if (!der_next(&cd, &coid) || coid.tag != 0x06 || !der_next(&cd, &cval) || cval.tag != 0xa0) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        Der vd2 = { cval.content, cval.content + cval.clen };
        DerTlv certOct;
        if (!der_next(&vd2, &certOct) || certOct.tag != 0x04) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        CFDataRef certd = CFDataCreate(kCFAllocatorDefault, certOct.content, (CFIndex)certOct.clen);
        SecCertificateRef cert = certd ? SecCertificateCreateWithData(kCFAllocatorDefault, certd) : NULL;
        if (certd) CFRelease(certd);
        if (!cert) { if (localKeyID) CFRelease(localKeyID); if (friendlyName) CFRelease(friendlyName); return P12_DECODE; }
        CFArrayAppendValue(certs, cert);
        CFRelease(cert);
        CFArrayAppendValue(certIDs, localKeyID ? (CFTypeRef)localKeyID : (CFTypeRef)kCFNull);
        CFArrayAppendValue(certLabels, friendlyName ? (CFTypeRef)friendlyName : (CFTypeRef)kCFNull);
        if (localKeyID) CFRelease(localKeyID);
        if (friendlyName) CFRelease(friendlyName);
        return P12_OK;
    }
    if (localKeyID) CFRelease(localKeyID);
    if (friendlyName) CFRelease(friendlyName);
    return P12_OK;
}

static OSStatus p12_parse_safecontents(const uint8_t *data, size_t len, const uint8_t *pw, size_t pwlen, const uint8_t *pwRaw, size_t pwRawLen,
                                       CFMutableArrayRef keys, CFMutableArrayRef keyIDs, CFMutableArrayRef keyLabels,
                                       CFMutableArrayRef certs, CFMutableArrayRef certIDs, CFMutableArrayRef certLabels) {
    Der d = { data, data + len };
    DerTlv st;
    if (!der_next(&d, &st) || st.tag != 0x30) return P12_DECODE;
    Der bags = { st.content, st.content + st.clen };
    DerTlv bt;
    while (der_next(&bags, &bt)) {
        OSStatus st2 = p12_add_bag(bt.tlv, bt.tlen, pw, pwlen, pwRaw, pwRawLen, keys, keyIDs, keyLabels, certs, certIDs, certLabels);
        if (st2) return st2;
    }
    return P12_OK;
}

static OSStatus p12_parse_contentinfo(const uint8_t *data, size_t len, const uint8_t *pw, size_t pwlen, const uint8_t *pwRaw, size_t pwRawLen,
                                      CFMutableArrayRef keys, CFMutableArrayRef keyIDs, CFMutableArrayRef keyLabels,
                                      CFMutableArrayRef certs, CFMutableArrayRef certIDs, CFMutableArrayRef certLabels) {
    static const uint8_t oidData[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x01};
    static const uint8_t oidEncData[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x06};
    Der d = { data, data + len };
    DerTlv cit;
    if (!der_next(&d, &cit) || cit.tag != 0x30) return P12_DECODE;
    Der cd = { cit.content, cit.content + cit.clen };
    DerTlv oidt, valt;
    if (!der_next(&cd, &oidt) || oidt.tag != 0x06) return P12_DECODE;
    if (!der_next(&cd, &valt) || valt.tag != 0xa0) return P12_DECODE;
    if (oid_is(oidt.content, oidt.clen, oidData, sizeof oidData)) {
        Der vd = { valt.content, valt.content + valt.clen };
        DerTlv oct;
        if (!der_next(&vd, &oct) || oct.tag != 0x04) return P12_DECODE;
        return p12_parse_safecontents(oct.content, oct.clen, pw, pwlen, pwRaw, pwRawLen, keys, keyIDs, keyLabels, certs, certIDs, certLabels);
    }
    if (oid_is(oidt.content, oidt.clen, oidEncData, sizeof oidEncData)) {
        Der vd = { valt.content, valt.content + valt.clen };
        DerTlv ect;
        if (!der_next(&vd, &ect) || ect.tag != 0x30) return P12_DECODE;
        Der ed = { ect.content, ect.content + ect.clen };
        DerTlv ver, eci;
        if (!der_next(&ed, &ver) || ver.tag != 0x02 || !der_next(&ed, &eci) || eci.tag != 0x30) return P12_DECODE;
        Der eid = { eci.content, eci.content + eci.clen };
        DerTlv coid, algt, enct;
        if (!der_next(&eid, &coid) || coid.tag != 0x06 || !der_next(&eid, &algt) || algt.tag != 0x30) return P12_DECODE;
        if (!der_next(&eid, &enct) || (enct.tag != 0x04 && enct.tag != 0x80)) return P12_DECODE;
        uint8_t *plain = NULL;
        size_t plen = 0;
        if (!p12_decrypt_bag(algt.content, algt.clen, enct.content, enct.clen, pw, pwlen, pwRaw, pwRawLen, &plain, &plen)) return P12_AUTH;
        OSStatus st2 = p12_parse_safecontents(plain, plen, pw, pwlen, pwRaw, pwRawLen, keys, keyIDs, keyLabels, certs, certIDs, certLabels);
        free(plain);
        return st2;
    }
    return P12_OK;
}

static OSStatus p12_parse(const uint8_t *data, size_t len, const uint8_t *pw, size_t pwlen, const uint8_t *pwRaw, size_t pwRawLen,
                          CFMutableArrayRef keys, CFMutableArrayRef keyIDs, CFMutableArrayRef keyLabels,
                          CFMutableArrayRef certs, CFMutableArrayRef certIDs, CFMutableArrayRef certLabels) {
    Der d = { data, data + len };
    DerTlv pfx;
    if (!der_next(&d, &pfx) || pfx.tag != 0x30) return P12_DECODE;
    Der pd = { pfx.content, pfx.content + pfx.clen };
    DerTlv ver, ci;
    if (!der_next(&pd, &ver) || ver.tag != 0x02 || !der_next(&pd, &ci) || ci.tag != 0x30) return P12_DECODE;
    /* authSafe ContentInfo: extract OCTET STRING contents for MAC + parse. */
    static const uint8_t oidData[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x01};
    Der cd = { ci.content, ci.content + ci.clen };
    DerTlv oidt, valt, oct;
    if (!der_next(&cd, &oidt) || oidt.tag != 0x06 || !oid_is(oidt.content, oidt.clen, oidData, sizeof oidData)) return P12_DECODE;
    if (!der_next(&cd, &valt) || valt.tag != 0xa0) return P12_DECODE;
    Der vd = { valt.content, valt.content + valt.clen };
    if (!der_next(&vd, &oct) || oct.tag != 0x04) return P12_DECODE;
    DerTlv mac;
    if (der_next(&pd, &mac) && mac.tag == 0x30) {
        Der md = { mac.content, mac.content + mac.clen };
        DerTlv di, salt, iterT;
        if (!der_next(&md, &di) || di.tag != 0x30 || !der_next(&md, &salt) || salt.tag != 0x04 || !der_next(&md, &iterT) || iterT.tag != 0x02) return P12_DECODE;
        Der did = { di.content, di.content + di.clen };
        DerTlv algt, mact;
        if (!der_next(&did, &algt) || algt.tag != 0x30 || !der_next(&did, &mact) || mact.tag != 0x04) return P12_DECODE;
        Der ad2 = { algt.content, algt.content + algt.clen };
        DerTlv ao;
        HashKind hk;
        if (!der_next(&ad2, &ao) || ao.tag != 0x06 || !hk_oid_kind(ao.content, ao.clen, &hk)) return P12_DECODE;
        long iter = der_int(iterT.content, iterT.clen);
        uint8_t mackey[64];
        if (!pkcs12_kdf(hk, 3, pw, pwlen, salt.content, salt.clen, iter, mackey, (size_t)hk_len(hk))) return P12_DECODE;
        uint8_t expect[64];
        hk_hmac(hk, mackey, (size_t)hk_len(hk), oct.content, oct.clen, expect);
        if (mact.clen != hk_len(hk) || memcmp(expect, mact.content, (size_t)hk_len(hk))) return P12_AUTH;
    }
    Der sd = { oct.content, oct.content + oct.clen };
    DerTlv seq;
    if (!der_next(&sd, &seq) || seq.tag != 0x30) return P12_DECODE;
    Der cis = { seq.content, seq.content + seq.clen };
    DerTlv cit2;
    while (der_next(&cis, &cit2)) {
        OSStatus st2 = p12_parse_contentinfo(cit2.tlv, cit2.tlen, pw, pwlen, pwRaw, pwRawLen, keys, keyIDs, keyLabels, certs, certIDs, certLabels);
        if (st2) return st2;
    }
    return P12_OK;
}

static uint8_t *p12_password_bytes(CFTypeRef passphrase, size_t *outLen) {
    *outLen = 0;
    if (!passphrase) return NULL;
    if (CFGetTypeID(passphrase) == CFDataGetTypeID()) {
        size_t n = (size_t)CFDataGetLength((CFDataRef)passphrase);
        uint8_t *b = malloc(n ? n : 1);
        if (!b) return NULL;
        if (n) memcpy(b, CFDataGetBytePtr((CFDataRef)passphrase), n);
        *outLen = n;
        return b;
    }
    if (CFGetTypeID(passphrase) == CFStringGetTypeID()) {
        CFIndex nch = CFStringGetLength((CFStringRef)passphrase);
        if (nch == 0) { *outLen = 0; return malloc(1); }
        uint8_t *b = malloc((size_t)nch * 2 + 2);
        if (!b) return NULL;
        for (CFIndex i = 0; i < nch; i++) {
            UniChar ch = CFStringGetCharacterAtIndex((CFStringRef)passphrase, i);
            b[2 * i] = (uint8_t)(ch >> 8);
            b[2 * i + 1] = (uint8_t)(ch & 0xff);
        }
        b[2 * nch] = 0;
        b[2 * nch + 1] = 0;
        *outLen = (size_t)nch * 2 + 2;
        return b;
    }
    return NULL;
}

static uint8_t *p12_password_raw(CFTypeRef passphrase, size_t *outLen) {
    *outLen = 0;
    if (!passphrase) return NULL;
    if (CFGetTypeID(passphrase) == CFDataGetTypeID()) return p12_password_bytes(passphrase, outLen);
    if (CFGetTypeID(passphrase) == CFStringGetTypeID()) {
        CFIndex n = CFStringGetLength((CFStringRef)passphrase);
        if (n == 0) return malloc(1);
        CFStringRef s = (CFStringRef)passphrase;
        CFIndex used = 0;
        CFIndex cap = CFStringGetMaximumSizeForEncoding(n, kCFStringEncodingUTF8) + 1;
        uint8_t *b = malloc((size_t)cap);
        if (!b) return NULL;
        CFStringGetBytes(s, CFRangeMake(0, n), kCFStringEncodingUTF8, 0, false, b, cap, &used);
        *outLen = (size_t)used;
        return b;
    }
    return NULL;
}

static bool p12_key_matches_cert(SecKeyRef key, SecCertificateRef cert) {
    SecKeyRef pub = SecKeyCopyPublicKey(key);
    if (!pub) return false;
    SecKeyRef cpub = SecCertificateCopyKey(cert);
    bool ok = false;
    if (cpub) {
        CFDataRef a = SecKeyCopyExternalRepresentation(pub, NULL);
        CFDataRef b = SecKeyCopyExternalRepresentation(cpub, NULL);
        if (a && b && CFDataGetLength(a) == CFDataGetLength(b) &&
            !memcmp(CFDataGetBytePtr(a), CFDataGetBytePtr(b), (size_t)CFDataGetLength(a))) ok = true;
        if (a) CFRelease(a);
        if (b) CFRelease(b);
        CFRelease(cpub);
    }
    CFRelease(pub);
    return ok;
}

static OSStatus p12_collect(CFDataRef data, CFTypeRef passphrase,
                            CFMutableArrayRef *outKeys, CFMutableArrayRef *outKeyIDs, CFMutableArrayRef *outKeyLabels,
                            CFMutableArrayRef *outCerts, CFMutableArrayRef *outCertIDs, CFMutableArrayRef *outCertLabels) {
    size_t pwlen = 0;
    uint8_t *pw = passphrase ? p12_password_bytes(passphrase, &pwlen) : malloc(1);
    if (!pw) return P12_AUTH;
    CFMutableArrayRef keys = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef keyIDs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef keyLabels = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef certIDs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef certLabels = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!keys || !keyIDs || !keyLabels || !certs || !certIDs || !certLabels) {
        if (keys) CFRelease(keys);
        if (keyIDs) CFRelease(keyIDs);
        if (keyLabels) CFRelease(keyLabels);
        if (certs) CFRelease(certs);
        if (certIDs) CFRelease(certIDs);
        if (certLabels) CFRelease(certLabels);
        free(pw);
        return -108;
    }
    size_t pwRawLen = 0;
    uint8_t *pwRaw = passphrase ? p12_password_raw(passphrase, &pwRawLen) : malloc(1);
    if (!pwRaw && pwlen) { CFRelease(keys); CFRelease(keyIDs); CFRelease(keyLabels); CFRelease(certs); CFRelease(certIDs); CFRelease(certLabels); free(pw); return P12_AUTH; }
    OSStatus st = p12_parse(CFDataGetBytePtr(data), (size_t)CFDataGetLength(data), pw, pwlen, pwRaw, pwRawLen, keys, keyIDs, keyLabels, certs, certIDs, certLabels);
    free(pwRaw);
    free(pw);
    if (st) {
        CFRelease(keys); CFRelease(keyIDs); CFRelease(keyLabels); CFRelease(certs); CFRelease(certIDs); CFRelease(certLabels);
        return st;
    }
    *outKeys = keys;
    *outKeyIDs = keyIDs;
    *outKeyLabels = keyLabels;
    *outCerts = certs;
    *outCertIDs = certIDs;
    *outCertLabels = certLabels;
    return 0;
}

/* Items obtained by importing into a keychain are keychain-backed; the host
 * refuses PKCS12 export of floating items (errSecParam). */
static CFMutableArrayRef p12_kc_registry(void) {
    static CFMutableArrayRef reg = NULL;
    if (!reg) reg = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    return reg;
}

static void p12_kc_register(CFTypeRef item) {
    CFMutableArrayRef reg = p12_kc_registry();
    if (reg && item) CFArrayAppendValue(reg, item);
}

static int p12_kc_contains(CFTypeRef item) {
    CFMutableArrayRef reg = p12_kc_registry();
    if (!reg || !item) return 0;
    for (CFIndex i = 0; i < CFArrayGetCount(reg); i++) {
        if (CFArrayGetValueAtIndex(reg, i) == item) return 1;
    }
    return 0;
}

OSStatus SecPKCS12Import(CFDataRef pkcs12_data, CFDictionaryRef options, CFArrayRef *items) {
    if (!pkcs12_data || CFGetTypeID(pkcs12_data) != CFDataGetTypeID() || !items) return IE_ERR_PARAM;
    *items = NULL;
    CFTypeRef passphrase = options ? CFDictionaryGetValue(options, kSecImportExportPassphrase) : NULL;
    CFMutableArrayRef keys = NULL, keyIDs = NULL, keyLabels = NULL, certs = NULL, certIDs = NULL, certLabels = NULL;
    OSStatus st = p12_collect(pkcs12_data, passphrase, &keys, &keyIDs, &keyLabels, &certs, &certIDs, &certLabels);
    if (st) return st;
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) { CFRelease(keys); CFRelease(keyIDs); CFRelease(keyLabels); CFRelease(certs); CFRelease(certIDs); CFRelease(certLabels); return IE_ERR_ALLOCATE; }
    CFIndex ncerts = CFArrayGetCount(certs);
    bool *used = calloc((size_t)(ncerts ? ncerts : 1), sizeof(bool));
    for (CFIndex ki = 0; ki < CFArrayGetCount(keys); ki++) {
        SecKeyRef key = (SecKeyRef)CFArrayGetValueAtIndex(keys, ki);
        CFTypeRef kid = CFArrayGetValueAtIndex(keyIDs, ki);
        CFIndex match = -1;
        if (kid != (CFTypeRef)kCFNull) {
            for (CFIndex ci = 0; ci < ncerts; ci++) {
                if (used[ci]) continue;
                CFTypeRef cid = CFArrayGetValueAtIndex(certIDs, ci);
                if (cid != (CFTypeRef)kCFNull && CFEqual(kid, cid)) { match = ci; break; }
            }
        }
        if (match < 0) {
            for (CFIndex ci = 0; ci < ncerts; ci++) {
                if (used[ci]) continue;
                if (p12_key_matches_cert(key, (SecCertificateRef)CFArrayGetValueAtIndex(certs, ci))) { match = ci; break; }
            }
        }
        if (match < 0) continue;
        used[match] = true;
        SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(certs, match);
        SecIdentityRef ident = SecIdentityCreate(kCFAllocatorDefault, cert, key);
        if (!ident) continue;
        CFMutableDictionaryRef item = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!item) { CFRelease(ident); continue; }
        CFMutableArrayRef chainMut = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(chainMut, cert);
        SecCertificateRef chainTail = cert;
        for (;;) {
            CFDataRef iss = SecCertificateCopyIssuerSequence(chainTail);
            bool advanced = false;
            if (iss) {
                for (CFIndex ci2 = 0; ci2 < ncerts; ci2++) {
                    if (used[ci2]) continue;
                    SecCertificateRef cand = (SecCertificateRef)CFArrayGetValueAtIndex(certs, ci2);
                    CFDataRef sub = SecCertificateCopySubjectSequence(cand);
                    bool eq = sub && CFDataGetLength(sub) == CFDataGetLength(iss) &&
                              memcmp(CFDataGetBytePtr(sub), CFDataGetBytePtr(iss), (size_t)CFDataGetLength(iss)) == 0;
                    if (sub) CFRelease(sub);
                    if (eq) {
                        used[ci2] = true;
                        CFArrayAppendValue(chainMut, cand);
                        chainTail = cand;
                        advanced = true;
                        break;
                    }
                }
                CFRelease(iss);
            }
            if (!advanced) break;
        }
        const void *cv[1] = { cert };
        CFArrayRef chain = chainMut ? CFArrayCreateCopy(kCFAllocatorDefault, chainMut) : CFArrayCreate(kCFAllocatorDefault, cv, 1, &kCFTypeArrayCallBacks);
        if (chainMut) CFRelease(chainMut);
        SecPolicyRef pol = SecPolicyCreateBasicX509();
        SecTrustRef trust = NULL;
        if (chain && pol) SecTrustCreateWithCertificates(chain, pol, &trust);
        if (trust) { CFDictionarySetValue(item, kSecImportItemTrust, trust); CFRelease(trust); }
        CFDictionarySetValue(item, kSecImportItemIdentity, ident);
        if (chain) { CFDictionarySetValue(item, kSecImportItemCertChain, chain); CFRelease(chain); }
        { CFTypeRef cid = CFArrayGetValueAtIndex(certIDs, match);
          CFTypeRef kidv = (cid != (CFTypeRef)kCFNull) ? cid : kid;
          if (kidv != (CFTypeRef)kCFNull && kidv) CFDictionarySetValue(item, kSecImportItemKeyID, kidv); }
        { CFTypeRef clab = CFArrayGetValueAtIndex(certLabels, match);
          CFTypeRef klab = CFArrayGetValueAtIndex(keyLabels, ki);
          CFTypeRef lab = (clab != (CFTypeRef)kCFNull) ? clab : klab;
          if (lab != (CFTypeRef)kCFNull && lab) CFDictionarySetValue(item, kSecImportItemLabel, lab); }
        if (pol) CFRelease(pol);
        CFArrayAppendValue(out, item);
        CFRelease(item);
        CFRelease(ident);
    }
    for (CFIndex ci = 0; ci < ncerts; ci++) {
        if (used && used[ci]) continue;
        SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(certs, ci);
        CFMutableDictionaryRef item = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!item) continue;
        const void *cv[1] = { cert };
        CFArrayRef chain = CFArrayCreate(kCFAllocatorDefault, cv, 1, &kCFTypeArrayCallBacks);
        if (chain) { CFDictionarySetValue(item, kSecImportItemCertChain, chain); CFRelease(chain); }
        { CFTypeRef cid = CFArrayGetValueAtIndex(certIDs, ci);
          if (cid != (CFTypeRef)kCFNull && cid) CFDictionarySetValue(item, kSecImportItemKeyID, cid); }
        { CFTypeRef lab = CFArrayGetValueAtIndex(certLabels, ci);
          if (lab != (CFTypeRef)kCFNull && lab) CFDictionarySetValue(item, kSecImportItemLabel, lab); }
        CFArrayAppendValue(out, item);
        CFRelease(item);
    }
    free(used);
    CFRelease(keys); CFRelease(keyIDs); CFRelease(keyLabels); CFRelease(certs); CFRelease(certIDs); CFRelease(certLabels);
    *items = out;
    return 0;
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
            CFMutableArrayRef kk = NULL, kid2 = NULL, klab2 = NULL, cc2 = NULL, cid2 = NULL, clab2 = NULL;
            st = p12_collect(importedData, keyParams->passphrase, &kk, &kid2, &klab2, &cc2, &cid2, &clab2);
            if (!st && importKeychain) {
                CFIndex ncerts2 = CFArrayGetCount(cc2);
                bool *used2 = calloc((size_t)(ncerts2 ? ncerts2 : 1), sizeof(bool));
                for (CFIndex ki = 0; ki < CFArrayGetCount(kk); ki++) {
                    SecKeyRef key = (SecKeyRef)CFArrayGetValueAtIndex(kk, ki);
                    CFTypeRef kid = CFArrayGetValueAtIndex(kid2, ki);
                    CFIndex match = -1;
                    if (kid != (CFTypeRef)kCFNull) {
                        for (CFIndex ci = 0; ci < ncerts2; ci++) {
                            if (used2[ci]) continue;
                            CFTypeRef cid = CFArrayGetValueAtIndex(cid2, ci);
                            if (cid != (CFTypeRef)kCFNull && CFEqual(kid, cid)) { match = ci; break; }
                        }
                    }
                    if (match < 0) {
                        for (CFIndex ci = 0; ci < ncerts2; ci++) {
                            if (used2[ci]) continue;
                            if (p12_key_matches_cert(key, (SecCertificateRef)CFArrayGetValueAtIndex(cc2, ci))) { match = ci; break; }
                        }
                    }
                    if (match < 0) continue;
                    used2[match] = true;
                    SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(cc2, match);
                    SecIdentityRef ident = SecIdentityCreate(kCFAllocatorDefault, cert, key);
                    if (ident) {
                        CFArrayAppendValue(items, ident);
                        p12_kc_register(ident);
                        p12_kc_register(cert);
                        p12_kc_register(key);
                        CFRelease(ident);
                    } else {
                        CFArrayAppendValue(items, cert);
                        p12_kc_register(cert);
                    }
                }
                for (CFIndex ci = 0; ci < ncerts2; ci++) {
                    if (used2 && used2[ci]) continue;
                    CFTypeRef cert = CFArrayGetValueAtIndex(cc2, ci);
                    CFArrayAppendValue(items, cert);
                    p12_kc_register(cert);
                }
                free(used2);
            } else if (!st) {
                for (CFIndex i2 = 0; i2 < CFArrayGetCount(kk); i2++) CFArrayAppendValue(items, CFArrayGetValueAtIndex(kk, i2));
                for (CFIndex i2 = 0; i2 < CFArrayGetCount(cc2); i2++) CFArrayAppendValue(items, CFArrayGetValueAtIndex(cc2, i2));
            }
            if (!st) {
                type = kSecItemTypeAggregate;
                outFmt = kSecFormatPKCS12;
            }
            if (kk) CFRelease(kk);
            if (kid2) CFRelease(kid2);
            if (klab2) CFRelease(klab2);
            if (cc2) CFRelease(cc2);
            if (cid2) CFRelease(cid2);
            if (clab2) CFRelease(clab2);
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

static int buf_tlv_raw(Buf *out, uint8_t tag, const uint8_t *content, size_t len) {
    return buf_put(out, &tag, 1) && buf_len(out, len) && buf_put(out, content, len);
}

static int buf_oid_der(Buf *out, const uint8_t *oid, size_t len) {
    return buf_tlv_raw(out, 0x06, oid, len);
}

static int buf_int_der(Buf *out, long v) {
    uint8_t tmp[16];
    int n = 0;
    if (v == 0) {
        tmp[n++] = 0;
    } else {
        uint8_t rev[8];
        int rn = 0;
        long x = v;
        while (x) { rev[rn++] = (uint8_t)(x & 0xff); x >>= 8; }
        if (rev[rn - 1] & 0x80) tmp[n++] = 0;
        while (rn) tmp[n++] = rev[--rn];
    }
    return buf_tlv_raw(out, 0x02, tmp, (size_t)n);
}

static int buf_octet_der(Buf *out, const void *p, size_t n) {
    return buf_tlv_raw(out, 0x04, (const uint8_t *)p, n);
}

static int buf_null_der(Buf *out) {
    uint8_t t = 0x05, l = 0;
    return buf_put(out, &t, 1) && buf_put(out, &l, 1);
}

static int buf_seq_der(Buf *out, const Buf *content) {
    return buf_tlv(out, 0x30, content);
}

static int cc_cbc_encrypt_padded(const uint8_t *key, size_t klen, const uint8_t *iv,
                                 const uint8_t *in, size_t inlen, uint8_t **out, size_t *outlen) {
    size_t pad = 16 - (inlen % 16);
    size_t total = inlen + pad;
    uint8_t *buf = malloc(total);
    if (!buf) return 0;
    memcpy(buf, in, inlen);
    memset(buf + inlen, (int)pad, pad);
    void *ref = NULL;
    if (CCCryptorCreate(0, 0, 0, key, klen, iv, &ref) != 0 || !ref) { free(buf); return 0; }
    uint8_t *enc = malloc(total + 16);
    if (!enc) { CCCryptorRelease(ref); free(buf); return 0; }
    size_t done = 0, moved = 0, fin = 0;
    int ok = CCCryptorUpdate(ref, buf, total, enc, total + 16, &moved) == 0;
    done = moved;
    if (ok) ok = CCCryptorFinal(ref, enc + done, total + 16 - done, &fin) == 0;
    CCCryptorRelease(ref);
    free(buf);
    if (!ok || done + fin != total) { free(enc); return 0; }
    *out = enc;
    *outlen = total;
    return 1;
}

static uint8_t *p12_bmp_from_utf8(const uint8_t *s, size_t n, size_t *outLen) {
    *outLen = 0;
    if (n == 0) return malloc(1);
    Buf b = { 0 };
    size_t i = 0;
    while (i < n) {
        uint32_t cp;
        size_t adv;
        uint8_t c = s[i];
        if (c < 0x80) { cp = c; adv = 1; }
        else if ((c & 0xe0) == 0xc0 && i + 1 < n && (s[i + 1] & 0xc0) == 0x80) { cp = ((uint32_t)(c & 0x1f) << 6) | (s[i + 1] & 0x3f); adv = 2; }
        else if ((c & 0xf0) == 0xe0 && i + 2 < n && (s[i + 1] & 0xc0) == 0x80 && (s[i + 2] & 0xc0) == 0x80) { cp = ((uint32_t)(c & 0x0f) << 12) | ((uint32_t)(s[i + 1] & 0x3f) << 6) | (s[i + 2] & 0x3f); adv = 3; }
        else if ((c & 0xf8) == 0xf0 && i + 3 < n && (s[i + 1] & 0xc0) == 0x80 && (s[i + 2] & 0xc0) == 0x80 && (s[i + 3] & 0xc0) == 0x80) { cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[i + 1] & 0x3f) << 12) | ((uint32_t)(s[i + 2] & 0x3f) << 6) | (s[i + 3] & 0x3f); adv = 4; }
        else { cp = 0xfffd; adv = 1; }
        if (cp > 0xffff) {
            uint32_t u = cp - 0x10000;
            uint16_t hi = (uint16_t)(0xd800 + (u >> 10));
            uint8_t t[2] = { (uint8_t)(hi >> 8), (uint8_t)hi };
            if (!buf_put(&b, t, 2)) { free(b.p); return NULL; }
            cp = 0xdc00 + (u & 0x3ff);
        }
        uint8_t t[2] = { (uint8_t)(cp >> 8), (uint8_t)cp };
        if (!buf_put(&b, t, 2)) { free(b.p); return NULL; }
        i += adv;
    }
    uint8_t z[2] = { 0, 0 };
    if (!buf_put(&b, z, 2)) { free(b.p); return NULL; }
    *outLen = b.len;
    return b.p;
}

static uint8_t *p12_export_pw_bmp(CFTypeRef passphrase, size_t *outLen) {
    *outLen = 0;
    if (!passphrase) return malloc(1);
    if (CFGetTypeID(passphrase) == CFStringGetTypeID()) return p12_password_bytes(passphrase, outLen);
    if (CFGetTypeID(passphrase) == CFDataGetTypeID()) {
        CFDataRef d = (CFDataRef)passphrase;
        return p12_bmp_from_utf8(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d), outLen);
    }
    return NULL;
}

static CFDataRef p12_key_pkcs8(SecKeyRef key) {
    static const uint8_t oidRsa[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01 };
    static const uint8_t oidEc[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01 };
    static const uint8_t oidP256[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07 };
    static const uint8_t oidP384[] = { 0x2b, 0x81, 0x04, 0x00, 0x22 };
    static const uint8_t oidP521[] = { 0x2b, 0x81, 0x04, 0x00, 0x23 };
    CFDataRef ext = SecKeyCopyExternalRepresentation(key, NULL);
    if (!ext) return NULL;
    const uint8_t *p = CFDataGetBytePtr(ext);
    size_t n = (size_t)CFDataGetLength(ext);
    Der d = { p, p + n };
    DerTlv t1, t2, t3;
    if (der_next(&d, &t1) && t1.tag == 0x30) {
        Der inner = { t1.content, t1.content + t1.clen };
        if (der_next(&inner, &t2) && t2.tag == 0x02 && der_next(&inner, &t3) && t3.tag == 0x30) return ext;
    }
    CFDictionaryRef attrs = SecKeyCopyAttributes(key);
    CFTypeRef ktype = attrs ? CFDictionaryGetValue(attrs, kSecAttrKeyType) : NULL;
    long bits = 0;
    CFNumberRef bn = attrs ? (CFNumberRef)CFDictionaryGetValue(attrs, kSecAttrKeySizeInBits) : NULL;
    if (bn) CFNumberGetValue(bn, kCFNumberLongType, &bits);
    Buf alg = { 0 }, algSeq = { 0 }, content = { 0 }, pkcs8 = { 0 };
    int ok = 0;
    if (ktype && CFEqual(ktype, kSecAttrKeyTypeRSA)) {
        ok = buf_oid_der(&alg, oidRsa, sizeof oidRsa) && buf_null_der(&alg);
    } else if (ktype && (CFEqual(ktype, kSecAttrKeyTypeEC) || CFEqual(ktype, kSecAttrKeyTypeECDSA))) {
        const uint8_t *curve = bits <= 384 ? oidP384 : oidP521;
        size_t clen = sizeof oidP384;
        if (bits <= 256) { curve = oidP256; clen = sizeof oidP256; }
        ok = buf_oid_der(&alg, oidEc, sizeof oidEc) && buf_oid_der(&alg, curve, clen);
    }
    if (attrs) CFRelease(attrs);
    if (!ok) { free(alg.p); return ext; }
    ok = buf_seq_der(&algSeq, &alg) && buf_int_der(&content, 0) &&
         buf_put(&content, algSeq.p, algSeq.len) &&
         buf_octet_der(&content, p, n) && buf_seq_der(&pkcs8, &content);
    free(alg.p);
    free(algSeq.p);
    free(content.p);
    if (!ok) { free(pkcs8.p); return ext; }
    CFDataRef out = CFDataCreate(kCFAllocatorDefault, pkcs8.p, (CFIndex)pkcs8.len);
    free(pkcs8.p);
    if (!out) return ext;
    CFRelease(ext);
    return out;
}

static int p12_local_key_id(SecKeyRef pub, uint8_t out[20]) {
    if (!pub) return 0;
    CFDataRef spki = SecKeyCopyExternalRepresentation(pub, NULL);
    if (!spki) return 0;
    CC_SHA1(CFDataGetBytePtr(spki), (uint32_t)CFDataGetLength(spki), out);
    CFRelease(spki);
    return 1;
}

static int buf_bag_local_key_id(Buf *bagContent, const uint8_t kid[20]) {
    static const uint8_t oidLocalKeyID[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x15 };
    Buf octet = { 0 }, valSet = { 0 }, attrContent = { 0 }, attr = { 0 }, outerSet = { 0 };
    int ok = buf_octet_der(&octet, kid, 20) && buf_tlv(&valSet, 0x31, &octet) &&
             buf_oid_der(&attrContent, oidLocalKeyID, sizeof oidLocalKeyID) &&
             buf_put(&attrContent, valSet.p, valSet.len) && buf_seq_der(&attr, &attrContent) &&
             buf_tlv(&outerSet, 0x31, &attr) && buf_put(bagContent, outerSet.p, outerSet.len);
    free(octet.p); free(valSet.p); free(attrContent.p); free(attr.p); free(outerSet.p);
    return ok;
}

static CFDataRef p12_export_build(CFArrayRef keys, CFArrayRef certs, CFTypeRef passphrase) {
    static const uint8_t oidData[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x01 };
    static const uint8_t oidPBES2[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x05, 0x0d };
    static const uint8_t oidPBKDF2[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x05, 0x0c };
    static const uint8_t oidPRF256[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x02, 0x09 };
    static const uint8_t oidAES256[] = { 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x01, 0x2a };
    static const uint8_t oidSHA256[] = { 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01 };
    static const uint8_t oidShrouded[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x0c, 0x0a, 0x01, 0x02 };
    static const uint8_t oidCertBag[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x0c, 0x0a, 0x01, 0x03 };
    static const uint8_t oidX509Bag[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x16, 0x01 };
    const long iter = 2048;
    size_t bmpLen = 0, rawLen = 0;
    uint8_t *bmp = p12_export_pw_bmp(passphrase, &bmpLen);
    uint8_t *raw = p12_password_raw(passphrase, &rawLen);
    if (!bmp || !raw) { free(bmp); free(raw); return NULL; }
    Buf authSafe = { 0 }, pfxContent = { 0 }, pfx = { 0 };
    CFDataRef out = NULL;
    int ok = 1;
    if (CFArrayGetCount(keys)) {
        Buf bags = { 0 };
        for (CFIndex i = 0; ok && i < CFArrayGetCount(keys); i++) {
            SecKeyRef key = (SecKeyRef)CFArrayGetValueAtIndex(keys, i);
            CFDataRef pkcs8 = p12_key_pkcs8(key);
            if (!pkcs8) { ok = 0; break; }
            uint8_t salt[16], iv[16], ekey[32];
            uint8_t *enc = NULL;
            size_t enclen = 0;
            Buf prfAlg = { 0 }, kdfParams = { 0 }, kdfAlg = { 0 }, encAlg = { 0 };
            Buf pbes2Params = { 0 }, algId = { 0 }, epkiContent = { 0 }, epki = { 0 };
            Buf bagVal = { 0 }, bagContent = { 0 }, bag = { 0 };
            ok = SecRandomCopyBytes(NULL, 16, salt) == 0 && SecRandomCopyBytes(NULL, 16, iv) == 0;
            if (ok) ok = pbkdf2_derive(HK_SHA256, raw, rawLen, salt, 16, iter, ekey, 32);
            if (ok) ok = cc_cbc_encrypt_padded(ekey, 32, iv, CFDataGetBytePtr(pkcs8),
                                               (size_t)CFDataGetLength(pkcs8), &enc, &enclen);
            if (ok) ok = buf_oid_der(&prfAlg, oidPRF256, sizeof oidPRF256) && buf_null_der(&prfAlg);
            if (ok) ok = buf_octet_der(&kdfParams, salt, 16) && buf_int_der(&kdfParams, iter) &&
                         buf_seq_der(&kdfParams, &prfAlg);
            if (ok) ok = buf_oid_der(&kdfAlg, oidPBKDF2, sizeof oidPBKDF2) && buf_seq_der(&kdfAlg, &kdfParams);
            if (ok) ok = buf_oid_der(&encAlg, oidAES256, sizeof oidAES256) && buf_octet_der(&encAlg, iv, 16);
            if (ok) ok = buf_seq_der(&pbes2Params, &kdfAlg) && buf_seq_der(&pbes2Params, &encAlg);
            if (ok) ok = buf_oid_der(&algId, oidPBES2, sizeof oidPBES2) && buf_seq_der(&algId, &pbes2Params);
            if (ok) ok = buf_seq_der(&epkiContent, &algId) && buf_octet_der(&epkiContent, enc, enclen) &&
                         buf_seq_der(&epki, &epkiContent);
            if (ok) ok = buf_tlv(&bagVal, 0xa0, &epki);
            if (ok) ok = buf_oid_der(&bagContent, oidShrouded, sizeof oidShrouded) &&
                         buf_put(&bagContent, bagVal.p, bagVal.len);
            if (ok) {
                SecKeyRef pub = SecKeyCopyPublicKey(key);
                uint8_t kid[20];
                if (pub && p12_local_key_id(pub, kid)) ok = buf_bag_local_key_id(&bagContent, kid);
                if (pub) CFRelease(pub);
            }
            if (ok) ok = buf_seq_der(&bag, &bagContent);
            if (ok) ok = buf_put(&bags, bag.p, bag.len);
            free(prfAlg.p); free(kdfParams.p); free(kdfAlg.p); free(encAlg.p);
            free(pbes2Params.p); free(algId.p); free(epkiContent.p); free(epki.p);
            free(bagVal.p); free(bagContent.p); free(bag.p);
            free(enc);
            CFRelease(pkcs8);
        }
        if (ok) {
            Buf safe = { 0 }, octetWrap = { 0 }, ciInner = { 0 }, ciContent = { 0 }, ci = { 0 };
            ok = buf_seq_der(&safe, &bags) && buf_octet_der(&octetWrap, safe.p, safe.len) &&
                 buf_tlv(&ciInner, 0xa0, &octetWrap) && buf_oid_der(&ciContent, oidData, sizeof oidData) &&
                 buf_put(&ciContent, ciInner.p, ciInner.len) && buf_seq_der(&ci, &ciContent);
            if (ok) ok = buf_put(&authSafe, ci.p, ci.len);
            free(safe.p); free(octetWrap.p); free(ciInner.p); free(ciContent.p); free(ci.p);
        }
        free(bags.p);
    }
    if (ok && CFArrayGetCount(certs)) {
        Buf bags = { 0 };
        for (CFIndex i = 0; ok && i < CFArrayGetCount(certs); i++) {
            CFDataRef der = SecCertificateCopyData((SecCertificateRef)CFArrayGetValueAtIndex(certs, i));
            if (!der) { ok = 0; break; }
            Buf certOctet = { 0 }, certType = { 0 }, certContent = { 0 }, certVal = { 0 };
            Buf bagVal2 = { 0 }, bagContent = { 0 }, bag = { 0 };
            ok = buf_octet_der(&certOctet, CFDataGetBytePtr(der), (size_t)CFDataGetLength(der)) &&
                 buf_tlv(&certType, 0xa0, &certOctet) && buf_oid_der(&certContent, oidX509Bag, sizeof oidX509Bag) &&
                 buf_put(&certContent, certType.p, certType.len) && buf_seq_der(&certVal, &certContent);
            if (ok) ok = buf_tlv(&bagVal2, 0xa0, &certVal) && buf_oid_der(&bagContent, oidCertBag, sizeof oidCertBag) &&
                         buf_put(&bagContent, bagVal2.p, bagVal2.len);
            if (ok) {
                SecKeyRef pub = SecCertificateCopyKey((SecCertificateRef)CFArrayGetValueAtIndex(certs, i));
                uint8_t kid[20];
                if (pub && p12_local_key_id(pub, kid)) ok = buf_bag_local_key_id(&bagContent, kid);
                if (pub) CFRelease(pub);
            }
            if (ok) ok = buf_seq_der(&bag, &bagContent);
            if (ok) ok = buf_put(&bags, bag.p, bag.len);
            free(certOctet.p); free(certType.p); free(certContent.p); free(certVal.p);
            free(bagVal2.p); free(bagContent.p); free(bag.p);
            CFRelease(der);
        }
        if (ok) {
            Buf safe = { 0 }, octetWrap = { 0 }, ciInner = { 0 }, ciContent = { 0 }, ci = { 0 };
            ok = buf_seq_der(&safe, &bags) && buf_octet_der(&octetWrap, safe.p, safe.len) &&
                 buf_tlv(&ciInner, 0xa0, &octetWrap) && buf_oid_der(&ciContent, oidData, sizeof oidData) &&
                 buf_put(&ciContent, ciInner.p, ciInner.len) && buf_seq_der(&ci, &ciContent);
            if (ok) ok = buf_put(&authSafe, ci.p, ci.len);
            free(safe.p); free(octetWrap.p); free(ciInner.p); free(ciContent.p); free(ci.p);
        }
        free(bags.p);
    }
    if (ok) {
        Buf authSeq = { 0 }, outerInner = { 0 }, outerCI = { 0 }, outerOctet = { 0 };
        uint8_t macSalt[16], mackey[32], mac[32];
        ok = buf_seq_der(&authSeq, &authSafe) &&
             SecRandomCopyBytes(NULL, 16, macSalt) == 0 &&
             pkcs12_kdf(HK_SHA256, 3, bmp, bmpLen, macSalt, 16, iter, mackey, 32);
        if (ok) {
            hk_hmac(HK_SHA256, mackey, 32, authSeq.p, authSeq.len, mac);
            Buf digAlg = { 0 }, digInfo = { 0 }, macDataContent = { 0 }, macData = { 0 };
            ok = buf_oid_der(&digAlg, oidSHA256, sizeof oidSHA256) && buf_null_der(&digAlg) &&
                 buf_seq_der(&digInfo, &digAlg) && buf_octet_der(&digInfo, mac, 32) &&
                 buf_seq_der(&macDataContent, &digInfo) && buf_octet_der(&macDataContent, macSalt, 16) &&
                 buf_int_der(&macDataContent, iter) && buf_seq_der(&macData, &macDataContent);
            free(digAlg.p); free(digInfo.p); free(macDataContent.p);
            if (ok) ok = buf_octet_der(&outerOctet, authSeq.p, authSeq.len) &&
                         buf_tlv(&outerInner, 0xa0, &outerOctet) &&
                         buf_oid_der(&outerCI, oidData, sizeof oidData) &&
                         buf_put(&outerCI, outerInner.p, outerInner.len);
            if (ok) {
                Buf outerSeq = { 0 };
                ok = buf_seq_der(&outerSeq, &outerCI) && buf_int_der(&pfxContent, 3) &&
                     buf_put(&pfxContent, outerSeq.p, outerSeq.len) &&
                     buf_put(&pfxContent, macData.p, macData.len) && buf_seq_der(&pfx, &pfxContent);
                free(outerSeq.p);
            }
            free(macData.p);
        }
        free(outerOctet.p); free(outerInner.p); free(outerCI.p);
        if (ok) out = CFDataCreate(kCFAllocatorDefault, pfx.p, (CFIndex)pfx.len);
        free(authSeq.p);
    }
    free(authSafe.p);
    free(pfxContent.p);
    free(pfx.p);
    free(bmp);
    free(raw);
    return out;
}

OSStatus SecItemExport(CFTypeRef secItemOrArray, SecExternalFormat outputFormat, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, CFDataRef *exportedData) {
    if (!exportedData || !secItemOrArray) return IE_ERR_PARAM;
    if (outputFormat == kSecFormatPKCS12) {
        CFMutableArrayRef certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef keys = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!certs || !keys) {
            if (certs) CFRelease(certs);
            if (keys) CFRelease(keys);
            return IE_ERR_ALLOCATE;
        }
        int badType = 0, notKc = 0, badKey = 0;
        unsigned reps = 0;
        CFIndex nItems = CFGetTypeID(secItemOrArray) == CFArrayGetTypeID() ? CFArrayGetCount((CFArrayRef)secItemOrArray) : 1;
        for (CFIndex i = 0; i < nItems && !badType; i++) {
            CFTypeRef thing = nItems == 1 && CFGetTypeID(secItemOrArray) != CFArrayGetTypeID()
                                  ? secItemOrArray
                                  : CFArrayGetValueAtIndex((CFArrayRef)secItemOrArray, i);
            CFTypeID tid = CFGetTypeID(thing);
            if (tid == SecIdentityGetTypeID()) {
                SecCertificateRef cert = NULL;
                SecKeyRef key = NULL;
                if (SecIdentityCopyCertificate((SecIdentityRef)thing, &cert) != 0 || !cert ||
                    SecIdentityCopyPrivateKey((SecIdentityRef)thing, &key) != 0 || !key) {
                    if (cert) CFRelease(cert);
                    if (key) CFRelease(key);
                    badType = 1;
                    break;
                }
                CFArrayAppendValue(certs, cert);
                CFArrayAppendValue(keys, key);
                reps += 2;
                if (!p12_kc_contains(thing) && !(p12_kc_contains(cert) && p12_kc_contains(key))) notKc = 1;
                CFRelease(cert);
                CFRelease(key);
            } else if (tid == SecCertificateGetTypeID()) {
                CFArrayAppendValue(certs, thing);
                reps++;
                if (!p12_kc_contains(thing)) notKc = 1;
            } else if (tid == SecKeyGetTypeID()) {
                CFDictionaryRef attrs = SecKeyCopyAttributes((SecKeyRef)thing);
                CFTypeRef cls = attrs ? CFDictionaryGetValue(attrs, kSecAttrKeyClass) : NULL;
                int isPriv = cls && CFEqual(cls, kSecAttrKeyClassPrivate);
                if (attrs) CFRelease(attrs);
                if (!isPriv) { badKey = 1; continue; }
                CFArrayAppendValue(keys, thing);
                reps++;
                if (!p12_kc_contains(thing)) notKc = 1;
            } else {
                badType = 1;
            }
        }
        OSStatus st = 0;
        if (badType) st = IE_ERR_INVALID_ITEM;
        else if (!keyParams || !keyParams->passphrase) st = IE_ERR_PASSPHRASE_REQUIRED;
        else if (CFGetTypeID(keyParams->passphrase) != CFStringGetTypeID() &&
                 CFGetTypeID(keyParams->passphrase) != CFDataGetTypeID()) st = IE_ERR_PARAM;
        else if (reps == 0) st = IE_ERR_NOT_FOUND;
        else if (badKey || notKc) st = IE_ERR_PARAM;
        CFDataRef blob = NULL;
        if (!st) blob = p12_export_build(keys, certs, keyParams->passphrase);
        CFRelease(certs);
        CFRelease(keys);
        if (st) return st;
        if (!blob) return IE_ERR_ALLOCATE;
        if (flags & kSecItemPemArmour) {
            CFDataRef pem = pem_encode("PKCS12", blob);
            CFRelease(blob);
            if (!pem) return IE_ERR_ALLOCATE;
            blob = pem;
        }
        *exportedData = blob;
        return 0;
    }
    if (CFGetTypeID(secItemOrArray) == CFArrayGetTypeID()) {
        if (outputFormat > kSecFormatSSHv2) return IE_ERR_PARAM;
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
        if (outputFormat == kSecFormatOpenSSL || outputFormat == kSecFormatWrappedOpenSSL || outputFormat == kSecFormatSSH)
            return IE_ERR_PARAM;
        CFDataRef der = SecCertificateCopyData((SecCertificateRef)secItemOrArray);
        if (!der) return IE_ERR_DECODE;
        if (outputFormat == kSecFormatPKCS7) {
            CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, (const void **)&secItemOrArray, 1, &kCFTypeArrayCallBacks);
            if (!arr) { CFRelease(der); return IE_ERR_ALLOCATE; }
            CFDataRef out = pkcs7_export(arr);
            CFRelease(arr);
            CFRelease(der);
            if (!out) return IE_ERR_DECODE;
            *exportedData = out;
            return 0;
        }
        if (outputFormat == kSecFormatPEMSequence || (flags & kSecItemPemArmour)) {
            CFDataRef pem = pem_encode("CERTIFICATE", der);
            CFRelease(der);
            if (!pem) return IE_ERR_ALLOCATE;
            *exportedData = pem;
            return 0;
        }
        if (outputFormat != kSecFormatX509Cert && outputFormat != kSecFormatUnknown) {
            CFRelease(der);
            return IE_ERR_UNSUPPORTED_FORMAT;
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

OSStatus SecKeychainItemExport(CFTypeRef keychainItemOrArray, SecExternalFormat outputFormat, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, CFDataRef *exportedData) {
    return SecItemExport(keychainItemOrArray, outputFormat, flags, keyParams, exportedData);
}

OSStatus SecKeychainItemImport(CFDataRef importedData, CFStringRef originalFileName, SecExternalFormat *inputFormat, SecExternalItemType *itemType, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, SecKeychainRef importKeychain, CFArrayRef *outItems) {
    return SecItemImport(importedData, originalFileName, inputFormat, itemType, flags, keyParams, importKeychain, outItems);
}
