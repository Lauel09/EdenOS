/* SPDX-License-Identifier: MPL-2.0 */
/*
 * titlebar_corners_test.c -- Host ASan/UBSan regression test for P2-LIVE-84
 * (solid black squares outside rounded top corners of titled AppKit windows,
 * and square-corner preservation for full-display windows and level >= 20 panels).
 *
 * Verifies the shared HarmonyMetrics.h predicate hm_window_should_round_corners()
 * and real CARenderServerCore rounded-corner resolution + compositing over a
 * non-black wallpaper:
 *   1. Shared predicate agrees on titled/non-borderless/normal vs. full-display,
 *      level >= 20 (including NSStatusWindowLevel=25), borderless, and untitled.
 *   2. Normal titled CSD windows (opaque=1, titled=0, backdrop_material=NONE)
 *      resolve the shared HarmonyMetrics.h corner radius (HM_CORNER_RADIUS_WINDOW_PT
 *      in Modern, 6.0pt in Classic) at both 1x and 2x scale.
 *   3. Explicit corner_override=0.0f (NSBorderlessWindowMask), full-display
 *      windows, menubar extras, and high-level overlays (level >= 20) stay square
 *      (0.0f) even when a positive corner_override is supplied.
 *   4. Outer corner pixels cleared to transparent 0x00000000 by NSThemeFrame
 *      preserve the underlying wallpaper (never turning into opaque black
 *      0xFF000000) and AA corner edge pixels blend cleanly without a dark halo.
 *   5. Full-display and level >= 20 windows composite square opaque titlebar
 *      corners (never black) through the plain-blit path.
 *   6. P1-LIVE-44 opaque occlusion inside the window body (alpha=0 OpenGL
 *      pixels) is fully preserved.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <eden/HarmonyMetrics.h>
#include "CARenderServerCore.h"
#include "SLBackdropBlur.h"

static int g_fails = 0;

static void check_eq_int(const char *label, int got, int want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%d want=%d\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (%d)\n", label, got);
    }
}

static void check_eq_u32(const char *label, uint32_t got, uint32_t want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=0x%08x want=0x%08x\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (0x%08x)\n", label, got);
    }
}

static void check_near_f32(const char *label, float got, float want, float tol) {
    if (fabsf(got - want) > tol) {
        fprintf(stderr, "FAIL %s: got=%.2f want=%.2f\n", label, (double)got, (double)want);
        g_fails++;
    } else {
        printf("PASS %s (%.2f)\n", label, (double)got);
    }
}

static void check_true(const char *label, int cond) {
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", label);
        g_fails++;
    } else {
        printf("PASS %s\n", label);
    }
}

static float resolve_window_cr(int32_t material, float corner_override, int titled, int opaque,
                               int menubar_extra, int32_t level, int32_t w, int32_t h,
                               uint32_t disp_w, uint32_t disp_h, uint32_t theme_family,
                               float scale) {
    /* Explicit overrides are already in backing pixels; when < 0 the resolver
     * inherits the theme's window_corner_radius_pt (10pt Modern, 6pt Classic). */
    float base_cr = (corner_override >= 0.0f) ? corner_override : 0.0f;
    float theme_pt =
        (theme_family == SL_HARMONY_THEME_CLASSIC) ? 6.0f : (float)HM_CORNER_RADIUS_WINDOW_PT;
    return ca_resolve_window_corner_radius_px(base_cr, corner_override, titled, opaque, material,
                                              menubar_extra, level, w, h, disp_w, disp_h, theme_pt,
                                              scale);
}

static void composite_window_over_wallpaper(uint32_t *fb, int32_t fb_w, int32_t fb_h, int32_t wx,
                                            int32_t wy, int32_t ww, int32_t wh, const uint32_t *src,
                                            float cr, int force_opaque) {
    int32_t x0 = wx < 0 ? 0 : wx;
    int32_t y0 = wy < 0 ? 0 : wy;
    int32_t x1 = (wx + ww) > fb_w ? fb_w : (wx + ww);
    int32_t y1 = (wy + wh) > fb_h ? fb_h : (wy + wh);
    if (cr > 0.5f && force_opaque) {
        ca_blit_rounded_opaque_bgra_buf((uint8_t *)fb, (uint32_t)fb_w * 4u, x0, y0, x1, y1, wx, wy,
                                        ww, wh, src, (uint32_t)ww, (uint32_t)wh, (uint32_t)ww * 4u,
                                        1.0f, cr, 1, 1, 0, 0);
        return;
    }
    for (int32_t y = y0; y < y1; y++) {
        const uint32_t *srow = src + (size_t)(y - wy) * (size_t)ww;
        uint32_t *drow = fb + (size_t)y * (size_t)fb_w;
        for (int32_t x = x0; x < x1; x++) {
            drow[x] = ca_composite_surface_pixel_bgra(drow[x], srow[x - wx], force_opaque,
                                                      ca_opacity_88(1.0f));
        }
    }
}

