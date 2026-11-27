/*
 * D3RSA.c - clean-room RSA *public* operations (sprint 10, item 3).
 *
 * Sources: SDK Private/CommonCrypto/CommonRSACryptor.h (prototypes, padding
 * and key-type constants); libcommonCrypto.tbd (export names); host probe
 * tools/tests/D3-rsa-probe.c (import formats, sizes, error codes); RFC 8017
 * (PKCS#1 v2.2: sections 5.2, 8.1.2, 8.2.2, 9.1.1, Appendix B).
 *
 * The bignum below is ravyn-original, fixed at 4096 bits, with schoolbook
 * multiplication and bit-wise modular reduction.  No corecrypto, OpenSSL or
 * leaked source is read, compiled or linked; digests come from X4CommonDigest.c.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int CCCryptorStatus;
typedef uint32_t CCRSAKeyType, CCAsymmetricPadding, CCDigestAlgorithm;
typedef struct _CCRSACryptor *CCRSACryptorRef;
enum { CC_SUCCESS = 0, CC_PARAM = -4300, CC_DECODE = -4304, CC_UNIMPL = -4305 };
enum { ccPublic = 0, ccBadKey = 99 };
enum { ccPKCS1 = 1001, ccPSS = 1005 };

extern unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA224(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA384(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA512(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_MD5(const void *, uint32_t, unsigned char *);

/* --------------------------- minimal bignum ------------------------------ */
#define BNW 128                 /* limbs of a modulus (<= 4096 bits) */
#define BN2W (2 * BNW)
typedef struct { uint32_t v[BN2W]; int used; } bn;

static void bn_from_be(bn *r, const unsigned char *p, size_t n) {
    memset(r, 0, sizeof *r);
    while (n && !*p) { p++; n--; }
    r->used = (int)((n + 3) / 4);
    for (size_t i = 0; i < n; i++)
        r->v[(n - 1 - i) / 4] |= (uint32_t)p[i] << (8 * ((n - 1 - i) % 4));
    while (r->used && !r->v[r->used - 1]) r->used--;
}
static void bn_to_be(const bn *a, unsigned char *out, size_t len) {
    memset(out, 0, len);
    for (int i = 0; i < a->used && (size_t)i * 4 < len; i++) {
        uint32_t w = a->v[i];
        for (int j = 0; j < 4 && (size_t)i * 4 + j < len; j++)
            out[len - 1 - ((size_t)i * 4 + j)] = (unsigned char)(w >> (8 * j));
    }
}
static int bn_cmp(const bn *a, const bn *b) {
    if (a->used != b->used) return a->used < b->used ? -1 : 1;
    for (int i = a->used - 1; i >= 0; i--)
        if (a->v[i] != b->v[i]) return a->v[i] < b->v[i] ? -1 : 1;
    return 0;
}
static void bn_sub(bn *a, const bn *b) {         /* a >= b */
    uint64_t borrow = 0;
    for (int i = 0; i < a->used; i++) {
        uint64_t sub = (i < b->used ? b->v[i] : 0) + borrow;
        uint64_t av = a->v[i];
        a->v[i] = (uint32_t)(av - sub);
        borrow = av < sub;
    }
    while (a->used && !a->v[a->used - 1]) a->used--;
}
static void bn_shl1(bn *a) {
    uint32_t carry = 0;
    for (int i = 0; i < a->used; i++) {
        uint32_t next = a->v[i] >> 31;
        a->v[i] = (a->v[i] << 1) | carry;
        carry = next;
    }
    if (carry && a->used < BN2W) a->v[a->used++] = carry;
}
static void bn_mul(const bn *a, const bn *b, bn *r) {
    memset(r, 0, sizeof *r);
    if (!a->used || !b->used) return;
    for (int i = 0; i < a->used; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < b->used && i + j < BN2W; j++) {
            uint64_t cur = (uint64_t)a->v[i] * b->v[j] + r->v[i + j] + carry;
            r->v[i + j] = (uint32_t)cur;
            carry = cur >> 32;
        }
        int k = i + b->used;
        while (carry && k < BN2W) {
            uint64_t cur = (uint64_t)r->v[k] + carry;
            r->v[k++] = (uint32_t)cur;
            carry = cur >> 32;
        }
    }
    r->used = a->used + b->used;
    if (r->used > BN2W) r->used = BN2W;
    while (r->used && !r->v[r->used - 1]) r->used--;
}
static void bn_mod(bn *r, const bn *a, const bn *n) {  /* r = a mod n */
    bn rem; memset(&rem, 0, sizeof rem);
    for (int i = a->used * 32 - 1; i >= 0; i--) {
        bn_shl1(&rem);
        if ((a->v[i / 32] >> (i % 32)) & 1) {
            if (!rem.used) rem.used = 1;
            rem.v[0] |= 1;
        }
        if (bn_cmp(&rem, n) >= 0) bn_sub(&rem, n);
    }
    *r = rem;
}
static int bn_bits(const bn *a) {
    if (!a->used) return 0;
    uint32_t top = a->v[a->used - 1];
    int b = 0;
    while (top) { b++; top >>= 1; }
    return (a->used - 1) * 32 + b;
}
static void bn_modpow(const bn *base, const bn *exp, const bn *n, bn *out) {
    bn one; memset(&one, 0, sizeof one); one.used = 1; one.v[0] = 1;
    *out = one;
    bn acc, tmp;
    int started = 0;
    for (int i = exp->used * 32 - 1; i >= 0; i--) {
        int bit = (exp->v[i / 32] >> (i % 32)) & 1;
        if (!bit && !started) continue;
        started = 1;
        bn_mul(out, out, &acc); bn_mod(out, &acc, n);
        if (bit) {
            bn_mul(out, base, &tmp); bn_mod(out, &tmp, n);
        }
    }
}

