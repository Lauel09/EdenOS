/*
 * D3SPI.c - clean-room CommonCrypto SPIs: RFC 3394 AES key wrap, RFC 4493
 * AES-CMAC, the CCDigest* context API and CCKeyDerivationHMac (PBKDF2, HKDF,
 * counter-mode and ANSI X9.63).
 *
 * EdenOS-original.  Sources: public standards (RFC 3394, RFC 4493, RFC 5869,
 * RFC 8018, SP 800-108, ANSI X9.63), SDK CommonSymmetricKeywrap.h and
 * CommonHMAC.h, and the Apple OSS public header declarations in
 * include/Private/*.h (declarations only).  No Apple implementation source
 * was read or compiled.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonHMAC.h>
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonSymmetricKeywrap.h>

#define D3_PARAM -4300
#define D3_BUFTOOSMALL -4301
#define D3_UNSPEC -4308

/* ---------------------------- primitives -------------------------------- */
static void d3_aes(const void *key, size_t klen, const unsigned char in[16],
                   unsigned char out[16]) {
    size_t m = 0;
    CCCrypt(kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode, key, klen, NULL,
            in, 16, out, 16, &m);
}
static void d3_aes_dec(const void *key, size_t klen, const unsigned char in[16],
                       unsigned char out[16]) {
    size_t m = 0;
    CCCrypt(kCCDecrypt, kCCAlgorithmAES, kCCOptionECBMode, key, klen, NULL,
            in, 16, out, 16, &m);
}
static uint64_t d3_be64(const unsigned char *p) {
    uint64_t v = 0; for (int i=0;i<8;i++) v = (v<<8)|p[i]; return v;
}
static void d3_stbe64(unsigned char *p, uint64_t v) {
    for (int i=7;i>=0;i--) { p[i]=(unsigned char)v; v>>=8; }
}

/* ------------------------- RFC 3394 key wrap ----------------------------- */
static const unsigned char d3_wrapiv_bytes[8] =
    {0xa6,0xa6,0xa6,0xa6,0xa6,0xa6,0xa6,0xa6};
const uint8_t * const CCrfc3394_iv = d3_wrapiv_bytes;
const size_t CCrfc3394_ivLen = 8;

size_t CCSymmetricWrappedSize(uint32_t algorithm, size_t rawKeyLen) {
    (void)algorithm; return rawKeyLen + 8;
}
size_t CCSymmetricUnwrappedSize(uint32_t algorithm, size_t wrappedKeyLen) {
    (void)algorithm; return wrappedKeyLen >= 8 ? wrappedKeyLen - 8 : 0;
}

