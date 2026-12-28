/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * IO80211VirtualRadio.cpp -- In-kernel simulated 802.11 radio and WPA2-PSK/WPA3 placeholder AP peer.
 *
 * Implements a self-contained, strictly MPL-2.0/BSD-clean IEEE 802.11i AP Authenticator:
 *   - SHA-1, HMAC-SHA1, PBKDF2-SHA1 (4096 iter), IEEE 802.11i PRF-384
 *   - SHA-256, HMAC-SHA256 and WPA3 placeholder PMK derivation (not SAE)
 *   - AES-128 block cipher, RFC 3394 AES-128 Key Wrap, AES-128-CCMP
 *   - Full EAPOL-Key 4-way handshake (M1 -> M2 MIC verify -> M3 wrapped GTK -> M4 MIC verify)
 *   - AES-128-CCMP data-frame encryption/decryption loopback verification
 */

#include <IOKit/IOLib.h>
#include "IO80211VirtualRadio.h"
#include <string.h>

#define super IO80211Controller
OSDefineMetaClassAndStructors(IO80211VirtualRadio, IO80211Controller)

/* ============================================================================
 * Compact self-contained SHA-1, HMAC-SHA1, PBKDF2-SHA1, PRF-384
 * ============================================================================ */

struct vr_sha1_ctx {
    uint32_t h[5];
    uint64_t bits;
    uint8_t  buf[64];
    uint32_t idx;
};

static inline uint32_t vr_rol32(uint32_t v, unsigned n)
{
    return (v << n) | (v >> (32 - n));
}

static inline uint32_t vr_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline void vr_put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v);
}

static inline void vr_put_be64(uint8_t *p, uint64_t v)
{
    vr_put_be32(p, (uint32_t)(v >> 32));
    vr_put_be32(p + 4, (uint32_t)(v & 0xffffffffu));
}

static inline uint64_t vr_be64(const uint8_t *p)
{
    return ((uint64_t)vr_be32(p) << 32) | (uint64_t)vr_be32(p + 4);
}

static void vr_sha1_block(struct vr_sha1_ctx *ctx, const uint8_t blk[64])
{
    uint32_t w[80];
    for (int i = 0; i < 16; i++)
        w[i] = vr_be32(blk + i * 4);
    for (int i = 16; i < 80; i++)
        w[i] = vr_rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    uint32_t a = ctx->h[0], b = ctx->h[1], c = ctx->h[2], d = ctx->h[3], e = ctx->h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;            k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;            k = 0xCA62C1D6u; }
        uint32_t t = vr_rol32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = vr_rol32(b, 30); b = a; a = t;
    }
    ctx->h[0] += a; ctx->h[1] += b; ctx->h[2] += c; ctx->h[3] += d; ctx->h[4] += e;
}

static void vr_sha1_init(struct vr_sha1_ctx *ctx)
{
    ctx->h[0] = 0x67452301u;
    ctx->h[1] = 0xEFCDAB89u;
    ctx->h[2] = 0x98BADCFEu;
    ctx->h[3] = 0x10325476u;
    ctx->h[4] = 0xC3D2E1F0u;
    ctx->bits = 0;
    ctx->idx = 0;
}

static void vr_sha1_update(struct vr_sha1_ctx *ctx, const uint8_t *data, size_t len)
{
    ctx->bits += (uint64_t)len * 8;
    while (len > 0) {
        size_t take = 64 - ctx->idx;
        if (take > len) take = len;
        memcpy(ctx->buf + ctx->idx, data, take);
        ctx->idx += (uint32_t)take;
        data += take;
        len -= take;
        if (ctx->idx == 64) {
            vr_sha1_block(ctx, ctx->buf);
            ctx->idx = 0;
        }
    }
}

static void vr_sha1_final(struct vr_sha1_ctx *ctx, uint8_t out[20])
{
    uint64_t bits = ctx->bits;
    uint8_t pad = 0x80;
    vr_sha1_update(ctx, &pad, 1);
    uint8_t zero = 0;
    while (ctx->idx != 56)
        vr_sha1_update(ctx, &zero, 1);
    uint8_t lenb[8];
    vr_put_be64(lenb, bits);
    vr_sha1_update(ctx, lenb, 8);
    for (int i = 0; i < 5; i++)
        vr_put_be32(out + i * 4, ctx->h[i]);
}

static void vr_hmac_sha1(const uint8_t *key, size_t keylen,
                         const uint8_t *msg, size_t msglen,
                         uint8_t out[20])
{
    uint8_t kbuf[64];
    memset(kbuf, 0, sizeof(kbuf));
    if (keylen > 64) {
        struct vr_sha1_ctx hc;
        vr_sha1_init(&hc);
        vr_sha1_update(&hc, key, keylen);
        vr_sha1_final(&hc, kbuf);
    } else {
        memcpy(kbuf, key, keylen);
    }

    uint8_t ipad[64], opad[64];
    for (int i = 0; i < 64; i++) {
        ipad[i] = kbuf[i] ^ 0x36;
        opad[i] = kbuf[i] ^ 0x5c;
    }

    uint8_t inner[20];
    struct vr_sha1_ctx c;
    vr_sha1_init(&c);
    vr_sha1_update(&c, ipad, 64);
    vr_sha1_update(&c, msg, msglen);
    vr_sha1_final(&c, inner);

    vr_sha1_init(&c);
    vr_sha1_update(&c, opad, 64);
    vr_sha1_update(&c, inner, 20);
    vr_sha1_final(&c, out);
}

