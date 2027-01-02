/*
 * E7 clean-room declarations for the unsupported-algorithm stubs the kernel
 * KPI table references.  Written from the xnu corecrypto public headers'
 * struct layouts (ccdigest.h, cchmac.h, ccmode.h, ccrc4.h, APSL) and the
 * contract in kext/cc_functions.c.  No Apple corecrypto source was read.
 */
#ifndef E7_DUMMY_H
#define E7_DUMMY_H

#include <corecrypto/ccdigest.h>
#include <corecrypto/cchmac.h>
#include <corecrypto/ccmode.h>
#include <corecrypto/ccrc4.h>

void eden_digest_final_fn_dummy(const struct ccdigest_info *di, ccdigest_ctx_t ctx, void *digest);
void eden_digest_fn_dummy(const struct ccdigest_info *di, unsigned long len, const void *data, void *digest);
extern const struct ccdigest_info eden_sha384_di_dummy, eden_sha512_di_dummy;

void eden_hmac_init_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long key_len, const void *key);
void eden_hmac_update_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long data_len, const void *data);
void eden_hmac_final_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned char *mac);
void eden_hmac_fn_dummy(const struct ccdigest_info *di, unsigned long key_len, const void *key,
                      unsigned long data_len, const void *data, unsigned char *mac);

extern const struct ccmode_ecb eden_aes_ecb_encrypt_dummy, eden_aes_ecb_decrypt_dummy;
extern const struct ccmode_cbc eden_aes_cbc_encrypt_dummy, eden_aes_cbc_decrypt_dummy;
extern const struct ccmode_xts eden_aes_xts_encrypt_dummy, eden_aes_xts_decrypt_dummy;
extern const struct ccmode_gcm eden_aes_gcm_encrypt_dummy, eden_aes_gcm_decrypt_dummy;
extern const struct ccmode_ecb eden_des_ecb_encrypt_dummy, eden_des_ecb_decrypt_dummy;
extern const struct ccmode_cbc eden_des_cbc_encrypt_dummy, eden_des_cbc_decrypt_dummy;
extern const struct ccmode_ecb eden_tdes_ecb_encrypt_dummy, eden_tdes_ecb_decrypt_dummy;
extern const struct ccmode_cbc eden_tdes_cbc_encrypt_dummy, eden_tdes_cbc_decrypt_dummy;
extern const struct ccrc4_info eden_rc4_info_dummy;
extern const struct ccmode_ecb eden_blowfish_ecb_encrypt_dummy, eden_blowfish_ecb_decrypt_dummy;
extern const struct ccmode_ecb eden_cast_ecb_encrypt_dummy, eden_cast_ecb_decrypt_dummy;

int eden_des_key_is_weak_fn_dummy(void *key, unsigned long length);
void eden_des_key_set_odd_parity_fn_dummy(void *key, unsigned long length);
void eden_pad_xts_decrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out);
void eden_pad_xts_encrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out);

#endif /* E7_DUMMY_H */
