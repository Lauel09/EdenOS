/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_CONVOLUTION_H__
#define __VIMAGE_CONVOLUTION_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImageConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    const int16_t *kernel,
    uint32_t kernel_height,
    uint32_t kernel_width,
    int32_t divisor,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags);

vImage_Error vImageConvolve_Planar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    const int16_t *kernel,
    uint32_t kernel_height,
    uint32_t kernel_width,
    int32_t divisor,
    Pixel_8 backgroundColor,
    vImage_Flags flags);

vImage_Error vImageConvolve_PlanarF(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    const float *kernel,
    uint32_t kernel_height,
    uint32_t kernel_width,
    Pixel_F backgroundColor,
    vImage_Flags flags);

vImage_Error vImageBoxConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    uint32_t kernel_height,
    uint32_t kernel_width,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags);

vImage_Error vImageTentConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    uint32_t kernel_height,
    uint32_t kernel_width,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags);

vImage_Error vImageSepConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    const float *kernelX,
    uint32_t kernelX_width,
    const float *kernelY,
    uint32_t kernelY_width,
    float bias,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_CONVOLUTION_H__ */
