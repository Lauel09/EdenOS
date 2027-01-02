/*
 * C10CommonCrypto.c - clean-room CommonCrypto random, HMAC, PBKDF2 and AES
 * cryptor for EdenOS.
 *
 * This is EdenOS-original code.  Exactly these sources were used:
 *   - SDK: MacOSX.sdk/usr/include/CommonCrypto/{CommonCrypto,CommonCryptoError,
 *     CommonRandom,CommonDigest,CommonHMAC,CommonKeyDerivation,CommonCryptor}.h
 *     (signatures, struct sizes, constants and kCC* status values only);
 *   - SDK: usr/lib/system/libcommonCrypto.tbd (exported names only);
 *   - Apple public documentation; host probes (tools/tests/C10-probe.c);
 *   - public standards: FIPS 197 (AES), SP 800-38A (ECB/CBC/CTR), RFC 2104
 *     (HMAC), RFC 8018 (PBKDF2), PKCS#7 padding.
 * Apple's corecrypto source was never opened, read or copied.  No Apple
 * vendored CommonCrypto lib/*.c was compiled.  Digests are the in-tree
 * EdenOS-original X4CommonDigest.c implementation.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <corecrypto/ccmode.h>
#include "D3CAST.h"
#include "D3BLOWFISH.h"

struct ccmode_gcm;
extern const struct ccmode_gcm *ccaes_gcm_encrypt_mode(void);
extern const struct ccmode_gcm *ccaes_gcm_decrypt_mode(void);

typedef uint32_t CC_LONG;
typedef uint64_t CC_LONG64;
typedef int CCCryptorStatus;   /* SDK CommonCryptoError.h: int32_t */
typedef struct _CCCryptor *CCCryptorRef;

/* --- public ABI context layouts (SDK CommonDigest.h) ---------------------- */
typedef struct { CC_LONG A,B,C,D,Nl,Nh,data[16]; int num; } CC_MD5_CTX;
typedef struct { CC_LONG h0,h1,h2,h3,h4,Nl,Nh,data[16]; int num; } CC_SHA1_CTX;
typedef struct { CC_LONG count[2],hash[8],wbuf[16]; } CC_SHA256_CTX;
typedef struct { CC_LONG64 count[2],hash[8],wbuf[16]; } CC_SHA512_CTX;

extern int CC_MD5_Init(CC_MD5_CTX *);
extern int CC_MD5_Update(CC_MD5_CTX *, const void *, CC_LONG);
extern int CC_MD5_Final(unsigned char *, CC_MD5_CTX *);
extern int CC_SHA1_Init(CC_SHA1_CTX *);
extern int CC_SHA1_Update(CC_SHA1_CTX *, const void *, CC_LONG);
extern int CC_SHA1_Final(unsigned char *, CC_SHA1_CTX *);
extern int CC_SHA224_Init(CC_SHA256_CTX *);
extern int CC_SHA224_Update(CC_SHA256_CTX *, const void *, CC_LONG);
extern int CC_SHA224_Final(unsigned char *, CC_SHA256_CTX *);
extern int CC_SHA256_Init(CC_SHA256_CTX *);
extern int CC_SHA256_Update(CC_SHA256_CTX *, const void *, CC_LONG);
extern int CC_SHA256_Final(unsigned char *, CC_SHA256_CTX *);
extern int CC_SHA384_Init(CC_SHA512_CTX *);
extern int CC_SHA384_Update(CC_SHA512_CTX *, const void *, CC_LONG);
extern int CC_SHA384_Final(unsigned char *, CC_SHA512_CTX *);
extern int CC_SHA512_Init(CC_SHA512_CTX *);
extern int CC_SHA512_Update(CC_SHA512_CTX *, const void *, CC_LONG);
extern int CC_SHA512_Final(unsigned char *, CC_SHA512_CTX *);

enum {
    c10_kCCSuccess = 0, c10_kCCParamError = -4300, c10_kCCBufferTooSmall = -4301,
    c10_kCCMemoryFailure = -4302,
    c10_kCCAlignmentError = -4303, c10_kCCDecodeError = -4304,
    c10_kCCUnimplemented = -4305, c10_kCCRNGFailure = -4307,
    c10_kCCUnspecifiedError = -4308,
    c10_kCCCallSequenceError = -4309,
    c10_kCCKeySizeError = -4310
};
enum { c10_md5=0, c10_sha1, c10_sha224, c10_sha256, c10_sha384, c10_sha512 };
enum { c10_hmacSHA1=0, c10_hmacMD5, c10_hmacSHA256, c10_hmacSHA384,
       c10_hmacSHA512, c10_hmacSHA224 };

static const unsigned char c10_os[] = {16,20,28,32,48,64};
static const unsigned char c10_bs[] = {64,64,64,64,128,128};

/* ---------------------------- item 1: random ---------------------------- */
typedef const struct _CCRandom *CCRandomRef;
const CCRandomRef kCCRandomDefault = NULL;
const CCRandomRef kCCRandomDevRandom = NULL;
extern int getentropy(void *, size_t);

static int c10_random(void *bytes, size_t count) {
    unsigned char *p = bytes;
    if (count == 0) return c10_kCCSuccess;
    if (p == NULL) return c10_kCCParamError;
    while (count) {
        size_t n = count > 256 ? 256 : count;
        if (getentropy(p, n) != 0) return c10_kCCRNGFailure;
        p += n; count -= n;
    }
    return c10_kCCSuccess;
}
int CCRandomGenerateBytes(void *bytes, size_t count) { return c10_random(bytes, count); }
int CCRandomCopyBytes(CCRandomRef rnd, void *bytes, size_t count) {
    (void)rnd; return c10_random(bytes, count);
}
/* SDK Private/CommonCrypto/CommonRandomSPI.h: CCRandomUniform(bound, rand).
 * Host probe tools/tests/D3-extra-probe.c: bound 0 -> kCCRNGFailure, bound 1
 * -> kCCSuccess with *rand == 0.  Rejection sampling (arc4random_uniform
 * threshold) keeps the result uniform in [0, bound). */
int CCRandomUniform(uint64_t bound, uint64_t *rand) {
    if (!rand || bound == 0) return c10_kCCRNGFailure;
    if (bound == 1) { *rand = 0; return c10_kCCSuccess; }
    uint64_t threshold = (uint64_t)(0ULL - bound) % bound;
    uint64_t r;
    do {
        if (getentropy(&r, sizeof r) != 0) return c10_kCCRNGFailure;
    } while (r < threshold);
    *rand = r % bound;
    return c10_kCCSuccess;
}

/* --------------------------- digest dispatch ---------------------------- */
static void c10_dig_init(int d, void *ctx) {
    switch (d) {
    case c10_md5:    CC_MD5_Init((CC_MD5_CTX*)ctx); break;
    case c10_sha1:   CC_SHA1_Init((CC_SHA1_CTX*)ctx); break;
    case c10_sha224: CC_SHA224_Init((CC_SHA256_CTX*)ctx); break;
    case c10_sha256: CC_SHA256_Init((CC_SHA256_CTX*)ctx); break;
    case c10_sha384: CC_SHA384_Init((CC_SHA512_CTX*)ctx); break;
    default:         CC_SHA512_Init((CC_SHA512_CTX*)ctx); break;
    }
}
static void c10_dig_update(int d, void *ctx, const void *data, size_t len) {
    const unsigned char *p = data;
    while (len > 0) {
        CC_LONG n = len > 0x3fffffff ? 0x3fffffffU : (CC_LONG)len;
        switch (d) {
        case c10_md5:    CC_MD5_Update((CC_MD5_CTX*)ctx, p, n); break;
        case c10_sha1:   CC_SHA1_Update((CC_SHA1_CTX*)ctx, p, n); break;
        case c10_sha224: CC_SHA224_Update((CC_SHA256_CTX*)ctx, p, n); break;
        case c10_sha256: CC_SHA256_Update((CC_SHA256_CTX*)ctx, p, n); break;
        case c10_sha384: CC_SHA384_Update((CC_SHA512_CTX*)ctx, p, n); break;
        default:         CC_SHA512_Update((CC_SHA512_CTX*)ctx, p, n); break;
        }
        p += n; len -= n;
    }
}
static void c10_dig_final(int d, void *ctx, unsigned char *out) {
    switch (d) {
    case c10_md5:    CC_MD5_Final(out, (CC_MD5_CTX*)ctx); break;
    case c10_sha1:   CC_SHA1_Final(out, (CC_SHA1_CTX*)ctx); break;
    case c10_sha224: CC_SHA224_Final(out, (CC_SHA256_CTX*)ctx); break;
    case c10_sha256: CC_SHA256_Final(out, (CC_SHA256_CTX*)ctx); break;
    case c10_sha384: CC_SHA384_Final(out, (CC_SHA512_CTX*)ctx); break;
    default:         CC_SHA512_Final(out, (CC_SHA512_CTX*)ctx); break;
    }
}
/* kCCPRFHmacAlgSHA1=1, SHA224=2, SHA256=3, SHA384=4, SHA512=5 map to the
 * kCCHmacAlg* enum used by the HMAC helpers. */
