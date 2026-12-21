/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libSparse/Sparse.cpp -- Apple libSparse.dylib backed by Eigen 3.4.0 (MPL-2.0).
 * Compiled with -DEIGEN_MPL2_ONLY -fvisibility=hidden.
 */

#ifndef EIGEN_MPL2_ONLY
#define EIGEN_MPL2_ONLY
#endif

#include <vecLib/Sparse/Solve.h>

#include <Eigen/SparseCore>
#include <Eigen/SparseCholesky>
#include <Eigen/SparseLU>
#include <Eigen/SparseQR>
#include <Eigen/OrderingMethods>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#define SPARSE_EXPORT __attribute__((visibility("default")))

namespace {

template <typename Scalar, typename SparseMatT>
Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>
to_eigen_sparse(const SparseMatT &M) {
    int rows = M.structure.rowCount;
    int cols = M.structure.columnCount;
    int bsz  = M.structure.blockSize ? (int)M.structure.blockSize : 1;
    int erows = rows * bsz;
    int ecols = cols * bsz;

    std::vector<Eigen::Triplet<Scalar>> trips;
    if (M.structure.columnStarts && M.structure.rowIndices && M.data) {
        long nnz_blocks = M.structure.columnStarts[cols];
        trips.reserve((size_t)(nnz_blocks > 0 ? nnz_blocks * bsz * bsz * 2 : 0));
        bool is_sym = (M.structure.attributes.kind == SparseSymmetric);
        bool upper  = (M.structure.attributes.triangle == SparseUpperTriangle);

        for (int c = 0; c < cols; c++) {
            long start = M.structure.columnStarts[c];
            long end   = M.structure.columnStarts[c + 1];
            for (long p = start; p < end; p++) {
                int r = M.structure.rowIndices[p];
                for (int bc = 0; bc < bsz; bc++) {
                    for (int br = 0; br < bsz; br++) {
                        Scalar v = M.data[p * bsz * bsz + bc * bsz + br];
                        int rr = r * bsz + br;
                        int cc = c * bsz + bc;
                        if (is_sym) {
                            if (upper && rr > cc) continue;
                            if (!upper && rr < cc) continue;
                            trips.emplace_back(rr, cc, v);
                            if (rr != cc) trips.emplace_back(cc, rr, v);
                        } else {
                            trips.emplace_back(rr, cc, v);
                        }
                    }
                }
            }
        }
    }

    Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int> mat(erows, ecols);
    mat.setFromTriplets(trips.begin(), trips.end());
    if (M.structure.attributes.transpose) {
        Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int> mt = mat.transpose();
        mt.makeCompressed();
        return mt;
    }
    mat.makeCompressed();
    return mat;
}

template <typename Scalar, typename SparseMatT>
SparseMatT convert_from_coord_impl(int m, int n, long nBlock, uint8_t blockSize,
                                   SparseAttributes_t attributes,
                                   const int *row, const int *col, const Scalar *val,
                                   char *storage) {
    SparseMatT res;
    std::memset(&res, 0, sizeof(res));
    if (m <= 0 || n <= 0 || nBlock < 0 || blockSize == 0 || !row || !col || !val) {
        return res;
    }

    /* Build CSC via Eigen (sums duplicates and sorts rows per column) */
    int bsz = (int)blockSize;
    std::vector<Eigen::Triplet<Scalar>> trips;
    trips.reserve((size_t)nBlock * (size_t)bsz * (size_t)bsz);
    bool is_sym = (attributes.kind == SparseSymmetric);
    bool upper  = (attributes.triangle == SparseUpperTriangle);

    for (long k = 0; k < nBlock; k++) {
        int r = row[k];
        int c = col[k];
        if (r < 0 || r >= m || c < 0 || c >= n) continue;
        if (is_sym) {
            if (upper && r > c) { int t = r; r = c; c = t; }
            if (!upper && r < c) { int t = r; r = c; c = t; }
        }
        for (int bc = 0; bc < bsz; bc++) {
            for (int br = 0; br < bsz; br++) {
                Scalar v = val[k * bsz * bsz + bc * bsz + br];
                trips.emplace_back(r * bsz + br, c * bsz + bc, v);
            }
        }
    }

    Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int> mat(m * bsz, n * bsz);
    mat.setFromTriplets(trips.begin(), trips.end());
    mat.makeCompressed();

    int cols = n * bsz;
    long nnz = (long)mat.nonZeros();
    size_t nnz_alloc = (size_t)(nnz > 0 ? nnz : 1);
    size_t sz_cols = ((size_t)(cols + 1) * sizeof(long) + 7U) & ~(size_t)7U;
    size_t sz_data = (nnz_alloc * sizeof(Scalar) + 7U) & ~(size_t)7U;
    size_t sz_rows = (nnz_alloc * sizeof(int) + 7U) & ~(size_t)7U;

    /*
     * Apple's inline SparseConvertFromCoordinate() pre-allocates `storage` and
     * overwrites result.structure.columnStarts = (long *)storage on return.
     * Write directly into `storage` whenever non-NULL (guaranteed sufficient
     * for blockSize==1: 28 + (n+1)*sizeof(long) + nBlock*(sizeof(int)+sizeof(Scalar))).
     */
    char *slab = nullptr;
    bool owned = false;
    if (storage && bsz == 1) {
        slab = storage;
    } else {
        slab = (char *)std::malloc(sz_cols + sz_data + sz_rows);
        if (!slab) return res;
        owned = true;
    }
    long   *colStarts = (long *)slab;
    Scalar *data      = (Scalar *)(slab + sz_cols);
    int    *rowIdx    = (int *)(slab + sz_cols + sz_data);

    for (int c = 0; c <= cols; c++) colStarts[c] = (long)mat.outerIndexPtr()[c];
    for (long i = 0; i < nnz; i++) {
        rowIdx[i] = mat.innerIndexPtr()[i];
        data[i]   = mat.valuePtr()[i];
    }

    res.structure.rowCount     = m * bsz;
    res.structure.columnCount  = n * bsz;
    res.structure.columnStarts = colStarts;
    res.structure.rowIndices   = rowIdx;
    res.structure.attributes   = attributes;
    if (owned) res.structure.attributes._allocatedBySparse = true;
    res.structure.blockSize    = 1;
    res.data                   = data;
    return res;
}

template <typename Scalar>
struct NumericFactorHandle {
    SparseFactorization_t type;
    int rows;
    int cols;
    bool transpose;

