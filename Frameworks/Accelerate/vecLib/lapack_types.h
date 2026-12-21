/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_LAPACK_TYPES_H__
#define __VECLIB_LAPACK_TYPES_H__

#ifdef __cplusplus
#include <complex>
typedef std::complex<float>  __LAPACK_float_complex;
typedef std::complex<double> __LAPACK_double_complex;
#else
#include <complex.h>
typedef float _Complex  __LAPACK_float_complex;
typedef double _Complex __LAPACK_double_complex;
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if defined(ACCELERATE_NEW_LAPACK) && defined(ACCELERATE_LAPACK_ILP64)
typedef long __LAPACK_int;
typedef long __LAPACK_bool;
#else
typedef int  __LAPACK_int;
typedef int  __LAPACK_bool;
#endif

typedef int    __CLPK_integer;
typedef int    __CLPK_logical;
typedef float  __CLPK_real;
typedef double __CLPK_doublereal;
typedef struct { float r, i; }  __CLPK_complex;
typedef struct { double r, i; } __CLPK_doublecomplex;

#ifdef __cplusplus
}
#endif

#endif /* __VECLIB_LAPACK_TYPES_H__ */
