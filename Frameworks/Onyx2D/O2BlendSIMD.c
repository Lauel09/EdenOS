/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2BlendSIMD.c -- Dual-arch (arm64 NEON + amd64 SSE2, zero-AVX) 8-bit
 * premultiplied ARGB span blenders and coverage compositors for Onyx2D.
 *
 * Exact rounded /255: (x + 128 + ((x + 128) >> 8)) >> 8 for x in [0..65025].
 * Tail pixels (length % 4) execute the identical scalar formula with zero
 * out-of-bounds memory accesses.
 */

#include <Onyx2D/O2BlendSIMD.h>
#include <string.h>

#if defined(__aarch64__)
#include <arm_neon.h>
#define O2_SIMD_NEON 1
#elif defined(__x86_64__)
#include <emmintrin.h>
#define O2_SIMD_SSE2 1
#endif

/* O2BlendMode numeric constants (matching O2Context.h / CGBlendMode) */
enum {
    O2_BM_NORMAL           = 0,
    O2_BM_MULTIPLY         = 1,
    O2_BM_SCREEN           = 2,
    O2_BM_DARKEN           = 4,
    O2_BM_LIGHTEN          = 5,
    O2_BM_CLEAR            = 16,
    O2_BM_COPY             = 17,
    O2_BM_SOURCE_IN        = 18,
    O2_BM_SOURCE_OUT       = 19,
    O2_BM_SOURCE_ATOP      = 20,
    O2_BM_DEST_OVER        = 21,
    O2_BM_DEST_IN          = 22,
    O2_BM_DEST_OUT         = 23,
    O2_BM_DEST_ATOP        = 24,
    O2_BM_XOR              = 25,
    O2_BM_PLUS_DARKER      = 26,
    O2_BM_PLUS_LIGHTER     = 27
};

static inline uint32_t o2_div255(uint32_t x) {
    uint32_t t = x + 128u;
    return (t + (t >> 8)) >> 8;
}

static inline uint8_t o2_clamp255(uint32_t x) {
    return (x > 255u) ? 255u : (uint8_t)x;
}

static inline uint32_t o2_min_u32(uint32_t a, uint32_t b) {
    return (a < b) ? a : b;
}

static inline uint32_t o2_max_u32(uint32_t a, uint32_t b) {
    return (a > b) ? a : b;
}

/* =========================================================================
 * Portable C99 Scalar Reference (also used for tail pixels len % 4)
 * ========================================================================= */