static int d3_wrap(int unwrap, const uint8_t *iv, size_t ivlen,
                   const uint8_t *kek, size_t keklen,
                   const uint8_t *in, size_t inlen,
                   uint8_t *out, size_t *outlen) {
    if (keklen != 16 && keklen != 24 && keklen != 32) return D3_PARAM;
    if (ivlen < 8 || iv == NULL || kek == NULL || in == NULL || out == NULL || outlen == NULL)
        return D3_PARAM;
    if (inlen < 16 || inlen % 8 || inlen > 512) return D3_PARAM;
    size_t n = inlen / 8;
    if (*outlen < (unwrap ? inlen - 8 : inlen + 8))
        { *outlen = unwrap ? inlen - 8 : inlen + 8; return D3_BUFTOOSMALL; }
    unsigned char a[8], r[64][8], b[16];
    memcpy(a, iv, 8);
    if (!unwrap) {
        for (size_t i = 0; i < n; i++) memcpy(r[i], in + 8*i, 8);
        for (int j = 0; j < 6; j++) for (size_t i = 1; i <= n; i++) {
            unsigned char block[16];
            memcpy(block, a, 8); memcpy(block+8, r[i-1], 8);
            d3_aes(kek, keklen, block, b);
            uint64_t av = d3_be64(b) ^ ((uint64_t)n * (unsigned)j + i);
            d3_stbe64(a, av);
            memcpy(r[i-1], b+8, 8);
        }
        memcpy(out, a, 8);
        for (size_t i = 0; i < n; i++) memcpy(out + 8 + 8*i, r[i], 8);
        *outlen = inlen + 8;
    } else {
        if (inlen < 24) return D3_PARAM;
        n = (inlen - 8) / 8;
        memcpy(a, in, 8);
        for (size_t i = 0; i < n; i++) memcpy(r[i], in + 8 + 8*i, 8);
        for (int j = 5; j >= 0; j--) for (size_t i = n; i >= 1; i--) {
            unsigned char ab[8], block[16];
            d3_stbe64(ab, d3_be64(a) ^ ((uint64_t)n * (unsigned)j + i));
            memcpy(block, ab, 8); memcpy(block+8, r[i-1], 8);
            d3_aes_dec(kek, keklen, block, b);
            memcpy(a, b, 8); memcpy(r[i-1], b+8, 8);
        }
        if (memcmp(a, iv, 8) != 0) return D3_UNSPEC;
        for (size_t i = 0; i < n; i++) memcpy(out + 8*i, r[i], 8);
        *outlen = inlen - 8;
    }
    return 0;
}
int CCSymmetricKeyWrap(uint32_t algorithm, const uint8_t *iv, size_t ivlen,
                       const uint8_t *kek, size_t keklen,
                       const uint8_t *rawKey, size_t rawKeyLen,
                       uint8_t *wrappedKey, size_t *wrappedKeyLen) {
    if (algorithm != 1) return D3_PARAM; /* kCCWRAPAES */
    return d3_wrap(0, iv, ivlen, kek, keklen, rawKey, rawKeyLen,
                   wrappedKey, wrappedKeyLen);
}
int CCSymmetricKeyUnwrap(uint32_t algorithm, const uint8_t *iv, size_t ivlen,
                         const uint8_t *kek, size_t keklen,
                         const uint8_t *wrappedKey, size_t wrappedKeyLen,
                         uint8_t *rawKey, size_t *rawKeyLen) {
    if (algorithm != 1) return D3_PARAM;
    return d3_wrap(1, iv, ivlen, kek, keklen, wrappedKey, wrappedKeyLen,
                   rawKey, rawKeyLen);
}

