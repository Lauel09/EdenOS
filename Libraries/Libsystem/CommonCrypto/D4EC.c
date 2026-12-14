/*
 * D4EC.c - clean-room EC cryptor (sprint 11 D4).  Ravyn-original; no
 * corecrypto / OpenSSL / Apple source is read, copied or linked.  Curve
 * parameters are the public NIST prime curves (FIPS 186-5 / SEC 1), verified
 * against `openssl ecparam -param_enc explicit -text` on the host Mac.
 * Affine point arithmetic over Fp uses the D4BN clean-room bignum.
 */
#include "D4BN.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int CCCryptorStatus;
typedef uint32_t CCECKeyType, CCECKeyExternalFormat;
typedef struct _CCECCryptor *CCECCryptorRef;
enum { CC_SUCCESS = 0, CC_PARAM = -4300, CC_NOMEM = -4302,
       CC_DECODE = -4304, CC_UNIMPL = -4305, CC_NOTVERIFIED = -4300 };
enum { ccECKeyPublic = 0, ccECKeyPrivate = 1, ccECBadKey = 99 };
enum { kCCImportKeyBinary = 0, kCCImportKeyDER = 1 };
extern int CCRandomGenerateBytes(void *, size_t);

typedef struct {
    d4bn p, a, b, n, gx, gy;
    int bits, fbytes;
} curve;

typedef struct { d4bn x, y; int inf; } pt;
struct _CCECCryptor {
    const curve *c;
    pt q;
    d4bn d;
    int type, bits;
};

/* hex constants: P-192, P-224, P-256, P-384, P-521 from openssl ecparam
 * (FIPS 186-5 / SEC 1). */
static const char *curves[5][6] = {
    { /* P-192 */
      "fffffffffffffffffffffffffffffffeffffffffffffffff",
      "fffffffffffffffffffffffffffffffefffffffffffffffc",
      "64210519e59c80e70fa7e9ab72243049feb8deecc146b9b1",
      "ffffffffffffffffffffffff99def836146bc9b1b4d22831",
      "188da80eb03090f67cbf20eb43a18800f4ff0afd82ff1012",
      "07192b95ffc8da78631011ed6b24cdd573f977a11e794811" },
    { /* P-224 */
      "ffffffffffffffffffffffffffffffff000000000000000000000001",
      "fffffffffffffffffffffffffffffffefffffffffffffffffffffffe",
      "b4050a850c04b3abf54132565044b0b7d7bfd8ba270b39432355ffb4",
      "ffffffffffffffffffffffffffff16a2e0b8f03e13dd29455c5c2a3d",
      "b70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21",
      "bd376388b5f723fb4c22dfe6cd4375a05a07476444d5819985007e34" },
    { /* P-256 */
      "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
      "ffffffff00000001000000000000000000000000fffffffffffffffffffffffc",
      "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
      "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
      "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
      "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5" },
    { /* P-384 */
      "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
      "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000fffffffc",
      "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
      "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973",
      "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
      "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f" },
    { /* P-521 */
      "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
      "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffc",
      "51953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b503f00",
      "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409",
      "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66",
      "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650" }
};

static curve cc[5];
static int cc_init = 0;
static void init_curves(void) {
    if (cc_init) return;
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 6; j++) d4bn_from_hex(&(&cc[i].p)[j], curves[i][j]);
        cc[i].bits = d4bn_bitlen(&cc[i].p);
        cc[i].fbytes = (cc[i].bits + 7) / 8;
    }
    cc_init = 1;
}
static const curve *curve_for(int bits) {
    init_curves();
    if (bits == 192) return &cc[0];
    if (bits == 224) return &cc[1];
    if (bits == 256) return &cc[2];
    if (bits == 384) return &cc[3];
    if (bits == 521) return &cc[4];
    return NULL;
}
/* Imports know the encoded field length, not the nominal curve bit count:
 * P-521 encodes 66 field bytes (528 bits of storage, 521 significant bits). */
static const curve *curve_for_fbytes(size_t f) {
    init_curves();
    if (f == 24) return &cc[0];
    if (f == 28) return &cc[1];
    if (f == 32) return &cc[2];
    if (f == 48) return &cc[3];
    if (f == 66) return &cc[4];
    return NULL;
}