static inline void o2_blend_pixel_scalar(int mode, O2argb8u *sp, O2argb8u d) {
    O2argb8u s = *sp;
    uint32_t sa = s.a, sr = s.r, sg = s.g, sb = s.b;
    uint32_t da = d.a, dr = d.r, dg = d.g, db = d.b;
    uint32_t inv_sa = 255u - sa;
    uint32_t inv_da = 255u - da;
    O2argb8u out;

    switch (mode) {
        case O2_BM_CLEAR:
            out.r = 0; out.g = 0; out.b = 0; out.a = 0;
            break;
        case O2_BM_COPY:
            out = s;
            break;
        case O2_BM_NORMAL: /* SourceOver: S + D*(1 - Sa) */
            out.r = o2_clamp255(sr + o2_div255(dr * inv_sa));
            out.g = o2_clamp255(sg + o2_div255(dg * inv_sa));
            out.b = o2_clamp255(sb + o2_div255(db * inv_sa));
            out.a = o2_clamp255(sa + o2_div255(da * inv_sa));
            break;
        case O2_BM_SOURCE_IN: /* S * Da */
            out.r = (uint8_t)o2_div255(sr * da);
            out.g = (uint8_t)o2_div255(sg * da);
            out.b = (uint8_t)o2_div255(sb * da);
            out.a = (uint8_t)o2_div255(sa * da);
            break;
        case O2_BM_SOURCE_OUT: /* S * (1 - Da) */
            out.r = (uint8_t)o2_div255(sr * inv_da);
            out.g = (uint8_t)o2_div255(sg * inv_da);
            out.b = (uint8_t)o2_div255(sb * inv_da);
            out.a = (uint8_t)o2_div255(sa * inv_da);
            break;
        case O2_BM_SOURCE_ATOP: /* S*Da + D*(1 - Sa) */
            out.r = o2_clamp255(o2_div255(sr * da + dr * inv_sa));
            out.g = o2_clamp255(o2_div255(sg * da + dg * inv_sa));
            out.b = o2_clamp255(o2_div255(sb * da + db * inv_sa));
            out.a = o2_clamp255(o2_div255(sa * da + da * inv_sa));
            break;
        case O2_BM_DEST_OVER: /* D + S*(1 - Da) */
            out.r = o2_clamp255(dr + o2_div255(sr * inv_da));
            out.g = o2_clamp255(dg + o2_div255(sg * inv_da));
            out.b = o2_clamp255(db + o2_div255(sb * inv_da));
            out.a = o2_clamp255(da + o2_div255(sa * inv_da));
            break;
        case O2_BM_DEST_IN: /* D * Sa */
            out.r = (uint8_t)o2_div255(dr * sa);
            out.g = (uint8_t)o2_div255(dg * sa);
            out.b = (uint8_t)o2_div255(db * sa);
            out.a = (uint8_t)o2_div255(da * sa);
            break;
        case O2_BM_DEST_OUT: /* D * (1 - Sa) */
            out.r = (uint8_t)o2_div255(dr * inv_sa);
            out.g = (uint8_t)o2_div255(dg * inv_sa);
            out.b = (uint8_t)o2_div255(db * inv_sa);
            out.a = (uint8_t)o2_div255(da * inv_sa);
            break;
        case O2_BM_DEST_ATOP: /* D*Sa + S*(1 - Da) */
            out.r = o2_clamp255(o2_div255(dr * sa + sr * inv_da));
            out.g = o2_clamp255(o2_div255(dg * sa + sg * inv_da));
            out.b = o2_clamp255(o2_div255(db * sa + sb * inv_da));
            out.a = o2_clamp255(o2_div255(da * sa + sa * inv_da));
            break;
        case O2_BM_XOR: /* S*(1 - Da) + D*(1 - Sa) */
            out.r = o2_clamp255(o2_div255(sr * inv_da + dr * inv_sa));
            out.g = o2_clamp255(o2_div255(sg * inv_da + dg * inv_sa));
            out.b = o2_clamp255(o2_div255(sb * inv_da + db * inv_sa));
            out.a = o2_clamp255(o2_div255(sa * inv_da + da * inv_sa));
            break;
        case O2_BM_PLUS_LIGHTER: /* min(255, S + D) */
            out.r = o2_clamp255(sr + dr);
            out.g = o2_clamp255(sg + dg);
            out.b = o2_clamp255(sb + db);
            out.a = o2_clamp255(sa + da);
            break;
        case O2_BM_PLUS_DARKER: {
            uint32_t sa_da = sa + da;
            uint32_t ra = o2_min_u32(255u, sa_da);
            uint32_t sub = sa_da - ra;
            uint32_t rsum = sr + dr;
            uint32_t gsum = sg + dg;
            uint32_t bsum = sb + db;
            out.r = (rsum > sub) ? o2_clamp255(rsum - sub) : 0;
            out.g = (gsum > sub) ? o2_clamp255(gsum - sub) : 0;
            out.b = (bsum > sub) ? o2_clamp255(bsum - sub) : 0;
            out.a = (uint8_t)ra;
            break;
        }
        case O2_BM_MULTIPLY: /* (S*(1-Da) + D*(1-Sa) + S*D) / 255 */
            out.r = o2_clamp255(o2_div255(sr * inv_da + dr * inv_sa + sr * dr));
            out.g = o2_clamp255(o2_div255(sg * inv_da + dg * inv_sa + sg * dg));
            out.b = o2_clamp255(o2_div255(sb * inv_da + db * inv_sa + sb * db));
            out.a = o2_clamp255(o2_div255(sa * inv_da + da * inv_sa + sa * da));
            break;
        case O2_BM_SCREEN: /* S + D - (S*D)/255 */
            out.r = o2_clamp255(sr + dr - o2_div255(sr * dr));
            out.g = o2_clamp255(sg + dg - o2_div255(sg * dg));
            out.b = o2_clamp255(sb + db - o2_div255(sb * db));
            out.a = o2_clamp255(sa + da - o2_div255(sa * da));
            break;
        case O2_BM_DARKEN: /* S + D - max(S*Da, D*Sa)/255 */
            out.r = o2_clamp255(sr + dr - o2_div255(o2_max_u32(sr * da, dr * sa)));
            out.g = o2_clamp255(sg + dg - o2_div255(o2_max_u32(sg * da, dg * sa)));
            out.b = o2_clamp255(sb + db - o2_div255(o2_max_u32(sb * da, db * sa)));
            out.a = o2_clamp255(sa + da - o2_div255(sa * da));
            break;
        case O2_BM_LIGHTEN: /* S + D - min(S*Da, D*Sa)/255 */
            out.r = o2_clamp255(sr + dr - o2_div255(o2_min_u32(sr * da, dr * sa)));
            out.g = o2_clamp255(sg + dg - o2_div255(o2_min_u32(sg * da, dg * sa)));
            out.b = o2_clamp255(sb + db - o2_div255(o2_min_u32(sb * da, db * sa)));
            out.a = o2_clamp255(sa + da - o2_div255(sa * da));
            break;
        default:
            return;
    }
    *sp = out;
}

