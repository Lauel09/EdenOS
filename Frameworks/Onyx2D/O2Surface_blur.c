/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2Surface_blur.c -- Tight 1-channel (uint8_t) alpha-only separable Gaussian
 * blur and shadow tinting for Onyx2D.
 *
 * Dual-arch SIMD: arm64 NEON + amd64 SSE2 (Penryn-safe, ZERO AVX/AVX2/FMA).
 * Optional vImage fast path when O2_USE_VIMAGE_BLUR is enabled.
 */

#include <Onyx2D/O2Surface_blur.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(O2_USE_VIMAGE_BLUR)
#include <Accelerate/Accelerate.h>
#endif

#if defined(__aarch64__)
#include <arm_neon.h>
#define O2_BLUR_NEON 1
#elif defined(__x86_64__)
#include <emmintrin.h>
#define O2_BLUR_SSE2 1
#endif

#define O2_BLUR_MAX_RADIUS 128

static inline uint32_t blur_div255(uint32_t x) {
    uint32_t t = x + 128u;
    return (t + (t >> 8)) >> 8;
}

int O2SurfaceBlurKernelRadius(float sigma) {
    if (!(sigma > 0.0f) || !isfinite(sigma))
        return 0;
    int r = (int)ceilf(3.0f * sigma);
    if (r < 1) r = 1;
    if (r > O2_BLUR_MAX_RADIUS) r = O2_BLUR_MAX_RADIUS;
    return r;
}

/* Build normalized Q15 symmetric 1D Gaussian kernel (2*radius + 1 taps, sum == 32768). */
static void o2_build_gaussian_q15(float sigma, int radius, uint16_t *weights) {
    float fweights[2 * O2_BLUR_MAX_RADIUS + 1];
    float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    float sum = 0.0f;
    int klen = 2 * radius + 1;

    for (int k = -radius; k <= radius; k++) {
        float w = expf(-(float)(k * k) * inv2s2);
        fweights[k + radius] = w;
        sum += w;
    }

    int qsum = 0;
    for (int i = 0; i < klen; i++) {
        int q = (int)lrintf((fweights[i] / sum) * 32768.0f);
        if (q < 0) q = 0;
        weights[i] = (uint16_t)q;
        qsum += q;
    }
    /* Adjust center tap so exact sum == 32768 (exact Q15 unity gain). */
    int diff = 32768 - qsum;
    int center = (int)weights[radius] + diff;
    if (center < 0) center = 0;
    weights[radius] = (uint16_t)center;
}

