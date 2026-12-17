#include "SecEden.h"
#include <string.h>
#include "SecEdenECParams.h"

#define MAXL 17
typedef uint32_t limb;
typedef struct { limb v[MAXL]; } BN;

typedef struct {
    int id;
    int coord;
    int limbs;
    const uint8_t *p;
    const uint8_t *b;
    const uint8_t *gx;
    const uint8_t *gy;
    const uint8_t *n;
} ECCurve;

static const ECCurve CURVES[3] = {
    {SEC_EC_P256, 32, 8, P256_P, P256_B, P256_GX, P256_GY, P256_N},
    {SEC_EC_P384, 48, 12, P384_P, P384_B, P384_GX, P384_GY, P384_N},
    {SEC_EC_P521, 66, 17, P521_P, P521_B, P521_GX, P521_GY, P521_N},
};

static const uint8_t OID_P256[] = {0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07};
static const uint8_t OID_P384[] = {0x2b,0x81,0x04,0x00,0x22};
static const uint8_t OID_P521[] = {0x2b,0x81,0x04,0x00,0x23};

int sec_ec_curve_from_oid(const uint8_t *oid, CFIndex len) {
    if (len == (CFIndex)sizeof OID_P256 && memcmp(oid, OID_P256, len) == 0) return SEC_EC_P256;
    if (len == (CFIndex)sizeof OID_P384 && memcmp(oid, OID_P384, len) == 0) return SEC_EC_P384;
    if (len == (CFIndex)sizeof OID_P521 && memcmp(oid, OID_P521, len) == 0) return SEC_EC_P521;
    return 0;
}

static const ECCurve *curve_of(int id) {
    for (int i = 0; i < 3; i++) if (CURVES[i].id == id) return &CURVES[i];
    return NULL;
}

CFIndex sec_ec_coord_len(int curve) {
    const ECCurve *c = curve_of(curve);
    return c ? c->coord : 0;
}

static void bn_zero(BN *a, int limbs) { for (int i = 0; i < limbs; i++) a->v[i] = 0; }

static void bn_from_be(BN *a, const uint8_t *b, CFIndex len, int limbs) {
    bn_zero(a, limbs);
    for (CFIndex i = 0; i < len; i++) {
        int from_right = (int)(len - 1 - i);
        int li = from_right / 4;
        int sh = (from_right % 4) * 8;
        if (li < limbs) a->v[li] |= (limb)b[i] << sh;
    }
}

static void bn_to_be(const BN *a, uint8_t *out, CFIndex len) {
    for (CFIndex i = 0; i < len; i++) {
        int from_right = (int)(len - 1 - i);
        out[i] = (uint8_t)(a->v[from_right / 4] >> ((from_right % 4) * 8));
    }
}

static int bn_cmp(const BN *a, const BN *b, int limbs) {
    for (int i = limbs - 1; i >= 0; i--) {
        if (a->v[i] != b->v[i]) return a->v[i] > b->v[i] ? 1 : -1;
    }
    return 0;
}

static void bn_sub_raw(BN *a, const BN *b, int limbs) {
    uint64_t borrow = 0;
    for (int i = 0; i < limbs; i++) {
        uint64_t av = a->v[i];
        uint64_t bv = (uint64_t)b->v[i] + borrow;
        if (av >= bv) { a->v[i] = (limb)(av - bv); borrow = 0; }
        else { a->v[i] = (limb)((av + (1ULL << 32)) - bv); borrow = 1; }
    }
}

static uint32_t bn_add_raw(BN *a, const BN *b, int limbs) {
    uint64_t carry = 0;
    for (int i = 0; i < limbs; i++) {
        uint64_t s = (uint64_t)a->v[i] + b->v[i] + carry;
        a->v[i] = (limb)s;
        carry = s >> 32;
    }
    return (uint32_t)carry;
}

static void bn_mod_reduce(BN *a, const BN *mod, int limbs) {
    while (bn_cmp(a, mod, limbs) >= 0) bn_sub_raw(a, mod, limbs);
}

static void mod_addmod(const BN *a, const BN *b, const BN *mod, int limbs, BN *out) {
    *out = *a;
    uint32_t carry = bn_add_raw(out, b, limbs);
    if (carry || bn_cmp(out, mod, limbs) >= 0) bn_sub_raw(out, mod, limbs);
}

