/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libvMisc/vForce.c -- Apple vForce.h elementary vector math functions
 * backed by upstream SLEEF (BSL-1.0) u10 kernels (NEON on arm64, SSE2 on amd64).
 */

#include <vecLib/vForce.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>

#if defined(__aarch64__) || defined(__arm64__)
#include <arm_neon.h>
#include <sleef.h>
#define VF_ARM64 1
#elif defined(__x86_64__)
#include <emmintrin.h>
#include <sleef.h>
#define VF_AMD64 1
#else
#error "Unsupported architecture for libvMisc/vForce.c"
#endif

/* ---- SIMD abstraction macros (NEON advsimd on arm64, SSE2 on amd64) ---- */

#if defined(VF_ARM64)
typedef float64x2_t vf_vd2;
typedef float32x4_t vf_vf4;
typedef Sleef_float64x2_t_2 vf_vd2_2;
typedef Sleef_float32x4_t_2 vf_vf4_2;
#define VF_LOAD_D2(p)     vld1q_f64(p)
#define VF_STORE_D2(p, v) vst1q_f64((p), (v))
#define VF_SPLAT_D2(x)    vdupq_n_f64(x)
#define VF_DIV_D2(a, b)   vdivq_f64((a), (b))
#define VF_LOAD_F4(p)     vld1q_f32(p)
#define VF_STORE_F4(p, v) vst1q_f32((p), (v))
#define VF_SPLAT_F4(x)    vdupq_n_f32(x)
#define VF_DIV_F4(a, b)   vdivq_f32((a), (b))
#define VF_SLF_D(fn)      Sleef_##fn##d2_u10advsimd
#define VF_SLF_F(fn)      Sleef_##fn##f4_u10advsimd
#define VF_SLF_D_EX(fn)   Sleef_##fn##d2_advsimd
#define VF_SLF_F_EX(fn)   Sleef_##fn##f4_advsimd
#define VF_SQRT_D         Sleef_sqrtd2_u05advsimd
#define VF_SQRT_F         Sleef_sqrtf4_u05advsimd
#else
typedef __m128d vf_vd2;
typedef __m128  vf_vf4;
typedef Sleef___m128d_2 vf_vd2_2;
typedef Sleef___m128_2  vf_vf4_2;
#define VF_LOAD_D2(p)     _mm_loadu_pd(p)
#define VF_STORE_D2(p, v) _mm_storeu_pd((p), (v))
#define VF_SPLAT_D2(x)    _mm_set1_pd(x)
#define VF_DIV_D2(a, b)   _mm_div_pd((a), (b))
#define VF_LOAD_F4(p)     _mm_loadu_ps(p)
#define VF_STORE_F4(p, v) _mm_storeu_ps((p), (v))
#define VF_SPLAT_F4(x)    _mm_set1_ps(x)
#define VF_DIV_F4(a, b)   _mm_div_ps((a), (b))
#define VF_SLF_D(fn)      Sleef_##fn##d2_u10sse2
#define VF_SLF_F(fn)      Sleef_##fn##f4_u10sse2
#define VF_SLF_D_EX(fn)   Sleef_##fn##d2_sse2
#define VF_SLF_F_EX(fn)   Sleef_##fn##f4_sse2
#define VF_SQRT_D         Sleef_sqrtd2_u05sse2
#define VF_SQRT_F         Sleef_sqrtf4_u05sse2
#endif

