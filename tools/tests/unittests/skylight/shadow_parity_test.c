/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Shadow parity tests from Docs/specs/windowserver-compositing.md §2.
 * All pixel checks use the spec's sent display-space values, never the
 * conversion-distorted captured sRGB values. */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLBackdropBlur.c"
#include <eden/WindowShadowPolicy.h>

static void test_sent_parameters(void) {
    sl_shadow_params_t active, inactive, borderless;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &active);
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 0, &inactive);
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &borderless);

    /* Titled active: radius 20 sigma pt, density 0.70, offset 18. */
    assert(fabsf(active.std_dev - 20.0f) < 1e-6f);
    assert(fabsf(active.density - 0.70f) < 1e-6f);
    assert(active.offset_x == 0 && active.offset_y == 18);
    assert(fabsf(active.rim_density - 0.95f) < 1e-6f);
    assert(fabsf(active.rim_radius - 2.0f) < 1e-6f);
    assert(fabsf(active.inner_rim_density - 0.20f) < 1e-6f);
    assert(fabsf(active.inner_rim_radius - 3.0f) < 1e-6f);
    assert(active.rim_color == 0x000000u && active.inner_rim_color == 0xFFFFFFu);
    assert(active.rim_style == 1 && active.content_aware == 1);

    /* Titled inactive: radius 12 sigma pt, density 0.45, offset 8. */
    assert(fabsf(inactive.std_dev - 12.0f) < 1e-6f);
    assert(fabsf(inactive.density - 0.45f) < 1e-6f);
    assert(inactive.offset_x == 0 && inactive.offset_y == 8);
    assert(fabsf(inactive.rim_density - 0.85f) < 1e-6f);
    assert(fabsf(inactive.rim_radius - 2.0f) < 1e-6f);
    assert(fabsf(inactive.inner_rim_density - 0.18f) < 1e-6f);
    assert(fabsf(inactive.inner_rim_radius - 3.0f) < 1e-6f);

    /* Borderless and panel: radius 8 sigma pt, density 0.30, offset 4. */
    assert(fabsf(borderless.std_dev - 8.0f) < 1e-6f);
    assert(fabsf(borderless.density - 0.30f) < 1e-6f);
    assert(borderless.offset_x == 0 && borderless.offset_y == 4);
    assert(fabsf(borderless.rim_density - 0.85f) < 1e-6f);
    assert(fabsf(borderless.rim_radius - 2.0f) < 1e-6f);
    assert(fabsf(borderless.inner_rim_density - 0.20f) < 1e-6f);
    assert(fabsf(borderless.inner_rim_radius - 3.0f) < 1e-6f);

    sl_shadow_params_t legacy_active;
    sl_shadow_default_params(1, &legacy_active);
    assert(fabsf(legacy_active.std_dev - active.std_dev) < 1e-6f);
    assert(fabsf(legacy_active.density - active.density) < 1e-6f);
    assert(legacy_active.offset_y == active.offset_y);
}

static void test_radius_is_gaussian_sigma_in_points(void) {
    /* Sent radius acts as sigma in points, at 1x and 2x backing scale. */
    assert(sl_shadow_radius_px(20.0f, 1.0f) == 20);
    assert(sl_shadow_radius_px(20.0f, 2.0f) == 40);
    assert(sl_shadow_radius_px(12.0f, 1.0f) == 12);
    assert(sl_shadow_radius_px(12.0f, 2.0f) == 24);
    assert(sl_shadow_radius_px(8.0f, 1.0f) == 8);
    assert(sl_shadow_radius_px(8.0f, 2.0f) == 16);
    assert(sl_shadow_radius_px(-3.0f, 2.0f) == 0);
    assert(sl_shadow_radius_px(200.0f, 1.0f) == 128);
    assert(sl_shadow_outer_rim_width_px(2.0f) == 1.0f);
    assert(sl_shadow_inner_rim_width_px(2.0f) == 2.0f);
    assert(sl_shadow_inner_rim_width_px(1.0f) == 1.0f);
}

