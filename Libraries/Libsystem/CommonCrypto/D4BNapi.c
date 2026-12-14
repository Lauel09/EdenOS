/*
 * D4BNapi.c - clean-room public CCBigNum* API (SDK Private/CommonCrypto/
 * CommonBigNum.h) and RFC 3526 DH on top of D4BN.  No corecrypto / Apple code.
 */
#include "D4BN.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int CCStatus;
enum { kCCSuccess = 0, kCCParamError = -4300, kCCMemoryFailure = -4302 };
typedef struct _CCBigNumRef *CCBigNumRef;
struct _CCBigNumRef { d4bn v; };

static CCBigNumRef mk(CCStatus *st) {
    struct _CCBigNumRef *b = calloc(1, sizeof *b);
    if (st) *st = b ? kCCSuccess : kCCMemoryFailure;
    return b;
}
CCBigNumRef CCCreateBigNum(CCStatus *st) { return mk(st); }
void CCBigNumFree(CCBigNumRef b) { free(b); }
CCStatus CCBigNumClear(CCBigNumRef b) {
    if (!b) return kCCParamError; d4bn_zero(&b->v); return kCCSuccess;
}
CCBigNumRef CCBigNumCopy(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return NULL; }
    struct _CCBigNumRef *r = mk(st);
    if (r) d4bn_copy(&r->v, &b->v);
    return r;
}
CCBigNumRef CCBigNumFromData(CCStatus *st, const void *s, size_t len) {
    if (!s) { if (st) *st = kCCParamError; return NULL; }
    struct _CCBigNumRef *r = mk(st);
    if (r) d4bn_from_be(&r->v, s, len);
    return r;
}
size_t CCBigNumToData(CCStatus *st, const CCBigNumRef b, void *to) {
    if (!b || !to) { if (st) *st = kCCParamError; return 0; }
    size_t n = (size_t)d4bn_bytelen(&b->v);
    d4bn_to_be(&b->v, to, n);
    if (st) *st = kCCSuccess;
    return n;
}
CCBigNumRef CCBigNumFromHexString(CCStatus *st, const char *s) {
    if (!s) { if (st) *st = kCCParamError; return NULL; }
    struct _CCBigNumRef *r = mk(st);
    if (r) d4bn_from_hex(&r->v, s);
    return r;
}
char *CCBigNumToHexString(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return NULL; }
    char *s = d4bn_to_hex(&b->v);
    if (st) *st = s ? 1 : kCCMemoryFailure;   /* host probe: ToHexString -> 1 */
    return s;
}
CCBigNumRef CCBigNumFromDecimalString(CCStatus *st, const char *s) {
    if (!s) { if (st) *st = kCCParamError; return NULL; }
    struct _CCBigNumRef *r = mk(st);
    if (r) d4bn_from_dec(&r->v, s);
    return r;
}
char *CCBigNumToDecimalString(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return NULL; }
    char *s = d4bn_to_dec(&b->v);
    if (st) *st = s ? kCCSuccess : kCCMemoryFailure;
    return s;
}
uint32_t CCBigNumBitCount(const CCBigNumRef b) { return b ? (uint32_t)d4bn_bitlen(&b->v) : 0; }
uint32_t CCBigNumByteCount(const CCBigNumRef b) { return b ? (uint32_t)d4bn_bytelen(&b->v) : 0; }
uint32_t CCBigNumZeroLSBCount(const CCBigNumRef b) { return b ? (uint32_t)d4bn_lsb_zero_count(&b->v) : 0; }
int CCBigNumCompare(const CCBigNumRef a, const CCBigNumRef b) {
    return (!a || !b) ? 0 : d4bn_cmp(&a->v, &b->v);
}
int CCBigNumCompareI(const CCBigNumRef a, uint32_t n) {
    return a ? d4bn_cmp_u32(&a->v, n) : -1;
}
CCStatus CCBigNumSetNegative(CCBigNumRef b) {
    if (!b) return kCCParamError; d4bn_neg(&b->v); return kCCSuccess;
}
CCStatus CCBigNumSetI(CCBigNumRef b, uint64_t n) {
    if (!b) return kCCParamError;
    if (n <= 0xffffffffu) d4bn_set_u32(&b->v, (uint32_t)n);
    else { unsigned char x[8]; for (int i = 0; i < 8; i++) x[i] = (unsigned char)(n >> (8 * (7 - i)));
           d4bn_from_be(&b->v, x, 8); }
    return kCCSuccess;
}
uint32_t CCBigNumGetI(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return 0; }
    if (st) *st = kCCSuccess;
    return b->v.used ? b->v.v[0] : 0;
}
#define BINOP(name, fn) CCStatus name(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef b) { \
    if (!r || !a || !b) return kCCParamError; fn(&r->v, &a->v, &b->v); return kCCSuccess; }
BINOP(CCBigNumAdd, d4bn_add) BINOP(CCBigNumSub, d4bn_sub) BINOP(CCBigNumMul, d4bn_mul)
BINOP(CCBigNumGCD, d4bn_gcd)
/* SDK Private/CommonCrypto/CommonBigNum.h: CCBigNumAddI/SubI/MulI take a
 * uint32_t operand.  Host probe (tools/tests/C71-probe.c): results are
 * signed (3-10 -> -7), 0xffffffff+1 carries into a new limb. */
