/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"
#include <libyuv.h>
#include <limits.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double vimg_lanczos3(double x) {
    x = fabs(x);
    if (x == 0.0) return 1.0;
    if (x >= 3.0) return 0.0;
    double px = M_PI * x;
    return 3.0 * sin(px) * sin(px / 3.0) / (px * px);
}

static void vimg_resample_lanczos(const double *src, int n, double *dst, int m) {
    double scale = (double)m / (double)n;
    int down = m < n;
    for (int i = 0; i < m; i++) {
        double center = (i + 0.5) / scale - 0.5;
        double support = 3.0 * (down ? 1.0 / scale : 1.0);
        int lo = (int)floor(center - support) - 1;
        int hi = (int)ceil(center + support) + 1;
        double acc = 0.0, wsum = 0.0;
        for (int j = lo; j <= hi; j++) {
            double w = vimg_lanczos3((j - center) * (down ? scale : 1.0));
            if (w == 0.0) continue;
            int jc = j < 0 ? 0 : (j >= n ? n - 1 : j);
            acc += w * src[jc];
            wsum += w;
        }
        dst[i] = wsum != 0.0 ? acc / wsum : 0.0;
    }
}

static void vimg_resample_linear(const double *src, int n, double *dst, int m) {
    double scale = (double)n / (double)m;
    for (int i = 0; i < m; i++) {
        double pos = (i + 0.5) * scale - 0.5;
        if (pos < 0.0) pos = 0.0;
        int j = (int)floor(pos);
        double t = pos - (double)j;
        double a = src[j < n ? j : n - 1];
        double b = src[j + 1 < n ? j + 1 : n - 1];
        dst[i] = a + (b - a) * t;
    }
}

static size_t scale_temp_bytes(const vImage_Buffer *src, const vImage_Buffer *dest, size_t channels) {
    size_t sw = (size_t)src->width, sh = (size_t)src->height;
    size_t dw = (size_t)dest->width, dh = (size_t)dest->height;
    size_t lineMax = sw > sh ? sw : sh;
    if (dw > lineMax) lineMax = dw;
    if (dh > lineMax) lineMax = dh;
    if (lineMax == 0) lineMax = 1;
    return (dw * sh * channels + lineMax * 4u) * sizeof(double) + 64u;
}

vImage_Error vImageScale_ARGB8888(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  void *tempBuffer,
                                  vImage_Flags flags) {
    if (!src || !dest) return kvImageNullPointerArgument;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)scale_temp_bytes(src, dest, 4);
    }
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (src->width == 0 || src->height == 0 || dest->width == 0 || dest->height == 0)
        return kvImageNoError;

    int highQuality = (flags & kvImageHighQualityResampling) != 0;
    int useLanczos = highQuality || (dest->width < src->width || dest->height < src->height);

    /* Fast path: delegate upscale/copy to upstream libyuv ARGBScale (SIMD) */
    if (!useLanczos &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        dest->width <= (vImagePixelCount)INT_MAX && dest->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX &&
        src->data != dest->data) {
        if (ARGBScale((const uint8_t *)src->data, (int)src->rowBytes,
                      (int)src->width, (int)src->height,
                      (uint8_t *)dest->data, (int)dest->rowBytes,
                      (int)dest->width, (int)dest->height, kFilterBilinear) == 0) {
            return kvImageNoError;
        }
    }

    /* Lanczos3 (matches Apple default downscale & kvImageHighQualityResampling) or linear */
    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    size_t lineMax = (size_t)(sw > sh ? sw : sh);
    if ((size_t)dw > lineMax) lineMax = (size_t)dw;
    if ((size_t)dh > lineMax) lineMax = (size_t)dh;

    size_t need = scale_temp_bytes(src, dest, 4);
    void *owned = NULL;
    uint8_t *scratch = (uint8_t *)tempBuffer;
    if (!scratch) {
        owned = malloc(need);
        if (!owned) return kvImageMemoryAllocationError;
        scratch = (uint8_t *)owned;
    }
    uintptr_t aligned = ((uintptr_t)scratch + 7u) & ~(uintptr_t)7u;
    double *tmp = (double *)aligned;
    double *lines = tmp + (size_t)dw * (size_t)sh * 4u;
    double *rowIn = lines;
    double *rowOut = lines + lineMax;
    double *colIn = lines + 2 * lineMax;
    double *colOut = lines + 3 * lineMax;

    for (int y = 0; y < sh; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        for (int c = 0; c < 4; c++) {
            for (int x = 0; x < sw; x++) rowIn[x] = s[x * 4 + c];
            if (useLanczos) vimg_resample_lanczos(rowIn, sw, rowOut, dw);
            else vimg_resample_linear(rowIn, sw, rowOut, dw);
            for (int x = 0; x < dw; x++) tmp[((size_t)y * (size_t)dw + (size_t)x) * 4u + (size_t)c] = rowOut[x];
        }
    }
    for (int x = 0; x < dw; x++) {
        for (int c = 0; c < 4; c++) {
            for (int y = 0; y < sh; y++) colIn[y] = tmp[((size_t)y * (size_t)dw + (size_t)x) * 4u + (size_t)c];
            if (useLanczos) vimg_resample_lanczos(colIn, sh, colOut, dh);
            else vimg_resample_linear(colIn, sh, colOut, dh);
            for (int y = 0; y < dh; y++) {
                ((uint8_t *)dest->data + (size_t)y * dest->rowBytes)[x * 4 + c] =
                    vimg_clamp_u8_double(colOut[y]);
            }
        }
    }
    free(owned);
    return kvImageNoError;
}

