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
                                                  (float)HM_CORNER_RADIUS_WINDOW_PT, 2.0f);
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

static void reset_blur_cache(void) {
    sl_backdrop_set_blur_enabled(0);
    sl_backdrop_set_blur_enabled(1);
    g_bd_out_hits = 0;
    g_bd_out_misses = 0;
    g_bd_src_misses = 0;
}

static void fill_blur_source(uint8_t *buf, int W, int H) {
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint32_t px = (255u << 24) | ((uint32_t)(30 + (y * 170) / H) << 16) |
                          ((uint32_t)(50 + (x * 140) / W) << 8) | (uint32_t)(70 + ((x + y) % 110));
            memcpy(buf + ((size_t)y * W + x) * 4u, &px, 4u);
        }
    }
}

static void test_blur_cache_reuses_unchanged_backdrop(void) {
    const int W = 256, H = 192;
    size_t bytes = (size_t)W * (size_t)H * 4u;
    uint8_t *src = (uint8_t *)malloc(bytes);
    uint8_t *a = (uint8_t *)malloc(bytes);
    uint8_t *b = (uint8_t *)malloc(bytes);
    uint8_t *c = (uint8_t *)malloc(bytes);
    assert(src != NULL && a != NULL && b != NULL && c != NULL);
    fill_blur_source(src, W, H);
    memcpy(a, src, bytes);
    memcpy(b, src, bytes);
    reset_blur_cache();

    sl_clip_rect_t full = {0, 0, W, H};
    sl_backdrop_apply_bgra(a, W, H, W * 4, full, 77, 24, 24, 200, 140, SL_BACKDROP_MATERIAL_DOCK, 0,
                           0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    int have_out = 0;
    for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
        if (g_bd_cache[i].key == 77 && g_bd_cache[i].out_valid && g_bd_cache[i].out_buf != NULL &&
            g_bd_cache[i].xmap != NULL && g_bd_cache[i].hblock != NULL)
            have_out = 1;
    }
    check("blur_cache_output_built",
          have_out && g_bd_out_misses == 1 && g_bd_out_hits == 0 && g_bd_src_misses == 1);
    check("blur_cache_within_budget",
          sl_backdrop_blur_buffer_bytes() > 0 &&
              sl_backdrop_blur_buffer_bytes() <= SL_BACKDROP_CACHE_MAX_BYTES);

    /* Same clean backdrop in another framebuffer must reuse the cached final
     * blurred output without re-running source hash misses or blur passes. */
    sl_backdrop_apply_bgra(b, W, H, W * 4, full, 77, 24, 24, 200, 140, SL_BACKDROP_MATERIAL_DOCK, 0,
                           0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    check("blur_cache_unchanged_backdrop_hit", g_bd_out_hits == 1 && g_bd_out_misses == 1 &&
                                                   g_bd_src_misses == 1 &&
                                                   memcmp(a, b, bytes) == 0);

    /* Partial dirty clip reuses the full cached output but only rewrites the
     * clipped pixels, leaving the rest of the destination untouched. */
    memcpy(c, src, bytes);
    sl_clip_rect_t partial = {110, 80, 170, 140};
    sl_backdrop_apply_bgra(c, W, H, W * 4, partial, 77, 24, 24, 200, 140, SL_BACKDROP_MATERIAL_DOCK,
                           0, 0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    int clip_ok = 1;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const uint8_t *pa = a + ((size_t)y * W + x) * 4u;
            const uint8_t *pc = c + ((size_t)y * W + x) * 4u;
            const uint8_t *ps = src + ((size_t)y * W + x) * 4u;
            int inside = (x >= partial.x0 && x < partial.x1 && y >= partial.y0 && y < partial.y1);
            if (inside) {
                if (memcmp(pa, pc, 4u) != 0)
                    clip_ok = 0;
            } else if (memcmp(ps, pc, 4u) != 0) {
                clip_ok = 0;
            }
        }
    }
    check("blur_cache_partial_clip_hits_and_clips",
          g_bd_out_hits == 2 && g_bd_out_misses == 1 && clip_ok);

    /* A changed source pixel inside the blurred window invalidates both the
     * source cache and the final output cache. */
    memcpy(b, src, bytes);
    for (int y = 100; y < 112; y++) {
        for (int x = 100; x < 112; x++) {
            uint32_t *p = (uint32_t *)(b + ((size_t)y * W + x) * 4u);
            *p = (*p & 0x00FFFFFFu) | (220u << 24);
            *p ^= 0x00FFFFFFu;
        }
    }
    sl_backdrop_apply_bgra(b, W, H, W * 4, full, 77, 24, 24, 200, 140, SL_BACKDROP_MATERIAL_DOCK, 0,
                           0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    check("blur_cache_changed_backdrop_misses", g_bd_src_misses == 2 && g_bd_out_misses == 2 &&
                                                    g_bd_out_hits == 2 && memcmp(a, b, bytes) != 0);

    sl_backdrop_set_blur_enabled(0);
    check("blur_cache_disabled_frees_memory", sl_backdrop_blur_buffer_bytes() == 0);
    free(src);
    free(a);
    free(b);
    free(c);
}

static void test_blur_cache_partial_miss_clips(void) {
    const int W = 256, H = 192;
    size_t bytes = (size_t)W * (size_t)H * 4u;
    uint8_t *src = (uint8_t *)malloc(bytes);
    uint8_t *part = (uint8_t *)malloc(bytes);
    uint8_t *full = (uint8_t *)malloc(bytes);
    assert(src != NULL && part != NULL && full != NULL);
    fill_blur_source(src, W, H);
    memcpy(part, src, bytes);
    memcpy(full, src, bytes);
    reset_blur_cache();
    /* First use is a miss with a partial clip that crosses rounded corners:
     * the fused render/apply path must only touch the clip, while the cached
     * full output still matches a later full-window hit bit for bit. */
    sl_clip_rect_t partial = {10, 10, 110, 100};
    sl_clip_rect_t all = {0, 0, W, H};
    sl_backdrop_apply_bgra(part, W, H, W * 4, partial, 79, 24, 24, 200, 140,
                           SL_BACKDROP_MATERIAL_DOCK, 0, 0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    sl_backdrop_apply_bgra(full, W, H, W * 4, all, 79, 24, 24, 200, 140, SL_BACKDROP_MATERIAL_DOCK,
                           0, 0.0f, 16.0f, -1.0f, 1.0f, 1.0f);
    int ok = 1;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const uint8_t *pp = part + ((size_t)y * W + x) * 4u;
            const uint8_t *pf = full + ((size_t)y * W + x) * 4u;
            const uint8_t *ps = src + ((size_t)y * W + x) * 4u;
            int inside = (x >= partial.x0 && x < partial.x1 && y >= partial.y0 && y < partial.y1);
            if (inside) {
                if (memcmp(pp, pf, 4u) != 0)
                    ok = 0;
            } else if (memcmp(pp, ps, 4u) != 0) {
                ok = 0;
            }
        }
    }
    check("blur_cache_partial_miss_clips",
          ok && g_bd_out_misses == 1 && g_bd_out_hits == 1 && g_bd_src_misses == 1);
    sl_backdrop_set_blur_enabled(0);
    free(src);
    free(part);
    free(full);
}

