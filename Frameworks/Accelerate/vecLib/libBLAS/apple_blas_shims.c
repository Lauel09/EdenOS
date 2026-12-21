/* SPDX-License-Identifier: MPL-2.0 */
/*
 * apple_blas_shims.c -- Safe f2c hidden-pointer complex-dot shims and Apple
 * BLAS extensions for vecLib/libBLAS.dylib (both LP64 and ILP64).
 *
 * CRITICAL ABI RULE (verified against macOS SDK vecLib/Headers/blas_new.h):
 *   Apple's Fortran complex dot routines (cdotc_, zdotc_, cdotu_, zdotu_)
 *   in $NEWLAPACK and $NEWLAPACK$ILP64 use the f2c hidden-pointer return ABI:
 *     void cdotc_(float _Complex *ret_val, const __LAPACK_int *N,
 *                 const float _Complex *X, const __LAPACK_int *INCX,
 *                 const float _Complex *Y, const __LAPACK_int *INCY);
 *   OpenBLAS compiled with Clang returns _Complex in registers by default.
 *   Directly aliasing OpenBLAS's _cdotc_ corrupts registers/stack on arm64
 *   and x86_64. These shims delegate to cblas_*dot*_sub (and their 64_
 *   ILP64 counterparts), which take an explicit output pointer and are 100%
 *   immune to complex return-value ABI divergence.
 */

#include <stddef.h>
#include <stdint.h>

#define BLAS_EXPORT __attribute__((visibility("default")))

enum {
    CBLAS_ROW_MAJOR = 101,
    CBLAS_COL_MAJOR = 102,
    CBLAS_NO_TRANS  = 111,
    CBLAS_TRANS     = 112,
    CBLAS_CONJ_TRANS = 113
};

/* LP64 CBLAS complex-dot-sub from libopenblas_lp64.a */
extern void cblas_cdotc_sub(const int N, const void *X, const int incX,
                            const void *Y, const int incY, void *dotc);
extern void cblas_zdotc_sub(const int N, const void *X, const int incX,
                            const void *Y, const int incY, void *dotc);
extern void cblas_cdotu_sub(const int N, const void *X, const int incX,
                            const void *Y, const int incY, void *dotu);
extern void cblas_zdotu_sub(const int N, const void *X, const int incX,
                            const void *Y, const int incY, void *dotu);

/* ILP64 CBLAS complex-dot-sub from libopenblas_ilp64.a */
extern void cblas_cdotc_sub64_(const long N, const void *X, const long incX,
                               const void *Y, const long incY, void *dotc);
extern void cblas_zdotc_sub64_(const long N, const void *X, const long incX,
                               const void *Y, const long incY, void *dotc);
extern void cblas_cdotu_sub64_(const long N, const void *X, const long incX,
                               const void *Y, const long incY, void *dotu);
extern void cblas_zdotu_sub64_(const long N, const void *X, const long incX,
                               const void *Y, const long incY, void *dotu);

/* =========================================================================
 * 1. Safe f2c hidden-pointer complex-dot shims (LP64 + ILP64)
 * ========================================================================= */

