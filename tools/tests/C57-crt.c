/* SPDX-License-Identifier: MPL-2.0
   C57 libcompiler_rt differential probe.
   Resolves every documented libcompiler_rt entry point at run time and prints
   observable results in a deterministic order:
     C57-crt                 -> symbols from the process (libSystem/libcompiler_rt)
     C57-crt /path/to.dylib   -> symbols from that dylib (local host differential)
     C57-crt -dump ...       -> additionally dump every half-conversion value
   Exit status is always 0 unless a symbol is missing. */
#include <dlfcn.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

typedef __int128 i128;
typedef unsigned __int128 u128;

static void *H;
static int DUMP;

static void *sym(const char *n) {
    void *p = dlsym(H, n);
    if (!p) printf("MISSING %s\n", n);
    return p;
}
static uint64_t dbits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static uint32_t fbits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
static double dfrom(uint64_t b) { double d; memcpy(&d, &b, 8); return d; }
static float ffrom(uint32_t b) { float f; memcpy(&f, &b, 4); return f; }
static void line128(const char *n, i128 v) {
    printf("%s=%016llx%016llx\n", n,
           (unsigned long long)((u128)v >> 64), (unsigned long long)(u128)v);
}
static void lined(const char *n, double d) { printf("%s=%016llx\n", n, (unsigned long long)dbits(d)); }
static void linef(const char *n, float f) { printf("%s=%08x\n", n, (unsigned)fbits(f)); }

typedef int (*clzti2_t)(u128);
typedef i128 (*divti3_t)(i128, i128);
typedef i128 (*modti3_t)(i128, i128);
typedef u128 (*udivti3_t)(u128, u128);
typedef u128 (*umodti3_t)(u128, u128);
typedef u128 (*udivmodti4_t)(u128, u128, u128 *);
typedef i128 (*fixdfti_t)(double);
typedef i128 (*fixsfti_t)(float);
typedef u128 (*fixunsdfti_t)(double);
typedef u128 (*fixunssfti_t)(float);
typedef double (*floattidf_t)(i128);
typedef float (*floattisf_t)(i128);
typedef double (*floatuntidf_t)(u128);
typedef float (*floatuntisf_t)(u128);
typedef float (*h2f_t)(uint16_t);
typedef uint16_t (*f2h_t)(float);
typedef uint16_t (*d2h_t)(double);
typedef double _Complex (*muldc3_t)(double, double, double, double);
typedef float _Complex (*mulsc3_t)(float, float, float, float);
typedef double (*powidf2_t)(double, int);
typedef float (*powisf2_t)(float, int);
typedef void (*cache_t)(void *, void *);
typedef void (*execstack_t)(void *);
typedef int (*pers_t)(int, int, uint64_t, void *, void *);

static const double DVAL[] = {
    0.0, -0.0, 1.0, -1.0, 1.5, -1.5, 2.5, 0.5, -0.5, 1e18, -1e18, 1e19,
    9.2233720368547758e18, -9.2233720368547758e18,
    1.7014118346046923e38, -1.7014118346046923e38,
    3.4028236692093846e38, 1.8446744073709552e19, -1.8446744073709552e19,
    1e300, -1e300, 1e-300, 4.9e-324, INFINITY, -INFINITY, NAN,
};
static const float FVAL[] = {
    0.0f, -0.0f, 1.0f, -1.0f, 1.5f, -1.5f, 2.5f, 0.5f, -0.5f, 1e18f, -1e18f,
    3.4028235e38f, 1e30f, -1e30f, 1e-30f, 1e-45f, INFINITY, -INFINITY, NAN,
};
static const u128 IVAL[] = {
    0, 1, 2, 3, 5, 7, 42, 100, 255, 256, 65535, 65536,
    ((u128)1 << 63) - 1, (u128)1 << 63, ((u128)1 << 63) + 1,
    ((u128)1 << 64) - 1, (u128)1 << 64, ((u128)1 << 64) + 1,
    ((u128)1 << 100) + 12345, ((u128)1 << 126), ((u128)1 << 127) - 1,
    (u128)1 << 127, ~(u128)0, ~(u128)0 - 1,
    0x0123456789abcdefULL, (u128)0xfedcba9876543210ULL << 64 | 0x0123456789abcdefULL,
    (u128)0x8000000000000001ULL << 64,
};
#define NIVAL ((int)(sizeof(IVAL) / sizeof(IVAL[0])))