static uint32_t c10_prf_to_hmac(uint32_t prf) {
    switch (prf) {
    case 1: return c10_hmacSHA1;
    case 2: return c10_hmacSHA224;
    case 3: return c10_hmacSHA256;
    case 4: return c10_hmacSHA384;
    case 5: return c10_hmacSHA512;
    default: return (uint32_t)-1;
    }
}
static int c10_digest_of_hmac(uint32_t alg) {
    switch (alg) {
    case c10_hmacMD5:    return c10_md5;
    case c10_hmacSHA1:   return c10_sha1;
    case c10_hmacSHA224: return c10_sha224;
    case c10_hmacSHA256: return c10_sha256;
    case c10_hmacSHA384: return c10_sha384;
    case c10_hmacSHA512: return c10_sha512;
    default: return -1;
    }
}

/* --------------------------- item 2: HMAC -------------------------------- */
typedef struct { uint32_t ctx[96]; } CCHmacContext; /* SDK CC_HMAC_CONTEXT_SIZE */
#define C10_HMAC_CTX_SIZE 384
#define C10_MAX_BLOCK 128
#define C10_MAX_DIGCTX 208
typedef struct {
    uint32_t alg;
    uint32_t bs;
    uint32_t os;
    _Alignas(uint64_t) unsigned char inner[C10_MAX_DIGCTX];
    unsigned char ipad[C10_MAX_BLOCK];
} c10_hmac_ctx;
_Static_assert(sizeof(c10_hmac_ctx) <= C10_HMAC_CTX_SIZE, "HMAC ABI context too small");

static void c10_hmac_init(uint32_t alg, const void *key, size_t klen, c10_hmac_ctx *c) {
    int d = c10_digest_of_hmac(alg);
    unsigned char k[C10_MAX_BLOCK], hashed[64];
    memset(c, 0, sizeof(*c));
    c->alg = alg;
    c->bs = c10_bs[d]; c->os = c10_os[d];
    if (klen > c->bs) {
        _Alignas(uint64_t) unsigned char ctx[C10_MAX_DIGCTX];
        c10_dig_init(d, ctx);
        c10_dig_update(d, ctx, key, klen);
        c10_dig_final(d, ctx, hashed);
        memcpy(k, hashed, c->os);
        memset(k + c->os, 0, c->bs - c->os);
    } else {
        if (klen) memcpy(k, key, klen);
        memset(k + klen, 0, c->bs - klen);
    }
    for (size_t i = 0; i < c->bs; i++) c->ipad[i] = k[i] ^ 0x36;
    c10_dig_init(d, c->inner);
    c10_dig_update(d, c->inner, c->ipad, c->bs);
}
static void c10_hmac_update(c10_hmac_ctx *c, const void *data, size_t len) {
    c10_dig_update(c10_digest_of_hmac(c->alg), c->inner, data, len);
}
static void c10_hmac_final(c10_hmac_ctx *c, unsigned char *out) {
    int d = c10_digest_of_hmac(c->alg);
    unsigned char inner[64], opad[C10_MAX_BLOCK];
    _Alignas(uint64_t) unsigned char ctx[C10_MAX_DIGCTX];
    c10_dig_final(d, c->inner, inner);
    for (size_t i = 0; i < c->bs; i++) opad[i] = c->ipad[i] ^ 0x6a; /* ipad^0x6a = k^0x5c */
    c10_dig_init(d, ctx);
    c10_dig_update(d, ctx, opad, c->bs);
    c10_dig_update(d, ctx, inner, c->os);
    c10_dig_final(d, ctx, out);
}
static void c10_hmac_oneshot(uint32_t alg, const void *key, size_t klen,
                             const void *data, size_t dlen, unsigned char *out) {
    c10_hmac_ctx c;
    c10_hmac_init(alg, key, klen, &c);
    c10_hmac_update(&c, data, dlen);
    c10_hmac_final(&c, out);
}
void CCHmacInit(CCHmacContext *ctx, uint32_t alg, const void *key, size_t keyLength) {
    c10_hmac_init(alg, key, keyLength, (c10_hmac_ctx*)ctx);
}
void CCHmacUpdate(CCHmacContext *ctx, const void *data, size_t dataLength) {
    c10_hmac_update((c10_hmac_ctx*)ctx, data, dataLength);
}
void CCHmacFinal(CCHmacContext *ctx, void *macOut) {
    c10_hmac_final((c10_hmac_ctx*)ctx, macOut);
}
void CCHmac(uint32_t alg, const void *key, size_t keyLength,
            const void *data, size_t dataLength, void *macOut) {
    c10_hmac_oneshot(alg, key, keyLength, data, dataLength, macOut);
}

/* --------------- item 1 (s10): CCHmac SPI (CommonHMacSPI.h) --------------
 * SDK: Developer/EdenOS.sdk/usr/include/Private/CommonCrypto/CommonHMacSPI.h
 * gives the signatures; CommonDigestSPI.h gives the CCDigestAlg values
 * (MD5=3, SHA1=8, SHA224=9, SHA256=10, SHA384=11, SHA512=12).  Host probe
 * tools/tests/D3-hmac-probe.c pins CCHmacOutputSize() for every alg value
 * (unsupported -> (size_t)kCCUnimplemented) and clone/one-shot behavior.
 * RFC 2104 is the HMAC construction; the digest primitives are X4's.
 */
typedef CCHmacContext *CCHmacContextRef;
typedef uint32_t CCDigestAlg;

static int c10_cdigest_to_hmac(uint32_t alg) {
    switch (alg) {
    case 3:            return c10_hmacMD5;
    case 8:            return c10_hmacSHA1;
    case 9: case 13:   return c10_hmacSHA224;
    case 10: case 14:  return c10_hmacSHA256;
    case 11: case 15:  return c10_hmacSHA384;
    case 12: case 16:  return c10_hmacSHA512;
    /* 1=MD2, 2=MD4, 5=RIPEMD160: no clean-room digest, host-only SPI. */
    default:           return -1;
    }
}
static size_t c10_cdigest_size(uint32_t alg) {
    switch (alg) {
    case 1: case 2: case 3: return 16;
    case 5: case 8:         return 20;
    case 9: case 13:        return 28;
    case 10: case 14:       return 32;
    case 11: case 15:       return 48;
    case 12: case 16:       return 64;
    default:                return (size_t)c10_kCCUnimplemented;
    }
}
size_t CCHmacOutputSize(CCDigestAlg alg) { return c10_cdigest_size(alg); }
size_t CCHmacOutputSizeFromRef(CCHmacContextRef ctx) {
    if (!ctx) return (size_t)c10_kCCParamError;
    int d = c10_digest_of_hmac(((c10_hmac_ctx *)ctx)->alg);
    return d < 0 ? (size_t)c10_kCCUnimplemented : c10_os[d];
}
CCHmacContextRef CCHmacCreate(CCDigestAlg alg, const void *key, size_t keyLength) {
    int ha = c10_cdigest_to_hmac(alg);
    if (ha < 0) return NULL;
    /* The SDK CCHmacContext is 384 bytes; our private state fits inside it. */
    CCHmacContextRef c = (CCHmacContextRef)calloc(1, sizeof(CCHmacContext));
    if (!c) return NULL;
    c10_hmac_init((uint32_t)ha, key, keyLength, (c10_hmac_ctx *)c);
    return c;
}
CCHmacContextRef CCHmacClone(CCHmacContextRef ctx) {
    if (!ctx) return NULL;
    CCHmacContextRef c = (CCHmacContextRef)calloc(1, sizeof(CCHmacContext));
    if (c) memcpy(c, ctx, sizeof(CCHmacContext));
    return c;
}
void CCHmacDestroy(CCHmacContextRef ctx) { free(ctx); }
void CCHmacOneShot(CCDigestAlg alg, const void *key, size_t keyLength,
                   const void *data, size_t dataLength, void *macOut) {
    int ha = c10_cdigest_to_hmac(alg);
    if (ha < 0 || !macOut) return;
    c10_hmac_oneshot((uint32_t)ha, key, keyLength, data, dataLength, macOut);
}

