/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"
#include <libyuv.h>
#include <limits.h>

vImage_Error vImagePremultiplyData_ARGB8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[0];
            d[0] = (uint8_t)a;
            d[1] = (uint8_t)((s[1] * a + 127u) / 255u);
            d[2] = (uint8_t)((s[2] * a + 127u) / 255u);
            d[3] = (uint8_t)((s[3] * a + 127u) / 255u);
            s += 4;
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImagePremultiplyData_RGBA8888(const vImage_Buffer *src,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[3];
            d[0] = (uint8_t)((s[0] * a + 127u) / 255u);
            d[1] = (uint8_t)((s[1] * a + 127u) / 255u);
            d[2] = (uint8_t)((s[2] * a + 127u) / 255u);
            d[3] = (uint8_t)a;
            s += 4;
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageUnpremultiplyData_ARGB8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[0];
            d[0] = (uint8_t)a;
            for (int c = 1; c < 4; c++) {
                unsigned v = 0;
                if (a) {
                    v = (s[c] * 255u + a / 2u) / a;
                    if (v > 255u) v = 255u;
                }
                d[c] = (uint8_t)v;
            }
            s += 4;
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageUnpremultiplyData_RGBA8888(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[3];
            for (int c = 0; c < 3; c++) {
                unsigned v = 0;
                if (a) {
                    v = (s[c] * 255u + a / 2u) / a;
                    if (v > 255u) v = 255u;
                }
                d[c] = (uint8_t)v;
            }
            d[3] = (uint8_t)a;
            s += 4;
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                       const vImage_Buffer *srcBottom,
                                       const vImage_Buffer *dest,
                                       vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcTop, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcBottom, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcTop->width != srcBottom->width || srcTop->height != srcBottom->height ||
        srcTop->width != dest->width || srcTop->height != dest->height)
        return kvImageBufferSizeMismatch;

    for (vImagePixelCount y = 0; y < srcTop->height; y++) {
        const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
        const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < srcTop->width; x++) {
            uint32_t at = t[0];
            uint32_t ab = b[0];
            uint32_t inv_at = 255u - at;
            uint32_t denom = at * 255u + ab * inv_at;
            uint32_t a_out = (denom + 127u) / 255u;
            if (a_out > 255u) a_out = 255u;
            d[0] = (uint8_t)a_out;
            if (denom == 0) {
                d[1] = d[2] = d[3] = 0;
            } else {
                for (int c = 1; c < 4; c++) {
                    uint32_t num = t[c] * at * 255u + b[c] * ab * inv_at;
                    uint32_t v = (num + denom / 2u) / denom;
                    if (v > 255u) v = 255u;
                    d[c] = (uint8_t)v;
                }
            }
            t += 4; b += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImagePremultipliedAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                                    const vImage_Buffer *srcBottom,
                                                    const vImage_Buffer *dest,
                                                    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcTop, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcBottom, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcTop->width != srcBottom->width || srcTop->height != srcBottom->height ||
        srcTop->width != dest->width || srcTop->height != dest->height)
        return kvImageBufferSizeMismatch;

    for (vImagePixelCount y = 0; y < srcTop->height; y++) {
        const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
        const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < srcTop->width; x++) {
            uint32_t inv_at = 255u - t[0];
            for (int c = 0; c < 4; c++) {
                uint32_t v = (uint32_t)t[c] + ((uint32_t)b[c] * inv_at + 127u) / 255u;
                if (v > 255u) v = 255u;
                d[c] = (uint8_t)v;
            }
            t += 4; b += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImagePremultipliedAlphaBlend_BGRA8888(const vImage_Buffer *srcTop,
                                                    const vImage_Buffer *srcBottom,
                                                    const vImage_Buffer *dest,
                                                    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcTop, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcBottom, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcTop->width != srcBottom->width || srcTop->height != srcBottom->height ||
        srcTop->width != dest->width || srcTop->height != dest->height)
        return kvImageBufferSizeMismatch;

    /* Delegate SIMD fast path to upstream libyuv ARGBBlend (byte 3 = alpha).
     * Note: libyuv ARGBBlend sets dest alpha to 255, whereas Apple computes
     * dst_a = top_a + bot_a * (255 - top_a) / 255. Use libyuv for RGB when
     * dimensions fit int, then fix alpha channel to exact Porter-Duff. */
    if (srcTop->width > 0 && srcTop->height > 0 &&
        srcTop->width <= (vImagePixelCount)INT_MAX &&
        srcTop->height <= (vImagePixelCount)INT_MAX &&
        srcTop->rowBytes <= (size_t)INT_MAX &&
        srcBottom->rowBytes <= (size_t)INT_MAX &&
        dest->rowBytes <= (size_t)INT_MAX &&
        dest->data != srcTop->data && dest->data != srcBottom->data) {
        ARGBBlend((const uint8_t *)srcTop->data, (int)srcTop->rowBytes,
                  (const uint8_t *)srcBottom->data, (int)srcBottom->rowBytes,
                  (uint8_t *)dest->data, (int)dest->rowBytes,
                  (int)srcTop->width, (int)srcTop->height);
        for (vImagePixelCount y = 0; y < srcTop->height; y++) {
            const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
            const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
            uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
            for (vImagePixelCount x = 0; x < srcTop->width; x++) {
                uint32_t v = (uint32_t)t[3] + ((uint32_t)b[3] * (255u - t[3]) + 127u) / 255u;
                d[3] = (uint8_t)(v > 255u ? 255u : v);
                t += 4; b += 4; d += 4;
            }
        }
        return kvImageNoError;
    }

    for (vImagePixelCount y = 0; y < srcTop->height; y++) {
        const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
        const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < srcTop->width; x++) {
            uint32_t inv_at = 255u - t[3];
            for (int c = 0; c < 4; c++) {
                uint32_t v = (uint32_t)t[c] + ((uint32_t)b[c] * inv_at + 127u) / 255u;
                if (v > 255u) v = 255u;
                d[c] = (uint8_t)v;
            }
            t += 4; b += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGB8888(
    const vImage_Buffer *srcTop,
    const vImage_Buffer *srcBottom,
    const vImage_Buffer *dest,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcTop, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcBottom, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcTop->width != srcBottom->width || srcTop->height != srcBottom->height ||
        srcTop->width != dest->width || srcTop->height != dest->height)
        return kvImageBufferSizeMismatch;

    for (vImagePixelCount y = 0; y < srcTop->height; y++) {
        const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
        const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < srcTop->width; x++) {
            uint32_t at = t[0];
            uint32_t inv_at = 255u - at;
            uint32_t a_out = at + ((uint32_t)b[0] * inv_at + 127u) / 255u;
            d[0] = (uint8_t)(a_out > 255u ? 255u : a_out);
            for (int c = 1; c < 4; c++) {
                uint32_t v = ((uint32_t)t[c] * at + (uint32_t)b[c] * inv_at + 127u) / 255u;
                d[c] = (uint8_t)(v > 255u ? 255u : v);
            }
            t += 4; b += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImagePremultipliedConstAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                                         Pixel_8 constAlpha,
                                                         const vImage_Buffer *srcBottom,
                                                         const vImage_Buffer *dest,
                                                         vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcTop, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcBottom, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcTop->width != srcBottom->width || srcTop->height != srcBottom->height ||
        srcTop->width != dest->width || srcTop->height != dest->height)
        return kvImageBufferSizeMismatch;

    uint32_t ca = constAlpha;
    for (vImagePixelCount y = 0; y < srcTop->height; y++) {
        const uint8_t *t = (const uint8_t *)srcTop->data + (size_t)y * srcTop->rowBytes;
        const uint8_t *b = (const uint8_t *)srcBottom->data + (size_t)y * srcBottom->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < srcTop->width; x++) {
            uint32_t eff_a = ((uint32_t)t[0] * ca + 127u) / 255u;
            uint32_t inv_a = 255u - eff_a;
            for (int c = 0; c < 4; c++) {
                uint32_t tc = ((uint32_t)t[c] * ca + 127u) / 255u;
                uint32_t bc = ((uint32_t)b[c] * inv_a + 127u) / 255u;
                uint32_t v = tc + bc;
                d[c] = (uint8_t)(v > 255u ? 255u : v);
            }
            t += 4; b += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConstAlphaBlend_ARGB8888(const vImage_Buffer *srcTop,
                                            Pixel_8 constAlpha,
                                            const vImage_Buffer *srcBottom,
                                            const vImage_Buffer *dest,
                                            vImage_Flags flags) {
    return vImagePremultipliedConstAlphaBlend_ARGB8888(srcTop, constAlpha, srcBottom, dest, flags);
}