static inline int o2_mode_is_supported(int mode) {
    switch (mode) {
        case O2_BM_NORMAL:
        case O2_BM_MULTIPLY:
        case O2_BM_SCREEN:
        case O2_BM_DARKEN:
        case O2_BM_LIGHTEN:
        case O2_BM_CLEAR:
        case O2_BM_COPY:
        case O2_BM_SOURCE_IN:
        case O2_BM_SOURCE_OUT:
        case O2_BM_SOURCE_ATOP:
        case O2_BM_DEST_OVER:
        case O2_BM_DEST_IN:
        case O2_BM_DEST_OUT:
        case O2_BM_DEST_ATOP:
        case O2_BM_XOR:
        case O2_BM_PLUS_DARKER:
        case O2_BM_PLUS_LIGHTER:
            return 1;
        default:
            return 0;
    }
}

int O2BlendSIMD_SpanScalar_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length) {
    if (!o2_mode_is_supported(blendMode))
        return 0;
    if (length <= 0)
        return 1;
    if (blendMode == O2_BM_CLEAR) {
        memset(src, 0, (size_t)length * sizeof(O2argb8u));
        return 1;
    }
    if (blendMode == O2_BM_COPY)
        return 1;
    for (int i = 0; i < length; i++)
        o2_blend_pixel_scalar(blendMode, &src[i], dst[i]);
    return 1;
}

/* =========================================================================
 * arm64 NEON SIMD Implementation (4 pixels = 16 bytes per iteration)
 * ========================================================================= */
#if defined(O2_SIMD_NEON)

static inline uint16x8_t neon_div255_u16(uint16x8_t x) {
    uint16x8_t t = vaddq_u16(x, vdupq_n_u16(128));
    return vshrq_n_u16(vaddq_u16(t, vshrq_n_u16(t, 8)), 8);
}

/* Broadcast lane 3 (alpha in little-endian O2argb8u {b,g,r,a}) per pixel. */
static inline uint16x8_t neon_splat_alpha_u16(uint16x8_t px) {
    uint16x4_t lo = vdup_lane_u16(vget_low_u16(px), 3);
    uint16x4_t hi = vdup_lane_u16(vget_high_u16(px), 3);
    return vcombine_u16(lo, hi);
}

