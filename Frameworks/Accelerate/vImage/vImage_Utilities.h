/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_UTILITIES_H__
#define __VIMAGE_UTILITIES_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImageBuffer_Init(vImage_Buffer *buf,
                               vImagePixelCount height,
                               vImagePixelCount width,
                               uint32_t pixelBits,
                               vImage_Flags flags);

vImage_Error vImageBuffer_InitWithCGImage(vImage_Buffer *buf,
                                          vImage_CGImageFormat *format,
                                          const double *backgroundColor,
                                          void *image,
                                          vImage_Flags flags);

vImage_Error vImageCopyBuffer(const vImage_Buffer *src,
                              const vImage_Buffer *dest,
                              size_t pixelSize,
                              vImage_Flags flags);

vImage_Error vImageBufferFill_ARGB8888(const vImage_Buffer *dest,
                                       const Pixel_8888 color,
                                       vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_UTILITIES_H__ */
