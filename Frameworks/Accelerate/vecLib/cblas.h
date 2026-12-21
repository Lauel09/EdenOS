/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_CBLAS_H__
#define __VECLIB_CBLAS_H__

#include <stddef.h>
#include <vecLib/lapack_version.h>
#include <vecLib/lapack_types.h>

#ifdef __cplusplus
extern "C" {
#endif

enum CBLAS_ORDER     { CblasRowMajor = 101, CblasColMajor = 102 };
enum CBLAS_TRANSPOSE { CblasNoTrans = 111, CblasTrans = 112, CblasConjTrans = 113 };
enum CBLAS_UPLO      { CblasUpper = 121, CblasLower = 122 };
enum CBLAS_DIAG      { CblasNonUnit = 131, CblasUnit = 132 };
enum CBLAS_SIDE      { CblasLeft = 141, CblasRight = 142 };

#ifndef CBLAS_INDEX
typedef size_t CBLAS_INDEX;
#endif

/* Level 1 BLAS */
void   cblas_saxpy(const __LAPACK_int N, const float alpha, const float *X, const __LAPACK_int incX, float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_saxpy);
void   cblas_daxpy(const __LAPACK_int N, const double alpha, const double *X, const __LAPACK_int incX, double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_daxpy);
void   cblas_caxpy(const __LAPACK_int N, const void *alpha, const void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_caxpy);
void   cblas_zaxpy(const __LAPACK_int N, const void *alpha, const void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_zaxpy);

float  cblas_sdot(const __LAPACK_int N, const float *X, const __LAPACK_int incX, const float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_sdot);
double cblas_ddot(const __LAPACK_int N, const double *X, const __LAPACK_int incX, const double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_ddot);
void   cblas_cdotu_sub(const __LAPACK_int N, const void *X, const __LAPACK_int incX, const void *Y, const __LAPACK_int incY, void *dotu) __LAPACK_ALIAS(cblas_cdotu_sub);
void   cblas_cdotc_sub(const __LAPACK_int N, const void *X, const __LAPACK_int incX, const void *Y, const __LAPACK_int incY, void *dotc) __LAPACK_ALIAS(cblas_cdotc_sub);
void   cblas_zdotu_sub(const __LAPACK_int N, const void *X, const __LAPACK_int incX, const void *Y, const __LAPACK_int incY, void *dotu) __LAPACK_ALIAS(cblas_zdotu_sub);
void   cblas_zdotc_sub(const __LAPACK_int N, const void *X, const __LAPACK_int incX, const void *Y, const __LAPACK_int incY, void *dotc) __LAPACK_ALIAS(cblas_zdotc_sub);

float  cblas_snrm2(const __LAPACK_int N, const float *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_snrm2);
double cblas_dnrm2(const __LAPACK_int N, const double *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_dnrm2);
float  cblas_scnrm2(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_scnrm2);
double cblas_dznrm2(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_dznrm2);

float  cblas_sasum(const __LAPACK_int N, const float *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_sasum);
double cblas_dasum(const __LAPACK_int N, const double *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_dasum);
float  cblas_scasum(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_scasum);
double cblas_dzasum(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_dzasum);

void   cblas_sscal(const __LAPACK_int N, const float alpha, float *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_sscal);
void   cblas_dscal(const __LAPACK_int N, const double alpha, double *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_dscal);
void   cblas_cscal(const __LAPACK_int N, const void *alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_cscal);
void   cblas_zscal(const __LAPACK_int N, const void *alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_zscal);
void   cblas_csscal(const __LAPACK_int N, const float alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_csscal);
void   cblas_zdscal(const __LAPACK_int N, const double alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_zdscal);

void   cblas_scopy(const __LAPACK_int N, const float *X, const __LAPACK_int incX, float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_scopy);
void   cblas_dcopy(const __LAPACK_int N, const double *X, const __LAPACK_int incX, double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_dcopy);
void   cblas_ccopy(const __LAPACK_int N, const void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_ccopy);
void   cblas_zcopy(const __LAPACK_int N, const void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_zcopy);

void   cblas_sswap(const __LAPACK_int N, float *X, const __LAPACK_int incX, float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_sswap);
void   cblas_dswap(const __LAPACK_int N, double *X, const __LAPACK_int incX, double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_dswap);
void   cblas_cswap(const __LAPACK_int N, void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_cswap);
void   cblas_zswap(const __LAPACK_int N, void *X, const __LAPACK_int incX, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_zswap);

__LAPACK_int cblas_isamax(const __LAPACK_int N, const float *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_isamax);
__LAPACK_int cblas_idamax(const __LAPACK_int N, const double *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_idamax);
__LAPACK_int cblas_icamax(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_icamax);
__LAPACK_int cblas_izamax(const __LAPACK_int N, const void *X, const __LAPACK_int incX) __LAPACK_ALIAS(cblas_izamax);

/* Level 2 BLAS */
void cblas_sgemv(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const __LAPACK_int M, const __LAPACK_int N, const float alpha,
                 const float *A, const __LAPACK_int lda, const float *X, const __LAPACK_int incX,
                 const float beta, float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_sgemv);
void cblas_dgemv(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const __LAPACK_int M, const __LAPACK_int N, const double alpha,
                 const double *A, const __LAPACK_int lda, const double *X, const __LAPACK_int incX,
                 const double beta, double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_dgemv);
void cblas_cgemv(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const __LAPACK_int M, const __LAPACK_int N, const void *alpha,
                 const void *A, const __LAPACK_int lda, const void *X, const __LAPACK_int incX,
                 const void *beta, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_cgemv);
void cblas_zgemv(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const __LAPACK_int M, const __LAPACK_int N, const void *alpha,
                 const void *A, const __LAPACK_int lda, const void *X, const __LAPACK_int incX,
                 const void *beta, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(cblas_zgemv);

void cblas_sger(const enum CBLAS_ORDER Order, const __LAPACK_int M, const __LAPACK_int N,
                const float alpha, const float *X, const __LAPACK_int incX,
                const float *Y, const __LAPACK_int incY, float *A, const __LAPACK_int lda) __LAPACK_ALIAS(cblas_sger);
void cblas_dger(const enum CBLAS_ORDER Order, const __LAPACK_int M, const __LAPACK_int N,
                const double alpha, const double *X, const __LAPACK_int incX,
                const double *Y, const __LAPACK_int incY, double *A, const __LAPACK_int lda) __LAPACK_ALIAS(cblas_dger);

/* Level 3 BLAS */
void cblas_sgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const __LAPACK_int M, const __LAPACK_int N,
                 const __LAPACK_int K, const float alpha, const float *A, const __LAPACK_int lda,
                 const float *B, const __LAPACK_int ldb, const float beta, float *C,
                 const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_sgemm);
void cblas_dgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const __LAPACK_int M, const __LAPACK_int N,
                 const __LAPACK_int K, const double alpha, const double *A, const __LAPACK_int lda,
                 const double *B, const __LAPACK_int ldb, const double beta, double *C,
                 const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_dgemm);
