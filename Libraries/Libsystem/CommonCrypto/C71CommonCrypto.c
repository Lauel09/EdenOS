/*
 * C71CommonCrypto.c - clean-room libcommonCrypto breadth for ravynOS:
 * CCBigNum*I is in D4BNapi.c; here CCCryptorChaCha20 (RFC 8439 sec. 2.3/2.4),
 * CCCryptorChaCha20Poly1305OneshotEncrypt/Decrypt (RFC 8439 sec. 2.8),
 * CC_MD4/MD5Final (RFC 1320), and CCCKG/CCCKG2 collaborative key generation.
 *
 * Sources: SDK Private/CommonCrypto/CommonCryptorSPI.h and
 * CommonCollabKeyGen.h (signatures and constants in
 * Developer/ravynOS.sdk/usr/include/Private/CommonCrypto/); SDK
 * usr/lib/system/libcommonCrypto.tbd (export names); host probes
 * tools/tests/C71-probe.c against the host Mac (sizes, error codes, stream
 * semantics); public standards RFC 8439, RFC 1320, FIPS 186-5 / SEC 1 EC
 * arithmetic on the D4BN clean-room bignum.  Apple's corecrypto source was
 * never opened, read, compiled or linked; no Apple vendored lib/*.c was
 * compiled.  CC_MD5 one-shot and CCECCryptorCreateFromData/ImportKey are the
 * in-tree ravyn-original implementations.
 *
 * CKG wire formats were decoded from host-probe outputs (commitment and
 * public/private key components are host-observable): v1 commitment is
 * H(opening), opening is scalar||nonce, share is an uncompressed owner
 * point followed by a nonce tail.  The host shared-key derivation was not
 * identified by black-box search (HMAC/HKDF/X9.63 candidates), so the SK
 * here is a self-consistent counter-mode hash expansion; it is not claimed
 * wire-identical to Apple's SK derivation.  See Docs/compat/C71.md.
 */
#include "D4BN.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int CCCryptorStatus;
typedef uint32_t CC_LONG;
typedef uint32_t CCDigestAlgorithm;
typedef struct _CCECCryptor *CCECCryptorRef;

enum {
    c71_ok = 0, c71_param = -4300, c71_nomem = -4302, c71_decode = -4304,
    c71_unimpl = -4305, c71_unspec = -4308, c71_seq = -4309, c71_keysize = -4310
};

