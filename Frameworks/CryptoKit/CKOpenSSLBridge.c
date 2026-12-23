// SPDX-License-Identifier: MPL-2.0
// CKOpenSSLBridge.c — OpenSSL 3 cryptographic backend for EdenOS CryptoKit.

#include "CKOpenSSLBridge.h"

#include <limits.h>
#include <string.h>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>

static const EVP_MD *ck_evp_md(int alg) {
    switch (alg) {
    case CK_HASH_SHA256:
        return EVP_sha256();
    case CK_HASH_SHA384:
        return EVP_sha384();
    case CK_HASH_SHA512:
        return EVP_sha512();
    default:
        return NULL;
    }
}

static const char *ck_digest_name(int alg) {
    switch (alg) {
    case CK_HASH_SHA256:
        return "SHA256";
    case CK_HASH_SHA384:
        return "SHA384";
    case CK_HASH_SHA512:
        return "SHA512";
    default:
        return NULL;
    }
}

int ck_random_bytes(uint8_t *out, size_t len) {
    if (len == 0) {
        return CK_OK;
    }
    if (!out || len > (size_t)INT_MAX) {
        return CK_ERR_PARAM_SIZE;
    }
    return RAND_bytes(out, (int)len) == 1 ? CK_OK : CK_ERR_CRYPTO;
}

int ck_consttime_equal(const uint8_t *a, const uint8_t *b, size_t len) {
    if (len == 0) {
        return 1;
    }
    if (!a || !b) {
        return 0;
    }
    return CRYPTO_memcmp(a, b, len) == 0 ? 1 : 0;
}

void ck_secure_zero(void *ptr, size_t len) {
    if (ptr && len > 0) {
        OPENSSL_cleanse(ptr, len);
    }
}

void *ck_digest_ctx_new(int alg) {
    const EVP_MD *md = ck_evp_md(alg);
    if (!md) {
        return NULL;
    }
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx) {
        return NULL;
    }
    if (EVP_DigestInit_ex(ctx, md, NULL) != 1) {
        EVP_MD_CTX_free(ctx);
        return NULL;
    }
    return ctx;
}

void *ck_digest_ctx_copy(const void *ctx) {
    if (!ctx) {
        return NULL;
    }
    EVP_MD_CTX *dup = EVP_MD_CTX_new();
    if (!dup) {
        return NULL;
    }
    if (EVP_MD_CTX_copy_ex(dup, (const EVP_MD_CTX *)ctx) != 1) {
        EVP_MD_CTX_free(dup);
        return NULL;
    }
    return dup;
}

void ck_digest_ctx_free(void *ctx) {
    if (ctx) {
        EVP_MD_CTX_free((EVP_MD_CTX *)ctx);
    }
}

int ck_digest_ctx_update(void *ctx, const uint8_t *data, size_t len) {
    if (!ctx) {
        return CK_ERR_CRYPTO;
    }
    if (len == 0) {
        return CK_OK;
    }
    if (!data) {
        return CK_ERR_PARAM_SIZE;
    }
    return EVP_DigestUpdate((EVP_MD_CTX *)ctx, data, len) == 1 ? CK_OK : CK_ERR_CRYPTO;
}

int ck_digest_ctx_finalize(const void *ctx, uint8_t *out, size_t *out_len) {
    if (!ctx || !out || !out_len) {
        return CK_ERR_PARAM_SIZE;
    }
    EVP_MD_CTX *dup = EVP_MD_CTX_new();
    if (!dup) {
        return CK_ERR_CRYPTO;
    }
    unsigned int md_len = 0;
    int ok = EVP_MD_CTX_copy_ex(dup, (const EVP_MD_CTX *)ctx) == 1 &&
             EVP_DigestFinal_ex(dup, out, &md_len) == 1;
    EVP_MD_CTX_free(dup);
    if (!ok) {
        return CK_ERR_CRYPTO;
    }
    *out_len = (size_t)md_len;
    return CK_OK;
}