static void test_blur_partial_clip_middle_of_bar_matches_full(void) {
    const int W = 512, H = 96, mb_h = 52;
    const int mx0 = W / 2 - 40, mx1 = W / 2 + 40;
    size_t bytes = (size_t)W * (size_t)H * 4u;
    uint8_t *clean = (uint8_t *)malloc(bytes);
    uint8_t *full = (uint8_t *)malloc(bytes);
    uint8_t *partial = (uint8_t *)malloc(bytes);
    assert(clean != NULL && full != NULL && partial != NULL);
    fill_blur_source(clean, W, H);
    memcpy(full, clean, bytes);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint32_t stale = (255u << 24) | (220u << 16) | (210u << 8) | 235u;
            memcpy(partial + ((size_t)y * W + x) * 4u, &stale, 4u);
        }
    }
    reset_blur_cache();

    sl_clip_rect_t all = {0, 0, W, H};
    sl_backdrop_apply_bgra(full, W, H, W * 4, all, 0xFFFF0001u, 0, 0, W, mb_h,
                           SL_BACKDROP_MATERIAL_MENU, 0, 0.0f, 0.0f, -1.0f, 1.0f, 2.0f);

    /* A status-strip dirty clip in the middle of the bar: only that clip has
     * clean background in the framebuffer, while pixels outside it still hold
     * the previously finished menu bar.  Production expands the clip to the
     * padded menu-bar blur target and recomposites clean background there. */
    ca_dirty_rect_t dirty = {mx0, 0, mx1, mb_h};
    ca_blur_clip_target_t targets[CA_BLUR_CLIP_MAX_TARGETS];
    size_t ntargets =
        ca_collect_blur_clip_targets(targets, CA_BLUR_CLIP_MAX_TARGETS, NULL, 0, W, mb_h, 0, 2.0f);
    (void)ca_blur_clip_expand(&dirty, targets, ntargets, CA_BLUR_CLIP_MAX_PASSES);
    if (dirty.x0 < 0)
        dirty.x0 = 0;
    if (dirty.y0 < 0)
        dirty.y0 = 0;
    if (dirty.x1 > W)
        dirty.x1 = W;
    if (dirty.y1 > H)
        dirty.y1 = H;
    for (int y = dirty.y0; y < dirty.y1; y++) {
        memcpy(partial + (size_t)y * W * 4u + (size_t)dirty.x0 * 4u,
               clean + (size_t)y * W * 4u + (size_t)dirty.x0 * 4u,
               (size_t)(dirty.x1 - dirty.x0) * 4u);
    }
    sl_clip_rect_t sclip = {dirty.x0, dirty.y0, dirty.x1, dirty.y1};
    sl_backdrop_apply_bgra(partial, W, H, W * 4, sclip, 0xFFFF0001u, 0, 0, W, mb_h,
                           SL_BACKDROP_MATERIAL_MENU, 0, 0.0f, 0.0f, -1.0f, 1.0f, 2.0f);
    int ok = 1;
    for (int y = 0; y < mb_h; y++) {
        for (int x = mx0; x < mx1; x++) {
            const uint8_t *pf = full + ((size_t)y * W + x) * 4u;
            const uint8_t *pp = partial + ((size_t)y * W + x) * 4u;
            if (memcmp(pf, pp, 4u) != 0)
                ok = 0;
        }
    }
    check("blur_partial_clip_middle_of_bar_matches_full", ok);
    sl_backdrop_set_blur_enabled(0);
    free(clean);
    free(full);
    free(partial);
}

