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

void pdcdigest_final_fn_dummy(const struct ccdigest_info *di, ccdigest_ctx_t ctx, void *digest);
void pdcdigest_fn_dummy(const struct ccdigest_info *di, unsigned long len, const void *data, void *digest);
extern const struct ccdigest_info pdcsha384_di_dummy, pdcsha512_di_dummy;

void pdchmac_init_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long key_len, const void *key);
void pdchmac_update_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned long data_len, const void *data);
void pdchmac_final_fn_dummy(const struct ccdigest_info *di, cchmac_ctx_t ctx, unsigned char *mac);
void pdchmac_fn_dummy(const struct ccdigest_info *di, unsigned long key_len, const void *key,
                      unsigned long data_len, const void *data, unsigned char *mac);

extern const struct ccmode_ecb pdcaes_ecb_encrypt_dummy, pdcaes_ecb_decrypt_dummy;
extern const struct ccmode_cbc pdcaes_cbc_encrypt_dummy, pdcaes_cbc_decrypt_dummy;
extern const struct ccmode_xts pdcaes_xts_encrypt_dummy, pdcaes_xts_decrypt_dummy;
extern const struct ccmode_gcm pdcaes_gcm_encrypt_dummy, pdcaes_gcm_decrypt_dummy;
extern const struct ccmode_ecb pdcdes_ecb_encrypt_dummy, pdcdes_ecb_decrypt_dummy;
extern const struct ccmode_cbc pdcdes_cbc_encrypt_dummy, pdcdes_cbc_decrypt_dummy;
extern const struct ccmode_ecb pdctdes_ecb_encrypt_dummy, pdctdes_ecb_decrypt_dummy;
extern const struct ccmode_cbc pdctdes_cbc_encrypt_dummy, pdctdes_cbc_decrypt_dummy;
extern const struct ccrc4_info pdcrc4_info_dummy;
extern const struct ccmode_ecb pdcblowfish_ecb_encrypt_dummy, pdcblowfish_ecb_decrypt_dummy;
extern const struct ccmode_ecb pdccast_ecb_encrypt_dummy, pdccast_ecb_decrypt_dummy;

int pdcdes_key_is_weak_fn_dummy(void *key, unsigned long length);
void pdcdes_key_set_odd_parity_fn_dummy(void *key, unsigned long length);
void pdcpad_xts_decrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out);
void pdcpad_xts_encrypt_fn_dummy(const struct ccmode_xts *xts, ccxts_ctx *ctx,
                                 unsigned long nbytes, const void *in, void *out);

#endif /* E7_DUMMY_H */