/* --------------------------- field / points ----------------------------- */
static void fadd(d4bn *r, const d4bn *a, const d4bn *b, const curve *c) {
    d4bn t; d4bn_add(&t, a, b); d4bn_mod(r, &t, &c->p);
}
static void fsub(d4bn *r, const d4bn *a, const d4bn *b, const curve *c) {
    d4bn t;
    d4bn_sub(&t, a, b);
    if (t.neg) { d4bn_add(&t, &t, &c->p); }
    d4bn_mod(r, &t, &c->p);
}
static void fmul(d4bn *r, const d4bn *a, const d4bn *b, const curve *c) {
    d4bn t; d4bn_mul(&t, a, b); d4bn_mod(r, &t, &c->p);
}
static void finv(d4bn *r, const d4bn *a, const curve *c) {
    if (d4bn_inverse_mod(r, a, &c->p)) d4bn_zero(r);
}
static int pt_is_inf(const pt *p) { return p->inf || !p->x.used; }

static void pt_double(pt *r, const pt *p, const curve *c) {
    if (pt_is_inf(p)) { memset(r, 0, sizeof *r); r->inf = 1; return; }
    d4bn xx, twox, num, den, lam, t, x3, y3;
    d4bn_mul(&xx, &p->x, &p->x);
    d4bn_mod(&xx, &xx, &c->p);
    d4bn_add(&num, &xx, &xx);
    d4bn_add(&num, &num, &xx);          /* 3*x^2 + a (SEC 1 point doubling) */
    d4bn_add(&num, &num, &c->a);
    d4bn_mod(&num, &num, &c->p);
    d4bn_add(&den, &p->y, &p->y);
    d4bn_mod(&den, &den, &c->p);
    finv(&lam, &den, c);
    fmul(&lam, &num, &lam, c);
    d4bn_set_u32(&twox, 0); d4bn_add(&twox, &p->x, &p->x);
    d4bn_mod(&twox, &twox, &c->p);
    d4bn_mul(&x3, &lam, &lam); d4bn_mod(&x3, &x3, &c->p);
    fsub(&x3, &x3, &twox, c);
    fsub(&t, &p->x, &x3, c);
    d4bn_mul(&y3, &lam, &t); d4bn_mod(&y3, &y3, &c->p);
    fsub(&y3, &y3, &p->y, c);
    d4bn_copy(&r->x, &x3); d4bn_copy(&r->y, &y3); r->inf = 0;
}
static void pt_add(pt *r, const pt *p, const pt *q, const curve *c) {
    if (pt_is_inf(p)) { *r = *q; return; }
    if (pt_is_inf(q)) { *r = *p; return; }
    d4bn dx, dy, num, den, lam, t, x3, y3;
    fsub(&dx, &q->x, &p->x, c);
    if (!dx.used) {
        d4bn z; d4bn_add(&z, &p->y, &q->y); d4bn_mod(&z, &z, &c->p);
        if (!z.used) { memset(r, 0, sizeof *r); r->inf = 1; return; }
        pt_double(r, p, c); return;
    }
    fsub(&dy, &q->y, &p->y, c);
    finv(&den, &dx, c);
    fmul(&lam, &dy, &den, c);
    d4bn_mul(&x3, &lam, &lam); d4bn_mod(&x3, &x3, &c->p);
    fsub(&x3, &x3, &p->x, c); fsub(&x3, &x3, &q->x, c);
    fsub(&t, &p->x, &x3, c);
    d4bn_mul(&y3, &lam, &t); d4bn_mod(&y3, &y3, &c->p);
    fsub(&y3, &y3, &p->y, c);
    d4bn_copy(&r->x, &x3); d4bn_copy(&r->y, &y3); r->inf = 0;
}
static void pt_mul(pt *r, const pt *p, const d4bn *k, const curve *c) {
    pt acc; memset(&acc, 0, sizeof acc); acc.inf = 1;
    pt base; base = *p;
    for (int i = d4bn_bitlen(k) - 1; i >= 0; i--) {
        pt_double(&acc, &acc, c);
        if ((k->v[i / 32] >> (i % 32)) & 1) pt_add(&acc, &acc, &base, c);
    }
    *r = acc;
}
static int pt_on_curve(const pt *p, const curve *c) {
    if (pt_is_inf(p)) return 0;
    d4bn l, r, t;
    d4bn_mul(&l, &p->x, &p->x); d4bn_mod(&l, &l, &c->p);
    d4bn_mul(&l, &l, &p->x); d4bn_mod(&l, &l, &c->p);
    d4bn_mul(&t, &p->x, &c->a); d4bn_mod(&t, &t, &c->p);
    fadd(&l, &l, &t, c); fadd(&l, &l, &c->b, c);
    d4bn_mul(&r, &p->y, &p->y); d4bn_mod(&r, &r, &c->p);
    return d4bn_cmp(&l, &r) == 0;
}