/* ============================================================================
 * SHA-256, HMAC-SHA256 and WPA3 placeholder PMK derivation (not SAE)
 * ============================================================================ */

struct vr_sha256_ctx {
    uint32_t h[8];
    uint64_t bits;
    uint8_t  buf[64];
    uint32_t idx;
};

static inline uint32_t vr_rotr32(uint32_t v, unsigned n)
{
    return (v >> n) | (v << (32 - n));
}

static void vr_sha256_block(struct vr_sha256_ctx *ctx, const uint8_t blk[64])
{
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
        0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
        0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
        0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
        0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
        0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = vr_be32(blk + i * 4);
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = vr_rotr32(w[i - 15], 7) ^ vr_rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = vr_rotr32(w[i - 2], 17) ^ vr_rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = ctx->h[0], b = ctx->h[1], c = ctx->h[2], d = ctx->h[3];
    uint32_t e = ctx->h[4], f = ctx->h[5], g = ctx->h[6], h = ctx->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = vr_rotr32(e, 6) ^ vr_rotr32(e, 11) ^ vr_rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k[i] + w[i];
        uint32_t S0 = vr_rotr32(a, 2) ^ vr_rotr32(a, 13) ^ vr_rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->h[0] += a; ctx->h[1] += b; ctx->h[2] += c; ctx->h[3] += d;
    ctx->h[4] += e; ctx->h[5] += f; ctx->h[6] += g; ctx->h[7] += h;
}

static void vr_sha256_init(struct vr_sha256_ctx *ctx)
{
    ctx->h[0] = 0x6a09e667u; ctx->h[1] = 0xbb67ae85u;
    ctx->h[2] = 0x3c6ef372u; ctx->h[3] = 0xa54ff53au;
    ctx->h[4] = 0x510e527fu; ctx->h[5] = 0x9b05688cu;
    ctx->h[6] = 0x1f83d9abu; ctx->h[7] = 0x5be0cd19u;
    ctx->bits = 0;
    ctx->idx = 0;
}

static void vr_sha256_update(struct vr_sha256_ctx *ctx, const uint8_t *data, size_t len)
{
    ctx->bits += (uint64_t)len * 8;
    while (len > 0) {
        size_t take = 64 - ctx->idx;
        if (take > len) take = len;
        memcpy(ctx->buf + ctx->idx, data, take);
        ctx->idx += (uint32_t)take;
        data += take;
        len -= take;
        if (ctx->idx == 64) {
            vr_sha256_block(ctx, ctx->buf);
            ctx->idx = 0;
        }
    }
}

static void vr_sha256_final(struct vr_sha256_ctx *ctx, uint8_t out[32])
{
    uint64_t bits = ctx->bits;
    uint8_t pad = 0x80;
    vr_sha256_update(ctx, &pad, 1);
    uint8_t zero = 0;
    while (ctx->idx != 56)
        vr_sha256_update(ctx, &zero, 1);
    uint8_t lenb[8];
    vr_put_be64(lenb, bits);
    vr_sha256_update(ctx, lenb, 8);
    for (int i = 0; i < 8; i++)
        vr_put_be32(out + i * 4, ctx->h[i]);
}

static void vr_hmac_sha256(const uint8_t *key, size_t keylen,
                           const uint8_t *msg, size_t msglen,
                           uint8_t out[32])
{
    uint8_t kbuf[64];
    memset(kbuf, 0, sizeof(kbuf));
    if (keylen > 64) {
        struct vr_sha256_ctx hc;
        vr_sha256_init(&hc);
        vr_sha256_update(&hc, key, keylen);
        vr_sha256_final(&hc, kbuf);
    } else {
        memcpy(kbuf, key, keylen);
    }

    uint8_t ipad[64], opad[64];
    for (int i = 0; i < 64; i++) {
        ipad[i] = kbuf[i] ^ 0x36;
        opad[i] = kbuf[i] ^ 0x5c;
    }

    uint8_t inner[32];
    struct vr_sha256_ctx c;
    vr_sha256_init(&c);
    vr_sha256_update(&c, ipad, 64);
    vr_sha256_update(&c, msg, msglen);
    vr_sha256_final(&c, inner);

    vr_sha256_init(&c);
    vr_sha256_update(&c, opad, 64);
    vr_sha256_update(&c, inner, 32);
    vr_sha256_final(&c, out);
}

/* Placeholder WPA3-Personal PMK (not IEEE 802.11 SAE: no commit/confirm exchange). */
static void vr_wpa3_sae_derive_pmk(const char *passphrase,
                                   const uint8_t *ssid, size_t ssid_len,
                                   const uint8_t aa[6], const uint8_t spa[6],
                                   uint8_t out[32])
{
    uint8_t addr_pair[12];
    if (memcmp(aa, spa, 6) < 0) {
        memcpy(addr_pair, aa, 6);
        memcpy(addr_pair + 6, spa, 6);
    } else {
        memcpy(addr_pair, spa, 6);
        memcpy(addr_pair + 6, aa, 6);
    }
    if (ssid_len > IEEE80211_NWID_LEN)
        ssid_len = IEEE80211_NWID_LEN;

    size_t pass_len = strlen(passphrase);
    uint8_t pwe_input[64 + IEEE80211_NWID_LEN];
    if (pass_len > sizeof(pwe_input) - ssid_len)
        pass_len = sizeof(pwe_input) - ssid_len;
    memcpy(pwe_input, passphrase, pass_len);
    memcpy(pwe_input + pass_len, ssid, ssid_len);

    uint8_t pwe_seed[32];
    vr_hmac_sha256(addr_pair, sizeof(addr_pair), pwe_input, pass_len + ssid_len, pwe_seed);

    static const char label[] = "SAE KCK and PMK";
    uint8_t kdf_input[sizeof(label) - 1 + IEEE80211_NWID_LEN];
    memcpy(kdf_input, label, sizeof(label) - 1);
    memcpy(kdf_input + sizeof(label) - 1, ssid, ssid_len);
    vr_hmac_sha256(pwe_seed, sizeof(pwe_seed), kdf_input,
                   sizeof(label) - 1 + ssid_len, out);
}