/* Horizontal 1D separable pass: src -> dst (uint8_t, zero-padded borders). */
static void o2_blur_horiz_u8(const uint8_t *src, uint8_t *dst, int width, int height,
                             const uint16_t *w, int radius) {
    const int klen = 2 * radius + 1;
    for (int y = 0; y < height; y++) {
        const uint8_t *srow = src + (size_t)y * (size_t)width;
        uint8_t *drow = dst + (size_t)y * (size_t)width;

        int x = 0;
        int leftEnd = (radius < width) ? radius : width;
        /* Left border (zero-padded) */
        for (; x < leftEnd; x++) {
            uint32_t acc = 16384u;
            int kStart = radius - x;
            int kEnd = klen;
            if (x - radius + kEnd > width)
                kEnd = width - (x - radius);
            for (int k = kStart; k < kEnd; k++)
                acc += (uint32_t)srow[x - radius + k] * (uint32_t)w[k];
            uint32_t v = acc >> 15;
            drow[x] = (v > 255u) ? 255u : (uint8_t)v;
        }

        /* Interior (no bounds checks; SIMD 8-wide on NEON / SSE2) */
        int rightStart = width - radius;
        if (rightStart < leftEnd) rightStart = leftEnd;

#if defined(O2_BLUR_NEON)
        for (; x + 8 <= rightStart; x += 8) {
            uint32x4_t acc_lo = vdupq_n_u32(16384u);
            uint32x4_t acc_hi = vdupq_n_u32(16384u);
            const uint8_t *p = srow + (x - radius);
            for (int k = 0; k < klen; k++) {
                uint16x8_t px = vmovl_u8(vld1_u8(p + k));
                uint16x4_t wk = vdup_n_u16(w[k]);
                acc_lo = vmlal_u16(acc_lo, vget_low_u16(px), wk);
                acc_hi = vmlal_u16(acc_hi, vget_high_u16(px), wk);
            }
            uint16x4_t r_lo = vqmovn_u32(vshrq_n_u32(acc_lo, 15));
            uint16x4_t r_hi = vqmovn_u32(vshrq_n_u32(acc_hi, 15));
            vst1_u8(drow + x, vqmovn_u16(vcombine_u16(r_lo, r_hi)));
        }
#elif defined(O2_BLUR_SSE2)
        const __m128i zero = _mm_setzero_si128();
        const __m128i round32 = _mm_set1_epi32(16384);
        for (; x + 8 <= rightStart; x += 8) {
            __m128i acc_lo = round32;
            __m128i acc_hi = round32;
            const uint8_t *p = srow + (x - radius);
            for (int k = 0; k < klen; k++) {
                __m128i px8 = _mm_loadl_epi64((const __m128i *)(p + k));
                __m128i px16 = _mm_unpacklo_epi8(px8, zero);
                __m128i wk = _mm_set1_epi16((short)w[k]);
                __m128i prod_lo = _mm_mullo_epi16(px16, wk);
                __m128i prod_hi = _mm_mulhi_epu16(px16, wk);
                acc_lo = _mm_add_epi32(acc_lo, _mm_unpacklo_epi16(prod_lo, prod_hi));
                acc_hi = _mm_add_epi32(acc_hi, _mm_unpackhi_epi16(prod_lo, prod_hi));
            }
            acc_lo = _mm_srli_epi32(acc_lo, 15);
            acc_hi = _mm_srli_epi32(acc_hi, 15);
            __m128i packed16 = _mm_packs_epi32(acc_lo, acc_hi);
            __m128i packed8 = _mm_packus_epi16(packed16, zero);
            _mm_storel_epi64((__m128i *)(drow + x), packed8);
        }
#endif
        for (; x < rightStart; x++) {
            uint32_t acc = 16384u;
            const uint8_t *p = srow + (x - radius);
            for (int k = 0; k < klen; k++)
                acc += (uint32_t)p[k] * (uint32_t)w[k];
            uint32_t v = acc >> 15;
            drow[x] = (v > 255u) ? 255u : (uint8_t)v;
        }

        /* Right border (zero-padded) */
        for (; x < width; x++) {
            uint32_t acc = 16384u;
            int kStart = (x < radius) ? (radius - x) : 0;
            int kEnd = width - (x - radius);
            if (kEnd > klen) kEnd = klen;
            for (int k = kStart; k < kEnd; k++)
                acc += (uint32_t)srow[x - radius + k] * (uint32_t)w[k];
            uint32_t v = acc >> 15;
            drow[x] = (v > 255u) ? 255u : (uint8_t)v;
        }
    }
}

/* Vertical 1D separable pass: src -> dst (uint8_t, zero-padded borders). */
static void o2_blur_vert_u8(const uint8_t *src, uint8_t *dst, int width, int height,
                            const uint16_t *w, int radius) {
    const int klen = 2 * radius + 1;
    for (int y = 0; y < height; y++) {
        uint8_t *drow = dst + (size_t)y * (size_t)width;
        int kStart = (y < radius) ? (radius - y) : 0;
        int kEnd = (y + radius >= height) ? (height - 1 - y + radius + 1) : klen;

        int x = 0;
#if defined(O2_BLUR_NEON)
        for (; x + 8 <= width; x += 8) {
            uint32x4_t acc_lo = vdupq_n_u32(16384u);
            uint32x4_t acc_hi = vdupq_n_u32(16384u);
            for (int k = kStart; k < kEnd; k++) {
                const uint8_t *srow = src + (size_t)(y - radius + k) * (size_t)width + x;
                uint16x8_t px = vmovl_u8(vld1_u8(srow));
                uint16x4_t wk = vdup_n_u16(w[k]);
                acc_lo = vmlal_u16(acc_lo, vget_low_u16(px), wk);
                acc_hi = vmlal_u16(acc_hi, vget_high_u16(px), wk);
            }
            uint16x4_t r_lo = vqmovn_u32(vshrq_n_u32(acc_lo, 15));
            uint16x4_t r_hi = vqmovn_u32(vshrq_n_u32(acc_hi, 15));
            vst1_u8(drow + x, vqmovn_u16(vcombine_u16(r_lo, r_hi)));
        }
#elif defined(O2_BLUR_SSE2)
        const __m128i zero = _mm_setzero_si128();
        const __m128i round32 = _mm_set1_epi32(16384);
        for (; x + 8 <= width; x += 8) {
            __m128i acc_lo = round32;
            __m128i acc_hi = round32;
            for (int k = kStart; k < kEnd; k++) {
                const uint8_t *srow = src + (size_t)(y - radius + k) * (size_t)width + x;
                __m128i px8 = _mm_loadl_epi64((const __m128i *)srow);
                __m128i px16 = _mm_unpacklo_epi8(px8, zero);
                __m128i wk = _mm_set1_epi16((short)w[k]);
                __m128i prod_lo = _mm_mullo_epi16(px16, wk);
                __m128i prod_hi = _mm_mulhi_epu16(px16, wk);
                acc_lo = _mm_add_epi32(acc_lo, _mm_unpacklo_epi16(prod_lo, prod_hi));
                acc_hi = _mm_add_epi32(acc_hi, _mm_unpackhi_epi16(prod_lo, prod_hi));
            }
            acc_lo = _mm_srli_epi32(acc_lo, 15);
            acc_hi = _mm_srli_epi32(acc_hi, 15);
            __m128i packed16 = _mm_packs_epi32(acc_lo, acc_hi);
            __m128i packed8 = _mm_packus_epi16(packed16, zero);
            _mm_storel_epi64((__m128i *)(drow + x), packed8);
        }
#endif
        for (; x < width; x++) {
            uint32_t acc = 16384u;
            for (int k = kStart; k < kEnd; k++) {
                const uint8_t *srow = src + (size_t)(y - radius + k) * (size_t)width;
                acc += (uint32_t)srow[x] * (uint32_t)w[k];
            }
            uint32_t v = acc >> 15;
            drow[x] = (v > 255u) ? 255u : (uint8_t)v;
        }
    }
}