static inline uint16x8_t neon_blend_2px(int mode, uint16x8_t s, uint16x8_t d) {
    const uint16x8_t c255 = vdupq_n_u16(255);
    uint16x8_t sa, da, inv_sa, inv_da;

    switch (mode) {
        case O2_BM_NORMAL:
            sa = neon_splat_alpha_u16(s);
            inv_sa = vsubq_u16(c255, sa);
            return vminq_u16(vaddq_u16(s, neon_div255_u16(vmulq_u16(d, inv_sa))), c255);

        case O2_BM_SOURCE_IN:
            da = neon_splat_alpha_u16(d);
            return neon_div255_u16(vmulq_u16(s, da));

        case O2_BM_SOURCE_OUT:
            da = neon_splat_alpha_u16(d);
            inv_da = vsubq_u16(c255, da);
            return neon_div255_u16(vmulq_u16(s, inv_da));

        case O2_BM_SOURCE_ATOP:
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            inv_sa = vsubq_u16(c255, sa);
            return vminq_u16(neon_div255_u16(vmlaq_u16(vmulq_u16(s, da), d, inv_sa)), c255);

        case O2_BM_DEST_OVER:
            da = neon_splat_alpha_u16(d);
            inv_da = vsubq_u16(c255, da);
            return vminq_u16(vaddq_u16(d, neon_div255_u16(vmulq_u16(s, inv_da))), c255);

        case O2_BM_DEST_IN:
            sa = neon_splat_alpha_u16(s);
            return neon_div255_u16(vmulq_u16(d, sa));

        case O2_BM_DEST_OUT:
            sa = neon_splat_alpha_u16(s);
            inv_sa = vsubq_u16(c255, sa);
            return neon_div255_u16(vmulq_u16(d, inv_sa));

        case O2_BM_DEST_ATOP:
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            inv_da = vsubq_u16(c255, da);
            return vminq_u16(neon_div255_u16(vmlaq_u16(vmulq_u16(d, sa), s, inv_da)), c255);

        case O2_BM_XOR:
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            inv_sa = vsubq_u16(c255, sa);
            inv_da = vsubq_u16(c255, da);
            return vminq_u16(neon_div255_u16(vmlaq_u16(vmulq_u16(s, inv_da), d, inv_sa)), c255);

        case O2_BM_PLUS_LIGHTER:
            return vminq_u16(vaddq_u16(s, d), c255);

        case O2_BM_PLUS_DARKER: {
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            uint16x8_t sa_da = vaddq_u16(sa, da);
            uint16x8_t ra = vminq_u16(sa_da, c255);
            uint16x8_t sub = vsubq_u16(sa_da, ra);
            uint16x8_t rgb = vminq_u16(vqsubq_u16(vaddq_u16(s, d), sub), c255);
            /* Select ra for alpha lanes (indices 3 and 7) */
            static const uint16_t kAlphaMask[8] = { 0, 0, 0, 0xFFFF, 0, 0, 0, 0xFFFF };
            uint16x8_t amask = vld1q_u16(kAlphaMask);
            return vbslq_u16(amask, ra, rgb);
        }

        case O2_BM_MULTIPLY: {
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            inv_sa = vsubq_u16(c255, sa);
            inv_da = vsubq_u16(c255, da);
            uint16x8_t acc = vmulq_u16(s, inv_da);
            acc = vmlaq_u16(acc, d, inv_sa);
            acc = vmlaq_u16(acc, s, d);
            return vminq_u16(neon_div255_u16(acc), c255);
        }

        case O2_BM_SCREEN:
            return vminq_u16(vsubq_u16(vaddq_u16(s, d), neon_div255_u16(vmulq_u16(s, d))), c255);

        case O2_BM_DARKEN: {
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            uint16x8_t mx = vmaxq_u16(vmulq_u16(s, da), vmulq_u16(d, sa));
            return vminq_u16(vsubq_u16(vaddq_u16(s, d), neon_div255_u16(mx)), c255);
        }

        case O2_BM_LIGHTEN: {
            sa = neon_splat_alpha_u16(s);
            da = neon_splat_alpha_u16(d);
            uint16x8_t mn = vminq_u16(vmulq_u16(s, da), vmulq_u16(d, sa));
            return vminq_u16(vsubq_u16(vaddq_u16(s, d), neon_div255_u16(mn)), c255);
        }

        default:
            return s;
    }
}

int O2BlendSIMD_Span_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length) {
    if (!o2_mode_is_supported(blendMode))
        return 0;
    if (length <= 0)
        return 1;
    if (blendMode == O2_BM_CLEAR) {
        memset(src, 0, (size_t)length * sizeof(O2argb8u));
        return 1;
    }
    if (blendMode == O2_BM_COPY)
        return 1;

    int i = 0;
    if (blendMode == O2_BM_PLUS_LIGHTER) {
        for (; i + 4 <= length; i += 4) {
            uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
            uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
            vst1q_u8((uint8_t *)(src + i), vqaddq_u8(sv, dv));
        }
    } else {
        for (; i + 4 <= length; i += 4) {
            uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
            uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
            uint16x8_t s_lo = vmovl_u8(vget_low_u8(sv));
            uint16x8_t s_hi = vmovl_u8(vget_high_u8(sv));
            uint16x8_t d_lo = vmovl_u8(vget_low_u8(dv));
            uint16x8_t d_hi = vmovl_u8(vget_high_u8(dv));
            uint16x8_t r_lo = neon_blend_2px(blendMode, s_lo, d_lo);
            uint16x8_t r_hi = neon_blend_2px(blendMode, s_hi, d_hi);
            vst1q_u8((uint8_t *)(src + i), vcombine_u8(vmovn_u16(r_lo), vmovn_u16(r_hi)));
        }
    }
    for (; i < length; i++)
        o2_blend_pixel_scalar(blendMode, &src[i], dst[i]);
    return 1;
}

/* =========================================================================
 * amd64 SSE2 SIMD Implementation (4 pixels = 16 bytes, ZERO AVX/AVX2/FMA)
 * ========================================================================= */
#elif defined(O2_SIMD_SSE2)