/* ------------------------ item 3: PBKDF2 / calibrate -------------------- */
static void c10_be32(unsigned char out[4], uint32_t v) {
    out[0]=(unsigned char)(v>>24); out[1]=(unsigned char)(v>>16);
    out[2]=(unsigned char)(v>>8);  out[3]=(unsigned char)v;
}
int CCKeyDerivationPBKDF(uint32_t algorithm, const char *password, size_t passwordLen,
                         const uint8_t *salt, size_t saltLen, uint32_t prf,
                         unsigned rounds, uint8_t *dk, size_t dkLen) {
    unsigned char block[512], u[64], t[64];
    if (algorithm != 2 || password == NULL || (saltLen && salt == NULL) ||
        dk == NULL || dkLen == 0 || rounds < 1 || prf < 1 || prf > 5)
        return c10_kCCParamError;
    for (size_t off = 0, i = 1; off < dkLen; i++, off += c10_os[c10_digest_of_hmac(c10_prf_to_hmac(prf))]) {
        size_t n = 0;
        if (saltLen && n + saltLen <= sizeof(block)) { memcpy(block, salt, saltLen); n += saltLen; }
        if (n + 4 > sizeof(block)) return c10_kCCParamError;
        c10_be32(block + n, (uint32_t)i); n += 4;
        c10_hmac_oneshot(c10_prf_to_hmac(prf), password, passwordLen, block, n, u);
        memcpy(t, u, 64);
        for (unsigned r = 1; r < rounds; r++) {
            c10_hmac_oneshot(c10_prf_to_hmac(prf), password, passwordLen, u, c10_os[c10_digest_of_hmac(c10_prf_to_hmac(prf))], u);
            for (size_t j = 0; j < c10_os[c10_digest_of_hmac(c10_prf_to_hmac(prf))]; j++) t[j] ^= u[j];
        }
        size_t os = c10_os[c10_digest_of_hmac(c10_prf_to_hmac(prf))];
        size_t take = dkLen - off; if (take > os) take = os;
        memcpy(dk + off, t, take);
    }
    return c10_kCCSuccess;
}
unsigned CCCalibratePBKDF(uint32_t algorithm, size_t passwordLen, size_t saltLen,
                          uint32_t prf, size_t dkLen, uint32_t msec) {
    unsigned char pw[64], salt[32], key[64];
    if (algorithm != 2 || prf < 1 || prf > 5 || dkLen == 0 || passwordLen > sizeof(pw)
        || saltLen > sizeof(salt))
        return (unsigned)-1;
    memset(pw, 0x61, sizeof(pw)); memset(salt, 0x62, sizeof(salt));
    clock_t start = clock();
    CCKeyDerivationPBKDF(algorithm, (char*)pw, passwordLen, salt, saltLen, prf, 10000, key, dkLen);
    clock_t elapsed = clock() - start;
    double ms = (double)elapsed * 1000.0 / (double)CLOCKS_PER_SEC;
    unsigned n = 10000; /* Apple's documented safety net */
    if (ms > 0.0 && msec > 0) {
        double scale = (double)msec * 10000.0 / ms;
        if (scale > 10000.0 && scale < 1e9) n = (unsigned)scale;
    }
    return n;
}