void *ck_hmac_ctx_new(int alg, const uint8_t *key, size_t key_len) {
    const char *digest = ck_digest_name(alg);
    if (!digest) {
        return NULL;
    }
    EVP_MAC *mac = EVP_MAC_fetch(NULL, "HMAC", NULL);
    if (!mac) {
        return NULL;
    }
    EVP_MAC_CTX *ctx = EVP_MAC_CTX_new(mac);
    EVP_MAC_free(mac);
    if (!ctx) {
        return NULL;
    }
    OSSL_PARAM params[2];
    params[0] = OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST, (char *)digest, 0);
    params[1] = OSSL_PARAM_construct_end();
    static const uint8_t empty = 0;
    const uint8_t *kptr = (key && key_len > 0) ? key : &empty;
    if (EVP_MAC_init(ctx, kptr, key_len, params) != 1) {
        EVP_MAC_CTX_free(ctx);
        return NULL;
    }
    return ctx;
}

void *ck_hmac_ctx_copy(const void *ctx) {
    if (!ctx) {
        return NULL;
    }
    return EVP_MAC_CTX_dup((const EVP_MAC_CTX *)ctx);
}

void ck_hmac_ctx_free(void *ctx) {
    if (ctx) {
        EVP_MAC_CTX_free((EVP_MAC_CTX *)ctx);
    }
}

int ck_hmac_ctx_update(void *ctx, const uint8_t *data, size_t len) {
    if (!ctx) {
        return CK_ERR_CRYPTO;
    }
    if (len == 0) {
        return CK_OK;
    }
    if (!data) {
        return CK_ERR_PARAM_SIZE;
    }
    return EVP_MAC_update((EVP_MAC_CTX *)ctx, data, len) == 1 ? CK_OK : CK_ERR_CRYPTO;
}

int ck_hmac_ctx_finalize(const void *ctx, uint8_t *out, size_t *out_len) {
    if (!ctx || !out || !out_len) {
        return CK_ERR_PARAM_SIZE;
    }
    EVP_MAC_CTX *dup = EVP_MAC_CTX_dup((const EVP_MAC_CTX *)ctx);
    if (!dup) {
        return CK_ERR_CRYPTO;
    }
    size_t len = 0;
    int ok = EVP_MAC_final(dup, out, &len, *out_len) == 1;
    EVP_MAC_CTX_free(dup);
    if (!ok) {
        return CK_ERR_CRYPTO;
    }
    *out_len = len;
    return CK_OK;
}

int ck_hmac_oneshot(int alg, const uint8_t *key, size_t key_len,
                    const uint8_t *data, size_t data_len,
                    uint8_t *out, size_t *out_len) {
    if (!out || !out_len) {
        return CK_ERR_PARAM_SIZE;
    }
    void *ctx = ck_hmac_ctx_new(alg, key, key_len);
    if (!ctx) {
        return CK_ERR_CRYPTO;
    }
    int rc = CK_OK;
    if (data_len > 0) {
        rc = ck_hmac_ctx_update(ctx, data, data_len);
    }
    if (rc == CK_OK) {
        rc = ck_hmac_ctx_finalize(ctx, out, out_len);
    }
    ck_hmac_ctx_free(ctx);
    return rc;
}

