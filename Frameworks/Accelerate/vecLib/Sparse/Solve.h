/* SPDX-License-Identifier: MPL-2.0 */
#ifndef SPARSE_SOLVE_HEADER
#define SPARSE_SOLVE_HEADER

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <vecLib/Sparse/Types.h>

#if defined(__clang__)
#define SPARSE_PUBLIC_INTERFACE __attribute__((overloadable))
#else
#define SPARSE_PUBLIC_INTERFACE
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int SparseKind_t;
enum {
    SparseOrdinary       = 0,
    SparseTriangular     = 1,
    SparseUnitTriangular = 2,
    SparseSymmetric      = 3,
    SparseHermitian      = 7
};

typedef unsigned char SparseTriangle_t;
enum {
    SparseUpperTriangle = 0,
    SparseLowerTriangle = 1
};

typedef struct {
    bool             transpose : 1;
    SparseTriangle_t triangle  : 1;
    SparseKind_t     kind      : 2;
    unsigned int     _reserved : 11;
    bool             _allocatedBySparse : 1;
} SparseAttributes_t;

typedef struct {
    int rowCount;
    int columnCount;
    long *columnStarts;
    int *rowIndices;
    SparseAttributes_t attributes;
    uint8_t blockSize;
} SparseMatrixStructure;

typedef struct {
    SparseMatrixStructure structure;
    double *data;
} SparseMatrix_Double;

typedef struct {
    SparseMatrixStructure structure;
    float *data;
} SparseMatrix_Float;

typedef struct {
    int count;
    double *data;
} DenseVector_Double;

typedef struct {
    int count;
    float *data;
} DenseVector_Float;

typedef struct {
    int rowCount;
    int columnCount;
    int columnStride;
    SparseAttributes_t attributes;
    double *data;
} DenseMatrix_Double;

typedef struct {
    int rowCount;
    int columnCount;
    int columnStride;
    SparseAttributes_t attributes;
    float *data;
} DenseMatrix_Float;

typedef int SparseStatus_t;
enum {
    SparseStatusOK            = 0,
    SparseFactorizationFailed = -1,
    SparseMatrixIsSingular    = -2,
    SparseInternalError       = -3,
    SparseParameterError      = -4,
    SparseStatusReleased      = -INT_MAX
};

typedef uint8_t SparseFactorization_t;
enum {
    SparseFactorizationCholesky       = 0,
    SparseFactorizationLDLT           = 1,
    SparseFactorizationLDLTUnpivoted  = 2,
    SparseFactorizationLDLTSBK        = 3,
    SparseFactorizationLDLTTPP        = 4,
    SparseFactorizationQR             = 40,
    SparseFactorizationCholeskyAtA    = 41,
    SparseFactorizationLU             = 80,
    SparseFactorizationLUUnpivoted    = 81,
    SparseFactorizationLUSPP          = 82,
    SparseFactorizationLUTPP          = 83
};

typedef uint32_t SparseControl_t;
enum {
    SparseDefaultControl = 0
};

typedef uint8_t SparseOrder_t;
enum {
    SparseOrderDefault = 0,
    SparseOrderUser    = 1,
    SparseOrderAMD     = 2,
    SparseOrderMetis   = 3,
    SparseOrderCOLAMD  = 4
};

typedef uint8_t SparseScaling_t;
enum {
    SparseScalingDefault            = 0,
    SparseScalingUser               = 1,
    SparseScalingEquilibriationInf  = 2
};

typedef struct {
    SparseControl_t control;
    SparseOrder_t orderMethod;
    int *order;
    int *ignoreRowsAndColumns;
    void *(*malloc)(size_t size);
    void (*free)(void *pointer);
    void (*reportError)(const char *message);
} SparseSymbolicFactorOptions;

typedef struct {
    SparseControl_t control;
    SparseScaling_t scalingMethod;
    void *scaling;
    double pivotTolerance;
    double zeroTolerance;
} SparseNumericFactorOptions;

typedef struct {
    SparseStatus_t status;
    int rowCount;
    int columnCount;
    SparseAttributes_t attributes;
    uint8_t blockSize;
    SparseFactorization_t type;
    void *factorization;
    size_t workspaceSize_Float;
    size_t workspaceSize_Double;
    size_t factorSize_Float;
    size_t factorSize_Double;
} SparseOpaqueSymbolicFactorization;

typedef struct {
    SparseStatus_t status;
    SparseAttributes_t attributes;
    SparseOpaqueSymbolicFactorization symbolicFactorization;
    bool userFactorStorage;
    void *numericFactorization;
    size_t solveWorkspaceRequiredStatic;
    size_t solveWorkspaceRequiredPerRHS;
} SparseOpaqueFactorization_Double;