static void mod_submod(const BN *a, const BN *b, const BN *mod, int limbs, BN *out) {
    *out = *a;
    if (bn_cmp(a, b, limbs) < 0) {
        BN t = *a;
        bn_add_raw(&t, mod, limbs);
        bn_sub_raw(&t, b, limbs);
        *out = t;
    } else {
        bn_sub_raw(out, b, limbs);
    }
}

static void mod_dbl(const BN *a, const BN *mod, int limbs, BN *out) {
    *out = *a;
    uint32_t carry = 0;
    for (int i = 0; i < limbs; i++) {
        uint32_t nc = out->v[i] >> 31;
        out->v[i] = (out->v[i] << 1) | carry;
        carry = nc;
    }
    if (carry || bn_cmp(out, mod, limbs) >= 0) {
        BN t = *out;
        bn_sub_raw(&t, mod, limbs);
        *out = t;
    }
}

typedef struct {
    int limbs;
    BN mod;
    BN r2;
    uint32_t n0;
} MontCacheEntry;

static uint32_t mont_n0(uint32_t m0) {
    uint32_t inv = 1;
    for (int i = 0; i < 5; i++) inv *= 2u - m0 * inv;
    return 0u - inv;
}

static void mont_mul(const BN *a, const BN *b, const BN *mod, uint32_t n0, int limbs, BN *out) {
    uint32_t t[MAXL + 2];
    for (int i = 0; i < limbs + 2; i++) t[i] = 0;
    for (int i = 0; i < limbs; i++) {
        uint64_t ai = a->v[i];
        uint64_t c = 0;
        for (int j = 0; j < limbs; j++) {
            uint64_t u = (uint64_t)t[j] + ai * b->v[j] + c;
            t[j] = (uint32_t)u;
            c = u >> 32;
        }
        uint64_t u = (uint64_t)t[limbs] + c;
        t[limbs] = (uint32_t)u;
        t[limbs + 1] = (uint32_t)(u >> 32);

        uint64_t m = (uint32_t)(t[0] * n0);
        c = ((uint64_t)t[0] + m * mod->v[0]) >> 32;
        for (int j = 1; j < limbs; j++) {
            uint64_t v = (uint64_t)t[j] + m * mod->v[j] + c;
            t[j - 1] = (uint32_t)v;
            c = v >> 32;
        }
        uint64_t v = (uint64_t)t[limbs] + c;
        t[limbs - 1] = (uint32_t)v;
        t[limbs] = t[limbs + 1] + (uint32_t)(v >> 32);
        t[limbs + 1] = 0;
    }
    for (int i = 0; i < limbs; i++) out->v[i] = t[i];
    if (t[limbs] || bn_cmp(out, mod, limbs) >= 0) bn_sub_raw(out, mod, limbs);
}

static const MontCacheEntry *mont_get(const BN *mod, int limbs) {
    static __thread MontCacheEntry cache[8];
    static __thread int cache_n = 0;
    for (int i = 0; i < cache_n; i++) {
        if (cache[i].limbs == limbs && memcmp(cache[i].mod.v, mod->v, (size_t)limbs * sizeof(limb)) == 0)
            return &cache[i];
    }
    int idx = cache_n < 8 ? cache_n++ : 0;
    MontCacheEntry *e = &cache[idx];
    e->limbs = limbs;
    e->mod = *mod;
    e->n0 = mont_n0(mod->v[0]);
    bn_zero(&e->r2, limbs);
    e->r2.v[0] = 1;
    int total_bits = 2 * 32 * limbs;
    for (int i = 0; i < total_bits; i++) {
        BN tmp;
        mod_dbl(&e->r2, mod, limbs, &tmp);
        e->r2 = tmp;
    }
    return e;
}

static void mod_mul(const BN *a, const BN *b, const BN *mod, int limbs, BN *out) {
    BN aa = *a, bb = *b;
    bn_mod_reduce(&aa, mod, limbs);
    bn_mod_reduce(&bb, mod, limbs);
    if ((mod->v[0] & 1u) != 0) {
        const MontCacheEntry *mc = mont_get(mod, limbs);
        BN t;
        mont_mul(&aa, &bb, mod, mc->n0, limbs, &t);
        mont_mul(&t, &mc->r2, mod, mc->n0, limbs, out);
        return;
    }
    BN result;
    bn_zero(&result, limbs);
    BN cur = aa;
    int bits = limbs * 32;
    for (int i = 0; i < bits; i++) {
        if ((bb.v[i / 32] >> (i % 32)) & 1u) {
            BN t;
            mod_addmod(&result, &cur, mod, limbs, &t);
            result = t;
        }
        if (i + 1 < bits) {
            BN t;
            mod_dbl(&cur, mod, limbs, &t);
            cur = t;
        }
    }
    *out = result;
}

