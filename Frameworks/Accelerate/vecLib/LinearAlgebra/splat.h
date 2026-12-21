/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_SPLAT_HEADER__
#define __LA_SPLAT_HEADER__

#include <vecLib/LinearAlgebra/object.h>

#ifdef __cplusplus
extern "C" {
#endif

la_object_t la_splat_from_float(float scalar_value, la_attribute_t attributes);
la_object_t la_splat_from_double(double scalar_value, la_attribute_t attributes);
la_object_t la_splat_from_vector_element(la_object_t vector, la_index_t vector_index);
la_object_t la_splat_from_matrix_element(la_object_t matrix, la_index_t matrix_row, la_index_t matrix_col);
la_object_t la_vector_from_splat(la_object_t splat, la_count_t vector_length);
la_object_t la_matrix_from_splat(la_object_t splat, la_count_t matrix_rows, la_count_t matrix_cols);

#ifdef __cplusplus
}
#endif

#endif /* __LA_SPLAT_HEADER__ */
