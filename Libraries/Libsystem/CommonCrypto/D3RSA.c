/*
 * D3RSA.c - clean-room RSA for CommonCrypto (sprint 10 public side, sprint 11
 * D4 private side).  Ravyn-original: no corecrypto / OpenSSL / Apple source is
 * read, copied, compiled or linked.  Digests come from X4CommonDigest.c.
 *
 * Sources: SDK Private/CommonCrypto/CommonRSACryptor.h (prototypes, padding
 * and key-type constants); libcommonCrypto.tbd (export names); host probe
 * tools/tests/D3-rsa-probe.c and D4-rsa-probe.c (formats, status codes);
 * RFC 8017 (PKCS#1 v2.2: 5.2, 7.1, 7.2, 8.1, 8.2, 9.1, Appendix B).
 */
#include "D4BN.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int CCCryptorStatus;
typedef uint32_t CCRSAKeyType, CCAsymmetricPadding, CCDigestAlgorithm;
typedef struct _CCRSACryptor *CCRSACryptorRef;
enum { CC_SUCCESS = 0, CC_PARAM = -4300, CC_NOMEM = -4302,
       CC_DECODE = -4304, CC_UNIMPL = -4305 };
enum { ccPublic = 0, ccPrivate = 1, ccBadKey = 99 };
enum { ccPKCS1 = 1001, ccOAEP = 1002, ccPSS = 1005 };