static void mod_pow(const BN *base, const BN *expo, const BN *mod, int limbs, BN *out) {
    BN result;
    bn_zero(&result, limbs);
    result.v[0] = 1;
    BN b = *base;
    bn_mod_reduce(&b, mod, limbs);
    int bits = limbs * 32;
    for (int i = 0; i < bits; i++) {
        if ((expo->v[i / 32] >> (i % 32)) & 1u) {
            BN t;
            mod_mul(&result, &b, mod, limbs, &t);
            result = t;
        }
        if (i + 1 < bits) {
            BN t;
            mod_mul(&b, &b, mod, limbs, &t);
            b = t;
        }
    }
    *out = result;
}

static void mod_inv(const BN *a, const BN *mod, int limbs, BN *out) {
    BN expo = *mod;
    expo.v[0] -= 2;
    mod_pow(a, &expo, mod, limbs, out);
}

typedef struct { BN x, y, z; } Jac;

static void jac_infinity(Jac *p, int limbs) {
    bn_zero(&p->x, limbs); bn_zero(&p->y, limbs); bn_zero(&p->z, limbs);
    p->y.v[0] = 1;
}

static void jac_double(const Jac *p, const BN *mod, int limbs, Jac *out) {
    BN delta, gamma, beta, alpha, t1, t2;
    mod_mul(&p->z, &p->z, mod, limbs, &delta);
    mod_mul(&p->y, &p->y, mod, limbs, &gamma);
    mod_mul(&p->x, &gamma, mod, limbs, &beta);
    mod_submod(&p->x, &delta, mod, limbs, &t1);
    mod_addmod(&p->x, &delta, mod, limbs, &t2);
    mod_mul(&t1, &t2, mod, limbs, &t1);
    mod_dbl(&t1, mod, limbs, &alpha);
    mod_addmod(&alpha, &t1, mod, limbs, &alpha);
    /* alpha = 3*(X-delta)*(X+delta) */
    BN x3, y3tmp;
    mod_mul(&alpha, &alpha, mod, limbs, &x3);
    mod_dbl(&beta, mod, limbs, &t1);
    mod_dbl(&t1, mod, limbs, &t1);
    mod_dbl(&t1, mod, limbs, &t1);
    mod_submod(&x3, &t1, mod, limbs, &x3);
    mod_addmod(&p->y, &p->z, mod, limbs, &t1);
    BN z3a;
    mod_mul(&t1, &t1, mod, limbs, &z3a);
    mod_submod(&z3a, &gamma, mod, limbs, &z3a);
    mod_submod(&z3a, &delta, mod, limbs, &z3a);
    BN g2;
    mod_mul(&gamma, &gamma, mod, limbs, &g2);
    mod_dbl(&g2, mod, limbs, &g2);
    mod_dbl(&g2, mod, limbs, &g2);
    mod_dbl(&g2, mod, limbs, &g2);
    BN t3;
    mod_dbl(&beta, mod, limbs, &t3);
    mod_dbl(&t3, mod, limbs, &t3);
    mod_submod(&t3, &x3, mod, limbs, &t3);
    mod_mul(&alpha, &t3, mod, limbs, &y3tmp);
    mod_submod(&y3tmp, &g2, mod, limbs, &y3tmp);
    out->x = x3;
    out->y = y3tmp;
    out->z = z3a;
}

