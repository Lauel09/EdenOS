// SPDX-License-Identifier: MPL-2.0
// CKOpenSSLBridge.h — OpenSSL 3 cryptographic backend for EdenOS CryptoKit.

#ifndef EDEN_CK_OPENSSL_BRIDGE_H
#define EDEN_CK_OPENSSL_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Error codes returned by bridge functions.
#define CK_OK 0
#define CK_ERR_PARAM_SIZE (-1)
#define CK_ERR_KEY_SIZE (-2)
#define CK_ERR_AUTH_FAIL (-3)
#define CK_ERR_CRYPTO (-4)

// Hash algorithm identifiers.
#define CK_HASH_SHA256 256
#define CK_HASH_SHA384 384
#define CK_HASH_SHA512 512

// Cryptographically secure random bytes (OpenSSL RAND_bytes).
int ck_random_bytes(uint8_t *out, size_t len);

// Constant-time equality (OpenSSL CRYPTO_memcmp). Returns 1 if equal, 0 otherwise.
int ck_consttime_equal(const uint8_t *a, const uint8_t *b, size_t len);

// Secure memory zeroing (OpenSSL OPENSSL_cleanse).
void ck_secure_zero(void *ptr, size_t len);

// Streaming EVP digest context (SHA-256 / SHA-384 / SHA-512).
void *ck_digest_ctx_new(int alg);
void *ck_digest_ctx_copy(const void *ctx);
void ck_digest_ctx_free(void *ctx);
int ck_digest_ctx_update(void *ctx, const uint8_t *data, size_t len);
int ck_digest_ctx_finalize(const void *ctx, uint8_t *out, size_t *out_len);

// Streaming & one-shot HMAC via OpenSSL 3 EVP_MAC("HMAC").
void *ck_hmac_ctx_new(int alg, const uint8_t *key, size_t key_len);
void *ck_hmac_ctx_copy(const void *ctx);
void ck_hmac_ctx_free(void *ctx);
int ck_hmac_ctx_update(void *ctx, const uint8_t *data, size_t len);
int ck_hmac_ctx_finalize(const void *ctx, uint8_t *out, size_t *out_len);
int ck_hmac_oneshot(int alg, const uint8_t *key, size_t key_len,
                    const uint8_t *data, size_t data_len,
                    uint8_t *out, size_t *out_len);

// HKDF (RFC 5869) via OpenSSL 3 EVP_KDF("HKDF").
int ck_hkdf_derive(int alg,
                   const uint8_t *ikm, size_t ikm_len,
                   const uint8_t *salt, size_t salt_len,
                   const uint8_t *info, size_t info_len,
                   uint8_t *out, size_t out_len);

// AES-GCM (128 / 192 / 256-bit keys) via OpenSSL 3 EVP_CIPHER.
int ck_aes_gcm_seal(const uint8_t *key, size_t key_len,
                    const uint8_t *nonce, size_t nonce_len,
                    const uint8_t *aad, size_t aad_len,
                    const uint8_t *pt, size_t pt_len,
                    uint8_t *ct, uint8_t *tag16);

int ck_aes_gcm_open(const uint8_t *key, size_t key_len,
                    const uint8_t *nonce, size_t nonce_len,
                    const uint8_t *aad, size_t aad_len,
                    const uint8_t *ct, size_t ct_len,
                    const uint8_t *tag16, uint8_t *pt);

// ChaCha20-Poly1305 (256-bit key, 12-byte nonce) via OpenSSL 3 EVP_chacha20_poly1305.
int ck_chachapoly_seal(const uint8_t *key, size_t key_len,
                       const uint8_t *nonce, size_t nonce_len,
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *pt, size_t pt_len,
                       uint8_t *ct, uint8_t *tag16);

int ck_chachapoly_open(const uint8_t *key, size_t key_len,
                       const uint8_t *nonce, size_t nonce_len,
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *ct, size_t ct_len,
                       const uint8_t *tag16, uint8_t *pt);

// Curve25519.Signing (Ed25519) via OpenSSL 3 EVP_PKEY_ED25519.
int ck_ed25519_keygen(uint8_t priv32[32], uint8_t pub32[32]);
int ck_ed25519_pub_from_priv(const uint8_t *priv, size_t priv_len, uint8_t pub32[32]);
int ck_ed25519_validate_pub(const uint8_t *pub, size_t pub_len);
int ck_ed25519_sign(const uint8_t *priv, size_t priv_len,
                    const uint8_t *msg, size_t msg_len,
                    uint8_t sig64[64]);
int ck_ed25519_verify(const uint8_t *pub, size_t pub_len,
                      const uint8_t *msg, size_t msg_len,
                      const uint8_t *sig, size_t sig_len);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_CK_OPENSSL_BRIDGE_H */
