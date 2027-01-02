/*
 * D3KDF.c - clean-room CCKDFParameters / CCDeriveKey (sprint 10, item 2).
 *
 * Sources:
 *   SDK Private/CommonCrypto/CommonKeyDerivationSPI.h (signatures, algorithm
 *     and CCKDFAlgorithm constants, error codes);
 *   SDK usr/lib/system/libcommonCrypto.tbd (export names only);
 *   host probe tools/tests/D3-extra-probe.c (outputs + error codes);
 *   NIST SP 800-108 (counter KDF), RFC 5869 (HKDF), SEC 1 v2 section 3.6.1
 *     (ANSI X9.63 KDF), RFC 8018 (PBKDF2).
 *
 * No corecrypto source was read, compiled or linked.  The MAC primitives are
 * the EdenOS-original CCHmac in C10CommonCrypto.c; one-shot digests are from
 * X4CommonDigest.c.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int32_t CCStatus;
typedef uint32_t CCDigestAlgorithm;
typedef uint32_t CC_LONG;
typedef struct CCKDFParameters *CCKDFParametersRef;

enum { D3_PARAM = -4300, D3_MEMORY = -4302, D3_UNIMP = -4305 };
enum { kPBKDF2 = 0, kCTR = 1, kCTRFIXED = 2, kHKDF = 6, kX963 = 7 };

extern void CCHmac(uint32_t alg, const void *, size_t, const void *, size_t, void *);
extern unsigned char *CC_MD5(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA1(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA224(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA256(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA384(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA512(const void *, CC_LONG, unsigned char *);

struct CCKDFParameters {
    uint32_t alg;
    unsigned rounds;
    unsigned char *a, *b;
    size_t alen, blen;
};

static CCStatus d3_kdf_make(uint32_t alg, unsigned rounds,
                            const void *a, size_t alen,
                            const void *b, size_t blen,
                            CCKDFParametersRef *out) {
    if (!out || (alen && !a) || (blen && !b)) return D3_PARAM;
    struct CCKDFParameters *p = calloc(1, sizeof *p);
    if (!p) return D3_MEMORY;
    p->alg = alg; p->rounds = rounds;
    if (alen) {
        p->a = malloc(alen);
        if (!p->a) { free(p); return D3_MEMORY; }
        memcpy(p->a, a, alen); p->alen = alen;
    }
    if (blen) {
        p->b = malloc(blen);
        if (!p->b) { free(p->a); free(p); return D3_MEMORY; }
        memcpy(p->b, b, blen); p->blen = blen;
    }
    *out = p;
    return 0;
}

CCStatus CCKDFParametersCreatePbkdf2(CCKDFParametersRef *params,
                                     unsigned rounds, const void *salt, size_t saltLen) {
    if (rounds == 0) return D3_PARAM;
    return d3_kdf_make(kPBKDF2, rounds, salt, saltLen, NULL, 0, params);
}
CCStatus CCKDFParametersCreateCtrHmac(CCKDFParametersRef *params,
                                      const void *label, size_t labelLen,
                                      const void *context, size_t contextLen) {
    return d3_kdf_make(kCTR, 0, label, labelLen, context, contextLen, params);
}
CCStatus CCKDFParametersCreateCtrHmacFixed(CCKDFParametersRef *params,
                                           const void *context, size_t contextLen) {
    return d3_kdf_make(kCTRFIXED, 0, context, contextLen, NULL, 0, params);
}
CCStatus CCKDFParametersCreateHkdf(CCKDFParametersRef *params,
                                   const void *salt, size_t saltLen,
                                   const void *context, size_t contextLen) {
    return d3_kdf_make(kHKDF, 0, salt, saltLen, context, contextLen, params);
}
CCStatus CCKDFParametersCreateAnsiX963(CCKDFParametersRef *params,
                                       const void *sharedinfo, size_t sharedinfoLen) {
    return d3_kdf_make(kX963, 0, sharedinfo, sharedinfoLen, NULL, 0, params);
}
void CCKDFParametersDestroy(CCKDFParametersRef params) {
    if (!params) return;
    free(params->a); free(params->b); free(params);
}

/* kCCHmacAlg* values from SDK CommonHMAC.h. */
static int d3_mac(uint32_t dig) {
    switch (dig) {
    case 3: return 1; case 8: return 0; case 9: return 5;
    case 10: return 2; case 11: return 3; case 12: return 4;
    default: return -1;
    }
}
static size_t d3_outsize(uint32_t dig) {
    switch (dig) {
    case 3: return 16; case 8: return 20; case 9: return 28;
    case 10: return 32; case 11: return 48; case 12: return 64;
    default: return 0;
    }
}
static void d3_hash(uint32_t dig, const void *data, size_t n, unsigned char *out) {
    CC_LONG len = (CC_LONG)n;
    switch (dig) {
    case 3: CC_MD5(data, len, out); break;
    case 8: CC_SHA1(data, len, out); break;
    case 9: CC_SHA224(data, len, out); break;
    case 10: CC_SHA256(data, len, out); break;
    case 11: CC_SHA384(data, len, out); break;
    case 12: CC_SHA512(data, len, out); break;
    }
}
static void d3_be32(unsigned char out[4], uint32_t v) {
    out[0] = (unsigned char)(v>>24); out[1] = (unsigned char)(v>>16);
    out[2] = (unsigned char)(v>>8);  out[3] = (unsigned char)v;
}

