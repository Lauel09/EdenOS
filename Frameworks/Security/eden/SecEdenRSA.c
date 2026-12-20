/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SecEdenRSA.c -- OpenSSL 3.5 LTS backed RSA & X.509 certificate signature
 * verification for EdenOS Security.framework.
 *
 * Return convention (matching Security.framework internal contract):
 *   1 = success, 0 = failure.
 */
#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/core_names.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

static const EVP_MD *hash_alg_to_md(int hashAlg, size_t *outLen) {
    switch (hashAlg) {
        case SEC_HASH_SHA1:   if (outLen) *outLen = 20; return EVP_sha1();
        case SEC_HASH_SHA256: if (outLen) *outLen = 32; return EVP_sha256();
        case SEC_HASH_SHA384: if (outLen) *outLen = 48; return EVP_sha384();
        case SEC_HASH_SHA512: if (outLen) *outLen = 64; return EVP_sha512();
        default:              if (outLen) *outLen = 0;  return NULL;
    }
}

static int bn_to_fixed(const BIGNUM *bn, uint8_t *out, CFIndex outlen) {
    if (!bn || !out || outlen <= 0) return 0;
    if (BN_num_bytes(bn) > (int)outlen) return 0;
    return BN_bn2binpad(bn, out, (int)outlen) == (int)outlen ? 1 : 0;
}

int sec_rsa_public_op(const uint8_t *n, CFIndex nlen,
                      const uint8_t *e, CFIndex elen,
                      const uint8_t *in, CFIndex inlen,
                      uint8_t *out, CFIndex outlen) {
    if (!n || nlen <= 0 || !e || elen <= 0 || !in || inlen <= 0 || !out || outlen <= 0) return 0;
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *bn_n = BN_bin2bn(n, (int)nlen, NULL);
    BIGNUM *bn_e = BN_bin2bn(e, (int)elen, NULL);
    BIGNUM *bn_in = BN_bin2bn(in, (int)inlen, NULL);
    BIGNUM *bn_out = BN_new();
    int ok = 0;
    if (ctx && bn_n && bn_e && bn_in && bn_out && !BN_is_zero(bn_n)) {
        if (BN_mod_exp(bn_out, bn_in, bn_e, bn_n, ctx) == 1) {
            ok = bn_to_fixed(bn_out, out, outlen);
        }
    }
    BN_free(bn_out);
    BN_free(bn_in);
    BN_free(bn_e);
    BN_free(bn_n);
    BN_CTX_free(ctx);
    return ok;
}

int sec_rsa_private_op(const uint8_t *n, CFIndex nlen,
                       const uint8_t *d, CFIndex dlen,
                       const uint8_t *in, CFIndex inlen,
                       uint8_t *out, CFIndex outlen) {
    if (!n || nlen <= 0 || !d || dlen <= 0 || !in || inlen <= 0 || !out || outlen <= 0) return 0;
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *bn_n = BN_bin2bn(n, (int)nlen, NULL);
    BIGNUM *bn_d = BN_bin2bn(d, (int)dlen, NULL);
    BIGNUM *bn_in = BN_bin2bn(in, (int)inlen, NULL);
    BIGNUM *bn_out = BN_new();
    int ok = 0;
    if (ctx && bn_n && bn_d && bn_in && bn_out && !BN_is_zero(bn_n)) {
        BN_set_flags(bn_d, BN_FLG_CONSTTIME);
        if (BN_mod_exp_mont_consttime(bn_out, bn_in, bn_d, bn_n, ctx, NULL) == 1) {
            ok = bn_to_fixed(bn_out, out, outlen);
        }
    }
    BN_clear_free(bn_out);
    BN_clear_free(bn_in);
    BN_clear_free(bn_d);
    BN_free(bn_n);
    BN_CTX_free(ctx);
    return ok;
}

