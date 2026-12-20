/* libcompiler_rt builtins: implementations of SDK libcompiler_rt.tbd symbols (all targets).
   Sources: compiler-rt builtin specifications (LLVM docs) + C11 stdatomic.
   __int128 div/mod/mul and float<->ti conversions implemented manually (no libcall recursion).
   Behavior is pinned against the macOS host by tools/tests/C57-crt.c. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <math.h>
#include <unistd.h>
#include <sys/mman.h>

#ifdef C2_RENAME
#include "rename.h"
#endif

typedef unsigned __int128 u128;
typedef __int128 i128;
typedef struct { u128 quotient, remainder; } udivmod_ti4;

/* ---- unsigned 128 division by binary long division (shifts/sub only) ---- */
static udivmod_ti4 udivmodti4(u128 a, u128 b) {
    udivmod_ti4 r = {0, 0};
    if (b == 0) return r;
    u128 rem = 0, quo = 0;
    for (int i = 127; i >= 0; i--) {
        rem = (rem << 1) | ((a >> i) & 1);
        if (rem >= b) { rem -= b; quo |= (u128)1 << i; }
    }
    r.quotient = quo; r.remainder = rem; return r;
}
u128 __udivti3(u128 a, u128 b) { return b ? udivmodti4(a, b).quotient : 0; }
u128 __umodti3(u128 a, u128 b) { return b ? udivmodti4(a, b).remainder : 0; }
u128 __udivmodti4(u128 a, u128 b, u128 *rem) {
    udivmod_ti4 r = udivmodti4(a, b);
    if (rem) *rem = r.remainder;
    return r.quotient;
}
i128 __divti3(i128 a, i128 b) {
    if (!b) return 0;
    bool sa = a < 0, sb = b < 0;
    u128 ua = sa ? (u128)(-(a + 1)) + 1 : (u128)a;
    u128 ub = sb ? (u128)(-(b + 1)) + 1 : (u128)b;
    u128 q = udivmodti4(ua, ub).quotient;
    return (sa ^ sb) ? -(i128)q : (i128)q;
}
i128 __modti3(i128 a, i128 b) {
    if (!b) return 0;
    bool sa = a < 0;
    u128 ua = sa ? (u128)(-(a + 1)) + 1 : (u128)a;
    u128 ub = b < 0 ? (u128)(-(b + 1)) + 1 : (u128)b;
    u128 r = udivmodti4(ua, ub).remainder;
    return sa ? -(i128)r : (i128)r;
}
int __clzti2(u128 a) { if (!a) return 128; unsigned long long hi = (unsigned long long)(a >> 64); return hi ? __builtin_clzll(hi) : 64 + __builtin_clzll((unsigned long long)a); }

/* ---- float/double -> __int128 ----
   Truncate toward zero; an out-of-range magnitude saturates to the type's
   extreme value (compiler-rt semantics), negative input to an unsigned type
   gives 0. */