int ck_hkdf_derive(int alg,
                   const uint8_t *ikm, size_t ikm_len,
                   const uint8_t *salt, size_t salt_len,
                   const uint8_t *info, size_t info_len,
                   uint8_t *out, size_t out_len) {
    const char *digest = ck_digest_name(alg);
    if (!digest) {
        return CK_ERR_PARAM_SIZE;
    }
    if (out_len == 0) {
        return CK_OK;
    }
    if (!out) {
        return CK_ERR_PARAM_SIZE;
    }

    EVP_KDF *kdf = EVP_KDF_fetch(NULL, "HKDF", NULL);
    if (!kdf) {
        return CK_ERR_CRYPTO;
    }
    EVP_KDF_CTX *kctx = EVP_KDF_CTX_new(kdf);
    EVP_KDF_free(kdf);
    if (!kctx) {
        return CK_ERR_CRYPTO;
    }

    static const uint8_t empty = 0;
    const uint8_t *ikm_ptr = (ikm && ikm_len > 0) ? ikm : &empty;
    OSSL_PARAM params[5];
    size_t idx = 0;
    params[idx++] = OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, (char *)digest, 0);
    params[idx++] = OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, (void *)ikm_ptr, ikm_len);
    if (salt && salt_len > 0) {
        params[idx++] = OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, (void *)salt, salt_len);
    }
    if (info && info_len > 0) {
        params[idx++] = OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_INFO, (void *)info, info_len);
    }
    params[idx++] = OSSL_PARAM_construct_end();

    int ok = EVP_KDF_derive(kctx, out, out_len, params) == 1;
    EVP_KDF_CTX_free(kctx);
    return ok ? CK_OK : CK_ERR_CRYPTO;
}

static const EVP_CIPHER *ck_aes_gcm_cipher(size_t key_len) {
    switch (key_len) {
    case 16:
        return EVP_aes_128_gcm();
    case 24:
        return EVP_aes_192_gcm();
    case 32:
        return EVP_aes_256_gcm();
    default:
        return NULL;
    }
}

static int ck_aead_seal(const EVP_CIPHER *cipher,
                        const uint8_t *key,
                        const uint8_t *nonce, size_t nonce_len,
                        const uint8_t *aad, size_t aad_len,
                        const uint8_t *pt, size_t pt_len,
                        uint8_t *ct, uint8_t *tag16) {
    if (!cipher || !key || !nonce || !tag16) {
        return CK_ERR_PARAM_SIZE;
    }
    if (pt_len > (size_t)INT_MAX || aad_len > (size_t)INT_MAX || nonce_len > (size_t)INT_MAX) {
        return CK_ERR_PARAM_SIZE;
    }

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        return CK_ERR_CRYPTO;
    }

    int rc = CK_ERR_CRYPTO;
    int outl = 0;
    int finl = 0;

    if (EVP_EncryptInit_ex(ctx, cipher, NULL, NULL, NULL) != 1) {
        goto cleanup;
    }
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, (int)nonce_len, NULL) != 1) {
        goto cleanup;
    }
    if (EVP_EncryptInit_ex(ctx, NULL, NULL, key, nonce) != 1) {
        goto cleanup;
    }
    if (aad && aad_len > 0) {
        if (EVP_EncryptUpdate(ctx, NULL, &outl, aad, (int)aad_len) != 1) {
            goto cleanup;
        }
    }
    if (pt && pt_len > 0) {
        if (!ct) {
            rc = CK_ERR_PARAM_SIZE;
            goto cleanup;
        }
        if (EVP_EncryptUpdate(ctx, ct, &outl, pt, (int)pt_len) != 1) {
            goto cleanup;
        }
    }
    if (EVP_EncryptFinal_ex(ctx, ct ? ct + outl : NULL, &finl) != 1) {
        goto cleanup;
    }
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, 16, tag16) != 1) {
        goto cleanup;
    }
    rc = CK_OK;

cleanup:
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

