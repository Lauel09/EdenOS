/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* GitHub #149 host regression tests:
 *  - short/wide panel (Dock/tooltip) shadows use the nine-slice cache
 *  - large resized windows share one canonical shadow cache entry
 *  - live-resize blits keep the start scale and fixed-edge anchor (no stretch)
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLBackdropBlur.c"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static void reset_shadow_cache(void) {
    for (int i = 0; i < SL_SHADOW_CACHE_SLOTS; i++)
        sl_shadow_cache_free(&g_shadow_cache[i]);
    g_shadow_cache_clock = 1;
    g_shadow_cache_hits = 0;
    g_shadow_cache_misses = 0;
}

static void test_short_wide_shadow_uses_cache(void) {
    const int W = 2560, H = 1600;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    reset_shadow_cache();
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 806, 1448, 884, 132, 20.0f, &p, 1.0f, 2.0f);
    uint64_t h1 = 0, m1 = 0;
    sl_shadow_get_cache_stats(&h1, &m1);
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 806, 1448, 884, 132, 20.0f, &p, 1.0f, 2.0f);
    uint64_t h2 = 0, m2 = 0;
    sl_shadow_get_cache_stats(&h2, &m2);
    /* Before the fix this Dock-sized window missed use_cache entirely
     * (eh < patch*2), giving 0 hits / 0 misses and a per-pixel fallback. */
    check("short_wide_shadow_cache_built", m1 == 1);
    check("short_wide_shadow_cache_hit", h2 >= h1 + 1 && m2 == m1);
    free(fb);
}

static void test_large_resize_reuses_canonical_shadow(void) {
    const int W = 2560, H = 1600;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    reset_shadow_cache();
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 200, 100, 1800, 1200, 20.0f, &p, 1.0f, 2.0f);
    uint64_t h1 = 0, m1 = 0;
    sl_shadow_get_cache_stats(&h1, &m1);
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 200, 100, 1840, 1200, 20.0f, &p, 1.0f, 2.0f);
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 200, 100, 1800, 1240, 20.0f, &p, 1.0f, 2.0f);
    uint64_t h2 = 0, m2 = 0;
    sl_shadow_get_cache_stats(&h2, &m2);
    check("large_resize_shadow_single_build", m1 == 1 && m2 == 1);
    check("large_resize_shadow_cache_hits", h2 >= h1 + 2);
    free(fb);
}

static void test_resize_blit_anchor_no_stretch(void) {
    const int32_t wx = 320, wy = 120, ww = 1920, wh = 1224;
    const int32_t sw = 1600, sh = 1000;
    struct {
        int part;
        int expect_r;
        int expect_b;
    } cases[] = {
        {WM_PART_RESIZE_R, 0, 0},  {WM_PART_RESIZE_B, 0, 0},  {WM_PART_RESIZE_L, 1, 0},
        {WM_PART_RESIZE_T, 0, 1},  {WM_PART_RESIZE_TL, 1, 1}, {WM_PART_RESIZE_TR, 0, 1},
        {WM_PART_RESIZE_BL, 1, 0}, {WM_PART_RESIZE_BR, 0, 0}, {0, 0, 0},
    };
    int ok_dims = 1, ok_anchor = 1;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        int32_t x = 0, y = 0, w = 0, h = 0;
        ca_resize_blit_rect(wx, wy, ww, wh, sw, sh, cases[i].part, 1, 1, 1, 1, &x, &y, &w, &h);
        if (w != sw || h != sh)
            ok_dims = 0;
        int32_t ex = wx + (cases[i].expect_r ? (ww - sw) : 0);
        int32_t ey = wy + (cases[i].expect_b ? (wh - sh) : 0);
        if (x != ex || y != ey || x < wx || y < wy || x + w > wx + ww || y + h > wy + wh)
            ok_anchor = 0;
    }
    check("resize_blit_preserves_surface_size", ok_dims);
    check("resize_blit_anchors_fixed_edge", ok_anchor);
}

