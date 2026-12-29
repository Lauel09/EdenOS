/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Shadow parity tests from Docs/specs/windowserver-compositing.md §2.
 * All pixel checks use the spec's sent display-space values, never the
 * conversion-distorted captured sRGB values. */
#include <assert.h>
#include <stdbool.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLBackdropBlur.c"
#include <eden/WindowShadowPolicy.h>

static void fill_bg(uint32_t *fb, int w, int h);
static int byte_of(uint32_t px);
static float alpha_from_grey(uint32_t px);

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

static void test_transparent_borderless_shape_shadow(void) {
    sl_shadow_params_t p;
    /* Non-opaque borderless popovers/menus resolve the borderless shadow and
     * draw it from their published corner radius or content alpha shape. */
    assert(sl_shadow_resolve_window(1, 0, 0, 1, 1, 8.0f, 0.30f, 0, 4, 0, &p) == 1);
    assert(p.style == SL_SHADOW_STYLE_BORDERLESS_PANEL);
    assert(sl_shadow_resolve_window(0, 0, 0, 1, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(p.style == SL_SHADOW_STYLE_BORDERLESS_PANEL);
    assert(sl_shadow_resolve_window(1, 0, 0, 0, 1, 8.0f, 0.30f, 0, 4, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);
    /* hasShadow=NO still means none, including transparent borderless. */
    assert(sl_shadow_resolve_window(1, 0, 0, 1, 1, 0.0f, 0.0f, 0, 0, 0, &p) == 0);
    assert(p.style == SL_SHADOW_STYLE_NONE);
    /* Opaque borderless panel still resolves the borderless/panel style. */
    assert(sl_shadow_resolve_window(1, 0, 1, 1, 0, 0, 0, 0, 0, 0, &p) == 1);
    assert(fabsf(p.std_dev - 8.0f) < 1e-6f && fabsf(p.density - 0.30f) < 1e-6f);
}

static void test_corner_radius_pixel_override_units(void) {
    /* Shell surfaces (HSUISurfaceWindow / SystemUIServer) and AppKit publish
     * corner overrides already multiplied by backingScale. The resolver must
     * return them verbatim in pixels; only material/default points scale. */
    sl_backdrop_set_harmony_style(SL_HARMONY_THEME_MODERN, 0);
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_MENU, 24.0f, 0, 2.0f) -
                 24.0f) < 1e-4f);
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_POPOVER, 18.0f, 0, 2.0f) -
                 18.0f) < 1e-4f);
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_MENU, -1.0f, 0, 2.0f) -
                 18.0f) < 1e-4f); /* HarmonyMetrics menu 9pt * 2 */
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_DOCK, -1.0f, 0, 1.0f) -
                 21.0f) < 1e-4f); /* HarmonyMetrics Dock radius 21pt */
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_NONE, -1.0f, 1, 2.0f) -
                 20.0f) < 1e-4f); /* titled default 10pt * 2 */
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_NONE, 0.0f, 0, 2.0f)) <
           1e-4f);

    sl_backdrop_set_harmony_style(SL_HARMONY_THEME_CLASSIC, 0);
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_MENU, -1.0f, 0, 2.0f) -
                 10.0f) < 1e-4f); /* Classic 5pt * 2 */
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_POPOVER, -1.0f, 0, 2.0f) -
                 12.0f) < 1e-4f); /* Classic 6pt * 2 */
    assert(fabsf(sl_backdrop_resolve_corner_radius(SL_BACKDROP_MATERIAL_NONE, -1.0f, 1, 1.0f) -
                 6.0f) < 1e-4f); /* Classic titled default 6pt */
    sl_backdrop_set_harmony_style(SL_HARMONY_THEME_MODERN, 0);
}

static void test_shell_radius_presets_match_harmony_metrics(void) {
    /* HarmonyMetrics.h is the single owner of shell/material radii. */
    static const int32_t mats[3] = {SL_BACKDROP_MATERIAL_MENU, SL_BACKDROP_MATERIAL_POPOVER,
                                    SL_BACKDROP_MATERIAL_DOCK};
    for (int theme = 0; theme < 2; theme++) {
        uint32_t family = theme == 0 ? HM_THEME_FAMILY_MODERN : HM_THEME_FAMILY_CLASSIC;
        double expected[3] = {hm_menu_corner_radius_pt(family), hm_popover_corner_radius_pt(family),
                              hm_dock_corner_radius_pt(family)};
        sl_backdrop_set_harmony_style(
            theme == 0 ? SL_HARMONY_THEME_MODERN : SL_HARMONY_THEME_CLASSIC, 0);
        for (int i = 0; i < 3; i++) {
            sl_backdrop_preset_t p;
            sl_backdrop_get_preset(mats[i], &p);
            if (fabsf(p.corner_radius - (float)expected[i]) >= 1e-4f) {
                printf("radius mismatch mat=%d theme=%d preset=%.1f metrics=%.1f\n", mats[i], theme,
                       p.corner_radius, expected[i]);
            }
            assert(fabsf(p.corner_radius - (float)expected[i]) < 1e-4f);
        }
    }
    sl_backdrop_set_harmony_style(SL_HARMONY_THEME_MODERN, 0);

    /* A Dock shorter than twice its 21pt radius clamps the corner to half
     * its height: corners stay clear while the middle of the edge is filled. */
    const int W = 96, H = 18;
    uint8_t *fb = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    assert(fb != NULL);
    int prev_blur = sl_backdrop_blur_is_enabled();
    sl_backdrop_set_blur_enabled(1);
    sl_backdrop_preset_t dock;
    sl_backdrop_get_preset(SL_BACKDROP_MATERIAL_DOCK, &dock);
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_backdrop_apply_bgra(fb, W, H, W * 4u, dirty, 91, 0, 0, W, H, SL_BACKDROP_MATERIAL_DOCK, 0,
                           dock.blur_radius, dock.corner_radius, -1.0f, 1.0f, 1.0f);
    assert(fb[0 * 4u + 3u] == 0);
    assert(fb[((size_t)(W - 1) * 4u) + 3u] == 0);
    assert(fb[((size_t)((H / 2) * W)) * 4u + 3u] >= 200);
    assert(fb[((size_t)((H / 2) * W) + (W - 1)) * 4u + 3u] >= 200);
    sl_backdrop_set_blur_enabled(prev_blur);
    free(fb);
}