static void test_window_resolution_and_has_shadow_no(void) {
    sl_shadow_params_t p;
    /* Titled active/inactive default dictionaries. */
    assert(sl_shadow_resolve_window(1, 1, 1, 0, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(fabsf(p.std_dev - 20.0f) < 1e-6f && fabsf(p.density - 0.70f) < 1e-6f);
    assert(p.offset_y == 18);
    assert(sl_shadow_resolve_window(0, 1, 1, 0, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(fabsf(p.std_dev - 12.0f) < 1e-6f && fabsf(p.density - 0.45f) < 1e-6f);
    assert(p.offset_y == 8);

    /* Borderless/panel with custom shadow or backdrop gets 8 / 0.30 / 4. */
    assert(sl_shadow_resolve_window(1, 0, 1, 1, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);
    assert(p.offset_y == 4);
    assert(sl_shadow_resolve_window(1, 0, 1, 0, 1, 8.0f, 0.30f, 0, 4, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);

    /* hasShadow=NO sends zero properties: no shadow even on titled windows. */
    assert(sl_shadow_resolve_window(1, 1, 1, 0, 1, 0, 0, 0, 0, 0, &p) == 0);
    assert(p.style == SL_SHADOW_STYLE_NONE);
    assert(sl_shadow_resolve_window(1, 0, 1, 1, 1, 0, 0, 0, 0, 0, &p) == 0);
    assert(sl_shadow_resolve_window(1, 0, 1, 0, 0, 0, 0, 0, 0, 0, &p) == 0);

    /* AppKit sends the exact title dictionaries as custom properties; inactive
     * sent values keep inactive rims even before server focus updates. */
    assert(sl_shadow_resolve_window(0, 1, 1, 0, 1, 20.0f, 0.70f, 0, 18, 0, &p) == 1);
    assert(fabsf(p.std_dev - 20.0f) < 1e-6f && fabsf(p.density - 0.70f) < 1e-6f);
    assert(p.offset_y == 18 && fabsf(p.rim_density - 0.95f) < 1e-6f &&
           fabsf(p.inner_rim_density - 0.20f) < 1e-6f);
    assert(sl_shadow_resolve_window(1, 1, 1, 0, 1, 12.0f, 0.45f, 0, 8, 0, &p) == 1);
    assert(fabsf(p.std_dev - 12.0f) < 1e-6f && fabsf(p.density - 0.45f) < 1e-6f);
    assert(p.offset_y == 8 && fabsf(p.rim_density - 0.85f) < 1e-6f &&
           fabsf(p.inner_rim_density - 0.18f) < 1e-6f);
    assert(sl_shadow_resolve_window(1, 0, 1, 0, 1, 8.0f, 0.30f, 0, 4, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);
    assert(p.offset_y == 4 && fabsf(p.rim_density - 0.85f) < 1e-6f &&
           fabsf(p.inner_rim_density - 0.20f) < 1e-6f);
}

static void test_host_default_has_shadow_and_active(void) {
    /* Measured on host macOS AppKit. */
    assert(sl_window_default_has_shadow(0, 0) == 0);
    assert(sl_window_default_has_shadow(1, 0) == 0);
    assert(sl_window_default_has_shadow(0, 1) == 1);
    assert(sl_window_default_has_shadow(1, 1) == 1);
    assert(sl_window_default_has_shadow(0, 0x80) == 0);
    assert(sl_window_default_has_shadow(1, 0x80) == 1);
    assert(sl_window_default_has_shadow(0, 0x81) == 1);
    assert(sl_window_default_has_shadow(0, 0x10) == 0);
    assert(sl_window_default_has_shadow(1, 0x10) == 0);
    assert(sl_window_shadow_is_active(1, 0) == 1); /* key panel */
    assert(sl_window_shadow_is_active(0, 1) == 1); /* main window while panel key */
    assert(sl_window_shadow_is_active(1, 1) == 1);
    assert(sl_window_shadow_is_active(0, 0) == 0);
}

static void test_transparent_borderless_shadow_held_back(void) {
    sl_shadow_params_t p;
    /* Non-opaque borderless popover/menu: no rectangular frame shadow or rim. */
    assert(sl_shadow_resolve_window(1, 0, 0, 1, 1, 8.0f, 0.30f, 0, 4, 0, &p) == 0);
    assert(p.style == SL_SHADOW_STYLE_NONE);
    assert(sl_shadow_resolve_window(0, 0, 0, 1, 0, 0, 0, 0, 0, 0, &p) == 0);
    /* Opaque borderless panel still resolves the borderless/panel style. */
    assert(sl_shadow_resolve_window(1, 0, 1, 1, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);
}

static void test_bounds_from_resolved_params_and_scale(void) {
    sl_shadow_params_t active, inactive;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &active);
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 0, &inactive);
    const float scales[] = {1.0f, 1.25f, 1.5f, 2.0f};
    int32_t prev_w = 0, prev_h = 0;
    for (size_t i = 0; i < 4; i++) {
        float sc = scales[i];
        sl_clip_rect_t b;
        sl_shadow_bounds(&active, sc, 100, 100, 200, 150, &b);
        float ext = sl_shadow_support_extent_px(&active, sc);
        float sigma = sl_shadow_effective_stdev(active.std_dev, sc);
        float alpha = active.density * 0.5f * erfcf(ext / (sigma * 1.4142135623730951f));
        assert(alpha <= 0.5f / 255.0f + 1e-6f);
        int32_t oy = (int32_t)lroundf((float)active.offset_y * sc);
        int32_t eceil = (int32_t)ceilf(ext);
        assert(100 - b.x0 == eceil); /* symmetric sides */
        assert(b.x1 - 300 == eceil);
        assert(100 - b.y0 == eceil - oy); /* shadow shifted down */
        assert(b.y1 - 250 == eceil + oy);
        assert((b.y1 - 250) > (100 - b.y0));
        int32_t w = b.x1 - b.x0, h = b.y1 - b.y0;
        assert(w > prev_w && h > prev_h);
        prev_w = w;
        prev_h = h;
        sl_clip_rect_t bi;
        sl_shadow_bounds(&inactive, sc, 100, 100, 200, 150, &bi);
        assert(bi.x1 - bi.x0 < w); /* inactive density has a shorter tail */
    }
    assert(fabsf(sl_shadow_support_extent_px(&active, 1.0f) * 1.5f -
                 sl_shadow_support_extent_px(&active, 1.5f)) < 0.001f);
    assert(fabsf(sl_shadow_support_extent_px(&active, 1.0f) * 1.25f -
                 sl_shadow_support_extent_px(&active, 1.25f)) < 0.001f);
}

static void test_shadow_draw_bounds_and_cache_hits(void) {
    const float scales[2] = {1.25f, 1.5f};
    int32_t prev_l = 0, prev_b = 0;
    for (int si = 0; si < 2; si++) {
        float sc = scales[si];
        sl_shadow_params_t p;
        sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
        sl_clip_rect_t b;
        sl_shadow_bounds(&p, sc, 100, 100, 360, 240, &b);
        assert(b.x0 >= 0 && b.y0 >= 0 && b.x1 < 800 && b.y1 < 600);
        assert(prev_l == 0 || b.x1 - (100 + 360) > prev_l);
        const int W = 800, H = 600;
        uint32_t *fb = (uint32_t *)malloc((size_t)W * (size_t)H * 4u);
        assert(fb != NULL);
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < W * H; i++)
                fb[i] = 0xff202020u;
            sl_clip_rect_t dirty = {0, 0, W, H};
            sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, 100, 100, 360, 240, 0.0f,
                                       &p, 1.0f, sc);
            if (pass == 0) {
                /* Outside the shared support bounds nothing may change. */
                assert(fb[3 * W + (b.x1 + 3)] == 0xff202020u);
                assert(fb[(b.y1 + 3) * W + 200] == 0xff202020u);
                /* Inside the ring the shadow must actually modify the pixel. */
                assert(fb[(100 + 120) * W + (100 + 360 + 10)] != 0xff202020u);
            }
        }
        uint64_t hits = 0, misses = 0;
        sl_shadow_get_cache_stats(&hits, &misses);
        assert(hits >= 1 && misses >= 1);
        /* A repeated draw with identical geometry must hit the shadow cache. */
        uint64_t h0 = 0, m0 = 0, h1 = 0, m1 = 0;
        sl_shadow_get_cache_stats(&h0, &m0);
        sl_clip_rect_t dirty = {0, 0, W, H};
        sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, 100, 100, 360, 240, 0.0f, &p,
                                   1.0f, sc);
        sl_shadow_get_cache_stats(&h1, &m1);
        assert(h1 > h0 && m1 == m0);
        prev_l = b.x1 - (100 + 360);
        prev_b = b.y1 - (100 + 240);
        free(fb);
    }
    assert(prev_b > prev_l);
}

static void fill_bg(uint32_t *fb, int w, int h) {
    for (int i = 0; i < w * h; i++)
        fb[i] = 0xff808080u;
}

static int byte_of(uint32_t px) {
    return (int)(px & 0xffu);
}

static float alpha_from_grey(uint32_t px) {
    return (128.0f - (float)byte_of(px)) / 128.0f;
}

static void render_shadow_only(uint32_t *fb, int W, int H, int wx, int wy, int ww, int wh,
                               sl_shadow_style_t style, int focused, float alpha, float scale) {
    fill_bg(fb, W, H);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(style, focused, &p);
    p.flags = SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM;
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)fb, (uint32_t)W, (uint32_t)H, (uint32_t)W * 4u, dirty, wx,
                               wy, ww, wh, 0.0f, &p, alpha, scale);
}

