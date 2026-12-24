/* SPDX-License-Identifier: MPL-2.0 */
/*
 * titlebar_corners_test.c -- Host ASan/UBSan regression test for
 * APP-SUBLIME-TEXT-12 (opaque black triangular corner artifacts outside the
 * rounded titlebar corners of titled CSD AppKit windows such as Sublime Text).
 *
 * Verifies real CARenderServerCore rounded-corner resolution and compositing
 * over a non-black wallpaper:
 *   1. Normal titled CSD windows (opaque=1, titled=0, backdrop_material=NONE)
 *      resolve the shared HarmonyMetrics.h corner radius (HM_CORNER_RADIUS_WINDOW_PT
 *      in Modern, 6.0pt in Classic) at both 1x and 2x scale.
 *   2. Explicit corner_override=0.0f (NSBorderlessWindowMask), fullscreen
 *      windows, menubar extras, and high-level overlays stay square (0.0f).
 *   3. Outer corner pixels cleared to transparent 0x00000000 by NSThemeFrame
 *      preserve the underlying wallpaper (never turning into opaque black
 *      0xFF000000) and AA corner edge pixels blend cleanly without a dark halo.
 *   4. P1-LIVE-44 opaque occlusion inside the window body (e.g. alpha=0 OpenGL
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

static float resolve_window_cr(int32_t material, float corner_override, int titled,
                               int menubar_extra, int32_t level, int32_t w, int32_t h,
                               uint32_t disp_w, uint32_t disp_h, uint32_t theme_family,
                               float scale) {
    float base_cr =
        (corner_override >= 0.0f) ? (corner_override * (scale < 1.0f ? 1.0f : scale)) : 0.0f;
    (void)material;
#ifdef CA_CSD_CORNER_COMPOSITING_V1
    return ca_resolve_window_corner_radius_px(base_cr, corner_override, titled, menubar_extra,
                                              level, w, h, disp_w, disp_h, theme_family, scale);
#else
    (void)menubar_extra;
    (void)level;
    (void)w;
    (void)h;
    (void)disp_w;
    (void)disp_h;
    (void)theme_family;
    if (titled) {
        float sc = (scale < 1.0f) ? 1.0f : scale;
        return (float)HM_CORNER_RADIUS_WINDOW_PT * sc;
    }
    return base_cr;
#endif
}

static void composite_window_over_wallpaper(uint32_t *fb, int32_t fb_w, int32_t fb_h, int32_t wx,
                                            int32_t wy, int32_t ww, int32_t wh, const uint32_t *src,
                                            float cr, int force_opaque) {
    int32_t x0 = wx < 0 ? 0 : wx;
    int32_t y0 = wy < 0 ? 0 : wy;
    int32_t x1 = (wx + ww) > fb_w ? fb_w : (wx + ww);
    int32_t y1 = (wy + wh) > fb_h ? fb_h : (wy + wh);
#ifdef CA_CSD_CORNER_COMPOSITING_V1
    if (cr > 0.5f && force_opaque) {
        ca_blit_rounded_opaque_bgra_buf((uint8_t *)fb, (uint32_t)fb_w * 4u, x0, y0, x1, y1, wx, wy,
                                        ww, wh, src, (uint32_t)ww, (uint32_t)wh, (uint32_t)ww * 4u,
                                        1.0f, cr, 1, 1, 0, 0);
        return;
    }
#endif
    for (int32_t y = y0; y < y1; y++) {
        const uint32_t *srow = src + (size_t)(y - wy) * (size_t)ww;
        uint32_t *drow = fb + (size_t)y * (size_t)fb_w;
        for (int32_t x = x0; x < x1; x++) {
            drow[x] = ca_composite_surface_pixel_bgra(drow[x], srow[x - wx], force_opaque, 255u);
        }
    }
}

static void test_corner_radius_resolution(void) {
    float r1x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 0, 800, 600, 1280u, 800u,
                                  SL_HARMONY_THEME_MODERN, 1.0f);
    check_near_f32("csd_modern_1x_radius", r1x, (float)HM_CORNER_RADIUS_WINDOW_PT, 0.01f);

    float r2x = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 0, 1600, 1200, 2560u,
                                  1600u, SL_HARMONY_THEME_MODERN, 2.0f);
    check_near_f32("csd_modern_2x_radius", r2x, (float)(HM_CORNER_RADIUS_WINDOW_PT * 2.0), 0.01f);

    float r_classic = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 0, 800, 600, 1280u,
                                        800u, SL_HARMONY_THEME_CLASSIC, 1.0f);
    check_near_f32("csd_classic_1x_radius", r_classic, 6.0f, 0.01f);

    float r_explicit =
        resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, (float)HM_CORNER_RADIUS_WINDOW_PT, 0, 0, 0,
                          800, 600, 1280u, 800u, SL_HARMONY_THEME_MODERN, 1.0f);
    check_near_f32("csd_explicit_radius", r_explicit, (float)HM_CORNER_RADIUS_WINDOW_PT, 0.01f);

    /* Borderless, fullscreen, menubar extra, and high-level overlay must stay square (0.0f). */
    check_near_f32("borderless_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 0, 0, 800, 600, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
                   0.0f, 0.01f);
    check_near_f32("fullscreen_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 0, 1280, 800, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
                   0.0f, 0.01f);
    check_near_f32("menubar_extra_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 1, 0, 200, 120, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
                   0.0f, 0.01f);
    check_near_f32("overlay_level25_stays_square",
                   resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 25, 400, 200, 1280u,
                                     800u, SL_HARMONY_THEME_MODERN, 1.0f),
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

    /* Simulate NSThemeFrame output: outer rounded corners cleared to 0x00000000,
     * interior titlebar opaque, and body containing an alpha=0 OpenGL pixel. */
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

    float cr = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, -1.0f, 0, 0, 0, ww, wh, 1280u, 800u,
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

    /* Borderless window (corner_override = 0.0f) stays square. */
    for (int32_t i = 0; i < fb_w * fb_h; i++)
        fb[i] = wallpaper;
    surf[0] = 0xff224466u;
    float cr_bl = resolve_window_cr(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 0, 0, ww, wh, 1280u, 800u,
                                    SL_HARMONY_THEME_MODERN, 1.0f);
    composite_window_over_wallpaper(fb, fb_w, fb_h, wx, wy, ww, wh, surf, cr_bl, force_opaque);
    check_eq_u32("borderless_tl_stays_square", fb[wy * fb_w + wx], 0xff224466u);

    free(fb);
    free(surf);
}

int main(void) {
    test_corner_radius_resolution();
    test_csd_corner_compositing_over_wallpaper();
    if (g_fails != 0) {
        fprintf(stderr, "titlebar_corners_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("titlebar_corners_test: ALL PASS\n");
    return 0;
}