static void test_resize_blit_scope(void) {
    /* Scaled stale blit only while the live-resize latch is armed. */
    check("resize_blit_live_stale_is_scaled", ca_use_resize_blit_scaled(1, 1920, 1224, 1840, 1224));
    /* A 1x surface (960x612) in a 2x-sized window (1920x1224) outside a live
     * resize must take the normal scaling path, never the anchored crop path. */
    check("resize_blit_1x_surface_on_2x_screen_scales",
          !ca_use_resize_blit_scaled(0, 1920, 1224, 960, 612));
    /* A surface matching its frame at the start scale ends the guard. */
    check("resize_blit_matching_surface_skips_guard",
          !ca_use_resize_blit_scaled(1, 1920, 1224, 1920, 1224));
    /* Latched anchor part still applies after mouse-up (right edge drag). */
    int32_t x = 0, y = 0, w = 0, h = 0;
    ca_resize_blit_rect(320, 116, 2080, 1224, 1920, 1224, WM_PART_RESIZE_R, 1, 1, 1, 1, &x, &y, &w,
                        &h);
    check("resize_blit_anchor_after_mouseup", x == 320 && y == 116 && w == 1920 && h == 1224);
    /* 1x app on 2x screen: late 168x80 surface draws at 2x (336x160) anchored. */
    ca_resize_blit_rect(40, 800, 432, 160, 168, 80, WM_PART_RESIZE_R, 240, 120, 160, 80, &x, &y, &w,
                        &h);
    check("resize_blit_1x_late_surface_keeps_scale", x == 40 && y == 800 && w == 336 && h == 160);
    check("resize_matches_frame_1x_and_2x",
          ca_resize_surface_matches_frame(432, 160, 216, 80, 240, 120, 160, 80) &&
              ca_resize_surface_matches_frame(432, 160, 432, 160, 240, 240, 160, 160));
    check("resize_stale_surface_not_final",
          !ca_resize_surface_matches_frame(432, 160, 168, 80, 240, 120, 160, 80));
}

static void test_dock_shell_shadow_cache(void) {
    /* Blur OFF (material None) Dock pill still publishes its corner radius. */
    float corner = sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_NONE, 24.0f, 0, 2.0f);
    float cr = ca_resolve_window_corner_radius_px(corner, corner, 0, 0, SL_BACKDROP_MATERIAL_NONE,
                                                  0, HM_WIN_LEVEL_DOCK, 884, 132, 2560, 1600,
                                                  SL_HARMONY_THEME_MODERN, 2.0f);
    check("dock_shell_material_none_keeps_corner", cr > 0.5f);
    check("dock_shell_uses_rounded_shadow_not_alpha_shape",
          !sl_shadow_uses_alpha_shape(0, 0, 0, corner, cr));
    const int W = 2560, H = 1600;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    reset_shadow_cache();
    /* Dock pill widths during a hover sweep. */
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 838, 1448, 884, 132, cr, &p, 1.0f, 2.0f);
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 807, 1448, 935, 132, cr, &p, 1.0f, 2.0f);
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 806, 1448, 940, 132, cr, &p, 1.0f, 2.0f);
    uint64_t h = 0, m = 0;
    sl_shadow_get_cache_stats(&h, &m);
    check("dock_hover_pill_shadow_cache_single_build", m == 1 && h >= 2);
    free(fb);
}

static void test_blur_apply_deterministic(void) {
    const int W = 256, H = 192;
    uint8_t *a = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    uint8_t *b = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    assert(a != NULL && b != NULL);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint32_t px = (255u << 24) | ((uint32_t)(40 + (y * 160) / H) << 16) |
                          ((uint32_t)(70 + (x * 120) / W) << 8) | (uint32_t)(90 + ((x + y) % 80));
            memcpy(a + ((size_t)y * W + x) * 4u, &px, 4u);
            memcpy(b + ((size_t)y * W + x) * 4u, &px, 4u);
        }
    }
    uint8_t src_px[4];
    memcpy(src_px, a + ((size_t)96 * W + 96) * 4u, 4u);
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_backdrop_apply_bgra(a, W, H, W * 4, dirty, 7, 24, 24, 200, 140,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, 0, 18.0f, 20.0f, 0.3f, 1.0f, 2.0f);
    sl_backdrop_apply_bgra(b, W, H, W * 4, dirty, 7, 24, 24, 200, 140,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, 0, 18.0f, 20.0f, 0.3f, 1.0f, 2.0f);
    check("blur_optimized_path_deterministic", memcmp(a, b, (size_t)W * H * 4u) == 0);
    /* The blurred interior must differ from the sharp source. */
    check("blur_optimized_path_changes_pixels",
          memcmp(a + ((size_t)96 * W + 96) * 4u, src_px, 4u) != 0);
    free(a);
    free(b);
}