#define DEFINE_CDOT_SHIMS(NAME, CBLAS_LP, CBLAS_ILP)                                  \
BLAS_EXPORT void _shim_##NAME##_lp64(void *ret_val, const int *N,                     \
                                     const void *X, const int *INCX,                  \
                                     const void *Y, const int *INCY)                  \
    __asm("_" #NAME "$NEWLAPACK");                                                    \
void _shim_##NAME##_lp64(void *ret_val, const int *N,                                 \
                         const void *X, const int *INCX,                              \
                         const void *Y, const int *INCY) {                            \
    CBLAS_LP(*N, X, *INCX, Y, *INCY, ret_val);                                        \
}                                                                                     \
BLAS_EXPORT void _shim_##NAME##_lp64_u(void *ret_val, const int *N,                   \
                                       const void *X, const int *INCX,                \
                                       const void *Y, const int *INCY)                \
    __asm("_" #NAME "_$NEWLAPACK");                                                   \
void _shim_##NAME##_lp64_u(void *ret_val, const int *N,                               \
                           const void *X, const int *INCX,                            \
                           const void *Y, const int *INCY) {                          \
    CBLAS_LP(*N, X, *INCX, Y, *INCY, ret_val);                                        \
}                                                                                     \
BLAS_EXPORT void _shim_##NAME##_legacy(void *ret_val, const int *N,                   \
                                       const void *X, const int *INCX,                \
                                       const void *Y, const int *INCY)                \
    __asm("_" #NAME "_");                                                             \
void _shim_##NAME##_legacy(void *ret_val, const int *N,                               \
                           const void *X, const int *INCX,                            \
                           const void *Y, const int *INCY) {                          \
    CBLAS_LP(*N, X, *INCX, Y, *INCY, ret_val);                                        \
}                                                                                     \
BLAS_EXPORT void _shim_##NAME##_legacy_nou(void *ret_val, const int *N,               \
                                           const void *X, const int *INCX,            \
                                           const void *Y, const int *INCY)            \
    __asm("_" #NAME);                                                                 \
void _shim_##NAME##_legacy_nou(void *ret_val, const int *N,                           \
                               const void *X, const int *INCX,                        \
                               const void *Y, const int *INCY) {                      \
    CBLAS_LP(*N, X, *INCX, Y, *INCY, ret_val);                                        \
}                                                                                     \
BLAS_EXPORT void _shim_##NAME##_ilp64(void *ret_val, const long *N,                   \
                                      const void *X, const long *INCX,                \
                                      const void *Y, const long *INCY)                \
    __asm("_" #NAME "$NEWLAPACK$ILP64");                                              \
void _shim_##NAME##_ilp64(void *ret_val, const long *N,                               \
                          const void *X, const long *INCX,                            \
                          const void *Y, const long *INCY) {                          \
    CBLAS_ILP(*N, X, *INCX, Y, *INCY, ret_val);                                       \
}                                                                                     \
BLAS_EXPORT void _shim_##NAME##_ilp64_u(void *ret_val, const long *N,                 \
                                        const void *X, const long *INCX,              \
                                        const void *Y, const long *INCY)              \
    __asm("_" #NAME "_$NEWLAPACK$ILP64");                                             \
void _shim_##NAME##_ilp64_u(void *ret_val, const long *N,                             \
                            const void *X, const long *INCX,                          \
                            const void *Y, const long *INCY) {                        \
    CBLAS_ILP(*N, X, *INCX, Y, *INCY, ret_val);                                       \
}

DEFINE_CDOT_SHIMS(cdotc, cblas_cdotc_sub, cblas_cdotc_sub64_)
DEFINE_CDOT_SHIMS(zdotc, cblas_zdotc_sub, cblas_zdotc_sub64_)
DEFINE_CDOT_SHIMS(cdotu, cblas_cdotu_sub, cblas_cdotu_sub64_)
DEFINE_CDOT_SHIMS(zdotu, cblas_zdotu_sub, cblas_zdotu_sub64_)

/* =========================================================================
 * 2. Apple BLAS extensions: appleblas_sgeadd / appleblas_dgeadd
 * ========================================================================= */

static void geadd_f32_impl(int order, int transA, int transB,
                           long M, long N,
                           float alpha, const float *A, long lda,
                           float beta, const float *B, long ldb,
                           float *C, long ldc) {
    if (M <= 0 || N <= 0 || !C) return;
    int col_major = (order == CBLAS_COL_MAJOR);
    int ta = (transA == CBLAS_TRANS || transA == CBLAS_CONJ_TRANS);
    int tb = (transB == CBLAS_TRANS || transB == CBLAS_CONJ_TRANS);
    for (long i = 0; i < M; i++) {
        for (long j = 0; j < N; j++) {
            float a_val = 0.0f;
            float b_val = 0.0f;
            if (alpha != 0.0f && A) {
                long idx = col_major ? (ta ? (j + i * lda) : (i + j * lda))
                                     : (ta ? (j * lda + i) : (i * lda + j));
                a_val = alpha * A[idx];
            }
            if (beta != 0.0f && B) {
                long idx = col_major ? (tb ? (j + i * ldb) : (i + j * ldb))
                                     : (tb ? (j * ldb + i) : (i * ldb + j));
                b_val = beta * B[idx];
            }
            long cidx = col_major ? (i + j * ldc) : (i * ldc + j);
            C[cidx] = a_val + b_val;
        }
    }
}