static void test_blur_cache_params_and_alpha(void) {
    const int W = 256, H = 192;
    size_t bytes = (size_t)W * (size_t)H * 4u;
    uint8_t *src = (uint8_t *)malloc(bytes);
    uint8_t *a = (uint8_t *)malloc(bytes);
    uint8_t *b = (uint8_t *)malloc(bytes);
    assert(src != NULL && a != NULL && b != NULL);
    fill_blur_source(src, W, H);
    memcpy(a, src, bytes);
    memcpy(b, src, bytes);
    reset_blur_cache();
    sl_clip_rect_t full = {0, 0, W, H};
    sl_backdrop_apply_bgra(a, W, H, W * 4, full, 88, 20, 16, 180, 130,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, 1, 18.0f, 12.0f, 0.25f, 0.8f, 1.0f);
    sl_backdrop_apply_bgra(b, W, H, W * 4, full, 88, 20, 16, 180, 130,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, 1, 18.0f, 12.0f, 0.25f, 0.8f, 1.0f);
    check("blur_cache_alpha_corner_deterministic", memcmp(a, b, bytes) == 0 && g_bd_out_hits == 1 &&
                                                       g_bd_out_misses == 1 &&
                                                       g_bd_src_misses == 1);
    /* Theme/dark/geometry changes must invalidate the final output cache. */
    memcpy(b, src, bytes);
    sl_backdrop_apply_bgra(b, W, H, W * 4, full, 88, 20, 16, 180, 130,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, 0, 18.0f, 12.0f, 0.25f, 0.8f, 1.0f);
    check("blur_cache_dark_change_recomputes", g_bd_out_misses == 2 && memcmp(a, b, bytes) != 0);
    sl_backdrop_set_blur_enabled(0);
    free(src);
    free(a);
    free(b);
}

