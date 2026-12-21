/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_HISTOGRAM_H__
#define __VIMAGE_HISTOGRAM_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImageHistogramCalculation_ARGB8888(
    const vImage_Buffer *src,
    vImagePixelCount *histogram[4],
    vImage_Flags flags);

vImage_Error vImageHistogramCalculation_Planar8(
    const vImage_Buffer *src,
    vImagePixelCount *histogram,
    vImage_Flags flags);

vImage_Error vImageEqualization_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageEqualization_Planar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageContrastStretch_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_HISTOGRAM_H__ */
