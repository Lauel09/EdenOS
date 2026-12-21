/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_H__
#define __VIMAGE_H__

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long vImagePixelCount;

typedef ssize_t vImage_Error;
typedef uint32_t vImage_Flags;

typedef struct {
    void *data;
    vImagePixelCount height;
    vImagePixelCount width;
    size_t rowBytes;
} vImage_Buffer;

enum {
    kvImageNoError = 0,
    kvImageNoFlags = 0,
    kvImageHighQualityResampling = 32,
};

vImage_Error vImagePremultiplyData_RGBA8888(const vImage_Buffer *src,
                                           const vImage_Buffer *dest,
                                           vImage_Flags flags);
vImage_Error vImageUnpremultiplyData_RGBA8888(const vImage_Buffer *src,
                                             const vImage_Buffer *dest,
                                             vImage_Flags flags);
vImage_Error vImageScale_ARGB8888(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer, vImage_Flags flags);

#define vImagePremultiplyData_BGRA8888(_src, _dest, _flags) \
    vImagePremultiplyData_RGBA8888((_src), (_dest), (_flags))
#define vImageUnpremultiplyData_BGRA8888(_src, _dest, _flags) \
    vImageUnpremultiplyData_RGBA8888((_src), (_dest), (_flags))

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_H__ */
