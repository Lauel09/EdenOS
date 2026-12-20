/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SecEdenEC.c -- OpenSSL 3.5 LTS backed Elliptic Curve (P-256/P-384/P-521)
 * operations for EdenOS Security.framework.
 *
 * Return convention (matching Security.framework internal contract):
 *   1 = success, 0 = failure.
 */
#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/core_names.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>

static const uint8_t kOidP256[] = {0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07};
static const uint8_t kOidP384[] = {0x2b,0x81,0x04,0x00,0x22};
static const uint8_t kOidP521[] = {0x2b,0x81,0x04,0x00,0x23};

int sec_ec_curve_from_oid(const uint8_t *oid, CFIndex len) {
    if (!oid) return 0;
    if (len == (CFIndex)sizeof(kOidP256) && memcmp(oid, kOidP256, sizeof(kOidP256)) == 0) return SEC_EC_P256;
    if (len == (CFIndex)sizeof(kOidP384) && memcmp(oid, kOidP384, sizeof(kOidP384)) == 0) return SEC_EC_P384;
    if (len == (CFIndex)sizeof(kOidP521) && memcmp(oid, kOidP521, sizeof(kOidP521)) == 0) return SEC_EC_P521;
    return 0;
}

CFIndex sec_ec_coord_len(int curve) {
    switch (curve) {
        case SEC_EC_P256: return 32;
        case SEC_EC_P384: return 48;
        case SEC_EC_P521: return 66;
        default:          return 0;
    }
}

static int curve_to_nid(int curve) {
    switch (curve) {
        case SEC_EC_P256: return NID_X9_62_prime256v1;
        case SEC_EC_P384: return NID_secp384r1;
        case SEC_EC_P521: return NID_secp521r1;
        default:          return NID_undef;
    }
}

static const char *curve_to_ossl_name(int curve) {
    switch (curve) {
        case SEC_EC_P256: return "prime256v1";
        case SEC_EC_P384: return "secp384r1";
        case SEC_EC_P521: return "secp521r1";
        default:          return NULL;
    }
}

int sec_ec_on_curve(int curve, const uint8_t *qx, const uint8_t *qy) {
    int nid = curve_to_nid(curve);
    CFIndex clen = sec_ec_coord_len(curve);
    if (nid == NID_undef || clen == 0 || !qx || !qy) return 0;
    EC_GROUP *grp = EC_GROUP_new_by_curve_name(nid);
    BN_CTX *ctx = BN_CTX_new();
    EC_POINT *pt = grp ? EC_POINT_new(grp) : NULL;
    BIGNUM *bx = BN_bin2bn(qx, (int)clen, NULL);
    BIGNUM *by = BN_bin2bn(qy, (int)clen, NULL);
    int ok = 0;
    if (grp && ctx && pt && bx && by) {
        if (EC_POINT_set_affine_coordinates(grp, pt, bx, by, ctx) == 1 &&
            EC_POINT_is_on_curve(grp, pt, ctx) == 1 &&
            EC_POINT_is_at_infinity(grp, pt) == 0) {
            ok = 1;
        }
    }
    BN_free(by);
    BN_free(bx);
    EC_POINT_free(pt);
    BN_CTX_free(ctx);
    EC_GROUP_free(grp);
    return ok;
}

int sec_ec_pubkey(int curve, const uint8_t *priv, uint8_t *qx, uint8_t *qy) {
    int nid = curve_to_nid(curve);
    CFIndex clen = sec_ec_coord_len(curve);
    if (nid == NID_undef || clen == 0 || !priv || !qx || !qy) return 0;
    EC_GROUP *grp = EC_GROUP_new_by_curve_name(nid);
    BN_CTX *ctx = BN_CTX_new();
    EC_POINT *pt = grp ? EC_POINT_new(grp) : NULL;
    BIGNUM *bd = BN_bin2bn(priv, (int)clen, NULL);
    BIGNUM *bx = BN_new();
    BIGNUM *by = BN_new();
    int ok = 0;
    if (grp && ctx && pt && bd && bx && by && !BN_is_zero(bd)) {
        BN_set_flags(bd, BN_FLG_CONSTTIME);
        if (EC_POINT_mul(grp, pt, bd, NULL, NULL, ctx) == 1 &&
            EC_POINT_get_affine_coordinates(grp, pt, bx, by, ctx) == 1 &&
            BN_bn2binpad(bx, qx, (int)clen) == (int)clen &&
            BN_bn2binpad(by, qy, (int)clen) == (int)clen) {
            ok = 1;
        }
    }
    BN_free(by);
    BN_free(bx);
    BN_clear_free(bd);
    EC_POINT_free(pt);
    BN_CTX_free(ctx);
    EC_GROUP_free(grp);
    return ok;
}