static i128 fixi_from_bits(uint64_t aRep, int sigBits, int expBits) {
    const uint64_t absMask = (1ull << (sigBits + expBits)) - 1;
    const uint64_t aAbs = aRep & absMask;
    const int exponent = (int)(aAbs >> sigBits) - ((1 << (expBits - 1)) - 1);
    const uint64_t significand = (aAbs & ((1ull << sigBits) - 1)) | (1ull << sigBits);
    const int sign = (aRep >> (sigBits + expBits)) & 1 ? -1 : 1;
    if (exponent < 0) return 0;
    if (exponent >= 128)
        return sign > 0 ? (i128)(((u128)1 << 127) - 1) : (i128)((u128)1 << 127);
    if (exponent < sigBits) return sign * (i128)(significand >> (sigBits - exponent));
    return sign * (i128)((u128)significand << (exponent - sigBits));
}
static u128 fixu_from_bits(uint64_t aRep, int sigBits, int expBits) {
    const uint64_t absMask = (1ull << (sigBits + expBits)) - 1;
    const uint64_t aAbs = aRep & absMask;
    const int exponent = (int)(aAbs >> sigBits) - ((1 << (expBits - 1)) - 1);
    const uint64_t significand = (aAbs & ((1ull << sigBits) - 1)) | (1ull << sigBits);
    const int sign = (aRep >> (sigBits + expBits)) & 1 ? -1 : 1;
    if (sign < 0 || exponent < 0) return 0;
    if (exponent >= 128) return ~(u128)0;
    if (exponent < sigBits) return (u128)(significand >> (sigBits - exponent));
    return (u128)significand << (exponent - sigBits);
}
static uint64_t drep(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static uint64_t frep(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
i128 __fixdfti(double d) { return fixi_from_bits(drep(d), 52, 11); }
i128 __fixsfti(float f) { return fixi_from_bits(frep(f), 23, 8); }
u128 __fixunsdfti(double d) { return fixu_from_bits(drep(d), 52, 11); }
u128 __fixunssfti(float f) { return fixu_from_bits(frep(f), 23, 8); }

/* ---- __int128 -> float/double, round to nearest even ---- */
static double floatuntidf(u128 a) {
    if (!a) return 0.0;
    const unsigned N = 128;
    int sd = N - __clzti2(a);
    int e = sd - 1;
    if (sd > 53) {
        switch (sd) {
        case 54: a <<= 1; break;
        case 55: break;
        default:
            a = (a >> (sd - 55)) | ((a & (~(u128)0 >> (N + 55 - sd))) != 0);
        }
        a |= (a & 4) != 0;   /* fold P into R */
        ++a;
        a >>= 2;
        if (a & ((u128)1 << 53)) { a >>= 1; ++e; }
    } else {
        a <<= (53 - sd);
    }
    uint64_t hi = (uint64_t)(a >> 32) & 0x000fffff;
    uint64_t bits = ((uint64_t)(e + 1023) << 52) | (hi << 32) | (uint32_t)a;
    double d; memcpy(&d, &bits, 8); return d;
}
static float floatuntisf(u128 a) {
    if (!a) return 0.0f;
    const unsigned N = 128;
    int sd = N - __clzti2(a);
    int e = sd - 1;
    if (sd > 24) {
        switch (sd) {
        case 25: a <<= 1; break;
        case 26: break;
        default:
            a = (a >> (sd - 26)) | ((a & (~(u128)0 >> (N + 26 - sd))) != 0);
        }
        a |= (a & 4) != 0;
        ++a;
        a >>= 2;
        if (a & ((u128)1 << 24)) { a >>= 1; ++e; }
    } else {
        a <<= (24 - sd);
    }
    uint32_t bits = ((uint32_t)(e + 127) << 23) | ((uint32_t)a & 0x007fffff);
    float f; memcpy(&f, &bits, 4); return f;
}
static double floattidf(i128 a) {
    if (a < 0) return -floatuntidf((u128)(-(a + 1)) + 1);
    return floatuntidf((u128)a);
}
static float floattisf(i128 a) {
    if (a < 0) return -floatuntisf((u128)(-(a + 1)) + 1);
    return floatuntisf((u128)a);
}
double __floattidf(i128 a) { return floattidf(a); }
float __floattisf(i128 a) { return floattisf(a); }
double __floatuntidf(u128 a) { return floatuntidf(a); }
float __floatuntisf(u128 a) { return floatuntisf(a); }
#if defined(__x86_64__)
/* IEEE 80-bit x87 extended precision (LDBL_MANT_DIG == 64, bias 16383).
   Upstream LLVM compiler-rt builtins/floatuntixf.c round-to-nearest-even. */
static long double floatuntixf(u128 a) {
    if (!a) return 0.0L;
    const unsigned N = 128;
    int sd = N - __clzti2(a);
    int e = sd - 1;
    if (sd > 64) {
        switch (sd) {
        case 65: a <<= 1; break;
        case 66: break;
        default:
            a = (a >> (sd - 66)) | ((a & (~(u128)0 >> (N + 66 - sd))) != 0);
        }
        a |= (a & 4) != 0;   /* fold P into R for round-to-nearest-even */
        ++a;
        a >>= 2;
        if (a & ((u128)1 << 64)) { a >>= 1; ++e; }
    } else {
        a <<= (64 - sd);
    }
    struct {
        uint64_t mant;
        uint16_t exp;
        uint16_t pad[3];
    } xf;
    memset(&xf, 0, sizeof(xf));
    xf.mant = (uint64_t)a;
    xf.exp = (uint16_t)(e + 16383);
    long double ld;
    memcpy(&ld, &xf, sizeof(ld));
    return ld;
}
long double __floatuntixf(u128 a) { return floatuntixf(a); }
long double __floattixf(i128 a) {
    if (a < 0) return -floatuntixf((u128)(-(a + 1)) + 1);
    return floatuntixf((u128)a);
}
#endif

/* ---- half conversions (IEEE binary16, round-to-nearest-even) ---- */
static uint32_t f32_bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
static float f32_from_bits(uint32_t b) { float f; memcpy(&f, &b, 4); return f; }
/* Generic IEEE narrowing to binary16 from a wider representation. */
static uint16_t trunc_to_half(uint64_t aRep, int srcSigBits, int srcExpBits) {
    const int srcBits = srcSigBits + srcExpBits + 1;
    const int srcInfExp = (1 << srcExpBits) - 1;
    const int srcExpBias = srcInfExp >> 1;
    const int dstSigBits = 10, dstExpBits = 5, dstInfExp = 31, dstExpBias = 15;
    const uint64_t srcMinNormal = 1ull << srcSigBits;
    const uint64_t srcSignificandMask = srcMinNormal - 1;
    const uint64_t srcInfinity = (uint64_t)srcInfExp << srcSigBits;
    const uint64_t srcSignMask = 1ull << (srcSigBits + srcExpBits);
    const uint64_t srcAbsMask = srcSignMask - 1;
    const uint64_t roundMask = (1ull << (srcSigBits - dstSigBits)) - 1;
    const uint64_t halfway = 1ull << (srcSigBits - dstSigBits - 1);
    const uint64_t srcQNaN = 1ull << (srcSigBits - 1);
    const uint64_t srcNaNCode = srcQNaN - 1;
    const int underflowExponent = srcExpBias + 1 - dstExpBias;
    const int overflowExponent = srcExpBias + dstInfExp - dstExpBias;
    const uint64_t underflow = (uint64_t)underflowExponent << srcSigBits;
    const uint64_t overflow = (uint64_t)overflowExponent << srcSigBits;
    const uint16_t dstQNaN = 1 << (dstSigBits - 1);
    const uint16_t dstNaNCode = dstQNaN - 1;

    const uint64_t aAbs = aRep & srcAbsMask;
    const uint64_t sign = aRep & srcSignMask;
    uint16_t absResult;

    if (aAbs - underflow < aAbs - overflow) {
        absResult = (uint16_t)(aAbs >> (srcSigBits - dstSigBits));
        absResult -= (uint16_t)((srcExpBias - dstExpBias) << dstSigBits);
        const uint64_t roundBits = aAbs & roundMask;
        if (roundBits > halfway) absResult++;
        else if (roundBits == halfway) absResult += absResult & 1;
    } else if (aAbs > srcInfinity) {
        absResult = (uint16_t)(dstInfExp << dstSigBits);
        absResult |= dstQNaN;
        absResult |= (uint16_t)(((aAbs & srcNaNCode) >> (srcSigBits - dstSigBits)) & dstNaNCode);
    } else if (aAbs >= overflow) {
        absResult = (uint16_t)(dstInfExp << dstSigBits);
    } else {
        const int aExp = (int)(aAbs >> srcSigBits);
        const int shift = srcExpBias - dstExpBias - aExp + 1;
        const uint64_t significand = (aRep & srcSignificandMask) | srcMinNormal;
        if (shift > srcSigBits) {
            absResult = 0;
        } else {
            const int sticky = (significand << (srcBits - shift)) != 0;
            uint64_t denormalized = (significand >> shift) | (uint64_t)sticky;
            absResult = (uint16_t)(denormalized >> (srcSigBits - dstSigBits));
            const uint64_t roundBits = denormalized & roundMask;
            if (roundBits > halfway) absResult++;
            else if (roundBits == halfway) absResult += absResult & 1;
        }
    }
    return (uint16_t)(absResult | (uint16_t)(sign >> (srcBits - 16)));
}
static float f16_to_f32(uint16_t h) {
    uint32_t sign = ((uint32_t)h & 0x8000) << 16;
    int exp = (h >> 10) & 0x1f;
    uint32_t mant = h & 0x3ff;
    if (exp == 0) {
        if (!mant) return f32_from_bits(sign);
        exp = 1;
        while (!(mant & 0x400)) { mant <<= 1; exp--; }
        mant &= 0x3ff;
        return f32_from_bits(sign | ((uint32_t)(exp + 112) << 23) | (mant << 13));
    }
    if (exp == 31) return f32_from_bits(sign | 0x7f800000 | (mant << 13));
    return f32_from_bits(sign | ((uint32_t)(exp + 112) << 23) | (mant << 13));
}
uint16_t __gnu_f2h_ieee(float f) { return trunc_to_half(f32_bits(f), 23, 8); }
float __gnu_h2f_ieee(uint16_t h) { return f16_to_f32(h); }
float __extendhfsf2(uint16_t h) { return f16_to_f32(h); }
uint16_t __truncsfhf2(float f) { return trunc_to_half(f32_bits(f), 23, 8); }
uint16_t __truncdfhf2(double d) { uint64_t b; memcpy(&b, &d, 8); return trunc_to_half(b, 52, 11); }

/* ---- complex arithmetic + powi ---- */
/* Complex multiply/divide with the IEEE special-case recovery that the
   naive formulas lose to inf/NaN (C99 Annex G semantics). */
_Complex double __muldc3(double a, double b, double c, double d) {
    double ac = a * c, bd = b * d, ad = a * d, bc = b * c;
    double re = ac - bd, im = ad + bc;
    if (isnan(re) && isnan(im)) {
        int recalc = 0;
        if (isinf(a) || isinf(b)) {
            a = copysign(isinf(a) ? 1 : 0, a);
            b = copysign(isinf(b) ? 1 : 0, b);
            if (isnan(c)) c = copysign(0, c);
            if (isnan(d)) d = copysign(0, d);
            recalc = 1;
        }
        if (isinf(c) || isinf(d)) {
            c = copysign(isinf(c) ? 1 : 0, c);
            d = copysign(isinf(d) ? 1 : 0, d);
            if (isnan(a)) a = copysign(0, a);
            if (isnan(b)) b = copysign(0, b);
            recalc = 1;
        }
        if (!recalc && (isinf(ac) || isinf(bd) || isinf(ad) || isinf(bc))) {
            if (isnan(a)) a = copysign(0, a);
            if (isnan(b)) b = copysign(0, b);
            if (isnan(c)) c = copysign(0, c);
            if (isnan(d)) d = copysign(0, d);
            recalc = 1;
        }
        if (recalc) { re = INFINITY * (a * c - b * d); im = INFINITY * (a * d + b * c); }
    }
    return (_Complex double){re, im};
}
_Complex float __mulsc3(float a, float b, float c, float d) {
    float ac = a * c, bd = b * d, ad = a * d, bc = b * c;
    float re = ac - bd, im = ad + bc;
    if (isnan(re) && isnan(im)) {
        int recalc = 0;
        if (isinf(a) || isinf(b)) {
            a = copysignf(isinf(a) ? 1 : 0, a);
            b = copysignf(isinf(b) ? 1 : 0, b);
            if (isnan(c)) c = copysignf(0, c);
            if (isnan(d)) d = copysignf(0, d);
            recalc = 1;
        }
        if (isinf(c) || isinf(d)) {
            c = copysignf(isinf(c) ? 1 : 0, c);
            d = copysignf(isinf(d) ? 1 : 0, d);
            if (isnan(a)) a = copysignf(0, a);
            if (isnan(b)) b = copysignf(0, b);
            recalc = 1;
        }
        if (!recalc && (isinf(ac) || isinf(bd) || isinf(ad) || isinf(bc))) {
            if (isnan(a)) a = copysignf(0, a);
            if (isnan(b)) b = copysignf(0, b);
            if (isnan(c)) c = copysignf(0, c);
            if (isnan(d)) d = copysignf(0, d);
            recalc = 1;
        }
        if (recalc) { re = INFINITY * (a * c - b * d); im = INFINITY * (a * d + b * c); }
    }
    return (_Complex float){re, im};
}
_Complex double __divdc3(double a, double b, double c, double d) {
    int ilogbw = 0;
    double logbw = logb(fmax(fabs(c), fabs(d)));
    if (isfinite(logbw)) { ilogbw = (int)logbw; c = scalbn(c, -ilogbw); d = scalbn(d, -ilogbw); }
    double den = c * c + d * d;
    double re = scalbn((a * c + b * d) / den, -ilogbw);
    double im = scalbn((b * c - a * d) / den, -ilogbw);
    if (isnan(re) && isnan(im)) {
        if (den == 0.0 && (!isnan(a) || !isnan(b))) {
            re = copysign(INFINITY, c) * a;
            im = copysign(INFINITY, c) * b;
        } else if ((isinf(a) || isinf(b)) && isfinite(c) && isfinite(d)) {
            a = copysign(isinf(a) ? 1 : 0, a);
            b = copysign(isinf(b) ? 1 : 0, b);
            re = INFINITY * (a * c + b * d);
            im = INFINITY * (b * c - a * d);
        } else if (isinf(logbw) && logbw > 0 && isfinite(a) && isfinite(b)) {
            c = copysign(isinf(c) ? 1 : 0, c);
            d = copysign(isinf(d) ? 1 : 0, d);
            re = 0.0 * (a * c + b * d);
            im = 0.0 * (b * c - a * d);
        }
    }
    return (_Complex double){re, im};
}
_Complex float __divsc3(float a, float b, float c, float d) {
    int ilogbw = 0;
    float logbw = logbf(fmaxf(fabsf(c), fabsf(d)));
    if (isfinite(logbw)) { ilogbw = (int)logbw; c = scalbnf(c, -ilogbw); d = scalbnf(d, -ilogbw); }
    float den = c * c + d * d;
    float re = scalbnf((a * c + b * d) / den, -ilogbw);
    float im = scalbnf((b * c - a * d) / den, -ilogbw);
    if (isnan(re) && isnan(im)) {
        if (den == 0.0f && (!isnan(a) || !isnan(b))) {
            re = copysignf(INFINITY, c) * a;
            im = copysignf(INFINITY, c) * b;
        } else if ((isinf(a) || isinf(b)) && isfinite(c) && isfinite(d)) {
            a = copysignf(isinf(a) ? 1 : 0, a);
            b = copysignf(isinf(b) ? 1 : 0, b);
            re = INFINITY * (a * c + b * d);
            im = INFINITY * (b * c - a * d);
        } else if (isinf(logbw) && logbw > 0 && isfinite(a) && isfinite(b)) {
            c = copysignf(isinf(c) ? 1 : 0, c);
            d = copysignf(isinf(d) ? 1 : 0, d);
            re = 0.0f * (a * c + b * d);
            im = 0.0f * (b * c - a * d);
        }
    }
    return (_Complex float){re, im};
}
_Complex long double __divxc3(long double a, long double b, long double c, long double d) {
    long double den = c * c + d * d;
    return (_Complex long double){(a * c + b * d) / den, (b * c - a * d) / den};
}
_Complex long double __mulxc3(long double a, long double b, long double c, long double d) {
    return (_Complex long double){a * c - b * d, a * d + b * c};
}
double __powidf2(double a, int b) { double r = 1.0; if (b < 0) { a = 1.0 / a; b = -b; } while (b) { if (b & 1) r *= a; a *= a; b >>= 1; } return r; }
float __powisf2(float a, int b) { float r = 1.0f; if (b < 0) { a = 1.0f / a; b = -b; } while (b) { if (b & 1) r *= a; a *= a; b >>= 1; } return r; }
long double __powixf2(long double a, int b) { long double r = 1.0L; if (b < 0) { a = 1.0L / a; b = -b; } while (b) { if (b & 1) r *= a; a *= a; b >>= 1; } return r; }

/* ---- 32/64-bit integer helpers (native instructions on arm64) ---- */
int __absvsi2(int a) { if (a == INT32_MIN) abort(); return a < 0 ? -a : a; }
long long __absvdi2(long long a) { if (a == INT64_MIN) abort(); return a < 0 ? -a : a; }
int __addvsi3(int a, int b) { int r; if (__builtin_add_overflow(a, b, &r)) abort(); return r; }
long long __addvdi3(long long a, long long b) { long long r; if (__builtin_add_overflow(a, b, &r)) abort(); return r; }
int __subvsi3(int a, int b) { int r; if (__builtin_sub_overflow(a, b, &r)) abort(); return r; }
long long __subvdi3(long long a, long long b) { long long r; if (__builtin_sub_overflow(a, b, &r)) abort(); return r; }
int __mulvsi3(int a, int b) { int r; if (__builtin_mul_overflow(a, b, &r)) abort(); return r; }
long long __mulvdi3(long long a, long long b) { long long r; if (__builtin_mul_overflow(a, b, &r)) abort(); return r; }
int __negvsi2(int a) { int r; if (__builtin_sub_overflow(0, a, &r)) abort(); return r; }
long long __negvdi2(long long a) { long long r; if (__builtin_sub_overflow(0, (long long)a, &r)) abort(); return r; }
long long __negdi2(long long a) { return -a; }
long long __ashldi3(long long a, int s) { return (long long)((unsigned long long)a << s); }
long long __ashrdi3(long long a, int s) { return a >> s; }
unsigned long long __lshrdi3(unsigned long long a, int s) { return a >> s; }
int __clzsi2(unsigned int a) { return a ? __builtin_clz(a) : 32; }
int __clzdi2(unsigned long long a) { return a ? __builtin_clzll(a) : 64; }
int __ctzsi2(unsigned int a) { return a ? __builtin_ctz(a) : 32; }
int __ctzdi2(unsigned long long a) { return a ? __builtin_ctzll(a) : 64; }
int __ffsdi2(unsigned long long a) { return a ? __builtin_ctzll(a) + 1 : 0; }
int __cmpdi2(long long a, long long b) { return a < b ? -1 : (a > b); }
unsigned int __ucmpdi2(unsigned long long a, unsigned long long b) { return a < b ? 1u : (a > b ? 2u : 0u); }
long long __divdi3(long long a, long long b) { return b ? a / b : 0; }
unsigned long long __udivdi3(unsigned long long a, unsigned long long b) { return b ? a / b : 0; }
long long __moddi3(long long a, long long b) { return b ? a % b : 0; }
unsigned long long __umoddi3(unsigned long long a, unsigned long long b) { return b ? a % b : 0; }
unsigned long long __udivmoddi4(unsigned long long a, unsigned long long b, unsigned long long *rem) {
    unsigned long long q = 0, r = a;
    if (b) { q = a / b; r = a % b; }
    if (rem) *rem = r;
    return q;
}
long long __muldi3(long long a, long long b) { return a * b; }
int __paritysi2(unsigned int a) { return __builtin_parity(a); }
int __paritydi2(unsigned long long a) { return __builtin_parityll(a); }
int __popcountsi2(unsigned int a) { return __builtin_popcount(a); }
int __popcountdi2(unsigned long long a) { return __builtin_popcountll(a); }
long long __fixdfdi(double a) { return (long long)a; }
unsigned long long __fixunsdfdi(double a) { return a <= 0 ? 0 : (unsigned long long)a; }
long long __fixsfdi(float a) { return (long long)a; }
unsigned long long __fixunssfdi(float a) { return a <= 0 ? 0 : (unsigned long long)a; }
unsigned int __fixunsdfsi(double a) { return a <= 0 ? 0 : (unsigned int)a; }
unsigned int __fixunssfsi(float a) { return a <= 0 ? 0 : (unsigned int)a; }
long long __fixxfdi(long double a) { return (long long)a; }
unsigned long long __fixunsxfdi(long double a) { return a <= 0 ? 0 : (unsigned long long)a; }
unsigned int __fixunsxfsi(long double a) { return a <= 0 ? 0 : (unsigned int)a; }
double __floatdidf(long long a) { return (double)a; }
float __floatdisf(long long a) { return (float)a; }
long double __floatdixf(long long a) { return (long double)a; }
double __floatundidf(unsigned long long a) { return (double)a; }
float __floatundisf(unsigned long long a) { return (float)a; }
long double __floatundixf(unsigned long long a) { return (long double)a; }

/* ---- atomics ----
   The libcall ABI is compiler-rt's: the memory model is an extra argument and
   the generic entry points take an int size. Sizes without a native atomic
   operation share one spinlock so the fallback stays atomic. */
#define SZ_IMP(SUFFIX, TYPE) \
  TYPE __atomic_load_##SUFFIX(TYPE *p, int order) { return __atomic_load_n(p, order); } \
  void __atomic_store_##SUFFIX(TYPE *p, TYPE v, int order) { __atomic_store_n(p, v, order); } \
  TYPE __atomic_exchange_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_exchange_n(p, v, order); } \
  TYPE __atomic_fetch_add_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_fetch_add(p, v, order); } \
  TYPE __atomic_fetch_sub_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_fetch_sub(p, v, order); } \
  TYPE __atomic_fetch_and_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_fetch_and(p, v, order); } \
  TYPE __atomic_fetch_or_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_fetch_or(p, v, order); } \
  TYPE __atomic_fetch_xor_##SUFFIX(TYPE *p, TYPE v, int order) { return __atomic_fetch_xor(p, v, order); } \
  bool __atomic_compare_exchange_##SUFFIX(TYPE *p, TYPE *exp, TYPE des, int success, int failure) { \
      return __atomic_compare_exchange_n(p, exp, des, false, success, failure); }
