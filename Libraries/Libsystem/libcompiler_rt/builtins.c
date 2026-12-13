/* libcompiler_rt builtins: implementations of SDK libcompiler_rt.tbd symbols (all targets).
   Sources: compiler-rt builtin specifications (LLVM docs) + C11 stdatomic.
   __int128 div/mod/mul and float<->ti conversions implemented manually (no libcall recursion).
   Stubs returning 0/continue: __gcc_personality_v0, __enable_execute_stack, __chkstk_darwin (see C2.md). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdatomic.h>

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
    if (a == (i128)(~(u128)0 >> 1) - 1 && b == -1) return a;
    bool sa = a < 0, sb = b < 0;
    u128 ua = sa ? (u128)(-(a + 1)) + 1 : (u128)a;
    u128 ub = sb ? (u128)(-(b + 1)) + 1 : (u128)b;
    u128 q = udivmodti4(ua, ub).quotient;
    return (sa ^ sb) ? -(i128)q : (i128)q;
}
i128 __modti3(i128 a, i128 b) {
    if (!b) return 0;
    if (a == (i128)(~(u128)0 >> 1) - 1 && b == -1) return 0;
    bool sa = a < 0, sb = b < 0;
    u128 ua = sa ? (u128)(-(a + 1)) + 1 : (u128)a;
    u128 ub = sb ? (u128)(-(b + 1)) + 1 : (u128)b;
    u128 r = udivmodti4(ua, ub).remainder;
    return sa ? -(i128)r : (i128)r;
}
int __clzti2(u128 a) { if (!a) return 128; unsigned long long hi = (unsigned long long)(a >> 64); return hi ? __builtin_clzll(hi) : 64 + __builtin_clzll((unsigned long long)a); }

/* ---- float/double <-> __int128 (manual bit construction) ---- */
static i128 fixdi_from_double(double d, int is_unsigned, uint64_t bits_src) {
    (void)bits_src;
    uint64_t b; memcpy(&b, &d, 8);
    int sign = (int)(b >> 63);
    int exp = (int)((b >> 52) & 0x7ff);
    uint64_t mant = b & ((1ull << 52) - 1);
    if (exp == 0x7ff) return 0;
    if (exp == 0) return 0;
    int e = exp - 1023;
    uint64_t m = mant | (1ull << 52);
    u128 v;
    if (is_unsigned && sign) return 0;
    if (e - 52 >= 128) v = ~(u128)0;
    else if (e >= 52) v = (u128)m << (e - 52);
    else if (e >= 0) v = (u128)(m >> (52 - e));
    else return 0;
    if (is_unsigned) return (i128)v;
    if (sign) return -(i128)v;
    return (i128)v;
}
static i128 fixdi_from_float(float f, int is_unsigned) {
    uint32_t b; memcpy(&b, &f, 4);
    int sign = (int)(b >> 31);
    int exp = (int)((b >> 23) & 0xff);
    uint32_t mant = b & 0x7fffff;
    if (exp == 0xff || exp == 0) return 0;
    int e = exp - 127;
    uint32_t m = mant | 0x800000;
    u128 v;
    if (is_unsigned && sign) return 0;
    if (e - 23 >= 128) v = ~(u128)0;
    else if (e >= 23) v = (u128)m << (e - 23);
    else if (e >= 0) v = (u128)(m >> (23 - e));
    else return 0;
    if (is_unsigned) return (i128)v;
    return sign ? -(i128)v : (i128)v;
}
i128 __fixdfti(double d) { return fixdi_from_double(d, 0, 0); }
i128 __fixsfti(float f) { return fixdi_from_float(f, 0); }
i128 __fixunsdfti(double d) { uint64_t b; memcpy(&b,&d,8); if (b>>63) { /* negative: compiler-rt saturates to 0-ish via negate; match via sign path on magnitude */ } return fixdi_from_double(d, 1, 0); }
i128 __fixunssfti(float f) { return fixdi_from_float(f, 1); }