/* ------------------------- item 4: AES (FIPS 197) ----------------------- */
static const unsigned char c10_sbox[256] = {
 0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
 0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
 0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
 0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
 0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
 0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
 0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
 0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
 0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
 0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
 0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
 0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
 0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
 0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
 0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
 0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
static const unsigned char c10_inv_sbox[256] = {
 0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
 0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
 0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
 0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
 0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
 0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
 0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
 0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
 0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
 0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
 0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
 0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
 0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
 0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
 0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
 0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d};

typedef struct { unsigned char rk[15][16]; int rounds; } c10_aes;
static unsigned char c10_xtime(unsigned char x) {
    return (unsigned char)((x << 1) ^ ((x & 0x80) ? 0x1b : 0));
}
static unsigned char c10_gfmul(unsigned char x, unsigned char y) {
    unsigned char p = 0;
    for (int i = 0; i < 8; i++) {
        if (y & 1) p ^= x;
        x = c10_xtime(x); y >>= 1;
    }
    return p;
}
static void c10_aes_init(c10_aes *a, const unsigned char *key, size_t nbytes) {
    static const unsigned char rcon[11] = {0,1,2,4,8,16,32,64,128,27,54};
    int nk = (int)(nbytes/4);
    a->rounds = nk + 6;
    memcpy(a->rk[0], key, nbytes);
    int total = 4*(a->rounds+1), rc = 1;
    for (int wi = nk; wi < total; wi++) {
        int i = wi/4, k = wi%4;
        const unsigned char *prev = k == 0 ? a->rk[i-1]+12 : a->rk[i]+(k-1)*4;
        unsigned char t[4]; memcpy(t, prev, 4);
        if (wi % nk == 0) {
            unsigned char u = t[0];
            t[0] = (unsigned char)(c10_sbox[t[1]] ^ rcon[rc++]);
            t[1] = c10_sbox[t[2]]; t[2] = c10_sbox[t[3]]; t[3] = c10_sbox[u];
        } else if (nk > 6 && wi % nk == 4) {
            for (int j = 0; j < 4; j++) t[j] = c10_sbox[t[j]];
        }
        const unsigned char *back = a->rk[(wi-nk)/4] + ((wi-nk)%4)*4;
        for (int j = 0; j < 4; j++) a->rk[i][k*4+j] = (unsigned char)(back[j] ^ t[j]);
    }
}
static void c10_aes_enc(const c10_aes *a, const unsigned char in[16], unsigned char out[16]) {
    static const int sh[16] = {0,5,10,15,4,9,14,3,8,13,2,7,12,1,6,11};
    unsigned char s[16]; memcpy(s, in, 16);
    for (int k = 0; k < 16; k++) s[k] ^= a->rk[0][k];
    for (int r = 1; r <= a->rounds; r++) {
        unsigned char t[16];
        for (int k = 0; k < 16; k++) t[k] = c10_sbox[s[sh[k]]];
        memcpy(s, t, 16);
        if (r != a->rounds) for (int c = 0; c < 4; c++) {
            unsigned char *p = s + 4*c;
            unsigned char x = p[0]^p[1]^p[2]^p[3], y = p[0];
            p[0] ^= x ^ c10_xtime((unsigned char)(y^p[1]));
            p[1] ^= x ^ c10_xtime((unsigned char)(p[1]^p[2]));
            p[2] ^= x ^ c10_xtime((unsigned char)(p[2]^p[3]));
            p[3] ^= x ^ c10_xtime((unsigned char)(p[3]^y));
        }
        for (int k = 0; k < 16; k++) s[k] ^= a->rk[r][k];
    }
    memcpy(out, s, 16);
}
static void c10_aes_dec(const c10_aes *a, const unsigned char in[16], unsigned char out[16]) {
    static const int ish[16] = {0,13,10,7,4,1,14,11,8,5,2,15,12,9,6,3};
    unsigned char s[16]; memcpy(s, in, 16);
    for (int k = 0; k < 16; k++) s[k] ^= a->rk[a->rounds][k];
    for (int r = a->rounds - 1; r >= 0; r--) {
        unsigned char t[16];
        for (int k = 0; k < 16; k++) t[k] = c10_inv_sbox[s[ish[k]]];
        memcpy(s, t, 16);
        for (int k = 0; k < 16; k++) s[k] ^= a->rk[r][k];
        if (r > 0) for (int c = 0; c < 4; c++) {
            unsigned char *p = s + 4*c;
            unsigned char a0=p[0],a1=p[1],a2=p[2],a3=p[3];
            p[0] = (unsigned char)(c10_gfmul(a0,14) ^ c10_gfmul(a1,11) ^ c10_gfmul(a2,13) ^ c10_gfmul(a3,9));
            p[1] = (unsigned char)(c10_gfmul(a0,9)  ^ c10_gfmul(a1,14) ^ c10_gfmul(a2,11) ^ c10_gfmul(a3,13));
            p[2] = (unsigned char)(c10_gfmul(a0,13) ^ c10_gfmul(a1,9)  ^ c10_gfmul(a2,14) ^ c10_gfmul(a3,11));
            p[3] = (unsigned char)(c10_gfmul(a0,11) ^ c10_gfmul(a1,13) ^ c10_gfmul(a2,9)  ^ c10_gfmul(a3,14));
        }
    }
    memcpy(out, s, 16);
}
static void c10_xor16(unsigned char *d, const unsigned char *s) {
    for (int i = 0; i < 16; i++) d[i] ^= s[i];
}
static void c10_ctr_inc(unsigned char ctr[16]) {
    for (int i = 15; i >= 0; i--) if (++ctr[i]) break;
}

/* ------------------------------ DES / 3DES ------------------------------- */
/* EdenOS-original implementation of FIPS 46-3 (the published DES algorithm).
 * Sources: FIPS 46-3 / NIST SP 800-20; SDK CommonCryptor.h for the algorithm
 * ids and key sizes.  No Apple source was read or compiled. */
typedef struct { uint64_t sk[16]; } c10_des;

static const unsigned char c10_ip[64] = {
58,50,42,34,26,18,10,2,60,52,44,36,28,20,12,4,
62,54,46,38,30,22,14,6,64,56,48,40,32,24,16,8,
57,49,41,33,25,17,9,1,59,51,43,35,27,19,11,3,
61,53,45,37,29,21,13,5,63,55,47,39,31,23,15,7};
static const unsigned char c10_fp[64] = {
40,8,48,16,56,24,64,32,39,7,47,15,55,23,63,31,
38,6,46,14,54,22,62,30,37,5,45,13,53,21,61,29,
36,4,44,12,52,20,60,28,35,3,43,11,51,19,59,27,
34,2,42,10,50,18,58,26,33,1,41,9,49,17,57,25};
static const unsigned char c10_pc1[56] = {
57,49,41,33,25,17,9,1,58,50,42,34,26,18,
10,2,59,51,43,35,27,19,11,3,60,52,44,36,
63,55,47,39,31,23,15,7,62,54,46,38,30,22,
14,6,61,53,45,37,29,21,13,5,28,20,12,4};
static const unsigned char c10_pc2[48] = {
14,17,11,24,1,5,3,28,15,6,21,10,23,19,12,4,
26,8,16,7,27,20,13,2,41,52,31,37,47,55,30,40,
51,45,33,48,44,49,39,56,34,53,46,42,50,36,29,32};
static const unsigned char c10_ep[48] = {
32,1,2,3,4,5,4,5,6,7,8,9,8,9,10,11,12,13,
12,13,14,15,16,17,16,17,18,19,20,21,20,21,22,23,24,25,
24,25,26,27,28,29,28,29,30,31,32,1};
static const unsigned char c10_pp[32] = {
16,7,20,21,29,12,28,17,1,15,23,26,5,18,31,10,
2,8,24,14,32,27,3,9,19,13,30,6,22,11,4,25};
static const unsigned char c10_sh[16] = {1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1};
static const unsigned char c10_des_sbox[8][64] = {
{14,4,13,1,2,15,11,8,3,10,6,12,5,9,0,7,
 0,15,7,4,14,2,13,1,10,6,12,11,9,5,3,8,
 4,1,14,8,13,6,2,11,15,12,9,7,3,10,5,0,
 15,12,8,2,4,9,1,7,5,11,3,14,10,0,6,13},
{15,1,8,14,6,11,3,4,9,7,2,13,12,0,5,10,
 3,13,4,7,15,2,8,14,12,0,1,10,6,9,11,5,
 0,14,7,11,10,4,13,1,5,8,12,6,9,3,2,15,
 13,8,10,1,3,15,4,2,11,6,7,12,0,5,14,9},
{10,0,9,14,6,3,15,5,1,13,12,7,11,4,2,8,
 13,7,0,9,3,4,6,10,2,8,5,14,12,11,15,1,
 13,6,4,9,8,15,3,0,11,1,2,12,5,10,14,7,
 1,10,13,0,6,9,8,7,4,15,14,3,11,5,2,12},
{7,13,14,3,0,6,9,10,1,2,8,5,11,12,4,15,
 13,8,11,5,6,15,0,3,4,7,2,12,1,10,14,9,
 10,6,9,0,12,11,7,13,15,1,3,14,5,2,8,4,
 3,15,0,6,10,1,13,8,9,4,5,11,12,7,2,14},
{2,12,4,1,7,10,11,6,8,5,3,15,13,0,14,9,
 14,11,2,12,4,7,13,1,5,0,15,10,3,9,8,6,
 4,2,1,11,10,13,7,8,15,9,12,5,6,3,0,14,
 11,8,12,7,1,14,2,13,6,15,0,9,10,4,5,3},
{12,1,10,15,9,2,6,8,0,13,3,4,14,7,5,11,
 10,15,4,2,7,12,9,5,6,1,13,14,0,11,3,8,
 9,14,15,5,2,8,12,3,7,0,4,10,1,13,11,6,
 4,3,2,12,9,5,15,10,11,14,1,7,6,0,8,13},
{4,11,2,14,15,0,8,13,3,12,9,7,5,10,6,1,
 13,0,11,7,4,9,1,10,14,3,5,12,2,15,8,6,
 1,4,11,13,12,3,7,14,10,15,6,8,0,5,9,2,
 6,11,13,8,1,4,10,7,9,5,0,15,14,2,3,12},
{13,2,8,4,6,15,11,1,10,9,3,14,5,0,12,7,
 1,15,13,8,10,3,7,4,12,5,6,11,0,14,9,2,
 7,11,4,1,9,12,14,2,0,6,10,13,15,3,5,8,
 2,1,14,7,4,10,8,13,15,12,9,0,3,5,6,11}};

static uint64_t c10_perm(uint64_t v, const unsigned char *t, int inbits, int outbits) {
    uint64_t r = 0;
    for (int i = 0; i < outbits; i++) r = (r << 1) | ((v >> (inbits - t[i])) & 1ULL);
    return r;
}
static uint64_t c10_load64(const unsigned char *p) {
    uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v;
}
static void c10_store64(unsigned char *p, uint64_t v) {
    for (int i = 7; i >= 0; i--) { p[i] = (unsigned char)v; v >>= 8; }
}
static void c10_des_setkey(c10_des *d, const unsigned char *key) {
    uint64_t k56 = c10_perm(c10_load64(key), c10_pc1, 64, 56);
    uint32_t c = (uint32_t)(k56 >> 28), e = (uint32_t)(k56 & 0x0fffffffU);
    for (int i = 0; i < 16; i++) {
        unsigned s = c10_sh[i];
        c = ((c << s) | (c >> (28 - s))) & 0x0fffffffU;
        e = ((e << s) | (e >> (28 - s))) & 0x0fffffffU;
        d->sk[i] = c10_perm(((uint64_t)c << 28) | e, c10_pc2, 56, 48);
    }
}
static uint32_t c10_des_f(uint32_t r, uint64_t k) {
    uint64_t x = c10_perm(r, c10_ep, 32, 48) ^ k;
    uint32_t s = 0;
    for (int j = 0; j < 8; j++) {
        unsigned idx = (unsigned)((x >> (42 - 6*j)) & 0x3fU);
        unsigned row = ((idx & 0x20U) >> 4) | (idx & 1U);
        unsigned col = (idx >> 1) & 0xfU;
        s = (s << 4) | c10_des_sbox[j][row*16 + col];
    }
    return (uint32_t)c10_perm(s, c10_pp, 32, 32);
}
static uint64_t c10_des_crypt(const c10_des *d, uint64_t b, int dec) {
    uint64_t ip = c10_perm(b, c10_ip, 64, 64);
    uint32_t l = (uint32_t)(ip >> 32), r = (uint32_t)ip;
    for (int i = 0; i < 16; i++) {
        uint32_t t = r;
        r = l ^ c10_des_f(r, d->sk[dec ? 15 - i : i]);
        l = t;
    }
    return c10_perm(((uint64_t)r << 32) | l, c10_fp, 64, 64);
}
static uint64_t c10_3des_crypt(const c10_des *k, uint64_t b, int dec) {
    if (dec) return c10_des_crypt(&k[0], c10_des_crypt(&k[1],
                    c10_des_crypt(&k[2], b, 1), 0), 1);
    return c10_des_crypt(&k[2], c10_des_crypt(&k[1],
                    c10_des_crypt(&k[0], b, 0), 1), 0);
}

/* DES key utilities: SDK Private/CommonCrypto/CommonCryptorSPI.h.  The weak
 * key set below is the host-probed list (14 keys: 4 weak + 10 semi-weak;
 * Apple does not flag the 01F1/F101 semi-weak pair).  Odd parity means each
 * byte has an odd number of 1 bits (FIPS 46-3). */
static int c10_des_weak(const unsigned char *k) {
    static const unsigned char weak[14][8] = {
        {0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01},
        {0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe},
        {0xe0,0xe0,0xe0,0xe0,0xf1,0xf1,0xf1,0xf1},
        {0x1f,0x1f,0x1f,0x1f,0x0e,0x0e,0x0e,0x0e},
        {0x01,0x1f,0x01,0x1f,0x01,0x0e,0x01,0x0e},
        {0x1f,0x01,0x1f,0x01,0x0e,0x01,0x0e,0x01},
        {0xe0,0xfe,0xe0,0xfe,0xf1,0xfe,0xf1,0xfe},
        {0xfe,0xe0,0xfe,0xe0,0xfe,0xf1,0xfe,0xf1},
        {0x01,0xe0,0x01,0xe0,0x01,0xf1,0x01,0xf1},
        {0xe0,0x01,0xe0,0x01,0xf1,0x01,0xf1,0x01},
        {0x1f,0xe0,0x1f,0xe0,0x0e,0xf1,0x0e,0xf1},
        {0xe0,0x1f,0xe0,0x1f,0xf1,0x0e,0xf1,0x0e},
        {0x1f,0xfe,0x1f,0xfe,0x0e,0xfe,0x0e,0xfe},
        {0xfe,0x1f,0xfe,0x1f,0xfe,0x0e,0xfe,0x0e}
    };
    for (size_t i = 0; i < 14; i++)
        if (memcmp(k, weak[i], 8) == 0) return 1;
    return 0;
}
CCCryptorStatus CCDesIsWeakKey(void *key, size_t Length) {
    if (!key || Length != 8) return -1;
    return c10_des_weak((const unsigned char *)key) ? -1 : 0;
}
void CCDesSetOddParity(void *key, size_t Length) {
    unsigned char *p = key;
    if (!p) return;
    for (size_t i = 0; i < Length; i++) {
        unsigned v = p[i], bits = 0;
        while (v) { bits ^= v & 1; v >>= 1; }
        if (!(bits & 1)) p[i] = (unsigned char)(p[i] ^ 1);
    }
}

/* -------------------------------- RC4 ----------------------------------- */
typedef struct { unsigned char s[256]; unsigned i, j; } c10_rc4;
static void c10_rc4_init(c10_rc4 *r, const void *key, size_t klen) {
    const unsigned char *k = key;
    for (unsigned i = 0; i < 256; i++) r->s[i] = (unsigned char)i;
    r->i = r->j = 0;
    unsigned j = 0;
    for (unsigned i = 0; i < 256; i++) {
        j = (j + r->s[i] + k[i % klen]) & 255;
        unsigned char t = r->s[i]; r->s[i] = r->s[j]; r->s[j] = t;
    }
}
static void c10_rc4_crypt(c10_rc4 *r, const unsigned char *in,
                          unsigned char *out, size_t n) {
    for (size_t x = 0; x < n; x++) {
        r->i = (r->i + 1) & 255;
        r->j = (r->j + r->s[r->i]) & 255;
        unsigned char t = r->s[r->i]; r->s[r->i] = r->s[r->j]; r->s[r->j] = t;
        out[x] = (unsigned char)(in[x] ^ r->s[(r->s[r->i] + r->s[r->j]) & 255]);
    }
}

/* Legacy RC4 SPI: SDK Private/CommonCrypto/CommonCryptorSPI.h.  The context
 * is the classic 264-byte RC4_KEY layout (uint32 x,y then 256-byte S box).
 * The key schedule and PRGA are the published RC4 algorithm; known-answer
 * vectors are pinned in tools/tests/D3-hmac-probe.c.  This host's
 * libcommonCrypto no longer exports the two symbols, so there is no host
 * differential for them -- see the sprint-10 handoff.
 */
typedef struct { uint32_t x, y; unsigned char s[256]; } c10_rc4_spi;
_Static_assert(sizeof(c10_rc4_spi) == 264, "RC4 SPI context must be 264 bytes");
void CC_RC4_set_key(void *ctx, int len, const unsigned char *data) {
    c10_rc4_spi *r = (c10_rc4_spi *)ctx;
    if (!r) return;
    r->x = r->y = 0;
    for (unsigned i = 0; i < 256; i++) r->s[i] = (unsigned char)i;
    if (len <= 0 || !data) return;              /* empty key: identity S box */
    unsigned j = 0;
    for (unsigned i = 0; i < 256; i++) {
        j = (j + r->s[i] + data[i % (unsigned)len]) & 255;
        unsigned char t = r->s[i]; r->s[i] = r->s[j]; r->s[j] = t;
    }
}
void CC_RC4(void *ctx, unsigned long len, const unsigned char *indata,
            unsigned char *outdata) {
    c10_rc4_spi *r = (c10_rc4_spi *)ctx;
    if (!r) return;
    for (unsigned long x = 0; x < len; x++) {
        r->x = (r->x + 1) & 255;
        r->y = (r->y + r->s[r->x]) & 255;
        unsigned char t = r->s[r->x]; r->s[r->x] = r->s[r->y]; r->s[r->y] = t;
        outdata[x] = (unsigned char)(indata[x] ^
                     r->s[(r->s[r->x] + r->s[r->y]) & 255]);
    }
}

/* ------------------------------ cryptor --------------------------------- */
enum { c10_modeECB=1, c10_modeCBC=2, c10_modeCFB=3, c10_modeCTR=4,
       c10_modeOFB=7, c10_modeRC4=9, c10_modeCFB8=10, c10_modeGCM=11 };
enum { c10_padNone=0, c10_padPKCS7=1 };

struct c10_gcm;

struct _CCCryptor {
    uint32_t op, mode, padding, alg;
    c10_aes aes;
    c10_des des[3];
    struct d3_cast cast;
    struct d3_bf blowfish;
    c10_rc4 rc4;
    unsigned char iv[16];
    unsigned char chain[16];
    unsigned char buf[16];     /* partial input block / CFB8 keystream */
    unsigned char ks[16];      /* current keystream block */
    unsigned char key[512];    /* retained for CCCryptorReset of RC4 */
    size_t klen;
    size_t buflen, kspos;
    size_t total;
    struct c10_gcm *gcm;       /* GCM mode state, NULL for other modes */
};

/* NIST SP 800-38D GCM state.  The corecrypto context is opaque storage of the
 * size declared by our own Z7 GCM mode (712 bytes). */
struct c10_gcm {
    union { ccgcm_ctx align; unsigned char storage[712]; } u;
    const struct ccmode_gcm *mode;
    unsigned iv_set, iv_ever, aad, data, final_done, tag_done, finalize_done;
};

static size_t c10_blocksize(uint32_t alg) {
    return alg == 0 ? 16 : (alg == 1 || alg == 2 || alg == 3 || alg == 6 ? 8 : 1);
}
static int c10_valid_key(uint32_t alg, size_t klen) {
    switch (alg) {
    case 0: return klen == 16 || klen == 24 || klen == 32; /* AES */
    case 1: return klen == 8;                               /* DES */
    case 2: return klen == 24;                              /* 3DES */
    case 3: return klen >= 5 && klen <= 16;                 /* CAST */
    case 6: return klen >= 8 && klen <= 56;                 /* Blowfish */
    case 4: return klen >= 1 && klen <= 512;                /* RC4 */
    default: return 0;
    }
}
static void c10_block_enc(struct _CCCryptor *c, const unsigned char in[16],
                          unsigned char out[16]) {
    size_t bs = c10_blocksize(c->alg);
    if (c->alg == 0) c10_aes_enc(&c->aes, in, out);
    else if (c->alg == 1) c10_store64(out, c10_des_crypt(&c->des[0], c10_load64(in), 0));
    else if (c->alg == 2) c10_store64(out, c10_3des_crypt(c->des, c10_load64(in), 0));
    else if (c->alg == 3) d3_cast_crypt(&c->cast, in, out, 0);
    else if (c->alg == 6) d3_bf_crypt(&c->blowfish, in, out, 0);
    else memcpy(out, in, bs);
}
static void c10_block_dec(struct _CCCryptor *c, const unsigned char in[16],
                          unsigned char out[16]) {
    size_t bs = c10_blocksize(c->alg);
    if (c->alg == 0) c10_aes_dec(&c->aes, in, out);
    else if (c->alg == 1) c10_store64(out, c10_des_crypt(&c->des[0], c10_load64(in), 1));
    else if (c->alg == 2) c10_store64(out, c10_3des_crypt(c->des, c10_load64(in), 1));
    else if (c->alg == 3) d3_cast_crypt(&c->cast, in, out, 1);
    else if (c->alg == 6) d3_bf_crypt(&c->blowfish, in, out, 1);
    else memcpy(out, in, bs);
}
static struct _CCCryptor *c10_create(uint32_t op, uint32_t mode, uint32_t alg,
                                     uint32_t pad, const void *iv, const void *key,
                                     size_t klen, struct _CCCryptor **out) {
    if (out == NULL) return NULL;
    *out = NULL;
    if (op > 1 || !c10_valid_key(alg, klen) || key == NULL) return NULL;
    struct _CCCryptor *c = calloc(1, sizeof(*c));
    if (c == NULL) return NULL;
    c->op = op; c->mode = mode; c->padding = pad; c->alg = alg;
    c->klen = klen;
    memcpy(c->key, key, klen);
    size_t bs = c10_blocksize(alg);
    if (alg == 0) c10_aes_init(&c->aes, key, klen);
    else if (alg == 1) c10_des_setkey(&c->des[0], key);
    else if (alg == 2) for (int i = 0; i < 3; i++)
        c10_des_setkey(&c->des[i], (const unsigned char *)key + 8*i);
    else if (alg == 3) d3_cast_init(&c->cast, key, klen);
    else if (alg == 6) d3_bf_init(&c->blowfish, key, klen);
    else c10_rc4_init(&c->rc4, key, klen);
    if (iv && alg != 4) memcpy(c->iv, iv, bs);
    memcpy(c->chain, c->iv, bs);
    *out = c;
    return c;
}
int CCCryptorCreate(uint32_t op, uint32_t alg, uint32_t options,
                    const void *key, size_t keyLength, const void *iv,
                    struct _CCCryptor **ref) {
    if (ref == NULL) return c10_kCCParamError;
    /* The host ignores option bits other than ECB (2) and PKCS#7 (1). */
    struct _CCCryptor *c = c10_create(op, (options & 2) ? c10_modeECB : c10_modeCBC,
            alg, (options & 1) ? c10_padPKCS7 : c10_padNone, iv, key, keyLength, ref);
    return c ? c10_kCCSuccess : (!c10_valid_key(alg, keyLength) ? c10_kCCKeySizeError : c10_kCCParamError);
}
int CCCryptorCreateWithMode(uint32_t op, uint32_t mode, uint32_t alg, uint32_t pad,
                            const void *iv, const void *key, size_t keyLength,
                            const void *tweak, size_t tweakLength, int rounds,
                            uint32_t options, struct _CCCryptor **ref) {
    (void)tweak; (void)tweakLength; (void)rounds;
    /* Apple: mode options are "not currently in use" (SDK CommonCryptor.h);
     * the host accepts arbitrary values, so do not reject them here. */
    (void)options;
    if (ref == NULL) return c10_kCCParamError;
    if (mode == c10_modeGCM) {
        if (alg != 0 || pad != 0) return c10_kCCParamError;
        struct _CCCryptor *c = c10_create(op, mode, alg, pad, iv, key, keyLength, ref);
        if (c == NULL)
            return !c10_valid_key(alg, keyLength) ? c10_kCCKeySizeError : c10_kCCParamError;
        c->gcm = calloc(1, sizeof *c->gcm);
        if (c->gcm == NULL) { free(c); *ref = NULL; return c10_kCCMemoryFailure; }
        c->gcm->mode = op ? ccaes_gcm_decrypt_mode() : ccaes_gcm_encrypt_mode();
        if (ccgcm_init(c->gcm->mode, (ccgcm_ctx *)c->gcm->u.storage, keyLength, key) != 0) {
            free(c->gcm); c->gcm = NULL; free(c); *ref = NULL;
            return c10_kCCParamError;
        }
        return c10_kCCSuccess;
    }
    if (mode != c10_modeECB && mode != c10_modeCBC && mode != c10_modeCFB &&
        mode != c10_modeCTR && mode != c10_modeOFB && mode != c10_modeRC4 &&
        mode != c10_modeCFB8)
        return c10_kCCUnimplemented;
    if (pad > 1) return c10_kCCParamError;
    struct _CCCryptor *c = c10_create(op, mode, alg, pad, iv, key, keyLength, ref);
    return c ? c10_kCCSuccess : (!c10_valid_key(alg, keyLength) ? c10_kCCKeySizeError : c10_kCCParamError);
}
int CCCryptorRelease(struct _CCCryptor *ref) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->gcm) {
        memset(ref->gcm->u.storage, 0, sizeof ref->gcm->u.storage);
        free(ref->gcm);
    }
    memset(ref, 0, sizeof(*ref)); free(ref); return c10_kCCSuccess;
}
int CCCryptorReset(struct _CCCryptor *ref, const void *iv) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode == c10_modeGCM) {
        if (ref->gcm == NULL) return c10_kCCParamError;
        unsigned ever = ref->gcm->iv_ever;
        const struct ccmode_gcm *mode = ref->gcm->mode;
        memset(ref->gcm, 0, sizeof *ref->gcm);
        ref->gcm->mode = mode;
        ref->gcm->iv_ever = ever;
        if (ccgcm_init(mode, (ccgcm_ctx *)ref->gcm->u.storage, ref->klen, ref->key) != 0)
            return c10_kCCParamError;
        return c10_kCCSuccess;
    }
    size_t bs = c10_blocksize(ref->alg);
    if (iv && ref->alg != 4) memcpy(ref->iv, iv, bs);
    memcpy(ref->chain, ref->iv, bs);
    ref->buflen = 0; ref->kspos = 0; ref->total = 0;
    if (ref->alg == 4) c10_rc4_init(&ref->rc4, ref->key, ref->klen);
    return c10_kCCSuccess;
}
/* SDK CommonCryptorSPI.h: deprecated spelling, same ABI and behavior. */
CCCryptorStatus CCCryptorReset_binary_compatibility(CCCryptorRef ref, const void *iv) {
    return CCCryptorReset(ref, iv);
}
size_t CCCryptorGetOutputLength(struct _CCCryptor *ref, size_t inlen, int final) {
    if (ref == NULL) return 0;
    if (ref->alg == 4 || ref->mode == c10_modeGCM || ref->mode == c10_modeCTR ||
        ref->mode == c10_modeCFB ||
        ref->mode == c10_modeCFB8 || ref->mode == c10_modeOFB)
        return inlen;
    size_t bs = c10_blocksize(ref->alg);
    size_t n = (inlen / bs) * bs;
    if (final && ref->padding == c10_padPKCS7) n += bs;
    return n;
}
int CCCryptorUpdate(struct _CCCryptor *ref, const void *vin, size_t inlen,
                    void *vout, size_t outavail, size_t *moved) {
    const unsigned char *in = vin; unsigned char *out = vout;
    size_t written = 0;
    if (moved) *moved = 0;
    if (ref == NULL || (inlen && in == NULL)) return c10_kCCParamError;
    if (ref->mode == c10_modeGCM) {
        if (ref->gcm == NULL) return c10_kCCParamError;
        if (!ref->gcm->iv_set)
            return ref->gcm->iv_ever ? c10_kCCUnspecifiedError : c10_kCCCallSequenceError;
        if (ref->gcm->final_done || ref->gcm->tag_done || ref->gcm->finalize_done)
            return c10_kCCUnspecifiedError;
        if (outavail < inlen) { if (moved) *moved = inlen; return c10_kCCBufferTooSmall; }
        if (ccgcm_update(ref->gcm->mode, (ccgcm_ctx *)ref->gcm->u.storage,
                         inlen, vin, vout) != 0)
            return c10_kCCUnspecifiedError;
        ref->gcm->data = 1;
        if (moved) *moved = inlen;
        return c10_kCCSuccess;
    }
    size_t bs = c10_blocksize(ref->alg);
    if (bs == 1) { /* RC4 stream */
        if (outavail < inlen) { if (moved) *moved = inlen; return c10_kCCBufferTooSmall; }
        c10_rc4_crypt(&ref->rc4, in, out, inlen);
        ref->total += inlen;
        if (moved) *moved = inlen;
        return c10_kCCSuccess;
    }
    if (ref->mode == c10_modeCTR || ref->mode == c10_modeCFB || ref->mode == c10_modeOFB) {
        if (outavail < inlen) { if (moved) *moved = inlen; return c10_kCCBufferTooSmall; }
        size_t i = 0;
        while (i < inlen) {
            if (ref->kspos == 0) {
                c10_block_enc(ref, ref->chain, ref->ks);
                if (ref->mode == c10_modeCTR) c10_ctr_inc(ref->chain); /* big-endian counter */
                else if (ref->mode == c10_modeOFB) memcpy(ref->chain, ref->ks, bs);
            }
            size_t n = inlen - i;
            if (n > bs - ref->kspos) n = bs - ref->kspos;
            for (size_t j = 0; j < n; j++) {
                unsigned char c = (unsigned char)(in[i+j] ^ ref->ks[ref->kspos+j]);
                out[i+j] = c;
                if (ref->mode == c10_modeCFB) ref->chain[ref->kspos+j] = ref->op == 0 ? c : in[i+j];
            }
            ref->kspos = (ref->kspos + n) % bs;
            i += n;
        }
        ref->total += inlen;
        if (moved) *moved = inlen;
        return c10_kCCSuccess;
    }
    if (ref->mode == c10_modeCFB8) {
        if (outavail < inlen) { if (moved) *moved = inlen; return c10_kCCBufferTooSmall; }
        for (size_t i = 0; i < inlen; i++) {
            /* CFB8 shifts the feedback register by one byte per byte of data,
             * not once per cipher block (NIST SP 800-38A section 6.3). */
            c10_block_enc(ref, ref->chain, ref->ks);
            unsigned char c = (unsigned char)(in[i] ^ ref->ks[0]);
            out[i] = c;
            memmove(ref->chain, ref->chain + 1, bs - 1);
            ref->chain[bs-1] = c; /* CFB feedback is always the ciphertext */
            ref->kspos = 0;
        }
        ref->total += inlen;
        if (moved) *moved = inlen;
        return c10_kCCSuccess;
    }
    /* ECB / CBC block modes, with PKCS#7 holdback on decrypt. */
    size_t hold = (ref->padding == c10_padPKCS7 && ref->op == 1) ? bs : 0;
    size_t avail = ref->buflen + inlen;
    size_t blocks = avail / bs;
    if (hold && blocks) blocks--;
    size_t need = blocks * bs;
    if (outavail < need) { if (moved) *moved = need; return c10_kCCBufferTooSmall; }
    size_t pos = 0;
    while (blocks--) {
        size_t take = bs - ref->buflen;
        if (take > inlen - pos) take = inlen - pos;
        memcpy(ref->buf + ref->buflen, in + pos, take);
        ref->buflen += take; pos += take;
        if (ref->buflen < bs) break;
        unsigned char r[16];
        if (ref->mode == c10_modeECB) {
            if (ref->op == 0) c10_block_enc(ref, ref->buf, r);
            else c10_block_dec(ref, ref->buf, r);
        } else {
            if (ref->op == 0) {
                c10_xor16(ref->buf, ref->chain);
                c10_block_enc(ref, ref->buf, r);
                memcpy(ref->chain, r, bs);
            } else {
                c10_block_dec(ref, ref->buf, r);
                for (size_t j = 0; j < bs; j++) r[j] ^= ref->chain[j];
                memcpy(ref->chain, ref->buf, bs);
            }
        }
        memcpy(out + written, r, bs); written += bs;
        ref->buflen = 0; ref->total += bs;
    }
    if (pos < inlen) {
        size_t rem = inlen - pos;
        memcpy(ref->buf + ref->buflen, in + pos, rem);
        ref->buflen += rem;
    }
    if (moved) *moved = written;
    return c10_kCCSuccess;
}
int CCCryptorFinal(struct _CCCryptor *ref, void *vout, size_t outavail, size_t *moved) {
    unsigned char *out = vout;
    if (moved) *moved = 0;
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode == c10_modeGCM) {
        if (ref->gcm) ref->gcm->final_done = 1;
        return c10_kCCSuccess;
    }
    size_t bs = c10_blocksize(ref->alg);
    if (bs == 1 || ref->mode == c10_modeCTR || ref->mode == c10_modeCFB ||
        ref->mode == c10_modeCFB8 || ref->mode == c10_modeOFB) {
        return c10_kCCSuccess;
    }
    if (outavail < bs) return c10_kCCBufferTooSmall;
    if (ref->padding == c10_padNone) {
        if (ref->buflen) return c10_kCCAlignmentError;
        return c10_kCCSuccess;
    }
    unsigned char blk[16], r[16];
    memcpy(blk, ref->buf, bs);
    if (ref->op == 0) {
        unsigned char pad = (unsigned char)(bs - ref->buflen);
        memset(blk + ref->buflen, pad, bs - ref->buflen);
    }
    if (ref->mode == c10_modeECB) {
        if (ref->op == 0) c10_block_enc(ref, blk, r); else c10_block_dec(ref, blk, r);
    } else if (ref->op == 0) {
        for (size_t j = 0; j < bs; j++) blk[j] ^= ref->chain[j];
        c10_block_enc(ref, blk, r);
    } else {
        c10_block_dec(ref, blk, r);
        for (size_t j = 0; j < bs; j++) r[j] ^= ref->chain[j];
    }
    size_t n = bs;
    if (ref->op == 1) {
        unsigned char p = r[bs-1];
        if (p >= 1 && p <= bs) {
            int ok = 1;
            for (unsigned i = 0; i < p; i++) if (r[bs-1-i] != p) { ok = 0; break; }
            if (ok) n = bs - p;
        }
    }
    memcpy(out, r, n);
    if (moved) *moved = n;
    return c10_kCCSuccess;
}
int CCCrypt(uint32_t op, uint32_t alg, uint32_t options, const void *key, size_t klen,
            const void *iv, const void *dataIn, size_t inlen, void *dataOut,
            size_t outavail, size_t *moved) {
    struct _CCCryptor *c = NULL;
    if (moved == NULL) return c10_kCCParamError;
    if (!c10_valid_key(alg, klen)) return c10_kCCKeySizeError;
    int rc = CCCryptorCreate(op, alg, options, key, klen, iv, &c);
    if (rc != c10_kCCSuccess) return rc;
    size_t need = CCCryptorGetOutputLength(c, inlen, 1);
    if (outavail < need) {
        *moved = need; CCCryptorRelease(c); return c10_kCCBufferTooSmall;
    }
    size_t m1 = 0, m2 = 0;
    rc = CCCryptorUpdate(c, dataIn, inlen, dataOut, outavail, &m1);
    if (rc == c10_kCCSuccess) rc = CCCryptorFinal(c, (unsigned char*)dataOut + m1, outavail - m1, &m2);
    *moved = m1 + m2;
    CCCryptorRelease(c);
    return rc;
}