static inline __m128i sse2_div255_u16(__m128i x) {
    const __m128i c128 = _mm_set1_epi16(128);
    __m128i t = _mm_add_epi16(x, c128);
    return _mm_srli_epi16(_mm_add_epi16(t, _mm_srli_epi16(t, 8)), 8);
}

static inline __m128i sse2_splat_alpha_u16(__m128i px) {
    return _mm_shufflehi_epi16(_mm_shufflelo_epi16(px, 0xFF), 0xFF);
}

/* Unsigned 16-bit min/max using pure SSE2 (Penryn-safe, no SSE4.1 pminuw/pmaxuw). */
static inline __m128i sse2_min_epu16(__m128i a, __m128i b) {
    return _mm_sub_epi16(a, _mm_subs_epu16(a, b));
}

static inline __m128i sse2_max_epu16(__m128i a, __m128i b) {
    return _mm_add_epi16(b, _mm_subs_epu16(a, b));
}

static inline __m128i sse2_blend_2px(int mode, __m128i s, __m128i d) {
    const __m128i c255 = _mm_set1_epi16(255);
    __m128i sa, da, inv_sa, inv_da;

    switch (mode) {
        case O2_BM_NORMAL:
            sa = sse2_splat_alpha_u16(s);
            inv_sa = _mm_sub_epi16(c255, sa);
            return sse2_min_epu16(_mm_add_epi16(s, sse2_div255_u16(_mm_mullo_epi16(d, inv_sa))), c255);

        case O2_BM_SOURCE_IN:
            da = sse2_splat_alpha_u16(d);
            return sse2_div255_u16(_mm_mullo_epi16(s, da));

        case O2_BM_SOURCE_OUT:
            da = sse2_splat_alpha_u16(d);
            inv_da = _mm_sub_epi16(c255, da);
            return sse2_div255_u16(_mm_mullo_epi16(s, inv_da));

        case O2_BM_SOURCE_ATOP:
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            inv_sa = _mm_sub_epi16(c255, sa);
            return sse2_min_epu16(sse2_div255_u16(_mm_add_epi16(_mm_mullo_epi16(s, da), _mm_mullo_epi16(d, inv_sa))), c255);

        case O2_BM_DEST_OVER:
            da = sse2_splat_alpha_u16(d);
            inv_da = _mm_sub_epi16(c255, da);
            return sse2_min_epu16(_mm_add_epi16(d, sse2_div255_u16(_mm_mullo_epi16(s, inv_da))), c255);

        case O2_BM_DEST_IN:
            sa = sse2_splat_alpha_u16(s);
            return sse2_div255_u16(_mm_mullo_epi16(d, sa));

        case O2_BM_DEST_OUT:
            sa = sse2_splat_alpha_u16(s);
            inv_sa = _mm_sub_epi16(c255, sa);
            return sse2_div255_u16(_mm_mullo_epi16(d, inv_sa));

        case O2_BM_DEST_ATOP:
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            inv_da = _mm_sub_epi16(c255, da);
            return sse2_min_epu16(sse2_div255_u16(_mm_add_epi16(_mm_mullo_epi16(d, sa), _mm_mullo_epi16(s, inv_da))), c255);

        case O2_BM_XOR:
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            inv_sa = _mm_sub_epi16(c255, sa);
            inv_da = _mm_sub_epi16(c255, da);
            return sse2_min_epu16(sse2_div255_u16(_mm_add_epi16(_mm_mullo_epi16(s, inv_da), _mm_mullo_epi16(d, inv_sa))), c255);

        case O2_BM_PLUS_LIGHTER:
            return sse2_min_epu16(_mm_add_epi16(s, d), c255);

        case O2_BM_PLUS_DARKER: {
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            __m128i sa_da = _mm_add_epi16(sa, da);
            __m128i ra = sse2_min_epu16(sa_da, c255);
            __m128i sub = _mm_sub_epi16(sa_da, ra);
            __m128i rgb = sse2_min_epu16(_mm_subs_epu16(_mm_add_epi16(s, d), sub), c255);
            __m128i amask = _mm_setr_epi16(0, 0, 0, -1, 0, 0, 0, -1);
            return _mm_or_si128(_mm_and_si128(amask, ra), _mm_andnot_si128(amask, rgb));
        }

        case O2_BM_MULTIPLY: {
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            inv_sa = _mm_sub_epi16(c255, sa);
            inv_da = _mm_sub_epi16(c255, da);
            __m128i acc = _mm_add_epi16(_mm_mullo_epi16(s, inv_da), _mm_mullo_epi16(d, inv_sa));
            acc = _mm_add_epi16(acc, _mm_mullo_epi16(s, d));
            return sse2_min_epu16(sse2_div255_u16(acc), c255);
        }

        case O2_BM_SCREEN:
            return sse2_min_epu16(_mm_sub_epi16(_mm_add_epi16(s, d), sse2_div255_u16(_mm_mullo_epi16(s, d))), c255);

        case O2_BM_DARKEN: {
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            __m128i mx = sse2_max_epu16(_mm_mullo_epi16(s, da), _mm_mullo_epi16(d, sa));
            return sse2_min_epu16(_mm_sub_epi16(_mm_add_epi16(s, d), sse2_div255_u16(mx)), c255);
        }

        case O2_BM_LIGHTEN: {
            sa = sse2_splat_alpha_u16(s);
            da = sse2_splat_alpha_u16(d);
            __m128i mn = sse2_min_epu16(_mm_mullo_epi16(s, da), _mm_mullo_epi16(d, sa));
            return sse2_min_epu16(_mm_sub_epi16(_mm_add_epi16(s, d), sse2_div255_u16(mn)), c255);
        }

        default:
            return s;
    }
}

