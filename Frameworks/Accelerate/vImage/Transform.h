/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_TRANSFORM_H__
#define __VIMAGE_TRANSFORM_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImageMatrixMultiply_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const int16_t matrix[16],
    int32_t divisor,
    const int16_t *pre_bias,
    const int32_t *post_bias,
    vImage_Flags flags);

vImage_Error vImageMatrixMultiply_ARGB8888ToPlanar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const int16_t matrix[4],
    int32_t divisor,
    const int16_t pre_bias[4],
    int32_t post_bias,
    vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_TRANSFORM_H__ */