static void jac_add(const Jac *p, const Jac *q, const BN *mod, int limbs, Jac *out) {
    BN z1z1, z2z2, u1, u2, s1, s2;
    bool pInf = true, qInf = true;
    for (int i = 0; i < limbs; i++) { if (p->z.v[i]) pInf = false; if (q->z.v[i]) qInf = false; }
    if (pInf) { *out = *q; return; }
    if (qInf) { *out = *p; return; }
    mod_mul(&p->z, &p->z, mod, limbs, &z1z1);
    mod_mul(&q->z, &q->z, mod, limbs, &z2z2);
    mod_mul(&p->x, &z2z2, mod, limbs, &u1);
    mod_mul(&q->x, &z1z1, mod, limbs, &u2);
    mod_mul(&p->y, &q->z, mod, limbs, &s1);
    mod_mul(&s1, &z2z2, mod, limbs, &s1);
    mod_mul(&q->y, &p->z, mod, limbs, &s2);
    mod_mul(&s2, &z1z1, mod, limbs, &s2);
    BN h, rr;
    mod_submod(&u2, &u1, mod, limbs, &h);
    mod_submod(&s2, &s1, mod, limbs, &rr);
    bool hZero = true;
    for (int i = 0; i < limbs; i++) if (h.v[i]) hZero = false;
    if (hZero) {
        bool rZero = true;
        for (int i = 0; i < limbs; i++) if (rr.v[i]) rZero = false;
        if (!rZero) { jac_infinity(out, limbs); return; }
        jac_double(p, mod, limbs, out);
        return;
    }
    BN twoH, ii, jj, r, vv;
    mod_dbl(&h, mod, limbs, &twoH);
    mod_mul(&twoH, &twoH, mod, limbs, &ii);
    mod_mul(&h, &ii, mod, limbs, &jj);
    mod_dbl(&rr, mod, limbs, &r);
    mod_mul(&u1, &ii, mod, limbs, &vv);
    BN x3, t;
    mod_mul(&r, &r, mod, limbs, &x3);
    mod_submod(&x3, &jj, mod, limbs, &x3);
    mod_dbl(&vv, mod, limbs, &t);
    mod_submod(&x3, &t, mod, limbs, &x3);
    BN y3;
    mod_submod(&vv, &x3, mod, limbs, &y3);
    mod_mul(&r, &y3, mod, limbs, &y3);
    mod_mul(&s1, &jj, mod, limbs, &t);
    mod_dbl(&t, mod, limbs, &t);
    mod_submod(&y3, &t, mod, limbs, &y3);
    BN zsum, z3;
    mod_addmod(&p->z, &q->z, mod, limbs, &zsum);
    mod_mul(&zsum, &zsum, mod, limbs, &z3);
    mod_submod(&z3, &z1z1, mod, limbs, &z3);
    mod_submod(&z3, &z2z2, mod, limbs, &z3);
    mod_mul(&z3, &h, mod, limbs, &z3);
    out->x = x3;
    out->y = y3;
    out->z = z3;
}

static void jac_to_affine(const Jac *p, const BN *mod, int limbs, BN *ax, BN *ay) {
    bool inf = true;
    for (int i = 0; i < limbs; i++) if (p->z.v[i]) inf = false;
    if (inf) { bn_zero(ax, limbs); bn_zero(ay, limbs); return; }
    BN zinv, zinv2, zinv3;
    mod_inv(&p->z, mod, limbs, &zinv);
    mod_mul(&zinv, &zinv, mod, limbs, &zinv2);
    mod_mul(&zinv2, &zinv, mod, limbs, &zinv3);
    mod_mul(&p->x, &zinv2, mod, limbs, ax);
    mod_mul(&p->y, &zinv3, mod, limbs, ay);
}

static void scalar_mul(const BN *k, const BN *px, const BN *py, const BN *mod, int limbs, BN *ax, BN *ay) {
    Jac result, addend, dbl;
    jac_infinity(&result, limbs);
    jac_infinity(&addend, limbs);
    addend.x = *px;
    addend.y = *py;
    bn_zero(&addend.z, limbs);
    addend.z.v[0] = 1;
    int bits = limbs * 32;
    for (int i = 0; i < bits; i++) {
        if ((k->v[i / 32] >> (i % 32)) & 1u) {
            Jac t;
            jac_add(&result, &addend, mod, limbs, &t);
            result = t;
        }
        if (i + 1 < bits) {
            Jac t;
            jac_double(&addend, mod, limbs, &t);
            addend = t;
        }
    }
    (void)dbl;
    jac_to_affine(&result, mod, limbs, ax, ay);
}

static void curve_bn(const ECCurve *c, const uint8_t *be, BN *out) {
    bn_from_be(out, be, c->coord, c->limbs);
}

int sec_ec_on_curve(int curve, const uint8_t *qx, const uint8_t *qy) {
    const ECCurve *c = curve_of(curve);
    if (!c) return 0;
    BN p, b, x, y, lhs, rhs, t1, t2;
    curve_bn(c, c->p, &p);
    curve_bn(c, c->b, &b);
    bn_from_be(&x, qx, c->coord, c->limbs);
    bn_from_be(&y, qy, c->coord, c->limbs);
    if (bn_cmp(&x, &p, c->limbs) >= 0 || bn_cmp(&y, &p, c->limbs) >= 0) return 0;
    mod_mul(&y, &y, &p, c->limbs, &lhs);
    mod_mul(&x, &x, &p, c->limbs, &t1);
    mod_mul(&t1, &x, &p, c->limbs, &rhs);
    t2 = x;
    mod_dbl(&t2, &p, c->limbs, &t2);
    mod_addmod(&t2, &x, &p, c->limbs, &t2);
    mod_submod(&rhs, &t2, &p, c->limbs, &rhs);
    mod_addmod(&rhs, &b, &p, c->limbs, &rhs);
    return bn_cmp(&lhs, &rhs, c->limbs) == 0;
}

