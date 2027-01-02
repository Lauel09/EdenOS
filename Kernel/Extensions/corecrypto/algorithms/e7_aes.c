/*
 * E7 clean-room AES (FIPS 197) and ECB/CBC modes (SP 800-38A) for the kernel
 * corecrypto KPI.  Struct layouts and mode signatures come only from Apple's
 * published xnu headers (corecrypto/ccmode.h, ccmode_impl.h, ccaes.h, APSL);
 * the algorithm is written from FIPS 197 / NIST SP 800-38A.  No Apple
 * corecrypto source and no Darling/GPL code was read or copied.
 */
#include <corecrypto/ccmode.h>
#include <corecrypto/ccaes.h>
#include <stdint.h>
#include <string.h>
#include "e7_aes_internal.h"

/* Legacy AES128_* context contract (11 round keys of 16 bytes for AES-128).
 * Declared locally so the old unknown-origin aes128.h can be deleted. */
struct eden_mode_aes128_ctx { uint8_t RoundKey[176]; };
struct eden_cbc_iv { uint8_t b[16]; };
void AES128_set_key(struct eden_mode_aes128_ctx *ctx, const void *key);
void AES128_ECB_encrypt(const struct eden_mode_aes128_ctx *ctx, unsigned long nb, const void *in, void *out);
void AES128_ECB_decrypt(const struct eden_mode_aes128_ctx *ctx, unsigned long nb, const void *in, void *out);
void AES128_CBC_encrypt(const struct eden_mode_aes128_ctx *ctx, struct eden_cbc_iv *iv, unsigned long nb, const void *in, void *out);
void AES128_CBC_decrypt(const struct eden_mode_aes128_ctx *ctx, struct eden_cbc_iv *iv, unsigned long nb, const void *in, void *out);

static const uint8_t sbox[256] = {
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
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};
static const uint8_t inv_sbox[256] = {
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
0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

/* struct e7_aes_ctx defined in e7_aes_internal.h */

static uint8_t gmul(uint8_t a, uint8_t b)
{
    uint8_t p = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1) p ^= a;
        uint8_t hi = (uint8_t)(a & 0x80);
        a = (uint8_t)(a << 1);
        if (hi) a ^= 0x1b;
        b = (uint8_t)(b >> 1);
    }
    return p;
}

static int e7_set_key(struct e7_aes_ctx *ctx, size_t klen, const void *key)
{
    if (klen != 16 && klen != 24 && klen != 32) return -1;
    unsigned nk = (unsigned)(klen / 4);
    ctx->nr = nk + 6;
    unsigned total = 4 * (ctx->nr + 1);
    uint8_t *w = ctx->rk;
    memcpy(w, key, klen);
    static const uint8_t rcon[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36 };
    for (unsigned i = nk; i < total; i++) {
        uint8_t t[4];
        t[0] = w[4*i-4]; t[1] = w[4*i-3]; t[2] = w[4*i-2]; t[3] = w[4*i-1];
        if (i % nk == 0) {
            uint8_t x = t[0];
            t[0] = (uint8_t)(sbox[t[1]] ^ rcon[i/nk - 1]);
            t[1] = sbox[t[2]]; t[2] = sbox[t[3]]; t[3] = sbox[x];
        } else if (nk > 6 && i % nk == 4) {
            for (int j = 0; j < 4; j++) t[j] = sbox[t[j]];
        }
        for (int j = 0; j < 4; j++) w[4*i+j] = (uint8_t)(w[4*(i-nk)+j] ^ t[j]);
    }
    return 0;
}