/* --------------------- cryptor SPI: IV, data blocks ---------------------- */
int CCCryptorGetIV(struct _CCCryptor *ref, void *iv) {
    if (ref == NULL) return c10_kCCParamError;
    /* The host crashes on a NULL iv or an ECB ref; report an error instead. */
    if (iv == NULL || ref->mode == c10_modeECB) return c10_kCCParamError;
    if (ref->mode == c10_modeGCM || ref->alg == 4 || ref->mode == c10_modeCTR ||
        ref->mode == c10_modeCFB || ref->mode == c10_modeOFB || ref->mode == c10_modeCFB8)
        return c10_kCCParamError;
    memcpy(iv, ref->chain, c10_blocksize(ref->alg));
    return c10_kCCSuccess;
}

static int c10_block_ready(struct _CCCryptor *ref, const void *iv, size_t inlen) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode == c10_modeGCM || ref->alg == 4 || ref->mode == c10_modeCTR ||
        ref->mode == c10_modeCFB || ref->mode == c10_modeOFB || ref->mode == c10_modeCFB8)
        return c10_kCCParamError;
    /* Only XTS consumes a per-call tweak; the host crashes or errors here. */
    if (iv != NULL) return c10_kCCParamError;
    if (inlen % c10_blocksize(ref->alg)) return c10_kCCParamError;
    return c10_kCCSuccess;
}

