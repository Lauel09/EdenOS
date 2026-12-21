/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_ALPHA_H__
#define __VIMAGE_ALPHA_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

vImage_Error vImagePremultiplyData_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags);

vImage_Error vImagePremultiplyData_RGBA8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags);

#define vImagePremultiplyData_BGRA8888(_src, _dest, _flags) \
    vImagePremultiplyData_RGBA8888((_src), (_dest), (_flags))

vImage_Error vImageUnpremultiplyData_ARGB8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags);

vImage_Error vImageUnpremultiplyData_RGBA8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags);

#define vImageUnpremultiplyData_BGRA8888(_src, _dest, _flags) \
    vImageUnpremultiplyData_RGBA8888((_src), (_dest), (_flags))

vImage_Error vImageAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                       const vImage_Buffer *srcBottom,
                                       const vImage_Buffer *dest,
                                       vImage_Flags flags);

vImage_Error vImagePremultipliedAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                                    const vImage_Buffer *srcBottom,
                                                    const vImage_Buffer *dest,
                                                    vImage_Flags flags);

vImage_Error vImagePremultipliedAlphaBlend_BGRA8888(const vImage_Buffer *srcTop,
                                                    const vImage_Buffer *srcBottom,
                                                    const vImage_Buffer *dest,
                                                    vImage_Flags flags);

#define vImagePremultipliedAlphaBlend_RGBA8888(_srcTop, _srcBottom, _dest, _flags) \
    vImagePremultipliedAlphaBlend_BGRA8888((_srcTop), (_srcBottom), (_dest), (_flags))

vImage_Error vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGB8888(
    const vImage_Buffer *srcTop,
    const vImage_Buffer *srcBottom,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImagePremultipliedConstAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                                         Pixel_8 constAlpha,
                                                         const vImage_Buffer *srcBottom,
                                                         const vImage_Buffer *dest,
                                                         vImage_Flags flags);

vImage_Error vImageConstAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                            Pixel_8 constAlpha,
                                            const vImage_Buffer *srcBottom,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_ALPHA_H__ */
