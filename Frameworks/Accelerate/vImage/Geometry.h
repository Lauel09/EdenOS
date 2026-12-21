/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_GEOMETRY_H__
#define __VIMAGE_GEOMETRY_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImageScale_ARGB8888(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  void *tempBuffer,
                                  vImage_Flags flags);

vImage_Error vImageScale_Planar8(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer,
                                 vImage_Flags flags);

vImage_Error vImageScale_PlanarF(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer,
                                 vImage_Flags flags);

vImage_Error vImageScale_ARGBFFFF(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  void *tempBuffer,
                                  vImage_Flags flags);

vImage_Error vImageRotate90_ARGB8888(const vImage_Buffer *src,
                                     const vImage_Buffer *dest,
                                     uint8_t rotationConstant,
                                     const Pixel_8888 backColor,
                                     vImage_Flags flags);

vImage_Error vImageHorizontalReflect_ARGB8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags);

vImage_Error vImageVerticalReflect_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags);

vImage_Error vImageAffineWarp_ARGB8888(const vImage_Buffer *src,
                                       const vImage_Buffer *dest,
                                       void *tempBuffer,
                                       const vImage_AffineTransform *transform,
                                       const Pixel_8888 backColor,
                                       vImage_Flags flags);

vImage_Error vImageHorizontalShear_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImagePixelCount srcOffsetToROI_X,
                                            vImagePixelCount srcOffsetToROI_Y,
                                            float xTranslate,
                                            float shearSlope,
                                            ResamplingFilter filter,
                                            const Pixel_8888 backColor,
                                            vImage_Flags flags);

vImage_Error vImageVerticalShear_ARGB8888(const vImage_Buffer *src,
                                          const vImage_Buffer *dest,
                                          vImagePixelCount srcOffsetToROI_X,
                                          vImagePixelCount srcOffsetToROI_Y,
                                          float yTranslate,
                                          float shearSlope,
                                          ResamplingFilter filter,
                                          const Pixel_8888 backColor,
                                          vImage_Flags flags);

ResamplingFilter vImageNewResamplingFilter(float scale, vImage_Flags flags);
void vImageDestroyResamplingFilter(ResamplingFilter filter);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_GEOMETRY_H__ */