int CCCryptorEncryptDataBlock(struct _CCCryptor *ref, const void *iv,
                             const void *dataIn, size_t dataInLength, void *dataOut) {
    int rc = c10_block_ready(ref, iv, dataInLength);
    if (rc) return rc;
    if (dataInLength && (dataIn == NULL || dataOut == NULL)) return c10_kCCParamError;
    size_t bs = c10_blocksize(ref->alg);
    for (size_t off = 0; off < dataInLength; off += bs) {
        const unsigned char *p = (const unsigned char *)dataIn + off;
        unsigned char *q = (unsigned char *)dataOut + off;
        if (ref->mode == c10_modeECB) {
            c10_block_enc(ref, p, q);
        } else {
            unsigned char x[16];
            for (size_t j = 0; j < bs; j++) x[j] = (unsigned char)(p[j] ^ ref->chain[j]);
            c10_block_enc(ref, x, q);
            memcpy(ref->chain, q, bs);
        }
        ref->total += bs;
    }
    return c10_kCCSuccess;
}

int CCCryptorDecryptDataBlock(struct _CCCryptor *ref, const void *iv,
                             const void *dataIn, size_t dataInLength, void *dataOut) {
    int rc = c10_block_ready(ref, iv, dataInLength);
    if (rc) return rc;
    if (dataInLength && (dataIn == NULL || dataOut == NULL)) return c10_kCCParamError;
    size_t bs = c10_blocksize(ref->alg);
    for (size_t off = 0; off < dataInLength; off += bs) {
        const unsigned char *p = (const unsigned char *)dataIn + off;
        unsigned char *q = (unsigned char *)dataOut + off;
        if (ref->mode == c10_modeECB) {
            c10_block_dec(ref, p, q);
        } else {
            unsigned char x[16];
            c10_block_dec(ref, p, x);
            for (size_t j = 0; j < bs; j++) q[j] = (unsigned char)(x[j] ^ ref->chain[j]);
            memcpy(ref->chain, p, bs);
        }
        ref->total += bs;
    }
    return c10_kCCSuccess;
}

