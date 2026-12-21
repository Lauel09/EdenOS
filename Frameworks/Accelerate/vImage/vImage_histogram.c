/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"

vImage_Error vImageHistogramCalculation_ARGB8888(
    const vImage_Buffer *src,
    vImagePixelCount *histogram[4],
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    if (!histogram || !histogram[0] || !histogram[1] || !histogram[2] || !histogram[3])
        return kvImageNullPointerArgument;

    for (int c = 0; c < 4; c++) {
        memset(histogram[c], 0, 256 * sizeof(vImagePixelCount));
    }
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            histogram[0][s[0]]++;
            histogram[1][s[1]]++;
            histogram[2][s[2]]++;
            histogram[3][s[3]]++;
            s += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageHistogramCalculation_Planar8(
    const vImage_Buffer *src,
    vImagePixelCount *histogram,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 1);
    if (err != kvImageNoError) return err;
    if (!histogram) return kvImageNullPointerArgument;

    memset(histogram, 0, 256 * sizeof(vImagePixelCount));
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            histogram[s[x]]++;
        }
    }
    return kvImageNoError;
}

static void build_equalization_lut(const vImagePixelCount hist[256],
                                   vImagePixelCount total,
                                   uint8_t lut[256]) {
    if (total == 0) {
        for (int i = 0; i < 256; i++) lut[i] = (uint8_t)i;
        return;
    }
    vImagePixelCount cdf = 0;
    for (int i = 0; i < 256; i++) {
        cdf += hist[i];
        /* Apple vImageEqualization uses floor((255 * cdf + total/2) / total) or (255*cdf)/total */
        double v = (255.0 * (double)cdf) / (double)total;
        lut[i] = vimg_clamp_u8_double(v);
    }
}

vImage_Error vImageEqualization_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags) {
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    vImagePixelCount h0[256], h1[256], h2[256], h3[256];
    vImagePixelCount *hist[4] = { h0, h1, h2, h3 };
    err = vImageHistogramCalculation_ARGB8888(src, hist, kvImageNoFlags);
    if (err != kvImageNoError) return err;

    vImagePixelCount total = src->width * src->height;
    uint8_t lut0[256], lut1[256], lut2[256], lut3[256];
    build_equalization_lut(h0, total, lut0);
    build_equalization_lut(h1, total, lut1);
    build_equalization_lut(h2, total, lut2);
    build_equalization_lut(h3, total, lut3);

    int leave_alpha = (flags & kvImageLeaveAlphaUnchanged) != 0;
    return vImageTableLookUp_ARGB8888(src, dest,
                                      leave_alpha ? NULL : lut0,
                                      lut1, lut2, lut3, flags);
}

vImage_Error vImageEqualization_Planar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    vImagePixelCount hist[256];
    err = vImageHistogramCalculation_Planar8(src, hist, kvImageNoFlags);
    if (err != kvImageNoError) return err;

    uint8_t lut[256];
    build_equalization_lut(hist, src->width * src->height, lut);

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            d[x] = lut[s[x]];
        }
    }
    return kvImageNoError;
}

static void build_stretch_lut(const vImagePixelCount hist[256], uint8_t lut[256]) {
    int lo = 0, hi = 255;
    while (lo < 256 && hist[lo] == 0) lo++;
    while (hi >= 0 && hist[hi] == 0) hi--;
    if (lo >= hi) {
        for (int i = 0; i < 256; i++) lut[i] = (uint8_t)i;
        return;
    }
    double span = (double)(hi - lo);
    for (int i = 0; i < 256; i++) {
        if (i <= lo) lut[i] = 0;
        else if (i >= hi) lut[i] = 255;
        else lut[i] = vimg_clamp_u8_double(((double)(i - lo) * 255.0) / span);
    }
}

vImage_Error vImageContrastStretch_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags) {
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    vImagePixelCount h0[256], h1[256], h2[256], h3[256];
    vImagePixelCount *hist[4] = { h0, h1, h2, h3 };
    err = vImageHistogramCalculation_ARGB8888(src, hist, kvImageNoFlags);
    if (err != kvImageNoError) return err;

    uint8_t lut0[256], lut1[256], lut2[256], lut3[256];
    build_stretch_lut(h0, lut0);
    build_stretch_lut(h1, lut1);
    build_stretch_lut(h2, lut2);
    build_stretch_lut(h3, lut3);

    int leave_alpha = (flags & kvImageLeaveAlphaUnchanged) != 0;
    return vImageTableLookUp_ARGB8888(src, dest,
                                      leave_alpha ? NULL : lut0,
                                      lut1, lut2, lut3, flags);
}

vImage_Error vImageMatrixMultiply_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const int16_t matrix[16],
    int32_t divisor,
    const int16_t *pre_bias,
    const int32_t *post_bias,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (!matrix) return kvImageNullPointerArgument;
    if (divisor == 0) return kvImageInvalidParameter;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    int32_t pb[4] = {
        pre_bias ? pre_bias[0] : 0,
        pre_bias ? pre_bias[1] : 0,
        pre_bias ? pre_bias[2] : 0,
        pre_bias ? pre_bias[3] : 0
    };
    int32_t qb[4] = {
        post_bias ? post_bias[0] : 0,
        post_bias ? post_bias[1] : 0,
        post_bias ? post_bias[2] : 0,
        post_bias ? post_bias[3] : 0
    };

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            int32_t v0 = (int32_t)s[0] + pb[0];
            int32_t v1 = (int32_t)s[1] + pb[1];
            int32_t v2 = (int32_t)s[2] + pb[2];
            int32_t v3 = (int32_t)s[3] + pb[3];
            uint8_t out[4];
            for (int c = 0; c < 4; c++) {
                int64_t acc = (int64_t)v0 * matrix[0 * 4 + c] +
                              (int64_t)v1 * matrix[1 * 4 + c] +
                              (int64_t)v2 * matrix[2 * 4 + c] +
                              (int64_t)v3 * matrix[3 * 4 + c] +
                              (int64_t)qb[c];
                out[c] = vimg_clamp_u8_double((double)acc / (double)divisor);
            }
            memcpy(d, out, 4);
            s += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageMatrixMultiply_ARGB8888ToPlanar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const int16_t matrix[4],
    int32_t divisor,
    const int16_t pre_bias[4],
    int32_t post_bias,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 1);
    if (err != kvImageNoError) return err;
    if (!matrix) return kvImageNullPointerArgument;
    if (divisor == 0) return kvImageInvalidParameter;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    int32_t pb[4] = {
        pre_bias ? pre_bias[0] : 0,
        pre_bias ? pre_bias[1] : 0,
        pre_bias ? pre_bias[2] : 0,
        pre_bias ? pre_bias[3] : 0
    };

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            int64_t acc = (int64_t)((int32_t)s[0] + pb[0]) * matrix[0] +
                          (int64_t)((int32_t)s[1] + pb[1]) * matrix[1] +
                          (int64_t)((int32_t)s[2] + pb[2]) * matrix[2] +
                          (int64_t)((int32_t)s[3] + pb[3]) * matrix[3] +
                          (int64_t)post_bias;
            d[x] = vimg_clamp_u8_double((double)acc / (double)divisor);
            s += 4;
        }
    }
    return kvImageNoError;
}