static void e7_block_encrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out)
{
    uint8_t s[16];
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ ctx->rk[i]);
    for (unsigned r = 1; r <= ctx->nr; r++) {
        for (int i = 0; i < 16; i++) s[i] = sbox[s[i]];
        uint8_t t;
        t=s[1]; s[1]=s[5]; s[5]=s[9]; s[9]=s[13]; s[13]=t;
        t=s[2]; s[2]=s[10]; s[10]=t; t=s[6]; s[6]=s[14]; s[14]=t;
        t=s[15]; s[15]=s[11]; s[11]=s[7]; s[7]=s[3]; s[3]=t;
        if (r != ctx->nr) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = s + 4*c;
                uint8_t a0=p[0],a1=p[1],a2=p[2],a3=p[3];
                p[0]=(uint8_t)(gmul(a0,2)^gmul(a1,3)^a2^a3);
                p[1]=(uint8_t)(a0^gmul(a1,2)^gmul(a2,3)^a3);
                p[2]=(uint8_t)(a0^a1^gmul(a2,2)^gmul(a3,3));
                p[3]=(uint8_t)(gmul(a0,3)^a1^a2^gmul(a3,2));
            }
        }
        const uint8_t *rk = ctx->rk + 16*r;
        for (int i = 0; i < 16; i++) s[i] ^= rk[i];
    }
    memcpy(out, s, 16);
}

static void e7_block_decrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out)
{
    uint8_t s[16];
    const uint8_t *rk = ctx->rk + 16*ctx->nr;
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[i]);
    for (unsigned r = ctx->nr; r > 0; r--) {
        uint8_t t;
        t=s[13]; s[13]=s[9]; s[9]=s[5]; s[5]=s[1]; s[1]=t;
        t=s[2]; s[2]=s[10]; s[10]=t; t=s[6]; s[6]=s[14]; s[14]=t;
        t=s[3]; s[3]=s[7]; s[7]=s[11]; s[11]=s[15]; s[15]=t;
        for (int i = 0; i < 16; i++) s[i] = inv_sbox[s[i]];
        rk = ctx->rk + 16*(r-1);
        for (int i = 0; i < 16; i++) s[i] ^= rk[i];
        if (r > 1) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = s + 4*c;
                uint8_t a0=p[0],a1=p[1],a2=p[2],a3=p[3];
                p[0]=(uint8_t)(gmul(a0,14)^gmul(a1,11)^gmul(a2,13)^gmul(a3,9));
                p[1]=(uint8_t)(gmul(a0,9)^gmul(a1,14)^gmul(a2,11)^gmul(a3,13));
                p[2]=(uint8_t)(gmul(a0,13)^gmul(a1,9)^gmul(a2,14)^gmul(a3,11));
                p[3]=(uint8_t)(gmul(a0,11)^gmul(a1,13)^gmul(a2,9)^gmul(a3,14));
            }
        }
    }
    memcpy(out, s, 16);
}

/* ---- ccmode_ecb / ccmode_cbc adapters (xnu header contract) ------------- */
static int e7_ecb_init(const struct ccmode_ecb *m, ccecb_ctx *c, size_t kl, const void *k)
{ (void)m; return e7_set_key((struct e7_aes_ctx *)c, kl, k); }
static int e7_ecb_enc(const ccecb_ctx *c, size_t nb, const void *in, void *out)
{
    const struct e7_aes_ctx *x = (const struct e7_aes_ctx *)c;
    const uint8_t *p = in; uint8_t *q = out;
    for (size_t i = 0; i < nb; i++) { e7_block_encrypt(x, p, q); p += 16; q += 16; }
    return 0;
}
static int e7_ecb_dec(const ccecb_ctx *c, size_t nb, const void *in, void *out)
{
    const struct e7_aes_ctx *x = (const struct e7_aes_ctx *)c;
    const uint8_t *p = in; uint8_t *q = out;
    for (size_t i = 0; i < nb; i++) { e7_block_decrypt(x, p, q); p += 16; q += 16; }
    return 0;
}
static int e7_cbc_init(const struct ccmode_cbc *m, cccbc_ctx *c, size_t kl, const void *k)
{ (void)m; return e7_set_key((struct e7_aes_ctx *)c, kl, k); }
static int e7_cbc_enc(const cccbc_ctx *c, cccbc_iv *iv, size_t nb, const void *in, void *out)
{
    const struct e7_aes_ctx *x = (const struct e7_aes_ctx *)c;
    uint8_t v[16]; memcpy(v, iv, 16);
    const uint8_t *p = in; uint8_t *q = out; uint8_t b[16];
    for (size_t i = 0; i < nb; i++) {
        for (int j = 0; j < 16; j++) b[j] = (uint8_t)(p[j] ^ v[j]);
        e7_block_encrypt(x, b, q);
        memcpy(v, q, 16); p += 16; q += 16;
    }
    memcpy(iv, v, 16);
    return 0;
}
static int e7_cbc_dec(const cccbc_ctx *c, cccbc_iv *iv, size_t nb, const void *in, void *out)
{
    const struct e7_aes_ctx *x = (const struct e7_aes_ctx *)c;
    uint8_t v[16]; memcpy(v, iv, 16);
    const uint8_t *p = in; uint8_t *q = out; uint8_t b[16];
    for (size_t i = 0; i < nb; i++) {
        memcpy(b, p, 16);
        e7_block_decrypt(x, b, q);
        for (int j = 0; j < 16; j++) q[j] ^= v[j];
        memcpy(v, b, 16); p += 16; q += 16;
    }
    memcpy(iv, v, 16);
    return 0;
}