/* The caller-supplied memory is not needed: our cryptor is self-contained.
 * The host reports 16 bytes consumed, so keep that contract. */
int CCCryptorCreateFromData(uint32_t op, uint32_t alg, uint32_t options,
                            const void *key, size_t keyLength, const void *iv,
                            const void *data, size_t dataLength,
                            struct _CCCryptor **ref, size_t *dataUsed) {
    if (dataUsed) *dataUsed = 16;
    if (ref == NULL) return c10_kCCParamError;
    if (data == NULL || dataLength < 16) return c10_kCCBufferTooSmall;
    return CCCryptorCreate(op, alg, options, key, keyLength, iv, ref);
}

int CCCryptorCreateFromDataWithMode(uint32_t op, uint32_t mode, uint32_t alg,
                                    uint32_t pad, const void *iv, const void *key,
                                    size_t keyLength, const void *tweak,
                                    size_t tweakLength, int rounds,
                                    uint32_t options, const void *data,
                                    size_t dataLength, struct _CCCryptor **ref,
                                    size_t *dataUsed) {
    if (dataUsed) *dataUsed = 16;
    if (ref == NULL) return c10_kCCParamError;
    if (data == NULL || dataLength < 16) return c10_kCCBufferTooSmall;
    return CCCryptorCreateWithMode(op, mode, alg, pad, iv, key, keyLength,
                                   tweak, tweakLength, rounds, options, ref);
}

/* ------------------------------ GCM SPI --------------------------------- */
extern int z7_gcm_finalize_no_verify(ccgcm_ctx *ctx, size_t tag_nbytes, void *tag);

static int c10_gcm_ready(struct _CCCryptor *ref) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode != c10_modeGCM || ref->gcm == NULL) return c10_kCCParamError;
    return c10_kCCSuccess;
}
static ccgcm_ctx *c10_gcm_ctx(struct _CCCryptor *ref) {
    return (ccgcm_ctx *)ref->gcm->u.storage;
}
static int c10_gcm_sealed(struct _CCCryptor *ref) {
    return ref->gcm->final_done || ref->gcm->tag_done || ref->gcm->finalize_done;
}

static int c10_gcm_add_aad(struct _CCCryptor *ref, const void *data, size_t len,
                           int via_parameter) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (!ref->gcm->iv_set)
        return via_parameter ? c10_kCCCallSequenceError : c10_kCCUnspecifiedError;
    if (c10_gcm_sealed(ref)) return c10_kCCUnspecifiedError;
    if (len && data == NULL) return c10_kCCParamError;
    if (ccgcm_aad(ref->gcm->mode, c10_gcm_ctx(ref), len, data) != 0)
        return c10_kCCUnspecifiedError;
    ref->gcm->aad = 1;
    return c10_kCCSuccess;
}

int CCCryptorGCMAddIV(struct _CCCryptor *ref, const void *iv, size_t ivLen) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (iv == NULL || c10_gcm_sealed(ref)) return c10_kCCParamError;
    if (ref->gcm->aad || ref->gcm->data) return c10_kCCUnspecifiedError;
    /* Deprecated API: each call GHASHes its own padded chunk (host probe). */
    if (ccgcm_set_iv_legacy(ref->gcm->mode, c10_gcm_ctx(ref), ivLen, iv) != 0)
        return c10_kCCParamError;
    ref->gcm->iv_set = ref->gcm->iv_ever = 1;
    return c10_kCCSuccess;
}

int CCCryptorGCMSetIV(struct _CCCryptor *ref, const void *iv, size_t ivLen) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (iv == NULL || ivLen < 12 || ivLen > 16) return c10_kCCParamError;
    if (ref->gcm->iv_set || ref->gcm->aad || ref->gcm->data || c10_gcm_sealed(ref))
        return c10_kCCUnspecifiedError;
    if (ccgcm_set_iv(ref->gcm->mode, c10_gcm_ctx(ref), ivLen, iv) != 0)
        return c10_kCCParamError;
    ref->gcm->iv_set = ref->gcm->iv_ever = 1;
    return c10_kCCSuccess;
}