static void test_sent_shadow_profiles_display_space(void) {
    enum { W = 900, H = 800 };
    uint32_t *fb = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(fb != NULL);
    int wx = 250, wy = 180, ww = 320, wh = 220;
    int bottom = wy + wh;
    int midx = wx + ww / 2;

    struct case_t {
        sl_shadow_style_t style;
        int focused;
        float sigma_pt, density, offset_pt;
    } cases[] = {
        {SL_SHADOW_STYLE_TITLED, 1, 20.0f, 0.70f, 18.0f},
        {SL_SHADOW_STYLE_TITLED, 0, 12.0f, 0.45f, 8.0f},
        {SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, 8.0f, 0.30f, 4.0f},
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        for (float scale = 1.0f; scale <= 2.0f; scale += 1.0f) {
            render_shadow_only(fb, W, H, wx, wy, ww, wh, cases[c].style, cases[c].focused, 1.0f,
                               scale);
            float sigma = cases[c].sigma_pt * scale;
            float off = cases[c].offset_pt * scale;
            const int ds[] = {2, 8, 16};
            for (size_t di = 0; di < sizeof(ds) / sizeof(ds[0]); di++) {
                int d = ds[di];
                int py = bottom + d;
                float ds_px = (float)d + 0.5f - off; /* SDF at pixel centre */
                float expected =
                    cases[c].density * 0.5f * erfcf(ds_px / (sigma * 1.4142135623730951f));
                float got = alpha_from_grey(fb[py * W + midx]);
                assert(fabsf(got - expected) < 0.02f);
            }
            /* Sent offset makes the bottom darker than the top at equal distance. */
            int top_py = wy - 1 - 8;
            int bot_py = bottom + 8;
            assert(alpha_from_grey(fb[bot_py * W + midx]) >
                   alpha_from_grey(fb[top_py * W + midx]) + 0.05f);
        }
    }
    free(fb);
}