static void vr_pbkdf2_sha1(const char *pass, const uint8_t *salt, size_t saltlen,
                           uint32_t iterations, uint8_t out[32])
{
    size_t passlen = strlen(pass);
    uint8_t u[20], t[20];
    uint8_t sb[IEEE80211_NWID_LEN + 4];
    if (saltlen > IEEE80211_NWID_LEN)
        saltlen = IEEE80211_NWID_LEN;
    memcpy(sb, salt, saltlen);

    for (uint32_t blk = 1; blk <= 2; blk++) {
        vr_put_be32(sb + saltlen, blk);
        vr_hmac_sha1((const uint8_t *)pass, passlen, sb, saltlen + 4, u);
        memcpy(t, u, 20);
        for (uint32_t iter = 1; iter < iterations; iter++) {
            vr_hmac_sha1((const uint8_t *)pass, passlen, u, 20, u);
            for (int j = 0; j < 20; j++)
                t[j] ^= u[j];
        }
        if (blk == 1)
            memcpy(out, t, 20);
        else
            memcpy(out + 20, t, 12);
    }
}

static void vr_prf384(const uint8_t pmk[32],
                      const uint8_t aa[6], const uint8_t spa[6],
                      const uint8_t anonce[32], const uint8_t snonce[32],
                      uint8_t ptk[48])
{
    static const char label[] = "Pairwise key expansion";
    uint8_t data[22 + 1 + 12 + 64 + 1];
    size_t pos = 0;
    memcpy(data + pos, label, 22); pos += 22;
    data[pos++] = 0x00;

    if (memcmp(aa, spa, 6) < 0) {
        memcpy(data + pos, aa, 6); pos += 6;
        memcpy(data + pos, spa, 6); pos += 6;
    } else {
        memcpy(data + pos, spa, 6); pos += 6;
        memcpy(data + pos, aa, 6); pos += 6;
    }
    if (memcmp(anonce, snonce, 32) < 0) {
        memcpy(data + pos, anonce, 32); pos += 32;
        memcpy(data + pos, snonce, 32); pos += 32;
    } else {
        memcpy(data + pos, snonce, 32); pos += 32;
        memcpy(data + pos, anonce, 32); pos += 32;
    }

    uint8_t digest[20];
    for (uint8_t i = 0; i < 3; i++) {
        data[pos] = i;
        vr_hmac_sha1(pmk, 32, data, pos + 1, digest);
        size_t take = (i < 2) ? 20 : 8;
        memcpy(ptk + i * 20, digest, take);
    }
}

/* ============================================================================
 * Compact AES-128, RFC 3394 Key Wrap, and AES-128-CCMP (FIPS 197 / IEEE 802.11i)
 * ============================================================================ */

static const uint8_t vr_sbox[256] = {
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

static inline uint8_t vr_xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00));
}

static void vr_aes128_expand(const uint8_t key[16], uint8_t rk[176])
{
    static const uint8_t rcon[10] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};
    memcpy(rk, key, 16);
    for (int i = 4; i < 44; i++) {
        uint8_t t[4];
        memcpy(t, rk + (i - 1) * 4, 4);
        if ((i % 4) == 0) {
            uint8_t tmp = t[0];
            t[0] = vr_sbox[t[1]] ^ rcon[(i / 4) - 1];
            t[1] = vr_sbox[t[2]];
            t[2] = vr_sbox[t[3]];
            t[3] = vr_sbox[tmp];
        }
        for (int j = 0; j < 4; j++)
            rk[i * 4 + j] = rk[(i - 4) * 4 + j] ^ t[j];
    }
}

static void vr_aes128_encrypt_block(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    for (int i = 0; i < 16; i++)
        s[i] = in[i] ^ rk[i];

    for (int r = 1; r <= 10; r++) {
        uint8_t t[16];
        for (int i = 0; i < 16; i++)
            s[i] = vr_sbox[s[i]];
        /* ShiftRows */
        t[0]  = s[0];  t[4]  = s[4];  t[8]  = s[8];  t[12] = s[12];
        t[1]  = s[5];  t[5]  = s[9];  t[9]  = s[13]; t[13] = s[1];
        t[2]  = s[10]; t[6]  = s[14]; t[10] = s[2];  t[14] = s[6];
        t[3]  = s[15]; t[7]  = s[3];  t[11] = s[7];  t[15] = s[11];

        if (r < 10) {
            for (int c = 0; c < 4; c++) {
                uint8_t a0 = t[c*4+0], a1 = t[c*4+1], a2 = t[c*4+2], a3 = t[c*4+3];
                uint8_t x = a0 ^ a1 ^ a2 ^ a3;
                s[c*4+0] = a0 ^ x ^ vr_xtime(a0 ^ a1);
                s[c*4+1] = a1 ^ x ^ vr_xtime(a1 ^ a2);
                s[c*4+2] = a2 ^ x ^ vr_xtime(a2 ^ a3);
                s[c*4+3] = a3 ^ x ^ vr_xtime(a3 ^ a0);
            }
        } else {
            memcpy(s, t, 16);
        }
        for (int i = 0; i < 16; i++)
            s[i] ^= rk[r * 16 + i];
    }
    memcpy(out, s, 16);
}