    Eigen::SimplicialLLT<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>>  *llt  = nullptr;
    Eigen::SimplicialLDLT<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>> *ldlt = nullptr;
    Eigen::SparseQR<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>,
                    Eigen::COLAMDOrdering<int>>                              *qr   = nullptr;
    Eigen::SparseLU<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>,
                    Eigen::COLAMDOrdering<int>>                              *lu   = nullptr;

    ~NumericFactorHandle() {
        delete llt;
        delete ldlt;
        delete qr;
        delete lu;
    }
};

template <typename Scalar, typename SparseMatT, typename OpaqueT>
OpaqueT factor_impl(SparseFactorization_t factorType, const SparseMatT *Matrix) {
    OpaqueT out;
    std::memset(&out, 0, sizeof(out));
    if (!Matrix) {
        out.status = SparseParameterError;
        return out;
    }

    auto A = to_eigen_sparse<Scalar>(*Matrix);
    auto *h = new NumericFactorHandle<Scalar>();
    h->type      = factorType;
    h->rows      = (int)A.rows();
    h->cols      = (int)A.cols();
    h->transpose = Matrix->structure.attributes.transpose;

    Eigen::ComputationInfo info = Eigen::Success;

    if (factorType == SparseFactorizationCholesky) {
        h->llt = new Eigen::SimplicialLLT<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>>();
        h->llt->compute(A);
        info = h->llt->info();
    } else if (factorType == SparseFactorizationLDLT ||
               factorType == SparseFactorizationLDLTUnpivoted ||
               factorType == SparseFactorizationLDLTSBK ||
               factorType == SparseFactorizationLDLTTPP) {
        h->ldlt = new Eigen::SimplicialLDLT<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>>();
        h->ldlt->compute(A);
        info = h->ldlt->info();
    } else if (factorType == SparseFactorizationQR ||
               factorType == SparseFactorizationCholeskyAtA) {
        h->qr = new Eigen::SparseQR<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>,
                                    Eigen::COLAMDOrdering<int>>();
        h->qr->compute(A);
        info = h->qr->info();
    } else {
        h->lu = new Eigen::SparseLU<Eigen::SparseMatrix<Scalar, Eigen::ColMajor, int>,
                                    Eigen::COLAMDOrdering<int>>();
        h->lu->compute(A);
        info = h->lu->info();
    }

    if (info != Eigen::Success) {
        delete h;
        out.status = SparseFactorizationFailed;
        return out;
    }

    out.status = SparseStatusOK;
    out.attributes = Matrix->structure.attributes;
    out.symbolicFactorization.status      = SparseStatusOK;
    out.symbolicFactorization.rowCount    = h->rows;
    out.symbolicFactorization.columnCount = h->cols;
    out.symbolicFactorization.attributes  = Matrix->structure.attributes;
    out.symbolicFactorization.blockSize     = 1;
    out.symbolicFactorization.type          = factorType;
    out.symbolicFactorization.factorization = h;
    out.numericFactorization                = h;
    out.solveWorkspaceRequiredStatic        = 64;
    out.solveWorkspaceRequiredPerRHS        = 0;
    return out;
}

template <typename Scalar, typename OpaqueT, typename DenseMatT>
void solve_impl(const OpaqueT *Factored, const DenseMatT *RHS, const DenseMatT *Soln) {
    if (!Factored || !Factored->numericFactorization || !Soln || !Soln->data)
        return;
    if (!RHS) RHS = Soln;
    if (!RHS->data) return;
    auto *h = static_cast<NumericFactorHandle<Scalar> *>(Factored->numericFactorization);
    int nrhs = RHS->columnCount;
    int m = RHS->rowCount;
    int n = Soln->rowCount;

    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> B(m, nrhs);
    for (int j = 0; j < nrhs; j++) {
        for (int i = 0; i < m; i++) {
            B(i, j) = RHS->data[j * RHS->columnStride + i];
        }
    }

    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> X;
    if (h->llt)       X = h->llt->solve(B);
    else if (h->ldlt) X = h->ldlt->solve(B);
    else if (h->qr)   X = h->qr->solve(B);
    else if (h->lu)   X = h->lu->solve(B);
    else return;

    int copy_rows = (n < (int)X.rows()) ? n : (int)X.rows();
    for (int j = 0; j < nrhs; j++) {
        for (int i = 0; i < copy_rows; i++) {
            Soln->data[j * Soln->columnStride + i] = X(i, j);
        }
    }
}

template <typename Scalar, typename SparseMatT, typename DenseVecT>
void spmv_impl(Scalar alpha, const SparseMatT &A, const DenseVecT &X, DenseVecT &Y, bool add) {
    if (!X.data || !Y.data) return;
    auto mat = to_eigen_sparse<Scalar>(A);
    Eigen::Map<const Eigen::Matrix<Scalar, Eigen::Dynamic, 1>> vx(X.data, X.count);
    Eigen::Map<Eigen::Matrix<Scalar, Eigen::Dynamic, 1>>       vy(Y.data, Y.count);
    if (add) vy += alpha * (mat * vx);
    else     vy  = alpha * (mat * vx);
}

template <typename Scalar, typename SparseMatT, typename DenseMatT>
void spmm_impl(Scalar alpha, const SparseMatT &A, const DenseMatT &X, DenseMatT &Y, bool add) {
    if (!X.data || !Y.data) return;
    auto mat = to_eigen_sparse<Scalar>(A);
    int k = X.columnCount;
    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> mx(X.rowCount, k);
    for (int j = 0; j < k; j++)
        for (int i = 0; i < X.rowCount; i++)
            mx(i, j) = X.data[j * X.columnStride + i];

    Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic> my = alpha * (mat * mx);
    for (int j = 0; j < k; j++) {
        for (int i = 0; i < Y.rowCount; i++) {
            if (add) Y.data[j * Y.columnStride + i] += my(i, j);
            else     Y.data[j * Y.columnStride + i]  = my(i, j);
        }
    }
}

} /* anonymous namespace */