void O2SurfaceBlurAlpha8(uint8_t *alpha, int width, int height, float sigma) {
    if (alpha == NULL || width <= 0 || height <= 0)
        return;
    int radius = O2SurfaceBlurKernelRadius(sigma);
    if (radius <= 0)
        return;

    size_t npix = (size_t)width * (size_t)height;
    uint8_t *tmp = (uint8_t *)malloc(npix);
    if (tmp == NULL)
        return;

    uint16_t weights[2 * O2_BLUR_MAX_RADIUS + 1];
    o2_build_gaussian_q15(sigma, radius, weights);

    o2_blur_horiz_u8(alpha, tmp, width, height, weights, radius);
    o2_blur_vert_u8(tmp, alpha, width, height, weights, radius);

    free(tmp);
}

void O2SurfaceExtractAlpha8FromARGB8U(const O2argb8u *src, int srcW, int srcH, int srcStridePx,
                                      uint8_t *dstAlpha, int dstW, int dstH,
                                      int padX, int padY) {
    if (dstAlpha == NULL || dstW <= 0 || dstH <= 0)
        return;
    memset(dstAlpha, 0, (size_t)dstW * (size_t)dstH);
    if (src == NULL || srcW <= 0 || srcH <= 0)
        return;

    for (int y = 0; y < srcH; y++) {
        int dy = y + padY;
        if (dy < 0 || dy >= dstH)
            continue;
        const O2argb8u *srow = src + (size_t)y * (size_t)srcStridePx;
        uint8_t *drow = dstAlpha + (size_t)dy * (size_t)dstW;
        for (int x = 0; x < srcW; x++) {
            int dx = x + padX;
            if (dx >= 0 && dx < dstW)
                drow[dx] = srow[x].a;
        }
    }
}

void O2SurfaceTintAlpha8ToARGB8U(const uint8_t *alpha, int width, int height,
                                 uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa,
                                 O2argb8u *dst, int dstStridePx) {
    if (alpha == NULL || dst == NULL || width <= 0 || height <= 0)
        return;

    /* Premultiplied shadow color channels (modulated by shadowColor.alpha). */
    uint32_t pm_r = blur_div255((uint32_t)sr * (uint32_t)sa);
    uint32_t pm_g = blur_div255((uint32_t)sg * (uint32_t)sa);
    uint32_t pm_b = blur_div255((uint32_t)sb * (uint32_t)sa);
    uint32_t pm_a = (uint32_t)sa;

    /* Build 256-entry LUT for instant O(1) tinting per pixel (zero multiply in inner loop!). */
    O2argb8u lut[256];
    for (uint32_t a = 0; a < 256u; a++) {
        lut[a].r = (uint8_t)blur_div255(pm_r * a);
        lut[a].g = (uint8_t)blur_div255(pm_g * a);
        lut[a].b = (uint8_t)blur_div255(pm_b * a);
        lut[a].a = (uint8_t)blur_div255(pm_a * a);
    }

    for (int y = 0; y < height; y++) {
        const uint8_t *arow = alpha + (size_t)y * (size_t)width;
        O2argb8u *drow = dst + (size_t)y * (size_t)dstStridePx;
        for (int x = 0; x < width; x++)
            drow[x] = lut[arow[x]];
    }
}