/* RFC 3394 AES-128 Key Wrap: wraps n 64-bit blocks into (n+1) 64-bit blocks */
static void vr_aes_key_wrap(const uint8_t kek[16], size_t n,
                            const uint8_t *plain, uint8_t *out)
{
    uint8_t rk[176];
    vr_aes128_expand(kek, rk);
    uint8_t a[8];
    memset(a, 0xA6, 8);
    memcpy(out + 8, plain, n * 8);

    uint8_t b[16], inb[16];
    for (uint64_t j = 0; j < 6; j++) {
        for (uint64_t i = 1; i <= n; i++) {
            memcpy(inb, a, 8);
            memcpy(inb + 8, out + i * 8, 8);
            vr_aes128_encrypt_block(rk, inb, b);
            uint64_t t = (n * j) + i;
            uint64_t msb = vr_be64(b) ^ t;
            vr_put_be64(a, msb);
            memcpy(out + i * 8, b + 8, 8);
        }
    }
    memcpy(out, a, 8);
}

/* Simplified AES-128-CCMP (CCM with 13-byte nonce, 8-byte MIC, L=2) */
static void vr_ccmp_encrypt(const uint8_t tk[16], const uint8_t nonce[13],
                            const uint8_t *plain, size_t len,
                            uint8_t *cipher, uint8_t mic[8])
{
    uint8_t rk[176];
    vr_aes128_expand(tk, rk);

    /* CBC-MAC B_0: flags=0x19 (M'=3 => 8-byte MIC, L'=1 => 2-byte len, no AAD) */
    uint8_t x[16], b[16];
    b[0] = 0x19;
    memcpy(b + 1, nonce, 13);
    b[14] = (uint8_t)((len >> 8) & 0xff);
    b[15] = (uint8_t)(len & 0xff);
    vr_aes128_encrypt_block(rk, b, x);

    for (size_t off = 0; off < len; off += 16) {
        memset(b, 0, 16);
        size_t chunk = (len - off < 16) ? (len - off) : 16;
        memcpy(b, plain + off, chunk);
        for (int i = 0; i < 16; i++)
            b[i] ^= x[i];
        vr_aes128_encrypt_block(rk, b, x);
    }

    /* CTR encrypt MIC with S_0 (counter=0) */
    uint8_t ctr[16], s0[16];
    ctr[0] = 0x01;
    memcpy(ctr + 1, nonce, 13);
    ctr[14] = 0; ctr[15] = 0;
    vr_aes128_encrypt_block(rk, ctr, s0);
    for (int i = 0; i < 8; i++)
        mic[i] = x[i] ^ s0[i];

    /* CTR encrypt payload starting at counter=1 */
    uint16_t cnt = 1;
    for (size_t off = 0; off < len; off += 16, cnt++) {
        ctr[14] = (uint8_t)(cnt >> 8);
        ctr[15] = (uint8_t)(cnt & 0xff);
        uint8_t ks[16];
        vr_aes128_encrypt_block(rk, ctr, ks);
        size_t chunk = (len - off < 16) ? (len - off) : 16;
        for (size_t i = 0; i < chunk; i++)
            cipher[off + i] = plain[off + i] ^ ks[i];
    }
}

static bool vr_ccmp_decrypt(const uint8_t tk[16], const uint8_t nonce[13],
                            const uint8_t *cipher, size_t len,
                            const uint8_t mic[8], uint8_t *plain)
{
    uint8_t rk[176];
    vr_aes128_expand(tk, rk);

    uint8_t ctr[16], s0[16];
    ctr[0] = 0x01;
    memcpy(ctr + 1, nonce, 13);
    ctr[14] = 0; ctr[15] = 0;
    vr_aes128_encrypt_block(rk, ctr, s0);

    uint16_t cnt = 1;
    for (size_t off = 0; off < len; off += 16, cnt++) {
        ctr[14] = (uint8_t)(cnt >> 8);
        ctr[15] = (uint8_t)(cnt & 0xff);
        uint8_t ks[16];
        vr_aes128_encrypt_block(rk, ctr, ks);
        size_t chunk = (len - off < 16) ? (len - off) : 16;
        for (size_t i = 0; i < chunk; i++)
            plain[off + i] = cipher[off + i] ^ ks[i];
    }

    /* Recompute CBC-MAC and compare MIC */
    uint8_t x[16], b[16];
    b[0] = 0x19;
    memcpy(b + 1, nonce, 13);
    b[14] = (uint8_t)((len >> 8) & 0xff);
    b[15] = (uint8_t)(len & 0xff);
    vr_aes128_encrypt_block(rk, b, x);

    for (size_t off = 0; off < len; off += 16) {
        memset(b, 0, 16);
        size_t chunk = (len - off < 16) ? (len - off) : 16;
        memcpy(b, plain + off, chunk);
        for (int i = 0; i < 16; i++)
            b[i] ^= x[i];
        vr_aes128_encrypt_block(rk, b, x);
    }

    uint8_t diff = 0;
    for (int i = 0; i < 8; i++)
        diff |= (uint8_t)((x[i] ^ s0[i]) ^ mic[i]);
    return diff == 0;
}

