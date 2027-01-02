/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Clean-room IEEE 1619-2007 / NIST SP 800-38E AES-XTS (128-bit and 256-bit)
 * for the EdenOS kernel corecrypto KPI.
 *
 * Built strictly on top of the clean-room AES block cipher in e7_aes.c and
 * the public XNU ccmode_xts / aesxts.h struct contracts.  Supports in-place
 * encryption/decryption (in == out) as required by vm_swap_encrypt/decrypt.
 */
#include <corecrypto/ccmode.h>
#include <corecrypto/ccaes.h>
#include <corecrypto/ccpad.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "e7_aes_internal.h"

#if defined(KERNEL) || defined(CC_KERNEL)
#include <libkern/crypto/aesxts.h>
#endif

struct e7_aes_xts_ctx {
    struct e7_aes_ctx data_ctx;
    struct e7_aes_ctx tweak_ctx;
};

struct e7_aes_xts_tweak {
    uint8_t t[16];
};

_Static_assert(sizeof(struct e7_aes_xts_tweak) == 16,
    "AES-XTS tweak must be exactly one 16-byte AES block");
_Static_assert(_Alignof(struct e7_aes_xts_tweak) <= 16,
    "AES-XTS tweak alignment must fit within 16-byte ccxts_tweak");

#if defined(KERNEL) || defined(CC_KERNEL)
_Static_assert(sizeof(struct e7_aes_xts_ctx) <= sizeof(((symmetric_xts *)0)->enc),
    "e7_aes_xts_ctx exceeds symmetric_xts.enc buffer");
_Static_assert(sizeof(struct e7_aes_xts_ctx) <= sizeof(((symmetric_xts *)0)->dec),
    "e7_aes_xts_ctx exceeds symmetric_xts.dec buffer");
#endif

/* Multiply a 128-bit tweak by alpha (x) in GF(2^128) modulo x^128 + x^7 + x^2 + x + 1 (0x87). */
static void
e7_xts_mul_alpha(uint8_t t[16])
{
    uint8_t carry = 0;
    for (int i = 0; i < 16; i++) {
        uint8_t next_carry = (uint8_t)(t[i] >> 7);
        t[i] = (uint8_t)((t[i] << 1) | carry);
        carry = next_carry;
    }
    if (carry) {
        t[0] ^= 0x87;
    }
}

static int
e7_xts_init(const struct ccmode_xts *xts, ccxts_ctx *ctx,
            size_t key_nbytes, const void *data_key, const void *tweak_key)
{
    (void)xts;
    if (!ctx || !data_key || !tweak_key) {
        return -1;
    }
    if (key_nbytes != 16 && key_nbytes != 32) {
        return -1;
    }
    struct e7_aes_xts_ctx *x = (struct e7_aes_xts_ctx *)ctx;
    if (e7_aes_set_key(&x->data_ctx, key_nbytes, data_key) != 0) {
        return -1;
    }
    if (e7_aes_set_key(&x->tweak_ctx, key_nbytes, tweak_key) != 0) {
        return -1;
    }
    return 0;
}

static void
e7_xts_key_sched(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                 size_t key_nbytes, const void *data_key, const void *tweak_key)
{
    (void)e7_xts_init(xts, ctx, key_nbytes, data_key, tweak_key);
}

static int
e7_xts_set_tweak(const ccxts_ctx *ctx, ccxts_tweak *tweak, const void *iv)
{
    if (!ctx || !tweak || !iv) {
        return -1;
    }
    const struct e7_aes_xts_ctx *x = (const struct e7_aes_xts_ctx *)ctx;
    struct e7_aes_xts_tweak *tw = (struct e7_aes_xts_tweak *)tweak;
    e7_aes_block_encrypt(&x->tweak_ctx, (const uint8_t *)iv, tw->t);
    return 0;
}

static void *
e7_xts_enc(const ccxts_ctx *ctx, ccxts_tweak *tweak,
           size_t nblocks, const void *in, void *out)
{
    const struct e7_aes_xts_ctx *x = (const struct e7_aes_xts_ctx *)ctx;
    struct e7_aes_xts_tweak *tw = (struct e7_aes_xts_tweak *)tweak;
    const uint8_t *p = (const uint8_t *)in;
    uint8_t *q = (uint8_t *)out;
    uint8_t tmp[16];

    for (size_t b = 0; b < nblocks; b++) {
        for (int i = 0; i < 16; i++) {
            tmp[i] = (uint8_t)(p[i] ^ tw->t[i]);
        }
        e7_aes_block_encrypt(&x->data_ctx, tmp, tmp);
        for (int i = 0; i < 16; i++) {
            q[i] = (uint8_t)(tmp[i] ^ tw->t[i]);
        }
        e7_xts_mul_alpha(tw->t);
        p += 16;
        q += 16;
    }
    return tweak;
}