int O2BlendSIMD_Span_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length) {
    if (!o2_mode_is_supported(blendMode))
        return 0;
    if (length <= 0)
        return 1;
    if (blendMode == O2_BM_CLEAR) {
        memset(src, 0, (size_t)length * sizeof(O2argb8u));
        return 1;
    }
    if (blendMode == O2_BM_COPY)
        return 1;

    int i = 0;
    if (blendMode == O2_BM_PLUS_LIGHTER) {
        for (; i + 4 <= length; i += 4) {
            __m128i sv = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i dv = _mm_loadu_si128((const __m128i *)(dst + i));
            _mm_storeu_si128((__m128i *)(src + i), _mm_adds_epu8(sv, dv));
        }
    } else {
        const __m128i zero = _mm_setzero_si128();
        for (; i + 4 <= length; i += 4) {
            __m128i sv = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i dv = _mm_loadu_si128((const __m128i *)(dst + i));
            __m128i s_lo = _mm_unpacklo_epi8(sv, zero);
            __m128i s_hi = _mm_unpackhi_epi8(sv, zero);
            __m128i d_lo = _mm_unpacklo_epi8(dv, zero);
            __m128i d_hi = _mm_unpackhi_epi8(dv, zero);
            __m128i r_lo = sse2_blend_2px(blendMode, s_lo, d_lo);
            __m128i r_hi = sse2_blend_2px(blendMode, s_hi, d_hi);
            _mm_storeu_si128((__m128i *)(src + i), _mm_packus_epi16(r_lo, r_hi));
        }
    }
    for (; i < length; i++)
        o2_blend_pixel_scalar(blendMode, &src[i], dst[i]);
    return 1;
}

#else

int O2BlendSIMD_Span_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length) {
    return O2BlendSIMD_SpanScalar_8888(blendMode, src, dst, length);
}

#endif

/* =========================================================================
 * Coverage-Modulated SourceOver & Copy (Hot Path for O2argb8u.m)
 * ========================================================================= */

void O2BlendSIMD_SoverByCoverageScalar_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length) {
    if (length <= 0 || coverage == 0)
        return;
    if (coverage >= 256u) {
        for (int i = 0; i < length; i++) {
            O2argb8u s = src[i];
            if (s.a == 255) {
                dst[i] = s;
            } else if (s.a != 0) {
                O2argb8u d = dst[i];
                uint32_t inv_sa = 255u - (uint32_t)s.a;
                dst[i].r = o2_clamp255((uint32_t)s.r + o2_div255((uint32_t)d.r * inv_sa));
                dst[i].g = o2_clamp255((uint32_t)s.g + o2_div255((uint32_t)d.g * inv_sa));
                dst[i].b = o2_clamp255((uint32_t)s.b + o2_div255((uint32_t)d.b * inv_sa));
                dst[i].a = o2_clamp255((uint32_t)s.a + o2_div255((uint32_t)d.a * inv_sa));
            }
        }
        return;
    }
    uint32_t cov255 = (coverage > 255u) ? 255u : coverage;
    for (int i = 0; i < length; i++) {
        O2argb8u s = src[i];
        O2argb8u d = dst[i];
        uint32_t sr = o2_div255((uint32_t)s.r * cov255);
        uint32_t sg = o2_div255((uint32_t)s.g * cov255);
        uint32_t sb = o2_div255((uint32_t)s.b * cov255);
        uint32_t sa = o2_div255((uint32_t)s.a * cov255);
        uint32_t inv_sa = 255u - sa;
        dst[i].r = o2_clamp255(sr + o2_div255((uint32_t)d.r * inv_sa));
        dst[i].g = o2_clamp255(sg + o2_div255((uint32_t)d.g * inv_sa));
        dst[i].b = o2_clamp255(sb + o2_div255((uint32_t)d.b * inv_sa));
        dst[i].a = o2_clamp255(sa + o2_div255((uint32_t)d.a * inv_sa));
    }
}