/* ============================================================================
 * Standard RSN Information Elements (IEEE 802.11i Tag 48)
 * ============================================================================ */

/* WPA2-PSK (CCMP group + CCMP pairwise + AKM PSK 00-0F-AC:2) */
static const uint8_t kRsnIeWpa2Psk[22] = {
    0x30, 0x14,             /* Tag=48 (RSN), Len=20 */
    0x01, 0x00,             /* Version 1 */
    0x00, 0x0f, 0xac, 0x04, /* Group cipher: CCMP */
    0x01, 0x00,             /* Pairwise count: 1 */
    0x00, 0x0f, 0xac, 0x04, /* Pairwise cipher: CCMP */
    0x01, 0x00,             /* AKM count: 1 */
    0x00, 0x0f, 0xac, 0x02, /* AKM: PSK */
    0x00, 0x00              /* RSN Capabilities */
};

/* WPA3 placeholder profile (CCMP group/pairwise, AKM SAE selector 00-0F-AC:8, MFP required; no SAE commit/confirm exchange) */
static const uint8_t kRsnIeWpa3Sae[22] = {
    0x30, 0x14,             /* Tag=48 (RSN), Len=20 */
    0x01, 0x00,             /* Version 1 */
    0x00, 0x0f, 0xac, 0x04, /* Group cipher: CCMP */
    0x01, 0x00,             /* Pairwise count: 1 */
    0x00, 0x0f, 0xac, 0x04, /* Pairwise cipher: CCMP */
    0x01, 0x00,             /* AKM count: 1 */
    0x00, 0x0f, 0xac, 0x08, /* AKM: SAE */
    0xc0, 0x00              /* RSN Caps: MFPR | MFPC */
};

/* ============================================================================
 * IO80211VirtualRadio Implementation
 * ============================================================================ */

bool IO80211VirtualRadio::init(OSDictionary *properties)
{
    if (!super::init(properties))
        return false;

    strlcpy(_driverName, "IO80211VirtualRadio", sizeof(_driverName));
    strlcpy(_countryCode, "US", sizeof(_countryCode));
    _ic.ic_caps = IO80211_CAP_2GHZ | IO80211_CAP_5GHZ |
                  IO80211_CAP_WPA2_PSK | IO80211_CAP_WPA3_SAE |
                  IO80211_CAP_CCMP | IO80211_CAP_VIRTUAL_RADIO;

    memset(_apBssid, 0, sizeof(_apBssid));
    memset(_apSsid, 0, sizeof(_apSsid));
    memset(_apPassphrase, 0, sizeof(_apPassphrase));
    _apSecurity = IO80211_SEC_NONE;
    _apRsnIeLen = 0;
    _replayCounter = 0;
    _hsStage = 0;
    _apKeyInstalled = false;
    _apPn = 1;
    return true;
}

bool IO80211VirtualRadio::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    /* Pre-populate initial scan cache so immediate inspection sees the RF environment */
    IOLockLock(_wifiLock);
    populateSimulatedBssLocked(NULL);
    IOLockUnlock(_wifiLock);

    registerService();
    IOLog("IO80211VirtualRadio: ready (virtual 802.11a/b/g/n/ac radio + WPA2-PSK/WPA3 placeholder PMK AP peer, not SAE)\n");
    return true;
}

IOReturn IO80211VirtualRadio::getHardwareAddress(IOEthernetAddress *addrP)
{
    if (!addrP)
        return kIOReturnBadArgument;
    /* Locally administered EdenOS Wi-Fi STA MAC */
    static const uint8_t kStaMac[6] = {0x02, 0xed, 0xe0, 0x80, 0x21, 0x01};
    memcpy(addrP->bytes, kStaMac, 6);
    return kIOReturnSuccess;
}