static struct _CCECCryptor *ec_new(const curve *c) {
    struct _CCECCryptor *k = calloc(1, sizeof *k);
    if (k) { k->c = c; k->bits = c ? c->bits : 0; }
    return k;
}
int CCECGetKeySize(CCECCryptorRef k) { return k ? k->bits : CC_PARAM; }
CCECKeyType CCECGetKeyType(CCECCryptorRef k) { return k ? k->type : ccECBadKey; }
void CCECCryptorRelease(CCECCryptorRef k) { free(k); }

CCCryptorStatus CCECCryptorGeneratePair(size_t keysize,
        CCECCryptorRef *publicKey, CCECCryptorRef *privateKey) {
    if (!publicKey || !privateKey) return CC_PARAM;
    *publicKey = *privateKey = NULL;
    const curve *c = curve_for((int)keysize);
    if (!c) return CC_PARAM;
    struct _CCECCryptor *pub = ec_new(c), *priv = ec_new(c);
    if (!pub || !priv) { free(pub); free(priv); return CC_NOMEM; }
    unsigned char buf[80];
    d4bn one; d4bn_set_u32(&one, 1);
    for (int t = 0; t < 100; t++) {
        if (CCRandomGenerateBytes(buf, (size_t)c->fbytes)) break;
        d4bn_from_be(&priv->d, buf, (size_t)c->fbytes);
        d4bn_mod(&priv->d, &priv->d, &c->n);
        if (!priv->d.used) continue;
        pt g = { {0}, {0}, 0 };
        d4bn_copy(&g.x, &c->gx); d4bn_copy(&g.y, &c->gy);
        pt_mul(&priv->q, &g, &priv->d, c);
        if (!pt_is_inf(&priv->q)) break;
    }
    if (pt_is_inf(&priv->q)) { free(pub); free(priv); return CC_PARAM; }
    pub->q = priv->q;
    pub->type = ccECKeyPublic; priv->type = ccECKeyPrivate;
    *publicKey = pub; *privateKey = priv;
    return CC_SUCCESS;
}
CCECCryptorRef CCECCryptorCreatePublicKeyFromPrivateKey(CCECCryptorRef priv) {
    if (!priv || priv->type != ccECKeyPrivate) return NULL;
    struct _CCECCryptor *r = ec_new(priv->c);
    if (r) { r->q = priv->q; r->type = ccECKeyPublic; }
    return r;
}
CCECCryptorRef CCECCryptorGetPublicKeyFromPrivateKey(CCECCryptorRef priv) {
    return CCECCryptorCreatePublicKeyFromPrivateKey(priv);
}