static void test_alpha_shape_policy(void) {
    /* Shell popovers / Dock menus publish a corner radius: rounded rect path. */
    assert(sl_shadow_uses_alpha_shape(0, 0, 1, 9.0f, 9.0f) == 0);
    assert(sl_shadow_uses_alpha_shape(0, 0, 0, 10.0f, 10.0f) == 0);
    assert(sl_shadow_uses_alpha_shape(0, 0, 1, -1.0f, 10.0f) == 0);
    /* NSPopover with an arrow and other transparent borderless windows have
     * no known corner radius: use content alpha. */
    assert(sl_shadow_uses_alpha_shape(0, 0, 0, 0.0f, 0.0f) == 1);
    assert(sl_shadow_uses_alpha_shape(0, 0, 0, -1.0f, 0.0f) == 1);
    /* Titled/opaque windows keep the rounded-rectangle path. */
    assert(sl_shadow_uses_alpha_shape(1, 0, 0, 0.0f, 0.0f) == 0);
    assert(sl_shadow_uses_alpha_shape(0, 1, 0, 0.0f, 0.0f) == 0);
}

/* Reference Gaussian blur of a rounded rectangle using 64-point quadrature
 * over the corner bands; independent of the production 12-point quadrature. */
static double ref_cdf(double z) {
    return 0.5 * erfc(-z / sqrt(2.0));
}
static double ref_interval(double x, double l, double r, double s) {
    return ref_cdf((x - l) / s) - ref_cdf((x - r) / s);
}
static double ref_gaussian_rrect(double x, double y, double cx, double cy, double hw, double hh,
                                 double r, double s) {
    if (r > hw)
        r = hw;
    if (r > hh)
        r = hh;
    if (r < 0)
        r = 0;
    if (s <= 1e-6) {
        double qx = fabs(x - cx) - (hw - r);
        double qy = fabs(y - cy) - (hh - r);
        double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
        double d = sqrt(ox * ox + oy * oy) + fmin(fmax(qx, qy), 0.0) - r;
        double cov = 0.5 - d;
        return cov < 0 ? 0 : (cov > 1 ? 1 : cov);
    }
    double y0 = cy - hh, y1 = cy + hh;
    double y0c = y0 + r, y1c = y1 - r;
    double val = 0.0;
    if (y1c > y0c)
        val += ref_interval(x, cx - hw, cx + hw, s) *
               (ref_cdf((y - y0c) / s) - ref_cdf((y - y1c) / s));
    if (r > 0) {
        /* 64-point composite midpoint quadrature over each corner band. */
        const int N = 2048;
        for (int band = 0; band < 2; band++) {
            double t0 = band == 0 ? y0 : y1c;
            double t1 = band == 0 ? y0c : y1;
            double dt = (t1 - t0) / (double)N;
            for (int i = 0; i < N; i++) {
                double t = t0 + ((double)i + 0.5) * dt;
                double g = exp(-0.5 * (y - t) * (y - t) / (s * s)) / (s * sqrt(2.0 * M_PI));
                double dy = band == 0 ? (y0c - t) : (t - y1c);
                double q = r * r - dy * dy;
                if (q < 0)
                    q = 0;
                double inset = r - sqrt(q);
                val += dt * g * ref_interval(x, cx - hw + inset, cx + hw - inset, s);
            }
        }
    }
    if (val < 0)
        val = 0;
    if (val > 1)
        val = 1;
    return val;
}

static void test_gaussian_rounded_rect_corners(void) {
    /* Real Gaussian blur of the rounded rectangle, checked at both bottom
     * corners where erfc(distance to edge) leaves a diagonal crease. */
    enum { W = 1100, H = 820 };
    uint32_t *fb = (uint32_t *)malloc((size_t)W * (size_t)H * 4u);
    assert(fb != NULL);
    fill_bg(fb, W, H);
    int wx = 180, wy = 120, ww = 640, wh = 440; /* 320x220 pt at 2x */
    float cr = 20.0f, scale = 2.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    p.flags = SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM;
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, wx, wy, ww, wh, cr, &p, 1.0f,
                               scale);
    double sigma = 40.0, off = 36.0;
    double cx = (double)ww * 0.5, cy = (double)wh * 0.5, hw = (double)ww * 0.5,
           hh = (double)wh * 0.5;
    for (int side = 0; side < 2; side++) {
        double ccx = side == 0 ? (double)cr : (double)ww - (double)cr;
        double ccy = (double)wh - (double)cr;
        const double dists[] = {12.0, 16.0, 24.0};
        for (size_t k = 0; k < sizeof(dists) / sizeof(dists[0]); k++) {
            double d = dists[k];
            double dirx = side == 0 ? -1.0 : 1.0;
            double lx = ccx + dirx * (cr + d) / sqrt(2.0);
            double ly = ccy + (cr + d) / sqrt(2.0);
            int px = wx + (int)floor(lx);
            int py = wy + (int)floor(ly);
            double ref =
                ref_gaussian_rrect((double)(px - wx) + 0.5 - 0.0, (double)(py - wy) + 0.5 - off, cx,
                                   cy, hw, hh, cr, sigma);
            float expected = (float)(0.70 * ref);
            float got = alpha_from_grey(fb[py * W + px]);
            assert(fabsf(got - expected) < 0.02f);
        }
    }
    free(fb);
}

