/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_LAPACK_VERSION_H__
#define __VECLIB_LAPACK_VERSION_H__

#include <sys/cdefs.h>

#ifndef __STRING
#define __STRING(x) #x
#endif

#define __LAPACK_SUFFIX_NEW_LAPACK "$NEWLAPACK"

#if defined(__arm64__) || defined(__aarch64__) || defined(__x86_64__)
#define __LAPACK_SUFFIX_ILP64 "$ILP64"
#else
#define __LAPACK_SUFFIX_ILP64 ""
#endif

#if defined(ACCELERATE_NEW_LAPACK)
#if defined(ACCELERATE_LAPACK_ILP64)
#define __LAPACK_ALIAS(sym) __asm("_" __STRING(sym) __LAPACK_SUFFIX_NEW_LAPACK __LAPACK_SUFFIX_ILP64)
#else
#define __LAPACK_ALIAS(sym) __asm("_" __STRING(sym) __LAPACK_SUFFIX_NEW_LAPACK)
#endif
#else
#define __LAPACK_ALIAS(sym)
#endif

#endif /* __VECLIB_LAPACK_VERSION_H__ */