CCStatus CCDeriveKey(const CCKDFParametersRef params, CCDigestAlgorithm digest,
                     const void *keyDerivationKey, size_t keyDerivationKeyLen,
                     void *derivedKey, size_t derivedKeyLen) {
    int ha = d3_mac(digest);
    size_t os = d3_outsize(digest);
    /* Host probe: a zero-length KDF key is kCCParamError, even with a
     * non-NULL key pointer. */
    if (!params || ha < 0 || !keyDerivationKey || keyDerivationKeyLen == 0 ||
        !derivedKey || derivedKeyLen == 0)
        return D3_PARAM;

    unsigned char *dst = derivedKey;
    if (params->alg == kPBKDF2) {
        size_t slen = params->alen;
        unsigned char *block = malloc(slen + 4);
        if (!block) return D3_MEMORY;
        if (slen) memcpy(block, params->a, slen);
        for (size_t off = 0, i = 1; off < derivedKeyLen; i++, off += os) {
            unsigned char u[64], t[64];
            d3_be32(block + slen, (uint32_t)i);
            CCHmac((uint32_t)ha, keyDerivationKey, keyDerivationKeyLen,
                   block, slen + 4, u);
            memcpy(t, u, os);
            for (unsigned r = 1; r < params->rounds; r++) {
                CCHmac((uint32_t)ha, keyDerivationKey, keyDerivationKeyLen, u, os, u);
                for (size_t j = 0; j < os; j++) t[j] ^= u[j];
            }
            size_t take = derivedKeyLen - off < os ? derivedKeyLen - off : os;
            memcpy(dst + off, t, take);
        }
        free(block);
        return 0;
    }
    if (params->alg == kCTR || params->alg == kCTRFIXED) {
        size_t fixed = params->alg == kCTRFIXED;
        size_t extra = fixed ? params->alen : 4 + params->alen + 1 + params->blen + 4;
        unsigned char *in = malloc(extra + 4);
        if (!in) return D3_MEMORY;
        for (size_t off = 0, i = 1; off < derivedKeyLen; i++, off += os) {
            unsigned char t[64];
            size_t n = 0;
            d3_be32(in + n, (uint32_t)i); n += 4;
            if (fixed) {
                if (params->alen) { memcpy(in + n, params->a, params->alen); n += params->alen; }
            } else {
                if (params->alen) { memcpy(in + n, params->a, params->alen); n += params->alen; }
                in[n++] = 0;                         /* label NUL (SP 800-108) */
                if (params->blen) { memcpy(in + n, params->b, params->blen); n += params->blen; }
                d3_be32(in + n, (uint32_t)(derivedKeyLen * 8)); n += 4;
            }
            CCHmac((uint32_t)ha, keyDerivationKey, keyDerivationKeyLen, in, n, t);
            size_t take = derivedKeyLen - off < os ? derivedKeyLen - off : os;
            memcpy(dst + off, t, take);
        }
        free(in);
        return 0;
    }
    if (params->alg == kHKDF) {
        unsigned char prk[64], zeros[64], last[64];
        memset(zeros, 0, os); memset(last, 0, os);
        const unsigned char *salt = params->alen ? params->a : zeros;
        size_t slen = params->alen ? params->alen : os;
        CCHmac((uint32_t)ha, salt, slen, keyDerivationKey, keyDerivationKeyLen, prk);
        size_t info_len = params->blen;
        for (size_t off = 0, i = 1; off < derivedKeyLen; i++, off += os) {
            unsigned char *in = malloc(os + info_len + 1);
            if (!in) return D3_MEMORY;
            size_t n = 0;
            if (i > 1 && off > 0) { memcpy(in, last, os); n += os; }
            if (info_len) { memcpy(in + n, params->b, info_len); n += info_len; }
            in[n++] = (unsigned char)i;
            CCHmac((uint32_t)ha, prk, os, in, n, last);
            free(in);
            size_t take = derivedKeyLen - off < os ? derivedKeyLen - off : os;
            memcpy(dst + off, last, take);
        }
        return 0;
    }
    if (params->alg == kX963) {
        size_t extra = keyDerivationKeyLen + 4 + params->alen;
        unsigned char *in = malloc(extra);
        if (!in) return D3_MEMORY;
        memcpy(in, keyDerivationKey, keyDerivationKeyLen);
        if (params->alen) memcpy(in + keyDerivationKeyLen + 4, params->a, params->alen);
        for (size_t off = 0, i = 1; off < derivedKeyLen; i++, off += os) {
            unsigned char t[64];
            d3_be32(in + keyDerivationKeyLen, (uint32_t)i);
            d3_hash(digest, in, keyDerivationKeyLen + 4 + params->alen, t);
            size_t take = derivedKeyLen - off < os ? derivedKeyLen - off : os;
            memcpy(dst + off, t, take);
        }
        free(in);
        return 0;
    }
    return D3_UNIMP;
}