static void test_shadow_const_span_parity(void) {
    uint32_t a[37], b[37];
    for (int i = 0; i < 37; i++)
        a[i] = b[i] = 0xff102030u + (uint32_t)(i * 0x010203u);
    uint32_t samples[] = {0x80102030u, 0x40f0d0b0u, 0xffffffffu, 0x01000000u, 0x00000000u};
    int ok = 1;
    for (size_t k = 0; k < sizeof(samples) / sizeof(samples[0]); k++) {
        sl_shadow_blend_premul_const_span(a, 37, samples[k]);
        for (int i = 0; i < 37; i++) {
            uint32_t lp = samples[k];
            uint32_t sa = lp >> 24;
            if (sa == 0u)
                continue;
            uint32_t dst = b[i];
            uint32_t inv = 255u - sa;
            uint32_t ob =
                (lp & 0xffu) + (((dst & 0xffu) * inv + 1u + (((dst & 0xffu) * inv) >> 8)) >> 8);
            uint32_t og =
                ((lp >> 8) & 0xffu) +
                ((((dst >> 8) & 0xffu) * inv + 1u + ((((dst >> 8) & 0xffu) * inv) >> 8)) >> 8);
            uint32_t or_ =
                ((lp >> 16) & 0xffu) +
                ((((dst >> 16) & 0xffu) * inv + 1u + ((((dst >> 16) & 0xffu) * inv) >> 8)) >> 8);
            if (ob > 255u)
                ob = 255u;
            if (og > 255u)
                og = 255u;
            if (or_ > 255u)
                or_ = 255u;
            b[i] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
        }
    }
    for (int i = 0; i < 37; i++)
        if (a[i] != b[i])
            ok = 0;
    check("shadow_const_span_matches_scalar", ok);
}

