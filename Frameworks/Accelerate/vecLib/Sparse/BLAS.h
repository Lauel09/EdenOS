/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __SPARSE_BLAS_H
#define __SPARSE_BLAS_H

#include <vecLib/cblas.h>
#include <vecLib/Sparse/Types.h>

#ifdef __cplusplus
extern "C" {
#endif

sparse_matrix_float  sparse_matrix_create_float(sparse_dimension M, sparse_dimension N);
sparse_matrix_double sparse_matrix_create_double(sparse_dimension M, sparse_dimension N);

sparse_status sparse_insert_entry_float(sparse_matrix_float A, float val,
                                        sparse_index i, sparse_index j);
sparse_status sparse_insert_entry_double(sparse_matrix_double A, double val,
                                         sparse_index i, sparse_index j);

sparse_status sparse_commit(void *A);
sparse_dimension sparse_get_matrix_number_of_rows(void *A);
sparse_dimension sparse_get_matrix_number_of_columns(void *A);

sparse_status sparse_matrix_vector_product_dense_float(enum CBLAS_TRANSPOSE transa,
                                                       float alpha,
                                                       sparse_matrix_float A,
                                                       const float * __restrict x,
                                                       sparse_stride incx,
                                                       float * __restrict y,
                                                       sparse_stride incy);
sparse_status sparse_matrix_vector_product_dense_double(enum CBLAS_TRANSPOSE transa,
                                                        double alpha,
                                                        sparse_matrix_double A,
                                                        const double * __restrict x,
                                                        sparse_stride incx,
                                                        double * __restrict y,
                                                        sparse_stride incy);

sparse_status sparse_matrix_product_dense_float(enum CBLAS_ORDER order,
                                                enum CBLAS_TRANSPOSE transa,
                                                sparse_dimension n,
                                                float alpha,
                                                sparse_matrix_float A,
                                                const float * __restrict B,
                                                sparse_dimension ldb,
                                                float * __restrict C,
                                                sparse_dimension ldc);
sparse_status sparse_matrix_product_dense_double(enum CBLAS_ORDER order,
                                                 enum CBLAS_TRANSPOSE transa,
                                                 sparse_dimension n,
                                                 double alpha,
                                                 sparse_matrix_double A,
                                                 const double * __restrict B,
                                                 sparse_dimension ldb,
                                                 double * __restrict C,
                                                 sparse_dimension ldc);

sparse_status sparse_matrix_destroy(void *A);

#ifdef __cplusplus
}
#endif

#endif /* __SPARSE_BLAS_H */