static const uint8_t kDI_SHA1[]   = {0x30,0x21,0x30,0x09,0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a,0x05,0x00,0x04,0x14};
static const uint8_t kDI_SHA256[] = {0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
static const uint8_t kDI_SHA384[] = {0x30,0x41,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00,0x04,0x30};
static const uint8_t kDI_SHA512[] = {0x30,0x51,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03,0x05,0x00,0x04,0x40};

static const uint8_t *pkcs1_prefix(int hashAlg, size_t *plen, size_t *expectedHlen) {
    switch (hashAlg) {
        case SEC_HASH_SHA1:   *plen = sizeof(kDI_SHA1);   *expectedHlen = 20; return kDI_SHA1;
        case SEC_HASH_SHA256: *plen = sizeof(kDI_SHA256); *expectedHlen = 32; return kDI_SHA256;
        case SEC_HASH_SHA384: *plen = sizeof(kDI_SHA384); *expectedHlen = 48; return kDI_SHA384;
        case SEC_HASH_SHA512: *plen = sizeof(kDI_SHA512); *expectedHlen = 64; return kDI_SHA512;
        default: return NULL;
    }
}

static EVP_PKEY *make_rsa_pubkey(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen) {
    BIGNUM *bn_n = BN_bin2bn(n, (int)nlen, NULL);
    BIGNUM *bn_e = BN_bin2bn(e, (int)elen, NULL);
    OSSL_PARAM_BLD *bld = OSSL_PARAM_BLD_new();
    OSSL_PARAM *params = NULL;
    EVP_PKEY_CTX *pctx = NULL;
    EVP_PKEY *pkey = NULL;
    if (bn_n && bn_e && bld &&
        OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_RSA_N, bn_n) == 1 &&
        OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_RSA_E, bn_e) == 1) {
        params = OSSL_PARAM_BLD_to_param(bld);
        pctx = EVP_PKEY_CTX_new_from_name(NULL, "RSA", NULL);
        if (params && pctx && EVP_PKEY_fromdata_init(pctx) == 1) {
            if (EVP_PKEY_fromdata(pctx, &pkey, EVP_PKEY_PUBLIC_KEY, params) != 1) {
                pkey = NULL;
            }
        }
    }
    EVP_PKEY_CTX_free(pctx);
    OSSL_PARAM_free(params);
    OSSL_PARAM_BLD_free(bld);
    BN_free(bn_e);
    BN_free(bn_n);
    return pkey;
}

int sec_rsa_pkcs1_verify(const uint8_t *n, CFIndex nlen,
                         const uint8_t *e, CFIndex elen,
                         int hashAlg, const uint8_t *hash, CFIndex hlen,
                         const uint8_t *sig, CFIndex siglen) {
    size_t expectedHlen = 0;
    const EVP_MD *md = hash_alg_to_md(hashAlg, &expectedHlen);
    if (!md || !hash || (size_t)hlen != expectedHlen || !sig || siglen <= 0) return 0;
    EVP_PKEY *pkey = make_rsa_pubkey(n, nlen, e, elen);
    if (!pkey) return 0;
    EVP_PKEY_CTX *vctx = EVP_PKEY_CTX_new(pkey, NULL);
    int ok = 0;
    if (vctx &&
        EVP_PKEY_verify_init(vctx) == 1 &&
        EVP_PKEY_CTX_set_rsa_padding(vctx, RSA_PKCS1_PADDING) == 1 &&
        EVP_PKEY_CTX_set_signature_md(vctx, md) == 1 &&
        EVP_PKEY_verify(vctx, sig, (size_t)siglen, hash, (size_t)hlen) == 1) {
        ok = 1;
    }
    EVP_PKEY_CTX_free(vctx);
    EVP_PKEY_free(pkey);
    return ok;
}

int sec_rsa_pkcs1_sign(const uint8_t *n, CFIndex nlen,
                       const uint8_t *d, CFIndex dlen,
                       int hashAlg, const uint8_t *hash, CFIndex hlen,
                       uint8_t *sig, CFIndex *siglenOut) {
    while (nlen > 1 && n[0] == 0) { n++; nlen--; }
    size_t plen = 0, expectedHlen = 0;
    const uint8_t *pfx = pkcs1_prefix(hashAlg, &plen, &expectedHlen);
    if (!pfx || !hash || (size_t)hlen != expectedHlen || !sig || !siglenOut) return 0;
    CFIndex k = nlen;
    if (k < (CFIndex)(plen + expectedHlen + 11) || k > 1024) return 0;
    uint8_t em[1024];
    CFIndex psLen = k - (CFIndex)(plen + expectedHlen) - 3;
    em[0] = 0x00;
    em[1] = 0x01;
    memset(em + 2, 0xff, (size_t)psLen);
    em[2 + psLen] = 0x00;
    memcpy(em + 3 + psLen, pfx, plen);
    memcpy(em + 3 + psLen + plen, hash, expectedHlen);
    int ok = sec_rsa_private_op(n, nlen, d, dlen, em, k, sig, k);
    OPENSSL_cleanse(em, sizeof(em));
    if (ok) *siglenOut = k;
    return ok;
}

static int mgf1_ossl(const EVP_MD *md, size_t hlen, const uint8_t *seed, size_t seedLen,
                     uint8_t *out, size_t outLen) {
    uint8_t buf[128 + 4];
    uint8_t digest[64];
    if (seedLen > 128 || hlen > 64) return 0;
    memcpy(buf, seed, seedLen);
    size_t off = 0;
    uint32_t counter = 0;
    while (off < outLen) {
        buf[seedLen]     = (uint8_t)(counter >> 24);
        buf[seedLen + 1] = (uint8_t)(counter >> 16);
        buf[seedLen + 2] = (uint8_t)(counter >> 8);
        buf[seedLen + 3] = (uint8_t)(counter);
        unsigned int dlen = 0;
        if (EVP_Digest(buf, seedLen + 4, digest, &dlen, md, NULL) != 1) return 0;
        size_t take = outLen - off < hlen ? outLen - off : hlen;
        memcpy(out + off, digest, take);
        off += take;
        counter++;
    }
    return 1;
}