/* --------------------------- RFC 4493 CMAC ------------------------------- */
static unsigned char d3_xtime(unsigned char x) {
    return (unsigned char)((x << 1) ^ ((x & 0x80) ? 0x87 : 0));
}
struct d3_cmac {
    unsigned char key[32]; size_t klen;
    unsigned char k1[16], k2[16];
    unsigned char state[16], prev[16], pending[16];
    size_t pending_len, total;
    int has_prev;
};
static void d3_cmac_init(struct d3_cmac *c, const void *key, size_t klen) {
    unsigned char zero[16];
    memset(c, 0, sizeof(*c));
    c->klen = klen;
    if (klen > sizeof(c->key)) klen = sizeof(c->key);
    memcpy(c->key, key, klen);
    memset(zero, 0, 16);
    d3_aes(c->key, c->klen, zero, c->k1);
    unsigned top = c->k1[0] & 0x80;
    for (int i = 0; i < 15; i++) c->k1[i] = (unsigned char)((c->k1[i]<<1) | (c->k1[i+1]>>7));
    c->k1[15] = (unsigned char)(c->k1[15] << 1);
    if (top) c->k1[15] ^= 0x87;
    memcpy(c->k2, c->k1, 16);
    top = c->k2[0] & 0x80;
    for (int i = 0; i < 15; i++) c->k2[i] = (unsigned char)((c->k2[i]<<1) | (c->k2[i+1]>>7));
    c->k2[15] = (unsigned char)(c->k2[15] << 1);
    if (top) c->k2[15] ^= 0x87;
}
static void d3_cmac_update(struct d3_cmac *c, const void *vdata, size_t len) {
    const unsigned char *data = vdata;
    c->total += len;
    while (len) {
        size_t take = 16 - c->pending_len;
        if (take > len) take = len;
        memcpy(c->pending + c->pending_len, data, take);
        c->pending_len += take; data += take; len -= take;
        if (c->pending_len == 16) {
            /* Defer the last full block: it is combined with K1/K2 in Final. */
            if (c->has_prev) {
                for (int i = 0; i < 16; i++) c->state[i] ^= c->prev[i];
                d3_aes(c->key, c->klen, c->state, c->state);
            }
            memcpy(c->prev, c->pending, 16);
            c->has_prev = 1;
            c->pending_len = 0;
        }
    }
}
static void d3_cmac_final(struct d3_cmac *c, unsigned char out[16]) {
    unsigned char last[16];
    memset(last, 0, 16);
    if (c->total && c->total % 16 == 0) {
        /* Exact block multiple: XOR K1 into the last plaintext block. */
        for (int i = 0; i < 16; i++) last[i] = (unsigned char)(c->prev[i] ^ c->k1[i] ^ c->state[i]);
    } else {
        /* Partial final block: pad, XOR K2, then chain from prior blocks. */
        if (c->has_prev) {
            for (int i = 0; i < 16; i++) c->state[i] ^= c->prev[i];
            d3_aes(c->key, c->klen, c->state, c->state);
            c->has_prev = 0;
        }
        if (c->pending_len) memcpy(last, c->pending, c->pending_len);
        last[c->pending_len] = 0x80;
        for (int i = 0; i < 16; i++) last[i] ^= c->k2[i];
        for (int i = 0; i < 16; i++) last[i] ^= c->state[i];
    }
    d3_aes(c->key, c->klen, last, out);
}
void CCAESCmac(const void *key, const uint8_t *data, size_t dataLength, void *macOut) {
    struct d3_cmac c;
    d3_cmac_init(&c, key, 16);
    d3_cmac_update(&c, data, dataLength);
    d3_cmac_final(&c, macOut);
}
struct CCCmacContext { struct d3_cmac c; };
typedef struct CCCmacContext *CCCmacContextPtr;
CCCmacContextPtr CCAESCmacCreate(const void *key, size_t keyLength) {
    struct CCCmacContext *p = calloc(1, sizeof(*p));
    if (p) d3_cmac_init(&p->c, key, keyLength);
    return p;
}
void CCAESCmacUpdate(CCCmacContextPtr ctx, const void *data, size_t dataLength) {
    if (ctx) d3_cmac_update(&ctx->c, data, dataLength);
}
void CCAESCmacFinal(CCCmacContextPtr ctx, void *macOut) {
    if (ctx) d3_cmac_final(&ctx->c, macOut);
}
void CCAESCmacDestroy(CCCmacContextPtr ctx) { free(ctx); }
size_t CCAESCmacOutputSizeFromContext(CCCmacContextPtr ctx) {
    (void)ctx; return 16;
}

/* ---------------------------- CCDigest SPI ------------------------------- */
typedef uint32_t CCDigestAlgorithm;
typedef struct { uint8_t context[1032]; } CCDigestCtx, *CCDigestRef;
enum { D3_DMD5 = 3, D3_DSHA1 = 8, D3_DSHA256 = 10, D3_DSHA384 = 11, D3_DSHA512 = 12,
       D3_DSHA224 = 9 };
struct d3_dig { uint32_t alg; union { CC_MD5_CTX md5; CC_SHA1_CTX sha1;
                                     CC_SHA256_CTX sha256; CC_SHA512_CTX sha512; } u; };