int sec_ec_random_scalar(int curve, uint8_t *out) {
    int nid = curve_to_nid(curve);
    CFIndex clen = sec_ec_coord_len(curve);
    if (nid == NID_undef || clen == 0 || !out) return 0;
    EC_GROUP *grp = EC_GROUP_new_by_curve_name(nid);
    BIGNUM *order = BN_new();
    BIGNUM *r = BN_new();
    BIGNUM *ord_m1 = BN_new();
    int ok = 0;
    if (grp && order && r && ord_m1 &&
        EC_GROUP_get_order(grp, order, NULL) == 1 &&
        BN_sub(ord_m1, order, BN_value_one()) == 1 &&
        BN_rand_range(r, ord_m1) == 1 &&
        BN_add_word(r, 1) == 1 &&
        BN_bn2binpad(r, out, (int)clen) == (int)clen) {
        ok = 1;
    }
    BN_clear_free(ord_m1);
    BN_clear_free(r);
    BN_free(order);
    EC_GROUP_free(grp);
    return ok;
}

int sec_ecdh(int curve, const uint8_t *priv, const uint8_t *px, const uint8_t *py, uint8_t *secret) {
    int nid = curve_to_nid(curve);
    CFIndex clen = sec_ec_coord_len(curve);
    if (nid == NID_undef || clen == 0 || !priv || !px || !py || !secret) return 0;
    EC_GROUP *grp = EC_GROUP_new_by_curve_name(nid);
    BN_CTX *ctx = BN_CTX_new();
    EC_POINT *peer = grp ? EC_POINT_new(grp) : NULL;
    EC_POINT *shared = grp ? EC_POINT_new(grp) : NULL;
    BIGNUM *bd = BN_bin2bn(priv, (int)clen, NULL);
    BIGNUM *bpx = BN_bin2bn(px, (int)clen, NULL);
    BIGNUM *bpy = BN_bin2bn(py, (int)clen, NULL);
    BIGNUM *sx = BN_new();
    int ok = 0;
    if (grp && ctx && peer && shared && bd && bpx && bpy && sx && !BN_is_zero(bd)) {
        BN_set_flags(bd, BN_FLG_CONSTTIME);
        if (EC_POINT_set_affine_coordinates(grp, peer, bpx, bpy, ctx) == 1 &&
            EC_POINT_is_on_curve(grp, peer, ctx) == 1 &&
            EC_POINT_mul(grp, shared, NULL, peer, bd, ctx) == 1 &&
            EC_POINT_is_at_infinity(grp, shared) == 0 &&
            EC_POINT_get_affine_coordinates(grp, shared, sx, NULL, ctx) == 1 &&
            BN_bn2binpad(sx, secret, (int)clen) == (int)clen) {
            ok = 1;
        }
    }
    BN_clear_free(sx);
    BN_free(bpy);
    BN_free(bpx);
    BN_clear_free(bd);
    EC_POINT_free(shared);
    EC_POINT_free(peer);
    BN_CTX_free(ctx);
    EC_GROUP_free(grp);
    return ok;
}

