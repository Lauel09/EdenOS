/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_LAPACK_H__
#define __VECLIB_LAPACK_H__

#include <vecLib/lapack_version.h>
#include <vecLib/lapack_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* LU factorization & solve */
void dgetrf_(const __LAPACK_int *m, const __LAPACK_int *n, double *a,
             const __LAPACK_int *lda, __LAPACK_int *ipiv, __LAPACK_int *info) __LAPACK_ALIAS(dgetrf);
void dgetrs_(const char *trans, const __LAPACK_int *n, const __LAPACK_int *nrhs,
             const double *a, const __LAPACK_int *lda, const __LAPACK_int *ipiv,
             double *b, const __LAPACK_int *ldb, __LAPACK_int *info) __LAPACK_ALIAS(dgetrs);
void sgetrf_(const __LAPACK_int *m, const __LAPACK_int *n, float *a,
             const __LAPACK_int *lda, __LAPACK_int *ipiv, __LAPACK_int *info) __LAPACK_ALIAS(sgetrf);
void sgetrs_(const char *trans, const __LAPACK_int *n, const __LAPACK_int *nrhs,
             const float *a, const __LAPACK_int *lda, const __LAPACK_int *ipiv,
             float *b, const __LAPACK_int *ldb, __LAPACK_int *info) __LAPACK_ALIAS(sgetrs);
void zgetrf_(const __LAPACK_int *m, const __LAPACK_int *n, __LAPACK_double_complex *a,
             const __LAPACK_int *lda, __LAPACK_int *ipiv, __LAPACK_int *info) __LAPACK_ALIAS(zgetrf);
void zgetrs_(const char *trans, const __LAPACK_int *n, const __LAPACK_int *nrhs,
             const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_int *ipiv,
             __LAPACK_double_complex *b, const __LAPACK_int *ldb, __LAPACK_int *info) __LAPACK_ALIAS(zgetrs);

/* Cholesky factorization */
void dpotrf_(const char *uplo, const __LAPACK_int *n, double *a,
             const __LAPACK_int *lda, __LAPACK_int *info) __LAPACK_ALIAS(dpotrf);
void spotrf_(const char *uplo, const __LAPACK_int *n, float *a,
             const __LAPACK_int *lda, __LAPACK_int *info) __LAPACK_ALIAS(spotrf);

/* SVD (divide-and-conquer and standard) */
void dgesdd_(const char *jobz, const __LAPACK_int *m, const __LAPACK_int *n,
             double *a, const __LAPACK_int *lda, double *s,
             double *u, const __LAPACK_int *ldu, double *vt, const __LAPACK_int *ldvt,
             double *work, const __LAPACK_int *lwork, __LAPACK_int *iwork,
             __LAPACK_int *info) __LAPACK_ALIAS(dgesdd);
void sgesdd_(const char *jobz, const __LAPACK_int *m, const __LAPACK_int *n,
             float *a, const __LAPACK_int *lda, float *s,
             float *u, const __LAPACK_int *ldu, float *vt, const __LAPACK_int *ldvt,
             float *work, const __LAPACK_int *lwork, __LAPACK_int *iwork,
             __LAPACK_int *info) __LAPACK_ALIAS(sgesdd);
void dgesvd_(const char *jobu, const char *jobvt, const __LAPACK_int *m, const __LAPACK_int *n,
             double *a, const __LAPACK_int *lda, double *s,
             double *u, const __LAPACK_int *ldu, double *vt, const __LAPACK_int *ldvt,
             double *work, const __LAPACK_int *lwork, __LAPACK_int *info) __LAPACK_ALIAS(dgesvd);

/* Symmetric eigensolver */
void dsyevd_(const char *jobz, const char *uplo, const __LAPACK_int *n,
             double *a, const __LAPACK_int *lda, double *w,
             double *work, const __LAPACK_int *lwork,
             __LAPACK_int *iwork, const __LAPACK_int *liwork,
             __LAPACK_int *info) __LAPACK_ALIAS(dsyevd);
void ssyevd_(const char *jobz, const char *uplo, const __LAPACK_int *n,
             float *a, const __LAPACK_int *lda, float *w,
             float *work, const __LAPACK_int *lwork,
             __LAPACK_int *iwork, const __LAPACK_int *liwork,
             __LAPACK_int *info) __LAPACK_ALIAS(ssyevd);

/* QR factorization */
void dgeqrf_(const __LAPACK_int *m, const __LAPACK_int *n, double *a,
             const __LAPACK_int *lda, double *tau,
             double *work, const __LAPACK_int *lwork, __LAPACK_int *info) __LAPACK_ALIAS(dgeqrf);
void sgeqrf_(const __LAPACK_int *m, const __LAPACK_int *n, float *a,
             const __LAPACK_int *lda, float *tau,
             float *work, const __LAPACK_int *lwork, __LAPACK_int *info) __LAPACK_ALIAS(sgeqrf);
void dorgqr_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *k,
             double *a, const __LAPACK_int *lda, const double *tau,
             double *work, const __LAPACK_int *lwork, __LAPACK_int *info) __LAPACK_ALIAS(dorgqr);

/* Linear least squares */
void dgels_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n,
            const __LAPACK_int *nrhs, double *a, const __LAPACK_int *lda,
            double *b, const __LAPACK_int *ldb,
            double *work, const __LAPACK_int *lwork, __LAPACK_int *info) __LAPACK_ALIAS(dgels);
void dgelsd_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *nrhs,
             double *a, const __LAPACK_int *lda, double *b, const __LAPACK_int *ldb,
             double *s, const double *rcond, __LAPACK_int *rank,
             double *work, const __LAPACK_int *lwork, __LAPACK_int *iwork,
             __LAPACK_int *info) __LAPACK_ALIAS(dgelsd);

#ifdef __cplusplus
}
#endif

#endif /* __VECLIB_LAPACK_H__ */