static void t_clz(void) {
    clzti2_t f = (clzti2_t)sym("__clzti2");
    if (!f) return;
    for (int i = 0; i < NIVAL; i++) printf("clzti2.%d=%d\n", i, f(IVAL[i]));
}
static void t_divmod(void) {
    divti3_t d = (divti3_t)sym("__divti3");
    modti3_t m = (modti3_t)sym("__modti3");
    udivti3_t ud = (udivti3_t)sym("__udivti3");
    umodti3_t um = (umodti3_t)sym("__umodti3");
    udivmodti4_t udm = (udivmodti4_t)sym("__udivmodti4");
    if (!d || !m || !ud || !um || !udm) return;
    const u128 pairs[][2] = {
        {0, 1}, {1, 1}, {7, 2}, {7, 3}, {(u128)1 << 127, 3},
        {(u128)1 << 127, (u128)1 << 64}, {~(u128)0, 2}, {~(u128)0, ~(u128)0},
        {~(u128)0, ((u128)1 << 127) + 1}, {12345678901234567890ULL, 97},
        {((u128)1 << 100) + 5, ((u128)1 << 50) + 3},
    };
    for (int i = 0; i < (int)(sizeof(pairs) / sizeof(pairs[0])); i++) {
        u128 a = pairs[i][0], b = pairs[i][1];
        u128 r = 0;
        u128 q = udm(a, b, &r);
        printf("udivmodti4.%d=", i); line128("q", (i128)q); line128("r", (i128)r);
        line128("udivti3", (i128)ud(a, b));
        line128("umodti3", (i128)um(a, b));
        line128("divti3", d((i128)a, (i128)b));
        line128("modti3", m((i128)a, (i128)b));
        line128("divti3n", d(-(i128)a, (i128)b));
        line128("modti3n", m(-(i128)a, (i128)b));
        line128("divti3d", d((i128)a, -(i128)b));
        line128("modti3d", m((i128)a, -(i128)b));
        line128("divti3nn", d(-(i128)a, -(i128)b));
        line128("modti3nn", m(-(i128)a, -(i128)b));
    }
    /* signed minimum edge cases */
    i128 mn = (i128)((u128)1 << 127);
    line128("divti3.min.m1", d(mn, -1));
    line128("modti3.min.m1", m(mn, -1));
    line128("divti3.max.m1", d(-mn - 1, -1));
    line128("divti3.min.1", d(mn, 1));
    line128("divti3.min.2", d(mn, 2));
    line128("modti3.min.2", m(mn, 2));
    line128("divti3.min.min", d(mn, mn));
    line128("modti3.min.min", m(mn, mn));
}
static void t_fix(void) {
    fixdfti_t fd = (fixdfti_t)sym("__fixdfti");
    fixunsdfti_t fu = (fixunsdfti_t)sym("__fixunsdfti");
    fixsfti_t fs = (fixsfti_t)sym("__fixsfti");
    fixunssfti_t fsu = (fixunssfti_t)sym("__fixunssfti");
    if (!fd || !fu || !fs || !fsu) return;
    for (int i = 0; i < (int)(sizeof(DVAL) / sizeof(DVAL[0])); i++) {
        char n[64];
        snprintf(n, sizeof n, "fixdfti.%d", i); line128(n, fd(DVAL[i]));
        snprintf(n, sizeof n, "fixunsdfti.%d", i); line128(n, (i128)fu(DVAL[i]));
    }
    for (int i = 0; i < (int)(sizeof(FVAL) / sizeof(FVAL[0])); i++) {
        char n[64];
        snprintf(n, sizeof n, "fixsfti.%d", i); line128(n, fs(FVAL[i]));
        snprintf(n, sizeof n, "fixunssfti.%d", i); line128(n, (i128)fsu(FVAL[i]));
    }
}
static void t_float(void) {
    floattidf_t fd = (floattidf_t)sym("__floattidf");
    floattisf_t fs = (floattisf_t)sym("__floattisf");
    floatuntidf_t ud = (floatuntidf_t)sym("__floatuntidf");
    floatuntisf_t us = (floatuntisf_t)sym("__floatuntisf");
    if (!fd || !fs || !ud || !us) return;
    /* extra rounding-sensitive values */
    u128 extra[] = {
        ((u128)1 << 53) + 1, ((u128)1 << 53) + 3,
        ((u128)1 << 24) + 1, ((u128)1 << 24) + 3,
        ((u128)1 << 64) + ((u128)1 << 11), ((u128)1 << 64) + ((u128)1 << 12),
        (~(u128)0) - 1024, (~(u128)0) - 2048, ((u128)1 << 127) | 1,
        ((u128)1 << 126) | ((u128)1 << 40) | 7,
        /* crafted exact-halfway cases whose sticky bits sit in the low word */
        ((u128)1 << 100) | ((u128)1 << 47) | 1,
        ((u128)1 << 100) | ((u128)1 << 47),
        ((u128)1 << 100) | ((u128)1 << 47) | ((u128)1 << 48),
        ((u128)1 << 100) | ((u128)1 << 47) | 3,
        ((u128)1 << 80) | ((u128)1 << 27) | 1,
        ((u128)1 << 70) | ((u128)1 << 17) | ((u128)1 << 30),
        ((u128)1 << 30) | ((u128)1 << 6) | 1,
        ((u128)1 << 30) | ((u128)1 << 6),
        ((u128)1 << 30) | ((u128)1 << 6) | 2,
    };
    for (int i = 0; i < NIVAL; i++) {
        char n[64];
        snprintf(n, sizeof n, "floattidf.%d", i); lined(n, fd((i128)IVAL[i]));
        snprintf(n, sizeof n, "floattisf.%d", i); linef(n, fs((i128)IVAL[i]));
        snprintf(n, sizeof n, "floatuntidf.%d", i); lined(n, ud(IVAL[i]));
        snprintf(n, sizeof n, "floatuntisf.%d", i); linef(n, us(IVAL[i]));
    }
    for (int i = 0; i < (int)(sizeof(extra) / sizeof(extra[0])); i++) {
        char n[64];
        snprintf(n, sizeof n, "e.floattidf.%d", i); lined(n, fd((i128)extra[i]));
        snprintf(n, sizeof n, "e.floattisf.%d", i); linef(n, fs((i128)extra[i]));
        snprintf(n, sizeof n, "e.floatuntidf.%d", i); lined(n, ud(extra[i]));
        snprintf(n, sizeof n, "e.floatuntisf.%d", i); linef(n, us(extra[i]));
    }
    lined("floattidf.min", fd((i128)((u128)1 << 127)));
    linef("floattisf.min", fs((i128)((u128)1 << 127)));
}
static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ULL; }
    return h;
}
static void t_half(void) {
    h2f_t h2f = (h2f_t)sym("__extendhfsf2");
    h2f_t gh2f = (h2f_t)sym("__gnu_h2f_ieee");
    f2h_t f2h = (f2h_t)sym("__truncsfhf2");
    f2h_t gf2h = (f2h_t)sym("__gnu_f2h_ieee");
    d2h_t d2h = (d2h_t)sym("__truncdfhf2");
    if (!h2f || !gh2f || !f2h || !gf2h || !d2h) return;
    uint64_t h = 0xcbf29ce484222325ULL, h2 = 0xcbf29ce484222325ULL;
    int diff = 0;
    for (int i = 0; i < 65536; i++) {
        uint32_t b = fbits(h2f((uint16_t)i));
        h = fnv(h, &b, 4);
        uint32_t b2 = fbits(gh2f((uint16_t)i));
        h2 = fnv(h2, &b2, 4);
        if (b != b2) diff++;
        if (DUMP) printf("h2f.%04x=%08x\n", i, (unsigned)b);
    }
    printf("h2f.hash=%016llx\n", (unsigned long long)h);
    printf("gh2f.hash=%016llx\n", (unsigned long long)h2);
    printf("h2f.gh2f.diff=%d\n", diff);
    /* round trip of every half through f2h */
    uint64_t r = 0xcbf29ce484222325ULL;
    int rt = 0;
    for (int i = 0; i < 65536; i++) {
        uint16_t b = f2h(h2f((uint16_t)i));
        r = fnv(r, &b, 2);
        if (b != i) rt++;
    }
    printf("f2h.roundtrip.hash=%016llx\n", (unsigned long long)r);
    printf("f2h.roundtrip.diff=%d\n", rt);
    uint64_t x = 0x9e3779b97f4a7c15ULL;
    uint64_t hf = 0xcbf29ce484222325ULL, hd = 0xcbf29ce484222325ULL,
             hg = 0xcbf29ce484222325ULL;
    for (int i = 0; i < 200000; i++) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        uint32_t fb = (uint32_t)x;
        uint16_t v = f2h(ffrom(fb));
        hf = fnv(hf, &v, 2);
        uint16_t vg = gf2h(ffrom(fb));
        hg = fnv(hg, &vg, 2);
        uint64_t db = x * 0x2545f4914f6cdd1dULL;
        uint16_t vd = d2h(dfrom(db));
        hd = fnv(hd, &vd, 2);
        if (DUMP) printf("rand.%d=%08x:%04x:%04x:%04x\n", i, fb, v, vg, vd);
    }
    printf("f2h.rand.hash=%016llx\n", (unsigned long long)hf);
    printf("gf2h.rand.hash=%016llx\n", (unsigned long long)hg);
    printf("d2h.rand.hash=%016llx\n", (unsigned long long)hd);
    const float fv[] = {0.0f, -0.0f, 1.0f, -1.0f, 65504.0f, 65520.0f, 65519.0f,
                        65536.0f, 1e-8f, 5.96e-8f, 6e-8f, INFINITY, -INFINITY, NAN};
    for (int i = 0; i < (int)(sizeof(fv) / sizeof(fv[0])); i++)
        printf("f2h.c%d=%04x\n", i, (unsigned)f2h(fv[i]));
    const double dv[] = {0.0, -0.0, 1.0, -1.0, 65504.0, 65520.0, 65536.0, 1e-8,
                         1e300, -1e300, INFINITY, -INFINITY, NAN};
    for (int i = 0; i < (int)(sizeof(dv) / sizeof(dv[0])); i++)
        printf("d2h.c%d=%04x\n", i, (unsigned)d2h(dv[i]));
}
static void t_complex(void) {
    muldc3_t md = (muldc3_t)sym("__muldc3");
    mulsc3_t ms = (mulsc3_t)sym("__mulsc3");
    if (!md || !ms) return;
    const double v[] = {0.0, -0.0, 1.0, -1.0, 2.0, INFINITY, -INFINITY, NAN,
                        1e308, -1e308, 1e-308};
    const int n = (int)(sizeof(v) / sizeof(v[0]));
    uint64_t h = 0xcbf29ce484222325ULL;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
            for (int k = 0; k < n; k++)
                for (int l = 0; l < n; l++) {
                    double _Complex z = md(v[i], v[j], v[k], v[l]);
                    double re = __real__ z, im = __imag__ z;
                    uint64_t rb = dbits(re), ib = dbits(im);
                    h = fnv(h, &rb, 8); h = fnv(h, &ib, 8);
                }
    printf("muldc3.grid=%016llx\n", (unsigned long long)h);
    uint64_t hs = 0xcbf29ce484222325ULL;
    const float fv[] = {0.0f, -0.0f, 1.0f, -1.0f, 2.0f, INFINITY, -INFINITY, NAN, 1e38f, -1e38f};
    const int m = (int)(sizeof(fv) / sizeof(fv[0]));
    for (int i = 0; i < m; i++)
        for (int j = 0; j < m; j++)
            for (int k = 0; k < m; k++)
                for (int l = 0; l < m; l++) {
                    float _Complex z = ms(fv[i], fv[j], fv[k], fv[l]);
                    float re = __real__ z, im = __imag__ z;
                    uint32_t rb = fbits(re), ib = fbits(im);
                    hs = fnv(hs, &rb, 4); hs = fnv(hs, &ib, 4);
                }
    printf("mulsc3.grid=%016llx\n", (unsigned long long)hs);
    const double ex[][4] = {
        {INFINITY, 0, 0, 1}, {0, INFINITY, 1, 0}, {INFINITY, 1, INFINITY, 1},
        {NAN, 0, INFINITY, 0}, {INFINITY, NAN, 0, NAN}, {-INFINITY, 0, 0, -1},
    };
    for (int i = 0; i < 6; i++) {
        double _Complex z = md(ex[i][0], ex[i][1], ex[i][2], ex[i][3]);
        char nm[32];
        snprintf(nm, sizeof nm, "muldc3.e%d.re", i); lined(nm, __real__ z);
        snprintf(nm, sizeof nm, "muldc3.e%d.im", i); lined(nm, __imag__ z);
    }
}
static void t_pow(void) {
    powidf2_t pd = (powidf2_t)sym("__powidf2");
    powisf2_t ps = (powisf2_t)sym("__powisf2");
    if (!pd || !ps) return;
    const double b[] = {0.0, -0.0, 1.0, -1.0, 2.0, -2.0, 0.5, INFINITY, -INFINITY, NAN};
    const int e[] = {-10, -3, -2, -1, 0, 1, 2, 3, 10};
    for (int i = 0; i < (int)(sizeof(b) / sizeof(b[0])); i++)
        for (int j = 0; j < (int)(sizeof(e) / sizeof(e[0])); j++) {
            char n[64];
            snprintf(n, sizeof n, "powidf2.%d.%d", i, j); lined(n, pd(b[i], e[j]));
            snprintf(n, sizeof n, "powisf2.%d.%d", i, j); linef(n, ps((float)b[i], e[j]));
        }
}
typedef uint8_t (*load1_t)(uint8_t *, int);
typedef uint16_t (*load2_t)(uint16_t *, int);
typedef uint32_t (*load4_t)(uint32_t *, int);
typedef uint64_t (*load8_t)(uint64_t *, int);
typedef void (*store1_t)(uint8_t *, uint8_t, int);
typedef void (*store2_t)(uint16_t *, uint16_t, int);
typedef void (*store4_t)(uint32_t *, uint32_t, int);
typedef void (*store8_t)(uint64_t *, uint64_t, int);
typedef uint8_t (*xchg1_t)(uint8_t *, uint8_t, int);
typedef uint32_t (*xchg4_t)(uint32_t *, uint32_t, int);
typedef uint64_t (*xchg8_t)(uint64_t *, uint64_t, int);
typedef uint8_t (*fa1_t)(uint8_t *, uint8_t, int);
typedef uint16_t (*fa2_t)(uint16_t *, uint16_t, int);
typedef uint32_t (*fa4_t)(uint32_t *, uint32_t, int);
typedef uint64_t (*fa8_t)(uint64_t *, uint64_t, int);
typedef bool (*cas1_t)(uint8_t *, uint8_t *, uint8_t, int, int);
typedef bool (*cas4_t)(uint32_t *, uint32_t *, uint32_t, int, int);
typedef bool (*cas8_t)(uint64_t *, uint64_t *, uint64_t, int, int);
typedef void (*aload_t)(int, void *, void *, int);
typedef void (*astore_t)(int, void *, void *, int);
typedef void (*axchg_t)(int, void *, void *, void *, int);
typedef int (*acas_t)(int, void *, void *, void *, int, int);
typedef bool (*aislf_t)(size_t, void *);
typedef bool (*flag_tas_t)(volatile void *);
typedef bool (*flag_tas_e_t)(volatile void *, int);
typedef void (*flag_clear_t)(volatile void *);
typedef void (*flag_clear_e_t)(volatile void *, int);
typedef void (*fence_t)(int);