void O2BlendSIMD_SoverByCoverage_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length) {
    if (length <= 0 || coverage == 0)
        return;
    int i = 0;
#if defined(O2_SIMD_NEON)
    const uint16x8_t c255 = vdupq_n_u16(255);
    if (coverage >= 256u) {
        for (; i + 4 <= length; i += 4) {
            uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
            uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
            uint16x8_t s_lo = vmovl_u8(vget_low_u8(sv));
            uint16x8_t s_hi = vmovl_u8(vget_high_u8(sv));
            uint16x8_t d_lo = vmovl_u8(vget_low_u8(dv));
            uint16x8_t d_hi = vmovl_u8(vget_high_u8(dv));
            uint16x8_t r_lo = neon_blend_2px(O2_BM_NORMAL, s_lo, d_lo);
            uint16x8_t r_hi = neon_blend_2px(O2_BM_NORMAL, s_hi, d_hi);
            vst1q_u8((uint8_t *)(dst + i), vcombine_u8(vmovn_u16(r_lo), vmovn_u16(r_hi)));
        }
    } else {
        uint16x8_t vcov = vdupq_n_u16((uint16_t)coverage);
        for (; i + 4 <= length; i += 4) {
            uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
            uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
            uint16x8_t s_lo = neon_div255_u16(vmulq_u16(vmovl_u8(vget_low_u8(sv)), vcov));
            uint16x8_t s_hi = neon_div255_u16(vmulq_u16(vmovl_u8(vget_high_u8(sv)), vcov));
            uint16x8_t d_lo = vmovl_u8(vget_low_u8(dv));
            uint16x8_t d_hi = vmovl_u8(vget_high_u8(dv));
            uint16x8_t inv_lo = vsubq_u16(c255, neon_splat_alpha_u16(s_lo));
            uint16x8_t inv_hi = vsubq_u16(c255, neon_splat_alpha_u16(s_hi));
            uint16x8_t r_lo = vminq_u16(vaddq_u16(s_lo, neon_div255_u16(vmulq_u16(d_lo, inv_lo))), c255);
            uint16x8_t r_hi = vminq_u16(vaddq_u16(s_hi, neon_div255_u16(vmulq_u16(d_hi, inv_hi))), c255);
            vst1q_u8((uint8_t *)(dst + i), vcombine_u8(vmovn_u16(r_lo), vmovn_u16(r_hi)));
        }
    }
#elif defined(O2_SIMD_SSE2)
    const __m128i zero = _mm_setzero_si128();
    const __m128i c255 = _mm_set1_epi16(255);
    if (coverage >= 256u) {
        for (; i + 4 <= length; i += 4) {
            __m128i sv = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i dv = _mm_loadu_si128((const __m128i *)(dst + i));
            __m128i s_lo = _mm_unpacklo_epi8(sv, zero);
            __m128i s_hi = _mm_unpackhi_epi8(sv, zero);
            __m128i d_lo = _mm_unpacklo_epi8(dv, zero);
            __m128i d_hi = _mm_unpackhi_epi8(dv, zero);
            __m128i r_lo = sse2_blend_2px(O2_BM_NORMAL, s_lo, d_lo);
            __m128i r_hi = sse2_blend_2px(O2_BM_NORMAL, s_hi, d_hi);
            _mm_storeu_si128((__m128i *)(dst + i), _mm_packus_epi16(r_lo, r_hi));
        }
    } else {
        __m128i vcov = _mm_set1_epi16((short)coverage);
        for (; i + 4 <= length; i += 4) {
            __m128i sv = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i dv = _mm_loadu_si128((const __m128i *)(dst + i));
            __m128i s_lo = sse2_div255_u16(_mm_mullo_epi16(_mm_unpacklo_epi8(sv, zero), vcov));
            __m128i s_hi = sse2_div255_u16(_mm_mullo_epi16(_mm_unpackhi_epi8(sv, zero), vcov));
            __m128i d_lo = _mm_unpacklo_epi8(dv, zero);
            __m128i d_hi = _mm_unpackhi_epi8(dv, zero);
            __m128i inv_lo = _mm_sub_epi16(c255, sse2_splat_alpha_u16(s_lo));
            __m128i inv_hi = _mm_sub_epi16(c255, sse2_splat_alpha_u16(s_hi));
            __m128i r_lo = sse2_min_epu16(_mm_add_epi16(s_lo, sse2_div255_u16(_mm_mullo_epi16(d_lo, inv_lo))), c255);
            __m128i r_hi = sse2_min_epu16(_mm_add_epi16(s_hi, sse2_div255_u16(_mm_mullo_epi16(d_hi, inv_hi))), c255);
            _mm_storeu_si128((__m128i *)(dst + i), _mm_packus_epi16(r_lo, r_hi));
        }
    }
#endif
    if (i < length)
        O2BlendSIMD_SoverByCoverageScalar_8888(src + i, dst + i, coverage, length - i);
}