void IO80211VirtualRadio::populateSimulatedBssLocked(const struct io80211_scan_req *req)
{
    struct ap_def {
        const char *ssid;
        uint8_t     bssid[6];
        uint32_t    channel;
        uint32_t    band;
        uint32_t    width;
        int32_t     rssi;
        int32_t     noise;
        uint32_t    security;
        uint32_t    rate;
        const uint8_t *rsn;
        uint32_t    rsn_len;
    };

    static const struct ap_def kAps[3] = {
        {
            "EdenOS-Lab-WPA2",
            {0x02, 0xed, 0xe0, 0x80, 0x21, 0x11},
            36, IEEE80211_BAND_5GHZ, IEEE80211_WIDTH_80MHZ,
            -42, -95, IO80211_SEC_WPA2_PERSONAL, 866,
            kRsnIeWpa2Psk, sizeof(kRsnIeWpa2Psk)
        },
        {
            "EdenOS-Guest-Open",
            {0x02, 0xed, 0xe0, 0x80, 0x21, 0x12},
            6, IEEE80211_BAND_2GHZ, IEEE80211_WIDTH_20MHZ,
            -58, -94, IO80211_SEC_NONE, 144,
            NULL, 0
        },
        {
            "EdenOS-Lab-WPA3",
            {0x02, 0xed, 0xe0, 0x80, 0x21, 0x13},
            149, IEEE80211_BAND_5GHZ, IEEE80211_WIDTH_80MHZ,
            -47, -96, IO80211_SEC_WPA3_PERSONAL, 866,
            kRsnIeWpa3Sae, sizeof(kRsnIeWpa3Sae)
        }
    };

    clearScanCacheLocked();
    uint64_t nowNs = 0;
    clock_get_uptime(&nowNs);
    uint64_t nowMs = nowNs / 1000000ULL;

    for (int i = 0; i < 3; i++) {
        size_t slen = strlen(kAps[i].ssid);
        if (req && req->ssid_len > 0) {
            if (req->ssid_len != slen || memcmp(req->ssid, kAps[i].ssid, slen) != 0)
                continue;
        }
        struct io80211_bss_info bss;
        memset(&bss, 0, sizeof(bss));
        memcpy(bss.bssid, kAps[i].bssid, 6);
        bss.beacon_interval = 100;
        memcpy(bss.ssid, kAps[i].ssid, slen);
        bss.ssid_len = (uint32_t)slen;
        bss.channel = kAps[i].channel;
        bss.band = kAps[i].band;
        bss.chan_width = kAps[i].width;
        bss.rssi = kAps[i].rssi;
        bss.noise = kAps[i].noise;
        bss.capinfo = 0x0401 | (kAps[i].security != IO80211_SEC_NONE ? 0x0010 : 0);
        bss.security = kAps[i].security;
        bss.tx_rate_mbps = kAps[i].rate;
        if (kAps[i].rsn && kAps[i].rsn_len <= IEEE80211_RSN_IE_MAX) {
            bss.rsn_ie_len = kAps[i].rsn_len;
            memcpy(bss.rsn_ie, kAps[i].rsn, kAps[i].rsn_len);
        }
        bss.last_seen_ms = nowMs;
        addScanResultLocked(&bss);
    }
}

IOReturn IO80211VirtualRadio::onSetRadioPower(bool on)
{
    if (!on) {
        _hsStage = 0;
        _apKeyInstalled = false;
    } else {
        populateSimulatedBssLocked(NULL);
    }
    return kIOReturnSuccess;
}

IOReturn IO80211VirtualRadio::onStartScan(const struct io80211_scan_req *req)
{
    populateSimulatedBssLocked(req);
    return kIOReturnSuccess;
}

/*
 * Build and enqueue IEEE 802.11i EAPOL-Key Message 1 (99 bytes):
 *   [0]     Protocol Version = 2 (802.1X-2004)
 *   [1]     Packet Type = 3 (EAPOL-Key)
 *   [2..3]  Body Length = 95 (big-endian)
 *   [4]     Descriptor Type = 2 (RSN)
 *   [5..6]  Key Info = 0x008A (Version=2 HMAC-SHA1/AES, Pairwise=1, KeyACK=1)
 *   [7..8]  Key Length = 16 (AES-128 CCMP)
 *   [9..16] Replay Counter (big-endian)
 *   [17..48] ANonce (32 bytes)
 *   [49..96] Key IV / RSC / Reserved / MIC (all zero in M1)
 *   [97..98] Key Data Length = 0
 */
void IO80211VirtualRadio::sendEapolM1Locked()
{
    uint64_t t = 0;
    clock_get_uptime(&t);
    for (int i = 0; i < 32; i++) {
        _anonce[i] = (uint8_t)((t >> ((i & 7) * 8)) ^ (0xA5 + i * 17));
        _gtk[i & 15] = (uint8_t)((t >> (((i + 3) & 7) * 8)) ^ (0x5C + i * 29));
    }

    _replayCounter = 1;
    uint8_t m1[99];
    memset(m1, 0, sizeof(m1));
    m1[0] = 0x02; /* EAPOL v2 */
    m1[1] = 0x03; /* EAPOL-Key */
    m1[2] = 0x00; m1[3] = 95;
    m1[4] = 0x02; /* RSN Key Descriptor */
    m1[5] = 0x00; m1[6] = 0x8A; /* Pairwise | ACK | Version=2 */
    m1[7] = 0x00; m1[8] = 16;   /* Key Length = 16 */
    vr_put_be64(m1 + 9, _replayCounter);
    memcpy(m1 + 17, _anonce, 32);

    _hsStage = 1;
    enqueueRxEapolLocked(_apBssid, m1, sizeof(m1));
}