static void test_alpha_shape_shadow_and_cache(void) {
    enum { MW = 80, MH = 80, FW = 220, FH = 220 };
    uint8_t bgra[MW * MH * 4];
    memset(bgra, 0, sizeof(bgra));
    /* Card 20..60 plus a downward arrow to y=70. */
    for (int y = 20; y < 60; y++)
        for (int x = 20; x < 60; x++)
            bgra[(y * MW + x) * 4 + 3] = 255;
    for (int k = 0; k < 10; k++) {
        int half = 10 - k;
        for (int x = 40 - half; x <= 40 + half; x++) {
            if (x >= 0 && x < MW && 60 + k < MH)
                bgra[((60 + k) * MW + x) * 4 + 3] = 255;
        }
    }
    uint32_t fb[FW * FH];
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    p.flags = SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM;
    int wx = 60, wy = 60;
    sl_clip_rect_t dirty = {0, 0, FW, FH};
    fill_bg(fb, FW, FH);
    uint64_t misses_before = g_alpha_shadow_misses;
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, wx, wy, MW, MH, &p,
                                     1.0f, 1.0f, bgra, MW * 4u, MW, MH, 1u);
    assert(g_alpha_shadow_misses == misses_before + 1u);
    /* Below the arrow tip shadow is present; beside the card at the same row
     * there is only the faint side tail, so the arrow shapes the shadow. */
    float under_arrow = alpha_from_grey(fb[(wy + 72) * FW + (wx + 40)]);
    float beside_card = alpha_from_grey(fb[(wy + 72) * FW + (wx + 10)]);
    assert(under_arrow > beside_card + 0.05f);

    /* RGB-only change (typing/caret colours) keeps the same alpha shape and
     * reuses the cached mask: no rebuild and bit-identical shadow output. */
    uint8_t recolored[MW * MH * 4];
    memcpy(recolored, bgra, sizeof(recolored));
    for (size_t i = 0; i < sizeof(recolored); i += 4) {
        recolored[i] = (uint8_t)(recolored[i] ^ 0xA5u);
        recolored[i + 1] = (uint8_t)(recolored[i + 1] ^ 0x5Au);
        recolored[i + 2] = (uint8_t)(recolored[i + 2] ^ 0x3Cu);
    }
    uint32_t fb2[FW * FH];
    fill_bg(fb2, FW, FH);
    uint64_t misses_after_recolor = g_alpha_shadow_misses;
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb2, FW, FH, FW * 4u, dirty, wx, wy, MW, MH, &p,
                                     1.0f, 1.0f, recolored, MW * 4u, MW, MH, 1u);
    assert(g_alpha_shadow_misses == misses_after_recolor);
    assert(memcmp(fb, fb2, sizeof(fb)) == 0);

    /* Changing the alpha shape invalidates the cache and an empty shape casts none. */
    uint8_t cleared[MW * MH * 4];
    memset(cleared, 0, sizeof(cleared));
    uint32_t fb3[FW * FH];
    fill_bg(fb3, FW, FH);
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb3, FW, FH, FW * 4u, dirty, wx, wy, MW, MH, &p,
                                     1.0f, 1.0f, cleared, MW * 4u, MW, MH, 1u);
    assert(g_alpha_shadow_misses == misses_after_recolor + 1u);
    assert(memcmp(fb3, fb2, sizeof(fb2)) != 0);
    assert(fb3[(wy + 72) * FW + (wx + 40)] == 0xff808080u);
}

static void test_alpha_shape_hash_ignores_colors(void) {
    enum { W = 64, H = 48 };
    uint8_t bgra[W * H * 4];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t *p = &bgra[(y * W + x) * 4];
            p[0] = (uint8_t)(x * 3);
            p[1] = (uint8_t)(y * 5);
            p[2] = 128;
            p[3] = (x > 8 && x < 56 && y > 6 && y < 42) ? 255 : 0;
        }
    }
    uint64_t h1 = sl_alpha_shape_hash(bgra, W * 4u, W, H);
    assert(h1 != 0);
    for (size_t i = 0; i < sizeof(bgra); i += 4) {
        bgra[i] ^= 0x7Eu;
        bgra[i + 1] ^= 0x2Du;
        bgra[i + 2] ^= 0xC1u;
    }
    assert(sl_alpha_shape_hash(bgra, W * 4u, W, H) == h1);
    bgra[(20 * W + 20) * 4 + 3] ^= 1u;
    assert(sl_alpha_shape_hash(bgra, W * 4u, W, H) != h1);
    assert(sl_alpha_shape_hash(NULL, W * 4u, W, H) == 0);
    assert(sl_alpha_shape_hash(bgra, W * 4u, 0, H) == 0);
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va > vb) - (va < vb);
}

static uint64_t hash_rect_surface(int w, int h, int x0, int y0, int x1, int y1) {
    uint8_t *surf = (uint8_t *)calloc((size_t)w * (size_t)h, 4u);
    assert(surf != NULL);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            surf[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] = 255u;
    uint64_t hsh = sl_alpha_shape_hash(surf, (uint32_t)w * 4u, w, h);
    free(surf);
    return hsh;
}

