/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_BASE_HEADER__
#define __LA_BASE_HEADER__

#include <stddef.h>
#include <stdint.h>

#define LA_DEFAULT_ATTRIBUTES           (0UL)
#define LA_ATTRIBUTE_ENABLE_LOGGING     (1UL << 0)
typedef unsigned long la_attribute_t;

#define LA_SUCCESS                       (0L)
#define LA_WARNING_POORLY_CONDITIONED    (1000L)
#define LA_INTERNAL_ERROR                (-1000L)
#define LA_INVALID_PARAMETER_ERROR       (-1001L)
#define LA_DIMENSION_MISMATCH_ERROR      (-1002L)
#define LA_PRECISION_MISMATCH_ERROR      (-1003L)
#define LA_SINGULAR_ERROR                (-1004L)
#define LA_SLICE_OUT_OF_BOUNDS_ERROR     (-1005L)
typedef long la_status_t;

#define LA_SCALAR_TYPE_FLOAT             (0x8000U)
#define LA_SCALAR_TYPE_DOUBLE            (0x4000U)
typedef unsigned int la_scalar_type_t;

typedef unsigned long la_count_t;
typedef long la_index_t;

typedef void (*la_deallocator_t)(void *ptr);

#endif /* __LA_BASE_HEADER__ */