/* ------------------------------ DER TLV ---------------------------------- */
static int der_next(const unsigned char *p, size_t len, size_t *off,
                    unsigned char tag, const unsigned char **val, size_t *vlen) {
    size_t o = *off;
    if (o + 2 > len || p[o] != tag) return -1;
    size_t l = p[o + 1]; o += 2;
    if (l & 0x80) {
        int nb = l & 0x7f;
        if (nb < 1 || nb > 4 || o + (size_t)nb > len) return -1;
        l = 0;
        for (int i = 0; i < nb; i++) l = (l << 8) | p[o++];
    }
    if (o + l > len) return -1;
    *val = p + o; *vlen = l; *off = o + l;
    return 0;
}

struct _CCRSACryptor {
    bn n, e;
    int bits;
    size_t k;
    CCRSAKeyType type;
};

CCCryptorStatus CCRSACryptorImport(const void *keyPackage, size_t keyLength,
                                   CCRSACryptorRef *key) {
    if (!key || !keyPackage) return CC_PARAM;
    *key = NULL;
    const unsigned char *p = keyPackage;
    size_t off = 0, outer_len;
    const unsigned char *outer;
    if (der_next(p, keyLength, &off, 0x30, &outer, &outer_len)) return CC_DECODE;

    const unsigned char *nbytes = NULL, *ebytes = NULL;
    size_t nlen = 0, elen = 0;
    size_t q = 0;
    if (q < outer_len && outer[q] == 0x30) {   /* SubjectPublicKeyInfo */
        const unsigned char *alg, *bits;
        size_t alglen, bitslen;
        if (der_next(outer, outer_len, &q, 0x30, &alg, &alglen)) return CC_DECODE;
        if (der_next(outer, outer_len, &q, 0x03, &bits, &bitslen)) return CC_DECODE;
        if (bitslen < 2 || *bits != 0) return CC_DECODE;
        bits++; bitslen--;
        size_t r = 0, s = 0;
        const unsigned char *seq, *in, *ei;
        size_t seqlen, inlen, eilen;
        if (der_next(bits, bitslen, &r, 0x30, &seq, &seqlen)) return CC_DECODE;
        if (der_next(seq, seqlen, &s, 0x02, &in, &inlen)) return CC_DECODE;
        if (der_next(seq, seqlen, &s, 0x02, &ei, &eilen)) return CC_DECODE;
        nbytes = in; nlen = inlen; ebytes = ei; elen = eilen;
    } else {                                   /* PKCS#1 RSAPublicKey */
        if (der_next(outer, outer_len, &q, 0x02, &nbytes, &nlen)) return CC_DECODE;
        if (der_next(outer, outer_len, &q, 0x02, &ebytes, &elen)) return CC_DECODE;
    }
    struct _CCRSACryptor *r = calloc(1, sizeof *r);
    if (!r) return -4302;
    bn_from_be(&r->n, nbytes, nlen);
    bn_from_be(&r->e, ebytes, elen);
    if (!r->n.used || !r->e.used) { free(r); return CC_DECODE; }
    r->bits = bn_bits(&r->n);
    r->k = (size_t)((r->bits + 7) / 8);
    r->type = ccPublic;
    *key = r;
    return CC_SUCCESS;
}
int CCRSAGetKeySize(CCRSACryptorRef key) { return key ? key->bits : CC_PARAM; }
CCRSAKeyType CCRSAGetKeyType(CCRSACryptorRef key) {
    return key ? key->type : ccBadKey;
}
void CCRSACryptorRelease(CCRSACryptorRef key) { free(key); }