bool IO80211VirtualRadio::handleEapolM2Locked(const uint8_t *frame, uint16_t len)
{
    if (len < 99 || frame[1] != 0x03 || frame[4] != 0x02)
        return false;

    uint16_t keyInfo = ((uint16_t)frame[5] << 8) | frame[6];
    /* Expect Pairwise (0x0008) | MIC (0x0100) */
    if ((keyInfo & 0x0108) != 0x0108)
        return false;

    uint64_t rc = vr_be64(frame + 9);
    if (rc != _replayCounter)
        return false;

    memcpy(_snonce, frame + 17, 32);

    /* Derive AP-side PTK = PRF-384(PMK, "Pairwise key expansion", min/max MACs, min/max Nonces) */
    vr_prf384(_pmk, _apBssid, _ic.ic_myaddr, _anonce, _snonce, _ptk);

    /* Verify M2 HMAC-SHA1-128 MIC using KCK (_ptk[0..15]) */
    uint8_t copy[IEEE80211_EAPOL_MAX_LEN];
    if (len > sizeof(copy))
        return false;
    memcpy(copy, frame, len);
    uint8_t rxMic[16];
    memcpy(rxMic, copy + 81, 16);
    memset(copy + 81, 0, 16);

    uint8_t calcMic[20];
    vr_hmac_sha1(_ptk, 16, copy, len, calcMic);

    uint8_t diff = 0;
    for (int i = 0; i < 16; i++)
        diff |= (uint8_t)(calcMic[i] ^ rxMic[i]);
    if (diff != 0) {
        IOLog("IO80211VirtualRadio: EAPOL M2 MIC verification FAILED (wrong passphrase)\n");
        _hsStage = 0;
        return false;
    }

    /* M2 verified! Build EAPOL-Key M3 with RSN IE + AES-Key-Wrapped GTK KDE */
    /* Plain Key Data (padded to multiple of 8 bytes):
     *   RSN IE (22 bytes) + GTK KDE (24 bytes: dd 16 00-0f-ac 01 01 00 <16-byte GTK>) + 2-byte pad (dd 00) = 48 bytes (6 blocks) */
    uint8_t keyDataPlain[48];
    memset(keyDataPlain, 0, sizeof(keyDataPlain));
    size_t kdPos = 0;
    memcpy(keyDataPlain + kdPos, _apRsnIe, _apRsnIeLen);
    kdPos += _apRsnIeLen; /* 22 */
    keyDataPlain[kdPos++] = 0xdd;
    keyDataPlain[kdPos++] = 22;
    keyDataPlain[kdPos++] = 0x00;
    keyDataPlain[kdPos++] = 0x0f;
    keyDataPlain[kdPos++] = 0xac;
    keyDataPlain[kdPos++] = 0x01; /* GTK KDE */
    keyDataPlain[kdPos++] = 0x01; /* KeyID=1 */
    keyDataPlain[kdPos++] = 0x00; /* Reserved */
    memcpy(keyDataPlain + kdPos, _gtk, 16);
    kdPos += 16; /* 46 */
    keyDataPlain[kdPos++] = 0xdd; /* 802.11i padding */
    keyDataPlain[kdPos++] = 0x00; /* 48 */

    uint8_t wrapped[56]; /* (6 + 1) * 8 = 56 bytes */
    vr_aes_key_wrap(_ptk + 16, 6, keyDataPlain, wrapped);

    _replayCounter = 2;
    uint16_t m3Len = (uint16_t)(99 + sizeof(wrapped));
    uint8_t m3[99 + 56];
    memset(m3, 0, sizeof(m3));
    m3[0] = 0x02;
    m3[1] = 0x03;
    m3[2] = (uint8_t)((m3Len - 4) >> 8);
    m3[3] = (uint8_t)((m3Len - 4) & 0xff);
    m3[4] = 0x02; /* RSN */
    /* Key Info = 0x13CA: EncryptedKeyData(0x1000)|Secure(0x0200)|MIC(0x0100)|ACK(0x0080)|Install(0x0040)|Pairwise(0x0008)|Ver=2 */
    m3[5] = 0x13; m3[6] = 0xCA;
    m3[7] = 0x00; m3[8] = 16;
    vr_put_be64(m3 + 9, _replayCounter);
    memcpy(m3 + 17, _anonce, 32);
    m3[97] = 0x00; m3[98] = (uint8_t)sizeof(wrapped);
    memcpy(m3 + 99, wrapped, sizeof(wrapped));

    uint8_t m3Mic[20];
    vr_hmac_sha1(_ptk, 16, m3, m3Len, m3Mic);
    memcpy(m3 + 81, m3Mic, 16);

    _hsStage = 2;
    enqueueRxEapolLocked(_apBssid, m3, m3Len);
    return true;
}

bool IO80211VirtualRadio::handleEapolM4Locked(const uint8_t *frame, uint16_t len)
{
    if (len < 99 || frame[1] != 0x03 || frame[4] != 0x02)
        return false;

    uint16_t keyInfo = ((uint16_t)frame[5] << 8) | frame[6];
    /* Expect Secure(0x0200) | MIC(0x0100) | Pairwise(0x0008) */
    if ((keyInfo & 0x0308) != 0x0308)
        return false;

    uint64_t rc = vr_be64(frame + 9);
    if (rc != _replayCounter)
        return false;

    uint8_t copy[IEEE80211_EAPOL_MAX_LEN];
    if (len > sizeof(copy))
        return false;
    memcpy(copy, frame, len);
    uint8_t rxMic[16];
    memcpy(rxMic, copy + 81, 16);
    memset(copy + 81, 0, 16);

    uint8_t calcMic[20];
    vr_hmac_sha1(_ptk, 16, copy, len, calcMic);

    uint8_t diff = 0;
    for (int i = 0; i < 16; i++)
        diff |= (uint8_t)(calcMic[i] ^ rxMic[i]);
    if (diff != 0) {
        IOLog("IO80211VirtualRadio: EAPOL M4 MIC verification FAILED\n");
        return false;
    }

    _hsStage = 3;
    _apKeyInstalled = true;
    IOLog("IO80211VirtualRadio: 4-way WPA2-PSK EAPOL handshake COMPLETE for SSID=%s\n", _apSsid);
    return true;
}