/* Mirrors CoreServices/SkyLightServer/shaders/blur_up.frag: saturation,
 * Light/Dark calibration, clamp, then translucent tint. */
static void shader_blur_expected(int r, int g, int b, const sl_backdrop_preset_t *p, int dark,
                                 float tint_override, int out[3]) {
    float sat = p->saturation;
    float c[3] = {(float)r, (float)g, (float)b};
    float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
    for (int i = 0; i < 3; i++)
        c[i] = luma + (c[i] - luma) * sat;
    if (dark) {
        c[0] *= 0.90f;
        c[1] *= 0.90f;
        c[2] *= 0.92f;
    } else {
        c[0] = c[0] * 0.95f + 12.0f;
        c[1] = c[1] * 0.95f + 12.0f;
        c[2] = c[2] * 0.95f + 13.0f;
    }
    for (int i = 0; i < 3; i++) {
        if (c[i] < 0.0f)
            c[i] = 0.0f;
        if (c[i] > 255.0f)
            c[i] = 255.0f;
    }
    float tint_a = tint_override >= 0.0f ? (tint_override > 1.0f ? 1.0f : tint_override)
                                         : (dark ? p->dark_tint_alpha : p->light_tint_alpha);
    float tint[3] = {(float)(dark ? p->dark_r : p->light_r), (float)(dark ? p->dark_g : p->light_g),
                     (float)(dark ? p->dark_b : p->light_b)};
    for (int i = 0; i < 3; i++) {
        float v = floorf(c[i] * (1.0f - tint_a) + tint[i] * tint_a + 0.5f);
        if (v < 0.0f)
            v = 0.0f;
        if (v > 255.0f)
            v = 255.0f;
        out[i] = (int)v;
    }
}

static void test_blur_color_matches_shader(void) {
    const int W = 96, H = 64;
    const int colors[4][3] = {{220, 30, 30}, {30, 200, 40}, {40, 70, 160}, {100, 100, 100}};
    const float tint_overrides[2] = {-1.0f, 0.0f};
    uint8_t *fb = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    assert(fb != NULL);
    sl_backdrop_set_blur_enabled(1);
    sl_backdrop_set_harmony_style(SL_HARMONY_THEME_MODERN, 0);
    int fails[2] = {0, 0};
    int grey_fail = 0;
    const int samples[2][2] = {{W / 2, H / 2}, {W / 2, 1}}; /* fast + corner path */
    for (int dark = 0; dark < 2; dark++) {
        for (int material = SL_BACKDROP_MATERIAL_TITLEBAR;
             material <= SL_BACKDROP_MATERIAL_FULLSCREEN_UI; material++) {
            sl_backdrop_preset_t p;
            sl_backdrop_get_preset(material, &p);
            for (int ti = 0; ti < 2; ti++) {
                for (int ci = 0; ci < 4; ci++) {
                    uint32_t fill = (255u << 24) | ((uint32_t)colors[ci][0] << 16) |
                                    ((uint32_t)colors[ci][1] << 8) | (uint32_t)colors[ci][2];
                    for (int i = 0; i < W * H; i++)
                        memcpy(fb + (size_t)i * 4u, &fill, 4u);
                    sl_clip_rect_t dirty = {0, 0, W, H};
                    sl_backdrop_apply_bgra(fb, W, H, W * 4, dirty, (uint32_t)(material + 1), 0, 0,
                                           W, H, material, dark, 8.0f, 12.0f, tint_overrides[ti],
                                           1.0f, 1.0f);
                    int exp[3];
                    shader_blur_expected(colors[ci][0], colors[ci][1], colors[ci][2], &p, dark,
                                         tint_overrides[ti], exp);
                    for (int si = 0; si < 2; si++) {
                        const uint8_t *px = fb + ((size_t)samples[si][1] * W + samples[si][0]) * 4u;
                        int got[3] = {px[2], px[1], px[0]};
                        for (int k = 0; k < 3; k++) {
                            if (abs(got[k] - exp[k]) > 2)
                                fails[dark]++;
                        }
                        if (ci == 3 && tint_overrides[ti] == 0.0f) {
                            int lo = got[0] < got[1] ? got[0] : got[1];
                            int hi = got[0] > got[1] ? got[0] : got[1];
                            if (got[2] < lo)
                                lo = got[2];
                            if (got[2] > hi)
                                hi = got[2];
                            if (hi - lo > 2)
                                grey_fail++;
                        }
                    }
                }
            }
        }
    }
    check("blur_color_shader_parity_light", fails[0] == 0);
    check("blur_color_shader_parity_dark", fails[1] == 0);
    check("blur_grey_stays_grey", grey_fail == 0);
    sl_backdrop_set_blur_enabled(0);
    free(fb);
}