static void geadd_f64_impl(int order, int transA, int transB,
                           long M, long N,
                           double alpha, const double *A, long lda,
                           double beta, const double *B, long ldb,
                           double *C, long ldc) {
    if (M <= 0 || N <= 0 || !C) return;
    int col_major = (order == CBLAS_COL_MAJOR);
    int ta = (transA == CBLAS_TRANS || transA == CBLAS_CONJ_TRANS);
    int tb = (transB == CBLAS_TRANS || transB == CBLAS_CONJ_TRANS);
    for (long i = 0; i < M; i++) {
        for (long j = 0; j < N; j++) {
            double a_val = 0.0;
            double b_val = 0.0;
            if (alpha != 0.0 && A) {
                long idx = col_major ? (ta ? (j + i * lda) : (i + j * lda))
                                     : (ta ? (j * lda + i) : (i * lda + j));
                a_val = alpha * A[idx];
            }
            if (beta != 0.0 && B) {
                long idx = col_major ? (tb ? (j + i * ldb) : (i + j * ldb))
                                     : (tb ? (j * ldb + i) : (i * ldb + j));
                b_val = beta * B[idx];
            }
            long cidx = col_major ? (i + j * ldc) : (i * ldc + j);
            C[cidx] = a_val + b_val;
        }
    }
}