CCStatus CCBigNumAddI(CCBigNumRef r, const CCBigNumRef a, uint32_t b) {
    if (!r || !a) return kCCParamError; d4bn_add_u32(&r->v, &a->v, b); return kCCSuccess;
}
CCStatus CCBigNumSubI(CCBigNumRef r, const CCBigNumRef a, uint32_t b) {
    if (!r || !a) return kCCParamError; d4bn_sub_u32(&r->v, &a->v, b); return kCCSuccess;
}
CCStatus CCBigNumMulI(CCBigNumRef r, const CCBigNumRef a, uint32_t b) {
    if (!r || !a) return kCCParamError; d4bn_mul_u32(&r->v, &a->v, b); return kCCSuccess;
}
/* d4bn has no lcm helper; keep the symbol well-formed: */
CCStatus CCBigNumLCM(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef b) {
    if (!r || !a || !b) return kCCParamError;
    d4bn g, t; d4bn_gcd(&g, &a->v, &b->v); d4bn_mul(&t, &a->v, &b->v);
    d4bn_divmod(&t, &g, &r->v, NULL); return kCCSuccess;
}
CCStatus CCBigNumDiv(CCBigNumRef q, CCBigNumRef rem, const CCBigNumRef a, const CCBigNumRef b) {
    if (!q || !rem || !a || !b) return kCCParamError;
    d4bn_divmod(&a->v, &b->v, &q->v, &rem->v); return kCCSuccess;
}
CCStatus CCBigNumDiv2(CCBigNumRef r, const CCBigNumRef a) {
    if (!r || !a) return kCCParamError; d4bn_shr(&r->v, &a->v, 1); return kCCSuccess;
}
CCStatus CCBigNumMod(CCBigNumRef r, CCBigNumRef a, CCBigNumRef m) {
    if (!r || !a || !m) return kCCParamError; d4bn_mod(&r->v, &a->v, &m->v); return kCCSuccess;
}
CCStatus CCBigNumModI(uint32_t *out, CCBigNumRef a, uint32_t m) {
    if (!out || !a || !m) return kCCParamError;
    d4bn t; d4bn_set_u32(&t, m); d4bn_mod(&t, &a->v, &t); *out = t.v[0]; return kCCSuccess;
}
CCStatus CCBigNumSquare(CCBigNumRef r, const CCBigNumRef a) { return CCBigNumMul(r, a, a); }
CCStatus CCBigNumMulMod(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef b, const CCBigNumRef m) {
    if (!r || !a || !b || !m) return kCCParamError;
    d4bn t; d4bn_mul(&t, &a->v, &b->v); d4bn_mod(&r->v, &t, &m->v); return kCCSuccess;
}
CCStatus CCBigNumSquareMod(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef m) {
    return CCBigNumMulMod(r, a, a, m);
}
CCStatus CCBigNumInverseMod(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef m) {
    if (!r || !a || !m) return kCCParamError;
    return d4bn_inverse_mod(&r->v, &a->v, &m->v) ? kCCParamError : kCCSuccess;
}
CCStatus CCBigNumModExp(CCBigNumRef r, const CCBigNumRef a, const CCBigNumRef p, const CCBigNumRef m) {
    if (!r || !a || !p || !m) return kCCParamError;
    d4bn_modexp(&r->v, &a->v, &p->v, &m->v); return kCCSuccess;
}
CCStatus CCBigNumLeftShift(CCBigNumRef r, const CCBigNumRef a, uint32_t n) {
    if (!r || !a) return kCCParamError; d4bn_shl(&r->v, &a->v, n); return kCCSuccess;
}
CCStatus CCBigNumRightShift(CCBigNumRef r, const CCBigNumRef a, uint32_t n) {
    if (!r || !a) return kCCParamError; d4bn_shr(&r->v, &a->v, n); return kCCSuccess;
}
CCBigNumRef CCBigNumCreateRandom(CCStatus *st, int bits, int top, int bottom) {
    struct _CCBigNumRef *r = mk(st);
    if (r) d4bn_rand(&r->v, bits, top, bottom);
    return r;
}
int CCBigNumIsPrime(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return 0; }
    if (st) *st = kCCSuccess; return d4bn_is_prime(&b->v, 16);
}
int CCBigNumIsOdd(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return 0; }
    if (st) *st = kCCSuccess; return d4bn_is_odd(&b->v);
}
int CCBigNumIsZero(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return 0; }
    if (st) *st = kCCSuccess; return d4bn_is_zero(&b->v);
}
int CCBigNumIsNegative(CCStatus *st, const CCBigNumRef b) {
    if (!b) { if (st) *st = kCCParamError; return 0; }
    if (st) *st = kCCSuccess; return b->v.neg;
}
/* Montgomery SPI (public struct out-param) */
CCStatus CCBigNumMontgomerySetup(CCBigNumRef num, uint32_t *rho) {
    if (!num || !rho) return kCCParamError;
    uint32_t inv = 1;
    for (int i = 0; i < 5; i++) inv *= 2u - num->v.v[0] * inv;
    *rho = (uint32_t)(0u - inv); return kCCSuccess;
}
CCStatus CCBigNumMontgomeryNormalization(CCBigNumRef r, CCBigNumRef m) {
    if (!r || !m) return kCCParamError; d4bn_mont mt; d4bn_mont_init(&mt, &m->v);
    d4bn_copy(&r->v, &mt.r2); return kCCSuccess;
}
CCStatus CCBigNumMontgomeryReduce(CCBigNumRef x, CCBigNumRef m, uint32_t rho) {
    if (!x || !m) return kCCParamError;
    d4bn_mont mt; d4bn_mont_init(&mt, &m->v); mt.mprime = rho;
    d4bn t; d4bn_mont_mul(&t, &x->v, &mt.r, &mt); d4bn_copy(&x->v, &t); return kCCSuccess;
}