static void test_shadow_follows_window_alpha(void) {
    enum { W = 900, H = 800 };
    uint32_t *full = (uint32_t *)malloc((size_t)W * H * 4u);
    uint32_t *half = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(full != NULL && half != NULL);
    int wx = 250, wy = 180, ww = 320, wh = 220;
    render_shadow_only(full, W, H, wx, wy, ww, wh, SL_SHADOW_STYLE_TITLED, 1, 1.0f, 2.0f);
    render_shadow_only(half, W, H, wx, wy, ww, wh, SL_SHADOW_STYLE_TITLED, 1, 0.5f, 2.0f);
    int py = wy + wh + 8;
    int px = wx + ww / 2;
    float a1 = alpha_from_grey(full[py * W + px]);
    float ah = alpha_from_grey(half[py * W + px]);
    assert(a1 > 0.05f);
    assert(fabsf(ah - 0.5f * a1) < 0.015f);
    free(full);
    free(half);
}

static void test_outer_and_inner_rim_widths_at_2x(void) {
    enum { W = 600, H = 500 };
    uint32_t *fb = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(fb != NULL);
    int wx = 120, wy = 100, ww = 240, wh = 160;
    int midx = wx + ww / 2, midy = wy + wh / 2;

    /* Active titled: 1px dark outer line, 2px bright inner line at 2x. */
    for (int i = 0; i < W * H; i++)
        fb[i] = 0xff808080u;
    for (int y = wy; y < wy + wh; y++)
        for (int x = wx; x < wx + ww; x++)
            fb[y * W + x] = 0xff000000u;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, wx, wy, ww, wh, 0.0f, &p, 1.0f,
                               2.0f);

    /* Outside left edge: pixel 0 is near-black (density 0.95), pixel 1 jumps up. */
    int outer = byte_of(fb[midy * W + wx - 1]);
    int next = byte_of(fb[midy * W + wx - 2]);
    assert(outer <= 12);
    assert(next > 40);
    /* Outside bottom edge also has exactly a 1-pixel dark line. */
    assert(byte_of(fb[(wy + wh) * W + midx]) <= 12);

    /* Inside left/bottom: first two physical pixels are 0.20 white over black -> 51. */
    assert(abs(byte_of(fb[midy * W + wx]) - 51) <= 2);
    assert(abs(byte_of(fb[midy * W + wx + 1]) - 51) <= 2);
    assert(byte_of(fb[midy * W + wx + 2]) == 0);
    assert(abs(byte_of(fb[(wy + wh - 1) * W + midx]) - 51) <= 2);
    assert(abs(byte_of(fb[(wy + wh - 2) * W + midx]) - 51) <= 2);
    assert(byte_of(fb[(wy + wh - 3) * W + midx]) == 0);
    /* Right edge is symmetric. */
    assert(abs(byte_of(fb[midy * W + wx + ww - 1]) - 51) <= 2);
    assert(abs(byte_of(fb[midy * W + wx + ww - 2]) - 51) <= 2);
    assert(byte_of(fb[midy * W + wx + ww - 3]) == 0);

    /* Inactive titled inner rim density 0.18 -> 46 on black. */
    for (int y = wy; y < wy + wh; y++)
        for (int x = wx; x < wx + ww; x++)
            fb[y * W + x] = 0xff000000u;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 0, &p);
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, wx, wy, ww, wh, 0.0f, &p, 1.0f,
                               2.0f);
    assert(abs(byte_of(fb[midy * W + wx]) - 46) <= 2);
    assert(abs(byte_of(fb[midy * W + wx + 1]) - 46) <= 2);
    assert(byte_of(fb[midy * W + wx + 2]) == 0);

    /* Borderless/panel outer 0.85, inner 0.20 at 2x. */
    for (int i = 0; i < W * H; i++)
        fb[i] = 0xff808080u;
    for (int y = wy; y < wy + wh; y++)
        for (int x = wx; x < wx + ww; x++)
            fb[y * W + x] = 0xff000000u;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, wx, wy, ww, wh, 0.0f, &p, 1.0f,
                               2.0f);
    assert(byte_of(fb[midy * W + wx - 1]) > outer && byte_of(fb[midy * W + wx - 1]) < 30);
    assert(abs(byte_of(fb[midy * W + wx]) - 51) <= 2);
    assert(abs(byte_of(fb[midy * W + wx + 1]) - 51) <= 2);
    assert(byte_of(fb[midy * W + wx + 2]) == 0);
    free(fb);
}