static double floatuntidf(u128 a) {
    if (!a) return 0.0;
    int lz = __clzti2(a);
    int e = 127 - lz;
    uint64_t m;
    u128 shifted = a << lz;
    uint64_t hi = (uint64_t)(shifted >> 64);
    unsigned __int128 lowbits = a << lz;
    (void)lowbits;
    uint64_t top53 = hi >> 11;
    uint64_t rem = hi & 0x7ff;
    int round_up = (rem > 0x400) || (rem == 0x400 && (top53 & 1));
    if (round_up) top53++;
    if (top53 >> 53) { top53 >>= 1; e++; }
    m = top53 & ((1ull << 52) - 1);
    uint64_t bits = ((uint64_t)(e + 1023) << 52) | m;
    double d; memcpy(&d, &bits, 8); return d;
}
static double floattidf(i128 a) {
    if (a < 0) return -floatuntidf((u128)(-(a + 1)) + 1);
    return floatuntidf((u128)a);
}
static float floatuntisf(u128 a) {
    if (!a) return 0.0f;
    int lz = __clzti2(a);
    int e = 127 - lz;
    uint64_t hi = (uint64_t)(a << lz >> 64);
    uint32_t top24 = (uint32_t)(hi >> 40);
    uint32_t rem = (uint32_t)(hi & 0xffffffff);
    int round_up = (rem > 0x80000000u) || (rem == 0x80000000u && (hi & 0x20000000ull));
    (void)round_up;
    uint64_t rem40 = hi & ((1ull << 40) - 1);
    round_up = (rem40 > (1ull << 39)) || (rem40 == (1ull << 39) && (top24 & 1));
    if (round_up) top24++;
    if (top24 >> 24) { top24 >>= 1; e++; }
    uint32_t bits = ((uint32_t)(e + 127) << 23) | (top24 & 0x7fffff);
    float f; memcpy(&f, &bits, 4); return f;
}
static float floattisf(i128 a) {
    if (a < 0) return -floatuntisf((u128)(-(a + 1)) + 1);
    return floatuntisf((u128)a);
}
double __floattidf(i128 a) { return floattidf(a); }
float __floattisf(i128 a) { return floattisf(a); }
double __floatuntidf(u128 a) { return floatuntidf(a); }
float __floatuntisf(u128 a) { return floatuntisf(a); }