void cblas_cgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const __LAPACK_int M, const __LAPACK_int N,
                 const __LAPACK_int K, const void *alpha, const void *A, const __LAPACK_int lda,
                 const void *B, const __LAPACK_int ldb, const void *beta, void *C,
                 const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_cgemm);
void cblas_zgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const __LAPACK_int M, const __LAPACK_int N,
                 const __LAPACK_int K, const void *alpha, const void *A, const __LAPACK_int lda,
                 const void *B, const __LAPACK_int ldb, const void *beta, void *C,
                 const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_zgemm);

void cblas_strsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                 const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_DIAG Diag, const __LAPACK_int M, const __LAPACK_int N,
                 const float alpha, const float *A, const __LAPACK_int lda,
                 float *B, const __LAPACK_int ldb) __LAPACK_ALIAS(cblas_strsm);
void cblas_dtrsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side,
                 const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_DIAG Diag, const __LAPACK_int M, const __LAPACK_int N,
                 const double alpha, const double *A, const __LAPACK_int lda,
                 double *B, const __LAPACK_int ldb) __LAPACK_ALIAS(cblas_dtrsm);

void cblas_ssyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                 const enum CBLAS_TRANSPOSE Trans, const __LAPACK_int N, const __LAPACK_int K,
                 const float alpha, const float *A, const __LAPACK_int lda,
                 const float beta, float *C, const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_ssyrk);
void cblas_dsyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                 const enum CBLAS_TRANSPOSE Trans, const __LAPACK_int N, const __LAPACK_int K,
                 const double alpha, const double *A, const __LAPACK_int lda,
                 const double beta, double *C, const __LAPACK_int ldc) __LAPACK_ALIAS(cblas_dsyrk);

/* Apple BLAS extensions */
void appleblas_sgeadd(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE transA,
                      const enum CBLAS_TRANSPOSE transB, const __LAPACK_int M, const __LAPACK_int N,
                      const float alpha, const float *A, const __LAPACK_int lda,
                      const float beta, const float *B, const __LAPACK_int ldb,
                      float *C, const __LAPACK_int ldc) __LAPACK_ALIAS(appleblas_sgeadd);
void appleblas_dgeadd(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE transA,
                      const enum CBLAS_TRANSPOSE transB, const __LAPACK_int M, const __LAPACK_int N,
                      const double alpha, const double *A, const __LAPACK_int lda,
                      const double beta, const double *B, const __LAPACK_int ldb,
                      double *C, const __LAPACK_int ldc) __LAPACK_ALIAS(appleblas_dgeadd);