static int ck_aead_open(const EVP_CIPHER *cipher,
                        const uint8_t *key,
                        const uint8_t *nonce, size_t nonce_len,
                        const uint8_t *aad, size_t aad_len,
                        const uint8_t *ct, size_t ct_len,
                        const uint8_t *tag16, uint8_t *pt) {
    if (!cipher || !key || !nonce || !tag16) {
        return CK_ERR_PARAM_SIZE;
    }
    if (ct_len > (size_t)INT_MAX || aad_len > (size_t)INT_MAX || nonce_len > (size_t)INT_MAX) {
        return CK_ERR_PARAM_SIZE;
    }

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        return CK_ERR_CRYPTO;
    }

    int rc = CK_ERR_CRYPTO;
    int outl = 0;
    int finl = 0;
    uint8_t tag_buf[16];
    memcpy(tag_buf, tag16, 16);

    if (EVP_DecryptInit_ex(ctx, cipher, NULL, NULL, NULL) != 1) {
        goto cleanup;
    }
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, (int)nonce_len, NULL) != 1) {
        goto cleanup;
    }
    if (EVP_DecryptInit_ex(ctx, NULL, NULL, key, nonce) != 1) {
        goto cleanup;
    }
    if (aad && aad_len > 0) {
        if (EVP_DecryptUpdate(ctx, NULL, &outl, aad, (int)aad_len) != 1) {
            goto cleanup;
        }
    }
    if (ct && ct_len > 0) {
        if (!pt) {
            rc = CK_ERR_PARAM_SIZE;
            goto cleanup;
        }
        if (EVP_DecryptUpdate(ctx, pt, &outl, ct, (int)ct_len) != 1) {
            goto cleanup;
        }
    }
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, 16, tag_buf) != 1) {
        goto cleanup;
    }
    if (EVP_DecryptFinal_ex(ctx, pt ? pt + outl : NULL, &finl) != 1) {
        if (pt && ct_len > 0) {
            OPENSSL_cleanse(pt, ct_len);
        }
        rc = CK_ERR_AUTH_FAIL;
        goto cleanup;
    }
    rc = CK_OK;

cleanup:
    OPENSSL_cleanse(tag_buf, sizeof(tag_buf));
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

int ck_aes_gcm_seal(const uint8_t *key, size_t key_len,
                    const uint8_t *nonce, size_t nonce_len,
                    const uint8_t *aad, size_t aad_len,
                    const uint8_t *pt, size_t pt_len,
                    uint8_t *ct, uint8_t *tag16) {
    const EVP_CIPHER *cipher = ck_aes_gcm_cipher(key_len);
    if (!cipher) {
        return CK_ERR_KEY_SIZE;
    }
    if (nonce_len < 12) {
        return CK_ERR_PARAM_SIZE;
    }
    return ck_aead_seal(cipher, key, nonce, nonce_len, aad, aad_len, pt, pt_len, ct, tag16);
}

int ck_aes_gcm_open(const uint8_t *key, size_t key_len,
                    const uint8_t *nonce, size_t nonce_len,
                    const uint8_t *aad, size_t aad_len,
                    const uint8_t *ct, size_t ct_len,
                    const uint8_t *tag16, uint8_t *pt) {
    const EVP_CIPHER *cipher = ck_aes_gcm_cipher(key_len);
    if (!cipher) {
        return CK_ERR_KEY_SIZE;
    }
    if (nonce_len < 12) {
        return CK_ERR_PARAM_SIZE;
    }
    return ck_aead_open(cipher, key, nonce, nonce_len, aad, aad_len, ct, ct_len, tag16, pt);
}

int ck_chachapoly_seal(const uint8_t *key, size_t key_len,
                       const uint8_t *nonce, size_t nonce_len,
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *pt, size_t pt_len,
                       uint8_t *ct, uint8_t *tag16) {
    if (key_len != 32) {
        return CK_ERR_KEY_SIZE;
    }
    if (nonce_len != 12) {
        return CK_ERR_PARAM_SIZE;
    }
    return ck_aead_seal(EVP_chacha20_poly1305(), key, nonce, nonce_len, aad, aad_len, pt, pt_len, ct, tag16);
}

int ck_chachapoly_open(const uint8_t *key, size_t key_len,
                       const uint8_t *nonce, size_t nonce_len,
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *ct, size_t ct_len,
                       const uint8_t *tag16, uint8_t *pt) {
    if (key_len != 32) {
        return CK_ERR_KEY_SIZE;
    }
    if (nonce_len != 12) {
        return CK_ERR_PARAM_SIZE;
    }
    return ck_aead_open(EVP_chacha20_poly1305(), key, nonce, nonce_len, aad, aad_len, ct, ct_len, tag16, pt);
}