extern "C" {

SPARSE_EXPORT SparseMatrix_Double _SparseConvertFromCoordinate_Double(
    int m, int n, long nBlock, uint8_t blockSize, SparseAttributes_t attributes,
    const int *row, const int *col, const double *val, char *storage, int *workspace) {
    (void)workspace;
    return convert_from_coord_impl<double, SparseMatrix_Double>(m, n, nBlock, blockSize, attributes, row, col, val, storage);
}

SPARSE_EXPORT SparseMatrix_Float _SparseConvertFromCoordinate_Float(
    int m, int n, long nBlock, uint8_t blockSize, SparseAttributes_t attributes,
    const int *row, const int *col, const float *val, char *storage, int *workspace) {
    (void)workspace;
    return convert_from_coord_impl<float, SparseMatrix_Float>(m, n, nBlock, blockSize, attributes, row, col, val, storage);
}

SPARSE_EXPORT SparseOpaqueFactorization_Double _SparseFactorSymmetric_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<double, SparseMatrix_Double, SparseOpaqueFactorization_Double>(factorType, Matrix);
}

SPARSE_EXPORT SparseOpaqueFactorization_Float _SparseFactorSymmetric_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<float, SparseMatrix_Float, SparseOpaqueFactorization_Float>(factorType, Matrix);
}

SPARSE_EXPORT SparseOpaqueFactorization_Double _SparseFactorQR_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<double, SparseMatrix_Double, SparseOpaqueFactorization_Double>(factorType, Matrix);
}

SPARSE_EXPORT SparseOpaqueFactorization_Float _SparseFactorQR_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<float, SparseMatrix_Float, SparseOpaqueFactorization_Float>(factorType, Matrix);
}