/* Uppercase Fortran alias helper (Mach-O Darwin symbols) */
#define VF_FORTRAN_ALIAS(cname, UNAME) \
    __asm__(".globl _" #UNAME "\n_" #UNAME " = _" #cname "\n" \
            ".globl _" #UNAME "_\n_" #UNAME "_ = _" #cname "\n")

/* Unary double/float generators using SLEEF u10 SIMD + exact tail */
#define DEFINE_UNARY_SLEEF(vname, UNAME, sfn)                                     \
void vv##vname(double *z, const double *x, const int *n_ptr) {                    \
    int n = n_ptr ? *n_ptr : 0;                                                   \
    int i = 0;                                                                    \
    for (; i + 2 <= n; i += 2) {                                                  \
        vf_vd2 vx = VF_LOAD_D2(x + i);                                            \
        VF_STORE_D2(z + i, VF_SLF_D(sfn)(vx));                                    \
    }                                                                             \
    if (i < n) {                                                                  \
        double tmp[2] = { x[i], 0.0 };                                            \
        double out[2];                                                            \
        VF_STORE_D2(out, VF_SLF_D(sfn)(VF_LOAD_D2(tmp)));                         \
        z[i] = out[0];                                                            \
    }                                                                             \
}                                                                                 \
VF_FORTRAN_ALIAS(vv##vname, VV##UNAME);                                           \
void vv##vname##f(float *z, const float *x, const int *n_ptr) {                   \
    int n = n_ptr ? *n_ptr : 0;                                                   \
    int i = 0;                                                                    \
    for (; i + 4 <= n; i += 4) {                                                  \
        vf_vf4 vx = VF_LOAD_F4(x + i);                                            \
        VF_STORE_F4(z + i, VF_SLF_F(sfn)(vx));                                    \
    }                                                                             \
    if (i < n) {                                                                  \
        float tmp[4] = { 0.0f, 0.0f, 0.0f, 0.0f };                                \
        float out[4];                                                             \
        int rem = n - i;                                                          \
        for (int k = 0; k < rem; k++) tmp[k] = x[i + k];                          \
        VF_STORE_F4(out, VF_SLF_F(sfn)(VF_LOAD_F4(tmp)));                         \
        for (int k = 0; k < rem; k++) z[i + k] = out[k];                          \
    }                                                                             \
}                                                                                 \
VF_FORTRAN_ALIAS(vv##vname##f, VV##UNAME##F)

#define DEFINE_UNARY_EXACT(vname, UNAME, sfn)                                     \
void vv##vname(double *z, const double *x, const int *n_ptr) {                    \
    int n = n_ptr ? *n_ptr : 0;                                                   \
    int i = 0;                                                                    \
    for (; i + 2 <= n; i += 2) {                                                  \
        VF_STORE_D2(z + i, VF_SLF_D_EX(sfn)(VF_LOAD_D2(x + i)));                  \
    }                                                                             \
    if (i < n) {                                                                  \
        double tmp[2] = { x[i], 0.0 }, out[2];                                    \
        VF_STORE_D2(out, VF_SLF_D_EX(sfn)(VF_LOAD_D2(tmp)));                      \
        z[i] = out[0];                                                            \
    }                                                                             \
}                                                                                 \
VF_FORTRAN_ALIAS(vv##vname, VV##UNAME);                                           \
void vv##vname##f(float *z, const float *x, const int *n_ptr) {                   \
    int n = n_ptr ? *n_ptr : 0;                                                   \
    int i = 0;                                                                    \
    for (; i + 4 <= n; i += 4) {                                                  \
        VF_STORE_F4(z + i, VF_SLF_F_EX(sfn)(VF_LOAD_F4(x + i)));                  \
    }                                                                             \
    if (i < n) {                                                                  \
        float tmp[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, out[4];                        \
        int rem = n - i;                                                          \
        for (int k = 0; k < rem; k++) tmp[k] = x[i + k];                          \
        VF_STORE_F4(out, VF_SLF_F_EX(sfn)(VF_LOAD_F4(tmp)));                      \
        for (int k = 0; k < rem; k++) z[i + k] = out[k];                          \
    }                                                                             \
}                                                                                 \
VF_FORTRAN_ALIAS(vv##vname##f, VV##UNAME##F)

/* Transcendental unary functions (SLEEF u10) */
DEFINE_UNARY_SLEEF(exp,   EXP,   exp);
DEFINE_UNARY_SLEEF(exp2,  EXP2,  exp2);
DEFINE_UNARY_SLEEF(expm1, EXPM1, expm1);
DEFINE_UNARY_SLEEF(log,   LOG,   log);
DEFINE_UNARY_SLEEF(log2,  LOG2,  log2);
DEFINE_UNARY_SLEEF(log10, LOG10, log10);
DEFINE_UNARY_SLEEF(log1p, LOG1P, log1p);
DEFINE_UNARY_SLEEF(sin,   SIN,   sin);
DEFINE_UNARY_SLEEF(cos,   COS,   cos);
DEFINE_UNARY_SLEEF(tan,   TAN,   tan);
DEFINE_UNARY_SLEEF(asin,  ASIN,  asin);
DEFINE_UNARY_SLEEF(acos,  ACOS,  acos);
DEFINE_UNARY_SLEEF(atan,  ATAN,  atan);
DEFINE_UNARY_SLEEF(sinh,  SINH,  sinh);
DEFINE_UNARY_SLEEF(cosh,  COSH,  cosh);
DEFINE_UNARY_SLEEF(tanh,  TANH,  tanh);
DEFINE_UNARY_SLEEF(asinh, ASINH, asinh);
DEFINE_UNARY_SLEEF(acosh, ACOSH, acosh);
DEFINE_UNARY_SLEEF(atanh, ATANH, atanh);
DEFINE_UNARY_SLEEF(cbrt,  CBRT,  cbrt);

/* Exact/rounding unary functions (SLEEF) */
DEFINE_UNARY_EXACT(fabs,  FABS,  fabs);
DEFINE_UNARY_EXACT(ceil,  CEIL,  ceil);
DEFINE_UNARY_EXACT(floor, FLOOR, floor);
DEFINE_UNARY_EXACT(int,   INT,   trunc);
DEFINE_UNARY_EXACT(nint,  NINT,  rint);

/* vvsincos / vvsincosf */
void vvsincos(double *z, double *y, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        vf_vd2_2 r = VF_SLF_D(sincos)(VF_LOAD_D2(x + i));
        VF_STORE_D2(z + i, r.x);
        VF_STORE_D2(y + i, r.y);
    }
    if (i < n) {
        double tmp[2] = { x[i], 0.0 }, s[2], c[2];
        vf_vd2_2 r = VF_SLF_D(sincos)(VF_LOAD_D2(tmp));
        VF_STORE_D2(s, r.x);
        VF_STORE_D2(c, r.y);
        z[i] = s[0];
        y[i] = c[0];
    }
}
VF_FORTRAN_ALIAS(vvsincos, VVSINCOS);

void vvsincosf(float *z, float *y, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        vf_vf4_2 r = VF_SLF_F(sincos)(VF_LOAD_F4(x + i));
        VF_STORE_F4(z + i, r.x);
        VF_STORE_F4(y + i, r.y);
    }
    if (i < n) {
        float tmp[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, s[4], c[4];
        int rem = n - i;
        for (int k = 0; k < rem; k++) tmp[k] = x[i + k];
        vf_vf4_2 r = VF_SLF_F(sincos)(VF_LOAD_F4(tmp));
        VF_STORE_F4(s, r.x);
        VF_STORE_F4(c, r.y);
        for (int k = 0; k < rem; k++) { z[i + k] = s[k]; y[i + k] = c[k]; }
    }
}
VF_FORTRAN_ALIAS(vvsincosf, VVSINCOSF);

/* vvatan2 / vvatan2f */
void vvatan2(double *z, const double *y, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SLF_D(atan2)(VF_LOAD_D2(y + i), VF_LOAD_D2(x + i)));
    }
    if (i < n) {
        double ty[2] = { y[i], 0.0 }, tx[2] = { x[i], 1.0 }, out[2];
        VF_STORE_D2(out, VF_SLF_D(atan2)(VF_LOAD_D2(ty), VF_LOAD_D2(tx)));
        z[i] = out[0];
    }
}
VF_FORTRAN_ALIAS(vvatan2, VVATAN2);

