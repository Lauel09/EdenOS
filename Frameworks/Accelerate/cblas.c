/* SPDX-License-Identifier: MPL-2.0 */
/* cblas: dense sgemm/dgemm for row- and column-major layouts with optional
   transposition of either input; plain C, no blocking. */
#include <Accelerate/cblas.h>

static inline float sval(const float *X, int ld, int rowMajor, int i, int j) {
    return rowMajor ? X[i * ld + j] : X[i + j * ld];
}

static inline double dval(const double *X, int ld, int rowMajor, int i, int j) {
    return rowMajor ? X[i * ld + j] : X[i + j * ld];
}

static void sgemm(int order, int transA, int transB, int M, int N, int K,
                  float alpha, const float *A, int lda, const float *B, int ldb,
                  float beta, float *C, int ldc) {
    int rm = order == CblasRowMajor;
    int ta = transA == CblasTrans || transA == CblasConjTrans;
    int tb = transB == CblasTrans || transB == CblasConjTrans;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            float acc = 0.0f;
            for (int k = 0; k < K; k++) {
                float a = ta ? sval(A, lda, rm, k, m) : sval(A, lda, rm, m, k);
                float b = tb ? sval(B, ldb, rm, n, k) : sval(B, ldb, rm, k, n);
                acc += a * b;
            }
            float *c = rm ? &C[m * ldc + n] : &C[m + n * ldc];
            *c = alpha * acc + beta * *c;
        }
    }
}

static void dgemm(int order, int transA, int transB, int M, int N, int K,
                  double alpha, const double *A, int lda, const double *B, int ldb,
                  double beta, double *C, int ldc) {
    int rm = order == CblasRowMajor;
    int ta = transA == CblasTrans || transA == CblasConjTrans;
    int tb = transB == CblasTrans || transB == CblasConjTrans;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            double acc = 0.0;
            for (int k = 0; k < K; k++) {
                double a = ta ? dval(A, lda, rm, k, m) : dval(A, lda, rm, m, k);
                double b = tb ? dval(B, ldb, rm, n, k) : dval(B, ldb, rm, k, n);
                acc += a * b;
            }
            double *c = rm ? &C[m * ldc + n] : &C[m + n * ldc];
            *c = alpha * acc + beta * *c;
        }
    }
}

void cblas_sgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                 const int K, const float alpha, const float *A, const int lda,
                 const float *B, const int ldb, const float beta, float *C,
                 const int ldc) {
    sgemm((int)Order, (int)TransA, (int)TransB, M, N, K, alpha, A, lda, B, ldb,
          beta, C, ldc);
}

void cblas_dgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const enum CBLAS_TRANSPOSE TransB, const int M, const int N,
                 const int K, const double alpha, const double *A, const int lda,
                 const double *B, const int ldb, const double beta, double *C,
                 const int ldc) {
    dgemm((int)Order, (int)TransA, (int)TransB, M, N, K, alpha, A, lda, B, ldb,
          beta, C, ldc);
}