int CCCryptorGCMAddAAD(struct _CCCryptor *ref, const void *aData, size_t aDataLen) {
    return c10_gcm_add_aad(ref, aData, aDataLen, 0);
}
int CCCryptorGCMaddAAD(struct _CCCryptor *ref, const void *aData, size_t aDataLen) {
    return c10_gcm_add_aad(ref, aData, aDataLen, 0);
}
int CCCryptorGCMAddADD(struct _CCCryptor *ref, const void *aData, size_t aDataLen) {
    return c10_gcm_add_aad(ref, aData, aDataLen, 0);
}

static int c10_gcm_crypt(struct _CCCryptor *ref, const void *dataIn,
                         size_t dataInLength, void *dataOut) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (!ref->gcm->iv_set)
        return ref->gcm->iv_ever ? c10_kCCUnspecifiedError : c10_kCCCallSequenceError;
    if (c10_gcm_sealed(ref)) return c10_kCCUnspecifiedError;
    if (dataInLength && (dataIn == NULL || dataOut == NULL)) return c10_kCCParamError;
    if (ccgcm_update(ref->gcm->mode, c10_gcm_ctx(ref), dataInLength, dataIn, dataOut) != 0)
        return c10_kCCUnspecifiedError;
    ref->gcm->data = 1;
    return c10_kCCSuccess;
}
int CCCryptorGCMEncrypt(struct _CCCryptor *ref, const void *dataIn,
                        size_t dataInLength, void *dataOut) {
    return c10_gcm_crypt(ref, dataIn, dataInLength, dataOut);
}
int CCCryptorGCMDecrypt(struct _CCCryptor *ref, const void *dataIn,
                        size_t dataInLength, void *dataOut) {
    return c10_gcm_crypt(ref, dataIn, dataInLength, dataOut);
}

int CCCryptorGCMFinal(struct _CCCryptor *ref, void *tagOut, size_t *tagLength) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (tagLength == NULL) return c10_kCCParamError;
    size_t n = *tagLength > 16 ? 16 : *tagLength;
    if (n && tagOut == NULL) return c10_kCCParamError;
    if (ref->gcm->tag_done || ref->gcm->finalize_done) return c10_kCCSuccess;
    if (!ref->gcm->iv_set)
        return ref->gcm->iv_ever ? c10_kCCUnspecifiedError : c10_kCCCallSequenceError;
    unsigned char dummy;
    if (z7_gcm_finalize_no_verify(c10_gcm_ctx(ref), n, n ? tagOut : &dummy) != 0)
        return c10_kCCUnspecifiedError;
    ref->gcm->tag_done = 1;
    return c10_kCCSuccess;
}

int CCCryptorGCMFinalize(struct _CCCryptor *ref, void *tag, size_t tagLength) {
    int rc = c10_gcm_ready(ref);
    if (rc) return rc;
    if (tag == NULL || tagLength == 0) return c10_kCCParamError;
    if (ref->gcm->finalize_done) return c10_kCCUnspecifiedError;
    if (ref->gcm->final_done || ref->gcm->tag_done) return c10_kCCUnspecifiedError;
    if (!ref->gcm->iv_set)
        return ref->gcm->iv_ever ? c10_kCCUnspecifiedError : c10_kCCCallSequenceError;
    size_t n = tagLength > 16 ? 16 : tagLength;
    int r = ccgcm_finalize(ref->gcm->mode, c10_gcm_ctx(ref), n, tag);
    ref->gcm->finalize_done = 1;
    return r == 0 ? c10_kCCSuccess : c10_kCCUnspecifiedError;
}

int CCCryptorGCMReset(struct _CCCryptor *ref) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode != c10_modeGCM || ref->gcm == NULL) return c10_kCCUnspecifiedError;
    unsigned ever = ref->gcm->iv_ever;
    const struct ccmode_gcm *mode = ref->gcm->mode;
    memset(ref->gcm, 0, sizeof *ref->gcm);
    ref->gcm->mode = mode;
    ref->gcm->iv_ever = ever;
    if (ccgcm_init(mode, c10_gcm_ctx(ref), ref->klen, ref->key) != 0)
        return c10_kCCParamError;
    return c10_kCCSuccess;
}

int CCCryptorAddParameter(struct _CCCryptor *ref, uint32_t parameter,
                          const void *data, size_t dataSize) {
    if (ref == NULL) return c10_kCCParamError;
    if (ref->mode != c10_modeGCM || ref->gcm == NULL) return c10_kCCUnimplemented;
    switch (parameter) {
    case 0: /* kCCParameterIV */
        if (ref->gcm->iv_set || ref->gcm->aad || ref->gcm->data || c10_gcm_sealed(ref))
            return c10_kCCParamError;
        if (data == NULL) return c10_kCCParamError; /* host accepts NULL but misbehaves */
        if (ccgcm_set_iv(ref->gcm->mode, c10_gcm_ctx(ref), dataSize, data) != 0)
            return c10_kCCParamError;
        ref->gcm->iv_set = ref->gcm->iv_ever = 1;
        return c10_kCCSuccess;
    case 1: /* kCCParameterAuthData */
        return c10_gcm_add_aad(ref, data, dataSize, 1);
    case 2: /* kCCMacSize */
    case 3: /* kCCDataSize */
        return c10_kCCUnimplemented;
    default:
        return c10_kCCParamError;
    }
}

int CCCryptorGetParameter(struct _CCCryptor *ref, uint32_t parameter,
                          void *data, size_t *dataSize) {
    if (ref == NULL) return c10_kCCParamError;
    (void)data; (void)dataSize;
    /* The host leaves the GCM auth tag unimplemented here (probe: -4305). */
    if (parameter == 4) return c10_kCCUnimplemented;
    return c10_kCCParamError;
}

/* Deprecated one-shot GCM.  The host never verifies the tag on decrypt; it
 * still returns the tag computed over the ciphertext (probe). */
int CCCryptorGCM(uint32_t op, uint32_t alg, const void *key, size_t keyLength,
                 const void *iv, size_t ivLen, const void *aData, size_t aDataLen,
                 const void *dataIn, size_t dataInLength, void *dataOut,
                 void *tagOut, size_t *tagLength) {
    if (alg != 0) return c10_kCCParamError;
    if (op > 1 || key == NULL || iv == NULL || dataOut == NULL || tagLength == NULL)
        return c10_kCCParamError;
    if (dataInLength && dataIn == NULL) return c10_kCCParamError;
    if (!c10_valid_key(0, keyLength)) return c10_kCCKeySizeError;
    size_t n = *tagLength > 16 ? 16 : *tagLength;
    if (n && tagOut == NULL) return c10_kCCParamError;

    union { ccgcm_ctx align; unsigned char storage[712]; } u;
    const struct ccmode_gcm *mode = op ? ccaes_gcm_decrypt_mode() : ccaes_gcm_encrypt_mode();
    if (ccgcm_init(mode, (ccgcm_ctx *)u.storage, keyLength, key) != 0)
        return c10_kCCParamError;
    if (ccgcm_set_iv(mode, (ccgcm_ctx *)u.storage, ivLen, iv) != 0)
        return c10_kCCParamError;
    if (aDataLen && ccgcm_aad(mode, (ccgcm_ctx *)u.storage, aDataLen, aData) != 0)
        return c10_kCCParamError;
    if (ccgcm_update(mode, (ccgcm_ctx *)u.storage, dataInLength, dataIn, dataOut) != 0)
        return c10_kCCParamError;
    if (n == 0) return c10_kCCSuccess;
    if (op == 0)
        return ccgcm_finalize(mode, (ccgcm_ctx *)u.storage, n, tagOut) == 0
                   ? c10_kCCSuccess : c10_kCCUnspecifiedError;
    /* Decrypt: recompute the tag with an encrypt pass over the plaintext just
     * produced (the tag covers the ciphertext, which that pass regenerates). */
    const struct ccmode_gcm *emode = ccaes_gcm_encrypt_mode();
    union { ccgcm_ctx align; unsigned char storage[712]; } u2;
    unsigned char scratch[256];
    if (ccgcm_init(emode, (ccgcm_ctx *)u2.storage, keyLength, key) != 0)
        return c10_kCCParamError;
    if (ccgcm_set_iv(emode, (ccgcm_ctx *)u2.storage, ivLen, iv) != 0)
        return c10_kCCParamError;
    if (aDataLen && ccgcm_aad(emode, (ccgcm_ctx *)u2.storage, aDataLen, aData) != 0)
        return c10_kCCParamError;
    const unsigned char *p = dataOut;
    size_t left = dataInLength;
    while (left) {
        size_t take = left > sizeof scratch ? sizeof scratch : left;
        if (ccgcm_update(emode, (ccgcm_ctx *)u2.storage, take, p, scratch) != 0)
            return c10_kCCParamError;
        p += take; left -= take;
    }
    return ccgcm_finalize(emode, (ccgcm_ctx *)u2.storage, n, tagOut) == 0
               ? c10_kCCSuccess : c10_kCCUnspecifiedError;
}