void vvatan2f(float *z, const float *y, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SLF_F(atan2)(VF_LOAD_F4(y + i), VF_LOAD_F4(x + i)));
    }
    if (i < n) {
        float ty[4] = {0}, tx[4] = {1, 1, 1, 1}, out[4];
        int rem = n - i;
        for (int k = 0; k < rem; k++) { ty[k] = y[i + k]; tx[k] = x[i + k]; }
        VF_STORE_F4(out, VF_SLF_F(atan2)(VF_LOAD_F4(ty), VF_LOAD_F4(tx)));
        for (int k = 0; k < rem; k++) z[i + k] = out[k];
    }
}
VF_FORTRAN_ALIAS(vvatan2f, VVATAN2F);

/* vvpow / vvpowf: Apple ABI computes z[i] = pow(x[i], y[i])! */
void vvpow(double *z, const double *y, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SLF_D(pow)(VF_LOAD_D2(x + i), VF_LOAD_D2(y + i)));
    }
    if (i < n) {
        double tx[2] = { x[i], 1.0 }, ty[2] = { y[i], 1.0 }, out[2];
        VF_STORE_D2(out, VF_SLF_D(pow)(VF_LOAD_D2(tx), VF_LOAD_D2(ty)));
        z[i] = out[0];
    }
}
VF_FORTRAN_ALIAS(vvpow, VVPOW);