vImage_Error vImageScale_Planar8(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer,
                                 vImage_Flags flags) {
    if (!src || !dest) return kvImageNullPointerArgument;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)scale_temp_bytes(src, dest, 1);
    }
    vImage_Error err = vimg_check_buf(src, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 1);
    if (err != kvImageNoError) return err;
    if (src->width == 0 || src->height == 0 || dest->width == 0 || dest->height == 0)
        return kvImageNoError;

    int highQuality = (flags & kvImageHighQualityResampling) != 0;
    int useLanczos = highQuality || (dest->width < src->width || dest->height < src->height);
    if (!useLanczos &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        dest->width <= (vImagePixelCount)INT_MAX && dest->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX &&
        src->data != dest->data) {
        ScalePlane((const uint8_t *)src->data, (int)src->rowBytes,
                   (int)src->width, (int)src->height,
                   (uint8_t *)dest->data, (int)dest->rowBytes,
                   (int)dest->width, (int)dest->height, kFilterBilinear);
        return kvImageNoError;
    }

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    size_t lineMax = (size_t)(sw > sh ? sw : sh);
    if ((size_t)dw > lineMax) lineMax = (size_t)dw;
    if ((size_t)dh > lineMax) lineMax = (size_t)dh;

    void *owned = NULL;
    uint8_t *scratch = (uint8_t *)tempBuffer;
    if (!scratch) {
        owned = malloc(scale_temp_bytes(src, dest, 1));
        if (!owned) return kvImageMemoryAllocationError;
        scratch = (uint8_t *)owned;
    }
    uintptr_t aligned = ((uintptr_t)scratch + 7u) & ~(uintptr_t)7u;
    double *tmp = (double *)aligned;
    double *lines = tmp + (size_t)dw * (size_t)sh;
    double *rowIn = lines, *rowOut = lines + lineMax;
    double *colIn = lines + 2 * lineMax, *colOut = lines + 3 * lineMax;

    for (int y = 0; y < sh; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        for (int x = 0; x < sw; x++) rowIn[x] = s[x];
        if (useLanczos) vimg_resample_lanczos(rowIn, sw, rowOut, dw);
        else vimg_resample_linear(rowIn, sw, rowOut, dw);
        for (int x = 0; x < dw; x++) tmp[(size_t)y * (size_t)dw + (size_t)x] = rowOut[x];
    }
    for (int x = 0; x < dw; x++) {
        for (int y = 0; y < sh; y++) colIn[y] = tmp[(size_t)y * (size_t)dw + (size_t)x];
        if (useLanczos) vimg_resample_lanczos(colIn, sh, colOut, dh);
        else vimg_resample_linear(colIn, sh, colOut, dh);
        for (int y = 0; y < dh; y++)
            ((uint8_t *)dest->data + (size_t)y * dest->rowBytes)[x] = vimg_clamp_u8_double(colOut[y]);
    }
    free(owned);
    return kvImageNoError;
}