SZ_IMP(1, uint8_t)
SZ_IMP(2, uint16_t)
SZ_IMP(4, uint32_t)
SZ_IMP(8, uint64_t)

static int fallback_lock;
static void lock_fallback(void) {
    while (__atomic_exchange_n(&fallback_lock, 1, __ATOMIC_ACQUIRE))
        while (__atomic_load_n(&fallback_lock, __ATOMIC_RELAXED)) { }
}
static void unlock_fallback(void) { __atomic_store_n(&fallback_lock, 0, __ATOMIC_RELEASE); }

#ifdef C2_RENAME
#define ALIAS(name) __asm__("_rt_" #name)
#else
#define ALIAS(name) __asm__("_" #name)
#endif
bool impl_atomic_is_lock_free(size_t size, const void *ptr) ALIAS(__atomic_is_lock_free);
bool impl_atomic_is_lock_free(size_t size, const void *ptr) { (void)ptr; return size == 1 || size == 2 || size == 4 || size == 8; }
void impl_atomic_load(int size, void *src, void *dst, int order) ALIAS(__atomic_load);
void impl_atomic_load(int size, void *src, void *dst, int order) {
    switch (size) {
        case 1: *(uint8_t *)dst = __atomic_load_n((uint8_t *)src, order); return;
        case 2: *(uint16_t *)dst = __atomic_load_n((uint16_t *)src, order); return;
        case 4: *(uint32_t *)dst = __atomic_load_n((uint32_t *)src, order); return;
        case 8: *(uint64_t *)dst = __atomic_load_n((uint64_t *)src, order); return;
        default: lock_fallback(); memcpy(dst, src, (size_t)size); unlock_fallback(); return;
    }
}
void impl_atomic_store(int size, void *dst, void *src, int order) ALIAS(__atomic_store);
void impl_atomic_store(int size, void *dst, void *src, int order) {
    switch (size) {
        case 1: __atomic_store_n((uint8_t *)dst, *(uint8_t *)src, order); return;
        case 2: __atomic_store_n((uint16_t *)dst, *(uint16_t *)src, order); return;
        case 4: __atomic_store_n((uint32_t *)dst, *(uint32_t *)src, order); return;
        case 8: __atomic_store_n((uint64_t *)dst, *(uint64_t *)src, order); return;
        default: lock_fallback(); memcpy(dst, src, (size_t)size); unlock_fallback(); return;
    }
}
void impl_atomic_exchange(int size, void *ptr, void *val, void *old, int order) ALIAS(__atomic_exchange);
void impl_atomic_exchange(int size, void *ptr, void *val, void *old, int order) {
    switch (size) {
        case 1: *(uint8_t *)old = __atomic_exchange_n((uint8_t *)ptr, *(uint8_t *)val, order); return;
        case 2: *(uint16_t *)old = __atomic_exchange_n((uint16_t *)ptr, *(uint16_t *)val, order); return;
        case 4: *(uint32_t *)old = __atomic_exchange_n((uint32_t *)ptr, *(uint32_t *)val, order); return;
        case 8: *(uint64_t *)old = __atomic_exchange_n((uint64_t *)ptr, *(uint64_t *)val, order); return;
        default: lock_fallback(); memcpy(old, ptr, (size_t)size); memcpy(ptr, val, (size_t)size); unlock_fallback(); return;
    }
}
int impl_atomic_compare_exchange(int size, void *ptr, void *expected, void *desired, int success, int failure) ALIAS(__atomic_compare_exchange);
int impl_atomic_compare_exchange(int size, void *ptr, void *expected, void *desired, int success, int failure) {
    switch (size) {
        case 1: return __atomic_compare_exchange_n((uint8_t *)ptr, (uint8_t *)expected, *(uint8_t *)desired, false, success, failure);
        case 2: return __atomic_compare_exchange_n((uint16_t *)ptr, (uint16_t *)expected, *(uint16_t *)desired, false, success, failure);
        case 4: return __atomic_compare_exchange_n((uint32_t *)ptr, (uint32_t *)expected, *(uint32_t *)desired, false, success, failure);
        case 8: return __atomic_compare_exchange_n((uint64_t *)ptr, (uint64_t *)expected, *(uint64_t *)desired, false, success, failure);
        default: {
            int result;
            lock_fallback();
            if (memcmp(ptr, expected, (size_t)size) == 0) { memcpy(ptr, desired, (size_t)size); result = 1; }
            else { memcpy(expected, ptr, (size_t)size); result = 0; }
            unlock_fallback();
            return result;
        }
    }
}
#ifndef C2_RENAME
#undef atomic_flag_clear
#undef atomic_flag_clear_explicit
#undef atomic_flag_test_and_set
#undef atomic_flag_test_and_set_explicit
#undef atomic_signal_fence
#undef atomic_thread_fence
#endif
void atomic_flag_clear(volatile atomic_flag *f) { __atomic_store_n((unsigned char *)f, 0, __ATOMIC_SEQ_CST); }
void atomic_flag_clear_explicit(volatile atomic_flag *f, memory_order order) { __atomic_store_n((unsigned char *)f, 0, (int)order); }
bool atomic_flag_test_and_set(volatile atomic_flag *f) { return __atomic_exchange_n((unsigned char *)f, 1, __ATOMIC_SEQ_CST) != 0; }
bool atomic_flag_test_and_set_explicit(volatile atomic_flag *f, memory_order order) { return __atomic_exchange_n((unsigned char *)f, 1, (int)order) != 0; }
void atomic_signal_fence(memory_order order) { __atomic_signal_fence((int)order); }
void atomic_thread_fence(memory_order order) { __atomic_thread_fence((int)order); }