extern unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA224(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA384(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA512(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_MD5(const void *, uint32_t, unsigned char *);
extern int CCRandomGenerateBytes(void *, size_t);

struct _CCRSACryptor {
    d4bn n, e, d, p, q;
    int bits;
    size_t k;
    CCRSAKeyType type;
    int has_priv;
};

/* ------------------------------ DER I/O ---------------------------------- */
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
static size_t der_len(unsigned char *p, size_t n) {
    if (n < 128) { p[0] = (unsigned char)n; return 1; }
    int nb = 1; size_t x = n;
    while (x >> (8 * nb)) nb++;
    p[0] = (unsigned char)(0x80 | nb);
    for (int i = nb - 1; i >= 0; i--) p[1 + i] = (unsigned char)(x >> (8 * (nb - 1 - i)));
    return (size_t)nb + 1;
}
static size_t der_tlv(unsigned char *out, unsigned char tag,
                      const unsigned char *v, size_t n) {
    size_t o = 0;
    out[o++] = tag;
    o += der_len(out + o, n);
    if (v && n) memcpy(out + o, v, n);
    return o + n;
}
/* DER INTEGER from a big-endian magnitude; caller frees the value. */
static unsigned char *der_int(const d4bn *a, size_t *n) {
    int bytes = d4bn_bytelen(a);
    if (bytes < 1) bytes = 1;
    /* prepend 0x00 when the top bit would make it negative */
    unsigned char *mag = malloc((size_t)bytes + 2);
    if (!mag) return NULL;
    d4bn_to_be(a, mag + 1, (size_t)bytes);
    int need0 = (mag[1] & 0x80) != 0;
    size_t outn = (size_t)bytes + (need0 ? 2 : 1);
    unsigned char *out = malloc(outn + 8);
    if (!out) { free(mag); return NULL; }
    if (need0) mag[0] = 0;
    size_t o = der_tlv(out, 0x02, need0 ? mag : mag + 1,
                       (size_t)bytes + (need0 ? 1 : 0));
    *n = o; free(mag);
    return out;
}
static void d4_from_der_int(d4bn *a, const unsigned char *p, size_t n) {
    while (n > 1 && !*p) { p++; n--; }
    d4bn_from_be(a, p, n);
}

static struct _CCRSACryptor *rsa_new(void) {
    struct _CCRSACryptor *r = calloc(1, sizeof *r);
    return r;
}

CCCryptorStatus CCRSACryptorImport(const void *keyPackage, size_t keyLength,
                                    CCRSACryptorRef *key) {
    if (!key || !keyPackage) return CC_PARAM;
    *key = NULL;
    const unsigned char *p = keyPackage;
    size_t off = 0, outer_len;
    const unsigned char *outer;
    if (der_next(p, keyLength, &off, 0x30, &outer, &outer_len)) return CC_DECODE;

    const unsigned char *nbytes = NULL, *ebytes = NULL, *dbytes = NULL;
    size_t nlen = 0, elen = 0, dlen = 0;
    size_t q = 0;
    int priv = 0;
    if (q < outer_len && outer[q] == 0x30) {          /* SubjectPublicKeyInfo */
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
    } else {
        /* PKCS#1: SEQUENCE{INTEGER n, INTEGER e} (public) or
         * SEQUENCE{INTEGER 0, INTEGER n, INTEGER e, INTEGER d, ...} (private). */
        const unsigned char *first;
        size_t firstlen;
        if (der_next(outer, outer_len, &q, 0x02, &first, &firstlen)) return CC_DECODE;
        if (firstlen == 1 && first[0] == 0) {
            priv = 1;
            if (der_next(outer, outer_len, &q, 0x02, &nbytes, &nlen) ||
                der_next(outer, outer_len, &q, 0x02, &ebytes, &elen) ||
                der_next(outer, outer_len, &q, 0x02, &dbytes, &dlen)) return CC_DECODE;
        } else {
            nbytes = first; nlen = firstlen;
            if (der_next(outer, outer_len, &q, 0x02, &ebytes, &elen)) return CC_DECODE;
        }
    }
    struct _CCRSACryptor *r = rsa_new();
    if (!r) return CC_NOMEM;
    d4_from_der_int(&r->n, nbytes, nlen);
    d4_from_der_int(&r->e, ebytes, elen);
    if (!r->n.used || !r->e.used) { free(r); return CC_DECODE; }
    if (priv) {
        d4_from_der_int(&r->d, dbytes, dlen);
        if (!r->d.used) { free(r); return CC_DECODE; }
        /* p and q are the 5th/6th INTEGERs in the private-key sequence. */
        size_t s = 0;
        const unsigned char *v, *pp, *qq;
        size_t vl, pl, ql;
        der_next(outer, outer_len, &s, 0x02, &v, &vl);       /* version */
        der_next(outer, outer_len, &s, 0x02, &v, &vl);       /* n */
        der_next(outer, outer_len, &s, 0x02, &v, &vl);       /* e */
        der_next(outer, outer_len, &s, 0x02, &v, &vl);       /* d */
        if (!der_next(outer, outer_len, &s, 0x02, &pp, &pl) &&
            !der_next(outer, outer_len, &s, 0x02, &qq, &ql)) {
            d4_from_der_int(&r->p, pp, pl);
            d4_from_der_int(&r->q, qq, ql);
            r->has_priv = 1;
        }
    }
    r->bits = d4bn_bitlen(&r->n);
    r->k = (size_t)((r->bits + 7) / 8);
    r->type = priv ? ccPrivate : ccPublic;
    *key = r;
    return CC_SUCCESS;
}
int CCRSAGetKeySize(CCRSACryptorRef key) { return key ? key->bits : CC_PARAM; }
CCRSAKeyType CCRSAGetKeyType(CCRSACryptorRef key) {
    return key ? key->type : ccBadKey;
}
void CCRSACryptorRelease(CCRSACryptorRef key) { free(key); }

static void compute_priv(struct _CCRSACryptor *r) {
    if (!r->has_priv || r->d.used) return;
    d4bn p1, q1, phi;
    d4bn_sub_u32(&p1, &r->p, 1);
    d4bn_sub_u32(&q1, &r->q, 1);
    d4bn g;
    d4bn_gcd(&g, &p1, &q1);
    d4bn t;
    d4bn_mul(&t, &p1, &q1);
    d4bn_divmod(&t, &g, &phi, NULL);   /* lcm = (p-1)*(q-1) / gcd */
    if (d4bn_inverse_mod(&r->d, &r->e, &phi)) d4bn_zero(&r->d);
}

CCCryptorStatus CCRSAGetKeyComponents(CCRSACryptorRef rsaKey,
        uint8_t *modulus, size_t *modulusLength, uint8_t *exponent, size_t *exponentLength,
        uint8_t *p, size_t *pLength, uint8_t *q, size_t *qLength) {
    if (!rsaKey) return CC_PARAM;
    compute_priv(rsaKey);
    const d4bn *vals[4] = { &rsaKey->n, &rsaKey->has_priv ? &rsaKey->d : &rsaKey->e,
                            &rsaKey->p, &rsaKey->q };
    uint8_t *outs[4] = { modulus, exponent, p, q };
    size_t *lens[4] = { modulusLength, exponentLength, pLength, qLength };
    for (int i = 0; i < 4; i++) {
        if (!outs[i] || !lens[i]) continue;
        if (i >= 2 && !rsaKey->has_priv) { *lens[i] = 0; continue; }
        size_t need = d4bn_bytelen(vals[i]);
        if (*lens[i] < need) { *lens[i] = need; return CC_NOMEM; }
        d4bn_to_be(vals[i], outs[i], need);
        *lens[i] = need;
    }
    return CC_SUCCESS;
}

/* SDK Private/CommonCrypto/CommonRSACryptorSPI.h CRT SPIs (dp = d mod
 * (p-1), dq = d mod (q-1), qinv = q^-1 mod p; RFC 8017 appendix B).
 * Host probe (tools/tests/C71-probe.c): sizes are the p/q byte lengths,
 * components are minimal big-endian at the buffer start, a too-small
 * buffer or a public key returns kCCParamError (-4300), and size outputs
 * are untouched on failure.  The host crashes on NULL arguments; the
 * guest returns kCCParamError. */
static int crt_components(struct _CCRSACryptor *r, d4bn *dp, d4bn *dq, d4bn *qinv) {
    compute_priv(r);
    if (!r->d.used || !r->p.used || !r->q.used) return 0;
    d4bn pm1, qm1, qmod;
    d4bn_sub_u32(&pm1, &r->p, 1);
    d4bn_sub_u32(&qm1, &r->q, 1);
    d4bn_mod(dp, &r->d, &pm1);
    d4bn_mod(dq, &r->d, &qm1);
    d4bn_mod(&qmod, &r->q, &r->p);
    if (d4bn_inverse_mod(qinv, &qmod, &r->p)) return 0;
    return 1;
}
CCCryptorStatus CCRSAGetCRTComponentsSizes(CCRSACryptorRef rsaKey,
        size_t *dpSize, size_t *dqSize, size_t *qinvSize) {
    if (!rsaKey || !rsaKey->has_priv || !dpSize || !dqSize || !qinvSize)
        return CC_PARAM;
    *dpSize = (size_t)d4bn_bytelen(&rsaKey->p);
    *dqSize = (size_t)d4bn_bytelen(&rsaKey->q);
    *qinvSize = (size_t)d4bn_bytelen(&rsaKey->p);
    return CC_SUCCESS;
}
CCCryptorStatus CCRSAGetCRTComponents(CCRSACryptorRef rsaKey,
        void *dp, size_t dpSize, void *dq, size_t dqSize, void *qinv, size_t qinvSize) {
    if (!rsaKey || !rsaKey->has_priv || !dp || !dq || !qinv) return CC_PARAM;
    d4bn c_dp, c_dq, c_qi;
    if (!crt_components(rsaKey, &c_dp, &c_dq, &c_qi)) return CC_PARAM;
    const d4bn *vals[3] = { &c_dp, &c_dq, &c_qi };
    void *outs[3] = { dp, dq, qinv };
    size_t cap[3] = { dpSize, dqSize, qinvSize };
    for (int i = 0; i < 3; i++) {
        size_t need = (size_t)d4bn_bytelen(vals[i]);
        if (cap[i] < need) return CC_PARAM;
        d4bn_to_be(vals[i], outs[i], need);
    }
    return CC_SUCCESS;
}

CCCryptorStatus CCRSACryptorCreateFromData(CCRSAKeyType keyType,
        const uint8_t *modulus, size_t modulusLength,
        const uint8_t *publicExponent, size_t publicExponentLength,
        const uint8_t *pp, size_t pLength, const uint8_t *qq, size_t qLength,
        CCRSACryptorRef *ref) {
    if (!ref || !publicExponent) return CC_PARAM;
    *ref = NULL;
    struct _CCRSACryptor *r = rsa_new();
    if (!r) return CC_NOMEM;
    d4bn_from_be(&r->e, publicExponent, publicExponentLength);
    if (keyType == ccPublic) {
        if (!modulus) { free(r); return CC_PARAM; }
        d4bn_from_be(&r->n, modulus, modulusLength);
        r->type = ccPublic;
    } else if (keyType == ccPrivate) {
        if (!pp || !qq) { free(r); return CC_PARAM; }
        d4bn_from_be(&r->p, pp, pLength);
        d4bn_from_be(&r->q, qq, qLength);
        d4bn_mul(&r->n, &r->p, &r->q);
        r->has_priv = 1;
        r->type = ccPrivate;
        compute_priv(r);
        if (!r->d.used) { free(r); return CC_PARAM; }
    } else { free(r); return CC_PARAM; }
    r->bits = d4bn_bitlen(&r->n);
    r->k = (size_t)((r->bits + 7) / 8);
    *ref = r;
    return CC_SUCCESS;
}

CCCryptorStatus CCRSACryptorGeneratePair(size_t keysize, uint32_t e,
        CCRSACryptorRef *publicKey, CCRSACryptorRef *privateKey) {
    if (!publicKey || !privateKey || keysize < 1024 || keysize > 4096 ||
        keysize % 32 || !(e & 1) || e < 65537) return CC_PARAM;
    *publicKey = *privateKey = NULL;
    uint32_t es[1] = { e };
    unsigned char ebuf[4] = { (unsigned char)(e >> 24), (unsigned char)(e >> 16),
                              (unsigned char)(e >> 8), (unsigned char)e };
    d4bn be; d4bn_from_be(&be, ebuf, 4);
    d4bn p, q, one, pm1, qm1, g;
    d4bn_set_u32(&one, 1);
    for (int tries = 0; tries < 2000; tries++) {
        d4bn_rand(&p, (int)(keysize / 2), 1, 1);
        p.v[(keysize / 2 - 1) / 32] |= 3u << (((keysize / 2 - 1) % 32) - 1);
        if (!d4bn_is_prime(&p, 12)) continue;
        d4bn_sub(&pm1, &p, &one);
        d4bn_gcd(&g, &be, &pm1);
        if (d4bn_cmp_u32(&g, 1)) continue;
        do {
            d4bn_rand(&q, (int)(keysize / 2), 1, 1);
            q.v[(keysize / 2 - 1) / 32] |= 3u << (((keysize / 2 - 1) % 32) - 1);
        } while (d4bn_cmp(&q, &p) == 0 || !d4bn_is_prime(&q, 12));
        d4bn_sub(&qm1, &q, &one);
        d4bn_gcd(&g, &be, &qm1);
        if (d4bn_cmp_u32(&g, 1)) continue;
        break;
    }
    struct _CCRSACryptor *pub = rsa_new(), *priv = rsa_new();
    if (!pub || !priv) { free(pub); free(priv); return CC_NOMEM; }
    d4bn_from_be(&pub->e, ebuf, 4);
    d4bn_copy(&priv->e, &pub->e);
    d4bn_copy(&priv->p, &p); d4bn_copy(&priv->q, &q);
    d4bn_mul(&pub->n, &p, &q); d4bn_copy(&priv->n, &pub->n);
    priv->has_priv = 1; priv->type = ccPrivate; pub->type = ccPublic;
    compute_priv(priv);
    if (!priv->d.used) { free(pub); free(priv); return CC_PARAM; }
    d4bn_copy(&pub->d, &priv->d);
    pub->bits = priv->bits = d4bn_bitlen(&pub->n);
    pub->k = priv->k = (size_t)((pub->bits + 7) / 8);
    *publicKey = pub; *privateKey = priv;
    (void)es;
    return CC_SUCCESS;
}

/* ---------------------------- digest helpers ----------------------------- */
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
/* RFC 8017 Appendix B: DER DigestInfo prefixes. */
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
    unsigned char in[D4BN_BITS / 8 + 4];   /* OAEP feeds a whole maskedDB */
    if (slen + 4 > sizeof in) return;
    memcpy(in, seed, slen);
    size_t off = 0;
    for (uint32_t c = 0; off < olen; c++) {
        in[slen] = (unsigned char)(c >> 24); in[slen + 1] = (unsigned char)(c >> 16);
        in[slen + 2] = (unsigned char)(c >> 8); in[slen + 3] = (unsigned char)c;
        unsigned char h[64];
        size_t hs = hash_size(alg);
        hash_one(alg, in, slen + 4, h);
        for (size_t j = 0; j < hs && off < olen; j++) out[off++] = h[j];
    }
}
static void raw_op(struct _CCRSACryptor *r, const d4bn *x, d4bn *y) {
    compute_priv(r);
    d4bn_modexp(y, x, r->has_priv ? &r->d : &r->e, &r->n);
}

/* -------------------------------- verify --------------------------------- */
CCCryptorStatus CCRSACryptorVerify(CCRSACryptorRef key, CCAsymmetricPadding padding,
                                    const void *hash, size_t hashLen,
                                    CCDigestAlgorithm digestType, size_t saltLen,
                                    const void *signedData, size_t signedDataLen) {
    if (!key || !hash || !signedData) return CC_PARAM;
    size_t hs = hash_size(digestType);
    if (!hs || (padding != ccPKCS1 && padding != ccPSS)) return CC_PARAM;
    if (signedDataLen != key->k || hashLen != hs) return CC_DECODE;
    d4bn s, m;
    d4bn_from_be(&s, signedData, signedDataLen);
    if (d4bn_cmp(&s, &key->n) >= 0) return CC_DECODE;
    raw_op(key, &s, &m);
    unsigned char em[D4BN_BITS / 8];
    d4bn_to_be(&m, em, key->k);

    if (padding == ccPKCS1) {
        size_t pn = 0;
        const unsigned char *prefix = di_prefix(digestType, &pn);
        if (!prefix) return CC_PARAM;
        size_t total = pn + hs;
        if (key->k < total + 11) return CC_DECODE;
        unsigned char expect[D4BN_BITS / 8];
        expect[0] = 0; expect[1] = 1;
        memset(expect + 2, 0xff, key->k - total - 3);
        expect[key->k - total - 1] = 0;
        memcpy(expect + key->k - total, prefix, pn);
        memcpy(expect + key->k - hs, hash, hs);
        return memcmp(em, expect, key->k) ? CC_DECODE : CC_SUCCESS;
    }
    size_t emBits = key->bits - 1, emLen = (emBits + 7) / 8;
    if (emLen < hs + saltLen + 2) return CC_DECODE;
    if (em[emLen - 1] != 0xbc) return CC_DECODE;
    size_t dbLen = emLen - hs - 1;
    unsigned char db[D4BN_BITS / 8], h[64], mask[D4BN_BITS / 8];
    memcpy(h, em + dbLen, hs);
    mgf1(digestType, h, hs, mask, dbLen);
    for (size_t i = 0; i < dbLen; i++) db[i] = em[i] ^ mask[i];
    unsigned char bits = (unsigned char)(8 * emLen - emBits);
    if (bits) db[0] = (unsigned char)(db[0] & (0xff >> bits));
    size_t ps = dbLen - saltLen - 1;
    for (size_t i = 0; i < ps; i++) if (db[i]) return CC_DECODE;
    if (db[ps] != 1) return CC_DECODE;
    unsigned char mprime[D4BN_BITS / 8 + 16], hprime[64];
    memset(mprime, 0, 8);
    memcpy(mprime + 8, hash, hs);
    memcpy(mprime + 8 + hs, db + ps + 1, saltLen);
    hash_one(digestType, mprime, 8 + hs + saltLen, hprime);
    return memcmp(hprime, h, hs) ? CC_DECODE : CC_SUCCESS;
}

/* --------------------------------- sign ---------------------------------- */
CCCryptorStatus CCRSACryptorSign(CCRSACryptorRef key, CCAsymmetricPadding padding,
                                  const void *hashToSign, size_t hashSignLen,
                                  CCDigestAlgorithm digestType, size_t saltLen,
                                  void *signedData, size_t *signedDataLen) {
    if (!key || !key->has_priv || !hashToSign || !signedData || !signedDataLen)
        return CC_PARAM;
    size_t hs = hash_size(digestType);
    if (!hs || hashSignLen != hs || (padding != ccPKCS1 && padding != ccPSS))
        return CC_PARAM;
    if (*signedDataLen < key->k) return CC_NOMEM;
    unsigned char em[D4BN_BITS / 8];
    memset(em, 0, sizeof em);
    if (padding == ccPKCS1) {
        size_t pn = 0;
        const unsigned char *prefix = di_prefix(digestType, &pn);
        if (!prefix || key->k < pn + hs + 11) return CC_PARAM;
        em[0] = 0; em[1] = 1;
        memset(em + 2, 0xff, key->k - pn - hs - 3);
        em[key->k - pn - hs - 1] = 0;
        memcpy(em + key->k - pn - hs, prefix, pn);
        memcpy(em + key->k - hs, hashToSign, hs);
    } else {
        size_t emBits = key->bits - 1, emLen = (emBits + 7) / 8;
        if (emLen < hs + saltLen + 2) return CC_PARAM;
        unsigned char salt[D4BN_BITS / 8], mprime[D4BN_BITS / 8 + 16], h[64];
        if (saltLen && CCRandomGenerateBytes(salt, saltLen)) return CC_PARAM;
        memset(mprime, 0, 8);
        memcpy(mprime + 8, hashToSign, hs);
        if (saltLen) memcpy(mprime + 8 + hs, salt, saltLen);
        hash_one(digestType, mprime, 8 + hs + saltLen, h);
        size_t dbLen = emLen - hs - 1;
        unsigned char db[D4BN_BITS / 8], mask[D4BN_BITS / 8];
        memset(db, 0, dbLen - saltLen - 2);
        db[dbLen - saltLen - 2] = 1;
        if (saltLen) memcpy(db + dbLen - saltLen, salt, saltLen);
        mgf1(digestType, h, hs, mask, dbLen);
        for (size_t i = 0; i < dbLen; i++) em[i] = db[i] ^ mask[i];
        unsigned char bits = (unsigned char)(8 * emLen - emBits);
        if (bits) em[0] &= (unsigned char)(0xff >> bits);
        memcpy(em + dbLen, h, hs);
        em[emLen - 1] = 0xbc;
    }
    d4bn m, s;
    d4bn_from_be(&m, em, key->k);
    raw_op(key, &m, &s);
    d4bn_to_be(&s, signedData, key->k);
    *signedDataLen = key->k;
    return CC_SUCCESS;
}

/* --------------------------- encrypt/decrypt ----------------------------- */
CCCryptorStatus CCRSACryptorEncrypt(CCRSACryptorRef key, CCAsymmetricPadding padding,
        const void *plainText, size_t plainTextLen, void *cipherText,
        size_t *cipherTextLen, const void *tagData, size_t tagDataLen,
        CCDigestAlgorithm digestType) {
    if (!key || !plainText || !cipherText || !cipherTextLen) return CC_PARAM;
    size_t hs = hash_size(digestType);
    if (!hs || (padding != ccPKCS1 && padding != ccOAEP)) return CC_PARAM;
    size_t max = key->k - (padding == ccPKCS1 ? 11 : 2 * hs + 2);
    if (plainTextLen > max) return CC_DECODE;   /* host probe: -4304 */
    if (*cipherTextLen < key->k) return CC_NOMEM;
    unsigned char em[D4BN_BITS / 8];
    memset(em, 0, sizeof em);
    if (padding == ccPKCS1) {
        em[1] = 2;
        size_t ps = key->k - plainTextLen - 3;
        unsigned char *p = em + 2;
        while (ps--) {
            unsigned char b;
            do { if (CCRandomGenerateBytes(&b, 1)) return CC_PARAM; } while (!b);
            *p++ = b;
        }
        *p++ = 0;
        memcpy(p, plainText, plainTextLen);
    } else {
        unsigned char lh[64], db[D4BN_BITS / 8], seed[64];
        hash_one(digestType, tagData ? tagData : "", (uint32_t)tagDataLen, lh);
        size_t dbLen = key->k - hs - 1;
        memcpy(db, lh, hs);
        memset(db + hs, 0, dbLen - hs - plainTextLen - 2);
        db[dbLen - plainTextLen - 2] = 1;
        memcpy(db + dbLen - plainTextLen, plainText, plainTextLen);
        if (CCRandomGenerateBytes(seed, hs)) return CC_PARAM;
        unsigned char mask[D4BN_BITS / 8], sm[64];
        mgf1(digestType, seed, hs, mask, dbLen);
        for (size_t i = 0; i < dbLen; i++) em[1 + hs + i] = db[i] ^ mask[i];
        mgf1(digestType, em + 1 + hs, dbLen, sm, hs);
        for (size_t i = 0; i < hs; i++) em[1 + i] = seed[i] ^ sm[i];
    }
    d4bn m, c;
    d4bn_from_be(&m, em, key->k);
    raw_op(key, &m, &c);
    d4bn_to_be(&c, cipherText, key->k);
    *cipherTextLen = key->k;
    return CC_SUCCESS;
}

CCCryptorStatus CCRSACryptorDecrypt(CCRSACryptorRef key, CCAsymmetricPadding padding,
        const void *cipherText, size_t cipherTextLen, void *plainText,
        size_t *plainTextLen, const void *tagData, size_t tagDataLen,
        CCDigestAlgorithm digestType) {
    if (!key || !key->has_priv || !cipherText || !plainText || !plainTextLen)
        return CC_PARAM;
    size_t hs = hash_size(digestType);
    if (!hs || (padding != ccPKCS1 && padding != ccOAEP) || cipherTextLen != key->k)
        return CC_PARAM;
    d4bn c, m;
    d4bn_from_be(&c, cipherText, cipherTextLen);
    if (d4bn_cmp(&c, &key->n) >= 0) return CC_DECODE;
    raw_op(key, &c, &m);
    unsigned char em[D4BN_BITS / 8];
    d4bn_to_be(&m, em, key->k);
    const unsigned char *msg;
    size_t n;
    if (padding == ccPKCS1) {
        if (em[0] || em[1] != 2) return CC_DECODE;
        size_t i = 2;
        while (i < key->k && em[i]) i++;
        if (i >= key->k || i < 10) return CC_DECODE;
        msg = em + i + 1; n = key->k - i - 1;
    } else {
        unsigned char lh[64];
        hash_one(digestType, tagData ? tagData : "", (uint32_t)tagDataLen, lh);
        size_t dbLen = key->k - hs - 1;
        unsigned char sm[64], seed[64], mask[D4BN_BITS / 8], db[D4BN_BITS / 8];
        mgf1(digestType, em + 1 + hs, dbLen, sm, hs);
        for (size_t i = 0; i < hs; i++) seed[i] = em[1 + i] ^ sm[i];
        mgf1(digestType, seed, hs, mask, dbLen);
        for (size_t i = 0; i < dbLen; i++) db[i] = em[1 + hs + i] ^ mask[i];
        if (memcmp(db, lh, hs)) return CC_DECODE;
        size_t i = hs;
        while (i < dbLen && !db[i]) i++;
        if (i >= dbLen || db[i] != 1) return CC_DECODE;
        msg = db + i + 1; n = dbLen - i - 1;  /* OAEP lives in the unmasked DB */
    }
    if (*plainTextLen < n) { *plainTextLen = n; return CC_NOMEM; }
    memcpy(plainText, msg, n);
    *plainTextLen = n;
    return CC_SUCCESS;
}

/* ---------------------------- raw public op ------------------------------ */
CCCryptorStatus CCRSACryptorCrypt(CCRSACryptorRef key, const void *in,
                                   size_t inLen, void *out, size_t *outLen) {
    if (!key || !in || !out || !outLen) return CC_PARAM;
    if (inLen > key->k) return CC_PARAM;
    if (inLen != key->k || *outLen < key->k) return CC_NOMEM;
    d4bn x, y;
    d4bn_from_be(&x, in, inLen);
    raw_op(key, &x, &y);
    d4bn_to_be(&y, out, key->k);
    *outLen = key->k;
    return CC_SUCCESS;
}

CCRSACryptorRef CCRSACryptorCreatePublicKeyFromPrivateKey(CCRSACryptorRef privkey) {
    if (!privkey || !privkey->has_priv) return NULL;
    struct _CCRSACryptor *r = rsa_new();
    if (!r) return NULL;
    d4bn_copy(&r->n, &privkey->n); d4bn_copy(&r->e, &privkey->e);
    r->bits = privkey->bits; r->k = privkey->k; r->type = ccPublic;
    return r;
}
CCRSACryptorRef CCRSACryptorGetPublicKeyFromPrivateKey(CCRSACryptorRef privkey) {
    return CCRSACryptorCreatePublicKeyFromPrivateKey(privkey);
}

/* -------------------------------- export -------------------------------- */
CCCryptorStatus CCRSACryptorExport(CCRSACryptorRef key, void *out, size_t *outLen) {
    if (!key || !out || !outLen) return CC_PARAM;
    compute_priv(key);
    unsigned char *seq = malloc(D4BN_BITS / 2);
    if (!seq) return CC_NOMEM;
    size_t sn = 0;
    unsigned char *v;
    size_t vn;
    if (key->has_priv) {
        d4bn p1, q1, dp, dq, qi, z;
        d4bn_set_u32(&z, 0);
        v = der_int(&z, &vn); if (!v) goto fail;
        memcpy(seq + sn, v, vn); sn += vn; free(v);
        const d4bn *items[8] = { &key->n, &key->e, &key->d, &key->p, &key->q };
        for (int i = 0; i < 5; i++) {
            v = der_int(items[i], &vn); if (!v) goto fail;
            memcpy(seq + sn, v, vn); sn += vn; free(v);
        }
        d4bn_sub_u32(&p1, &key->p, 1); d4bn_sub_u32(&q1, &key->q, 1);
        d4bn_mod(&dp, &key->d, &p1);
        d4bn_mod(&dq, &key->d, &q1);
        if (d4bn_inverse_mod(&qi, &key->q, &key->p)) d4bn_zero(&qi);
        const d4bn *crt[3] = { &dp, &dq, &qi };
        for (int i = 0; i < 3; i++) {
            v = der_int(crt[i], &vn); if (!v) goto fail;
            memcpy(seq + sn, v, vn); sn += vn; free(v);
        }
    } else {
        const d4bn *items[2] = { &key->n, &key->e };
        for (int i = 0; i < 2; i++) {
            v = der_int(items[i], &vn); if (!v) goto fail;
            memcpy(seq + sn, v, vn); sn += vn; free(v);
        }
    }
    unsigned char lbuf[8];
    size_t hl = der_len(lbuf, sn);
    size_t total = 1 + hl + sn;
    if (*outLen < total) { free(seq); *outLen = total; return CC_NOMEM; }
    unsigned char *o = out;
    *o++ = 0x30;
    memcpy(o, lbuf, hl); o += hl;
    memcpy(o, seq, sn);
    *outLen = total;
    free(seq);
    return CC_SUCCESS;
fail:
    free(seq); return CC_NOMEM;
}