static vImage_Error scale_float_generic(const vImage_Buffer *src,
                                        const vImage_Buffer *dest,
                                        void *tempBuffer,
                                        vImage_Flags flags,
                                        int channels) {
    if (!src || !dest) return kvImageNullPointerArgument;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)scale_temp_bytes(src, dest, (size_t)channels);
    }
    vImage_Error err = vimg_check_buf(src, (size_t)channels * sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, (size_t)channels * sizeof(float));
    if (err != kvImageNoError) return err;
    if (src->width == 0 || src->height == 0 || dest->width == 0 || dest->height == 0)
        return kvImageNoError;

    int highQuality = (flags & kvImageHighQualityResampling) != 0;
    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    size_t lineMax = (size_t)(sw > sh ? sw : sh);
    if ((size_t)dw > lineMax) lineMax = (size_t)dw;
    if ((size_t)dh > lineMax) lineMax = (size_t)dh;

    void *owned = NULL;
    uint8_t *scratch = (uint8_t *)tempBuffer;
    if (!scratch) {
        owned = malloc(scale_temp_bytes(src, dest, (size_t)channels));
        if (!owned) return kvImageMemoryAllocationError;
        scratch = (uint8_t *)owned;
    }
    uintptr_t aligned = ((uintptr_t)scratch + 7u) & ~(uintptr_t)7u;
    double *tmp = (double *)aligned;
    double *lines = tmp + (size_t)dw * (size_t)sh * (size_t)channels;
    double *rowIn = lines, *rowOut = lines + lineMax;
    double *colIn = lines + 2 * lineMax, *colOut = lines + 3 * lineMax;

    for (int y = 0; y < sh; y++) {
        const float *s = (const float *)((const uint8_t *)src->data + (size_t)y * src->rowBytes);
        for (int c = 0; c < channels; c++) {
            for (int x = 0; x < sw; x++) rowIn[x] = (double)s[x * channels + c];
            if (highQuality) vimg_resample_lanczos(rowIn, sw, rowOut, dw);
            else vimg_resample_linear(rowIn, sw, rowOut, dw);
            for (int x = 0; x < dw; x++)
                tmp[((size_t)y * (size_t)dw + (size_t)x) * (size_t)channels + (size_t)c] = rowOut[x];
        }
    }
    for (int x = 0; x < dw; x++) {
        for (int c = 0; c < channels; c++) {
            for (int y = 0; y < sh; y++)
                colIn[y] = tmp[((size_t)y * (size_t)dw + (size_t)x) * (size_t)channels + (size_t)c];
            if (highQuality) vimg_resample_lanczos(colIn, sh, colOut, dh);
            else vimg_resample_linear(colIn, sh, colOut, dh);
            for (int y = 0; y < dh; y++) {
                float *d = (float *)((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
                d[x * channels + c] = (float)colOut[y];
            }
        }
    }
    free(owned);
    return kvImageNoError;
}

vImage_Error vImageScale_PlanarF(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer,
                                 vImage_Flags flags) {
    return scale_float_generic(src, dest, tempBuffer, flags, 1);
}

vImage_Error vImageScale_ARGBFFFF(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  void *tempBuffer,
                                  vImage_Flags flags) {
    return scale_float_generic(src, dest, tempBuffer, flags, 4);
}

vImage_Error vImageRotate90_ARGB8888(const vImage_Buffer *src,
                                     const vImage_Buffer *dest,
                                     uint8_t rotationConstant,
                                     const Pixel_8888 backColor,
                                     vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;

    uint8_t rot = rotationConstant & 3u;
    vImagePixelCount rot_w = (rot & 1u) ? src->height : src->width;
    vImagePixelCount rot_h = (rot & 1u) ? src->width : src->height;

    /* Fast path: exact dimension match -> upstream libyuv ARGBRotate (NEON/SSE2) */
    if (dest->width == rot_w && dest->height == rot_h &&
        src->data != dest->data &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX) {
        /* Apple kRotate90DegreesCounterClockwise=1 -> libyuv kRotate270;
         * Apple kRotate90DegreesClockwise=3 -> libyuv kRotate90. */
        enum RotationMode mode = kRotate0;
        if (rot == 1) mode = kRotate270;
        else if (rot == 2) mode = kRotate180;
        else if (rot == 3) mode = kRotate90;
        if (ARGBRotate((const uint8_t *)src->data, (int)src->rowBytes,
                       (uint8_t *)dest->data, (int)dest->rowBytes,
                       (int)src->width, (int)src->height, mode) == 0) {
            return kvImageNoError;
        }
    }

    /* General path (handles mismatched dest dimensions / centered crop / backColor fill) */
    if (backColor) {
        vImageBufferFill_ARGB8888(dest, backColor, kvImageNoFlags);
    }
    int64_t off_x = ((int64_t)dest->width - (int64_t)rot_w) / 2;
    int64_t off_y = ((int64_t)dest->height - (int64_t)rot_h) / 2;

    for (vImagePixelCount dy = 0; dy < dest->height; dy++) {
        int64_t ry = (int64_t)dy - off_y;
        if (ry < 0 || ry >= (int64_t)rot_h) continue;
        uint8_t *drow = (uint8_t *)dest->data + (size_t)dy * dest->rowBytes;
        for (vImagePixelCount dx = 0; dx < dest->width; dx++) {
            int64_t rx = (int64_t)dx - off_x;
            if (rx < 0 || rx >= (int64_t)rot_w) continue;
            int64_t sx = 0, sy = 0;
            if (rot == 0) {
                sx = rx; sy = ry;
            } else if (rot == 1) { /* 90 CCW */
                sx = (int64_t)src->width - 1 - ry;
                sy = rx;
            } else if (rot == 2) { /* 180 */
                sx = (int64_t)src->width - 1 - rx;
                sy = (int64_t)src->height - 1 - ry;
            } else { /* 3: 90 CW */
                sx = ry;
                sy = (int64_t)src->height - 1 - rx;
            }
            const uint8_t *spx = (const uint8_t *)src->data + (size_t)sy * src->rowBytes + (size_t)sx * 4u;
            memcpy(drow + (size_t)dx * 4u, spx, 4);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageHorizontalReflect_ARGB8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    if (src->width == 0 || src->height == 0) return kvImageNoError;

    /* Fast path: upstream libyuv ARGBMirror (SIMD NEON/SSE2) */
    if (src->data != dest->data &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX) {
        if (ARGBMirror((const uint8_t *)src->data, (int)src->rowBytes,
                       (uint8_t *)dest->data, (int)dest->rowBytes,
                       (int)src->width, (int)src->height) == 0) {
            return kvImageNoError;
        }
    }

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        if (s == d) {
            for (vImagePixelCount x = 0; x < src->width / 2; x++) {
                vImagePixelCount rx = src->width - 1 - x;
                uint8_t tmp[4];
                memcpy(tmp, d + (size_t)x * 4u, 4);
                memcpy(d + (size_t)x * 4u, d + (size_t)rx * 4u, 4);
                memcpy(d + (size_t)rx * 4u, tmp, 4);
            }
        } else {
            for (vImagePixelCount x = 0; x < src->width; x++) {
                vImagePixelCount rx = src->width - 1 - x;
                memcpy(d + (size_t)x * 4u, s + (size_t)rx * 4u, 4);
            }
        }
    }
    return kvImageNoError;
}

vImage_Error vImageVerticalReflect_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    if (src->width == 0 || src->height == 0) return kvImageNoError;
    size_t row_len = (size_t)src->width * 4u;

    if (src->data == dest->data) {
        uint8_t *tmp = (uint8_t *)malloc(row_len);
        if (!tmp) return kvImageMemoryAllocationError;
        for (vImagePixelCount y = 0; y < src->height / 2; y++) {
            vImagePixelCount ry = src->height - 1 - y;
            uint8_t *r0 = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
            uint8_t *r1 = (uint8_t *)dest->data + (size_t)ry * dest->rowBytes;
            memcpy(tmp, r0, row_len);
            memcpy(r0, r1, row_len);
            memcpy(r1, tmp, row_len);
        }
        free(tmp);
    } else {
        for (vImagePixelCount y = 0; y < src->height; y++) {
            vImagePixelCount ry = src->height - 1 - y;
            const uint8_t *s = (const uint8_t *)src->data + (size_t)ry * src->rowBytes;
            uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
            memcpy(d, s, row_len);
        }
    }
    return kvImageNoError;
}

static void sample_bilinear_argb8888(const vImage_Buffer *src, double sx, double sy,
                                     const Pixel_8888 backColor, vImage_Flags flags,
                                     uint8_t out[4]) {
    int sw = (int)src->width, sh = (int)src->height;
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    if (!edge_extend && (sx < 0.0 || sy < 0.0 || sx > (double)(sw - 1) || sy > (double)(sh - 1))) {
        if (backColor) memcpy(out, backColor, 4);
        else memset(out, 0, 4);
        return;
    }
    int x0 = (int)floor(sx), y0 = (int)floor(sy);
    double fx = sx - (double)x0, fy = sy - (double)y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    if (x0 < 0) x0 = 0;
    if (x0 >= sw) x0 = sw - 1;
    if (x1 < 0) x1 = 0;
    if (x1 >= sw) x1 = sw - 1;
    if (y0 < 0) y0 = 0;
    if (y0 >= sh) y0 = sh - 1;
    if (y1 < 0) y1 = 0;
    if (y1 >= sh) y1 = sh - 1;

    const uint8_t *p00 = (const uint8_t *)src->data + (size_t)y0 * src->rowBytes + (size_t)x0 * 4u;
    const uint8_t *p10 = (const uint8_t *)src->data + (size_t)y0 * src->rowBytes + (size_t)x1 * 4u;
    const uint8_t *p01 = (const uint8_t *)src->data + (size_t)y1 * src->rowBytes + (size_t)x0 * 4u;
    const uint8_t *p11 = (const uint8_t *)src->data + (size_t)y1 * src->rowBytes + (size_t)x1 * 4u;

    double w00 = (1.0 - fx) * (1.0 - fy);
    double w10 = fx * (1.0 - fy);
    double w01 = (1.0 - fx) * fy;
    double w11 = fx * fy;
    for (int c = 0; c < 4; c++) {
        double v = w00 * p00[c] + w10 * p10[c] + w01 * p01[c] + w11 * p11[c];
        out[c] = vimg_clamp_u8_double(v);
    }
}

vImage_Error vImageAffineWarp_ARGB8888(const vImage_Buffer *src,
                                       const vImage_Buffer *dest,
                                       void *tempBuffer,
                                       const vImage_AffineTransform *transform,
                                       const Pixel_8888 backColor,
                                       vImage_Flags flags) {
    (void)tempBuffer;
    if (!src || !dest) return kvImageNullPointerArgument;
    if (flags & kvImageGetTempBufferSize) {
        return 64;
    }
    if (!transform) return kvImageNullPointerArgument;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;

    double a = transform->a, b = transform->b;
    double c = transform->c, d = transform->d;
    double tx = transform->tx, ty = transform->ty;
    double det = a * d - b * c;
    if (fabs(det) < 1e-12) return kvImageInvalidParameter;
    double inv_det = 1.0 / det;

    /* Invert: [x_dst, y_dst] = [x_src, y_src] * [a b; c d] + [tx ty] */
    for (vImagePixelCount y = 0; y < dest->height; y++) {
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        double dy = (double)y - ty;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            double dx = (double)x - tx;
            double sx = (d * dx - c * dy) * inv_det;
            double sy = (-b * dx + a * dy) * inv_det;
            sample_bilinear_argb8888(src, sx, sy, backColor, flags, drow + (size_t)x * 4u);
        }
    }
    return kvImageNoError;
}