static void blur_float_reference(const sl_backdrop_preset_t *p, int dark_mode, uint8_t r, uint8_t g,
                                 uint8_t b, uint8_t out[3]) {
    float c[3] = {(float)r, (float)g, (float)b};
    float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
    for (int i = 0; i < 3; i++)
        c[i] = luma + (c[i] - luma) * p->saturation;
    if (dark_mode) {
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
    float tint_a = dark_mode ? p->dark_tint_alpha : p->light_tint_alpha;
    float tint[3] = {(float)(dark_mode ? p->dark_r : p->light_r),
                     (float)(dark_mode ? p->dark_g : p->light_g),
                     (float)(dark_mode ? p->dark_b : p->light_b)};
    for (int i = 0; i < 3; i++) {
        float v = c[i] * (1.0f - tint_a) + tint[i] * tint_a;
        int q = (int)floorf(v + 0.5f);
        if (q < 0)
            q = 0;
        if (q > 255)
            q = 255;
        out[i] = (uint8_t)q;
    }
}

static void test_blur_saturation_preserves_hue(void) {
    /* A solid-colour backdrop must pass through the fixed-point saturation
     * matrix with the same hue as blur_up.frag's luma + (c - luma) * sat.
     * The old single-row matrix collapsed every channel to the same luma,
     * turning blue/orange/green grey. */
    static const struct {
        const char *name;
        uint8_t r, g, b;
    } colors[3] = {
        {"blue", 32, 84, 214},
        {"orange", 236, 132, 26},
        {"green", 38, 186, 72},
    };
    static const struct {
        const char *name;
        int32_t material;
    } materials[3] = {
        {"dock", SL_BACKDROP_MATERIAL_DOCK},
        {"menu", SL_BACKDROP_MATERIAL_MENU},
        {"sidebar", SL_BACKDROP_MATERIAL_SIDEBAR},
    };
    const int W = 128, H = 128;
    uint8_t *fb = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    assert(fb != NULL);
    int prev_blur = sl_backdrop_blur_is_enabled();
    sl_backdrop_set_blur_enabled(1);
    for (int mi = 0; mi < 3; mi++) {
        sl_backdrop_preset_t preset;
        sl_backdrop_get_preset(materials[mi].material, &preset);
        for (int dark = 0; dark < 2; dark++) {
            for (int ci = 0; ci < 3; ci++) {
                uint8_t sr = colors[ci].r, sg = colors[ci].g, sb = colors[ci].b;
                for (int i = 0; i < W * H; i++) {
                    fb[(size_t)i * 4u + 0u] = sb;
                    fb[(size_t)i * 4u + 1u] = sg;
                    fb[(size_t)i * 4u + 2u] = sr;
                    fb[(size_t)i * 4u + 3u] = 255;
                }
                sl_clip_rect_t dirty = {0, 0, W, H};
                sl_backdrop_apply_bgra(fb, W, H, W * 4u, dirty, 0, 0, 0, W, H,
                                       materials[mi].material, dark, 18.0f, 0.0f, -1.0f, 1.0f,
                                       1.0f);
                const uint8_t *px = fb + ((size_t)(H / 2) * W + W / 2) * 4u;
                uint8_t actual[3] = {px[2], px[1], px[0]};
                uint8_t expect[3];
                blur_float_reference(&preset, dark, sr, sg, sb, expect);
                int max_diff = 0;
                for (int c = 0; c < 3; c++) {
                    int d = abs((int)actual[c] - (int)expect[c]);
                    if (d > max_diff)
                        max_diff = d;
                }
                char name[96];
                snprintf(name, sizeof(name), "blur_hue_%s_%s_%s", colors[ci].name,
                         materials[mi].name, dark ? "dark" : "light");
                if (max_diff > 2) {
                    printf("  %s actual=(%u,%u,%u) expected=(%u,%u,%u) max_diff=%d\n", name,
                           actual[0], actual[1], actual[2], expect[0], expect[1], expect[2],
                           max_diff);
                }
                check(name, max_diff <= 2);
            }
        }
    }
    sl_backdrop_set_blur_enabled(prev_blur);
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

static void test_occlusion_culls_outside_and_below_blur_area(void) {
    ca_window_snapshot_t wins[3];
    memset(wins, 0, sizeof(wins));
    /* Window 0: opaque background window at (0, 0, 800, 600) */
    wins[0].wid = 1;
    wins[0].x = 0;
    wins[0].y = 0;
    wins[0].w = 800;
    wins[0].h = 600;
    wins[0].opaque = 1;
    wins[0].alpha = 1.0f;
    wins[0].backdrop_material = SL_BACKDROP_MATERIAL_NONE;
    /* Window 1: blurred glass window at (100, 100, 200, 200) */
    wins[1].wid = 2;
    wins[1].x = 100;
    wins[1].y = 100;
    wins[1].w = 200;
    wins[1].h = 200;
    wins[1].opaque = 0;
    wins[1].alpha = 1.0f;
    wins[1].backdrop_material = SL_BACKDROP_MATERIAL_SIDEBAR;
    /* Window 2: opaque window above the glass window */
    wins[2].wid = 3;
    wins[2].x = 120;
    wins[2].y = 120;
    wins[2].w = 600;
    wins[2].h = 400;
    wins[2].opaque = 1;
    wins[2].alpha = 1.0f;
    wins[2].backdrop_material = SL_BACKDROP_MATERIAL_NONE;

    /* Far outside the blurred window's padded ROI: full occlusion culling allowed even with blur ON. */
    ca_dirty_rect_t outside = {500, 400, 700, 500};
    check("occlusion_outside_blur_allows_all",
          ca_occlusion_max_index_for_clip(outside, wins, 3, 1, 56, 2.0f) == 3u);

    /* Overlapping the blurred window's ROI: cap at window 1 so window 0 below can still cull,
     * while window 2 above cannot skip drawing window 1's backdrop source. */
    ca_dirty_rect_t inside = {150, 150, 250, 250};
    check("occlusion_inside_blur_caps_at_lowest_blur",
          ca_occlusion_max_index_for_clip(inside, wins, 3, 1, 56, 2.0f) == 1u);

    /* With blur OFF: all windows remain eligible everywhere. */
    check("occlusion_blur_off_allows_all",
          ca_occlusion_max_index_for_clip(inside, wins, 3, 0, 56, 2.0f) == 3u);
}

static void test_blur_cache_scales_with_display_size(void) {
    reset_blur_cache();
    sl_backdrop_set_display_size(1280u, 800u);
    check("blur_cache_1x_floor_16mb",
          sl_backdrop_cache_max_bytes() == SL_BACKDROP_CACHE_MAX_BYTES);

    sl_backdrop_set_display_size(2560u, 1600u);
    size_t cap2x = sl_backdrop_cache_max_bytes();
    check("blur_cache_2x_scales_above_fullscreen",
          cap2x == (size_t)2560u * 1600u * 4u * 2u && cap2x <= SL_BACKDROP_CACHE_UPPER_CAP_BYTES);

    /* A full 2560x1600 glass window (~16.38 MB output + scratch) must fit in the 2x budget and hit cache. */
    const int W = 2560, H = 1600;
    size_t bytes = (size_t)W * (size_t)H * 4u;
    uint8_t *buf1 = (uint8_t *)calloc(1u, bytes);
    uint8_t *buf2 = (uint8_t *)calloc(1u, bytes);
    assert(buf1 != NULL && buf2 != NULL);
    sl_clip_rect_t tiny = {0, 0, 16, 16};
    sl_backdrop_apply_bgra(buf1, W, H, W * 4, tiny, 91, 0, 0, W, H,
                           SL_BACKDROP_MATERIAL_SIDEBAR, 0, 0.0f, 0.0f, -1.0f,
                           1.0f, 2.0f);
    sl_backdrop_apply_bgra(buf2, W, H, W * 4, tiny, 91, 0, 0, W, H,
                           SL_BACKDROP_MATERIAL_SIDEBAR, 0, 0.0f, 0.0f, -1.0f,
                           1.0f, 2.0f);
    check("blur_cache_2x_fullscreen_hits_and_fits",
          g_bd_out_hits == 1 && sl_backdrop_blur_buffer_bytes() > SL_BACKDROP_CACHE_MAX_BYTES &&
              sl_backdrop_blur_buffer_bytes() <= cap2x);

    /* Shrinking display back to 1x evicts down to <= 16 MB immediately. */
    sl_backdrop_set_display_size(1280u, 800u);
    check("blur_cache_shrink_evicts_to_1x_cap",
          sl_backdrop_cache_max_bytes() == SL_BACKDROP_CACHE_MAX_BYTES &&
              sl_backdrop_blur_buffer_bytes() <= SL_BACKDROP_CACHE_MAX_BYTES);

    sl_backdrop_set_blur_enabled(0);
    free(buf1);
    free(buf2);
}

static void test_fb_dirty_rect_present_scanline_order_and_write_only(void) {
    ca_dirty_rect_t rects[3] = {
        {20, 40, 50, 55},
        {0, 60, 64, 72},
        {4, 10, 24, 20},
    };
    ca_sort_dirty_rects_scanline(rects, 3);
    check("fb_dirty_rects_sorted_scanline",
          rects[0].y0 == 10 && rects[1].y0 == 40 && rects[2].y0 == 60);

    const uint32_t W = 64u, H = 80u, STRIDE = W * 4u;
    size_t bytes = (size_t)STRIDE * H;
    uint8_t *ram = (uint8_t *)malloc(bytes);
    uint8_t *fb = (uint8_t *)malloc(bytes);
    assert(ram != NULL && fb != NULL);
    memset(fb, 0xA5, bytes);
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            uint32_t px = 0xFF000000u | (y << 16) | (x << 8) | 0x3Cu;
            memcpy(ram + (size_t)y * STRIDE + (size_t)x * 4u, &px, 4u);
        }
    }

    uint64_t px_written =
        ca_fb_present_dirty_rects_bgra32(fb, STRIDE, W, H, ram, STRIDE, rects, 3);
    uint64_t want_px = (uint64_t)(24 - 4) * (20 - 10) + (uint64_t)(50 - 20) * (55 - 40) +
                       (uint64_t)64 * (72 - 60);
    check("fb_dirty_present_exact_pixel_count", px_written == want_px);

    int inside_ok = 1, outside_ok = 1;
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            int in_any = 0;
            for (int i = 0; i < 3; i++) {
                if ((int32_t)x >= rects[i].x0 && (int32_t)x < rects[i].x1 &&
                    (int32_t)y >= rects[i].y0 && (int32_t)y < rects[i].y1) {
                    in_any = 1;
                    break;
                }
            }
            const uint8_t *f = fb + (size_t)y * STRIDE + (size_t)x * 4u;
            const uint8_t *r = ram + (size_t)y * STRIDE + (size_t)x * 4u;
            if (in_any) {
                if (memcmp(f, r, 4u) != 0)
                    inside_ok = 0;
            } else {
                if (f[0] != 0xA5u || f[1] != 0xA5u || f[2] != 0xA5u || f[3] != 0xA5u)
                    outside_ok = 0;
            }
        }
    }
    check("fb_dirty_present_copies_dirty_only", inside_ok && outside_ok);
    free(ram);
    free(fb);
}

int main(void) {
    test_short_wide_shadow_uses_cache();
    test_large_resize_reuses_canonical_shadow();
    test_resize_blit_anchor_no_stretch();
    test_resize_blit_scope();
    test_dock_shell_shadow_cache();
    test_blur_apply_deterministic();
    test_blur_cache_reuses_unchanged_backdrop();
    test_blur_cache_partial_miss_clips();
    test_blur_partial_clip_middle_of_bar_matches_full();
    test_blur_cache_params_and_alpha();
    test_shadow_const_span_parity();
    test_blur_saturation_preserves_hue();
    test_symmetric_shadow_corner_parity();
    test_asymmetric_shadow_keeps_four_corners();
    test_occlusion_culls_outside_and_below_blur_area();
    test_blur_cache_scales_with_display_size();
    test_fb_dirty_rect_present_scanline_order_and_write_only();
    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