static void t_atomic_sized(void) {
    load1_t l1 = (load1_t)sym("__atomic_load_1");
    load2_t l2 = (load2_t)sym("__atomic_load_2");
    load4_t l4 = (load4_t)sym("__atomic_load_4");
    load8_t l8 = (load8_t)sym("__atomic_load_8");
    store1_t s1 = (store1_t)sym("__atomic_store_1");
    store2_t s2 = (store2_t)sym("__atomic_store_2");
    store4_t s4 = (store4_t)sym("__atomic_store_4");
    store8_t s8 = (store8_t)sym("__atomic_store_8");
    xchg1_t x1 = (xchg1_t)sym("__atomic_exchange_1");
    xchg4_t x4 = (xchg4_t)sym("__atomic_exchange_4");
    xchg8_t x8 = (xchg8_t)sym("__atomic_exchange_8");
    fa1_t a1 = (fa1_t)sym("__atomic_fetch_add_1");
    fa2_t a2 = (fa2_t)sym("__atomic_fetch_add_2");
    fa4_t a4 = (fa4_t)sym("__atomic_fetch_add_4");
    fa8_t a8 = (fa8_t)sym("__atomic_fetch_add_8");
    if (!l1 || !l2 || !l4 || !l8 || !s1 || !s2 || !s4 || !s8 || !x1 || !x4 ||
        !x8 || !a1 || !a2 || !a4 || !a8) return;
    uint8_t v1 = 11; uint16_t v2 = 2222; uint32_t v4 = 0xabcdef01; uint64_t v8 = 0x0123456789abcdefULL;
    s1(&v1, 0x5a, 5); s2(&v2, 0x1234, 5); s4(&v4, 0xdeadbeef, 5); s8(&v8, 0xfedcba9876543210ULL, 5);
    printf("atomic.store=%02x:%04x:%08x:%016llx\n", l1(&v1, 5), l2(&v2, 5), l4(&v4, 5), (unsigned long long)l8(&v8, 5));
    printf("atomic.xchg=%02x:%08x:%016llx\n", x1(&v1, 1, 5), x4(&v4, 2, 5), (unsigned long long)x8(&v8, 3, 5));
    printf("atomic.after=%02x:%04x:%08x:%016llx\n", l1(&v1, 5), l2(&v2, 5), l4(&v4, 5), (unsigned long long)l8(&v8, 5));
    printf("atomic.add=%02x:%04x:%08x:%016llx\n", a1(&v1, 0x10, 5), a2(&v2, 0x100, 5), a4(&v4, 0x1000, 5), (unsigned long long)a8(&v8, 0x10000, 5));
    printf("atomic.add2=%02x:%04x:%08x:%016llx\n", a1(&v1, 0xff, 5), a2(&v2, 0xffff, 5), a4(&v4, 0xffffffff, 5), (unsigned long long)a8(&v8, ~0ULL, 5));
#define FETCH(TYPE, FT, SYM, NAME) do { FT fn = (FT)sym(SYM); TYPE v = (TYPE)0x12; TYPE o = fn(&v, (TYPE)0x34, 5); printf("atomic." NAME "=%llx:%llx\n", (unsigned long long)o, (unsigned long long)v); } while (0)
    FETCH(uint8_t, fa1_t, "__atomic_fetch_sub_1", "sub1");
    FETCH(uint32_t, fa4_t, "__atomic_fetch_sub_4", "sub4");
    FETCH(uint64_t, fa8_t, "__atomic_fetch_sub_8", "sub8");
    FETCH(uint8_t, fa1_t, "__atomic_fetch_and_1", "and1");
    FETCH(uint16_t, fa2_t, "__atomic_fetch_and_2", "and2");
    FETCH(uint32_t, fa4_t, "__atomic_fetch_and_4", "and4");
    FETCH(uint64_t, fa8_t, "__atomic_fetch_and_8", "and8");
    FETCH(uint8_t, fa1_t, "__atomic_fetch_or_1", "or1");
    FETCH(uint16_t, fa2_t, "__atomic_fetch_or_2", "or2");
    FETCH(uint32_t, fa4_t, "__atomic_fetch_or_4", "or4");
    FETCH(uint64_t, fa8_t, "__atomic_fetch_or_8", "or8");
    FETCH(uint8_t, fa1_t, "__atomic_fetch_xor_1", "xor1");
    FETCH(uint16_t, fa2_t, "__atomic_fetch_xor_2", "xor2");
    FETCH(uint32_t, fa4_t, "__atomic_fetch_xor_4", "xor4");
    FETCH(uint64_t, fa8_t, "__atomic_fetch_xor_8", "xor8");
#undef FETCH
    cas1_t c1 = (cas1_t)sym("__atomic_compare_exchange_1");
    cas4_t c4 = (cas4_t)sym("__atomic_compare_exchange_4");
    cas8_t c8 = (cas8_t)sym("__atomic_compare_exchange_8");
    if (!c1 || !c4 || !c8) return;
    uint8_t e1 = 0x42, d1 = 0x99, w1 = 0x42;
    bool ok1 = c1(&w1, &e1, d1, 5, 5);
    printf("cas1.ok=%d:%02x:%02x\n", ok1, e1, w1);
    uint32_t e4 = 3, d4 = 4, w4 = 3;
    bool ok4 = c4(&w4, &e4, d4, 5, 5);
    printf("cas4.ok=%d:%08x:%08x\n", ok4, e4, w4);
    uint32_t e4b = 0, d4b = 9, w4b = 0x12345678;
    bool ok4b = c4(&w4b, &e4b, d4b, 5, 5);
    printf("cas4.fail=%d:%08x:%08x\n", ok4b, e4b, w4b);
    uint64_t e8 = 0, d8 = 7, w8 = 0x1111222233334444ULL;
    bool ok8 = c8(&w8, &e8, d8, 5, 5);
    printf("cas8.fail=%d:%016llx:%016llx\n", ok8, (unsigned long long)e8, (unsigned long long)w8);
}
static void t_atomic_generic(void) {
    aload_t al = (aload_t)sym("__atomic_load");
    astore_t as = (astore_t)sym("__atomic_store");
    axchg_t ax = (axchg_t)sym("__atomic_exchange");
    acas_t ac = (acas_t)sym("__atomic_compare_exchange");
    aislf_t il = (aislf_t)sym("__atomic_is_lock_free");
    flag_tas_t tas = (flag_tas_t)sym("atomic_flag_test_and_set");
    flag_tas_e_t tase = (flag_tas_e_t)sym("atomic_flag_test_and_set_explicit");
    flag_clear_t fc = (flag_clear_t)sym("atomic_flag_clear");
    flag_clear_e_t fce = (flag_clear_e_t)sym("atomic_flag_clear_explicit");
    fence_t sf = (fence_t)sym("atomic_signal_fence");
    fence_t tf = (fence_t)sym("atomic_thread_fence");
    if (!al || !as || !ax || !ac || !il || !tas || !tase || !fc || !fce || !sf || !tf) return;
    for (int sz = 1; sz <= 16; sz *= 2)
        printf("islockfree.%d=%d\n", sz, il((size_t)sz, (void *)0));
    printf("islockfree.3=%d\n", il((size_t)3, (void *)0));
    unsigned char buf[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    unsigned char dst[16] = {0};
    unsigned char val[16] = {0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf};
    unsigned char old[16] = {0};
    al(16, buf, dst, 5);
    printf("aload16=");
    for (int i = 0; i < 16; i++) printf("%02x", dst[i]);
    printf("\n");
    as(16, buf, val, 5);
    al(16, buf, dst, 5);
    printf("astore16=");
    for (int i = 0; i < 16; i++) printf("%02x", dst[i]);
    printf("\n");
    ax(16, buf, val, old, 5);
    printf("axchg16.old=");
    for (int i = 0; i < 16; i++) printf("%02x", old[i]);
    al(16, buf, dst, 5);
    printf("axchg16.new=");
    for (int i = 0; i < 16; i++) printf("%02x", dst[i]);
    printf("\n");
    unsigned char exp[16];
    memcpy(exp, buf, 16);
    unsigned char des[16];
    for (int i = 0; i < 16; i++) des[i] = (unsigned char)(0x50 + i);
    int ok = ac(16, buf, exp, des, 5, 5);
    al(16, buf, dst, 5);
    printf("acas16.ok=%d.exp=", ok);
    for (int i = 0; i < 16; i++) printf("%02x", exp[i]);
    printf(".new=");
    for (int i = 0; i < 16; i++) printf("%02x", dst[i]);
    printf("\n");
    memset(exp, 0, 16);
    int ok2 = ac(16, buf, exp, des, 5, 5);
    printf("acas16.fail=%d.exp=", ok2);
    for (int i = 0; i < 16; i++) printf("%02x", exp[i]);
    printf("\n");
    unsigned char flag = 0;
    printf("flag.tas=%d", tas(&flag));
    printf(":%d", tas(&flag));
    fc(&flag);
    printf(":%d", tas(&flag));
    printf(":%d", tase(&flag, 2));
    fce(&flag, 2);
    printf(":%d\n", tas(&flag));
    sf(5); tf(5);
    printf("fences=ok\n");
}
static void t_misc(void) {
    cache_t cc = (cache_t)sym("__clear_cache");
    execstack_t es = (execstack_t)sym("__enable_execute_stack");
    pers_t gp = (pers_t)sym("__gcc_personality_v0");
    if (cc) { int x = 1; cc((void *)&t_misc, (void *)((char *)&t_misc + 64)); printf("clear_cache=ok%d\n", x); }
    /* The host refuses PROT_EXEC anonymous mappings (Apple Silicon JIT
       policy), so the mprotect effect is not observable here; EdenOS permits
       it by the freedom policy. Just exercise the call. */
    if (es) { char stk[64]; es(stk); printf("enable_execute_stack=ok\n"); }
    if (gp) printf("gcc_personality.search=%d\n", gp(1, 1, 0, (void *)0, (void *)0));
}

int main(int argc, char **argv) {
    int argi = 1;
    if (argc > argi && strcmp(argv[argi], "-dump") == 0) { DUMP = 1; argi++; }
    if (argc > argi && argv[argi][0] != '-') {
        H = dlopen(argv[argi], RTLD_NOW | RTLD_LOCAL);
        if (!H) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    } else {
        /* Resolve from libcompiler_rt itself: in the guest another libSystem
           member also exports a half-conversion symbol, so RTLD_DEFAULT would
           not test this library. */
        H = dlopen("/usr/lib/system/libcompiler_rt.dylib", RTLD_NOW | RTLD_LOCAL);
        if (!H) H = RTLD_DEFAULT;
    }
    printf("C57-CRT mode=%s\n", H == RTLD_DEFAULT ? "process" : "lib");
    t_clz();
    t_divmod();
    t_fix();
    t_float();
    t_half();
    t_complex();
    t_pow();
    t_atomic_sized();
    t_atomic_generic();
    t_misc();
    printf("C57-CRT done\n");
    return 0;
}