int ck_ed25519_keygen(uint8_t priv32[32], uint8_t pub32[32]) {
    if (!priv32 || !pub32) {
        return CK_ERR_PARAM_SIZE;
    }
    EVP_PKEY *pkey = EVP_PKEY_Q_keygen(NULL, NULL, "ED25519");
    if (!pkey) {
        return CK_ERR_CRYPTO;
    }
    size_t priv_len = 32;
    size_t pub_len = 32;
    int ok = EVP_PKEY_get_raw_private_key(pkey, priv32, &priv_len) == 1 && priv_len == 32 &&
             EVP_PKEY_get_raw_public_key(pkey, pub32, &pub_len) == 1 && pub_len == 32;
    EVP_PKEY_free(pkey);
    return ok ? CK_OK : CK_ERR_CRYPTO;
}

int ck_ed25519_pub_from_priv(const uint8_t *priv, size_t priv_len, uint8_t pub32[32]) {
    if (!priv || !pub32 || priv_len != 32) {
        return CK_ERR_KEY_SIZE;
    }
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, priv, priv_len);
    if (!pkey) {
        return CK_ERR_CRYPTO;
    }
    size_t pub_len = 32;
    int ok = EVP_PKEY_get_raw_public_key(pkey, pub32, &pub_len) == 1 && pub_len == 32;
    EVP_PKEY_free(pkey);
    return ok ? CK_OK : CK_ERR_CRYPTO;
}

int ck_ed25519_validate_pub(const uint8_t *pub, size_t pub_len) {
    if (!pub || pub_len != 32) {
        return CK_ERR_KEY_SIZE;
    }
    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, pub_len);
    if (!pkey) {
        return CK_ERR_PARAM_SIZE;
    }
    EVP_PKEY_free(pkey);
    return CK_OK;
}

int ck_ed25519_sign(const uint8_t *priv, size_t priv_len,
                    const uint8_t *msg, size_t msg_len,
                    uint8_t sig64[64]) {
    if (!priv || !sig64 || priv_len != 32) {
        return CK_ERR_KEY_SIZE;
    }
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, priv, priv_len);
    if (!pkey) {
        return CK_ERR_CRYPTO;
    }
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    if (!mctx) {
        EVP_PKEY_free(pkey);
        return CK_ERR_CRYPTO;
    }
    static const uint8_t empty = 0;
    const uint8_t *mptr = (msg && msg_len > 0) ? msg : &empty;
    size_t sig_len = 64;
    int ok = EVP_DigestSignInit(mctx, NULL, NULL, NULL, pkey) == 1 &&
             EVP_DigestSign(mctx, sig64, &sig_len, mptr, msg_len) == 1 &&
             sig_len == 64;
    EVP_MD_CTX_free(mctx);
    EVP_PKEY_free(pkey);
    return ok ? CK_OK : CK_ERR_CRYPTO;
}

int ck_ed25519_verify(const uint8_t *pub, size_t pub_len,
                      const uint8_t *msg, size_t msg_len,
                      const uint8_t *sig, size_t sig_len) {
    if (!pub || pub_len != 32 || !sig || sig_len != 64) {
        return 0;
    }
    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, pub_len);
    if (!pkey) {
        return 0;
    }
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    if (!mctx) {
        EVP_PKEY_free(pkey);
        return 0;
    }
    static const uint8_t empty = 0;
    const uint8_t *mptr = (msg && msg_len > 0) ? msg : &empty;
    int ok = EVP_DigestVerifyInit(mctx, NULL, NULL, NULL, pkey) == 1 &&
             EVP_DigestVerify(mctx, sig, sig_len, mptr, msg_len) == 1;
    EVP_MD_CTX_free(mctx);
    EVP_PKEY_free(pkey);
    return ok ? 1 : 0;
}
