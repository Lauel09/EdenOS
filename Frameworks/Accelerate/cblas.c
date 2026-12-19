/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cblas.c -- Thin Apple-ABI CBLAS wrapper backed by upstream OpenBLAS (BSD-3-Clause).
 *
 * OpenBLAS (libopenblas.a) provides the real CBLAS Level 1/2/3 symbols
 * (cblas_sgemm, cblas_dgemm, cblas_sgemv, cblas_dgemv, cblas_saxpy, etc.).
 * This file:
 *   1. Provides Apple macOS SDK $NEWLAPACK symbol aliases forwarding directly
 *      to OpenBLAS so binaries compiled against modern macOS SDK headers link
 *      and execute cleanly on EdenOS.
 *   2. Keeps all required OpenBLAS CBLAS symbols live and exported in
 *      Accelerate.framework.
 */

#include <Accelerate/cblas.h>

#define ACCEL_EXPORT __attribute__((visibility("default")))

/* ---- Apple SDK $NEWLAPACK aliases forwarding to OpenBLAS ---- */

ACCEL_EXPORT void _eden_cblas_saxpy_nl(const int N, const float alpha, const float *X, const int incX, float *Y, const int incY)
    __asm("_cblas_saxpy$NEWLAPACK");
void _eden_cblas_saxpy_nl(const int N, const float alpha, const float *X, const int incX, float *Y, const int incY) {
    cblas_saxpy(N, alpha, X, incX, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_daxpy_nl(const int N, const double alpha, const double *X, const int incX, double *Y, const int incY)
    __asm("_cblas_daxpy$NEWLAPACK");
void _eden_cblas_daxpy_nl(const int N, const double alpha, const double *X, const int incX, double *Y, const int incY) {
    cblas_daxpy(N, alpha, X, incX, Y, incY);
}

ACCEL_EXPORT float _eden_cblas_sdot_nl(const int N, const float *X, const int incX, const float *Y, const int incY)
    __asm("_cblas_sdot$NEWLAPACK");
float _eden_cblas_sdot_nl(const int N, const float *X, const int incX, const float *Y, const int incY) {
    return cblas_sdot(N, X, incX, Y, incY);
}

ACCEL_EXPORT double _eden_cblas_ddot_nl(const int N, const double *X, const int incX, const double *Y, const int incY)
    __asm("_cblas_ddot$NEWLAPACK");
double _eden_cblas_ddot_nl(const int N, const double *X, const int incX, const double *Y, const int incY) {
    return cblas_ddot(N, X, incX, Y, incY);
}

ACCEL_EXPORT float _eden_cblas_snrm2_nl(const int N, const float *X, const int incX)
    __asm("_cblas_snrm2$NEWLAPACK");
float _eden_cblas_snrm2_nl(const int N, const float *X, const int incX) {
    return cblas_snrm2(N, X, incX);
}

ACCEL_EXPORT double _eden_cblas_dnrm2_nl(const int N, const double *X, const int incX)
    __asm("_cblas_dnrm2$NEWLAPACK");
double _eden_cblas_dnrm2_nl(const int N, const double *X, const int incX) {
    return cblas_dnrm2(N, X, incX);
}

ACCEL_EXPORT float _eden_cblas_sasum_nl(const int N, const float *X, const int incX)
    __asm("_cblas_sasum$NEWLAPACK");
float _eden_cblas_sasum_nl(const int N, const float *X, const int incX) {
    return cblas_sasum(N, X, incX);
}

ACCEL_EXPORT double _eden_cblas_dasum_nl(const int N, const double *X, const int incX)
    __asm("_cblas_dasum$NEWLAPACK");
double _eden_cblas_dasum_nl(const int N, const double *X, const int incX) {
    return cblas_dasum(N, X, incX);
}

ACCEL_EXPORT void _eden_cblas_sscal_nl(const int N, const float alpha, float *X, const int incX)
    __asm("_cblas_sscal$NEWLAPACK");
void _eden_cblas_sscal_nl(const int N, const float alpha, float *X, const int incX) {
    cblas_sscal(N, alpha, X, incX);
}

ACCEL_EXPORT void _eden_cblas_dscal_nl(const int N, const double alpha, double *X, const int incX)
    __asm("_cblas_dscal$NEWLAPACK");
void _eden_cblas_dscal_nl(const int N, const double alpha, double *X, const int incX) {
    cblas_dscal(N, alpha, X, incX);
}

ACCEL_EXPORT void _eden_cblas_scopy_nl(const int N, const float *X, const int incX, float *Y, const int incY)
    __asm("_cblas_scopy$NEWLAPACK");
void _eden_cblas_scopy_nl(const int N, const float *X, const int incX, float *Y, const int incY) {
    cblas_scopy(N, X, incX, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_dcopy_nl(const int N, const double *X, const int incX, double *Y, const int incY)
    __asm("_cblas_dcopy$NEWLAPACK");
void _eden_cblas_dcopy_nl(const int N, const double *X, const int incX, double *Y, const int incY) {
    cblas_dcopy(N, X, incX, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_sswap_nl(const int N, float *X, const int incX, float *Y, const int incY)
    __asm("_cblas_sswap$NEWLAPACK");
void _eden_cblas_sswap_nl(const int N, float *X, const int incX, float *Y, const int incY) {
    cblas_sswap(N, X, incX, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_dswap_nl(const int N, double *X, const int incX, double *Y, const int incY)
    __asm("_cblas_dswap$NEWLAPACK");
void _eden_cblas_dswap_nl(const int N, double *X, const int incX, double *Y, const int incY) {
    cblas_dswap(N, X, incX, Y, incY);
}

ACCEL_EXPORT int _eden_cblas_isamax_nl(const int N, const float *X, const int incX)
    __asm("_cblas_isamax$NEWLAPACK");
int _eden_cblas_isamax_nl(const int N, const float *X, const int incX) {
    return cblas_isamax(N, X, incX);
}

ACCEL_EXPORT int _eden_cblas_idamax_nl(const int N, const double *X, const int incX)
    __asm("_cblas_idamax$NEWLAPACK");
int _eden_cblas_idamax_nl(const int N, const double *X, const int incX) {
    return cblas_idamax(N, X, incX);
}

ACCEL_EXPORT void _eden_cblas_sgemv_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                                       const int M, const int N, const float alpha,
                                       const float *A, const int lda, const float *X, const int incX,
                                       const float beta, float *Y, const int incY)
    __asm("_cblas_sgemv$NEWLAPACK");
void _eden_cblas_sgemv_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                          const int M, const int N, const float alpha,
                          const float *A, const int lda, const float *X, const int incX,
                          const float beta, float *Y, const int incY) {
    cblas_sgemv(Order, TransA, M, N, alpha, A, lda, X, incX, beta, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_dgemv_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                                       const int M, const int N, const double alpha,
                                       const double *A, const int lda, const double *X, const int incX,
                                       const double beta, double *Y, const int incY)
    __asm("_cblas_dgemv$NEWLAPACK");
void _eden_cblas_dgemv_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                          const int M, const int N, const double alpha,
                          const double *A, const int lda, const double *X, const int incX,
                          const double beta, double *Y, const int incY) {
    cblas_dgemv(Order, TransA, M, N, alpha, A, lda, X, incX, beta, Y, incY);
}

ACCEL_EXPORT void _eden_cblas_sger_nl(const enum CBLAS_ORDER Order, const int M, const int N,
                                      const float alpha, const float *X, const int incX,
                                      const float *Y, const int incY, float *A, const int lda)
    __asm("_cblas_sger$NEWLAPACK");
void _eden_cblas_sger_nl(const enum CBLAS_ORDER Order, const int M, const int N,
                         const float alpha, const float *X, const int incX,
                         const float *Y, const int incY, float *A, const int lda) {
    cblas_sger(Order, M, N, alpha, X, incX, Y, incY, A, lda);
}

ACCEL_EXPORT void _eden_cblas_dger_nl(const enum CBLAS_ORDER Order, const int M, const int N,
                                      const double alpha, const double *X, const int incX,
                                      const double *Y, const int incY, double *A, const int lda)
    __asm("_cblas_dger$NEWLAPACK");
void _eden_cblas_dger_nl(const enum CBLAS_ORDER Order, const int M, const int N,
                         const double alpha, const double *X, const int incX,
                         const double *Y, const int incY, double *A, const int lda) {
    cblas_dger(Order, M, N, alpha, X, incX, Y, incY, A, lda);
}

ACCEL_EXPORT void _eden_cblas_sgemm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                                       const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                                       const int K, const float alpha, const float *A, const int lda,
                                       const float *B, const int ldb, const float beta, float *C,
                                       const int ldc)
    __asm("_cblas_sgemm$NEWLAPACK");
void _eden_cblas_sgemm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                          const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                          const int K, const float alpha, const float *A, const int lda,
                          const float *B, const int ldb, const float beta, float *C,
                          const int ldc) {
    cblas_sgemm(Order, TransA, TransB, M, N, K, alpha, A, lda, B, ldb, beta, C, ldc);
}

ACCEL_EXPORT void _eden_cblas_dgemm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                                       const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                                       const int K, const double alpha, const double *A, const int lda,
                                       const double *B, const int ldb, const double beta, double *C,
                                       const int ldc)
    __asm("_cblas_dgemm$NEWLAPACK");
void _eden_cblas_dgemm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                          const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                          const int K, const double alpha, const double *A, const int lda,
                          const double *B, const int ldb, const double beta, double *C,
                          const int ldc) {
    cblas_dgemm(Order, TransA, TransB, M, N, K, alpha, A, lda, B, ldb, beta, C, ldc);
}

ACCEL_EXPORT void _eden_cblas_strsm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                                       const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                                       const enum CBLAS_DIAG Diag, const int M, const int N,
                                       const float alpha, const float *A, const int lda,
                                       float *B, const int ldb)
    __asm("_cblas_strsm$NEWLAPACK");
void _eden_cblas_strsm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                          const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                          const enum CBLAS_DIAG Diag, const int M, const int N,
                          const float alpha, const float *A, const int lda,
                          float *B, const int ldb) {
    cblas_strsm(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

ACCEL_EXPORT void _eden_cblas_dtrsm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                                       const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                                       const enum CBLAS_DIAG Diag, const int M, const int N,
                                       const double alpha, const double *A, const int lda,
                                       double *B, const int ldb)
    __asm("_cblas_dtrsm$NEWLAPACK");
void _eden_cblas_dtrsm_nl(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                          const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                          const enum CBLAS_DIAG Diag, const int M, const int N,
                          const double alpha, const double *A, const int lda,
                          double *B, const int ldb) {
    cblas_dtrsm(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

ACCEL_EXPORT void _eden_cblas_ssyrk_nl(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                                       const enum CBLAS_TRANSPOSE Trans, const int N, const int K,
                                       const float alpha, const float *A, const int lda,
                                       const float beta, float *C, const int ldc)
    __asm("_cblas_ssyrk$NEWLAPACK");
void _eden_cblas_ssyrk_nl(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                          const enum CBLAS_TRANSPOSE Trans, const int N, const int K,
                          const float alpha, const float *A, const int lda,
                          const float beta, float *C, const int ldc) {
    cblas_ssyrk(Order, Uplo, Trans, N, K, alpha, A, lda, beta, C, ldc);
}

ACCEL_EXPORT void _eden_cblas_dsyrk_nl(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                                       const enum CBLAS_TRANSPOSE Trans, const int N, const int K,
                                       const double alpha, const double *A, const int lda,
                                       const double beta, double *C, const int ldc)
    __asm("_cblas_dsyrk$NEWLAPACK");
void _eden_cblas_dsyrk_nl(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                          const enum CBLAS_TRANSPOSE Trans, const int N, const int K,
                          const double alpha, const double *A, const int lda,
                          const double beta, double *C, const int ldc) {
    cblas_dsyrk(Order, Uplo, Trans, N, K, alpha, A, lda, beta, C, ldc);
}
