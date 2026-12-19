/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMBASE_H
#define EDEN_COREMEDIA_CMBASE_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CM_EXPORT
#define CM_EXPORT extern __attribute__((visibility("default")))
#endif

#ifndef CM_INLINE
#define CM_INLINE static inline
#endif

#ifndef CM_NULLABLE
#define CM_NULLABLE
#endif

#ifndef CM_NONNULL
#define CM_NONNULL
#endif

typedef signed long CMItemCount;
typedef signed long CMItemIndex;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMBASE_H */