static void hash_to_bn(const uint8_t *hash, CFIndex hlen, const ECCurve *c, BN *out) {
    if (hlen <= c->coord) {
        bn_from_be(out, hash, hlen, c->limbs);
    } else {
        bn_from_be(out, hash, c->coord, c->limbs);
    }
}

int sec_ecdsa_verify(int curve, const uint8_t *qx, const uint8_t *qy, const uint8_t *hash, CFIndex hlen, const uint8_t *rBytes, const uint8_t *sBytes) {
    const ECCurve *c = curve_of(curve);
    if (!c) return 0;
    if (!sec_ec_on_curve(curve, qx, qy)) return 0;
    BN p, n, qxBN, qyBN, gx, gy, r, s, w, u1, u2, e;
    curve_bn(c, c->p, &p);
    curve_bn(c, c->n, &n);
    bn_from_be(&qxBN, qx, c->coord, c->limbs);
    bn_from_be(&qyBN, qy, c->coord, c->limbs);
    curve_bn(c, c->gx, &gx);
    curve_bn(c, c->gy, &gy);
    bn_from_be(&r, rBytes, c->coord, c->limbs);
    bn_from_be(&s, sBytes, c->coord, c->limbs);
    BN zero;
    bn_zero(&zero, c->limbs);
    if (bn_cmp(&r, &zero, c->limbs) == 0 || bn_cmp(&s, &zero, c->limbs) == 0) return 0;
    if (bn_cmp(&r, &n, c->limbs) >= 0 || bn_cmp(&s, &n, c->limbs) >= 0) return 0;
    mod_inv(&s, &n, c->limbs, &w);
    hash_to_bn(hash, hlen, c, &e);
    mod_mul(&e, &w, &n, c->limbs, &u1);
    mod_mul(&r, &w, &n, c->limbs, &u2);
    BN x1, y1, x2, y2, px, py;
    scalar_mul(&u1, &gx, &gy, &p, c->limbs, &x1, &y1);
    scalar_mul(&u2, &qxBN, &qyBN, &p, c->limbs, &x2, &y2);
    Jac j1, j2, j1f, j2f;
    j1.x = x1; j1.y = y1; bn_zero(&j1.z, c->limbs); j1.z.v[0] = 1;
    j2.x = x2; j2.y = y2; bn_zero(&j2.z, c->limbs); j2.z.v[0] = 1;
    bool inf1 = true, inf2 = true;
    for (int i = 0; i < c->limbs; i++) { if (x1.v[i]) inf1 = false; if (x2.v[i]) inf2 = false; }
    (void)j1f; (void)j2f;
    Jac sum;
    if (inf1) sum = j2;
    else if (inf2) sum = j1;
    else jac_add(&j1, &j2, &p, c->limbs, &sum);
    jac_to_affine(&sum, &p, c->limbs, &px, &py);
    BN v = px;
    bn_mod_reduce(&v, &n, c->limbs);
    (void)py;
    return bn_cmp(&v, &r, c->limbs) == 0;
}

int sec_ec_pubkey(int curve, const uint8_t *priv, uint8_t *qx, uint8_t *qy) {
    const ECCurve *c = curve_of(curve);
    if (!c) return 0;
    BN p, k, gx, gy, x, y;
    curve_bn(c, c->p, &p);
    curve_bn(c, c->gx, &gx);
    curve_bn(c, c->gy, &gy);
    bn_from_be(&k, priv, c->coord, c->limbs);
    scalar_mul(&k, &gx, &gy, &p, c->limbs, &x, &y);
    bn_to_be(&x, qx, c->coord);
    bn_to_be(&y, qy, c->coord);
    return 1;
}

int sec_ec_random_scalar(int curve, uint8_t *out) {
    const ECCurve *c = curve_of(curve);
    if (!c) return 0;
    BN n;
    curve_bn(c, c->n, &n);
    for (int tries = 0; tries < 64; tries++) {
        if (SecRandomCopyBytes(NULL, c->coord, out) != 0) return 0;
        if (curve == SEC_EC_P521) out[0] &= 0x01;
        BN k;
        bn_from_be(&k, out, c->coord, c->limbs);
        BN zero;
        bn_zero(&zero, c->limbs);
        if (bn_cmp(&k, &zero, c->limbs) != 0 && bn_cmp(&k, &n, c->limbs) < 0) return 1;
    }
    return 0;
}