typedef struct {
    SparseStatus_t status;
    SparseAttributes_t attributes;
    SparseOpaqueSymbolicFactorization symbolicFactorization;
    bool userFactorStorage;
    void *numericFactorization;
    size_t solveWorkspaceRequiredStatic;
    size_t solveWorkspaceRequiredPerRHS;
} SparseOpaqueFactorization_Float;

/* Underlying Apple C ABI entry points in libSparse.dylib */
extern SparseMatrix_Double _SparseConvertFromCoordinate_Double(
    int m, int n, long nBlock, uint8_t blockSize, SparseAttributes_t attributes,
    const int *row, const int *col, const double *val, char *storage, int *workspace);
extern SparseMatrix_Float _SparseConvertFromCoordinate_Float(
    int m, int n, long nBlock, uint8_t blockSize, SparseAttributes_t attributes,
    const int *row, const int *col, const float *val, char *storage, int *workspace);

extern SparseOpaqueFactorization_Double _SparseFactorSymmetric_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);
extern SparseOpaqueFactorization_Float _SparseFactorSymmetric_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);

extern SparseOpaqueFactorization_Double _SparseFactorQR_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);
extern SparseOpaqueFactorization_Float _SparseFactorQR_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);

extern SparseOpaqueFactorization_Double _SparseFactorLU_Double(
    SparseFactorization_t factorType, const SparseMatrix_Double *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);
extern SparseOpaqueFactorization_Float _SparseFactorLU_Float(
    SparseFactorization_t factorType, const SparseMatrix_Float *Matrix,
    const SparseSymbolicFactorOptions *sfoptions, const SparseNumericFactorOptions *nfoptions);

extern void _SparseSolveOpaque_Double(
    const SparseOpaqueFactorization_Double *Factored,
    const DenseMatrix_Double *RHS, const DenseMatrix_Double *Soln, void *workspace);
extern void _SparseSolveOpaque_Float(
    const SparseOpaqueFactorization_Float *Factored,
    const DenseMatrix_Float *RHS, const DenseMatrix_Float *Soln, void *workspace);

extern void _SparseDestroyOpaqueNumeric_Double(SparseOpaqueFactorization_Double *toFree);
extern void _SparseDestroyOpaqueNumeric_Float(SparseOpaqueFactorization_Float *toFree);
extern void _SparseDestroyOpaqueSymbolic(SparseOpaqueSymbolicFactorization *toFree);
extern void _SparseSpMV_Double(double alpha, SparseMatrix_Double A, DenseMatrix_Double x, bool accumulate, DenseMatrix_Double y);
extern void _SparseSpMV_Float(float alpha, SparseMatrix_Float A, DenseMatrix_Float x, bool accumulate, DenseMatrix_Float y);
extern SparseSymbolicFactorOptions _SparseGetOptionsFromSymbolicFactor(SparseOpaqueSymbolicFactorization *factor);
extern void _SparseTrap(void);

#ifdef __cplusplus
}
#endif

/* Exported overloadable SparseMultiply / SparseMultiplyAdd (Itanium-mangled in libSparse.dylib) */
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    double alpha, SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    float alpha, SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    SparseMatrix_Double A, DenseMatrix_Double X, DenseMatrix_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    SparseMatrix_Float A, DenseMatrix_Float X, DenseMatrix_Float Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    double alpha, SparseMatrix_Double A, DenseMatrix_Double X, DenseMatrix_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiply(
    float alpha, SparseMatrix_Float A, DenseMatrix_Float X, DenseMatrix_Float Y);

