/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libSparseBLAS/SparseBLAS.cpp -- Apple libSparseBLAS.dylib backed by
 * Eigen 3.4.0 (MPL-2.0). Compiled with -DEIGEN_MPL2_ONLY -fvisibility=hidden.
 */

#ifndef EIGEN_MPL2_ONLY
#define EIGEN_MPL2_ONLY
#endif

#include <vecLib/Sparse/BLAS.h>
#include <Eigen/SparseCore>

#include <vector>

#define SPARSEBLAS_EXPORT __attribute__((visibility("default")))

namespace {

enum SparseElemKind {
    SP_KIND_FLOAT  = 1,
    SP_KIND_DOUBLE = 2
};

struct SparseMatrixHeader {
    SparseElemKind kind;
    sparse_dimension rows;
    sparse_dimension cols;
    bool committed;
};

template <typename Scalar>
struct SparseMatrixImpl {
    SparseMatrixHeader hdr;
    std::vector<Eigen::Triplet<Scalar>> pending;
    Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int> mat;

    SparseMatrixImpl(SparseElemKind k, sparse_dimension m, sparse_dimension n)
        : mat((int)m, (int)n) {
        hdr.kind = k;
        hdr.rows = m;
        hdr.cols = n;
        hdr.committed = false;
    }

    void ensure_committed() {
        if (!hdr.committed) {
            mat.setFromTriplets(pending.begin(), pending.end());
            mat.makeCompressed();
            pending.clear();
            hdr.committed = true;
        }
    }
};

template <typename Scalar>
sparse_status spmv_dense(enum CBLAS_TRANSPOSE transa, Scalar alpha,
                         SparseMatrixImpl<Scalar> *A,
                         const Scalar *x, sparse_stride incx,
                         Scalar *y, sparse_stride incy) {
    if (!A || !x || !y) return SPARSE_ILLEGAL_PARAMETER;
    A->ensure_committed();
    bool trans = (transa == CblasTrans || transa == CblasConjTrans);
    int in_len  = trans ? (int)A->hdr.rows : (int)A->hdr.cols;
    int out_len = trans ? (int)A->hdr.cols : (int)A->hdr.rows;

    Eigen::Matrix<Scalar, Eigen::Dynamic, 1> vx(in_len);
    for (int i = 0; i < in_len; i++) vx(i) = x[(sparse_stride)i * incx];

    Eigen::Matrix<Scalar, Eigen::Dynamic, 1> vy(out_len);
    if (trans) vy = alpha * (A->mat.transpose() * vx);
    else       vy = alpha * (A->mat * vx);

    for (int i = 0; i < out_len; i++) y[(sparse_stride)i * incy] += vy(i);
    return SPARSE_SUCCESS;
}

template <typename Scalar>
sparse_status spmm_dense(enum CBLAS_ORDER order, enum CBLAS_TRANSPOSE transa,
                         sparse_dimension n, Scalar alpha,
                         SparseMatrixImpl<Scalar> *A,
                         const Scalar *B, sparse_dimension ldb,
                         Scalar *C, sparse_dimension ldc) {
    if (!A || !B || !C) return SPARSE_ILLEGAL_PARAMETER;
    A->ensure_committed();
    bool trans = (transa == CblasTrans || transa == CblasConjTrans);
    int k = trans ? (int)A->hdr.rows : (int)A->hdr.cols;
    int m = trans ? (int)A->hdr.cols : (int)A->hdr.rows;
    int cols = (int)n;

    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> mB(k, cols);
    if (order == CblasRowMajor) {
        for (int i = 0; i < k; i++)
            for (int j = 0; j < cols; j++)
                mB(i, j) = B[(size_t)i * ldb + (size_t)j];
    } else {
        for (int j = 0; j < cols; j++)
            for (int i = 0; i < k; i++)
                mB(i, j) = B[(size_t)j * ldb + (size_t)i];
    }

    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> mC(m, cols);
    if (trans) mC = alpha * (A->mat.transpose() * mB);
    else       mC = alpha * (A->mat * mB);

    if (order == CblasRowMajor) {
        for (int i = 0; i < m; i++)
            for (int j = 0; j < cols; j++)
                C[(size_t)i * ldc + (size_t)j] += mC(i, j);
    } else {
        for (int j = 0; j < cols; j++)
            for (int i = 0; i < m; i++)
                C[(size_t)j * ldc + (size_t)i] += mC(i, j);
    }
    return SPARSE_SUCCESS;
}

} /* anonymous namespace */