/* --------------------------- digest helpers ------------------------------ */
static size_t hash_size(uint32_t alg) {
    switch (alg) {
    case 3: return 16; case 8: return 20; case 9: return 28;
    case 10: return 32; case 11: return 48; case 12: return 64;
    default: return 0;
    }
}
static void hash_one(uint32_t alg, const void *data, size_t n, unsigned char *out) {
    uint32_t len = (uint32_t)n;
    switch (alg) {
    case 3: CC_MD5(data, len, out); break;
    case 8: CC_SHA1(data, len, out); break;
    case 9: CC_SHA224(data, len, out); break;
    case 10: CC_SHA256(data, len, out); break;
    case 11: CC_SHA384(data, len, out); break;
    case 12: CC_SHA512(data, len, out); break;
    }
}
/* RFC 8017 Appendix B: DER DigestInfo prefixes (tag+length+OID+NULL+OCTET). */
static const struct { uint32_t alg; const unsigned char *p; size_t n; } di[] = {
    {3,  (const unsigned char *)"\x30\x20\x30\x0c\x06\x08\x2a\x86\x48\x86\xf7\x0d\x02\x05\x05\x00\x04\x10", 18},
    {8,  (const unsigned char *)"\x30\x21\x30\x09\x06\x05\x2b\x0e\x03\x02\x1a\x05\x00\x04\x14", 15},
    {9,  (const unsigned char *)"\x30\x31\x30\x0d\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x04\x05\x00\x04\x1c", 19},
    {10, (const unsigned char *)"\x30\x31\x30\x0d\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x01\x05\x00\x04\x20", 19},
    {11, (const unsigned char *)"\x30\x41\x30\x0d\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x02\x05\x00\x04\x30", 19},
    {12, (const unsigned char *)"\x30\x51\x30\x0d\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x03\x05\x00\x04\x40", 19}
};
static const unsigned char *di_prefix(uint32_t alg, size_t *n) {
    for (size_t i = 0; i < sizeof di / sizeof di[0]; i++)
        if (di[i].alg == alg) { *n = di[i].n; return di[i].p; }
    return NULL;
}
static void mgf1(uint32_t alg, const unsigned char *seed, size_t slen,
                 unsigned char *out, size_t olen) {
    unsigned char in[64 + 4];
    if (slen + 4 > sizeof in) return;
    memcpy(in, seed, slen);
    size_t off = 0;
    for (uint32_t c = 0; off < olen; c++) {
        in[slen + 0] = (unsigned char)(c >> 24);
        in[slen + 1] = (unsigned char)(c >> 16);
        in[slen + 2] = (unsigned char)(c >> 8);
        in[slen + 3] = (unsigned char)c;
        unsigned char h[64];
        size_t hs = hash_size(alg);
        hash_one(alg, in, slen + 4, h);
        for (size_t j = 0; j < hs && off < olen; j++) out[off++] = h[j];
    }
}