static void test_vulkan_packed_rgb_rounding(void) {
    /* Mirror the shader's packed RGB extraction. 0xffffff is exactly
     * representable as float, but adding 0.5 rounds it to 2^24, so masking
     * the bytes yields black. The fixed shader converts without +0.5. */
    float white = (float)0xffffffu;
    int buggy = (int)(white + 0.5f);
    uint32_t unpacked_buggy =
        (uint32_t)(((buggy >> 16) & 255) << 16 | ((buggy >> 8) & 255) << 8 | (buggy & 255));
    int fixed = (int)white;
    uint32_t unpacked_fixed =
        (uint32_t)(((fixed >> 16) & 255) << 16 | ((fixed >> 8) & 255) << 8 | (fixed & 255));
    assert(unpacked_buggy == 0u);
    assert(unpacked_fixed == 0xffffffu);
}

static void test_no_shadow_when_has_shadow_no(void) {
    enum { W = 160, H = 120 };
    uint32_t fb[W * H];
    fill_bg(fb, W, H);
    uint32_t before[W * H];
    memcpy(before, fb, sizeof(fb));
    sl_shadow_params_t zero;
    memset(&zero, 0, sizeof(zero));
    zero.focused = 1;
    zero.custom = 1;
    zero.style = SL_SHADOW_STYLE_TITLED;
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, 40, 30, 80, 60, 0.0f, &zero,
                               1.0f, 2.0f);
    assert(memcmp(fb, before, sizeof(fb)) == 0);
}

int main(void) {
    test_sent_parameters();
    test_radius_is_gaussian_sigma_in_points();
    test_host_default_has_shadow_and_active();
    test_window_resolution_and_has_shadow_no();
    test_transparent_borderless_shadow_held_back();
    test_bounds_from_resolved_params_and_scale();
    test_shadow_draw_bounds_and_cache_hits();
    test_sent_shadow_profiles_display_space();
    test_shadow_follows_window_alpha();
    test_outer_and_inner_rim_widths_at_2x();
    test_vulkan_packed_rgb_rounding();
    test_no_shadow_when_has_shadow_no();
    printf("PASS shadow_parity_test\n");
    return 0;
}