typedef struct vimg_filter_impl {
    float scale;
    vImage_Flags flags;
} vimg_filter_impl;

ResamplingFilter vImageNewResamplingFilter(float scale, vImage_Flags flags) {
    vimg_filter_impl *f = (vimg_filter_impl *)malloc(sizeof(vimg_filter_impl));
    if (!f) return NULL;
    f->scale = scale;
    f->flags = flags;
    return (ResamplingFilter)f;
}

void vImageDestroyResamplingFilter(ResamplingFilter filter) {
    free(filter);
}

vImage_Error vImageHorizontalShear_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImagePixelCount srcOffsetToROI_X,
                                            vImagePixelCount srcOffsetToROI_Y,
                                            float xTranslate,
                                            float shearSlope,
                                            ResamplingFilter filter,
                                            const Pixel_8888 backColor,
                                            vImage_Flags flags) {
    (void)filter;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < dest->height; y++) {
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        double sy = (double)(y + srcOffsetToROI_Y);
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            double sx = (double)(x + srcOffsetToROI_X) - (double)xTranslate - (double)shearSlope * (double)y;
            sample_bilinear_argb8888(src, sx, sy, backColor, flags, drow + (size_t)x * 4u);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageVerticalShear_ARGB8888(const vImage_Buffer *src,
                                          const vImage_Buffer *dest,
                                          vImagePixelCount srcOffsetToROI_X,
                                          vImagePixelCount srcOffsetToROI_Y,
                                          float yTranslate,
                                          float shearSlope,
                                          ResamplingFilter filter,
                                          const Pixel_8888 backColor,
                                          vImage_Flags flags) {
    (void)filter;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < dest->height; y++) {
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            double sx = (double)(x + srcOffsetToROI_X);
            double sy = (double)(y + srcOffsetToROI_Y) - (double)yTranslate - (double)shearSlope * (double)x;
            sample_bilinear_argb8888(src, sx, sy, backColor, flags, drow + (size_t)x * 4u);
        }
    }
    return kvImageNoError;
}