void O2BlendSIMD_CopyByCoverageScalar_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length) {
    if (length <= 0 || coverage == 0)
        return;
    if (coverage >= 256u) {
        memcpy(dst, src, (size_t)length * sizeof(O2argb8u));
        return;
    }
    uint32_t cov255 = (coverage > 255u) ? 255u : coverage;
    uint32_t inv_cov = 255u - cov255;
    for (int i = 0; i < length; i++) {
        O2argb8u s = src[i];
        O2argb8u d = dst[i];
        dst[i].r = (uint8_t)o2_div255((uint32_t)s.r * cov255 + (uint32_t)d.r * inv_cov);
        dst[i].g = (uint8_t)o2_div255((uint32_t)s.g * cov255 + (uint32_t)d.g * inv_cov);
        dst[i].b = (uint8_t)o2_div255((uint32_t)s.b * cov255 + (uint32_t)d.b * inv_cov);
        dst[i].a = (uint8_t)o2_div255((uint32_t)s.a * cov255 + (uint32_t)d.a * inv_cov);
    }
}

void O2BlendSIMD_CopyByCoverage_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length) {
    if (length <= 0 || coverage == 0)
        return;
    if (coverage >= 256u) {
        memcpy(dst, src, (size_t)length * sizeof(O2argb8u));
        return;
    }
    int i = 0;
    uint32_t cov255 = (coverage > 255u) ? 255u : coverage;
    uint32_t inv_cov = 255u - cov255;
#if defined(O2_SIMD_NEON)
    uint16x8_t vcov = vdupq_n_u16((uint16_t)cov255);
    uint16x8_t vinv = vdupq_n_u16((uint16_t)inv_cov);
    for (; i + 4 <= length; i += 4) {
        uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t r_lo = neon_div255_u16(vmlaq_u16(vmulq_u16(vmovl_u8(vget_low_u8(sv)), vcov),
                                                    vmovl_u8(vget_low_u8(dv)), vinv));
        uint16x8_t r_hi = neon_div255_u16(vmlaq_u16(vmulq_u16(vmovl_u8(vget_high_u8(sv)), vcov),
                                                    vmovl_u8(vget_high_u8(dv)), vinv));
        vst1q_u8((uint8_t *)(dst + i), vcombine_u8(vmovn_u16(r_lo), vmovn_u16(r_hi)));
    }
#elif defined(O2_SIMD_SSE2)
    const __m128i zero = _mm_setzero_si128();
    __m128i vcov = _mm_set1_epi16((short)cov255);
    __m128i vinv = _mm_set1_epi16((short)inv_cov);
    for (; i + 4 <= length; i += 4) {
        __m128i sv = _mm_loadu_si128((const __m128i *)(src + i));
        __m128i dv = _mm_loadu_si128((const __m128i *)(dst + i));
        __m128i r_lo = sse2_div255_u16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(sv, zero), vcov),
                                                     _mm_mullo_epi16(_mm_unpacklo_epi8(dv, zero), vinv)));
        __m128i r_hi = sse2_div255_u16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(sv, zero), vcov),
                                                     _mm_mullo_epi16(_mm_unpackhi_epi8(dv, zero), vinv)));
        _mm_storeu_si128((__m128i *)(dst + i), _mm_packus_epi16(r_lo, r_hi));
    }
#endif
    if (i < length)
        O2BlendSIMD_CopyByCoverageScalar_8888(src + i, dst + i, coverage, length - i);
}
