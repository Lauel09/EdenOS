/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_NORMS_HEADER__
#define __LA_NORMS_HEADER__

#include <vecLib/LinearAlgebra/object.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LA_L1_NORM   1UL
#define LA_L2_NORM   2UL
#define LA_LINF_NORM 3UL
typedef unsigned long la_norm_t;

float       la_norm_as_float(la_object_t vector, la_norm_t vector_norm);
double      la_norm_as_double(la_object_t vector, la_norm_t vector_norm);
la_object_t la_normalized_vector(la_object_t vector, la_norm_t vector_norm);

#ifdef __cplusplus
}
#endif

#endif /* __LA_NORMS_HEADER__ */