/* ---- misc / stubs ---- */
/* Apple's Darwin clear_cache calls sys_icache_invalidate; the generic
   __builtin___clear_cache recurses into this same symbol on arm64. */
extern void sys_icache_invalidate(void *start, size_t len);
void __clear_cache(void *beg, void *end) {
    if (end > beg) sys_icache_invalidate(beg, (size_t)((char *)end - (char *)beg));
}
void __enable_execute_stack(void *addr) {
    long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) pageSize = 4096;
    uintptr_t p = (uintptr_t)addr;
    uintptr_t start = p & ~(uintptr_t)(pageSize - 1);
    uintptr_t end = (p + 48 + (uintptr_t)pageSize) & ~(uintptr_t)(pageSize - 1);
    mprotect((void *)start, (size_t)(end - start), PROT_READ | PROT_WRITE | PROT_EXEC);
}
/* ---- C unwind personality: walk the DWARF LSDA and re-enter a landing pad ---- */
struct _Unwind_Context;
struct _Unwind_Exception;
extern void *_Unwind_GetLanguageSpecificData(struct _Unwind_Context *);
extern uintptr_t _Unwind_GetIP(struct _Unwind_Context *);
extern uintptr_t _Unwind_GetRegionStart(struct _Unwind_Context *);
extern void _Unwind_SetGR(struct _Unwind_Context *, int, uintptr_t);
extern void _Unwind_SetIP(struct _Unwind_Context *, uintptr_t);