SPARSE_EXPORT SparseOpaqueFactorization_Double _SparseFactorLU_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<double, SparseMatrix_Double, SparseOpaqueFactorization_Double>(factorType, Matrix);
}

SPARSE_EXPORT SparseOpaqueFactorization_Float _SparseFactorLU_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions) {
    (void)sfoptions; (void)nfoptions;
    return factor_impl<float, SparseMatrix_Float, SparseOpaqueFactorization_Float>(factorType, Matrix);
}

SPARSE_EXPORT void _SparseSolveOpaque_Double(
    const SparseOpaqueFactorization_Double *Factored,
    const DenseMatrix_Double *RHS, const DenseMatrix_Double *Soln, void *workspace) {
    (void)workspace;
    solve_impl<double>(Factored, RHS, Soln);
}

SPARSE_EXPORT void _SparseSolveOpaque_Float(
    const SparseOpaqueFactorization_Float *Factored,
    const DenseMatrix_Float *RHS, const DenseMatrix_Float *Soln, void *workspace) {
    (void)workspace;
    solve_impl<float>(Factored, RHS, Soln);
}

SPARSE_EXPORT void _SparseDestroyOpaqueNumeric_Double(SparseOpaqueFactorization_Double *toFree) {
    if (!toFree || !toFree->numericFactorization) return;
    delete static_cast<NumericFactorHandle<double> *>(toFree->numericFactorization);
    toFree->numericFactorization = nullptr;
    toFree->status = SparseStatusReleased;
}

SPARSE_EXPORT void _SparseDestroyOpaqueNumeric_Float(SparseOpaqueFactorization_Float *toFree) {
    if (!toFree || !toFree->numericFactorization) return;
    delete static_cast<NumericFactorHandle<float> *>(toFree->numericFactorization);
    toFree->numericFactorization = nullptr;
    toFree->status = SparseStatusReleased;
}

SPARSE_EXPORT void _SparseDestroyOpaqueSymbolic(SparseOpaqueSymbolicFactorization *toFree) {
    if (!toFree) return;
    toFree->factorization = nullptr;
    toFree->status = SparseStatusReleased;
}

SPARSE_EXPORT void _SparseSpMV_Double(
    double alpha, SparseMatrix_Double A, DenseMatrix_Double x, bool accumulate, DenseMatrix_Double y) {
    spmm_impl<double>(alpha, A, x, y, accumulate);
}

SPARSE_EXPORT void _SparseSpMV_Float(
    float alpha, SparseMatrix_Float A, DenseMatrix_Float x, bool accumulate, DenseMatrix_Float y) {
    spmm_impl<float>(alpha, A, x, y, accumulate);
}

SPARSE_EXPORT SparseSymbolicFactorOptions _SparseGetOptionsFromSymbolicFactor(
    SparseOpaqueSymbolicFactorization *factor) {
    (void)factor;
    SparseSymbolicFactorOptions opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.control     = SparseDefaultControl;
    opts.orderMethod = SparseOrderDefault;
    opts.malloc      = std::malloc;
    opts.free        = std::free;
    opts.reportError = nullptr;
    return opts;
}

SPARSE_EXPORT void _SparseTrap(void) {
    std::abort();
}

} /* extern "C" */

/* Exported overloadable SparseMultiply / SparseMultiplyAdd matching Apple libSparse.tbd */
SPARSE_EXPORT void SparseMultiply(SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y) {
    spmv_impl<double>(1.0, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y) {
    spmv_impl<float>(1.0f, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(double alpha, SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y) {
    spmv_impl<double>(alpha, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(float alpha, SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y) {
    spmv_impl<float>(alpha, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(SparseMatrix_Double A, DenseMatrix_Double X, DenseMatrix_Double Y) {
    spmm_impl<double>(1.0, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(SparseMatrix_Float A, DenseMatrix_Float X, DenseMatrix_Float Y) {
    spmm_impl<float>(1.0f, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(double alpha, SparseMatrix_Double A, DenseMatrix_Double X, DenseMatrix_Double Y) {
    spmm_impl<double>(alpha, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiply(float alpha, SparseMatrix_Float A, DenseMatrix_Float X, DenseMatrix_Float Y) {
    spmm_impl<float>(alpha, A, X, Y, false);
}
SPARSE_EXPORT void SparseMultiplyAdd(SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y) {
    spmv_impl<double>(1.0, A, X, Y, true);
}
SPARSE_EXPORT void SparseMultiplyAdd(SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y) {
    spmv_impl<float>(1.0f, A, X, Y, true);
}
SPARSE_EXPORT void SparseMultiplyAdd(double alpha, SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y) {
    spmv_impl<double>(alpha, A, X, Y, true);
}
SPARSE_EXPORT void SparseMultiplyAdd(float alpha, SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y) {
    spmv_impl<float>(alpha, A, X, Y, true);
}
