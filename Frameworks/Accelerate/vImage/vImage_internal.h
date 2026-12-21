/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_INTERNAL_H__
#define __VIMAGE_INTERNAL_H__

#include "vImage_Types.h"
#include "vImage_Utilities.h"
#include "Alpha.h"
#include "Geometry.h"
#include "Conversion.h"
#include "Convolution.h"
#include "Histogram.h"
#include "Transform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static inline uint8_t vimg_clamp_u8_int(int32_t v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static inline uint8_t vimg_clamp_u8_double(double v) {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return (uint8_t)floor(v + 0.5);
}

static inline vImage_Error vimg_check_buf(const vImage_Buffer *b, size_t bpp) {
    if (!b || !b->data) return kvImageNullPointerArgument;
    if (b->width > 0 && b->height > 0 && b->rowBytes < (size_t)b->width * bpp)
        return kvImageInvalidRowBytes;
    return kvImageNoError;
}

static inline vImage_Error vimg_check_same_size(const vImage_Buffer *a,
                                                const vImage_Buffer *b) {
    if (a->width != b->width || a->height != b->height)
        return kvImageBufferSizeMismatch;
    return kvImageNoError;
}

#endif /* __VIMAGE_INTERNAL_H__ */