void catlas_saxpby(const __LAPACK_int N, const float alpha, const float *X, const __LAPACK_int incX,
                   const float beta, float *Y, const __LAPACK_int incY) __LAPACK_ALIAS(catlas_saxpby);
void catlas_daxpby(const __LAPACK_int N, const double alpha, const double *X, const __LAPACK_int incX,
                   const double beta, double *Y, const __LAPACK_int incY) __LAPACK_ALIAS(catlas_daxpby);
void catlas_caxpby(const __LAPACK_int N, const void *alpha, const void *X, const __LAPACK_int incX,
                   const void *beta, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(catlas_caxpby);
void catlas_zaxpby(const __LAPACK_int N, const void *alpha, const void *X, const __LAPACK_int incX,
                   const void *beta, void *Y, const __LAPACK_int incY) __LAPACK_ALIAS(catlas_zaxpby);
void catlas_sset(const __LAPACK_int N, const float alpha, float *X, const __LAPACK_int incX) __LAPACK_ALIAS(catlas_sset);
void catlas_dset(const __LAPACK_int N, const double alpha, double *X, const __LAPACK_int incX) __LAPACK_ALIAS(catlas_dset);
void catlas_cset(const __LAPACK_int N, const void *alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(catlas_cset);
void catlas_zset(const __LAPACK_int N, const void *alpha, void *X, const __LAPACK_int incX) __LAPACK_ALIAS(catlas_zset);

/* Fortran BLAS complex dot (f2c hidden-pointer return ABI) */
void cdotc_(__LAPACK_float_complex *ret_val, const __LAPACK_int *N,
            const __LAPACK_float_complex *X, const __LAPACK_int *INCX,
            const __LAPACK_float_complex *Y, const __LAPACK_int *INCY) __LAPACK_ALIAS(cdotc);
void zdotc_(__LAPACK_double_complex *ret_val, const __LAPACK_int *N,
            const __LAPACK_double_complex *X, const __LAPACK_int *INCX,
            const __LAPACK_double_complex *Y, const __LAPACK_int *INCY) __LAPACK_ALIAS(zdotc);
void cdotu_(__LAPACK_float_complex *ret_val, const __LAPACK_int *N,
            const __LAPACK_float_complex *X, const __LAPACK_int *INCX,
            const __LAPACK_float_complex *Y, const __LAPACK_int *INCY) __LAPACK_ALIAS(cdotu);
void zdotu_(__LAPACK_double_complex *ret_val, const __LAPACK_int *N,
            const __LAPACK_double_complex *X, const __LAPACK_int *INCX,
            const __LAPACK_double_complex *Y, const __LAPACK_int *INCY) __LAPACK_ALIAS(zdotu);

/* Fortran BLAS GEMM */
void sgemm_(const char *TRANSA, const char *TRANSB,
            const __LAPACK_int *M, const __LAPACK_int *N, const __LAPACK_int *K,
            const float *ALPHA, const float *A, const __LAPACK_int *LDA,
            const float *B, const __LAPACK_int *LDB,
            const float *BETA, float *C, const __LAPACK_int *LDC) __LAPACK_ALIAS(sgemm);
void dgemm_(const char *TRANSA, const char *TRANSB,
            const __LAPACK_int *M, const __LAPACK_int *N, const __LAPACK_int *K,
            const double *ALPHA, const double *A, const __LAPACK_int *LDA,
            const double *B, const __LAPACK_int *LDB,
            const double *BETA, double *C, const __LAPACK_int *LDC) __LAPACK_ALIAS(dgemm);
void cgemm_(const char *TRANSA, const char *TRANSB,
            const __LAPACK_int *M, const __LAPACK_int *N, const __LAPACK_int *K,
            const __LAPACK_float_complex *ALPHA, const __LAPACK_float_complex *A, const __LAPACK_int *LDA,
            const __LAPACK_float_complex *B, const __LAPACK_int *LDB,
            const __LAPACK_float_complex *BETA, __LAPACK_float_complex *C, const __LAPACK_int *LDC) __LAPACK_ALIAS(cgemm);
void zgemm_(const char *TRANSA, const char *TRANSB,
            const __LAPACK_int *M, const __LAPACK_int *N, const __LAPACK_int *K,
            const __LAPACK_double_complex *ALPHA, const __LAPACK_double_complex *A, const __LAPACK_int *LDA,
            const __LAPACK_double_complex *B, const __LAPACK_int *LDB,
            const __LAPACK_double_complex *BETA, __LAPACK_double_complex *C, const __LAPACK_int *LDC) __LAPACK_ALIAS(zgemm);

#ifdef __cplusplus
}
#endif

#endif /* __VECLIB_CBLAS_H__ */