static void test_shared_predicate(void) {
    check_eq_int("pred_normal_titled",
                 hm_window_should_round_corners(1, 0, 0, 800.0, 600.0, 1280.0, 800.0), 1);
    check_eq_int("pred_level19_rounds",
                 hm_window_should_round_corners(1, 0, 19, 400.0, 200.0, 1280.0, 800.0), 1);
    check_eq_int("pred_level20_square",
                 hm_window_should_round_corners(1, 0, 20, 400.0, 200.0, 1280.0, 800.0), 0);
    check_eq_int("pred_status_level25_square",
                 hm_window_should_round_corners(1, 0, 25, 400.0, 200.0, 1280.0, 800.0), 0);
    check_eq_int("pred_full_display_exact_square",
                 hm_window_should_round_corners(1, 0, 0, 1280.0, 800.0, 1280.0, 800.0), 0);
    check_eq_int("pred_full_display_oversize_square",
                 hm_window_should_round_corners(1, 0, 0, 1400.0, 900.0, 1280.0, 800.0), 0);
    check_eq_int("pred_wide_not_tall_rounds",
                 hm_window_should_round_corners(1, 0, 0, 1280.0, 600.0, 1280.0, 800.0), 1);
    check_eq_int("pred_borderless_square",
                 hm_window_should_round_corners(1, 1, 0, 800.0, 600.0, 1280.0, 800.0), 0);
    check_eq_int("pred_untitled_square",
                 hm_window_should_round_corners(0, 0, 0, 800.0, 600.0, 1280.0, 800.0), 0);
}

static void test_corner_radius_resolution(void) {
    float r1x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 0, 800, 600, 1280u,
                                  800u, SL_HARMONY_THEME_MODERN, 1.0f);
    check_near_f32("csd_modern_1x_radius", r1x, (float)HM_CORNER_RADIUS_WINDOW_PT, 0.01f);

    float r2x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 0, 1600, 1200, 2560u,
                                  1600u, SL_HARMONY_THEME_MODERN, 2.0f);
    check_near_f32("csd_modern_2x_radius", r2x, (float)(HM_CORNER_RADIUS_WINDOW_PT * 2.0), 0.01f);

    float r_classic = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 0, 800, 600,
                                        1280u, 800u, SL_HARMONY_THEME_CLASSIC, 1.0f);
    check_near_f32("csd_classic_1x_radius", r_classic, 6.0f, 0.01f);

    float r_classic_2x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 0, 1600, 1200,
                                           2560u, 1600u, SL_HARMONY_THEME_CLASSIC, 2.0f);
    check_near_f32("csd_classic_2x_radius", r_classic_2x, 12.0f, 0.01f);

    float r_explicit =
        resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT, 0, 1, 0, 0,
                          800, 600, 1280u, 800u, SL_HARMONY_THEME_MODERN, 1.0f);
    check_near_f32("csd_explicit_radius", r_explicit, (float)HM_CORNER_RADIUS_WINDOW_PT, 0.01f);

    /* Borderless, full-display, menubar extra, and high-level overlay must stay square (0.0f). */
    check_near_f32("borderless_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 1, 0, 0, 800, 600, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
                   0.0f, 0.01f);
    check_near_f32("fullscreen_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT,
                                     1, 1, 0, 0, 1280, 800, 1280u, 800u, SL_HARMONY_THEME_MODERN,
                                     1.0f),
                   0.0f, 0.01f);
    check_near_f32("fullscreen_2x_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT,
                                     1, 1, 0, 0, 2560, 1600, 2560u, 1600u, SL_HARMONY_THEME_MODERN,
                                     2.0f),
                   0.0f, 0.01f);
    check_near_f32("menubar_extra_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 1, 0, 200, 120, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
                   0.0f, 0.01f);
    check_near_f32("overlay_level20_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT,
                                     1, 1, 0, 20, 400, 200, 1280u, 800u, SL_HARMONY_THEME_MODERN,
                                     1.0f),
                   0.0f, 0.01f);
    check_near_f32("overlay_level25_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT,
                                     1, 1, 0, 25, 400, 200, 1280u, 800u, SL_HARMONY_THEME_MODERN,
                                     1.0f),
                   0.0f, 0.01f);
}