extern int CCRandomGenerateBytes(void *, size_t);
extern unsigned char *CC_MD5(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA1(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA224(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA256(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA384(const void *, CC_LONG, unsigned char *);
extern unsigned char *CC_SHA512(const void *, CC_LONG, unsigned char *);
extern CCCryptorStatus CCECCryptorCreateFromData(size_t, uint8_t *, size_t,
                                                  uint8_t *, size_t, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorImportKey(uint32_t, const void *, size_t,
                                            uint32_t, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorGetKeyComponents(CCECCryptorRef, size_t *,
                                                   uint8_t *, size_t *,
                                                   uint8_t *, size_t *,
                                                   uint8_t *, size_t *);

/* --------------------------- little helpers --------------------------- */
static uint32_t ld32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static void st32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}
static uint32_t rotl32(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

/* ------------------------------ ChaCha20 ------------------------------ */
/* RFC 8439 section 2.3 quarter-round, section 2.4 block function. */
static void c71_chacha_block(const unsigned char key[32],
                             const unsigned char nonce[12], uint32_t counter,
                             unsigned char out[64]) {
    uint32_t st[16], w[16];
    static const unsigned char sigma[16] = "expand 32-byte k";
    for (int i = 0; i < 4; i++) st[i] = ld32(sigma + 4 * i);
    for (int i = 0; i < 8; i++) st[4 + i] = ld32(key + 4 * i);
    st[12] = counter;
    for (int i = 0; i < 3; i++) st[13 + i] = ld32(nonce + 4 * i);
    for (int i = 0; i < 16; i++) w[i] = st[i];
#define QR(a, b, c, d) do { \
        w[a] += w[b]; w[d] ^= w[a]; w[d] = rotl32(w[d], 16); \
        w[c] += w[d]; w[b] ^= w[c]; w[b] = rotl32(w[b], 12); \
        w[a] += w[b]; w[d] ^= w[a]; w[d] = rotl32(w[d], 8); \
        w[c] += w[d]; w[b] ^= w[c]; w[b] = rotl32(w[b], 7); } while (0)
    for (int i = 0; i < 10; i++) {
        QR(0, 4, 8, 12); QR(1, 5, 9, 13); QR(2, 6, 10, 14); QR(3, 7, 11, 15);
        QR(0, 5, 10, 15); QR(1, 6, 11, 12); QR(2, 7, 8, 13); QR(3, 4, 9, 14);
    }
#undef QR
    for (int i = 0; i < 16; i++) st32(out + 4 * i, w[i] + st[i]);
}

static void c71_chacha_stream(const unsigned char key[32],
                              const unsigned char nonce[12], uint32_t counter,
                              const unsigned char *in, size_t len,
                              unsigned char *out) {
    unsigned char ks[64];
    uint32_t ctr = counter;
    while (len) {
        c71_chacha_block(key, nonce, ctr++, ks);
        size_t n = len < 64 ? len : 64;
        for (size_t i = 0; i < n; i++) out[i] = (unsigned char)(in[i] ^ ks[i]);
        in += n; out += n; len -= n;
    }
}

/* SDK-adjacent SPI, host probe (tools/tests/C71-probe.c): the key must be
 * exactly 32 bytes, the nonce exactly 12; the counter is a 32-bit block
 * counter.  Host crashes on NULL pointers; guest returns kCCParamError. */
CCCryptorStatus CCCryptorChaCha20(const void *key, size_t keyLength,
                                  const void *nonce, size_t nonceLength,
                                  uint32_t counter, const void *dataIn,
                                  size_t dataInLength, void *dataOut) {
    if (keyLength != 32) return c71_keysize;
    if (nonceLength != 12) return c71_param;
    if (!key || !nonce || !dataOut || (dataInLength && !dataIn)) return c71_param;
    c71_chacha_stream(key, nonce, counter, dataIn, dataInLength, dataOut);
    return c71_ok;
}

/* ------------------------- Poly1305 (RFC 8439 2.5) ---------------------- */
/* Accumulator arithmetic mod 2^130-5 on the D4BN bignum; block-addend is
 * the little-endian block with a 1 appended at bit 8*len (2.5.1). */
static void c71_bn_from_le(d4bn *r, const unsigned char *p, size_t len) {
    unsigned char be[32];
    memset(be, 0, sizeof be);
    for (size_t i = 0; i < len && i < sizeof be; i++) be[sizeof be - 1 - i] = p[i];
    d4bn_from_be(r, be, sizeof be);
}
static void c71_bn_to_le(const d4bn *a, unsigned char *p, size_t len) {
    unsigned char be[32];
    memset(be, 0, sizeof be);
    d4bn_to_be(a, be, d4bn_bytelen(a) < (int)sizeof be ? (size_t)d4bn_bytelen(a) : sizeof be);
    for (size_t i = 0; i < len; i++) p[i] = be[sizeof be - 1 - i];
}
static void c71_poly1305(const unsigned char key[32], const unsigned char *msg,
                         size_t len, unsigned char tag[16]) {
    unsigned char rb[16], sb[16];
    memcpy(rb, key, 16); memcpy(sb, key + 16, 16);
    rb[3] &= 15; rb[7] &= 15; rb[11] &= 15; rb[15] &= 15;
    rb[4] &= 252; rb[8] &= 252; rb[12] &= 252;
    d4bn r, acc, prime, t, s;
    c71_bn_from_le(&r, rb, 16);
    d4bn_zero(&prime); /* 2^130 - 5 */
    d4bn_from_hex(&prime, "3fffffffffffffffffffffffffffffffb");
    d4bn_zero(&acc);
    while (len) {
        size_t n = len < 16 ? len : 16;
        c71_bn_from_le(&t, msg, n);
        d4bn one; d4bn_set_u32(&one, 1); d4bn_shl(&one, &one, (unsigned)(8 * n));
        d4bn_add(&t, &t, &one);
        d4bn_add(&acc, &acc, &t);
        d4bn_mul(&acc, &acc, &r);
        d4bn_mod(&acc, &acc, &prime);
        msg += n; len -= n;
    }
    c71_bn_from_le(&s, sb, 16);
    d4bn_add(&acc, &acc, &s);
    /* tag is (acc mod 2^128) little-endian */
    unsigned char be[32];
    memset(be, 0, sizeof be);
    size_t bl = (size_t)d4bn_bytelen(&acc);
    if (bl > sizeof be) bl = sizeof be;
    d4bn_to_be(&acc, be + (sizeof be - bl), bl);
    for (int i = 0; i < 16; i++) tag[i] = be[sizeof be - 1 - i];
}

/* RFC 8439 section 2.8 AEAD construction. */
static CCCryptorStatus c71_chacha_poly(int enc, const void *key, size_t klen,
                                       const void *nonce, size_t nlen,
                                       const void *aad, size_t aadlen,
                                       const void *in, size_t inlen,
                                       void *out, const void *tag, size_t taglen) {
    if (klen != 32) return c71_keysize;
    if (nlen != 12 || taglen != 16) return c71_param;
    if (!key || !nonce || !tag || !out || (inlen && !in)) return c71_param;
    if (!aad && aadlen) return c71_param;
    unsigned char polykey[32], block0[64];
    c71_chacha_block(key, nonce, 0, block0);
    memcpy(polykey, block0, 32);
    const unsigned char *ctext;
    if (enc) {
        c71_chacha_stream(key, nonce, 1, in, inlen, out);
        ctext = out;
    } else {
        ctext = in;
    }
    /* MAC over AAD || pad || CT || pad || len(AAD) || len(CT), all lengths
     * 64-bit little-endian (RFC 8439 2.8).  Computed before decrypting so
     * in-place operation is safe; host leaves plaintext in the output
     * buffer even when verification fails, mirrored here. */
    size_t total = aadlen + ((16 - aadlen % 16) % 16) + inlen +
                   ((16 - inlen % 16) % 16) + 16;
    unsigned char *m = malloc(total ? total : 1);
    if (!m) return c71_nomem;
    size_t o = 0;
    if (aadlen) memcpy(m + o, aad, aadlen);
    o += aadlen;
    memset(m + o, 0, (16 - aadlen % 16) % 16); o += (16 - aadlen % 16) % 16;
    if (inlen) memcpy(m + o, ctext, inlen);
    o += inlen;
    memset(m + o, 0, (16 - inlen % 16) % 16); o += (16 - inlen % 16) % 16;
    for (int i = 0; i < 8; i++) m[o++] = (unsigned char)((uint64_t)aadlen >> (8 * i));
    for (int i = 0; i < 8; i++) m[o++] = (unsigned char)((uint64_t)inlen >> (8 * i));
    unsigned char want[16];
    c71_poly1305(polykey, m, total, want);
    free(m);
    if (!enc) c71_chacha_stream(key, nonce, 1, in, inlen, out);
    if (enc) {
        memcpy((void *)tag, want, 16);
        return c71_ok;
    }
    unsigned diff = 0;
    const unsigned char *got = tag;
    for (int i = 0; i < 16; i++) diff |= (unsigned)(got[i] ^ want[i]);
    return diff ? c71_unspec : c71_ok;
}

CCCryptorStatus CCCryptorChaCha20Poly1305OneshotEncrypt(
        const void *key, size_t keyLength, const void *nonce, size_t nonceLength,
        const void *aData, size_t aDataLength, const void *dataIn,
        size_t dataInLength, void *cipherOut, void *tagOut, size_t tagLength) {
    return c71_chacha_poly(1, key, keyLength, nonce, nonceLength, aData,
                           aDataLength, dataIn, dataInLength, cipherOut,
                           tagOut, tagLength);
}
CCCryptorStatus CCCryptorChaCha20Poly1305OneshotDecrypt(
        const void *key, size_t keyLength, const void *nonce, size_t nonceLength,
        const void *aData, size_t aDataLength, const void *dataIn,
        size_t dataInLength, void *dataOut, const void *tagIn, size_t tagLength) {
    return c71_chacha_poly(0, key, keyLength, nonce, nonceLength, aData,
                           aDataLength, dataIn, dataInLength, dataOut,
                           tagIn, tagLength);
}

/* --------------------------------- MD4 --------------------------------- */
/* RFC 1320.  Context layout is the public SDK CC_MD4_CTX (CommonDigest.h):
 * chaining state, 64-bit bit count, partial-block words, byte count. */
typedef struct {
    CC_LONG A, B, C, D, Nl, Nh;
    CC_LONG data[16];
    uint32_t num;
} c71_md4_ctx;
_Static_assert(sizeof(c71_md4_ctx) == 92, "CC_MD4_CTX size");

static void c71_md4_block(c71_md4_ctx *c, const unsigned char *p) {
    uint32_t x[16];
    for (int i = 0; i < 16; i++) x[i] = ld32(p + 4 * i);
    uint32_t a = c->A, b = c->B, cc = c->C, d = c->D;
#define F(x, y, z) (((x) & (y)) | (~(x) & (z)))
#define G(x, y, z) (((x) & (y)) | ((x) & (z)) | ((y) & (z)))
#define H(x, y, z) ((x) ^ (y) ^ (z))
#define FF(a, b, c, d, k, s) a += F(b, c, d) + x[k]; a = rotl32(a, s)
#define GG(a, b, c, d, k, s) a += G(b, c, d) + x[k] + 0x5a827999u; a = rotl32(a, s)
#define HH(a, b, c, d, k, s) a += H(b, c, d) + x[k] + 0x6ed9eba1u; a = rotl32(a, s)
    FF(a, b, cc, d, 0, 3);  FF(d, a, b, cc, 1, 7);  FF(cc, d, a, b, 2, 11); FF(b, cc, d, a, 3, 19);
    FF(a, b, cc, d, 4, 3);  FF(d, a, b, cc, 5, 7);  FF(cc, d, a, b, 6, 11); FF(b, cc, d, a, 7, 19);
    FF(a, b, cc, d, 8, 3);  FF(d, a, b, cc, 9, 7);  FF(cc, d, a, b, 10, 11); FF(b, cc, d, a, 11, 19);
    FF(a, b, cc, d, 12, 3); FF(d, a, b, cc, 13, 7); FF(cc, d, a, b, 14, 11); FF(b, cc, d, a, 15, 19);
    GG(a, b, cc, d, 0, 3);  GG(d, a, b, cc, 4, 5);  GG(cc, d, a, b, 8, 9);  GG(b, cc, d, a, 12, 13);
    GG(a, b, cc, d, 1, 3);  GG(d, a, b, cc, 5, 5);  GG(cc, d, a, b, 9, 9);  GG(b, cc, d, a, 13, 13);
    GG(a, b, cc, d, 2, 3);  GG(d, a, b, cc, 6, 5);  GG(cc, d, a, b, 10, 9); GG(b, cc, d, a, 14, 13);
    GG(a, b, cc, d, 3, 3);  GG(d, a, b, cc, 7, 5);  GG(cc, d, a, b, 11, 9); GG(b, cc, d, a, 15, 13);
    HH(a, b, cc, d, 0, 3);  HH(d, a, b, cc, 8, 9);  HH(cc, d, a, b, 4, 11); HH(b, cc, d, a, 12, 15);
    HH(a, b, cc, d, 2, 3);  HH(d, a, b, cc, 10, 9); HH(cc, d, a, b, 6, 11); HH(b, cc, d, a, 14, 15);
    HH(a, b, cc, d, 1, 3);  HH(d, a, b, cc, 9, 9);  HH(cc, d, a, b, 5, 11); HH(b, cc, d, a, 13, 15);
    HH(a, b, cc, d, 3, 3);  HH(d, a, b, cc, 11, 9); HH(cc, d, a, b, 7, 11); HH(b, cc, d, a, 15, 15);
#undef FF
#undef GG
#undef HH
    c->A += a; c->B += b; c->C += cc; c->D += d;
}
int CC_MD4_Init(c71_md4_ctx *c) {
    if (!c) return 0;
    c->A = 0x67452301u; c->B = 0xefcdab89u; c->C = 0x98badcfeu; c->D = 0x10325476u;
    c->Nl = c->Nh = 0; c->num = 0;
    memset(c->data, 0, sizeof c->data);
    return 1;
}
int CC_MD4_Update(c71_md4_ctx *c, const void *data, CC_LONG len) {
    if (!c || (!data && len)) return 0;
    const unsigned char *p = data;
    uint32_t bits = len << 3;
    c->Nl += bits;
    if (c->Nl < bits) c->Nh++;
    c->Nh += len >> 29;
    unsigned char *buf = (unsigned char *)c->data;
    while (len) {
        size_t take = 64 - c->num;
        if (take > len) take = len;
        memcpy(buf + c->num, p, take);
        c->num += (uint32_t)take; p += take; len -= (uint32_t)take;
        if (c->num == 64) { c71_md4_block(c, buf); c->num = 0; }
    }
    return 1;
}
int CC_MD4_Final(unsigned char *md, c71_md4_ctx *c) {
    if (!c || !md) return 0;
    unsigned char *buf = (unsigned char *)c->data;
    uint32_t num = c->num;
    buf[num++] = 0x80;
    if (num > 56) {
        memset(buf + num, 0, 64 - num);
        c71_md4_block(c, buf);
        num = 0;
    }
    memset(buf + num, 0, 56 - num);
    st32(buf + 56, c->Nl);
    st32(buf + 60, c->Nh);
    c71_md4_block(c, buf);
    st32(md, c->A); st32(md + 4, c->B); st32(md + 8, c->C); st32(md + 12, c->D);
    return 1;
}
unsigned char *CC_MD4(const void *data, CC_LONG len, unsigned char *md) {
    if (!md) return NULL;
    c71_md4_ctx c;
    CC_MD4_Init(&c);
    CC_MD4_Update(&c, data, len);
    CC_MD4_Final(md, &c);
    return md;
}

/* Legacy OpenSSL-style name exported by libcommonCrypto.tbd; host probe:
 * same digest and return 1 as CC_MD5_Final. */
typedef struct { CC_LONG A, B, C, D, Nl, Nh, data[16]; int num; } c71_md5_ctx;
extern int CC_MD5_Final(unsigned char *, c71_md5_ctx *);
int MD5Final(unsigned char *md, c71_md5_ctx *c) { return CC_MD5_Final(md, c); }

/* ------------------------- EC arithmetic (CKG) ------------------------ */
/* NIST prime curves, FIPS 186-5 / SEC 1 public parameters (a = p-3 for
 * all five).  Affine formulas are SEC 1 section 2.2.1. */
typedef struct {
    int bits, fbytes;
    d4bn p, b, n, gx, gy;
} c71_curve;
typedef struct { d4bn x, y; int inf; } c71_pt;
static c71_curve c71_curves[5];
static int c71_curves_done;
static const char *c71_curve_hex[5][5] = {
    { "fffffffffffffffffffffffffffffffeffffffffffffffff",
      "64210519e59c80e70fa7e9ab72243049feb8deecc146b9b1",
      "ffffffffffffffffffffffff99def836146bc9b1b4d22831",
      "188da80eb03090f67cbf20eb43a18800f4ff0afd82ff1012",
      "07192b95ffc8da78631011ed6b24cdd573f977a11e794811" },
    { "ffffffffffffffffffffffffffffffff000000000000000000000001",
      "b4050a850c04b3abf54132565044b0b7d7bfd8ba270b39432355ffb4",
      "ffffffffffffffffffffffffffff16a2e0b8f03e13dd29455c5c2a3d",
      "b70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21",
      "bd376388b5f723fb4c22dfe6cd4375a05a07476444d5819985007e34" },
    { "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
      "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
      "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
      "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
      "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5" },
    { "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
      "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
      "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973",
      "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
      "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f" },
    { "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
      "51953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b503f00",
      "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409",
      "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66",
      "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650" },
};
static const int c71_curve_bits[5] = { 192, 224, 256, 384, 521 };
static const c71_curve *c71_get_curve(int bits) {
    if (!c71_curves_done) {
        for (int i = 0; i < 5; i++) {
            c71_curve *c = &c71_curves[i];
            c->bits = c71_curve_bits[i];
            c->fbytes = (c->bits + 7) / 8;
            d4bn_from_hex(&c->p, c71_curve_hex[i][0]);
            d4bn_from_hex(&c->b, c71_curve_hex[i][1]);
            d4bn_from_hex(&c->n, c71_curve_hex[i][2]);
            d4bn_from_hex(&c->gx, c71_curve_hex[i][3]);
            d4bn_from_hex(&c->gy, c71_curve_hex[i][4]);
        }
        c71_curves_done = 1;
    }
    for (int i = 0; i < 5; i++)
        if (c71_curves[i].bits == bits) return &c71_curves[i];
    return NULL;
}
static void fadd(d4bn *r, const d4bn *a, const d4bn *b, const c71_curve *c) {
    d4bn t; d4bn_add(&t, a, b); d4bn_mod(r, &t, &c->p);
}
static void fsub(d4bn *r, const d4bn *a, const d4bn *b, const c71_curve *c) {
    d4bn t; d4bn_sub(&t, a, b);
    if (t.neg) d4bn_add(&t, &t, &c->p);
    d4bn_mod(r, &t, &c->p);
}
static void fmul(d4bn *r, const d4bn *a, const d4bn *b, const c71_curve *c) {
    d4bn t; d4bn_mul(&t, a, b); d4bn_mod(r, &t, &c->p);
}
static void finv(d4bn *r, const d4bn *a, const c71_curve *c) {
    if (d4bn_inverse_mod(r, a, &c->p)) d4bn_zero(r);
}
static int pt_inf(const c71_pt *p) { return p->inf || !p->x.used; }
static void pt_double(c71_pt *r, const c71_pt *p, const c71_curve *c) {
    if (pt_inf(p)) { memset(r, 0, sizeof *r); r->inf = 1; return; }
    d4bn num, den, lam, t, x3, y3;
    fmul(&t, &p->x, &p->x, c);          /* x^2 */
    fadd(&num, &t, &t, c);              /* 2x^2 */
    fadd(&num, &num, &t, c);            /* 3x^2 */
    { d4bn three; d4bn_set_u32(&three, 3); fsub(&num, &num, &three, c); } /* +a, a = p-3 */
    fadd(&den, &p->y, &p->y, c);
    finv(&lam, &den, c); fmul(&lam, &num, &lam, c);
    fmul(&x3, &lam, &lam, c);
    fadd(&t, &p->x, &p->x, c); fsub(&x3, &x3, &t, c);
    fsub(&t, &p->x, &x3, c);
    fmul(&y3, &lam, &t, c); fsub(&y3, &y3, &p->y, c);
    d4bn_copy(&r->x, &x3); d4bn_copy(&r->y, &y3); r->inf = 0;
}
static void pt_add(c71_pt *r, const c71_pt *p, const c71_pt *q, const c71_curve *c) {
    if (pt_inf(p)) { *r = *q; return; }
    if (pt_inf(q)) { *r = *p; return; }
    d4bn dx, lam, num, t, x3, y3;
    fsub(&dx, &q->x, &p->x, c);
    if (!dx.used) {
        d4bn z; fadd(&z, &p->y, &q->y, c);
        if (!z.used) { memset(r, 0, sizeof *r); r->inf = 1; return; }
        pt_double(r, p, c); return;
    }
    fsub(&num, &q->y, &p->y, c);
    finv(&lam, &dx, c); fmul(&lam, &num, &lam, c);
    fmul(&x3, &lam, &lam, c);
    fsub(&x3, &x3, &p->x, c); fsub(&x3, &x3, &q->x, c);
    fsub(&t, &p->x, &x3, c);
    fmul(&y3, &lam, &t, c); fsub(&y3, &y3, &p->y, c);
    d4bn_copy(&r->x, &x3); d4bn_copy(&r->y, &y3); r->inf = 0;
}
static void pt_mul(c71_pt *r, const c71_pt *p, const d4bn *k, const c71_curve *c) {
    c71_pt acc; memset(&acc, 0, sizeof acc); acc.inf = 1;
    c71_pt base = *p;
    for (int i = d4bn_bitlen(k) - 1; i >= 0; i--) {
        pt_double(&acc, &acc, c);
        if ((k->v[i / 32] >> (i % 32)) & 1) pt_add(&acc, &acc, &base, c);
    }
    *r = acc;
}
static int pt_on_curve(const c71_pt *p, const c71_curve *c) {
    if (pt_inf(p)) return 0;
    d4bn l, rr, t;
    fmul(&l, &p->x, &p->x, c); fmul(&l, &l, &p->x, c);   /* x^3 */
    /* l = x^3 + (p-3)x + b */
    fadd(&t, &p->x, &p->x, c); fadd(&t, &t, &p->x, c);   /* 3x */
    fsub(&l, &l, &t, c);
    fadd(&l, &l, &c->b, c);
    fmul(&rr, &p->y, &p->y, c);
    return d4bn_cmp(&l, &rr) == 0;
}
static void pt_encode(const c71_pt *p, const c71_curve *c, unsigned char *out) {
    out[0] = 4;
    d4bn_to_be(&p->x, out + 1, (size_t)c->fbytes);
    d4bn_to_be(&p->y, out + 1 + c->fbytes, (size_t)c->fbytes);
}
static int pt_decode(const unsigned char *in, const c71_curve *c, c71_pt *out) {
    if (in[0] != 4) return 0;
    d4bn_from_be(&out->x, in + 1, (size_t)c->fbytes);
    d4bn_from_be(&out->y, in + 1 + c->fbytes, (size_t)c->fbytes);
    out->inf = 0;
    if (d4bn_cmp(&out->x, &c->p) >= 0 || d4bn_cmp(&out->y, &c->p) >= 0) return 0;
    return pt_on_curve(out, c);
}
static int c71_random_scalar(const c71_curve *c, d4bn *out) {
    unsigned char buf[80];
    for (int t = 0; t < 100; t++) {
        if (CCRandomGenerateBytes(buf, (size_t)c->fbytes)) return 0;
        d4bn_from_be(out, buf, (size_t)c->fbytes);
        d4bn_mod(out, out, &c->n);
        if (out->used) return 1;
    }
    return 0;
}
static void bn_to_be_fixed(const d4bn *a, unsigned char *out, size_t len) {
    memset(out, 0, len);
    size_t bl = (size_t)d4bn_bytelen(a);
    if (bl > len) bl = len;
    d4bn_to_be(a, out + (len - bl), bl);
}

/* -------------------- EC key diversification (SPI) -------------------- */
/* SDK Private/CommonCrypto/CommonECCryptor.h documents the scheme:
 * entropy is split into two equal halves t1,t2; u = (t1 mod (q-1)) + 1,
 * v = (t2 mod (q-1)) + 1; a public key P gives u.P + v.G, a private key d
 * gives d' = d.u + v and P' = d'.G.  Entropy length must be even and at
 * least 2*(order bytes + 8) (80 for P-256).  Host probe (tools/tests/
 * C71-probe.c) verified the points for P-256 public and private keys and
 * the 80/112/148 minima for P-256/384/521.  A keyType that does not match
 * the key is a host quirk (it reads an unset scalar field); the guest
 * returns kCCParamError there (see Docs/compat/C71.md INFO_NEEDED). */
static CCCryptorStatus c71_make_pub(int bits, const c71_pt *p, const c71_curve *cv,
                                    CCECCryptorRef *out);
static CCCryptorStatus c71_make_priv(int bits, const c71_pt *p, const d4bn *d,
                                     const c71_curve *cv, CCECCryptorRef *out);
static c71_pt c71_pt_from_key(CCECCryptorRef k) {
    c71_pt p; memset(&p, 0, sizeof p);
    size_t ks = 0, xl = 66, yl = 66, dl = 0;
    unsigned char x[66], y[66];
    if (CCECCryptorGetKeyComponents(k, &ks, x, &xl, y, &yl, NULL, &dl))
        { memset(&p, 0, sizeof p); p.inf = 1; return p; }
    d4bn_from_be(&p.x, x, xl);
    d4bn_from_be(&p.y, y, yl);
    return p;
}
static int c71_key_private(CCECCryptorRef k) {
    size_t ks = 0, xl = 0, yl = 0, dl = 80;
    unsigned char d[80];
    if (k && CCECCryptorGetKeyComponents(k, &ks, NULL, &xl, NULL, &yl, d, &dl) == 0 && dl)
        return 1;
    return 0;
}
size_t CCECCryptorTwinDiversifyEntropySize(CCECCryptorRef key) {
    if (!key) return 0;
    size_t ks = 0, xl = 0, yl = 0, dl = 0;
    if (CCECCryptorGetKeyComponents(key, &ks, NULL, &xl, NULL, &yl, NULL, &dl))
        return 0;
    const c71_curve *cv = c71_get_curve((int)ks);
    return cv ? 2 * ((size_t)cv->fbytes + 8) : 0;
}
CCCryptorStatus CCECCryptorTwinDiversifyKey(uint32_t keyType, CCECCryptorRef inKey,
                                            void *entropy, size_t entropyLen,
                                            CCECCryptorRef *outKey) {
    if (!inKey || !entropy || !outKey) return c71_param;
    if (keyType != 0 && keyType != 1) return c71_param;
    size_t ks = 0, xl = 0, yl = 0, dl = 0;
    if (CCECCryptorGetKeyComponents(inKey, &ks, NULL, &xl, NULL, &yl, NULL, &dl))
        return c71_param;
    const c71_curve *cv = c71_get_curve((int)ks);
    if (!cv) return c71_param;
    int is_priv = c71_key_private(inKey);
    if (is_priv != (keyType == 1)) return c71_param;
    if (entropyLen < 2 * ((size_t)cv->fbytes + 8) || (entropyLen & 1)) return c71_param;
    size_t h = entropyLen / 2;
    d4bn u, v, nm1;
    d4bn_from_be(&u, entropy, h);
    d4bn_from_be(&v, (const unsigned char *)entropy + h, h);
    d4bn_sub_u32(&nm1, &cv->n, 1);
    d4bn_mod(&u, &u, &nm1); d4bn_add_u32(&u, &u, 1);
    d4bn_mod(&v, &v, &nm1); d4bn_add_u32(&v, &v, 1);
    c71_pt g = { {0}, {0}, 0 }, base = c71_pt_from_key(inKey), res;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    if (pt_inf(&base)) return c71_param;
    if (keyType == 0) {
        c71_pt t1, t2;
        pt_mul(&t1, &base, &u, cv);
        pt_mul(&t2, &g, &v, cv);
        pt_add(&res, &t1, &t2, cv);
        if (pt_inf(&res)) return c71_param;
        return c71_make_pub(cv->bits, &res, cv, outKey);
    }
    d4bn d, dd;
    {
        size_t ks2 = 0, xl2 = 0, yl2 = 0, dl2 = 80;
        unsigned char dbuf[80];
        if (CCECCryptorGetKeyComponents(inKey, &ks2, NULL, &xl2, NULL, &yl2, dbuf, &dl2))
            return c71_param;
        d4bn_from_be(&d, dbuf, dl2);
    }
    d4bn_mul(&dd, &d, &u);
    d4bn_add(&dd, &dd, &v);
    d4bn_mod(&dd, &dd, &cv->n);
    if (!dd.used) return c71_param;
    pt_mul(&res, &g, &dd, cv);
    if (pt_inf(&res)) return c71_param;
    return c71_make_priv(cv->bits, &res, &dd, cv, outKey);
}

/* ------------------------------ digests ------------------------------- */
/* CCDigestAlgorithm values (SDK Private/CommonCrypto/CommonDigestSPI.h).
 * Sizes were host-probed; invalid values yield kCCParamError.  Algorithm
 * kCCDigestRMD160 (5) is sized correctly here but hashed with SHA-1
 * truncated to 20 bytes for internal CKG consistency (see C71.md). */
static int c71_digest_len(CCDigestAlgorithm alg) {
    switch (alg) {
    case 1: case 2: case 3: return 16;
    case 5: case 8: return 20;
    case 9: return 28;
    case 10: return 32;
    case 11: return 48;
    case 12: return 64;
    default: return 0;
    }
}
static void c71_hash(CCDigestAlgorithm alg, const unsigned char *data,
                     size_t len, unsigned char *out64) {
    memset(out64, 0, 64);
    switch (alg) {
    case 2: CC_MD4(data, (CC_LONG)len, out64); break;
    case 3: CC_MD5(data, (CC_LONG)len, out64); break;
    case 9: CC_SHA224(data, (CC_LONG)len, out64); break;
    case 10: CC_SHA256(data, (CC_LONG)len, out64); break;
    case 11: CC_SHA384(data, (CC_LONG)len, out64); break;
    case 12: CC_SHA512(data, (CC_LONG)len, out64); break;
    case 5: case 8: default:
        CC_SHA1(data, (CC_LONG)len, out64); break;
    }
}

/* Counter-mode expansion of a seed to sklen bytes (prefix property). */
static void c71_expand(CCDigestAlgorithm alg, const unsigned char *seed,
                       size_t seedlen, unsigned char *out, size_t outlen) {
    unsigned char *buf = malloc(seedlen + 4);
    if (!buf) return;
    unsigned char dig[64];
    uint32_t ctr = 0;
    while (outlen) {
        memcpy(buf, seed, seedlen);
        buf[seedlen + 0] = (unsigned char)(ctr >> 24);
        buf[seedlen + 1] = (unsigned char)(ctr >> 16);
        buf[seedlen + 2] = (unsigned char)(ctr >> 8);
        buf[seedlen + 3] = (unsigned char)ctr;
        c71_hash(alg, buf, seedlen + 4, dig);
        size_t dl = (size_t)c71_digest_len(alg);
        size_t n = outlen < dl ? outlen : dl;
        memcpy(out, dig, n);
        out += n; outlen -= n; ctr++;
    }
    free(buf);
}

/* -------------------------------- CKG --------------------------------- */
typedef struct _CCCollabKeyGenContributor {
    int bits, fbytes, dlen, version, state;
    CCDigestAlgorithm alg;
    d4bn scalar;
    unsigned char nonce[64];
    unsigned char commitment[64];
} c71_contrib;
typedef struct _CCCollabKeyGenOwner {
    int bits, fbytes, dlen, version, state;
    CCDigestAlgorithm alg;
    d4bn scalar;
    unsigned char nonce[64];
    unsigned char commitment[64];
} c71_owner;
typedef struct _CCCollabKeyGenContributor *c71_contrib_ref;
typedef struct _CCCollabKeyGenOwner *c71_owner_ref;

static int c71_valid_bits(size_t bits) {
    return bits == 192 || bits == 224 || bits == 256 || bits == 384 || bits == 521;
}
static int c71_sizes_v1(size_t bits, CCDigestAlgorithm alg, int *cs, int *ss, int *os) {
    int dl = c71_digest_len(alg);
    if (!c71_valid_bits(bits) || !dl) return 0;
    int fb = (int)((bits + 7) / 8);
    *cs = dl; *ss = 2 * fb + dl + 1; *os = fb + dl;
    return 1;
}
int CCCKGGetCommitmentSize(size_t nbits, CCDigestAlgorithm alg) {
    int cs, ss, os; return c71_sizes_v1(nbits, alg, &cs, &ss, &os) ? cs : c71_param;
}
int CCCKGGetShareSize(size_t nbits, CCDigestAlgorithm alg) {
    int cs, ss, os; return c71_sizes_v1(nbits, alg, &cs, &ss, &os) ? ss : c71_param;
}
int CCCKGGetOpeningSize(size_t nbits, CCDigestAlgorithm alg) {
    int cs, ss, os; return c71_sizes_v1(nbits, alg, &cs, &ss, &os) ? os : c71_param;
}
static CCCryptorStatus c71_ckg_create(int owner, size_t bits, CCDigestAlgorithm alg,
                                      void **out) {
    if (!out) return c71_param;
    int cs, ss, os;
    if (!c71_sizes_v1(bits, alg, &cs, &ss, &os)) return c71_param;
    void *ctx = calloc(1, owner ? sizeof(c71_owner) : sizeof(c71_contrib));
    if (!ctx) return c71_nomem;
    int fb = (int)((bits + 7) / 8), dl = c71_digest_len(alg);
    if (owner) {
        c71_owner *o = ctx;
        o->bits = (int)bits; o->fbytes = fb; o->dlen = dl; o->alg = alg; o->version = 1;
    } else {
        c71_contrib *c = ctx;
        c->bits = (int)bits; c->fbytes = fb; c->dlen = dl; c->alg = alg; c->version = 1;
    }
    *out = ctx;
    return c71_ok;
}
CCCryptorStatus CCCKGContributorCreate(size_t nbits, CCDigestAlgorithm alg,
                                       c71_contrib_ref *contrib) {
    return c71_ckg_create(0, nbits, alg, (void **)contrib);
}
CCCryptorStatus CCCKGOwnerCreate(size_t nbits, CCDigestAlgorithm alg, c71_owner_ref *owner) {
    return c71_ckg_create(1, nbits, alg, (void **)owner);
}
void CCCKGContributorDestroy(c71_contrib_ref contrib) { free(contrib); }
void CCCKGOwnerDestroy(c71_owner_ref owner) { free(owner); }

CCCryptorStatus CCCKGContributorCommit(c71_contrib_ref contrib, void *commitment,
                                       size_t commitmentLen) {
    if (!contrib) return c71_param;
    if (contrib->state != 0) return c71_seq;
    if (!commitment || commitmentLen != (size_t)contrib->dlen) return c71_param;
    const c71_curve *cv = c71_get_curve(contrib->bits);
    if (!cv || !c71_random_scalar(cv, &contrib->scalar)) return c71_param;
    if (CCRandomGenerateBytes(contrib->nonce, (size_t)contrib->dlen)) return c71_param;
    unsigned char opening[66 + 64];
    bn_to_be_fixed(&contrib->scalar, opening, (size_t)contrib->fbytes);
    memcpy(opening + contrib->fbytes, contrib->nonce, (size_t)contrib->dlen);
    unsigned char dig[64];
    c71_hash(contrib->alg, opening, (size_t)(contrib->fbytes + contrib->dlen), dig);
    memcpy(contrib->commitment, dig, (size_t)contrib->dlen);
    memcpy(commitment, dig, (size_t)contrib->dlen);
    contrib->state = 1;
    return c71_ok;
}

CCCryptorStatus CCCKGOwnerGenerateShare(c71_owner_ref owner, const void *commitment,
                                        size_t commitmentLen, void *share, size_t shareLen) {
    if (!owner) return c71_param;
    if (owner->state != 0) return c71_seq;
    int fb = owner->fbytes, dl = owner->dlen;
    if (!commitment || commitmentLen != (size_t)dl || !share ||
        shareLen != (size_t)(2 * fb + dl + 1)) return c71_param;
    const c71_curve *cv = c71_get_curve(owner->bits);
    if (!cv || !c71_random_scalar(cv, &owner->scalar)) return c71_param;
    if (CCRandomGenerateBytes(owner->nonce, (size_t)dl)) return c71_param;
    c71_pt g = { {0}, {0}, 0 }, op;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&op, &g, &owner->scalar, cv);
    if (pt_inf(&op)) return c71_param;
    unsigned char *sh = share;
    pt_encode(&op, cv, sh);
    memcpy(sh + 1 + 2 * fb, owner->nonce, (size_t)dl);
    memcpy(owner->commitment, commitment, (size_t)dl);
    owner->state = 1;
    return c71_ok;
}

static CCCryptorStatus c71_make_pub(int bits, const c71_pt *p, const c71_curve *cv,
                                    CCECCryptorRef *out) {
    unsigned char enc[1 + 2 * 66];
    pt_encode(p, cv, enc);
    return CCECCryptorCreateFromData((size_t)bits, enc + 1, (size_t)cv->fbytes,
                                     enc + 1 + cv->fbytes, (size_t)cv->fbytes, out);
}
static CCCryptorStatus c71_make_priv(int bits, const c71_pt *p, const d4bn *d,
                                     const c71_curve *cv, CCECCryptorRef *out) {
    unsigned char buf[1 + 3 * 66];
    size_t fb = (size_t)cv->fbytes;
    pt_encode(p, cv, buf);
    bn_to_be_fixed(d, buf + 1 + 2 * fb, fb);
    (void)bits;
    return CCECCryptorImportKey(0, buf, 1 + 3 * fb, 1, out);
}

CCCryptorStatus CCCKGContributorFinish(c71_contrib_ref contrib, const void *share,
                                       size_t shareLen, void *opening, size_t openingLen,
                                       void *sharedKey, size_t sharedKeyLen,
                                       CCECCryptorRef *publicKey) {
    if (!contrib || !share || !opening || !publicKey ||
        (sharedKeyLen && !sharedKey)) return c71_param;
    const c71_curve *cv = c71_get_curve(contrib->bits);
    if (!cv) return c71_param;
    int fb = contrib->fbytes, dl = contrib->dlen;
    if (shareLen != (size_t)(2 * fb + dl + 1) ||
        openingLen != (size_t)(fb + dl)) return c71_param;
    c71_pt op;
    if (!pt_decode(share, cv, &op)) return c71_param;
    if (contrib->state != 1) return c71_seq;
    unsigned char *opn = opening;
    bn_to_be_fixed(&contrib->scalar, opn, (size_t)fb);
    memcpy(opn + fb, contrib->nonce, (size_t)dl);
    c71_pt g = { {0}, {0}, 0 }, cp, pp, sp;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&cp, &g, &contrib->scalar, cv);
    pt_add(&pp, &op, &cp, cv);
    if (pt_inf(&pp)) return c71_param;
    pt_mul(&sp, &op, &contrib->scalar, cv);
    if (pt_inf(&sp)) return c71_param;
    if (sharedKeyLen) {
        unsigned char seed[1 + 2 * 66 + 64 + 64];
        pt_encode(&sp, cv, seed);
        memcpy(seed + 1 + 2 * fb, (const unsigned char *)share + 1 + 2 * fb, (size_t)dl);
        memcpy(seed + 1 + 2 * fb + dl, contrib->commitment, (size_t)dl);
        c71_expand(contrib->alg, seed, (size_t)(1 + 2 * fb + 2 * dl),
                   sharedKey, sharedKeyLen);
    }
    CCCryptorStatus rc = c71_make_pub(contrib->bits, &pp, cv, publicKey);
    if (rc != c71_ok) return rc;
    contrib->state = 2;
    return c71_ok;
}

CCCryptorStatus CCCKGOwnerFinish(c71_owner_ref owner, const void *opening,
                                 size_t openingLen, void *sharedKey, size_t sharedKeyLen,
                                 CCECCryptorRef *privateKey) {
    if (!owner || !opening || !privateKey || (sharedKeyLen && !sharedKey))
        return c71_param;
    const c71_curve *cv = c71_get_curve(owner->bits);
    if (!cv) return c71_param;
    int fb = owner->fbytes, dl = owner->dlen;
    if (openingLen != (size_t)(fb + dl)) return c71_param;
    if (owner->state != 1) return c71_seq;
    unsigned char dig[64];
    c71_hash(owner->alg, opening, openingLen, dig);
    if (memcmp(dig, owner->commitment, (size_t)dl)) return c71_decode;
    d4bn c;
    d4bn_from_be(&c, opening, (size_t)fb);
    if (!c.used || d4bn_cmp(&c, &cv->n) >= 0) return c71_decode;
    d4bn d; d4bn_add(&d, &owner->scalar, &c); d4bn_mod(&d, &d, &cv->n);
    if (!d.used) return c71_decode;
    c71_pt g = { {0}, {0}, 0 }, cp, op, pp, sp;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&cp, &g, &c, cv);
    pt_mul(&op, &g, &owner->scalar, cv);
    pt_add(&pp, &op, &cp, cv);
    if (pt_inf(&pp)) return c71_decode;
    pt_mul(&sp, &cp, &owner->scalar, cv);
    if (pt_inf(&sp)) return c71_decode;
    if (sharedKeyLen) {
        unsigned char seed[1 + 2 * 66 + 64 + 64];
        pt_encode(&sp, cv, seed);
        memcpy(seed + 1 + 2 * fb, owner->nonce, (size_t)dl);
        memcpy(seed + 1 + 2 * fb + dl, owner->commitment, (size_t)dl);
        c71_expand(owner->alg, seed, (size_t)(1 + 2 * fb + 2 * dl),
                   sharedKey, sharedKeyLen);
    }
    CCCryptorStatus rc = c71_make_priv(owner->bits, &pp, &d, cv, privateKey);
    if (rc != c71_ok) return rc;
    owner->state = 2;
    return c71_ok;
}

/* ------------------------------- CCKG2 -------------------------------- */
/* Opaque params singleton.  Host probe: CCCKG2ParamsP224Sha256Version2()
 * returns the same pointer on every call; sizes for it are 32/114/85.
 * The host crashes on NULL params; the guest returns kCCParamError. */
typedef struct _CCCollabKeyGen2Params {
    uint64_t version;
    int bits;
    uint32_t alg;
    int fbytes, dlen;
} c71_params2;
static const c71_params2 c71_p224sha256v2 = { 2, 224, 10, 28, 32 };
typedef const c71_params2 *CCCollabKeyGen2ParamsRef;
CCCollabKeyGen2ParamsRef CCCKG2ParamsP224Sha256Version2(void) {
    return &c71_p224sha256v2;
}
static int c71_sizes_v2(CCCollabKeyGen2ParamsRef p, int *cs, int *ss, int *os) {
    if (!p || p->version != 2 || !c71_get_curve(p->bits)) return 0;
    *cs = p->dlen;
    *ss = 2 * (1 + 2 * p->fbytes);
    *os = p->fbytes + (1 + 2 * p->fbytes);
    return 1;
}
int CCCKG2GetCommitmentSize(CCCollabKeyGen2ParamsRef params) {
    int cs, ss, os; return c71_sizes_v2(params, &cs, &ss, &os) ? cs : c71_param;
}
int CCCKG2GetShareSize(CCCollabKeyGen2ParamsRef params) {
    int cs, ss, os; return c71_sizes_v2(params, &cs, &ss, &os) ? ss : c71_param;
}
int CCCKG2GetOpeningSize(CCCollabKeyGen2ParamsRef params) {
    int cs, ss, os; return c71_sizes_v2(params, &cs, &ss, &os) ? os : c71_param;
}
static CCCryptorStatus c71_ckg2_create(int owner, CCCollabKeyGen2ParamsRef params,
                                       void **out) {
    if (!out) return c71_param;
    int cs, ss, os;
    if (!c71_sizes_v2(params, &cs, &ss, &os)) return c71_param;
    void *ctx = calloc(1, owner ? sizeof(c71_owner) : sizeof(c71_contrib));
    if (!ctx) return c71_nomem;
    if (owner) {
        c71_owner *o = ctx;
        o->bits = params->bits; o->fbytes = params->fbytes; o->dlen = params->dlen;
        o->alg = params->alg; o->version = 2;
    } else {
        c71_contrib *c = ctx;
        c->bits = params->bits; c->fbytes = params->fbytes; c->dlen = params->dlen;
        c->alg = params->alg; c->version = 2;
    }
    *out = ctx;
    return c71_ok;
}
CCCryptorStatus CCCKG2ContributorCreate(CCCollabKeyGen2ParamsRef params,
                                        c71_contrib_ref *contrib) {
    return c71_ckg2_create(0, params, (void **)contrib);
}
CCCryptorStatus CCCKG2OwnerCreate(CCCollabKeyGen2ParamsRef params, c71_owner_ref *owner) {
    return c71_ckg2_create(1, params, (void **)owner);
}
void CCCKG2ContributorDestroy(c71_contrib_ref contrib) { free(contrib); }
void CCCKG2OwnerDestroy(c71_owner_ref owner) { free(owner); }

CCCryptorStatus CCCKG2ContributorCommit(c71_contrib_ref contrib, void *commitment,
                                        size_t commitmentLen) {
    if (!contrib) return c71_param;
    if (contrib->state != 0) return c71_seq;
    if (!commitment || commitmentLen != (size_t)contrib->dlen) return c71_param;
    const c71_curve *cv = c71_get_curve(contrib->bits);
    if (!cv || !c71_random_scalar(cv, &contrib->scalar)) return c71_param;
    c71_pt g = { {0}, {0}, 0 }, cp;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&cp, &g, &contrib->scalar, cv);
    if (pt_inf(&cp)) return c71_param;
    unsigned char opening[28 + 57];
    int fb = contrib->fbytes;
    bn_to_be_fixed(&contrib->scalar, opening, (size_t)fb);
    pt_encode(&cp, cv, opening + fb);
    size_t olen = (size_t)(fb + 1 + 2 * fb);
    unsigned char dig[64];
    c71_hash(contrib->alg, opening, olen, dig);
    memcpy(contrib->commitment, dig, (size_t)contrib->dlen);
    memcpy(commitment, dig, (size_t)contrib->dlen);
    contrib->state = 1;
    return c71_ok;
}

CCCryptorStatus CCCKG2OwnerGenerateShare(c71_owner_ref owner, const void *commitment,
                                         size_t commitmentLen, void *share, size_t shareLen) {
    if (!owner) return c71_param;
    if (owner->state != 0) return c71_seq;
    int fb = owner->fbytes, dl = owner->dlen;
    if (!commitment || commitmentLen != (size_t)dl || !share ||
        shareLen != (size_t)(2 * (1 + 2 * fb))) return c71_param;
    const c71_curve *cv = c71_get_curve(owner->bits);
    if (!cv || !c71_random_scalar(cv, &owner->scalar)) return c71_param;
    c71_pt g = { {0}, {0}, 0 }, op, qp;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&op, &g, &owner->scalar, cv);
    if (pt_inf(&op)) return c71_param;
    pt_mul(&qp, &op, &owner->scalar, cv);
    if (pt_inf(&qp)) return c71_param;
    unsigned char *sh = share;
    pt_encode(&op, cv, sh);
    pt_encode(&qp, cv, sh + 1 + 2 * fb);
    memcpy(owner->commitment, commitment, (size_t)dl);
    owner->state = 1;
    return c71_ok;
}

