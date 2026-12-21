/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"
#include <stdlib.h>
#include <string.h>

vImage_Error vImageBuffer_Init(vImage_Buffer *buf,
                               vImagePixelCount height,
                               vImagePixelCount width,
                               uint32_t pixelBits,
                               vImage_Flags flags) {
    if (!buf) return kvImageNullPointerArgument;
    if (pixelBits == 0) return kvImageInvalidParameter;

    size_t min_rb = ((size_t)width * (size_t)pixelBits + 7u) / 8u;
    size_t align = 64u;
    size_t rb = (min_rb + align - 1u) & ~(align - 1u);
    if (rb == 0) rb = align;

    buf->height = height;
    buf->width = width;
    buf->rowBytes = rb;

    if (flags & kvImageNoAllocate) {
        buf->data = NULL;
        return (vImage_Error)align;
    }

    size_t total = rb * (size_t)height;
    if (total == 0) total = align;
    void *ptr = NULL;
    if (posix_memalign(&ptr, align, total) != 0 || !ptr) {
        buf->data = NULL;
        return kvImageMemoryAllocationError;
    }
    memset(ptr, 0, total);
    buf->data = ptr;
    return kvImageNoError;
}

vImage_Error vImageBuffer_InitWithCGImage(vImage_Buffer *buf,
                                          vImage_CGImageFormat *format,
                                          const double *backgroundColor,
                                          void *image,
                                          vImage_Flags flags) {
    (void)backgroundColor;
    (void)flags;
    if (!buf || !format) return kvImageNullPointerArgument;
    if (!image) return kvImageInvalidImageObject;
    return kvImageUnsupportedConversion;
}

vImage_Error vImageCopyBuffer(const vImage_Buffer *src,
                              const vImage_Buffer *dest,
                              size_t pixelSize,
                              vImage_Flags flags) {
    (void)flags;
    if (!src || !dest || !src->data || !dest->data)
        return kvImageNullPointerArgument;
    if (pixelSize == 0)
        return kvImageInvalidParameter;
    if (src->width != dest->width || src->height != dest->height)
        return kvImageBufferSizeMismatch;
    size_t row_len = (size_t)src->width * pixelSize;
    if (src->rowBytes < row_len || dest->rowBytes < row_len)
        return kvImageInvalidRowBytes;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        memmove(d, s, row_len);
    }
    return kvImageNoError;
}

vImage_Error vImageBufferFill_ARGB8888(const vImage_Buffer *dest,
                                       const Pixel_8888 color,
                                       vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (!color) return kvImageNullPointerArgument;

    uint32_t px;
    memcpy(&px, color, 4);
    for (vImagePixelCount y = 0; y < dest->height; y++) {
        uint8_t *row = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            memcpy(row + (size_t)x * 4, &px, 4);
        }
    }
    return kvImageNoError;
}