static EVP_PKEY *make_ec_evp_key(int curve, const uint8_t *priv,
                                 const uint8_t *qx, const uint8_t *qy) {
    const char *cname = curve_to_ossl_name(curve);
    CFIndex clen = sec_ec_coord_len(curve);
    if (!cname || clen == 0) return NULL;
    uint8_t pubbuf[1 + 66 * 2];
    uint8_t derivedX[66], derivedY[66];
    const uint8_t *useX = qx, *useY = qy;
    if ((!useX || !useY) && priv) {
        if (!sec_ec_pubkey(curve, priv, derivedX, derivedY)) return NULL;
        useX = derivedX;
        useY = derivedY;
    }
    if (!useX || !useY) return NULL;
    pubbuf[0] = 0x04;
    memcpy(pubbuf + 1, useX, (size_t)clen);
    memcpy(pubbuf + 1 + clen, useY, (size_t)clen);

    OSSL_PARAM_BLD *bld = OSSL_PARAM_BLD_new();
    BIGNUM *bd = priv ? BN_bin2bn(priv, (int)clen, NULL) : NULL;
    OSSL_PARAM *params = NULL;
    EVP_PKEY_CTX *pctx = NULL;
    EVP_PKEY *pkey = NULL;
    int selection = priv ? EVP_PKEY_KEYPAIR : EVP_PKEY_PUBLIC_KEY;

    if (bld &&
        OSSL_PARAM_BLD_push_utf8_string(bld, OSSL_PKEY_PARAM_GROUP_NAME, cname, 0) == 1 &&
        OSSL_PARAM_BLD_push_octet_string(bld, OSSL_PKEY_PARAM_PUB_KEY, pubbuf, (size_t)(1 + 2 * clen)) == 1 &&
        (!priv || (bd && OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_PRIV_KEY, bd) == 1))) {
        params = OSSL_PARAM_BLD_to_param(bld);
        pctx = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL);
        if (params && pctx && EVP_PKEY_fromdata_init(pctx) == 1) {
            if (EVP_PKEY_fromdata(pctx, &pkey, selection, params) != 1) {
                pkey = NULL;
            }
        }
    }
    EVP_PKEY_CTX_free(pctx);
    OSSL_PARAM_free(params);
    BN_clear_free(bd);
    OSSL_PARAM_BLD_free(bld);
    return pkey;
}

int sec_ecdsa_sign(int curve, const uint8_t *priv,
                   const uint8_t *hash, CFIndex hlen,
                   uint8_t *sigOut, CFIndex *sigLenOut, CFIndex sigMax) {
    if (!priv || !hash || hlen <= 0 || !sigOut || !sigLenOut || sigMax <= 0) return 0;
    EVP_PKEY *pkey = make_ec_evp_key(curve, priv, NULL, NULL);
    if (!pkey) return 0;
    EVP_PKEY_CTX *sctx = EVP_PKEY_CTX_new(pkey, NULL);
    int ok = 0;
    size_t slen = (size_t)sigMax;
    if (sctx &&
        EVP_PKEY_sign_init(sctx) == 1 &&
        EVP_PKEY_sign(sctx, sigOut, &slen, hash, (size_t)hlen) == 1) {
        *sigLenOut = (CFIndex)slen;
        ok = 1;
    }
    EVP_PKEY_CTX_free(sctx);
    EVP_PKEY_free(pkey);
    return ok;
}

int sec_ecdsa_verify(int curve, const uint8_t *qx, const uint8_t *qy,
                     const uint8_t *hash, CFIndex hlen,
                     const uint8_t *r, const uint8_t *s) {
    CFIndex clen = sec_ec_coord_len(curve);
    if (clen == 0 || !qx || !qy || !hash || hlen <= 0 || !r || !s) return 0;

    ECDSA_SIG *esig = ECDSA_SIG_new();
    BIGNUM *br = BN_bin2bn(r, (int)clen, NULL);
    BIGNUM *bs = BN_bin2bn(s, (int)clen, NULL);
    if (!esig || !br || !bs || ECDSA_SIG_set0(esig, br, bs) != 1) {
        BN_free(br);
        BN_free(bs);
        ECDSA_SIG_free(esig);
        return 0;
    }
    unsigned char *der = NULL;
    int derLen = i2d_ECDSA_SIG(esig, &der);
    ECDSA_SIG_free(esig);
    if (derLen <= 0 || !der) return 0;

    EVP_PKEY *pkey = make_ec_evp_key(curve, NULL, qx, qy);
    EVP_PKEY_CTX *vctx = pkey ? EVP_PKEY_CTX_new(pkey, NULL) : NULL;
    int ok = 0;
    if (vctx &&
        EVP_PKEY_verify_init(vctx) == 1 &&
        EVP_PKEY_verify(vctx, der, (size_t)derLen, hash, (size_t)hlen) == 1) {
        ok = 1;
    }
    EVP_PKEY_CTX_free(vctx);
    EVP_PKEY_free(pkey);
    OPENSSL_free(der);
    return ok;
}
