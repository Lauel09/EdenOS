/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_VECTOR_HEADER__
#define __LA_VECTOR_HEADER__

#include <vecLib/LinearAlgebra/matrix.h>

#ifdef __cplusplus
extern "C" {
#endif

#define la_vector_from_float_buffer(buffer, vector_length, buffer_stride, attributes) \
    la_matrix_from_float_buffer((buffer), (vector_length), 1, (buffer_stride), LA_NO_HINT, (attributes))

#define la_vector_from_double_buffer(buffer, vector_length, buffer_stride, attributes) \
    la_matrix_from_double_buffer((buffer), (vector_length), 1, (buffer_stride), LA_NO_HINT, (attributes))

#define la_vector_from_float_buffer_nocopy(buffer, vector_length, deallocator, attributes) \
    la_matrix_from_float_buffer_nocopy((buffer), (vector_length), 1, 1, LA_NO_HINT, (deallocator), (attributes))

#define la_vector_from_double_buffer_nocopy(buffer, vector_length, deallocator, attributes) \
    la_matrix_from_double_buffer_nocopy((buffer), (vector_length), 1, 1, LA_NO_HINT, (deallocator), (attributes))

la_status_t la_vector_to_float_buffer(float *buffer,
                                      la_index_t buffer_stride,
                                      la_object_t vector);
la_status_t la_vector_to_double_buffer(double *buffer,
                                       la_index_t buffer_stride,
                                       la_object_t vector);
la_count_t  la_vector_length(la_object_t vector);

#ifdef __cplusplus
}
#endif

#endif /* __LA_VECTOR_HEADER__ */