IOReturn IO80211VirtualRadio::onRequestAssoc(const struct io80211_assoc_req *req,
                                             const struct io80211_bss_info *matchedBss)
{
    (void)req;
    if (!matchedBss)
        return kIOReturnBadArgument;

    memcpy(_apBssid, matchedBss->bssid, IEEE80211_ADDR_LEN);
    memset(_apSsid, 0, sizeof(_apSsid));
    memcpy(_apSsid, matchedBss->ssid, matchedBss->ssid_len);
    _apSecurity = matchedBss->security;
    _apRsnIeLen = matchedBss->rsn_ie_len;
    memcpy(_apRsnIe, matchedBss->rsn_ie, matchedBss->rsn_ie_len);
    _hsStage = 0;
    _apKeyInstalled = false;
    _apPn = 1;

    if (_apSecurity == IO80211_SEC_WPA2_PERSONAL) {
        strlcpy(_apPassphrase, "EdenWiFi2026!", sizeof(_apPassphrase));
        vr_pbkdf2_sha1(_apPassphrase, matchedBss->ssid, matchedBss->ssid_len, 4096, _pmk);
        sendEapolM1Locked();
    } else if (_apSecurity == IO80211_SEC_WPA3_PERSONAL) {
        strlcpy(_apPassphrase, "EdenSAE2026!", sizeof(_apPassphrase));
        vr_wpa3_sae_derive_pmk(_apPassphrase, matchedBss->ssid, matchedBss->ssid_len,
                               _apBssid, _ic.ic_myaddr, _pmk);
        sendEapolM1Locked();
    }
    return kIOReturnSuccess;
}

IOReturn IO80211VirtualRadio::onRequestDisassoc()
{
    _hsStage = 0;
    _apKeyInstalled = false;
    memset(_pmk, 0, sizeof(_pmk));
    memset(_ptk, 0, sizeof(_ptk));
    memset(_gtk, 0, sizeof(_gtk));
    return kIOReturnSuccess;
}

IOReturn IO80211VirtualRadio::onTransmitEapol(const struct io80211_eapol_frame *frame)
{
    if (!frame || frame->length < 4)
        return kIOReturnBadArgument;

    if (_hsStage == 1) {
        return handleEapolM2Locked(frame->data, frame->length)
            ? kIOReturnSuccess : kIOReturnNotPrivileged;
    }
    if (_hsStage == 2) {
        return handleEapolM4Locked(frame->data, frame->length)
            ? kIOReturnSuccess : kIOReturnNotPrivileged;
    }
    return kIOReturnNotReady;
}

IOReturn IO80211VirtualRadio::onInstallKey(const struct io80211_key_req *req)
{
    if (!req)
        return kIOReturnBadArgument;
    if ((req->flags & IEEE80211_KEY_PAIRWISE) && req->cipher == IEEE80211_CIPHER_CCMP) {
        /* Verify STA installed TK matches AP-derived TK (_ptk[32..47]) */
        if (_apSecurity != IO80211_SEC_NONE && _hsStage == 3 && req->key_len == 16) {
            if (memcmp(req->key, _ptk + 32, 16) != 0) {
                IOLog("IO80211VirtualRadio: pairwise TK mismatch!\n");
                return kIOReturnBadArgument;
            }
            _apKeyInstalled = true;
        }
    }
    return kIOReturnSuccess;
}

IOReturn IO80211VirtualRadio::onDeleteKey(uint32_t keyId, bool pairwise)
{
    (void)keyId;
    if (pairwise)
        _apKeyInstalled = false;
    return kIOReturnSuccess;
}

IOReturn IO80211VirtualRadio::onDataLoopbackTest(struct io80211_data_loopback *req)
{
    if (!req || req->length == 0 || req->length > IEEE80211_DATA_LOOPBACK_MAX)
        return kIOReturnBadArgument;

    _txFrames++;
    _rxFrames++;

    if (_apSecurity == IO80211_SEC_NONE) {
        req->verified_ccmp = 0;
        return kIOReturnSuccess;
    }

    if (!_apKeyInstalled || !_ic.ic_bss.ni_pairwise_key.k_valid ||
        _ic.ic_bss.ni_pairwise_key.k_len != 16) {
        return kIOReturnNotReady;
    }

    /* STA encrypts payload with its installed pairwise TK; AP decrypts & checks MIC with _ptk[32..47] */
    uint8_t nonce[13];
    nonce[0] = 0x00; /* Priority = 0 */
    memcpy(nonce + 1, _ic.ic_myaddr, 6);
    uint64_t pn = ++_apPn;
    for (int i = 0; i < 6; i++)
        nonce[7 + i] = (uint8_t)((pn >> (40 - i * 8)) & 0xff);

    uint8_t cipher[IEEE80211_DATA_LOOPBACK_MAX];
    uint8_t decrypted[IEEE80211_DATA_LOOPBACK_MAX];
    uint8_t mic[8];

    vr_ccmp_encrypt(_ic.ic_bss.ni_pairwise_key.k_key, nonce, req->payload, req->length, cipher, mic);
    _ccmpEncOk++;

    if (!vr_ccmp_decrypt(_ptk + 32, nonce, cipher, req->length, mic, decrypted)) {
        req->verified_ccmp = 0;
        return kIOReturnError;
    }
    if (memcmp(decrypted, req->payload, req->length) != 0) {
        req->verified_ccmp = 0;
        return kIOReturnError;
    }

    _ccmpDecOk++;
    memcpy(req->payload, decrypted, req->length);
    req->verified_ccmp = 1;
    return kIOReturnSuccess;
}