const struct ccmode_ecb eden_aes_ecb_encrypt = { sizeof(struct e7_aes_ctx), 16, e7_ecb_init, e7_ecb_enc };
const struct ccmode_ecb eden_aes_ecb_decrypt = { sizeof(struct e7_aes_ctx), 16, e7_ecb_init, e7_ecb_dec };
const struct ccmode_cbc eden_aes_cbc_encrypt = { sizeof(struct e7_aes_ctx), 16, e7_cbc_init, e7_cbc_enc, NULL };
const struct ccmode_cbc eden_aes_cbc_decrypt = { sizeof(struct e7_aes_ctx), 16, e7_cbc_init, e7_cbc_dec, NULL };

/* ---- legacy AES128_* selectors (aes128.h contract) ---------------------- */
/* The legacy context (aes128.h) holds only 176 bytes of round keys, so use a
 * temporary full context and copy just the key schedule. */
static void e7_legacy_load(struct e7_aes_ctx *tmp, const struct eden_mode_aes128_ctx *ctx)
{
    memcpy(tmp->rk, ctx->RoundKey, 176);
    tmp->nr = 10;
}
void AES128_set_key(struct eden_mode_aes128_ctx *ctx, const void *key)
{
    struct e7_aes_ctx tmp;
    e7_set_key(&tmp, 16, key);
    memcpy(ctx->RoundKey, tmp.rk, 176);
}
void AES128_ECB_encrypt(const struct eden_mode_aes128_ctx *ctx, unsigned long nb, const void *in, void *out)
{
    struct e7_aes_ctx tmp; e7_legacy_load(&tmp, ctx);
    e7_ecb_enc((const ccecb_ctx *)&tmp, nb, in, out);
}
void AES128_ECB_decrypt(const struct eden_mode_aes128_ctx *ctx, unsigned long nb, const void *in, void *out)
{
    struct e7_aes_ctx tmp; e7_legacy_load(&tmp, ctx);
    e7_ecb_dec((const ccecb_ctx *)&tmp, nb, in, out);
}
void AES128_CBC_encrypt(const struct eden_mode_aes128_ctx *ctx, struct eden_cbc_iv *iv, unsigned long nb, const void *in, void *out)
{
    struct e7_aes_ctx tmp; e7_legacy_load(&tmp, ctx);
    e7_cbc_enc((const cccbc_ctx *)&tmp, (cccbc_iv *)iv, nb, in, out);
}
void AES128_CBC_decrypt(const struct eden_mode_aes128_ctx *ctx, struct eden_cbc_iv *iv, unsigned long nb, const void *in, void *out)
{
    struct e7_aes_ctx tmp; e7_legacy_load(&tmp, ctx);
    e7_cbc_dec((const cccbc_ctx *)&tmp, (cccbc_iv *)iv, nb, in, out);
}

int e7_aes_set_key(struct e7_aes_ctx *ctx, size_t klen, const void *key)
{ return e7_set_key(ctx, klen, key); }
void e7_aes_block_encrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out)
{ e7_block_encrypt(ctx, in, out); }
void e7_aes_block_decrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out)
{ e7_block_decrypt(ctx, in, out); }