static void *
e7_xts_dec(const ccxts_ctx *ctx, ccxts_tweak *tweak,
           size_t nblocks, const void *in, void *out)
{
    const struct e7_aes_xts_ctx *x = (const struct e7_aes_xts_ctx *)ctx;
    struct e7_aes_xts_tweak *tw = (struct e7_aes_xts_tweak *)tweak;
    const uint8_t *p = (const uint8_t *)in;
    uint8_t *q = (uint8_t *)out;
    uint8_t tmp[16];

    for (size_t b = 0; b < nblocks; b++) {
        for (int i = 0; i < 16; i++) {
            tmp[i] = (uint8_t)(p[i] ^ tw->t[i]);
        }
        e7_aes_block_decrypt(&x->data_ctx, tmp, tmp);
        for (int i = 0; i < 16; i++) {
            q[i] = (uint8_t)(tmp[i] ^ tw->t[i]);
        }
        e7_xts_mul_alpha(tw->t);
        p += 16;
        q += 16;
    }
    return tweak;
}

/*
 * IEEE 1619-2007 Section 5.2 ciphertext stealing for arbitrary data unit
 * lengths >= 16 bytes (safe for in-place in == out).
 */
void
e7_ccpad_xts_encrypt(const struct ccmode_xts *xts, ccxts_ctx *ctx, ccxts_tweak *tweak,
                     size_t nbytes, const void *in, void *out)
{
    if (!xts || !ctx || !tweak || !in || !out || nbytes < 16) {
        return;
    }
    size_t full_blocks = nbytes / 16;
    size_t rem = nbytes % 16;

    if (rem == 0) {
        xts->xts(ctx, tweak, full_blocks, in, out);
        return;
    }

    const uint8_t *p = (const uint8_t *)in;
    uint8_t *q = (uint8_t *)out;

    if (full_blocks > 1) {
        xts->xts(ctx, tweak, full_blocks - 1, p, q);
        p += (full_blocks - 1) * 16;
        q += (full_blocks - 1) * 16;
    }

    /* Encrypt penultimate block P_{m-1} -> CC with tweak T_{m-1} */
    uint8_t cc[16];
    uint8_t pp[16];
    /* Save tail bytes P_m before overwriting q (in-place safety) */
    uint8_t pm[16];
    memcpy(pm, p + 16, rem);

    xts->xts(ctx, tweak, 1, p, cc);

    /* C_m = first rem bytes of CC; PP = P_m || CC[rem..15] */
    memcpy(q + 16, cc, rem);
    memcpy(pp, pm, rem);
    memcpy(pp + rem, cc + rem, 16 - rem);

    /* Encrypt PP -> C_{m-1} with tweak T_m */
    xts->xts(ctx, tweak, 1, pp, q);
}

size_t
e7_ccpad_xts_decrypt(const struct ccmode_xts *xts, ccxts_ctx *ctx, ccxts_tweak *tweak,
                     size_t nbytes, const void *in, void *out)
{
    if (!xts || !ctx || !tweak || !in || !out || nbytes < 16) {
        return 0;
    }
    size_t full_blocks = nbytes / 16;
    size_t rem = nbytes % 16;

    if (rem == 0) {
        xts->xts(ctx, tweak, full_blocks, in, out);
        return nbytes;
    }

    const uint8_t *p = (const uint8_t *)in;
    uint8_t *q = (uint8_t *)out;

    if (full_blocks > 1) {
        xts->xts(ctx, tweak, full_blocks - 1, p, q);
        p += (full_blocks - 1) * 16;
        q += (full_blocks - 1) * 16;
    }

    /*
     * IEEE 1619 decrypt CTS:
     *   T_{m-1} is current tweak; T_m = alpha * T_{m-1}.
     *   Decrypt C_{m-1} with T_m -> PP
     *   P_m = PP[0..rem-1]
     *   CC  = C_m || PP[rem..15]
     *   Decrypt CC with T_{m-1} -> P_{m-1}
     */
    struct e7_aes_xts_tweak tw_m1, tw_m;
    memcpy(&tw_m1, tweak, sizeof(tw_m1));
    memcpy(&tw_m, tweak, sizeof(tw_m));
    e7_xts_mul_alpha(tw_m.t);

    uint8_t cm[16];
    memcpy(cm, p + 16, rem);

    uint8_t pp[16];
    uint8_t cc[16];
    xts->xts(ctx, (ccxts_tweak *)&tw_m, 1, p, pp);

    memcpy(q + 16, pp, rem);
    memcpy(cc, cm, rem);
    memcpy(cc + rem, pp + rem, 16 - rem);

    xts->xts(ctx, (ccxts_tweak *)&tw_m1, 1, cc, q);

    /* Advance caller tweak past T_m */
    memcpy(tweak, &tw_m, sizeof(tw_m));
    return nbytes;
}

const struct ccmode_xts eden_aes_xts_encrypt = {
    .size = sizeof(struct e7_aes_xts_ctx),
    .tweak_size = sizeof(struct e7_aes_xts_tweak),
    .block_size = 16,
    .init = e7_xts_init,
    .key_sched = e7_xts_key_sched,
    .set_tweak = e7_xts_set_tweak,
    .xts = e7_xts_enc,
    .custom = NULL,
    .custom1 = NULL,
};

const struct ccmode_xts eden_aes_xts_decrypt = {
    .size = sizeof(struct e7_aes_xts_ctx),
    .tweak_size = sizeof(struct e7_aes_xts_tweak),
    .block_size = 16,
    .init = e7_xts_init,
    .key_sched = e7_xts_key_sched,
    .set_tweak = e7_xts_set_tweak,
    .xts = e7_xts_dec,
    .custom = NULL,
    .custom1 = NULL,
};
