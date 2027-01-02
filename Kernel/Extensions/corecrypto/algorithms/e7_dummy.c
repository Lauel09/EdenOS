/*
 * E7 clean-room stubs for algorithms the kernel KPI table exposes but this
 * kext does not implement.  Written from the xnu corecrypto public headers'
 * struct layouts (APSL) and the KPI table in kext/cc_functions.c; no Apple
 * corecrypto source was read.  These stubs preserve the baseline behavior:
 * the unsupported modes are present with zeroed descriptors.
 */
#include "e7_dummy.h"

void eden_digest_final_fn_dummy(const struct ccdigest_info *di, ccdigest_ctx_t ctx, void *digest)
{ (void)di; (void)ctx; (void)digest; }
void eden_digest_fn_dummy(const struct ccdigest_info *di, unsigned long len, const void *data, void *digest)
{ (void)di; (void)len; (void)data; (void)digest; }

const struct ccdigest_info eden_sha384_di_dummy = { 0 };
const struct ccdigest_info eden_sha512_di_dummy = { 0 };

void eden_hmac_init_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long kl, const void *key)
{ (void)di; (void)ctx; (void)kl; (void)key; }
void eden_hmac_update_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long dl, const void *data)
{ (void)di; (void)ctx; (void)dl; (void)data; }
void eden_hmac_final_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned char *mac)
{ (void)di; (void)ctx; (void)mac; }
void eden_hmac_fn_dummy(const struct ccdigest_info *di, unsigned long kl, const void *key,
                      unsigned long dl, const void *data, unsigned char *mac)
{ (void)di; (void)kl; (void)key; (void)dl; (void)data; (void)mac; }

const struct ccmode_ecb eden_aes_ecb_encrypt_dummy = { 0 };
const struct ccmode_ecb eden_aes_ecb_decrypt_dummy = { 0 };
const struct ccmode_cbc eden_aes_cbc_encrypt_dummy = { 0 };
const struct ccmode_cbc eden_aes_cbc_decrypt_dummy = { 0 };
const struct ccmode_xts eden_aes_xts_encrypt_dummy = { 0 };
const struct ccmode_xts eden_aes_xts_decrypt_dummy = { 0 };
const struct ccmode_gcm eden_aes_gcm_encrypt_dummy = { 0 };
const struct ccmode_gcm eden_aes_gcm_decrypt_dummy = { 0 };
const struct ccmode_ecb eden_des_ecb_encrypt_dummy = { 0 };
const struct ccmode_ecb eden_des_ecb_decrypt_dummy = { 0 };
const struct ccmode_cbc eden_des_cbc_encrypt_dummy = { 0 };
const struct ccmode_cbc eden_des_cbc_decrypt_dummy = { 0 };
const struct ccmode_ecb eden_tdes_ecb_encrypt_dummy = { 0 };
const struct ccmode_ecb eden_tdes_ecb_decrypt_dummy = { 0 };
const struct ccmode_cbc eden_tdes_cbc_encrypt_dummy = { 0 };
const struct ccmode_cbc eden_tdes_cbc_decrypt_dummy = { 0 };
const struct ccrc4_info eden_rc4_info_dummy = { 0 };
const struct ccmode_ecb eden_blowfish_ecb_encrypt_dummy = { 0 };
const struct ccmode_ecb eden_blowfish_ecb_decrypt_dummy = { 0 };
const struct ccmode_ecb eden_cast_ecb_encrypt_dummy = { 0 };
const struct ccmode_ecb eden_cast_ecb_decrypt_dummy = { 0 };

int eden_des_key_is_weak_fn_dummy(void *key, unsigned long length)
{ (void)key; (void)length; return 0; }
void eden_des_key_set_odd_parity_fn_dummy(void *key, unsigned long length)
{ (void)key; (void)length; }
void eden_pad_xts_decrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out)
{ (void)xts; (void)ctx; (void)nbytes; (void)in; (void)out; }
void eden_pad_xts_encrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out)
{ (void)xts; (void)ctx; (void)nbytes; (void)in; (void)out; }