static void test_symmetric_shadow_corner_parity(void) {
    /* Horizontally symmetric shadows alias the right corner tables onto the
     * left ones, halving cache-miss table builds; the rendered output must
     * still be bit-exact mirror symmetric (#149). */
    const int W = 800, H = 600;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    const int ww = 320, wh = 240;
    const int wx = (W - ww) / 2, wy = (H - wh) / 2;
    reset_shadow_cache();
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, wx, wy, ww, wh, 20.0f, &p, 1.0f, 2.0f);
    uint64_t h = 0, m = 0;
    sl_shadow_get_cache_stats(&h, &m);
    int aliased = 0;
    for (int i = 0; i < SL_SHADOW_CACHE_SLOTS; i++) {
        if (!g_shadow_cache[i].used)
            continue;
        sl_shadow_cache_entry_t *e = &g_shadow_cache[i];
        aliased = e->corner_sym && e->corner[1] == e->corner[0] && e->corner[3] == e->corner[2] &&
                  e->pl_corner[1] == e->pl_corner[0] && e->pl_corner[3] == e->pl_corner[2] &&
                  e->pl_valid;
    }
    int mismatches = 0;
    for (int y = 0; y < H; y++) {
        const uint32_t *row = (const uint32_t *)(fb + (size_t)y * W * 4u);
        for (int x = 0; x < W / 2; x++) {
            if (row[x] != row[W - 1 - x])
                mismatches++;
        }
    }
    check("shadow_symmetric_cache_aliases_corners", aliased && m == 1);
    check("shadow_symmetric_render_mirror_exact", mismatches == 0 && h == 0);
    free(fb);
}

static void test_asymmetric_shadow_keeps_four_corners(void) {
    const int W = 400, H = 300;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 0, &p);
    p.custom = 1;
    p.offset_x = 4; /* non-zero horizontal shadow offset breaks mirror symmetry */
    sl_clip_rect_t dirty = {0, 0, W, H};
    reset_shadow_cache();
    sl_draw_window_shadow_bgra(fb, W, H, W * 4, dirty, 100, 80, 180, 120, 16.0f, &p, 1.0f, 2.0f);
    int distinct = 0;
    for (int i = 0; i < SL_SHADOW_CACHE_SLOTS; i++) {
        if (!g_shadow_cache[i].used)
            continue;
        sl_shadow_cache_entry_t *e = &g_shadow_cache[i];
        distinct = !e->corner_sym && e->corner[1] != e->corner[0] && e->corner[3] != e->corner[2] &&
                   e->pl_corner[1] != e->pl_corner[0] && e->pl_corner[3] != e->pl_corner[2];
    }
    check("shadow_asymmetric_cache_keeps_four_corners", distinct);
    free(fb);
}

int main(void) {
    test_short_wide_shadow_uses_cache();
    test_large_resize_reuses_canonical_shadow();
    test_resize_blit_anchor_no_stretch();
    test_resize_blit_scope();
    test_dock_shell_shadow_cache();
    test_blur_apply_deterministic();
    test_blur_color_matches_shader();
    test_symmetric_shadow_corner_parity();
    test_asymmetric_shadow_keeps_four_corners();
    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