void vvpowf(float *z, const float *y, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SLF_F(pow)(VF_LOAD_F4(x + i), VF_LOAD_F4(y + i)));
    }
    if (i < n) {
        float tx[4] = {1, 1, 1, 1}, ty[4] = {1, 1, 1, 1}, out[4];
        int rem = n - i;
        for (int k = 0; k < rem; k++) { tx[k] = x[i + k]; ty[k] = y[i + k]; }
        VF_STORE_F4(out, VF_SLF_F(pow)(VF_LOAD_F4(tx), VF_LOAD_F4(ty)));
        for (int k = 0; k < rem; k++) z[i + k] = out[k];
    }
}
VF_FORTRAN_ALIAS(vvpowf, VVPOWF);

/* vvpows / vvpowsf: z[i] = pow(x[i], *y) */
void vvpows(double *z, const double *y, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    double yval = *y;
    vf_vd2 vy = VF_SPLAT_D2(yval);
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SLF_D(pow)(VF_LOAD_D2(x + i), vy));
    }
    if (i < n) {
        double tx[2] = { x[i], 1.0 }, out[2];
        VF_STORE_D2(out, VF_SLF_D(pow)(VF_LOAD_D2(tx), vy));
        z[i] = out[0];
    }
}
VF_FORTRAN_ALIAS(vvpows, VVPOWS);

void vvpowsf(float *z, const float *y, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    float yval = *y;
    vf_vf4 vy = VF_SPLAT_F4(yval);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SLF_F(pow)(VF_LOAD_F4(x + i), vy));
    }
    if (i < n) {
        float tx[4] = {1, 1, 1, 1}, out[4];
        int rem = n - i;
        for (int k = 0; k < rem; k++) tx[k] = x[i + k];
        VF_STORE_F4(out, VF_SLF_F(pow)(VF_LOAD_F4(tx), vy));
        for (int k = 0; k < rem; k++) z[i + k] = out[k];
    }
}
VF_FORTRAN_ALIAS(vvpowsf, VVPOWSF);

/* vvsqrt / vvsqrtf */
void vvsqrt(double *z, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SQRT_D(VF_LOAD_D2(x + i)));
    }
    if (i < n) {
        z[i] = sqrt(x[i]);
    }
}
VF_FORTRAN_ALIAS(vvsqrt, VVSQRT);

void vvsqrtf(float *z, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SQRT_F(VF_LOAD_F4(x + i)));
    }
    for (; i < n; i++) {
        z[i] = sqrtf(x[i]);
    }
}
VF_FORTRAN_ALIAS(vvsqrtf, VVSQRTF);