static void test_shell_surface_corner_radius_resolution(void) {
    /* The level >= 20 square rule is for AppKit/ordinary windows drawn square.
     * Borderless non-opaque shell surfaces that publish a real backdrop
     * material and an explicit rounded-radii in backing pixels (Sound
     * popover, menu-bar dropdowns, Dock with blur) must keep that radius so
     * compositor tint, rim and shadow share the IOSurface's rounded shape. */
    const int32_t shell_mats[] = {SL_BACKDROP_MATERIAL_MENU, SL_BACKDROP_MATERIAL_POPOVER,
                                  SL_BACKDROP_MATERIAL_HUD_WINDOW, SL_BACKDROP_MATERIAL_DOCK};
    const int32_t shell_levels[] = {20, 25, 27, 101};
    for (size_t mi = 0; mi < sizeof(shell_mats) / sizeof(shell_mats[0]); mi++) {
        for (size_t li = 0; li < sizeof(shell_levels) / sizeof(shell_levels[0]); li++) {
            for (int theme = 0; theme < 2; theme++) {
                for (int scale = 1; scale <= 2; scale++) {
                    float radius_px = (float)(12.0 * scale);
                    float got = resolve_window_cr(
                        shell_mats[mi], radius_px, 0, 0, 0, shell_levels[li], 240 * scale,
                        180 * scale, 1280u * (uint32_t)scale, 800u * (uint32_t)scale,
                        theme ? SL_HARMONY_THEME_CLASSIC : SL_HARMONY_THEME_MODERN, (float)scale);
                    char label[96];
                    snprintf(label, sizeof(label), "shell_mat%d_level%d_theme%d_scale%d", (int)mi,
                             (int)shell_levels[li], theme, scale);
                    check_near_f32(label, got, radius_px, 0.01f);
                }
            }
        }
    }
    /* A shell surface without an explicit material (Dock blur-OFF chrome path)
     * keeps the alpha-shape path (cr=0), not a square rounded-rect rim. */
    check_near_f32("shell_dock_blur_off_no_radius",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 0, 0, 20, 240, 80, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 2.0f),
                   0.0f, 0.01f);
    /* Level >= 20 square fallback remains for opaque/titled windows. */
    check_near_f32("shell_like_but_opaque_level20_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_POPOVER, 24.0f, 0, 1, 0, 101, 240, 180,
                                     1280u, 800u, SL_HARMONY_THEME_MODERN, 2.0f),
                   0.0f, 0.01f);
    check_near_f32("shell_like_but_titled_level20_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_POPOVER, 24.0f, 1, 0, 0, 101, 240, 180,
                                     1280u, 800u, SL_HARMONY_THEME_MODERN, 2.0f),
                   0.0f, 0.01f);
}

