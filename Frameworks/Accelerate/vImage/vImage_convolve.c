/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"

static vImage_Error validate_convolve(const vImage_Buffer *src,
                                      const vImage_Buffer *dest,
                                      size_t bpp,
                                      vImagePixelCount offX,
                                      vImagePixelCount offY,
                                      uint32_t kh,
                                      uint32_t kw,
                                      vImage_Flags flags) {
    if (!src || !dest) return kvImageNullPointerArgument;
    if (kh == 0 || kw == 0 || (kh & 1u) == 0 || (kw & 1u) == 0)
        return kvImageInvalidKernelSize;
    vImage_Flags edge_mask = kvImageEdgeExtend | kvImageBackgroundColorFill |
                             kvImageCopyInPlace | kvImageTruncateKernel;
    if (!(flags & kvImageGetTempBufferSize) && (flags & edge_mask) == 0)
        return kvImageInvalidEdgeStyle;
    if (flags & kvImageGetTempBufferSize)
        return kvImageNoError;

    vImage_Error err = vimg_check_buf(src, bpp);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, bpp);
    if (err != kvImageNoError) return err;
    if (offX + dest->width > src->width || offY + dest->height > src->height)
        return kvImageRoiLargerThanInputBuffer;
    return kvImageNoError;
}

static inline int clamp_coord(int v, int limit) {
    if (v < 0) return 0;
    if (v >= limit) return limit - 1;
    return v;
}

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
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, 4, srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernel_height, kernel_width, flags);
    if (err != kvImageNoError) return err;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)((size_t)dest->width * (size_t)dest->height * 4u + 64u);
    }
    if (!kernel) return kvImageNullPointerArgument;
    if ((flags & kvImageBackgroundColorFill) && !backgroundColor)
        return kvImageNullPointerArgument;

    int32_t div = divisor;
    if (div == 0) {
        for (uint32_t i = 0; i < kernel_height * kernel_width; i++) div += kernel[i];
        if (div == 0) div = 1;
    }

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    int ox = (int)srcOffsetToROI_X, oy = (int)srcOffsetToROI_Y;
    int rx = (int)(kernel_width / 2u), ry = (int)(kernel_height / 2u);
    int leave_alpha = (flags & kvImageLeaveAlphaUnchanged) != 0;
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    int bg_fill     = (flags & kvImageBackgroundColorFill) != 0;
    int copy_in     = (flags & kvImageCopyInPlace) != 0;

    size_t out_bytes = (size_t)dw * (size_t)dh * 4u;
    void *owned = NULL;
    uint8_t *tmp = (src->data == dest->data) ? (uint8_t *)tempBuffer : NULL;
    if (src->data == dest->data && !tmp) {
        owned = malloc(out_bytes + 64u);
        if (!owned) return kvImageMemoryAllocationError;
        tmp = (uint8_t *)owned;
    }

    for (int y = 0; y < dh; y++) {
        uint8_t *drow = tmp ? (tmp + (size_t)y * (size_t)dw * 4u)
                            : ((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
        int sy_center = y + oy;
        for (int x = 0; x < dw; x++) {
            int sx_center = x + ox;
            const uint8_t *center_px = (const uint8_t *)src->data +
                                       (size_t)sy_center * src->rowBytes + (size_t)sx_center * 4u;
            if (copy_in && (sx_center - rx < 0 || sx_center + rx >= sw ||
                            sy_center - ry < 0 || sy_center + ry >= sh)) {
                memcpy(drow + (size_t)x * 4u, center_px, 4);
                continue;
            }
            int64_t acc[4] = {0, 0, 0, 0};
            for (int ky = -ry; ky <= ry; ky++) {
                int sy = sy_center + ky;
                int sy_oob = (sy < 0 || sy >= sh);
                int sy_c = clamp_coord(sy, sh);
                const uint8_t *srow = (const uint8_t *)src->data + (size_t)sy_c * src->rowBytes;
                for (int kx = -rx; kx <= rx; kx++) {
                    int sx = sx_center + kx;
                    int oob = sy_oob || (sx < 0 || sx >= sw);
                    int32_t w = kernel[(ky + ry) * (int)kernel_width + (kx + rx)];
                    const uint8_t *px;
                    if (!oob) {
                        px = srow + (size_t)sx * 4u;
                    } else if (edge_extend) {
                        px = srow + (size_t)clamp_coord(sx, sw) * 4u;
                    } else if (bg_fill) {
                        px = backgroundColor;
                    } else {
                        continue;
                    }
                    acc[0] += (int64_t)px[0] * w;
                    acc[1] += (int64_t)px[1] * w;
                    acc[2] += (int64_t)px[2] * w;
                    acc[3] += (int64_t)px[3] * w;
                }
            }
            for (int c = 0; c < 4; c++) {
                if (c == 0 && leave_alpha) {
                    drow[(size_t)x * 4u] = center_px[0];
                } else {
                    double v = (double)acc[c] / (double)div;
                    drow[(size_t)x * 4u + (size_t)c] = vimg_clamp_u8_double(v);
                }
            }
        }
    }

    if (tmp) {
        for (int y = 0; y < dh; y++) {
            memcpy((uint8_t *)dest->data + (size_t)y * dest->rowBytes,
                   tmp + (size_t)y * (size_t)dw * 4u, (size_t)dw * 4u);
        }
    }
    free(owned);
    return kvImageNoError;
}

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
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, 1, srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernel_height, kernel_width, flags);
    if (err != kvImageNoError) return err;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)((size_t)dest->width * (size_t)dest->height + 64u);
    }
    if (!kernel) return kvImageNullPointerArgument;

    int32_t div = divisor;
    if (div == 0) {
        for (uint32_t i = 0; i < kernel_height * kernel_width; i++) div += kernel[i];
        if (div == 0) div = 1;
    }

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    int ox = (int)srcOffsetToROI_X, oy = (int)srcOffsetToROI_Y;
    int rx = (int)(kernel_width / 2u), ry = (int)(kernel_height / 2u);
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    int bg_fill     = (flags & kvImageBackgroundColorFill) != 0;
    int copy_in     = (flags & kvImageCopyInPlace) != 0;

    void *owned = NULL;
    uint8_t *tmp = (src->data == dest->data) ? (uint8_t *)tempBuffer : NULL;
    if (src->data == dest->data && !tmp) {
        owned = malloc((size_t)dw * (size_t)dh + 64u);
        if (!owned) return kvImageMemoryAllocationError;
        tmp = (uint8_t *)owned;
    }

    for (int y = 0; y < dh; y++) {
        uint8_t *drow = tmp ? (tmp + (size_t)y * (size_t)dw)
                            : ((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
        int sy_center = y + oy;
        for (int x = 0; x < dw; x++) {
            int sx_center = x + ox;
            uint8_t center_v = ((const uint8_t *)src->data + (size_t)sy_center * src->rowBytes)[sx_center];
            if (copy_in && (sx_center - rx < 0 || sx_center + rx >= sw ||
                            sy_center - ry < 0 || sy_center + ry >= sh)) {
                drow[x] = center_v;
                continue;
            }
            int64_t acc = 0;
            for (int ky = -ry; ky <= ry; ky++) {
                int sy = sy_center + ky;
                int sy_oob = (sy < 0 || sy >= sh);
                const uint8_t *srow = (const uint8_t *)src->data + (size_t)clamp_coord(sy, sh) * src->rowBytes;
                for (int kx = -rx; kx <= rx; kx++) {
                    int sx = sx_center + kx;
                    int oob = sy_oob || (sx < 0 || sx >= sw);
                    int32_t w = kernel[(ky + ry) * (int)kernel_width + (kx + rx)];
                    uint8_t v;
                    if (!oob) v = srow[sx];
                    else if (edge_extend) v = srow[clamp_coord(sx, sw)];
                    else if (bg_fill) v = backgroundColor;
                    else continue;
                    acc += (int64_t)v * w;
                }
            }
            drow[x] = vimg_clamp_u8_double((double)acc / (double)div);
        }
    }

    if (tmp) {
        for (int y = 0; y < dh; y++) {
            memcpy((uint8_t *)dest->data + (size_t)y * dest->rowBytes,
                   tmp + (size_t)y * (size_t)dw, (size_t)dw);
        }
    }
    free(owned);
    return kvImageNoError;
}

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
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, sizeof(float), srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernel_height, kernel_width, flags);
    if (err != kvImageNoError) return err;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)((size_t)dest->width * (size_t)dest->height * sizeof(float) + 64u);
    }
    if (!kernel) return kvImageNullPointerArgument;

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    int ox = (int)srcOffsetToROI_X, oy = (int)srcOffsetToROI_Y;
    int rx = (int)(kernel_width / 2u), ry = (int)(kernel_height / 2u);
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    int bg_fill     = (flags & kvImageBackgroundColorFill) != 0;
    int copy_in     = (flags & kvImageCopyInPlace) != 0;

    void *owned = NULL;
    float *tmp = (src->data == dest->data) ? (float *)tempBuffer : NULL;
    if (src->data == dest->data && !tmp) {
        owned = malloc((size_t)dw * (size_t)dh * sizeof(float) + 64u);
        if (!owned) return kvImageMemoryAllocationError;
        tmp = (float *)owned;
    }

    for (int y = 0; y < dh; y++) {
        float *drow = tmp ? (tmp + (size_t)y * (size_t)dw)
                          : (float *)((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
        int sy_center = y + oy;
        for (int x = 0; x < dw; x++) {
            int sx_center = x + ox;
            float center_v = ((const float *)((const uint8_t *)src->data + (size_t)sy_center * src->rowBytes))[sx_center];
            if (copy_in && (sx_center - rx < 0 || sx_center + rx >= sw ||
                            sy_center - ry < 0 || sy_center + ry >= sh)) {
                drow[x] = center_v;
                continue;
            }
            double acc = 0.0;
            for (int ky = -ry; ky <= ry; ky++) {
                int sy = sy_center + ky;
                int sy_oob = (sy < 0 || sy >= sh);
                const float *srow = (const float *)((const uint8_t *)src->data + (size_t)clamp_coord(sy, sh) * src->rowBytes);
                for (int kx = -rx; kx <= rx; kx++) {
                    int sx = sx_center + kx;
                    int oob = sy_oob || (sx < 0 || sx >= sw);
                    double w = (double)kernel[(ky + ry) * (int)kernel_width + (kx + rx)];
                    double v;
                    if (!oob) v = (double)srow[sx];
                    else if (edge_extend) v = (double)srow[clamp_coord(sx, sw)];
                    else if (bg_fill) v = (double)backgroundColor;
                    else continue;
                    acc += v * w;
                }
            }
            drow[x] = (float)acc;
        }
    }

    if (tmp) {
        for (int y = 0; y < dh; y++) {
            memcpy((uint8_t *)dest->data + (size_t)y * dest->rowBytes,
                   tmp + (size_t)y * (size_t)dw, (size_t)dw * sizeof(float));
        }
    }
    free(owned);
    return kvImageNoError;
}

vImage_Error vImageBoxConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    uint32_t kernel_height,
    uint32_t kernel_width,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, 4, srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernel_height, kernel_width, flags);
    if (err != kvImageNoError) return err;
    size_t horiz_bytes = (size_t)src->height * (size_t)dest->width * 4u * sizeof(int32_t) + 64u;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)horiz_bytes;
    }
    if ((flags & kvImageBackgroundColorFill) && !backgroundColor)
        return kvImageNullPointerArgument;

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    int ox = (int)srcOffsetToROI_X, oy = (int)srcOffsetToROI_Y;
    int rx = (int)(kernel_width / 2u), ry = (int)(kernel_height / 2u);
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    int bg_fill     = (flags & kvImageBackgroundColorFill) != 0;
    int copy_in     = (flags & kvImageCopyInPlace) != 0;
    int leave_alpha = (flags & kvImageLeaveAlphaUnchanged) != 0;

    void *owned = NULL;
    uint8_t *scratch = (uint8_t *)tempBuffer;
    if (!scratch) {
        owned = malloc(horiz_bytes);
        if (!owned) return kvImageMemoryAllocationError;
        scratch = (uint8_t *)owned;
    }
    uintptr_t aligned = ((uintptr_t)scratch + 3u) & ~(uintptr_t)3u;
    int32_t *horiz = (int32_t *)aligned;

    /* Pass 1: horizontal sum for every row in src */
    for (int y = 0; y < sh; y++) {
        const uint8_t *srow = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        int32_t *hrow = horiz + (size_t)y * (size_t)dw * 4u;
        for (int x = 0; x < dw; x++) {
            int sx_c = x + ox;
            int32_t sum[4] = {0, 0, 0, 0};
            for (int kx = -rx; kx <= rx; kx++) {
                int sx = sx_c + kx;
                const uint8_t *px;
                if (sx >= 0 && sx < sw) px = srow + (size_t)sx * 4u;
                else if (edge_extend) px = srow + (size_t)clamp_coord(sx, sw) * 4u;
                else if (bg_fill) px = backgroundColor;
                else continue;
                sum[0] += px[0]; sum[1] += px[1]; sum[2] += px[2]; sum[3] += px[3];
            }
            hrow[(size_t)x * 4u + 0] = sum[0];
            hrow[(size_t)x * 4u + 1] = sum[1];
            hrow[(size_t)x * 4u + 2] = sum[2];
            hrow[(size_t)x * 4u + 3] = sum[3];
        }
    }

    /* Pass 2: vertical sum and divide by kernel_width * kernel_height */
    int32_t area = (int32_t)(kernel_width * kernel_height);
    for (int y = 0; y < dh; y++) {
        int sy_c = y + oy;
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (int x = 0; x < dw; x++) {
            int sx_c = x + ox;
            const uint8_t *center_px = (const uint8_t *)src->data +
                                       (size_t)sy_c * src->rowBytes + (size_t)sx_c * 4u;
            if (copy_in && (sx_c - rx < 0 || sx_c + rx >= sw ||
                            sy_c - ry < 0 || sy_c + ry >= sh)) {
                memcpy(drow + (size_t)x * 4u, center_px, 4);
                continue;
            }
            int32_t sum[4] = {0, 0, 0, 0};
            for (int ky = -ry; ky <= ry; ky++) {
                int sy = sy_c + ky;
                if (sy >= 0 && sy < sh) {
                    const int32_t *h = horiz + ((size_t)sy * (size_t)dw + (size_t)x) * 4u;
                    sum[0] += h[0]; sum[1] += h[1]; sum[2] += h[2]; sum[3] += h[3];
                } else if (edge_extend) {
                    const int32_t *h = horiz + ((size_t)clamp_coord(sy, sh) * (size_t)dw + (size_t)x) * 4u;
                    sum[0] += h[0]; sum[1] += h[1]; sum[2] += h[2]; sum[3] += h[3];
                } else if (bg_fill) {
                    sum[0] += (int32_t)backgroundColor[0] * (int32_t)kernel_width;
                    sum[1] += (int32_t)backgroundColor[1] * (int32_t)kernel_width;
                    sum[2] += (int32_t)backgroundColor[2] * (int32_t)kernel_width;
                    sum[3] += (int32_t)backgroundColor[3] * (int32_t)kernel_width;
                }
            }
            for (int c = 0; c < 4; c++) {
                if (c == 0 && leave_alpha) drow[(size_t)x * 4u] = center_px[0];
                else drow[(size_t)x * 4u + (size_t)c] = vimg_clamp_u8_int((sum[c] + area / 2) / area);
            }
        }
    }
    free(owned);
    return kvImageNoError;
}

