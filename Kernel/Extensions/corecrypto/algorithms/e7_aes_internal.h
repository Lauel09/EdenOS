/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Internal declarations shared between E7 clean-room AES block routines
 * (e7_aes.c) and IEEE 1619 / NIST SP 800-38E AES-XTS mode (e7_aes_xts.c).
 */
#ifndef E7_AES_INTERNAL_H
#define E7_AES_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

struct e7_aes_ctx {
    uint8_t rk[240];
    unsigned nr;
};

int e7_aes_set_key(struct e7_aes_ctx *ctx, size_t klen, const void *key);
void e7_aes_block_encrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out);
void e7_aes_block_decrypt(const struct e7_aes_ctx *ctx, const uint8_t *in, uint8_t *out);

#endif /* E7_AES_INTERNAL_H */