/* ------------------------------- verify ---------------------------------- */
CCCryptorStatus CCRSACryptorVerify(CCRSACryptorRef key, CCAsymmetricPadding padding,
                                   const void *hash, size_t hashLen,
                                   CCDigestAlgorithm digestType, size_t saltLen,
                                   const void *signedData, size_t signedDataLen) {
    /* Host probe: wrong signature length or hash length is a decode error;
     * unsupported padding / digest is a parameter error. */
    if (!key || !hash || !signedData) return CC_PARAM;
    size_t hs = hash_size(digestType);
    if (!hs || padding != ccPKCS1 && padding != ccPSS) return CC_PARAM;
    if (signedDataLen != key->k || hashLen != hs) return CC_DECODE;
    bn s, m;
    bn_from_be(&s, signedData, signedDataLen);
    if (bn_cmp(&s, &key->n) >= 0) return CC_DECODE;
    bn_modpow(&s, &key->e, &key->n, &m);
    unsigned char em[512];
    bn_to_be(&m, em, key->k);

    if (padding == ccPKCS1) {
        size_t pn = 0;
        const unsigned char *prefix = di_prefix(digestType, &pn);
        if (!prefix) return CC_PARAM;
        size_t total = pn + hs;
        if (key->k < total + 11) return CC_DECODE;
        unsigned char expect[512];
        expect[0] = 0; expect[1] = 1;
        memset(expect + 2, 0xff, key->k - total - 3);
        expect[key->k - total - 1] = 0;
        memcpy(expect + key->k - total, prefix, pn);
        memcpy(expect + key->k - hs, hash, hs);
        return memcmp(em, expect, key->k) ? CC_DECODE : CC_SUCCESS;
    }
    if (padding == ccPSS) {
        /* RFC 8017 emBits = modBits - 1, emLen = ceil(emBits / 8). */
        size_t emBits = key->bits - 1;
        size_t emLen = (emBits + 7) / 8;
        if (emLen < hs + saltLen + 2) return CC_DECODE;
        if (em[emLen - 1] != 0xbc) return CC_DECODE;
        size_t dbLen = emLen - hs - 1;
        unsigned char db[512], h[64], mask[512];
        memcpy(h, em + dbLen, hs);
        mgf1(digestType, h, hs, mask, dbLen);
        for (size_t i = 0; i < dbLen; i++) db[i] = em[i] ^ mask[i];
        /* Host probe: Apple (like OpenSSL) does not reject a nonzero leading
         * unused bit; it clears it before checking the padding string. */
        unsigned char bits = (unsigned char)(8 * emLen - emBits);
        if (bits) db[0] = (unsigned char)(db[0] & (0xff >> bits));
        size_t ps = dbLen - saltLen - 1;
        for (size_t i = 0; i < ps; i++) if (db[i]) return CC_DECODE;
        if (db[ps] != 1) return CC_DECODE;
        unsigned char mprime[512], hprime[64];
        memset(mprime, 0, 8);
        memcpy(mprime + 8, hash, hs);
        memcpy(mprime + 8 + hs, db + ps + 1, saltLen);
        hash_one(digestType, mprime, 8 + hs + saltLen, hprime);
        return memcmp(hprime, h, hs) ? CC_DECODE : CC_SUCCESS;
    }
    return CC_UNIMPL;
}

/* ---------------------------- raw public op ------------------------------ */
CCCryptorStatus CCRSACryptorCrypt(CCRSACryptorRef key, const void *in,
                                  size_t inLen, void *out, size_t *outLen) {
    if (!key || !in || !out || !outLen) return CC_PARAM;
    /* Host probe: oversized input is kCCParamError, undersized input or
     * output buffer is kCCBufferTooSmall. */
    if (inLen > key->k) return CC_PARAM;
    if (inLen != key->k || *outLen < key->k) return -4302;
    bn x, y;
    bn_from_be(&x, in, inLen);
    /* Apple reduces the representative mod n rather than rejecting x >= n. */
    bn_modpow(&x, &key->e, &key->n, &y);
    bn_to_be(&y, out, key->k);
    *outLen = key->k;
    return CC_SUCCESS;
}