static int d3_dig_init(uint32_t alg, struct d3_dig *d) {
    d->alg = alg;
    switch (alg) {
    case D3_DMD5: return CC_MD5_Init(&d->u.md5) ? 0 : -1;
    case D3_DSHA1: return CC_SHA1_Init(&d->u.sha1) ? 0 : -1;
    case D3_DSHA224: return CC_SHA224_Init(&d->u.sha256) ? 0 : -1;
    case D3_DSHA256: return CC_SHA256_Init(&d->u.sha256) ? 0 : -1;
    case D3_DSHA384: return CC_SHA384_Init(&d->u.sha512) ? 0 : -1;
    case D3_DSHA512: return CC_SHA512_Init(&d->u.sha512) ? 0 : -1;
    default: return -1;
    }
}
static int d3_dig_update(struct d3_dig *d, const void *data, size_t n) {
    const unsigned char *p = data;
    while (n) {
        CC_LONG take = n > 0x3fffffffU ? 0x3fffffffU : (CC_LONG)n;
        switch (d->alg) {
        case D3_DMD5: CC_MD5_Update(&d->u.md5, p, take); break;
        case D3_DSHA1: CC_SHA1_Update(&d->u.sha1, p, take); break;
        case D3_DSHA224: CC_SHA224_Update(&d->u.sha256, p, take); break;
        case D3_DSHA256: CC_SHA256_Update(&d->u.sha256, p, take); break;
        case D3_DSHA384: CC_SHA384_Update(&d->u.sha512, p, take); break;
        case D3_DSHA512: CC_SHA512_Update(&d->u.sha512, p, take); break;
        default: return -1;
        }
        p += take; n -= take;
    }
    return 0;
}
static int d3_dig_final(struct d3_dig *d, unsigned char *out) {
    switch (d->alg) {
    case D3_DMD5: return CC_MD5_Final(out, &d->u.md5) ? 0 : -1;
    case D3_DSHA1: return CC_SHA1_Final(out, &d->u.sha1) ? 0 : -1;
    case D3_DSHA224: return CC_SHA224_Final(out, &d->u.sha256) ? 0 : -1;
    case D3_DSHA256: return CC_SHA256_Final(out, &d->u.sha256) ? 0 : -1;
    case D3_DSHA384: return CC_SHA384_Final(out, &d->u.sha512) ? 0 : -1;
    case D3_DSHA512: return CC_SHA512_Final(out, &d->u.sha512) ? 0 : -1;
    default: return -1;
    }
}
int CCDigestInit(CCDigestAlgorithm alg, CCDigestRef ctx) {
    if (!ctx) return -1;
    return d3_dig_init(alg, (struct d3_dig *)ctx->context);
}
int CCDigest(CCDigestAlgorithm alg, const uint8_t *data, size_t len, uint8_t *out) {
    CCDigestCtx ctx;
    if (d3_dig_init(alg, (struct d3_dig *)ctx.context)) return -1;
    if (d3_dig_update((struct d3_dig *)ctx.context, data, len)) return -1;
    return d3_dig_final((struct d3_dig *)ctx.context, out);
}
CCDigestRef CCDigestCreate(CCDigestAlgorithm alg) {
    CCDigestRef ctx = calloc(1, sizeof(*ctx));
    if (ctx && d3_dig_init(alg, (struct d3_dig *)ctx->context)) { free(ctx); return NULL; }
    return ctx;
}
int CCDigestUpdate(CCDigestRef ctx, const void *data, size_t len) {
    return ctx ? d3_dig_update((struct d3_dig *)ctx->context, data, len) : -1;
}
int CCDigestFinal(CCDigestRef ctx, uint8_t *out) {
    return ctx ? d3_dig_final((struct d3_dig *)ctx->context, out) : -1;
}
void CCDigestDestroy(CCDigestRef ctx) { free(ctx); }
int CCDigestReset(CCDigestRef ctx) {
    return ctx ? d3_dig_init(((struct d3_dig *)ctx->context)->alg,
                             (struct d3_dig *)ctx->context) : -1;
}
int CCDigestGetBlockSize(CCDigestAlgorithm alg) {
    return (alg == D3_DSHA384 || alg == D3_DSHA512) ? 128 : 64;
}
int CCDigestGetOutputSize(CCDigestAlgorithm alg) {
    switch (alg) {
    case D3_DMD5: return 16; case D3_DSHA1: return 20;
    case D3_DSHA224: return 28; case D3_DSHA256: return 32;
    case D3_DSHA384: return 48; case D3_DSHA512: return 64;
    default: return 0;
    }
}
size_t CCDigestGetBlockSizeFromRef(CCDigestRef ctx) {
    return ctx ? (size_t)CCDigestGetBlockSize(((struct d3_dig *)ctx->context)->alg) : 0;
}
size_t CCDigestGetOutputSizeFromRef(CCDigestRef ctx) {
    return ctx ? (size_t)CCDigestGetOutputSize(((struct d3_dig *)ctx->context)->alg) : 0;
}
size_t CCDigestBlockSize(CCDigestRef ctx) { return CCDigestGetBlockSizeFromRef(ctx); }
size_t CCDigestOutputSize(CCDigestRef ctx) { return CCDigestGetOutputSizeFromRef(ctx); }