int sec_rsa_pss_sign(const uint8_t *n, CFIndex nlen,
                     const uint8_t *d, CFIndex dlen,
                     int hashAlg, const uint8_t *hash, CFIndex hlen,
                     uint8_t *sig, CFIndex *siglenOut) {
    while (nlen > 1 && n[0] == 0) { n++; nlen--; }
    size_t expectedHlen = 0;
    const EVP_MD *md = hash_alg_to_md(hashAlg, &expectedHlen);
    if (!md || !hash || (size_t)hlen != expectedHlen || !sig || !siglenOut) return 0;
    size_t k = (size_t)nlen;
    size_t sLen = expectedHlen;
    if (k < expectedHlen + sLen + 2 || k > 1024) return 0;

    unsigned int topByte = n[0];
    int leadingZeros = 0;
    for (int b = 7; b >= 0; b--) {
        if (topByte & (1u << b)) break;
        leadingZeros++;
    }
    size_t emBits = k * 8 - (size_t)leadingZeros - 1;
    size_t maskBits = 8 * k - emBits;

    uint8_t salt[64];
    if (RAND_bytes(salt, (int)sLen) != 1) return 0;

    uint8_t mPrime[8 + 64 + 64];
    memset(mPrime, 0, 8);
    memcpy(mPrime + 8, hash, expectedHlen);
    memcpy(mPrime + 8 + expectedHlen, salt, sLen);

    uint8_t H[64];
    unsigned int outHlen = 0;
    if (EVP_Digest(mPrime, 8 + expectedHlen + sLen, H, &outHlen, md, NULL) != 1) return 0;

    size_t dbLen = k - expectedHlen - 1;
    uint8_t db[1024], dbMask[1024], em[1024];
    memset(db, 0, dbLen);
    db[dbLen - sLen - 1] = 0x01;
    memcpy(db + dbLen - sLen, salt, sLen);

    if (!mgf1_ossl(md, expectedHlen, H, expectedHlen, dbMask, dbLen)) return 0;
    for (size_t i = 0; i < dbLen; i++) em[i] = db[i] ^ dbMask[i];
    if (maskBits > 0 && maskBits < 8) {
        em[0] &= (uint8_t)(0xffu >> maskBits);
    }
    memcpy(em + dbLen, H, expectedHlen);
    em[k - 1] = 0xbc;

    int ok = sec_rsa_private_op(n, nlen, d, dlen, em, (CFIndex)k, sig, (CFIndex)k);
    OPENSSL_cleanse(salt, sizeof(salt));
    OPENSSL_cleanse(db, sizeof(db));
    OPENSSL_cleanse(em, sizeof(em));
    if (ok) *siglenOut = (CFIndex)k;
    return ok;
}

int sec_rsa_pss_verify(const uint8_t *n, CFIndex nlen,
                       const uint8_t *e, CFIndex elen,
                       int hashAlg, const uint8_t *hash, CFIndex hlen,
                       const uint8_t *sig, CFIndex siglen) {
    size_t expectedHlen = 0;
    const EVP_MD *md = hash_alg_to_md(hashAlg, &expectedHlen);
    if (!md || !hash || (size_t)hlen != expectedHlen || !sig || siglen <= 0) return 0;
    EVP_PKEY *pkey = make_rsa_pubkey(n, nlen, e, elen);
    if (!pkey) return 0;
    EVP_PKEY_CTX *vctx = EVP_PKEY_CTX_new(pkey, NULL);
    int ok = 0;
    if (vctx &&
        EVP_PKEY_verify_init(vctx) == 1 &&
        EVP_PKEY_CTX_set_rsa_padding(vctx, RSA_PKCS1_PSS_PADDING) == 1 &&
        EVP_PKEY_CTX_set_signature_md(vctx, md) == 1 &&
        EVP_PKEY_CTX_set_rsa_mgf1_md(vctx, md) == 1 &&
        EVP_PKEY_CTX_set_rsa_pss_saltlen(vctx, RSA_PSS_SALTLEN_AUTO) == 1 &&
        EVP_PKEY_verify(vctx, sig, (size_t)siglen, hash, (size_t)hlen) == 1) {
        ok = 1;
    }
    EVP_PKEY_CTX_free(vctx);
    EVP_PKEY_free(pkey);
    return ok;
}