CCCryptorStatus CCCKG2ContributorFinish(c71_contrib_ref contrib, const void *share,
                                        size_t shareLen, void *opening, size_t openingLen,
                                        void *sharedKey, size_t sharedKeyLen,
                                        CCECCryptorRef *publicKey) {
    if (!contrib || !share || !opening || !publicKey ||
        (sharedKeyLen && !sharedKey)) return c71_param;
    const c71_curve *cv = c71_get_curve(contrib->bits);
    if (!cv) return c71_param;
    int fb = contrib->fbytes, dl = contrib->dlen;
    size_t plen = (size_t)(1 + 2 * fb);
    if (shareLen != 2 * plen || openingLen != (size_t)fb + plen) return c71_param;
    c71_pt op, qp;
    if (!pt_decode(share, cv, &op)) return c71_param;
    if (!pt_decode((const unsigned char *)share + plen, cv, &qp)) return c71_param;
    if (contrib->state != 1) return c71_seq;
    unsigned char *opn = opening;
    bn_to_be_fixed(&contrib->scalar, opn, (size_t)fb);
    c71_pt g = { {0}, {0}, 0 }, cp, pp, sp;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&cp, &g, &contrib->scalar, cv);
    pt_encode(&cp, cv, opn + fb);
    pt_add(&pp, &op, &cp, cv);
    if (pt_inf(&pp)) return c71_param;
    pt_mul(&sp, &op, &contrib->scalar, cv);
    if (pt_inf(&sp)) return c71_param;
    if (sharedKeyLen) {
        unsigned char seed[1 + 2 * 66 + 1 + 2 * 66 + 64];
        pt_encode(&sp, cv, seed);
        pt_encode(&qp, cv, seed + plen);
        memcpy(seed + 2 * plen, contrib->commitment, (size_t)dl);
        c71_expand(contrib->alg, seed, 2 * plen + (size_t)dl, sharedKey, sharedKeyLen);
    }
    CCCryptorStatus rc = c71_make_pub(contrib->bits, &pp, cv, publicKey);
    if (rc != c71_ok) return rc;
    contrib->state = 2;
    return c71_ok;
}