static void test_csd_corner_compositing_over_wallpaper(void) {
    const int32_t fb_w = 240;
    const int32_t fb_h = 180;
    const int32_t wx = 20;
    const int32_t wy = 20;
    const int32_t ww = 200;
    const int32_t wh = 140;
    const uint32_t wallpaper = 0xff253751u; /* twilight sky rgb(37,55,81) */
    const uint32_t titlebar = 0xfff2efe9u;  /* Harmony Modern Light titlebar */
    const uint32_t gl_body_a0 = 0x00181a1fu;
    const uint32_t gl_body_opaque = 0xff181a1fu;

    uint32_t *fb = (uint32_t *)malloc((size_t)fb_w * (size_t)fb_h * sizeof(uint32_t));
    uint32_t *surf = (uint32_t *)malloc((size_t)ww * (size_t)wh * sizeof(uint32_t));
    if (fb == NULL || surf == NULL) {
        fprintf(stderr, "FAIL alloc\n");
        g_fails++;
        free(fb);
        free(surf);
        return;
    }

    for (int32_t i = 0; i < fb_w * fb_h; i++)
        fb[i] = wallpaper;

    /* Simulate NSThemeFrame output for a normal rounded window: outer rounded
     * corners cleared to 0x00000000, interior titlebar opaque, body alpha=0 GL. */
    float r = (float)HM_CORNER_RADIUS_WINDOW_PT;
    for (int32_t y = 0; y < wh; y++) {
        for (int32_t x = 0; x < ww; x++) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            int outside = 0;
            if (py < r && px < r) {
                float dx = px - r, dy = py - r;
                if (sqrtf(dx * dx + dy * dy) > r)
                    outside = 1;
            } else if (py < r && px > (float)ww - r) {
                float dx = px - ((float)ww - r), dy = py - r;
                if (sqrtf(dx * dx + dy * dy) > r)
                    outside = 1;
            } else if (py > (float)wh - r && px < r) {
                float dx = px - r, dy = py - ((float)wh - r);
                if (sqrtf(dx * dx + dy * dy) > r)
                    outside = 1;
            } else if (py > (float)wh - r && px > (float)ww - r) {
                float dx = px - ((float)ww - r), dy = py - ((float)wh - r);
                if (sqrtf(dx * dx + dy * dy) > r)
                    outside = 1;
            }
            if (outside)
                surf[y * ww + x] = 0x00000000u;
            else if (y < 32)
                surf[y * ww + x] = titlebar;
            else
                surf[y * ww + x] = gl_body_a0;
        }
    }

    float cr = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 0, ww, wh, 1280u, 800u,
                                 SL_HARMONY_THEME_MODERN, 1.0f);
    int force_opaque = ca_window_should_force_opaque(1, 0);
    composite_window_over_wallpaper(fb, fb_w, fb_h, wx, wy, ww, wh, surf, cr, force_opaque);

    /* All 4 outer corners MUST match wallpaper (zero opaque black 0xFF000000 triangles). */
    check_eq_u32("corner_tl_matches_wallpaper", fb[wy * fb_w + wx], wallpaper);
    check_eq_u32("corner_tr_matches_wallpaper", fb[wy * fb_w + (wx + ww - 1)], wallpaper);
    check_eq_u32("corner_bl_matches_wallpaper", fb[(wy + wh - 1) * fb_w + wx], wallpaper);
    check_eq_u32("corner_br_matches_wallpaper", fb[(wy + wh - 1) * fb_w + (wx + ww - 1)],
                 wallpaper);

    /* Zero pure-black pixels anywhere in the top-left 10x10 corner region. */
    int black_corner_px = 0;
    for (int32_t dy = 0; dy < 10; dy++) {
        for (int32_t dx = 0; dx < 10; dx++) {
            uint32_t p = fb[(wy + dy) * fb_w + (wx + dx)];
            uint32_t pr = (p >> 16) & 0xffu;
            uint32_t pg = (p >> 8) & 0xffu;
            uint32_t pb = p & 0xffu;
            if (pr < 30u && pg < 45u && pb < 70u)
                black_corner_px++;
        }
    }
    check_true("zero_dark_halo_in_tl_corner", black_corner_px == 0);

    /* Interior titlebar and P1-LIVE-44 alpha=0 GL body pixels remain opaque. */
    check_eq_u32("titlebar_center_opaque", fb[(wy + 16) * fb_w + (wx + ww / 2)], titlebar);
    check_eq_u32("p1_live44_gl_body_occludes", fb[(wy + 60) * fb_w + (wx + ww / 2)],
                 gl_body_opaque);

    /* Square titlebar surface (when shared predicate returns 0: status panel level=25
     * or full-display window) must composite opaque titlebar corners, never black. */
    for (int32_t i = 0; i < fb_w * fb_h; i++)
        fb[i] = wallpaper;
    for (int32_t y = 0; y < wh; y++) {
        for (int32_t x = 0; x < ww; x++) {
            surf[y * ww + x] = (y < 32) ? titlebar : gl_body_opaque;
        }
    }
    float cr_panel =
        resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT, 1, 1, 0, 25,
                          ww, wh, 1280u, 800u, SL_HARMONY_THEME_MODERN, 1.0f);
    check_near_f32("panel_level25_cr_zero", cr_panel, 0.0f, 0.01f);
    composite_window_over_wallpaper(fb, fb_w, fb_h, wx, wy, ww, wh, surf, cr_panel, force_opaque);
    check_eq_u32("panel_level25_tl_square_titlebar", fb[wy * fb_w + wx], titlebar);
    check_eq_u32("panel_level25_tr_square_titlebar", fb[wy * fb_w + (wx + ww - 1)], titlebar);

    /* Borderless window (corner_override = 0.0f) stays square. */
    for (int32_t i = 0; i < fb_w * fb_h; i++)
        fb[i] = wallpaper;
    surf[0] = 0xff224466u;
    float cr_bl = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 1, 0, 0, ww, wh, 1280u,
                                    800u, SL_HARMONY_THEME_MODERN, 1.0f);
    composite_window_over_wallpaper(fb, fb_w, fb_h, wx, wy, ww, wh, surf, cr_bl, force_opaque);
    check_eq_u32("borderless_tl_stays_square", fb[wy * fb_w + wx], 0xff224466u);

    /* 2x Retina opaque CSD window (cr = 20px, explicit backing-pixel override
     * as published by NSWindow._updateVisualEffectBackdrop) must preserve
     * wallpaper in all 4 outer corners with zero black triangular artifacts. */
    for (int32_t i = 0; i < fb_w * fb_h; i++)
        fb[i] = wallpaper;
    float r2x = (float)(HM_CORNER_RADIUS_WINDOW_PT * 2.0);
    for (int32_t y = 0; y < wh; y++) {
        for (int32_t x = 0; x < ww; x++) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            int outside = 0;
            if (py < r2x && px < r2x) {
                float dx = px - r2x, dy = py - r2x;
                if (sqrtf(dx * dx + dy * dy) > r2x)
                    outside = 1;
            } else if (py < r2x && px > (float)ww - r2x) {
                float dx = px - ((float)ww - r2x), dy = py - r2x;
                if (sqrtf(dx * dx + dy * dy) > r2x)
                    outside = 1;
            } else if (py > (float)wh - r2x && px < r2x) {
                float dx = px - r2x, dy = py - ((float)wh - r2x);
                if (sqrtf(dx * dx + dy * dy) > r2x)
                    outside = 1;
            } else if (py > (float)wh - r2x && px > (float)ww - r2x) {
                float dx = px - ((float)ww - r2x), dy = py - ((float)wh - r2x);
                if (sqrtf(dx * dx + dy * dy) > r2x)
                    outside = 1;
            }
            if (outside)
                surf[y * ww + x] = 0x00000000u;
            else if (y < 56)
                surf[y * ww + x] = titlebar;
            else
                surf[y * ww + x] = gl_body_a0;
        }
    }
    float cr2x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, r2x, 0, 1, 0, 0, ww, wh, 2560u, 1600u,
                                   SL_HARMONY_THEME_MODERN, 2.0f);
    check_near_f32("csd_2x_explicit_radius", cr2x, r2x, 0.01f);
    composite_window_over_wallpaper(fb, fb_w, fb_h, wx, wy, ww, wh, surf, cr2x, force_opaque);
    check_eq_u32("corner2x_tl_matches_wallpaper", fb[wy * fb_w + wx], wallpaper);
    check_eq_u32("corner2x_tr_matches_wallpaper", fb[wy * fb_w + (wx + ww - 1)], wallpaper);
    check_eq_u32("corner2x_bl_matches_wallpaper", fb[(wy + wh - 1) * fb_w + wx], wallpaper);
    check_eq_u32("corner2x_br_matches_wallpaper", fb[(wy + wh - 1) * fb_w + (wx + ww - 1)],
                 wallpaper);
    int black_2x_px = 0;
    for (int32_t dy = 0; dy < 20; dy++) {
        for (int32_t dx = 0; dx < 20; dx++) {
            uint32_t p_tl = fb[(wy + dy) * fb_w + (wx + dx)];
            uint32_t p_tr = fb[(wy + dy) * fb_w + (wx + ww - 1 - dx)];
            if ((((p_tl >> 16) & 0xffu) < 30u && ((p_tl >> 8) & 0xffu) < 45u &&
                 (p_tl & 0xffu) < 70u) ||
                (((p_tr >> 16) & 0xffu) < 30u && ((p_tr >> 8) & 0xffu) < 45u &&
                 (p_tr & 0xffu) < 70u))
                black_2x_px++;
        }
    }
    check_true("zero_dark_halo_in_2x_top_corners", black_2x_px == 0);

    free(fb);
    free(surf);
}

int main(void) {
    test_shared_predicate();
    test_corner_radius_resolution();
    test_shell_surface_corner_radius_resolution();
    test_csd_corner_compositing_over_wallpaper();
    if (g_fails != 0) {
        fprintf(stderr, "titlebar_corners_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("titlebar_corners_test: ALL PASS\n");
    return 0;
}