static int export_bn_param(const EVP_PKEY *pkey, const char *name,
                           uint8_t *out, CFIndex *lenOut, CFIndex bufMax) {
    BIGNUM *bn = NULL;
    if (EVP_PKEY_get_bn_param(pkey, name, &bn) != 1 || !bn) return 0;
    int nbytes = BN_num_bytes(bn);
    if (nbytes <= 0 || (CFIndex)nbytes > bufMax) {
        BN_clear_free(bn);
        return 0;
    }
    BN_bn2bin(bn, out);
    *lenOut = (CFIndex)nbytes;
    BN_clear_free(bn);
    return 1;
}

int sec_rsa_gen_key(int bits,
                    uint8_t *nOut, CFIndex *nLenOut,
                    uint8_t *eOut, CFIndex *eLenOut,
                    uint8_t *dOut, CFIndex *dLenOut,
                    uint8_t *pOut, CFIndex *pLenOut,
                    uint8_t *qOut, CFIndex *qLenOut,
                    CFIndex bufMax) {
    if (bits < 512 || bits > 8192) return 0;
    EVP_PKEY *pkey = EVP_RSA_gen((unsigned int)bits);
    if (!pkey) return 0;
    int ok = 1;
    if (!export_bn_param(pkey, OSSL_PKEY_PARAM_RSA_N, nOut, nLenOut, bufMax) ||
        !export_bn_param(pkey, OSSL_PKEY_PARAM_RSA_E, eOut, eLenOut, bufMax) ||
        !export_bn_param(pkey, OSSL_PKEY_PARAM_RSA_D, dOut, dLenOut, bufMax) ||
        !export_bn_param(pkey, OSSL_PKEY_PARAM_RSA_FACTOR1, pOut, pLenOut, bufMax) ||
        !export_bn_param(pkey, OSSL_PKEY_PARAM_RSA_FACTOR2, qOut, qLenOut, bufMax)) {
        ok = 0;
    }
    EVP_PKEY_free(pkey);
    return ok;
}

void sec_rsa_crt(const uint8_t *p, CFIndex plen,
                 const uint8_t *q, CFIndex qlen,
                 const uint8_t *d, CFIndex dlen,
                 uint8_t *dpOut, uint8_t *dqOut, uint8_t *qinvOut) {
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *bn_p = BN_bin2bn(p, (int)plen, NULL);
    BIGNUM *bn_q = BN_bin2bn(q, (int)qlen, NULL);
    BIGNUM *bn_d = BN_bin2bn(d, (int)dlen, NULL);
    BIGNUM *bn_pm1 = BN_new();
    BIGNUM *bn_qm1 = BN_new();
    BIGNUM *bn_dp = BN_new();
    BIGNUM *bn_dq = BN_new();
    BIGNUM *bn_qinv = BN_new();
    if (ctx && bn_p && bn_q && bn_d && bn_pm1 && bn_qm1 && bn_dp && bn_dq && bn_qinv) {
        BN_sub(bn_pm1, bn_p, BN_value_one());
        BN_sub(bn_qm1, bn_q, BN_value_one());
        BN_mod(bn_dp, bn_d, bn_pm1, ctx);
        BN_mod(bn_dq, bn_d, bn_qm1, ctx);
        BN_mod_inverse(bn_qinv, bn_q, bn_p, ctx);
        if (dpOut) bn_to_fixed(bn_dp, dpOut, plen);
        if (dqOut) bn_to_fixed(bn_dq, dqOut, qlen);
        if (qinvOut) bn_to_fixed(bn_qinv, qinvOut, plen);
    }
    BN_clear_free(bn_qinv);
    BN_clear_free(bn_dq);
    BN_clear_free(bn_dp);
    BN_clear_free(bn_qm1);
    BN_clear_free(bn_pm1);
    BN_clear_free(bn_d);
    BN_clear_free(bn_q);
    BN_clear_free(bn_p);
    BN_CTX_free(ctx);
}

int sec_verify_signature(SecCertificateRef child, SecCertificateRef issuer) {
    if (!child || !issuer || !child->der || !issuer->der) return 0;
    const unsigned char *cp = CFDataGetBytePtr(child->der);
    const unsigned char *ip = CFDataGetBytePtr(issuer->der);
    X509 *xc = d2i_X509(NULL, &cp, (long)CFDataGetLength(child->der));
    X509 *xi = d2i_X509(NULL, &ip, (long)CFDataGetLength(issuer->der));
    int ok = 0;
    if (xc && xi) {
        EVP_PKEY *pub = X509_get0_pubkey(xi);
        if (pub && X509_verify(xc, pub) == 1) {
            ok = 1;
        }
    }
    X509_free(xi);
    X509_free(xc);
    return ok;
}