extern void SPARSE_PUBLIC_INTERFACE SparseMultiplyAdd(
    SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiplyAdd(
    SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiplyAdd(
    double alpha, SparseMatrix_Double A, DenseVector_Double X, DenseVector_Double Y);
extern void SPARSE_PUBLIC_INTERFACE SparseMultiplyAdd(
    float alpha, SparseMatrix_Float A, DenseVector_Float X, DenseVector_Float Y);

static const SparseSymbolicFactorOptions _SparseDefaultSymbolicFactorOptions = {
    .control = SparseDefaultControl,
    .orderMethod = SparseOrderDefault,
    .order = NULL,
    .ignoreRowsAndColumns = NULL,
    .malloc = malloc,
    .free = free,
    .reportError = NULL
};

static const SparseNumericFactorOptions _SparseDefaultNumericFactorOptions_Double = {
    .control = SparseDefaultControl,
    .scalingMethod = SparseScalingDefault,
    .scaling = NULL,
    .pivotTolerance = 0.01,
    .zeroTolerance = 1e-4 * __DBL_EPSILON__
};

static const SparseNumericFactorOptions _SparseDefaultNumericFactorOptions_Float = {
    .control = SparseDefaultControl,
    .scalingMethod = SparseScalingDefault,
    .scaling = NULL,
    .pivotTolerance = 0.1,
    .zeroTolerance = 1e-4 * __FLT_EPSILON__
};

static inline SPARSE_PUBLIC_INTERFACE SparseMatrix_Double SparseConvertFromCoordinate(
    int rowCount, int columnCount, long blockCount, uint8_t blockSize,
    SparseAttributes_t attributes, const int *row, const int *column, const double *data) {
    return _SparseConvertFromCoordinate_Double(rowCount, columnCount, blockCount, blockSize,
                                               attributes, row, column, data, NULL, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE SparseMatrix_Float SparseConvertFromCoordinate(
    int rowCount, int columnCount, long blockCount, uint8_t blockSize,
    SparseAttributes_t attributes, const int *row, const int *column, const float *data) {
    return _SparseConvertFromCoordinate_Float(rowCount, columnCount, blockCount, blockSize,
                                              attributes, row, column, data, NULL, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE SparseOpaqueFactorization_Double SparseFactor(
    SparseFactorization_t type, SparseMatrix_Double Matrix) {
    if (type == SparseFactorizationQR || type == SparseFactorizationCholeskyAtA) {
        return _SparseFactorQR_Double(type, &Matrix,
                                      &_SparseDefaultSymbolicFactorOptions,
                                      &_SparseDefaultNumericFactorOptions_Double);
    } else if (type >= SparseFactorizationLU) {
        return _SparseFactorLU_Double(type, &Matrix,
                                      &_SparseDefaultSymbolicFactorOptions,
                                      &_SparseDefaultNumericFactorOptions_Double);
    }
    return _SparseFactorSymmetric_Double(type, &Matrix,
                                         &_SparseDefaultSymbolicFactorOptions,
                                         &_SparseDefaultNumericFactorOptions_Double);
}

static inline SPARSE_PUBLIC_INTERFACE SparseOpaqueFactorization_Float SparseFactor(
    SparseFactorization_t type, SparseMatrix_Float Matrix) {
    if (type == SparseFactorizationQR || type == SparseFactorizationCholeskyAtA) {
        return _SparseFactorQR_Float(type, &Matrix,
                                     &_SparseDefaultSymbolicFactorOptions,
                                     &_SparseDefaultNumericFactorOptions_Float);
    } else if (type >= SparseFactorizationLU) {
        return _SparseFactorLU_Float(type, &Matrix,
                                     &_SparseDefaultSymbolicFactorOptions,
                                     &_SparseDefaultNumericFactorOptions_Float);
    }
    return _SparseFactorSymmetric_Float(type, &Matrix,
                                        &_SparseDefaultSymbolicFactorOptions,
                                        &_SparseDefaultNumericFactorOptions_Float);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseSolve(
    SparseOpaqueFactorization_Double Factored, DenseVector_Double B, DenseVector_Double X) {
    DenseMatrix_Double bm = { B.count, 1, B.count, {0}, B.data };
    DenseMatrix_Double xm = { X.count, 1, X.count, {0}, X.data };
    _SparseSolveOpaque_Double(&Factored, &bm, &xm, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseSolve(
    SparseOpaqueFactorization_Float Factored, DenseVector_Float B, DenseVector_Float X) {
    DenseMatrix_Float bm = { B.count, 1, B.count, {0}, B.data };
    DenseMatrix_Float xm = { X.count, 1, X.count, {0}, X.data };
    _SparseSolveOpaque_Float(&Factored, &bm, &xm, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseSolve(
    SparseOpaqueFactorization_Double Factored, DenseMatrix_Double B, DenseMatrix_Double X) {
    _SparseSolveOpaque_Double(&Factored, &B, &X, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseSolve(
    SparseOpaqueFactorization_Float Factored, DenseMatrix_Float B, DenseMatrix_Float X) {
    _SparseSolveOpaque_Float(&Factored, &B, &X, NULL);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseCleanup(SparseMatrix_Double toFree) {
    if (toFree.structure.attributes._allocatedBySparse) {
        free(toFree.structure.columnStarts);
    }
}

static inline SPARSE_PUBLIC_INTERFACE void SparseCleanup(SparseMatrix_Float toFree) {
    if (toFree.structure.attributes._allocatedBySparse) {
        free(toFree.structure.columnStarts);
    }
}

static inline SPARSE_PUBLIC_INTERFACE void SparseCleanup(SparseOpaqueFactorization_Double toFree) {
    _SparseDestroyOpaqueNumeric_Double(&toFree);
    _SparseDestroyOpaqueSymbolic(&toFree.symbolicFactorization);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseCleanup(SparseOpaqueFactorization_Float toFree) {
    _SparseDestroyOpaqueNumeric_Float(&toFree);
    _SparseDestroyOpaqueSymbolic(&toFree.symbolicFactorization);
}

static inline SPARSE_PUBLIC_INTERFACE void SparseCleanup(SparseOpaqueSymbolicFactorization toFree) {
    _SparseDestroyOpaqueSymbolic(&toFree);
}

#endif /* SPARSE_SOLVE_HEADER */