static void test_alpha_shape_hash_edge_and_pixel_changes(void) {
    /* Three reported collisions on 2a4925800. */
    assert(hash_rect_surface(480, 220, 20, 20, 247, 200) !=
           hash_rect_surface(480, 220, 20, 20, 248, 200));
    assert(hash_rect_surface(480, 236, 20, 20, 223, 216) !=
           hash_rect_surface(480, 236, 20, 20, 224, 216));
    assert(hash_rect_surface(480, 256, 20, 20, 327, 236) !=
           hash_rect_surface(480, 256, 20, 20, 328, 236));

    /* Sweep of right edges 200..439 for heights 200..420 step 4, width 480:
     * every hash in each sweep must be unique (zero equal hashes). */
    enum { SWEEP_N = 240 };
    uint64_t vals[SWEEP_N];
    for (int h = 200; h <= 420; h += 4) {
        uint8_t *surf = (uint8_t *)calloc((size_t)480 * (size_t)h, 4u);
        assert(surf != NULL);
        for (int y = 20; y < h - 20; y++)
            for (int x = 20; x < 200; x++)
                surf[((size_t)y * 480u + (size_t)x) * 4u + 3u] = 255u;
        vals[0] = sl_alpha_shape_hash(surf, 480u * 4u, 480, h);
        int idx = 1;
        for (int right = 201; right <= 439; right++) {
            int x = right - 1;
            for (int y = 20; y < h - 20; y++)
                surf[((size_t)y * 480u + (size_t)x) * 4u + 3u] = 255u;
            vals[idx++] = sl_alpha_shape_hash(surf, 480u * 4u, 480, h);
        }
        assert(idx == SWEEP_N);
        for (int i = 1; i < SWEEP_N; i++)
            assert(vals[i] != vals[i - 1]);
        qsort(vals, SWEEP_N, sizeof(vals[0]), cmp_u64);
        for (int i = 1; i < SWEEP_N; i++)
            assert(vals[i] != vals[i - 1]);
        free(surf);
    }

    /* Same sweep for a moved bottom edge: widths 200..420 step 4, surface
     * height 480, bottom edge 200..439. */
    for (int w = 200; w <= 420; w += 4) {
        uint8_t *surf = (uint8_t *)calloc((size_t)w * 480u, 4u);
        assert(surf != NULL);
        for (int y = 20; y < 200; y++)
            for (int x = 20; x < w - 20; x++)
                surf[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] = 255u;
        vals[0] = sl_alpha_shape_hash(surf, (uint32_t)w * 4u, w, 480);
        int idx = 1;
        for (int bottom = 201; bottom <= 439; bottom++) {
            int y = bottom - 1;
            for (int x = 20; x < w - 20; x++)
                surf[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] = 255u;
            vals[idx++] = sl_alpha_shape_hash(surf, (uint32_t)w * 4u, w, 480);
        }
        assert(idx == SWEEP_N);
        for (int i = 1; i < SWEEP_N; i++)
            assert(vals[i] != vals[i - 1]);
        qsort(vals, SWEEP_N, sizeof(vals[0]), cmp_u64);
        for (int i = 1; i < SWEEP_N; i++)
            assert(vals[i] != vals[i - 1]);
        free(surf);
    }

    /* Single-pixel alpha changes at every x%16 residue, both adding and
     * removing an opaque pixel. */
    uint8_t *surf = (uint8_t *)calloc((size_t)480 * 220u, 4u);
    assert(surf != NULL);
    uint64_t empty_hash = sl_alpha_shape_hash(surf, 480u * 4u, 480, 220);
    for (int r = 0; r < 16; r++) {
        int x = 64 + r;
        surf[((size_t)50 * 480u + (size_t)x) * 4u + 3u] = 255u;
        assert(sl_alpha_shape_hash(surf, 480u * 4u, 480, 220) != empty_hash);
        surf[((size_t)50 * 480u + (size_t)x) * 4u + 3u] = 0u;
    }
    for (int y = 20; y < 200; y++)
        for (int x = 20; x < 460; x++)
            surf[((size_t)y * 480u + (size_t)x) * 4u + 3u] = 255u;
    uint64_t full_hash = sl_alpha_shape_hash(surf, 480u * 4u, 480, 220);
    for (int r = 0; r < 16; r++) {
        int x = 80 + r;
        surf[((size_t)50 * 480u + (size_t)x) * 4u + 3u] = 0u;
        assert(sl_alpha_shape_hash(surf, 480u * 4u, 480, 220) != full_hash);
        surf[((size_t)50 * 480u + (size_t)x) * 4u + 3u] = 255u;
    }
    free(surf);
}

/* Regression for ASan heap-buffer-overflow on 25cbede68: a 300x200 window with
 * a 200x100 IOSurface was read with the window dimensions.  The surface alpha
 * must be bounded by its own size and mapped like the content blit. */