/* ---- half conversions (IEEE binary16, round-to-nearest-even) ---- */
static uint32_t f32_bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
static float f32_from_bits(uint32_t b) { float f; memcpy(&f, &b, 4); return f; }
static uint16_t f32_to_f16(float f) {
    uint32_t x = f32_bits(f);
    uint32_t sign = (x >> 16) & 0x8000;
    int exp = (int)((x >> 23) & 0xff) - 112;
    uint32_t mant = x & 0x7fffff;
    if (exp >= 31) return (uint16_t)(sign | 0x7c00 | (mant ? 0x200 : 0));
    if (exp <= 0) {
        if (exp < -10) return (uint16_t)sign;
        mant |= 0x800000;
        uint32_t m = mant >> (14 - exp);
        uint32_t rem = mant & ((1u << (14 - exp)) - 1);
        uint32_t halfway = 1u << (13 - exp);
        if (rem > halfway || (rem == halfway && (m & 1))) m++;
        return (uint16_t)(sign | m);
    }
    uint32_t m = mant >> 13;
    uint32_t rem = mant & 0x1fff;
    if (rem > 0x1000 || (rem == 0x1000 && (m & 1))) m++;
    if (m >> 10) { m = 0; exp++; if (exp >= 31) return (uint16_t)(sign | 0x7c00); }
    return (uint16_t)(sign | ((uint32_t)exp << 10) | m);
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
uint16_t __gnu_f2h_ieee(float f) { return f32_to_f16(f); }
float __gnu_h2f_ieee(uint16_t h) { return f16_to_f32(h); }
float __extendhfsf2(uint16_t h) { return f16_to_f32(h); }
uint16_t __truncsfhf2(float f) { return f32_to_f16(f); }
uint16_t __truncdfhf2(double d) { return f32_to_f16((float)d); }

/* ---- complex arithmetic + powi ---- */
_Complex double __muldc3(double a, double b, double c, double d) { return (_Complex double){a * c - b * d, a * d + b * c}; }
_Complex float __mulsc3(float a, float b, float c, float d) { return (_Complex float){a * c - b * d, a * d + b * c}; }
_Complex double __divdc3(double a, double b, double c, double d) {
    double den = c * c + d * d;
    return (_Complex double){(a * c + b * d) / den, (b * c - a * d) / den};
}
_Complex float __divsc3(float a, float b, float c, float d) {
    float den = c * c + d * d;
    return (_Complex float){(a * c + b * d) / den, (b * c - a * d) / den};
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

/* ---- atomics: sized libcalls via generic __atomic builtins on sized types ---- */
#define SZ_IMP(SUFFIX, TYPE) \
  TYPE __atomic_load_##SUFFIX(void *p) { return __atomic_load_n((TYPE *)p, __ATOMIC_SEQ_CST); } \
  void __atomic_store_##SUFFIX(void *p, TYPE v) { __atomic_store_n((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_exchange_##SUFFIX(void *p, TYPE v) { return __atomic_exchange_n((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_fetch_add_##SUFFIX(void *p, TYPE v) { return __atomic_fetch_add((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_fetch_sub_##SUFFIX(void *p, TYPE v) { return __atomic_fetch_sub((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_fetch_and_##SUFFIX(void *p, TYPE v) { return __atomic_fetch_and((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_fetch_or_##SUFFIX(void *p, TYPE v) { return __atomic_fetch_or((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  TYPE __atomic_fetch_xor_##SUFFIX(void *p, TYPE v) { return __atomic_fetch_xor((TYPE *)p, v, __ATOMIC_SEQ_CST); } \
  bool __atomic_compare_exchange_##SUFFIX(void *p, TYPE *exp, TYPE des) { return __atomic_compare_exchange_n((TYPE *)p, exp, des, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); }
SZ_IMP(1, uint8_t)
SZ_IMP(2, uint16_t)
SZ_IMP(4, uint32_t)
SZ_IMP(8, uint64_t)

#ifdef C2_RENAME
#define ALIAS(name) __asm__("_rt_" #name)
#else
#define ALIAS(name) __asm__("_" #name)
#endif
bool impl_atomic_is_lock_free(size_t size, const void *ptr) ALIAS(__atomic_is_lock_free);
bool impl_atomic_is_lock_free(size_t size, const void *ptr) { (void)ptr; return size == 1 || size == 2 || size == 4 || size == 8; }
void impl_atomic_load(size_t size, const void *src, void *dst, int order) ALIAS(__atomic_load);
void impl_atomic_load(size_t size, const void *src, void *dst, int order) {
    (void)order;
    if (size == 1) *(uint8_t *)dst = __atomic_load_n((const uint8_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 2) *(uint16_t *)dst = __atomic_load_n((const uint16_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 4) *(uint32_t *)dst = __atomic_load_n((const uint32_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 8) *(uint64_t *)dst = __atomic_load_n((const uint64_t *)src, __ATOMIC_SEQ_CST);
    else memcpy(dst, src, size);
}
void impl_atomic_store(size_t size, void *dst, const void *src, int order) ALIAS(__atomic_store);
void impl_atomic_store(size_t size, void *dst, const void *src, int order) {
    (void)order;
    if (size == 1) __atomic_store_n((uint8_t *)dst, *(const uint8_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 2) __atomic_store_n((uint16_t *)dst, *(const uint16_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 4) __atomic_store_n((uint32_t *)dst, *(const uint32_t *)src, __ATOMIC_SEQ_CST);
    else if (size == 8) __atomic_store_n((uint64_t *)dst, *(const uint64_t *)src, __ATOMIC_SEQ_CST);
    else memcpy(dst, src, size);
}
void impl_atomic_exchange(size_t size, void *ptr, void *val, void *ret, int order) ALIAS(__atomic_exchange);
void impl_atomic_exchange(size_t size, void *ptr, void *val, void *ret, int order) {
    (void)order;
    switch (size) {
        case 1: *(uint8_t *)ret = __atomic_exchange_n((uint8_t *)ptr, *(uint8_t *)val, __ATOMIC_SEQ_CST); break;
        case 2: *(uint16_t *)ret = __atomic_exchange_n((uint16_t *)ptr, *(uint16_t *)val, __ATOMIC_SEQ_CST); break;
        case 4: *(uint32_t *)ret = __atomic_exchange_n((uint32_t *)ptr, *(uint32_t *)val, __ATOMIC_SEQ_CST); break;
        case 8: *(uint64_t *)ret = __atomic_exchange_n((uint64_t *)ptr, *(uint64_t *)val, __ATOMIC_SEQ_CST); break;
        default: memcpy(ret, ptr, size); memcpy(ptr, val, size); break;
    }
}
bool impl_atomic_compare_exchange(size_t size, void *ptr, void *expected, void *desired, bool weak, int success_order, int failure_order) ALIAS(__atomic_compare_exchange);
bool impl_atomic_compare_exchange(size_t size, void *ptr, void *expected, void *desired, bool weak, int success_order, int failure_order) {
    (void)weak; (void)success_order; (void)failure_order;
    switch (size) {
        case 1: return __atomic_compare_exchange_n((uint8_t *)ptr, (uint8_t *)expected, *(uint8_t *)desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        case 2: return __atomic_compare_exchange_n((uint16_t *)ptr, (uint16_t *)expected, *(uint16_t *)desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        case 4: return __atomic_compare_exchange_n((uint32_t *)ptr, (uint32_t *)expected, *(uint32_t *)desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        case 8: return __atomic_compare_exchange_n((uint64_t *)ptr, (uint64_t *)expected, *(uint64_t *)desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        default: {
            unsigned char cur[32]; memcpy(cur, ptr, size < 32 ? size : 32);
            if (memcmp(cur, expected, size < 32 ? size : 32) == 0) { memcpy(ptr, desired, size < 32 ? size : 32); return true; }
            memcpy(expected, cur, size < 32 ? size : 32); return false;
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
void __enable_execute_stack(void *addr) { (void)addr; }
int __gcc_personality_v0(int version, int actions, unsigned long long class_, void *ex, void *ctx) {
    (void)version; (void)actions; (void)class_; (void)ex; (void)ctx;
    return 8;
}
void __chkstk_darwin(void) { }