BLAS_EXPORT void appleblas_sgeadd(int order, int transA, int transB,
                                  int M, int N, float alpha, const float *A, int lda,
                                  float beta, const float *B, int ldb, float *C, int ldc) {
    geadd_f32_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

BLAS_EXPORT void _appleblas_sgeadd_nl(int order, int transA, int transB,
                                      int M, int N, float alpha, const float *A, int lda,
                                      float beta, const float *B, int ldb, float *C, int ldc)
    __asm("_appleblas_sgeadd$NEWLAPACK");
void _appleblas_sgeadd_nl(int order, int transA, int transB,
                          int M, int N, float alpha, const float *A, int lda,
                          float beta, const float *B, int ldb, float *C, int ldc) {
    geadd_f32_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

BLAS_EXPORT void _appleblas_sgeadd_ilp64(int order, int transA, int transB,
                                         long M, long N, float alpha, const float *A, long lda,
                                         float beta, const float *B, long ldb, float *C, long ldc)
    __asm("_appleblas_sgeadd$NEWLAPACK$ILP64");
void _appleblas_sgeadd_ilp64(int order, int transA, int transB,
                             long M, long N, float alpha, const float *A, long lda,
                             float beta, const float *B, long ldb, float *C, long ldc) {
    geadd_f32_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

BLAS_EXPORT void appleblas_dgeadd(int order, int transA, int transB,
                                  int M, int N, double alpha, const double *A, int lda,
                                  double beta, const double *B, int ldb, double *C, int ldc) {
    geadd_f64_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

BLAS_EXPORT void _appleblas_dgeadd_nl(int order, int transA, int transB,
                                      int M, int N, double alpha, const double *A, int lda,
                                      double beta, const double *B, int ldb, double *C, int ldc)
    __asm("_appleblas_dgeadd$NEWLAPACK");
void _appleblas_dgeadd_nl(int order, int transA, int transB,
                          int M, int N, double alpha, const double *A, int lda,
                          double beta, const double *B, int ldb, double *C, int ldc) {
    geadd_f64_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

BLAS_EXPORT void _appleblas_dgeadd_ilp64(int order, int transA, int transB,
                                         long M, long N, double alpha, const double *A, long lda,
                                         double beta, const double *B, long ldb, double *C, long ldc)
    __asm("_appleblas_dgeadd$NEWLAPACK$ILP64");
void _appleblas_dgeadd_ilp64(int order, int transA, int transB,
                             long M, long N, double alpha, const double *A, long lda,
                             double beta, const double *B, long ldb, double *C, long ldc) {
    geadd_f64_impl(order, transA, transB, M, N, alpha, A, lda, beta, B, ldb, C, ldc);
}

/* =========================================================================
 * 3. catlas_*axpby and catlas_*set (LP64 + $NEWLAPACK + $NEWLAPACK$ILP64)
 * ========================================================================= */

static void saxpby_impl(long N, float alpha, const float *X, long incX,
                        float beta, float *Y, long incY) {
    if (N <= 0 || !Y) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    long iy = (incY < 0) ? (-N + 1) * incY : 0;
    for (long i = 0; i < N; i++) {
        float xv = (alpha != 0.0f && X) ? alpha * X[ix] : 0.0f;
        float yv = (beta != 0.0f) ? beta * Y[iy] : 0.0f;
        Y[iy] = xv + yv;
        ix += incX;
        iy += incY;
    }
}

static void daxpby_impl(long N, double alpha, const double *X, long incX,
                        double beta, double *Y, long incY) {
    if (N <= 0 || !Y) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    long iy = (incY < 0) ? (-N + 1) * incY : 0;
    for (long i = 0; i < N; i++) {
        double xv = (alpha != 0.0 && X) ? alpha * X[ix] : 0.0;
        double yv = (beta != 0.0) ? beta * Y[iy] : 0.0;
        Y[iy] = xv + yv;
        ix += incX;
        iy += incY;
    }
}

static void caxpby_impl(long N, const float *alpha, const float *X, long incX,
                        const float *beta, float *Y, long incY) {
    if (N <= 0 || !Y || !alpha || !beta) return;
    float ar = alpha[0], ai = alpha[1];
    float br = beta[0], bi = beta[1];
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    long iy = (incY < 0) ? (-N + 1) * incY : 0;
    for (long i = 0; i < N; i++) {
        float xr = X ? X[2 * ix] : 0.0f;
        float xi = X ? X[2 * ix + 1] : 0.0f;
        float yr = Y[2 * iy], yi = Y[2 * iy + 1];
        Y[2 * iy]     = (ar * xr - ai * xi) + (br * yr - bi * yi);
        Y[2 * iy + 1] = (ar * xi + ai * xr) + (br * yi + bi * yr);
        ix += incX;
        iy += incY;
    }
}

static void zaxpby_impl(long N, const double *alpha, const double *X, long incX,
                        const double *beta, double *Y, long incY) {
    if (N <= 0 || !Y || !alpha || !beta) return;
    double ar = alpha[0], ai = alpha[1];
    double br = beta[0], bi = beta[1];
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    long iy = (incY < 0) ? (-N + 1) * incY : 0;
    for (long i = 0; i < N; i++) {
        double xr = X ? X[2 * ix] : 0.0;
        double xi = X ? X[2 * ix + 1] : 0.0;
        double yr = Y[2 * iy], yi = Y[2 * iy + 1];
        Y[2 * iy]     = (ar * xr - ai * xi) + (br * yr - bi * yi);
        Y[2 * iy + 1] = (ar * xi + ai * xr) + (br * yi + bi * yr);
        ix += incX;
        iy += incY;
    }
}

BLAS_EXPORT void catlas_saxpby(int N, float alpha, const float *X, int incX, float beta, float *Y, int incY) {
    saxpby_impl(N, alpha, X, incX, beta, Y, incY);
}
BLAS_EXPORT void _catlas_saxpby_nl(int N, float alpha, const float *X, int incX, float beta, float *Y, int incY)
    __asm("_catlas_saxpby$NEWLAPACK");
void _catlas_saxpby_nl(int N, float alpha, const float *X, int incX, float beta, float *Y, int incY) {
    saxpby_impl(N, alpha, X, incX, beta, Y, incY);
}
BLAS_EXPORT void _catlas_saxpby_ilp64(long N, float alpha, const float *X, long incX, float beta, float *Y, long incY)
    __asm("_catlas_saxpby$NEWLAPACK$ILP64");
void _catlas_saxpby_ilp64(long N, float alpha, const float *X, long incX, float beta, float *Y, long incY) {
    saxpby_impl(N, alpha, X, incX, beta, Y, incY);
}

BLAS_EXPORT void catlas_daxpby(int N, double alpha, const double *X, int incX, double beta, double *Y, int incY) {
    daxpby_impl(N, alpha, X, incX, beta, Y, incY);
}
BLAS_EXPORT void _catlas_daxpby_nl(int N, double alpha, const double *X, int incX, double beta, double *Y, int incY)
    __asm("_catlas_daxpby$NEWLAPACK");
void _catlas_daxpby_nl(int N, double alpha, const double *X, int incX, double beta, double *Y, int incY) {
    daxpby_impl(N, alpha, X, incX, beta, Y, incY);
}
BLAS_EXPORT void _catlas_daxpby_ilp64(long N, double alpha, const double *X, long incX, double beta, double *Y, long incY)
    __asm("_catlas_daxpby$NEWLAPACK$ILP64");
void _catlas_daxpby_ilp64(long N, double alpha, const double *X, long incX, double beta, double *Y, long incY) {
    daxpby_impl(N, alpha, X, incX, beta, Y, incY);
}

BLAS_EXPORT void catlas_caxpby(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY) {
    caxpby_impl(N, (const float *)alpha, (const float *)X, incX, (const float *)beta, (float *)Y, incY);
}
BLAS_EXPORT void _catlas_caxpby_nl(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY)
    __asm("_catlas_caxpby$NEWLAPACK");
void _catlas_caxpby_nl(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY) {
    caxpby_impl(N, (const float *)alpha, (const float *)X, incX, (const float *)beta, (float *)Y, incY);
}
BLAS_EXPORT void _catlas_caxpby_ilp64(long N, const void *alpha, const void *X, long incX, const void *beta, void *Y, long incY)
    __asm("_catlas_caxpby$NEWLAPACK$ILP64");
void _catlas_caxpby_ilp64(long N, const void *alpha, const void *X, long incX, const void *beta, void *Y, long incY) {
    caxpby_impl(N, (const float *)alpha, (const float *)X, incX, (const float *)beta, (float *)Y, incY);
}

BLAS_EXPORT void catlas_zaxpby(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY) {
    zaxpby_impl(N, (const double *)alpha, (const double *)X, incX, (const double *)beta, (double *)Y, incY);
}
BLAS_EXPORT void _catlas_zaxpby_nl(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY)
    __asm("_catlas_zaxpby$NEWLAPACK");
void _catlas_zaxpby_nl(int N, const void *alpha, const void *X, int incX, const void *beta, void *Y, int incY) {
    zaxpby_impl(N, (const double *)alpha, (const double *)X, incX, (const double *)beta, (double *)Y, incY);
}
BLAS_EXPORT void _catlas_zaxpby_ilp64(long N, const void *alpha, const void *X, long incX, const void *beta, void *Y, long incY)
    __asm("_catlas_zaxpby$NEWLAPACK$ILP64");
void _catlas_zaxpby_ilp64(long N, const void *alpha, const void *X, long incX, const void *beta, void *Y, long incY) {
    zaxpby_impl(N, (const double *)alpha, (const double *)X, incX, (const double *)beta, (double *)Y, incY);
}

/* catlas_*set */
static void sset_impl(long N, float a, float *X, long incX) {
    if (N <= 0 || !X) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    for (long i = 0; i < N; i++, ix += incX) X[ix] = a;
}
static void dset_impl(long N, double a, double *X, long incX) {
    if (N <= 0 || !X) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    for (long i = 0; i < N; i++, ix += incX) X[ix] = a;
}
static void cset_impl(long N, const float *a, float *X, long incX) {
    if (N <= 0 || !X || !a) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    for (long i = 0; i < N; i++, ix += incX) { X[2 * ix] = a[0]; X[2 * ix + 1] = a[1]; }
}
static void zset_impl(long N, const double *a, double *X, long incX) {
    if (N <= 0 || !X || !a) return;
    long ix = (incX < 0) ? (-N + 1) * incX : 0;
    for (long i = 0; i < N; i++, ix += incX) { X[2 * ix] = a[0]; X[2 * ix + 1] = a[1]; }
}

BLAS_EXPORT void catlas_sset(int N, float a, float *X, int incX) { sset_impl(N, a, X, incX); }
BLAS_EXPORT void _catlas_sset_nl(int N, float a, float *X, int incX) __asm("_catlas_sset$NEWLAPACK");
void _catlas_sset_nl(int N, float a, float *X, int incX) { sset_impl(N, a, X, incX); }
BLAS_EXPORT void _catlas_sset_ilp64(long N, float a, float *X, long incX) __asm("_catlas_sset$NEWLAPACK$ILP64");
void _catlas_sset_ilp64(long N, float a, float *X, long incX) { sset_impl(N, a, X, incX); }

BLAS_EXPORT void catlas_dset(int N, double a, double *X, int incX) { dset_impl(N, a, X, incX); }
BLAS_EXPORT void _catlas_dset_nl(int N, double a, double *X, int incX) __asm("_catlas_dset$NEWLAPACK");
void _catlas_dset_nl(int N, double a, double *X, int incX) { dset_impl(N, a, X, incX); }
BLAS_EXPORT void _catlas_dset_ilp64(long N, double a, double *X, long incX) __asm("_catlas_dset$NEWLAPACK$ILP64");
void _catlas_dset_ilp64(long N, double a, double *X, long incX) { dset_impl(N, a, X, incX); }

BLAS_EXPORT void catlas_cset(int N, const void *a, void *X, int incX) { cset_impl(N, (const float *)a, (float *)X, incX); }
BLAS_EXPORT void _catlas_cset_nl(int N, const void *a, void *X, int incX) __asm("_catlas_cset$NEWLAPACK");
void _catlas_cset_nl(int N, const void *a, void *X, int incX) { cset_impl(N, (const float *)a, (float *)X, incX); }
BLAS_EXPORT void _catlas_cset_ilp64(long N, const void *a, void *X, long incX) __asm("_catlas_cset$NEWLAPACK$ILP64");
void _catlas_cset_ilp64(long N, const void *a, void *X, long incX) { cset_impl(N, (const float *)a, (float *)X, incX); }

BLAS_EXPORT void catlas_zset(int N, const void *a, void *X, int incX) { zset_impl(N, (const double *)a, (double *)X, incX); }
BLAS_EXPORT void _catlas_zset_nl(int N, const void *a, void *X, int incX) __asm("_catlas_zset$NEWLAPACK");
void _catlas_zset_nl(int N, const void *a, void *X, int incX) { zset_impl(N, (const double *)a, (double *)X, incX); }
BLAS_EXPORT void _catlas_zset_ilp64(long N, const void *a, void *X, long incX) __asm("_catlas_zset$NEWLAPACK$ILP64");
void _catlas_zset_ilp64(long N, const void *a, void *X, long incX) { zset_impl(N, (const double *)a, (double *)X, incX); }

/* =========================================================================
 * 4. BLASSetThreading / BLASGetThreading (macOS 15+ thread_api.h)
 * ========================================================================= */

static _Thread_local unsigned int tls_blas_threading = 0; /* BLAS_THREADING_MULTI_THREADED */

BLAS_EXPORT int BLASSetThreading(unsigned int threading) {
    if (threading >= 2U) {
        return -1;
    }
    tls_blas_threading = threading;
    return 0;
}

BLAS_EXPORT unsigned int BLASGetThreading(void) {
    return tls_blas_threading;
}