CCCryptorStatus CCECCryptorCreateFromData(size_t keySize, uint8_t *qx, size_t qxl,
        uint8_t *qy, size_t qyl, CCECCryptorRef *ref) {
    if (!ref || !qx || !qy) return CC_PARAM;
    *ref = NULL;
    const curve *c = curve_for((int)keySize);
    /* Host probe: coordinates may be supplied with their minimal significant
     * byte length (e.g. 65 bytes for a P-521 Y whose top byte is zero). */
    if (!c || !qxl || !qyl || qxl > (size_t)c->fbytes || qyl > (size_t)c->fbytes)
        return CC_PARAM;
    struct _CCECCryptor *r = ec_new(c);
    if (!r) return CC_NOMEM;
    d4bn_from_be(&r->q.x, qx, qxl); d4bn_from_be(&r->q.y, qy, qyl);
    if (!pt_on_curve(&r->q, c)) { free(r); return CC_PARAM; }
    r->type = ccECKeyPublic;
    *ref = r;
    return CC_SUCCESS;
}
CCCryptorStatus CCECCryptorGetKeyComponents(CCECCryptorRef k, size_t *keySize,
        uint8_t *qx, size_t *qxl, uint8_t *qy, size_t *qyl,
        uint8_t *d, size_t *dl) {
    if (!k) return CC_PARAM;
    if (keySize) *keySize = (size_t)k->bits;
    /* Host probe: Apple returns the minimal significant byte length for each
     * coordinate (a P-521 Y with a zero top byte comes back as 65 bytes). */
    if (qx && qxl) { size_t bl = (size_t)d4bn_bytelen(&k->q.x);
        if (*qxl < bl) { *qxl = bl; return CC_NOMEM; }
        d4bn_to_be(&k->q.x, qx, bl); *qxl = bl; }
    if (qy && qyl) { size_t bl = (size_t)d4bn_bytelen(&k->q.y);
        if (*qyl < bl) { *qyl = bl; return CC_NOMEM; }
        d4bn_to_be(&k->q.y, qy, bl); *qyl = bl; }
    if (d && dl) { if (k->type != ccECKeyPrivate) { *dl = 0; }
        else { size_t bl = (size_t)d4bn_bytelen(&k->d);
               if (*dl < bl) { *dl = bl; return CC_NOMEM; }
               d4bn_to_be(&k->d, d, bl); *dl = bl; } }
    return CC_SUCCESS;
}

/* X9.63 uncompressed: 0x04 || X || Y (fixed field length). */
CCCryptorStatus CCECCryptorExportPublicKey(CCECCryptorRef k, void *out, size_t *outLen) {
    if (!k || !out || !outLen) return CC_PARAM;
    size_t need = 1 + 2 * (size_t)k->c->fbytes;
    if (*outLen < need) { *outLen = need; return CC_NOMEM; }
    unsigned char *o = out;
    o[0] = 4;
    d4bn_to_be(&k->q.x, o + 1, (size_t)k->c->fbytes);
    d4bn_to_be(&k->q.y, o + 1 + k->c->fbytes, (size_t)k->c->fbytes);
    *outLen = need;
    return CC_SUCCESS;
}
CCCryptorStatus CCECCryptorExportKey(CCECKeyExternalFormat format, void *out,
        size_t *outLen, CCECKeyType keyType, CCECCryptorRef k) {
    if (format != kCCImportKeyBinary) return CC_UNIMPL;
    if (keyType == ccECKeyPublic) return CCECCryptorExportPublicKey(k, out, outLen);
    if (keyType != ccECKeyPrivate || !k || !out || !outLen) return CC_PARAM;
    size_t f = (size_t)k->c->fbytes;
    /* Host probe (SDK Private/CommonCrypto/CommonECCryptor.h): the binary
     * private package is X9.63 public point (0x04 || X || Y) followed by the
     * private scalar, i.e. 1 + 3*f bytes. */
    size_t need = 1 + 3 * f;
    if (*outLen < need) { *outLen = need; return CC_NOMEM; }
    unsigned char *o = out;
    o[0] = 4;
    d4bn_to_be(&k->q.x, o + 1, f);
    d4bn_to_be(&k->q.y, o + 1 + f, f);
    d4bn_to_be(&k->d, o + 1 + 2 * f, f);
    *outLen = need;
    return CC_SUCCESS;
}
CCCryptorStatus CCECCryptorImportPublicKey(const void *in, size_t len, CCECCryptorRef *ref) {
    if (!ref || !in || len < 2) return CC_PARAM;
    *ref = NULL;
    const unsigned char *p = in;
    size_t f = (len - 1) / 2;
    const curve *c = curve_for_fbytes(f);
    if (!c || (len != 1 + 2 * f) || p[0] != 4 || f != (size_t)c->fbytes) return CC_PARAM;
    struct _CCECCryptor *r = ec_new(c);
    if (!r) return CC_NOMEM;
    d4bn_from_be(&r->q.x, p + 1, f);
    d4bn_from_be(&r->q.y, p + 1 + f, f);
    if (!pt_on_curve(&r->q, c)) { free(r); return CC_DECODE; }
    r->type = ccECKeyPublic;
    *ref = r;
    return CC_SUCCESS;
}
CCCryptorStatus CCECCryptorImportKey(CCECKeyExternalFormat format, const void *in,
        size_t len, CCECKeyType keyType, CCECCryptorRef *ref) {
    if (format == kCCImportKeyBinary && keyType == ccECKeyPublic)
        return CCECCryptorImportPublicKey(in, len, ref);
    if (format != kCCImportKeyBinary || keyType != ccECKeyPrivate || !ref || !in)
        return CC_PARAM;
    *ref = NULL;
    /* Host probe: binary private = 0x04 || X || Y || d, i.e. 1 + 3*f bytes. */
    if (len < 4) return CC_PARAM;
    size_t f = (len - 1) / 3;
    const curve *c = curve_for_fbytes(f);
    if (!c || len != 1 + 3 * f || f != (size_t)c->fbytes) return CC_PARAM;
    const unsigned char *p = in;
    if (p[0] != 4) return CC_DECODE;
    struct _CCECCryptor *r = ec_new(c);
    if (!r) return CC_NOMEM;
    d4bn_from_be(&r->q.x, p + 1, f); d4bn_from_be(&r->q.y, p + 1 + f, f);
    d4bn_from_be(&r->d, p + 1 + 2 * f, f);
    if (!pt_on_curve(&r->q, c)) { free(r); return CC_DECODE; }
    r->type = ccECKeyPrivate;
    *ref = r;
    return CC_SUCCESS;
}