/* ------------------------- CCKeyDerivationHMac --------------------------- */
static int d3_hmac_alg(uint32_t dig) {
    switch (dig) {
    case 3: return kCCHmacAlgMD5;
    case 8: return kCCHmacAlgSHA1;
    case 9: return kCCHmacAlgSHA224;
    case 10: return kCCHmacAlgSHA256;
    case 11: return kCCHmacAlgSHA384;
    case 12: return kCCHmacAlgSHA512;
    default: return -1;
    }
}
static size_t d3_hmac_size(int ha) {
    switch (ha) {
    case kCCHmacAlgMD5: return 16; case kCCHmacAlgSHA1: return 20;
    case kCCHmacAlgSHA224: return 28; case kCCHmacAlgSHA256: return 32;
    case kCCHmacAlgSHA384: return 48; case kCCHmacAlgSHA512: return 64;
    }
    return 0;
}
int CCKeyDerivationHMac(uint32_t algorithm, uint32_t dig, unsigned rounds,
                        const void *key, size_t klen, const void *label, size_t llen,
                        const void *context, size_t clen, const void *iv, size_t ivlen,
                        const void *salt, size_t slen, void *out, size_t outlen) {
    (void)iv; (void)ivlen;
    int ha = d3_hmac_alg(dig);
    if (ha < 0 || !key || !out || outlen == 0) return D3_PARAM;
    size_t os = d3_hmac_size(ha);
    unsigned char *dst = out;
    if (algorithm == 0) { /* PBKDF2-HMAC */
        if (rounds == 0) return D3_PARAM;
        unsigned char u[64], t[64], blk[256];
        for (size_t off = 0, i = 1; off < outlen; i++, off += os) {
            size_t n = 0;
            if (slen && n + slen <= sizeof(blk)) { memcpy(blk, salt, slen); n += slen; }
            if (n + 4 > sizeof(blk)) return D3_PARAM;
            blk[n++] = (unsigned char)(i>>24); blk[n++] = (unsigned char)(i>>16);
            blk[n++] = (unsigned char)(i>>8);  blk[n++] = (unsigned char)i;
            CCHmac(ha, key, klen, blk, n, u);
            memcpy(t, u, os);
            for (unsigned r = 1; r < rounds; r++) {
                CCHmac(ha, key, klen, u, os, u);
                for (size_t j = 0; j < os; j++) t[j] ^= u[j];
            }
            size_t take = outlen - off < os ? outlen - off : os;
            memcpy(dst + off, t, take);
        }
        return 0;
    }
    if (algorithm == 6) { /* HKDF (RFC 5869): label||context is the info */
        unsigned char prk[64], zeros[64], last[64], info[256];
        memset(zeros, 0, os);
        if (!salt || slen == 0) { salt = zeros; slen = os; }
        CCHmac(ha, salt, slen, key, klen, prk);
        size_t ilen = 0;
        if (label && llen && ilen + llen <= sizeof(info)) { memcpy(info+ilen, label, llen); ilen += llen; }
        if (context && clen && ilen + clen <= sizeof(info)) { memcpy(info+ilen, context, clen); ilen += clen; }
        memset(last, 0, os);
        for (size_t off = 0, i = 1; off < outlen; i++, off += os) {
            unsigned char inbuf[256];
            size_t n = 0;
            if (i > 1 && n + os <= sizeof(inbuf)) { memcpy(inbuf+n, last, os); n += os; }
            if (n + ilen <= sizeof(inbuf)) { memcpy(inbuf+n, info, ilen); n += ilen; }
            if (n + 1 > sizeof(inbuf)) return D3_PARAM;
            inbuf[n++] = (unsigned char)i;
            CCHmac(ha, prk, os, inbuf, n, last);
            size_t take = outlen - off < os ? outlen - off : os;
            memcpy(dst + off, last, take);
        }
        return 0;
    }
    if (algorithm == 1 || algorithm == 7) { /* SP 800-108 counter / X9.63 */
        unsigned char inbuf[256], t[64];
        for (size_t off = 0, i = 1; off < outlen; i++, off += os) {
            size_t n = 0;
            inbuf[n++] = (unsigned char)(i>>24); inbuf[n++] = (unsigned char)(i>>16);
            inbuf[n++] = (unsigned char)(i>>8);  inbuf[n++] = (unsigned char)i;
            if (label && llen && n + llen < sizeof(inbuf)) { memcpy(inbuf+n, label, llen); n += llen; }
            if (algorithm == 1 && n + 1 < sizeof(inbuf)) inbuf[n++] = 0;
            if (context && clen && n + clen + 4 < sizeof(inbuf)) { memcpy(inbuf+n, context, clen); n += clen; }
            if (algorithm == 1) {
                uint32_t bits = (uint32_t)(outlen * 8);
                inbuf[n++] = (unsigned char)(bits>>24); inbuf[n++] = (unsigned char)(bits>>16);
                inbuf[n++] = (unsigned char)(bits>>8);  inbuf[n++] = (unsigned char)bits;
            }
            CCHmac(ha, key, klen, inbuf, n, t);
            size_t take = outlen - off < os ? outlen - off : os;
            memcpy(dst + off, t, take);
        }
        return 0;
    }
    return D3_PARAM;
}