static void test_alpha_shape_surface_size_and_bounds(void) {
    enum { SW = 200, SH = 100, WW = 300, WH = 200, FW = 560, FH = 460 };
    uint8_t *small = (uint8_t *)calloc((size_t)SW * SH, 4u);
    assert(small != NULL);
    for (int y = 20; y < 80; y++) {
        for (int x = 40; x < 160; x++) {
            uint8_t *p = &small[((size_t)y * SW + x) * 4];
            p[0] = 80;
            p[1] = 160;
            p[2] = 240;
            p[3] = 255;
        }
    }
    uint32_t *fb = (uint32_t *)malloc((size_t)FW * FH * 4u);
    assert(fb != NULL);
    fill_bg(fb, FW, FH);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    int wx = 80, wy = 70;
    sl_clip_rect_t dirty = {0, 0, FW, FH};
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, wx, wy, WW, WH, &p,
                                     1.0f, 2.0f, small, SW * 4u, SW, SH, 7u);
    /* Source block 40..160 x 20..80 stretches to window 60..240 x 40..160.
     * Interior remains untouched on opaque white; just outside the stretched
     * edge carries rim/shadow from the alpha silhouette. */
    assert(fb[(wy + 100) * FW + (wx + 150)] == 0xff808080u);
    assert(fb[(wy + 100) * FW + (wx + 59)] != 0xff808080u);

    uint32_t *layer = NULL;
    int32_t ew = 0, eh = 0, ml = 0, mt = 0;
    uint64_t h = sl_alpha_shape_hash(small, SW * 4u, SW, SH);
    assert(sl_render_window_shadow_alpha_layer(WW, WH, &p, 1.0f, 2.0f, small, SW * 4u, SW, SH, h,
                                               7u, &layer, &ew, &eh, &ml, &mt));
    assert(layer != NULL && ew > WW && eh > WH);
    bool any_alpha = false;
    for (size_t i = 0; i < (size_t)ew * (size_t)eh; i++) {
        if (layer[i] != 0u) {
            any_alpha = true;
            break;
        }
    }
    assert(any_alpha);
    /* Surface dimensions are part of the cache key even when the caller
     * supplies the same shape hash. */
    uint64_t misses_before = g_alpha_shadow_misses;
    uint32_t *layer2 = NULL;
    int32_t ew2 = 0, eh2 = 0, ml2 = 0, mt2 = 0;
    assert(sl_render_window_shadow_alpha_layer(WW, WH, &p, 1.0f, 2.0f, small, SW * 4u, SW, SH, h,
                                               7u, &layer2, &ew2, &eh2, &ml2, &mt2));
    assert(g_alpha_shadow_misses == misses_before);
    free(layer2);
    uint8_t *big = (uint8_t *)calloc((size_t)WW * WH, 4u);
    assert(big != NULL);
    for (int y = 60; y < 120; y++)
        for (int x = 60; x < 240; x++)
            big[((size_t)y * WW + x) * 4 + 3] = 255;
    uint32_t *layer3 = NULL;
    assert(sl_render_window_shadow_alpha_layer(WW, WH, &p, 1.0f, 2.0f, big, WW * 4u, WW, WH, h, 7u,
                                               &layer3, &ew2, &eh2, &ml2, &mt2));
    assert(g_alpha_shadow_misses == misses_before + 1u);
    free(layer);
    free(layer3);
    free(big);
    free(fb);
    free(small);
}

static void test_alpha_shape_visibility_and_large_cache(void) {
    enum { MW = 96, MH = 64, FW = 360, FH = 300 };
    uint8_t *bgra = (uint8_t *)calloc((size_t)MW * MH, 4u);
    assert(bgra != NULL);
    for (int y = 12; y < 52; y++)
        for (int x = 14; x < 82; x++)
            bgra[((size_t)y * MW + x) * 4 + 3] = 255;
    uint32_t *fb = (uint32_t *)malloc((size_t)FW * FH * 4u);
    assert(fb != NULL);
    fill_bg(fb, FW, FH);
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    int wx = 130, wy = 110;
    uint64_t misses = g_alpha_shadow_misses;
    /* Dirty rect far from the shadow support: skip hash and build. */
    sl_clip_rect_t far_dirty = {0, 0, 8, 8};
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, far_dirty, wx, wy, MW, MH, &p,
                                     1.0f, 2.0f, bgra, MW * 4u, MW, MH, 3u);
    assert(g_alpha_shadow_misses == misses);
    sl_clip_rect_t dirty = {0, 0, FW, FH};
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, wx, wy, MW, MH, &p,
                                     1.0f, 2.0f, bgra, MW * 4u, MW, MH, 3u);
    assert(g_alpha_shadow_misses == misses + 1u);
    free(fb);
    free(bgra);

    /* Expanded shadow support > 4M pixels must still be cached: the second
     * unchanged shape is a cache hit, not a per-frame rebuild. */
    int32_t BW = 2560, BH = 1600;
    uint8_t *big = (uint8_t *)calloc((size_t)BW * (size_t)BH, 4u);
    assert(big != NULL);
    for (int y = 100; y < BH - 100; y++)
        for (int x = 150; x < BW - 150; x++)
            big[((size_t)y * BW + x) * 4 + 3] = 255;
    uint64_t big_hash = sl_alpha_shape_hash(big, (uint32_t)BW * 4u, BW, BH);
    sl_shadow_params_t bp;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &bp);
    uint32_t *layer = NULL;
    int32_t ew = 0, eh = 0, ml = 0, mt = 0;
    uint64_t big_misses = g_alpha_shadow_misses, big_hits = g_alpha_shadow_hits;
    assert(sl_render_window_shadow_alpha_layer(BW, BH, &bp, 1.0f, 2.0f, big, (uint32_t)BW * 4u, BW,
                                               BH, big_hash, 9u, &layer, &ew, &eh, &ml, &mt));
    assert((size_t)ew * (size_t)eh > 4000000u);
    assert(g_alpha_shadow_misses == big_misses + 1u);
    free(layer);
    for (size_t i = 0; i < (size_t)BW * (size_t)BH * 4u; i += 4)
        big[i] ^= 0xFFu; /* RGB-only change; alpha shape unchanged */
    uint32_t *layer2 = NULL;
    assert(sl_render_window_shadow_alpha_layer(BW, BH, &bp, 1.0f, 2.0f, big, (uint32_t)BW * 4u, BW,
                                               BH, big_hash, 9u, &layer2, &ew, &eh, &ml, &mt));
    assert(g_alpha_shadow_misses == big_misses + 1u);
    assert(g_alpha_shadow_hits == big_hits + 1u);
    free(layer2);
    free(big);
}

static void reset_alpha_shadow_cache(void) {
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++)
        sl_alpha_shadow_entry_clear(&g_alpha_shadow[i]);
}

static int alpha_cache_has_wid(uint32_t wid) {
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        if (g_alpha_shadow[i].used && g_alpha_shadow[i].key.shape_id == wid)
            return 1;
    }
    return 0;
}