/* ------------------------------ ECDSA ----------------------------------- */
/* Host probe: CommonCrypto emits/accepts DER SEQUENCE{INTEGER r, INTEGER s}. */
static size_t ec_der_int(unsigned char *o, const d4bn *v) {
    size_t n = (size_t)d4bn_bytelen(v);
    if (!n) n = 1;
    unsigned char mag[80];
    d4bn_to_be(v, mag, n);
    int pad = (mag[0] & 0x80) != 0;
    size_t j = 0;
    o[j++] = 0x02;
    o[j++] = (unsigned char)(n + (pad ? 1 : 0));
    if (pad) o[j++] = 0;
    memcpy(o + j, mag, n); j += n;
    return j;
}
/* DER length octets: short form for < 128, otherwise 0x80|count + big-endian.
 * A P-521 ECDSA signature exceeds 127 bytes and needs the long form. */
static size_t ec_der_len(unsigned char *o, size_t n) {
    if (n < 128) { o[0] = (unsigned char)n; return 1; }
    if (n < 256) { o[0] = 0x81; o[1] = (unsigned char)n; return 2; }
    o[0] = 0x82; o[1] = (unsigned char)(n >> 8); o[2] = (unsigned char)n; return 3;
}
static size_t ec_sig_der(unsigned char *o, const d4bn *r, const d4bn *s) {
    unsigned char tmp[256];
    size_t j = 0;
    j += ec_der_int(tmp + j, r);
    j += ec_der_int(tmp + j, s);
    o[0] = 0x30;
    size_t lb = ec_der_len(o + 1, j);
    memmove(o + 1 + lb, tmp, j);
    return 1 + lb + j;
}
static int ec_sig_parse(const unsigned char *p, size_t n, d4bn *r, d4bn *s) {
    if (n < 8 || p[0] != 0x30) return -1;
    size_t off = 1, len = 0;
    unsigned char lb = p[off++];
    if (lb & 0x80) {
        int k = lb & 0x7f;
        if (!k || k > 4 || off + (size_t)k > n) return -1;
        for (int i = 0; i < k; i++) len = (len << 8) | p[off++];
    } else len = lb;
    size_t content = off;
    if (off + len > n) return -1;
    for (int k = 0; k < 2; k++) {
        if (off + 2 > n || p[off] != 0x02) return -1;
        size_t l = p[off + 1], adv = l; off += 2;
        if (!l || off + l > n) return -1;
        const unsigned char *v = p + off;
        while (l > 1 && !*v) { v++; l--; }
        d4bn_from_be(k ? s : r, v, l);
        off += adv;
    }
    return off == content + len ? 0 : -1;
}
static int field_bytes_to_bn(d4bn *r, const unsigned char *p, size_t n) {
    d4bn_from_be(r, p, n); return r->used != 0;
}
CCCryptorStatus CCECCryptorSignHash(CCECCryptorRef k, const void *hashToSign,
        size_t hashSignLen, void *signedData, size_t *signedDataLen) {
    if (!k || k->type != ccECKeyPrivate || !hashToSign || !signedData || !signedDataLen)
        return CC_PARAM;
    const curve *c = k->c;
    size_t f = (size_t)c->fbytes;
    if (*signedDataLen < 72) { *signedDataLen = 72; return CC_NOMEM; }
    d4bn h, k_, r, s, t1, t2, one;
    d4bn_from_be(&h, hashToSign, hashSignLen);
    d4bn_set_u32(&one, 1);
    pt g = { {0}, {0}, 0 }, p;
    d4bn_copy(&g.x, &c->gx); d4bn_copy(&g.y, &c->gy);
    for (int tries = 0; tries < 100; tries++) {
        unsigned char buf[80];
        if (CCRandomGenerateBytes(buf, f)) return CC_PARAM;
        d4bn_from_be(&k_, buf, f);
        d4bn_mod(&k_, &k_, &c->n);
        if (!k_.used) continue;
        pt_mul(&p, &g, &k_, c);
        d4bn_mod(&r, &p.x, &c->n);
        if (!r.used) continue;
        if (d4bn_inverse_mod(&s, &k_, &c->n)) continue;
        d4bn_mul(&t1, &r, &k->d); d4bn_mod(&t2, &t1, &c->n);
        d4bn_add(&t1, &h, &t2); d4bn_mod(&t1, &t1, &c->n);
        d4bn_mul(&s, &s, &t1); d4bn_mod(&s, &s, &c->n);
        if (!s.used) continue;
        break;
    }
    unsigned char *o = signedData;
    *signedDataLen = ec_sig_der(o, &r, &s);
    return CC_SUCCESS;
}
CCCryptorStatus CCECCryptorVerifyHash(CCECCryptorRef k, const void *hash,
        size_t hashLen, const void *signedData, size_t signedDataLen, uint32_t *valid) {
    if (!k || !hash || !signedData || !valid) return CC_PARAM;
    *valid = 0;
    const curve *c = k->c;
    d4bn r, s, h, w, u1, u2, t;
    if (ec_sig_parse(signedData, signedDataLen, &r, &s)) return CC_PARAM;
    d4bn_from_be(&h, hash, hashLen);
    d4bn_mod(&r, &r, &c->n); d4bn_mod(&s, &s, &c->n);
    if (!r.used || !s.used) return CC_DECODE;
    if (d4bn_inverse_mod(&w, &s, &c->n)) return CC_DECODE;
    d4bn_mul(&u1, &h, &w); d4bn_mod(&u1, &u1, &c->n);
    d4bn_mul(&u2, &r, &w); d4bn_mod(&u2, &u2, &c->n);
    pt g = { {0}, {0}, 0 }, a, b, sum;
    d4bn_copy(&g.x, &c->gx); d4bn_copy(&g.y, &c->gy);
    pt_mul(&a, &g, &u1, c);
    pt_mul(&b, &k->q, &u2, c);
    pt_add(&sum, &a, &b, c);
    if (pt_is_inf(&sum)) return CC_DECODE;
    d4bn_mod(&t, &sum.x, &c->n);
    *valid = (d4bn_cmp(&t, &r) == 0) ? 1 : 0;
    return *valid ? CC_SUCCESS : CC_DECODE;
}

CCCryptorStatus CCECCryptorComputeSharedSecret(CCECCryptorRef priv,
        CCECCryptorRef pub, void *out, size_t *outLen) {
    if (!priv || !pub || priv->type != ccECKeyPrivate || !out || !outLen)
        return CC_PARAM;
    if (priv->c != pub->c) return CC_PARAM;
    size_t f = (size_t)priv->c->fbytes;
    if (*outLen < f) { *outLen = f; return CC_NOMEM; }
    pt s;
    pt_mul(&s, &pub->q, &priv->d, priv->c);
    if (pt_is_inf(&s)) return CC_DECODE;
    d4bn_to_be(&s.x, out, f);
    *outLen = f;
    return CC_SUCCESS;
}