int sec_ecdh(int curve, const uint8_t *priv, const uint8_t *px, const uint8_t *py, uint8_t *secret) {
    const ECCurve *c = curve_of(curve);
    if (!c) return 0;
    if (!sec_ec_on_curve(curve, px, py)) return 0;
    BN p, k, x, y, sx, sy;
    curve_bn(c, c->p, &p);
    bn_from_be(&k, priv, c->coord, c->limbs);
    bn_from_be(&x, px, c->coord, c->limbs);
    bn_from_be(&y, py, c->coord, c->limbs);
    scalar_mul(&k, &x, &y, &p, c->limbs, &sx, &sy);
    (void)sy;
    bool inf = true;
    for (int i = 0; i < c->limbs; i++) if (sx.v[i]) inf = false;
    if (!inf) bn_to_be(&sx, secret, c->coord);
    else memset(secret, 0, c->coord);
    return inf ? 0 : 1;
}

static CFIndex der_int_len(const uint8_t *b, CFIndex len) {
    CFIndex i = 0;
    while (i + 1 < len && b[i] == 0) i++;
    if (b[i] & 0x80) i--;
    return len - i;
}
static CFIndex der_write_int(uint8_t *out, const uint8_t *b, CFIndex len) {
    CFIndex i = 0;
    while (i + 1 < len && b[i] == 0) i++;
    CFIndex body = len - i;
    int pad = (b[i] & 0x80) ? 1 : 0;
    out[0] = 0x02;
    out[1] = (uint8_t)(body + pad);
    CFIndex pos = 2;
    if (pad) out[pos++] = 0x00;
    memcpy(out + pos, b + i, body);
    return pos + body;
}
int sec_ecdsa_sign(int curve, const uint8_t *priv, const uint8_t *hash, CFIndex hlen, uint8_t *sigOut, CFIndex *sigLenOut, CFIndex sigMax) {
    const ECCurve *c = curve_of(curve);
    if (!c || !priv || !hash || !sigOut) return 0;
    BN p, n, gx, gy, dval, e;
    curve_bn(c, c->p, &p);
    curve_bn(c, c->n, &n);
    curve_bn(c, c->gx, &gx);
    curve_bn(c, c->gy, &gy);
    bn_from_be(&dval, priv, c->coord, c->limbs);
    hash_to_bn(hash, hlen, c, &e);
    uint8_t kb[66];
    for (int tries = 0; tries < 64; tries++) {
        if (!sec_ec_random_scalar(curve, kb)) return 0;
        BN k, x, y;
        bn_from_be(&k, kb, c->coord, c->limbs);
        scalar_mul(&k, &gx, &gy, &p, c->limbs, &x, &y);
        (void)y;
        BN r = x;
        bn_mod_reduce(&r, &n, c->limbs);
        BN zero;
        bn_zero(&zero, c->limbs);
        if (bn_cmp(&r, &zero, c->limbs) == 0) continue;
        BN kinv, rd, s;
        mod_inv(&k, &n, c->limbs, &kinv);
        mod_mul(&r, &dval, &n, c->limbs, &rd);
        mod_addmod(&e, &rd, &n, c->limbs, &s);
        mod_mul(&s, &kinv, &n, c->limbs, &s);
        if (bn_cmp(&s, &zero, c->limbs) == 0) continue;
        uint8_t rb[66], sb[66];
        bn_to_be(&r, rb, c->coord);
        bn_to_be(&s, sb, c->coord);
        CFIndex rlen = der_int_len(rb, c->coord) + 2;
        CFIndex slen = der_int_len(sb, c->coord) + 2;
        if (rlen + slen + 3 > sigMax) return 0;
        sigOut[0] = 0x30;
        CFIndex pos;
        if (rlen + slen < 128) {
            sigOut[1] = (uint8_t)(rlen + slen);
            pos = 2;
        } else {
            sigOut[1] = 0x81;
            sigOut[2] = (uint8_t)(rlen + slen);
            pos = 3;
        }
        pos += der_write_int(sigOut + pos, rb, c->coord);
        pos += der_write_int(sigOut + pos, sb, c->coord);
        *sigLenOut = pos;
        return 1;
    }
    return 0;
}
