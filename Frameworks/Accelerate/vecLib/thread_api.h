/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_THREAD_API_H__
#define __VECLIB_THREAD_API_H__

#ifdef __cplusplus
extern "C" {
#endif

enum BLAS_THREADING {
    BLAS_THREADING_MULTI_THREADED  = 0,
    BLAS_THREADING_SINGLE_THREADED = 1,
    BLAS_THREADING_MAX_OPTIONS     = 2
};

int BLASSetThreading(const enum BLAS_THREADING threading);
enum BLAS_THREADING BLASGetThreading(void);

#ifdef __cplusplus
}
#endif

#endif /* __VECLIB_THREAD_API_H__ */