extern "C" {

SPARSEBLAS_EXPORT sparse_matrix_float sparse_matrix_create_float(sparse_dimension M, sparse_dimension N) {
    if (M == 0 || N == 0) return nullptr;
    return reinterpret_cast<sparse_matrix_float>(new SparseMatrixImpl<float>(SP_KIND_FLOAT, M, N));
}

SPARSEBLAS_EXPORT sparse_matrix_double sparse_matrix_create_double(sparse_dimension M, sparse_dimension N) {
    if (M == 0 || N == 0) return nullptr;
    return reinterpret_cast<sparse_matrix_double>(new SparseMatrixImpl<double>(SP_KIND_DOUBLE, M, N));
}

SPARSEBLAS_EXPORT sparse_status sparse_insert_entry_float(sparse_matrix_float A, float val,
                                                          sparse_index i, sparse_index j) {
    if (!A) return SPARSE_ILLEGAL_PARAMETER;
    auto *m = reinterpret_cast<SparseMatrixImpl<float> *>(A);
    if (i < 0 || j < 0 || (sparse_dimension)i >= m->hdr.rows || (sparse_dimension)j >= m->hdr.cols)
        return SPARSE_ILLEGAL_PARAMETER;
    m->pending.emplace_back((int)i, (int)j, val);
    m->hdr.committed = false;
    return SPARSE_SUCCESS;
}

SPARSEBLAS_EXPORT sparse_status sparse_insert_entry_double(sparse_matrix_double A, double val,
                                                           sparse_index i, sparse_index j) {
    if (!A) return SPARSE_ILLEGAL_PARAMETER;
    auto *m = reinterpret_cast<SparseMatrixImpl<double> *>(A);
    if (i < 0 || j < 0 || (sparse_dimension)i >= m->hdr.rows || (sparse_dimension)j >= m->hdr.cols)
        return SPARSE_ILLEGAL_PARAMETER;
    m->pending.emplace_back((int)i, (int)j, val);
    m->hdr.committed = false;
    return SPARSE_SUCCESS;
}

SPARSEBLAS_EXPORT sparse_status sparse_commit(void *A) {
    if (!A) return SPARSE_ILLEGAL_PARAMETER;
    auto *hdr = static_cast<SparseMatrixHeader *>(A);
    if (hdr->kind == SP_KIND_FLOAT)
        static_cast<SparseMatrixImpl<float> *>(A)->ensure_committed();
    else if (hdr->kind == SP_KIND_DOUBLE)
        static_cast<SparseMatrixImpl<double> *>(A)->ensure_committed();
    else
        return SPARSE_ILLEGAL_PARAMETER;
    return SPARSE_SUCCESS;
}

SPARSEBLAS_EXPORT sparse_dimension sparse_get_matrix_number_of_rows(void *A) {
    return A ? static_cast<SparseMatrixHeader *>(A)->rows : 0;
}

SPARSEBLAS_EXPORT sparse_dimension sparse_get_matrix_number_of_columns(void *A) {
    return A ? static_cast<SparseMatrixHeader *>(A)->cols : 0;
}

SPARSEBLAS_EXPORT sparse_status sparse_matrix_vector_product_dense_float(
    enum CBLAS_TRANSPOSE transa, float alpha, sparse_matrix_float A,
    const float * __restrict x, sparse_stride incx, float * __restrict y, sparse_stride incy) {
    return spmv_dense<float>(transa, alpha, reinterpret_cast<SparseMatrixImpl<float> *>(A), x, incx, y, incy);
}

SPARSEBLAS_EXPORT sparse_status sparse_matrix_vector_product_dense_double(
    enum CBLAS_TRANSPOSE transa, double alpha, sparse_matrix_double A,
    const double * __restrict x, sparse_stride incx, double * __restrict y, sparse_stride incy) {
    return spmv_dense<double>(transa, alpha, reinterpret_cast<SparseMatrixImpl<double> *>(A), x, incx, y, incy);
}

SPARSEBLAS_EXPORT sparse_status sparse_matrix_product_dense_float(
    enum CBLAS_ORDER order, enum CBLAS_TRANSPOSE transa, sparse_dimension n, float alpha,
    sparse_matrix_float A, const float * __restrict B, sparse_dimension ldb,
    float * __restrict C, sparse_dimension ldc) {
    return spmm_dense<float>(order, transa, n, alpha, reinterpret_cast<SparseMatrixImpl<float> *>(A), B, ldb, C, ldc);
}

SPARSEBLAS_EXPORT sparse_status sparse_matrix_product_dense_double(
    enum CBLAS_ORDER order, enum CBLAS_TRANSPOSE transa, sparse_dimension n, double alpha,
    sparse_matrix_double A, const double * __restrict B, sparse_dimension ldb,
    double * __restrict C, sparse_dimension ldc) {
    return spmm_dense<double>(order, transa, n, alpha, reinterpret_cast<SparseMatrixImpl<double> *>(A), B, ldb, C, ldc);
}

SPARSEBLAS_EXPORT sparse_status sparse_matrix_destroy(void *A) {
    if (!A) return SPARSE_SUCCESS;
    auto *hdr = static_cast<SparseMatrixHeader *>(A);
    if (hdr->kind == SP_KIND_FLOAT)
        delete static_cast<SparseMatrixImpl<float> *>(A);
    else if (hdr->kind == SP_KIND_DOUBLE)
        delete static_cast<SparseMatrixImpl<double> *>(A);
    else
        return SPARSE_ILLEGAL_PARAMETER;
    return SPARSE_SUCCESS;
}

} /* extern "C" */