static void test_alpha_shape_cache_lifecycle_and_limit(void) {
    enum { MW = 120, MH = 80, FW = 360, FH = 320 };
    uint8_t *surf = (uint8_t *)calloc((size_t)MW * MH, 4u);
    uint32_t *fb = (uint32_t *)malloc((size_t)FW * FH * 4u);
    assert(surf != NULL && fb != NULL);
    for (int y = 20; y < 60; y++)
        for (int x = 20; x < 100; x++)
            surf[((size_t)y * MW + x) * 4u + 3u] = 255u;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    sl_clip_rect_t dirty = {0, 0, FW, FH};
    fill_bg(fb, FW, FH);

    /* Closing/unshowing windows releases entries and returns bytes to zero. */
    reset_alpha_shadow_cache();
    assert(sl_alpha_shadow_cache_entry_count() == 0);
    assert(sl_alpha_shadow_cache_bytes() == 0);
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, 80, 80, MW, MH, &p,
                                     1.0f, 2.0f, surf, MW * 4u, MW, MH, 21u);
    assert(sl_alpha_shadow_cache_entry_count() == 1);
    assert(sl_alpha_shadow_cache_bytes() > 0);
    surf[((size_t)30 * MW + 30) * 4u + 3u] = 0u;
    fill_bg(fb, FW, FH);
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, 80, 80, MW, MH, &p,
                                     1.0f, 2.0f, surf, MW * 4u, MW, MH, 22u);
    assert(sl_alpha_shadow_cache_entry_count() == 2);
    uint32_t live22[1] = {22u};
    sl_alpha_shadow_cache_evict_except(live22, 1);
    assert(sl_alpha_shadow_cache_entry_count() == 1);
    assert(alpha_cache_has_wid(22u) && !alpha_cache_has_wid(21u));
    assert(sl_alpha_shadow_cache_bytes() > 0);
    sl_alpha_shadow_cache_evict_except(NULL, 0);
    assert(sl_alpha_shadow_cache_entry_count() == 0);
    assert(sl_alpha_shadow_cache_bytes() == 0);

    /* Changing one window's shape 10 times keeps exactly one entry. */
    reset_alpha_shadow_cache();
    for (int iter = 0; iter < 10; iter++) {
        memset(surf, 0, (size_t)MW * MH * 4u);
        int right = 50 + iter * 3;
        for (int y = 20; y < 60; y++)
            for (int x = 20; x < right; x++)
                surf[((size_t)y * MW + x) * 4u + 3u] = 255u;
        fill_bg(fb, FW, FH);
        sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, 80, 80, MW, MH, &p,
                                         1.0f, 2.0f, surf, MW * 4u, MW, MH, 77u);
        assert(sl_alpha_shadow_cache_entry_count() == 1);
        assert(alpha_cache_has_wid(77u));
    }
    assert(sl_alpha_shadow_cache_bytes() <= SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES);

    /* Total byte limit with six large windows and oldest-first eviction. */
    reset_alpha_shadow_cache();
    const int32_t BW = 1800, BH = 1400;
    uint8_t *big = (uint8_t *)calloc((size_t)BW * (size_t)BH, 4u);
    assert(big != NULL);
    for (int y = 80; y < BH - 80; y++)
        for (int x = 100; x < BW - 100; x++)
            big[((size_t)y * BW + x) * 4u + 3u] = 255u;
    uint64_t big_hash = sl_alpha_shape_hash(big, (uint32_t)BW * 4u, BW, BH);
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t *layer = NULL;
        int32_t ew = 0, eh = 0, ml = 0, mt = 0;
        assert(sl_render_window_shadow_alpha_layer(BW, BH, &p, 1.0f, 2.0f, big, (uint32_t)BW * 4u,
                                                   BW, BH, big_hash, 100u + i, &layer, &ew, &eh,
                                                   &ml, &mt));
        free(layer);
        assert(sl_alpha_shadow_cache_bytes() <= SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES);
        assert(sl_alpha_shadow_cache_entry_count() <= 4);
        if (i == 2)
            assert(!alpha_cache_has_wid(100u)); /* oldest evicted */
    }
    assert(sl_alpha_shadow_cache_entry_count() < 6);
    assert(sl_alpha_shadow_cache_bytes() <= SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES);
    free(big);

    /* An entry in use stays valid even when it alone exceeds the limit. */
    size_t saved_limit = g_alpha_shadow_limit_bytes;
    g_alpha_shadow_limit_bytes = 1024u;
    reset_alpha_shadow_cache();
    memset(surf, 0, (size_t)MW * MH * 4u);
    for (int y = 20; y < 60; y++)
        for (int x = 20; x < 100; x++)
            surf[((size_t)y * MW + x) * 4u + 3u] = 255u;
    fill_bg(fb, FW, FH);
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, 80, 80, MW, MH, &p,
                                     1.0f, 2.0f, surf, MW * 4u, MW, MH, 55u);
    assert(sl_alpha_shadow_cache_entry_count() == 1);
    assert(alpha_cache_has_wid(55u));
    assert(sl_alpha_shadow_cache_bytes() > 1024u);
    uint32_t *fb_keep = (uint32_t *)malloc((size_t)FW * FH * 4u);
    assert(fb_keep != NULL);
    memcpy(fb_keep, fb, (size_t)FW * FH * 4u);
    fill_bg(fb, FW, FH);
    sl_draw_window_shadow_alpha_bgra((uint8_t *)fb, FW, FH, FW * 4u, dirty, 80, 80, MW, MH, &p,
                                     1.0f, 2.0f, surf, MW * 4u, MW, MH, 55u);
    assert(memcmp(fb, fb_keep, (size_t)FW * FH * 4u) == 0);
    assert(sl_alpha_shadow_cache_entry_count() == 1);
    free(fb_keep);
    sl_alpha_shadow_cache_evict_except(NULL, 0);
    assert(sl_alpha_shadow_cache_bytes() == 0);
    g_alpha_shadow_limit_bytes = saved_limit;

    /* Vulkan transient path retains no full CPU layer copy; the regular
     * cached path drops its layer on request. */
    reset_alpha_shadow_cache();
    uint64_t small_hash = sl_alpha_shape_hash(surf, MW * 4u, MW, MH);
    uint32_t *transient_layer = NULL;
    int32_t tew = 0, teh = 0, tml = 0, tmt = 0;
    assert(sl_render_window_shadow_alpha_layer_transient(MW, MH, &p, 1.0f, 2.0f, surf, MW * 4u, MW,
                                                         MH, small_hash, 88u, &transient_layer,
                                                         &tew, &teh, &tml, &tmt));
    assert(transient_layer != NULL);
    free(transient_layer);
    assert(sl_alpha_shadow_cache_entry_count() == 1);
    size_t base_bytes = sl_alpha_shadow_cache_bytes();
    sl_alpha_shadow_entry_t *entry88 = NULL;
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        if (g_alpha_shadow[i].used && g_alpha_shadow[i].key.shape_id == 88u)
            entry88 = &g_alpha_shadow[i];
    }
    assert(entry88 != NULL);
    assert(entry88->layer == NULL && entry88->layer_bits == NULL);
    uint32_t *cached_layer = NULL;
    int32_t cew = 0, ceh = 0, cml = 0, cmt = 0;
    assert(sl_render_window_shadow_alpha_layer(MW, MH, &p, 1.0f, 2.0f, surf, MW * 4u, MW, MH,
                                               small_hash, 88u, &cached_layer, &cew, &ceh, &cml,
                                               &cmt));
    free(cached_layer);
    assert(entry88->layer != NULL);
    assert(sl_alpha_shadow_cache_bytes() > base_bytes);
    sl_alpha_shadow_cache_drop_layer(88u, small_hash);
    assert(entry88->layer == NULL && entry88->layer_bits == NULL);
    assert(sl_alpha_shadow_cache_bytes() == base_bytes);
    sl_alpha_shadow_cache_evict_except(NULL, 0);
    assert(sl_alpha_shadow_cache_bytes() == 0);

    free(fb);
    free(surf);
}

