/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_ARITHMETIC_HEADER__
#define __LA_ARITHMETIC_HEADER__

#include <vecLib/LinearAlgebra/object.h>

#ifdef __cplusplus
extern "C" {
#endif

la_object_t la_transpose(la_object_t matrix);
la_object_t la_scale_with_float(la_object_t matrix, float scalar);
la_object_t la_scale_with_double(la_object_t matrix, double scalar);
la_object_t la_sum(la_object_t obj_left, la_object_t obj_right);
la_object_t la_difference(la_object_t obj_left, la_object_t obj_right);
la_object_t la_elementwise_product(la_object_t obj_left, la_object_t obj_right);
la_object_t la_inner_product(la_object_t vector_left, la_object_t vector_right);
la_object_t la_outer_product(la_object_t vector_left, la_object_t vector_right);
la_object_t la_matrix_product(la_object_t matrix_left, la_object_t matrix_right);

#ifdef __cplusplus
}
#endif

#endif /* __LA_ARITHMETIC_HEADER__ */
