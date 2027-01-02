// SPDX-License-Identifier: MPL-2.0
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

/*
 * The function table this extension registers with xnu, in the member order of
 * crypto_functions_t (libkern/crypto/register_crypto.h).  Members left out are
 * NULL.  The entries from e7_dummy.c are placeholders that compute nothing.
 */

#include <libkern/crypto/register_crypto.h>
#include <corecrypto/ccmd5.h>
#include <corecrypto/ccsha1.h>
#include <corecrypto/ccsha2.h>

#include "ccrandom.h"
#include "../algorithms/e7_dummy.h"

extern void eden_digest_final_fn(const struct ccdigest_info *di, ccdigest_ctx_t ctx, void *digest);
extern void eden_digest_fn(const struct ccdigest_info *di, unsigned long len, const void *data, void *digest);

extern const struct ccdigest_info eden_md5_di;
extern const struct ccmode_ecb eden_aes_ecb_encrypt;
extern const struct ccmode_ecb eden_aes_ecb_decrypt;
extern const struct ccmode_cbc eden_aes_cbc_encrypt;
extern const struct ccmode_cbc eden_aes_cbc_decrypt;
extern const struct ccmode_xts eden_aes_xts_encrypt;
extern const struct ccmode_xts eden_aes_xts_decrypt;

const struct crypto_functions eden_crypto_functions = {
	.ccdigest_init_fn = ccdigest_init,
	.ccdigest_update_fn = ccdigest_update,
	.ccdigest_final_fn = eden_digest_final_fn,
	.ccdigest_fn = eden_digest_fn,

	.ccmd5_di = &eden_md5_di,
	.ccsha1_di = &ccsha1_ltc_di,
	.ccsha256_di = &ccsha256_ltc_di,
	.ccsha384_di = &ccsha384_ltc_di,
	.ccsha512_di = &ccsha512_ltc_di,

	.cchmac_init_fn = eden_hmac_init_fn_dummy,
	.cchmac_update_fn = eden_hmac_update_fn_dummy,
	.cchmac_final_fn = eden_hmac_final_fn_dummy,
	.cchmac_fn = eden_hmac_fn_dummy,

	.ccaes_ecb_encrypt = &eden_aes_ecb_encrypt,
	.ccaes_ecb_decrypt = &eden_aes_ecb_decrypt,
	.ccaes_cbc_encrypt = &eden_aes_cbc_encrypt,
	.ccaes_cbc_decrypt = &eden_aes_cbc_decrypt,
	.ccaes_xts_encrypt = &eden_aes_xts_encrypt,
	.ccaes_xts_decrypt = &eden_aes_xts_decrypt,
	.ccaes_gcm_encrypt = &eden_aes_gcm_encrypt_dummy,
	.ccaes_gcm_decrypt = &eden_aes_gcm_decrypt_dummy,

	.ccdes_ecb_encrypt = &eden_des_ecb_encrypt_dummy,
	.ccdes_ecb_decrypt = &eden_des_ecb_decrypt_dummy,
	.ccdes_cbc_encrypt = &eden_des_cbc_encrypt_dummy,
	.ccdes_cbc_decrypt = &eden_des_cbc_decrypt_dummy,
	.cctdes_ecb_encrypt = &eden_tdes_ecb_encrypt_dummy,
	.cctdes_ecb_decrypt = &eden_tdes_ecb_decrypt_dummy,
	.cctdes_cbc_encrypt = &eden_tdes_cbc_encrypt_dummy,
	.cctdes_cbc_decrypt = &eden_tdes_cbc_decrypt_dummy,
	.ccdes_key_is_weak_fn = eden_des_key_is_weak_fn_dummy,
	.ccdes_key_set_odd_parity_fn = eden_des_key_set_odd_parity_fn_dummy,

	.ccrng_fn = ccrng,

	.random_generate_fn = k6_random_generate,
	.random_uniform_fn = k6_random_uniform,
	.random_kmem_ctx_size_fn = k6_random_kmem_ctx_size,
	.random_kmem_init_fn = k6_random_kmem_init,
};