static void test_menu_rim_follows_rounded_shape(void) {
    enum { W = 500, H = 420 };
    uint32_t fb[W * H];
    fill_bg(fb, W, H);
    int wx = 120, wy = 100, ww = 200, wh = 160; /* 100x80 pt at 2x */
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, wx, wy, ww, wh, 20.0f, &p, 1.0f,
                               2.0f);
    /* Left edge midpoint has the dark outer line; the bounding-box corner is
     * far outside the 20 px rounded corner so it must not have a square rim. */
    int edge = byte_of(fb[(wy + wh / 2) * W + (wx - 1)]);
    int corner = byte_of(fb[(wy - 1) * W + (wx - 1)]);
    assert(edge <= 25);
    assert(corner > edge + 40);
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

/* Regression for reversed left-span clamp in sl_draw_window_shadow_bgra:
 * dirty strips must touch only pixels inside their own rect and produce the
 * same pixels as one full-framebuffer draw. */
static void test_shadow_dirty_strip_confinement(void) {
    enum { W = 560, H = 460 };
    uint32_t *full = (uint32_t *)malloc((size_t)W * H * 4u);
    uint32_t *strip = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(full != NULL && strip != NULL);
    fill_bg(full, W, H);
    int wx = 120, wy = 100, ww = 300, wh = 210;
    float cr = 24.0f, scale = 2.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    sl_clip_rect_t whole = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)full, W, H, W * 4u, whole, wx, wy, ww, wh, cr, &p, 1.0f,
                               scale);

    const sl_clip_rect_t strips[] = {
        /* Left shadow tail wholly before the left rim cull edge. */
        {wx - 48, wy + 60, wx - 20, wy + wh - 60},
        /* Left band crossing into the window's left rim. */
        {wx - 48, wy + 60, wx + 2, wy + wh - 60},
        /* Left band plus part of the opaque interior. */
        {wx - 48, wy + 60, wx + 36, wy + wh - 60},
        /* Right band/tail. */
        {wx + ww - 36, wy + 60, wx + ww + 48, wy + wh - 60},
        /* Top and bottom shadow edges. */
        {wx + 48, wy - 48, wx + ww - 48, wy + 24},
        {wx + 48, wy + wh - 24, wx + ww - 48, wy + wh + 48},
        /* Interior only. */
        {wx + ww / 2 - 18, wy + 70, wx + ww / 2 + 18, wy + wh - 70},
        /* Across both left and right edges. */
        {wx - 48, wy + 70, wx + ww + 48, wy + wh - 70},
        /* Tight right edge. */
        {wx + ww - 30, wy + 40, wx + ww + 12, wy + wh - 40},
    };
    for (size_t si = 0; si < sizeof(strips) / sizeof(strips[0]); si++) {
        sl_clip_rect_t s = strips[si];
        fill_bg(strip, W, H);
        sl_draw_window_shadow_bgra((uint8_t *)strip, W, H, W * 4u, s, wx, wy, ww, wh, cr, &p, 1.0f,
                                   scale);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                int inside = (x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1);
                uint32_t want = inside ? full[y * W + x] : 0xff808080u;
                if (strip[y * W + x] != want) {
                    fprintf(stderr,
                            "FAIL shadow strip %zu mismatch at (%d,%d) rect=(%d,%d,%d,%d) "
                            "got=0x%08x want=0x%08x\n",
                            si, x, y, s.x0, s.y0, s.x1, s.y1, strip[y * W + x], want);
                    assert(strip[y * W + x] == want);
                }
            }
        }
    }
    free(full);
    free(strip);
}