/* vvrsqrt / vvrsqrtf */
void vvrsqrt(double *z, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    vf_vd2 vone = VF_SPLAT_D2(1.0);
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_DIV_D2(vone, VF_SQRT_D(VF_LOAD_D2(x + i))));
    }
    if (i < n) {
        z[i] = 1.0 / sqrt(x[i]);
    }
}
VF_FORTRAN_ALIAS(vvrsqrt, VVRSQRT);

void vvrsqrtf(float *z, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    vf_vf4 vone = VF_SPLAT_F4(1.0f);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_DIV_F4(vone, VF_SQRT_F(VF_LOAD_F4(x + i))));
    }
    for (; i < n; i++) {
        z[i] = 1.0f / sqrtf(x[i]);
    }
}
VF_FORTRAN_ALIAS(vvrsqrtf, VVRSQRTF);

/* vvfmod / vvfmodf */
void vvfmod(double *z, const double *x, const double *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SLF_D_EX(fmod)(VF_LOAD_D2(x + i), VF_LOAD_D2(y + i)));
    }
    if (i < n) z[i] = fmod(x[i], y[i]);
}
VF_FORTRAN_ALIAS(vvfmod, VVFMOD);

void vvfmodf(float *z, const float *x, const float *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SLF_F_EX(fmod)(VF_LOAD_F4(x + i), VF_LOAD_F4(y + i)));
    }
    for (; i < n; i++) z[i] = fmodf(x[i], y[i]);
}
VF_FORTRAN_ALIAS(vvfmodf, VVFMODF);

/* vvcopysign / vvcopysignf */
void vvcopysign(double *z, const double *x, const double *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_SLF_D_EX(copysign)(VF_LOAD_D2(x + i), VF_LOAD_D2(y + i)));
    }
    if (i < n) z[i] = copysign(x[i], y[i]);
}
VF_FORTRAN_ALIAS(vvcopysign, VVCOPYSIGN);

void vvcopysignf(float *z, const float *x, const float *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_SLF_F_EX(copysign)(VF_LOAD_F4(x + i), VF_LOAD_F4(y + i)));
    }
    for (; i < n; i++) z[i] = copysignf(x[i], y[i]);
}
VF_FORTRAN_ALIAS(vvcopysignf, VVCOPYSIGNF);

/* vvrec / vvrecf */
void vvrec(double *z, const double *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    vf_vd2 vone = VF_SPLAT_D2(1.0);
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_DIV_D2(vone, VF_LOAD_D2(x + i)));
    }
    if (i < n) z[i] = 1.0 / x[i];
}
VF_FORTRAN_ALIAS(vvrec, VVREC);

void vvrecf(float *z, const float *x, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    vf_vf4 vone = VF_SPLAT_F4(1.0f);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_DIV_F4(vone, VF_LOAD_F4(x + i)));
    }
    for (; i < n; i++) z[i] = 1.0f / x[i];
}
VF_FORTRAN_ALIAS(vvrecf, VVRECF);

/* vvdiv / vvdivf */
void vvdiv(double *z, const double *x, const double *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 2 <= n; i += 2) {
        VF_STORE_D2(z + i, VF_DIV_D2(VF_LOAD_D2(x + i), VF_LOAD_D2(y + i)));
    }
    if (i < n) z[i] = x[i] / y[i];
}
VF_FORTRAN_ALIAS(vvdiv, VVDIV);

void vvdivf(float *z, const float *x, const float *y, const int *n_ptr) {
    int n = n_ptr ? *n_ptr : 0;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        VF_STORE_F4(z + i, VF_DIV_F4(VF_LOAD_F4(x + i), VF_LOAD_F4(y + i)));
    }
    for (; i < n; i++) z[i] = x[i] / y[i];
}
VF_FORTRAN_ALIAS(vvdivf, VVDIVF);