enum { C57_URC_INSTALL_CONTEXT = 7, C57_URC_CONTINUE_UNWIND = 8 };
enum { C57_UA_SEARCH_PHASE = 1 };

static size_t eh_uleb128(const uint8_t **data) {
    size_t result = 0, shift = 0;
    const uint8_t *p = *data;
    unsigned char byte;
    do { byte = *p++; result |= (size_t)(byte & 0x7f) << shift; shift += 7; } while (byte & 0x80);
    *data = p;
    return result;
}
static uintptr_t eh_pointer(const uint8_t **data, uint8_t encoding) {
    const uint8_t *p = *data;
    uintptr_t result = 0;
    if (encoding == 0xff) return 0;
    switch (encoding & 0x0f) {
    case 0x00: memcpy(&result, p, sizeof(result)); p += sizeof(result); break;
    case 0x01: result = eh_uleb128(&p); break;
    case 0x02: { uint16_t v; memcpy(&v, p, 2); result = v; p += 2; break; }
    case 0x03: { uint32_t v; memcpy(&v, p, 4); result = v; p += 4; break; }
    case 0x04: { uint64_t v; memcpy(&v, p, 8); result = v; p += 8; break; }
    case 0x0a: { int16_t v; memcpy(&v, p, 2); result = (uintptr_t)(intptr_t)v; p += 2; break; }
    case 0x0b: { int32_t v; memcpy(&v, p, 4); result = (uintptr_t)(intptr_t)v; p += 4; break; }
    case 0x0c: { int64_t v; memcpy(&v, p, 8); result = (uintptr_t)(intptr_t)v; p += 8; break; }
    case 0x09: {
        size_t r = 0, shift = 0;
        unsigned char byte;
        do { byte = *p++; r |= (size_t)(byte & 0x7f) << shift; shift += 7; } while (byte & 0x80);
        if (shift < (size_t)sizeof(r) * 8 && (byte & 0x40)) r |= ~(size_t)0 << shift;
        result = r;
        break;
    }
    default: abort();
    }
    switch (encoding & 0x70) {
    case 0x00: break;
    case 0x10: result += (uintptr_t)*data; break;
    default: abort();
    }
    if (encoding & 0x80) result = *(const uintptr_t *)result;
    *data = p;
    return result;
}
int __gcc_personality_v0(int version, int actions, unsigned long long class_, void *ex, void *ctx) {
    (void)version; (void)class_;
    struct _Unwind_Context *context = ctx;
    if (actions & C57_UA_SEARCH_PHASE) return C57_URC_CONTINUE_UNWIND;
    const uint8_t *lsda = (const uint8_t *)_Unwind_GetLanguageSpecificData(context);
    if (!lsda) return C57_URC_CONTINUE_UNWIND;
    uintptr_t pc = _Unwind_GetIP(context) - 1;
    uintptr_t funcStart = _Unwind_GetRegionStart(context);
    uintptr_t pcOffset = pc - funcStart;
    uint8_t lpStartEncoding = *lsda++;
    if (lpStartEncoding != 0xff) eh_pointer(&lsda, lpStartEncoding);
    uint8_t ttypeEncoding = *lsda++;
    if (ttypeEncoding != 0xff) eh_uleb128(&lsda);
    uint8_t callSiteEncoding = *lsda++;
    size_t callSiteTableLength = eh_uleb128(&lsda);
    const uint8_t *p = lsda;
    const uint8_t *end = lsda + callSiteTableLength;
    while (p < end) {
        uintptr_t start = eh_pointer(&p, callSiteEncoding);
        size_t length = (size_t)eh_pointer(&p, callSiteEncoding);
        size_t landingPad = (size_t)eh_pointer(&p, callSiteEncoding);
        eh_uleb128(&p);
        if (!landingPad) continue;
        if (start <= pcOffset && pcOffset < start + length) {
            _Unwind_SetGR(context, 0, (uintptr_t)ex);
            _Unwind_SetGR(context, 1, 0);
            _Unwind_SetIP(context, funcStart + landingPad);
            return C57_URC_INSTALL_CONTEXT;
        }
    }
    return C57_URC_CONTINUE_UNWIND;
}
/* arm64 needs no stack probe; the x86_64 probe ABI is not implemented
   (reported as a gap in Docs/compat/C57.md). */
void __chkstk_darwin(void) { }