/* Windows partly and fully past every screen edge must not read or write
 * outside the framebuffer (run under ASan/UBSan) and partial shadows must
 * still respect dirty-rect confinement. */
static void test_shadow_partially_and_fully_offscreen_edges(void) {
    enum { W = 320, H = 240 };
    uint32_t *fb = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(fb != NULL);
    int ww = 180, wh = 120;
    float cr = 20.0f, scale = 2.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    const struct {
        int x, y;
        int visible;
    } cases[] = {
        {-40, 40, 1},         /* partly past left */
        {W - ww + 40, 40, 1}, /* partly past right */
        {60, -30, 1},         /* partly past top */
        {60, H - wh + 30, 1}, /* partly past bottom */
        {-ww - 400, 20, 0},   /* fully past left, beyond shadow support */
        {W + 400, 20, 0},     /* fully past right */
        {60, -wh - 400, 0},   /* fully past top */
        {60, H + 400, 0},     /* fully past bottom */
        {-ww - 400, -wh - 400, 0},
        {W + 400, H + 400, 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        fill_bg(fb, W, H);
        sl_clip_rect_t dirty = {0, 0, W, H};
        sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, cases[i].x, cases[i].y, ww,
                                   wh, cr, &p, 1.0f, scale);
        int changed = 0;
        for (int j = 0; j < W * H; j++) {
            if (fb[j] != 0xff808080u)
                changed++;
        }
        if (cases[i].visible)
            assert(changed > 0);
        else
            assert(changed == 0);
        /* Strip render at an edge must equal the full render inside the strip. */
        sl_clip_rect_t s = {0, 0, W, H / 2};
        uint32_t *half = (uint32_t *)malloc((size_t)W * H * 4u);
        assert(half != NULL);
        fill_bg(half, W, H);
        sl_draw_window_shadow_bgra((uint8_t *)half, W, H, W * 4u, s, cases[i].x, cases[i].y, ww, wh,
                                   cr, &p, 1.0f, scale);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                if (y < s.y1)
                    assert(half[y * W + x] == fb[y * W + x]);
                else
                    assert(half[y * W + x] == 0xff808080u);
            }
        }
        free(half);
    }
    free(fb);
}

/* Partitioning the shadow support into multiple dirty strips and drawing them
 * sequentially must be bit-identical to a single full draw. */
static void test_shadow_multi_strip_equals_full_draw(void) {
    enum { W = 560, H = 460 };
    uint32_t *full = (uint32_t *)malloc((size_t)W * H * 4u);
    uint32_t *multi = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(full != NULL && multi != NULL);
    fill_bg(full, W, H);
    fill_bg(multi, W, H);
    int wx = 130, wy = 110, ww = 280, wh = 200;
    float cr = 22.0f, scale = 2.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, &p);
    sl_clip_rect_t bounds;
    sl_shadow_bounds(&p, scale, wx, wy, ww, wh, &bounds);
    if (bounds.x0 < 0)
        bounds.x0 = 0;
    if (bounds.y0 < 0)
        bounds.y0 = 0;
    if (bounds.x1 > W)
        bounds.x1 = W;
    if (bounds.y1 > H)
        bounds.y1 = H;
    sl_clip_rect_t whole = {0, 0, W, H};
    sl_draw_window_shadow_bgra((uint8_t *)full, W, H, W * 4u, whole, wx, wy, ww, wh, cr, &p, 1.0f,
                               scale);
    /* Top/bottom full-width bands plus middle strips that isolate the left
     * band, skip the opaque interior, and isolate the right band. */
    sl_clip_rect_t strips[] = {
        {bounds.x0, bounds.y0, bounds.x1, wy + 50},
        {bounds.x0, wy + 50, wx - 20, wy + wh - 50},
        {wx - 20, wy + 50, wx + ww + 20, wy + wh - 50},
        {wx + ww + 20, wy + 50, bounds.x1, wy + wh - 50},
        {bounds.x0, wy + wh - 50, bounds.x1, bounds.y1},
    };
    for (size_t i = 0; i < sizeof(strips) / sizeof(strips[0]); i++) {
        sl_draw_window_shadow_bgra((uint8_t *)multi, W, H, W * 4u, strips[i], wx, wy, ww, wh, cr,
                                   &p, 1.0f, scale);
    }
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            if (multi[y * W + x] != full[y * W + x]) {
                fprintf(stderr, "FAIL multi-strip mismatch at (%d,%d) got=0x%08x want=0x%08x\n", x,
                        y, multi[y * W + x], full[y * W + x]);
                assert(multi[y * W + x] == full[y * W + x]);
            }
        }
    }
    free(full);
    free(multi);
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
    test_transparent_borderless_shape_shadow();
    test_corner_radius_pixel_override_units();
    test_shell_radius_presets_match_harmony_metrics();
    test_alpha_shape_policy();
    test_gaussian_rounded_rect_corners();
    test_alpha_shape_shadow_and_cache();
    test_alpha_shape_hash_ignores_colors();
    test_alpha_shape_hash_edge_and_pixel_changes();
    test_alpha_shape_surface_size_and_bounds();
    test_alpha_shape_visibility_and_large_cache();
    test_alpha_shape_cache_lifecycle_and_limit();
    test_menu_rim_follows_rounded_shape();
    test_bounds_from_resolved_params_and_scale();
    test_shadow_draw_bounds_and_cache_hits();
    test_shadow_dirty_strip_confinement();
    test_shadow_partially_and_fully_offscreen_edges();
    test_shadow_multi_strip_equals_full_draw();
    test_sent_shadow_profiles_display_space();
    test_shadow_follows_window_alpha();
    test_outer_and_inner_rim_widths_at_2x();
    test_vulkan_packed_rgb_rounding();
    test_no_shadow_when_has_shadow_no();
    printf("PASS shadow_parity_test\n");
    return 0;
}
