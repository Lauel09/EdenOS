/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static uint32_t oracle_div255(uint32_t t) {
    return t / 255u;
}

static uint32_t oracle_scale88(uint32_t c, uint32_t op88) {
    return op88 >= 256u ? c : ((c * op88) >> 8);
}

static uint32_t oracle_composite(uint32_t dst, uint32_t spx, int force_opaque, uint32_t op88) {
    if (op88 == 0u)
        return dst;
    if (op88 > 256u)
        op88 = 256u;
    uint32_t sb = oracle_scale88(spx & 0xffu, op88);
    uint32_t sg = oracle_scale88((spx >> 8) & 0xffu, op88);
    uint32_t sr = oracle_scale88((spx >> 16) & 0xffu, op88);
    uint32_t sa = oracle_scale88(force_opaque ? 255u : ((spx >> 24) & 0xffu), op88);
    if (sa == 0u)
        return dst;
    if (sa == 255u)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t inv = 255u - sa;
    uint32_t ob = sb + oracle_div255((dst & 0xffu) * inv);
    uint32_t og = sg + oracle_div255(((dst >> 8) & 0xffu) * inv);
    uint32_t or_ = sr + oracle_div255(((dst >> 16) & 0xffu) * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    return (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

static void test_div255_exact_all_inputs(void) {
    for (uint32_t t = 0; t <= 65025u; t++)
        assert(ca_div255_u32(t) == oracle_div255(t));
}

static void test_opacity_88_edges(void) {
    assert(ca_opacity_88(-1.0f) == 0u);
    assert(ca_opacity_88(0.0f) == 0u);
    assert(ca_opacity_88(0.25f) == 64u);
    assert(ca_opacity_88(0.5f) == 128u);
    assert(ca_opacity_88(0.75f) == 192u);
    assert(ca_opacity_88(1.0f) == 256u);
    assert(ca_opacity_88(2.0f) == 256u);
}

static uint32_t premul_source(uint32_t i) {
    uint32_t a = (i % 13u == 0u) ? 0u : ((i % 11u == 0u) ? 255u : ((i * 37u + 19u) & 0xffu));
    uint32_t r = (i * 53u + 7u) % (a + 1u);
    uint32_t g = (i * 29u + 11u) % (a + 1u);
    uint32_t b = (i * 71u + 3u) % (a + 1u);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

static uint32_t opaque_dst(uint32_t i) {
    return 0xff000000u | (((i * 17u + 5u) & 0xffu) << 16) | (((i * 41u + 9u) & 0xffu) << 8) |
           ((i * 83u + 13u) & 0xffu);
}

static void test_pixel_and_span_parity(void) {
    enum { N = 259 };
    const uint32_t ops[] = {0u, 1u, 64u, 128u, 192u, 255u, 256u};
    uint32_t src[N];
    for (int32_t i = 0; i < N; i++)
        src[i] = premul_source((uint32_t)i);

    for (size_t oi = 0; oi < sizeof(ops) / sizeof(ops[0]); oi++) {
        uint32_t op = ops[oi];
        for (int32_t i = 0; i < N; i++)
            assert(ca_composite_surface_pixel_bgra(opaque_dst((uint32_t)i), src[i], 0, op) ==
                   oracle_composite(opaque_dst((uint32_t)i), src[i], 0, op));

        const int32_t lengths[] = {1, 2, 3, 4, 5, 7, 8, 15, 16, 17, 31, 33, 67, 131, 259};
        for (size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); li++) {
            int32_t n = lengths[li];
            uint32_t vec[N];
            uint32_t ref[N];
            for (int32_t i = 0; i < n; i++) {
                vec[i] = opaque_dst((uint32_t)(i + 17));
                ref[i] = oracle_composite(vec[i], src[i], 0, op);
            }
            ca_blend_span_bgra(vec, src, n, op);
            for (int32_t i = 0; i < n; i++)
                assert(vec[i] == ref[i]);
        }
    }
}

static void test_force_opaque_and_nonpremul_alpha_zero(void) {
    uint32_t zero_alpha_src[32];
    uint32_t dst[32];
    uint32_t ref[32];
    for (int i = 0; i < 32; i++) {
        zero_alpha_src[i] = (uint32_t)(i * 0x00112233u) & 0x00ffffffu;
        dst[i] = opaque_dst((uint32_t)i);
        ref[i] = dst[i];
    }
    ca_blend_span_bgra(dst, zero_alpha_src, 32, 256u);
    for (int i = 0; i < 32; i++)
        assert(dst[i] == ref[i]);

    for (int i = 0; i < 32; i++) {
        uint32_t spx = 0x00181a1fu;
        uint32_t got = ca_composite_surface_pixel_bgra(opaque_dst((uint32_t)i), spx, 1, 256u);
        assert(got == 0xff181a1fu);
        uint32_t got_half = ca_composite_surface_pixel_bgra(opaque_dst((uint32_t)i), spx, 1, 128u);
        assert(got_half == oracle_composite(opaque_dst((uint32_t)i), spx, 1, 128u));
    }
}

static void test_two_and_three_layer_kernels(void) {
    enum { N = 197 };
    uint32_t bottom[N];
    uint32_t mid[N];
    uint32_t top[N];
    for (int32_t i = 0; i < N; i++) {
        bottom[i] = premul_source((uint32_t)(i * 3 + 1));
        mid[i] = premul_source((uint32_t)(i * 5 + 2));
        top[i] = premul_source((uint32_t)(i * 7 + 3));
    }
    const uint32_t ops[] = {0u, 1u, 64u, 128u, 200u, 255u, 256u};
    for (size_t a = 0; a < sizeof(ops) / sizeof(ops[0]); a++) {
        for (size_t b = 0; b < sizeof(ops) / sizeof(ops[0]); b++) {
            uint32_t dst2[N];
            uint32_t ref2[N];
            for (int32_t i = 0; i < N; i++) {
                dst2[i] = opaque_dst((uint32_t)(i + 29));
                uint32_t d = oracle_composite(dst2[i], bottom[i], 0, ops[a]);
                ref2[i] = oracle_composite(d, top[i], 0, ops[b]);
            }
            ca_blend_2layer_span_bgra(dst2, bottom, top, N, ops[a], ops[b]);
            for (int32_t i = 0; i < N; i++)
                assert(dst2[i] == ref2[i]);
        }
    }
    for (size_t a = 0; a < sizeof(ops) / sizeof(ops[0]); a++) {
        for (size_t b = 0; b < sizeof(ops) / sizeof(ops[0]); b++) {
            for (size_t c = 0; c < sizeof(ops) / sizeof(ops[0]); c++) {
                uint32_t dst3[N];
                uint32_t ref3[N];
                for (int32_t i = 0; i < N; i++) {
                    dst3[i] = opaque_dst((uint32_t)(i + 41));
                    uint32_t d = oracle_composite(dst3[i], bottom[i], 0, ops[a]);
                    d = oracle_composite(d, mid[i], 0, ops[b]);
                    ref3[i] = oracle_composite(d, top[i], 0, ops[c]);
                }
                ca_blend_3layer_span_bgra(dst3, bottom, mid, top, N, ops[a], ops[b], ops[c]);
                for (int32_t i = 0; i < N; i++)
                    assert(dst3[i] == ref3[i]);
            }
        }
    }
}

static void test_darken_and_straight_exact(void) {
    enum { N = 131 };
    uint32_t dst[N];
    uint32_t ref[N];
    uint8_t sa_lut[N];
    for (int i = 0; i < N; i++) {
        dst[i] = opaque_dst((uint32_t)(i * 3 + 7));
        ref[i] = dst[i];
        sa_lut[i] = (uint8_t)((i * 17u) & 0xffu);
    }
    ca_darken_span_bgra(dst, N, 137u);
    for (int i = 0; i < N; i++) {
        uint32_t inv = 255u - 137u;
        uint32_t d = ref[i];
        uint32_t b = oracle_div255((d & 0xffu) * inv);
        uint32_t g = oracle_div255(((d >> 8) & 0xffu) * inv);
        uint32_t r = oracle_div255(((d >> 16) & 0xffu) * inv);
        assert(dst[i] == (0xff000000u | (r << 16) | (g << 8) | b));
    }
    for (int i = 0; i < N; i++)
        dst[i] = ref[i];
    ca_darken_span_lut_bgra(dst, sa_lut, N);
    for (int i = 0; i < N; i++) {
        uint32_t sa = sa_lut[i];
        if (sa == 0u) {
            assert(dst[i] == ref[i]);
            continue;
        }
        uint32_t inv = 255u - sa;
        uint32_t d = ref[i];
        uint32_t b = oracle_div255((d & 0xffu) * inv);
        uint32_t g = oracle_div255(((d >> 8) & 0xffu) * inv);
        uint32_t r = oracle_div255(((d >> 16) & 0xffu) * inv);
        assert(dst[i] == (0xff000000u | (r << 16) | (g << 8) | b));
    }
    for (int a = 0; a < 256; a += 17) {
        uint32_t straight[33];
        uint32_t dref[33];
        for (int i = 0; i < 33; i++) {
            straight[i] = opaque_dst((uint32_t)(i * 5 + 3));
            dref[i] = straight[i];
        }
        ca_blend_straight_solid_span_bgra(straight, 33, 0xF3u, 0xEFu, 0xE6u, (uint32_t)a);
        for (int i = 0; i < 33; i++) {
            uint32_t pb = oracle_div255(0xE6u * (uint32_t)a);
            uint32_t pg = oracle_div255(0xEFu * (uint32_t)a);
            uint32_t pr = oracle_div255(0xF3u * (uint32_t)a);
            uint32_t inv = 255u - (uint32_t)a;
            uint32_t d = dref[i];
            uint32_t b = pb + oracle_div255((d & 0xffu) * inv);
            uint32_t g = pg + oracle_div255(((d >> 8) & 0xffu) * inv);
            uint32_t r = pr + oracle_div255(((d >> 16) & 0xffu) * inv);
            if (b > 255u)
                b = 255u;
            if (g > 255u)
                g = 255u;
            if (r > 255u)
                r = 255u;
            assert(straight[i] == (0xff000000u | (r << 16) | (g << 8) | b));
        }
    }
}

static int clip_eq(const ca_dirty_rect_t *a, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    return a->x0 == x0 && a->y0 == y0 && a->x1 == x1 && a->y1 == y1;
}

static void test_blur_clip_expand_two_windows_both_orders(void) {
    const ca_blur_clip_target_t w1 = {{40, 100, 50, 110}, {20, 90, 60, 120}};
    const ca_blur_clip_target_t w2 = {{58, 100, 68, 110}, {45, 95, 80, 115}};
    const ca_blur_clip_target_t forward[2] = {w1, w2};
    const ca_blur_clip_target_t reverse[2] = {w2, w1};
    ca_dirty_rect_t clip = {60, 100, 64, 110};

    /* Starting at W2, expansion to W2's ROI touches W1's frame; the fixed
     * point must still include W1's padded ROI. */
    assert(ca_blur_clip_expand(&clip, forward, 2, CA_BLUR_CLIP_MAX_PASSES) == 1);
    assert(clip_eq(&clip, 20, 90, 80, 120));

    clip = (ca_dirty_rect_t){60, 100, 64, 110};
    assert(ca_blur_clip_expand(&clip, reverse, 2, CA_BLUR_CLIP_MAX_PASSES) == 1);
    assert(clip_eq(&clip, 20, 90, 80, 120));
}

static void test_blur_clip_expand_three_windows_both_orders(void) {
    const ca_blur_clip_target_t w1 = {{40, 100, 50, 110}, {20, 90, 60, 120}};
    const ca_blur_clip_target_t w2 = {{58, 100, 68, 110}, {45, 95, 80, 115}};
    const ca_blur_clip_target_t w3 = {{76, 100, 86, 110}, {63, 96, 100, 116}};
    const ca_blur_clip_target_t forward[3] = {w1, w2, w3};
    const ca_blur_clip_target_t reverse[3] = {w3, w2, w1};
    ca_dirty_rect_t clip = {78, 100, 82, 110};

    /* A one-pass limit is not enough for the forward order and reports that
     * the safe limit was exhausted instead of silently accepting a partial
     * expansion. */
    assert(ca_blur_clip_expand(&clip, forward, 3, 1) == 0);
    clip = (ca_dirty_rect_t){78, 100, 82, 110};
    assert(ca_blur_clip_expand(&clip, forward, 3, CA_BLUR_CLIP_MAX_PASSES) == 1);
    assert(clip_eq(&clip, 20, 90, 100, 120));

    clip = (ca_dirty_rect_t){78, 100, 82, 110};
    assert(ca_blur_clip_expand(&clip, reverse, 3, CA_BLUR_CLIP_MAX_PASSES) == 1);
    assert(clip_eq(&clip, 20, 90, 100, 120));
}

int main(void) {
    test_div255_exact_all_inputs();
    test_opacity_88_edges();
    test_pixel_and_span_parity();
    test_force_opaque_and_nonpremul_alpha_zero();
    test_two_and_three_layer_kernels();
    test_darken_and_straight_exact();
    test_blur_clip_expand_two_windows_both_orders();
    test_blur_clip_expand_three_windows_both_orders();
    printf("PASS p1_live80_compositor_math_test\n");
    return 0;
}