CCCryptorStatus CCCKG2OwnerFinish(c71_owner_ref owner, const void *opening,
                                  size_t openingLen, void *sharedKey, size_t sharedKeyLen,
                                  CCECCryptorRef *privateKey) {
    if (!owner || !opening || !privateKey || (sharedKeyLen && !sharedKey))
        return c71_param;
    const c71_curve *cv = c71_get_curve(owner->bits);
    if (!cv) return c71_param;
    int fb = owner->fbytes, dl = owner->dlen;
    size_t plen = (size_t)(1 + 2 * fb);
    if (openingLen != (size_t)fb + plen) return c71_param;
    if (owner->state != 1) return c71_seq;
    unsigned char dig[64];
    c71_hash(owner->alg, opening, openingLen, dig);
    if (memcmp(dig, owner->commitment, (size_t)dl)) return c71_decode;
    d4bn c;
    d4bn_from_be(&c, opening, (size_t)fb);
    if (!c.used || d4bn_cmp(&c, &cv->n) >= 0) return c71_decode;
    c71_pt cp;
    if (!pt_decode((const unsigned char *)opening + fb, cv, &cp)) return c71_decode;
    c71_pt g = { {0}, {0}, 0 }, chk;
    d4bn_copy(&g.x, &cv->gx); d4bn_copy(&g.y, &cv->gy);
    pt_mul(&chk, &g, &c, cv);
    if (pt_inf(&chk) || d4bn_cmp(&chk.x, &cp.x) || d4bn_cmp(&chk.y, &cp.y))
        return c71_decode;
    d4bn d; d4bn_add(&d, &owner->scalar, &c); d4bn_mod(&d, &d, &cv->n);
    if (!d.used) return c71_decode;
    c71_pt op, pp, sp, qp;
    pt_mul(&op, &g, &owner->scalar, cv);
    pt_add(&pp, &op, &cp, cv);
    if (pt_inf(&pp)) return c71_decode;
    pt_mul(&sp, &cp, &owner->scalar, cv);
    if (pt_inf(&sp)) return c71_decode;
    pt_mul(&qp, &op, &owner->scalar, cv);
    if (sharedKeyLen) {
        unsigned char seed[1 + 2 * 66 + 1 + 2 * 66 + 64];
        pt_encode(&sp, cv, seed);
        pt_encode(&qp, cv, seed + plen);
        memcpy(seed + 2 * plen, owner->commitment, (size_t)dl);
        c71_expand(owner->alg, seed, 2 * plen + (size_t)dl, sharedKey, sharedKeyLen);
    }
    CCCryptorStatus rc = c71_make_priv(owner->bits, &pp, &d, cv, privateKey);
    if (rc != c71_ok) return rc;
    owner->state = 2;
    return c71_ok;
}