/* ------------------ public DER digest OIDs (CCDigest SPI) ---------------- */
static const unsigned char d3_oid_md5[]    = {0x06,0x08,0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x05};
static const unsigned char d3_oid_sha1[]   = {0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a};
static const unsigned char d3_oid_sha224[] = {0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x04};
static const unsigned char d3_oid_sha256[] = {0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01};
static const unsigned char d3_oid_sha384[] = {0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02};
static const unsigned char d3_oid_sha512[] = {0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03};
static const unsigned char *d3_oid_for(uint32_t alg, size_t *len) {
    const unsigned char *p = NULL; size_t n = 0;
    switch (alg) {
    case D3_DMD5: p = d3_oid_md5; n = sizeof(d3_oid_md5); break;
    case D3_DSHA1: p = d3_oid_sha1; n = sizeof(d3_oid_sha1); break;
    case D3_DSHA224: p = d3_oid_sha224; n = sizeof(d3_oid_sha224); break;
    case D3_DSHA256: p = d3_oid_sha256; n = sizeof(d3_oid_sha256); break;
    case D3_DSHA384: p = d3_oid_sha384; n = sizeof(d3_oid_sha384); break;
    case D3_DSHA512: p = d3_oid_sha512; n = sizeof(d3_oid_sha512); break;
    }
    if (len) *len = n;
    return p;
}
const uint8_t *CCDigestOID(CCDigestRef ctx) {
    if (!ctx) return NULL;
    return d3_oid_for(((struct d3_dig *)ctx->context)->alg, NULL);
}
size_t CCDigestOIDLen(CCDigestRef ctx) {
    size_t n = 0;
    if (ctx) d3_oid_for(((struct d3_dig *)ctx->context)->alg, &n);
    return n;
}
CCDigestRef CCDigestCreateByOID(const uint8_t *oid, size_t oidLen) {
    if (!oid) return NULL;
    for (uint32_t alg = 3; alg <= 12; alg++) {
        size_t n = 0;
        const unsigned char *p = d3_oid_for(alg, &n);
        if (p && n == oidLen && memcmp(p, oid, n) == 0) return CCDigestCreate(alg);
    }
    return NULL;
}