vImage_Error vImageTentConvolve_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    void *tempBuffer,
    vImagePixelCount srcOffsetToROI_X,
    vImagePixelCount srcOffsetToROI_Y,
    uint32_t kernel_height,
    uint32_t kernel_width,
    const Pixel_8888 backgroundColor,
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, 4, srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernel_height, kernel_width, flags);
    if (err != kvImageNoError) return err;
    size_t need = (size_t)src->height * (size_t)dest->width * 4u * sizeof(float) + 64u;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)need;
    }

    /* Separable 1D tent weights: w[i] = min(i+1, K-i), normalized by sum = ((K+1)/2)^2 */
    float *kx = (float *)malloc((size_t)kernel_width * sizeof(float));
    float *ky = (float *)malloc((size_t)kernel_height * sizeof(float));
    if (!kx || !ky) { free(kx); free(ky); return kvImageMemoryAllocationError; }

    float sx = 0.0f, sy = 0.0f;
    for (uint32_t i = 0; i < kernel_width; i++) {
        uint32_t a = i + 1u, b = kernel_width - i;
        kx[i] = (float)(a < b ? a : b);
        sx += kx[i];
    }
    for (uint32_t i = 0; i < kernel_width; i++) kx[i] /= sx;
    for (uint32_t i = 0; i < kernel_height; i++) {
        uint32_t a = i + 1u, b = kernel_height - i;
        ky[i] = (float)(a < b ? a : b);
        sy += ky[i];
    }
    for (uint32_t i = 0; i < kernel_height; i++) ky[i] /= sy;

    err = vImageSepConvolve_ARGB8888(src, dest, tempBuffer,
                                     srcOffsetToROI_X, srcOffsetToROI_Y,
                                     kx, kernel_width, ky, kernel_height,
                                     0.0f, backgroundColor, flags);
    free(kx);
    free(ky);
    return err;
}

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
    vImage_Flags flags) {
    vImage_Error err = validate_convolve(src, dest, 4, srcOffsetToROI_X, srcOffsetToROI_Y,
                                         kernelY_width, kernelX_width, flags);
    if (err != kvImageNoError) return err;
    size_t need = (size_t)src->height * (size_t)dest->width * 4u * sizeof(float) + 64u;
    if (flags & kvImageGetTempBufferSize) {
        return (vImage_Error)need;
    }
    if (!kernelX || !kernelY) return kvImageNullPointerArgument;
    if ((flags & kvImageBackgroundColorFill) && !backgroundColor)
        return kvImageNullPointerArgument;

    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    int ox = (int)srcOffsetToROI_X, oy = (int)srcOffsetToROI_Y;
    int rx = (int)(kernelX_width / 2u), ry = (int)(kernelY_width / 2u);
    int edge_extend = (flags & kvImageEdgeExtend) != 0;
    int bg_fill     = (flags & kvImageBackgroundColorFill) != 0;
    int copy_in     = (flags & kvImageCopyInPlace) != 0;
    int leave_alpha = (flags & kvImageLeaveAlphaUnchanged) != 0;

    void *owned = NULL;
    uint8_t *scratch = (uint8_t *)tempBuffer;
    if (!scratch) {
        owned = malloc(need);
        if (!owned) return kvImageMemoryAllocationError;
        scratch = (uint8_t *)owned;
    }
    uintptr_t aligned = ((uintptr_t)scratch + 3u) & ~(uintptr_t)3u;
    float *horiz = (float *)aligned;

    float kx_sum = 0.0f;
    for (uint32_t i = 0; i < kernelX_width; i++) kx_sum += kernelX[i];

    for (int y = 0; y < sh; y++) {
        const uint8_t *srow = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        float *hrow = horiz + (size_t)y * (size_t)dw * 4u;
        for (int x = 0; x < dw; x++) {
            int sx_c = x + ox;
            double acc[4] = {0.0, 0.0, 0.0, 0.0};
            for (int kx = -rx; kx <= rx; kx++) {
                int sx = sx_c + kx;
                double w = (double)kernelX[kx + rx];
                const uint8_t *px;
                if (sx >= 0 && sx < sw) px = srow + (size_t)sx * 4u;
                else if (edge_extend) px = srow + (size_t)clamp_coord(sx, sw) * 4u;
                else if (bg_fill) px = backgroundColor;
                else continue;
                acc[0] += (double)px[0] * w;
                acc[1] += (double)px[1] * w;
                acc[2] += (double)px[2] * w;
                acc[3] += (double)px[3] * w;
            }
            hrow[(size_t)x * 4u + 0] = (float)acc[0];
            hrow[(size_t)x * 4u + 1] = (float)acc[1];
            hrow[(size_t)x * 4u + 2] = (float)acc[2];
            hrow[(size_t)x * 4u + 3] = (float)acc[3];
        }
    }

    for (int y = 0; y < dh; y++) {
        int sy_c = y + oy;
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (int x = 0; x < dw; x++) {
            int sx_c = x + ox;
            const uint8_t *center_px = (const uint8_t *)src->data +
                                       (size_t)sy_c * src->rowBytes + (size_t)sx_c * 4u;
            if (copy_in && (sx_c - rx < 0 || sx_c + rx >= sw ||
                            sy_c - ry < 0 || sy_c + ry >= sh)) {
                memcpy(drow + (size_t)x * 4u, center_px, 4);
                continue;
            }
            double acc[4] = {(double)bias, (double)bias, (double)bias, (double)bias};
            for (int ky = -ry; ky <= ry; ky++) {
                int sy = sy_c + ky;
                double w = (double)kernelY[ky + ry];
                if (sy >= 0 && sy < sh) {
                    const float *h = horiz + ((size_t)sy * (size_t)dw + (size_t)x) * 4u;
                    acc[0] += (double)h[0] * w;
                    acc[1] += (double)h[1] * w;
                    acc[2] += (double)h[2] * w;
                    acc[3] += (double)h[3] * w;
                } else if (edge_extend) {
                    const float *h = horiz + ((size_t)clamp_coord(sy, sh) * (size_t)dw + (size_t)x) * 4u;
                    acc[0] += (double)h[0] * w;
                    acc[1] += (double)h[1] * w;
                    acc[2] += (double)h[2] * w;
                    acc[3] += (double)h[3] * w;
                } else if (bg_fill) {
                    double bw = w * (double)kx_sum;
                    acc[0] += (double)backgroundColor[0] * bw;
                    acc[1] += (double)backgroundColor[1] * bw;
                    acc[2] += (double)backgroundColor[2] * bw;
                    acc[3] += (double)backgroundColor[3] * bw;
                }
            }
            for (int c = 0; c < 4; c++) {
                if (c == 0 && leave_alpha) drow[(size_t)x * 4u] = center_px[0];
                else drow[(size_t)x * 4u + (size_t)c] = vimg_clamp_u8_double(acc[c]);
            }
        }
    }
    free(owned);
    return kvImageNoError;
}
