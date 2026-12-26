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
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLBackdropBlur.c"

static uint32_t canvas_px(int i) {
    return 0xff000000u | (((uint32_t)((i * 37) & 0xff)) << 16) |
           (((uint32_t)((i * 53) & 0xff)) << 8) | (uint32_t)((i * 71) & 0xff);
}

static void fill_canvas(uint32_t *fb, int w, int h) {
    for (int i = 0; i < w * h; i++)
        fb[i] = canvas_px(i);
}

static void test_defaults_radius_and_overrides(void) {
    assert(sl_shadow_radius_px(20.0f, 1.0f) == 20);
    assert(sl_shadow_radius_px(20.0f, 2.0f) == 40);
    assert(sl_shadow_radius_px(12.0f, 2.0f) == 24);
    assert(sl_shadow_radius_px(8.0f, 2.0f) == 16);
    assert(sl_shadow_radius_px(200.0f, 1.0f) == 128);
    assert(sl_shadow_radius_px(-5.0f, 1.0f) == 0);

    sl_shadow_params_t active, inactive;
    sl_shadow_default_params(1, &active);
    sl_shadow_default_params(0, &inactive);
    assert(active.focused == 1 && inactive.focused == 0);
    assert(fabsf(active.std_dev - (float)HM_SHADOW_STDEV_ACTIVE_PT) < 0.001f);
    assert(fabsf(inactive.std_dev - (float)HM_SHADOW_STDEV_INACTIVE_PT) < 0.001f);
    assert(fabsf(active.density - (float)HM_SHADOW_DENSITY_ACTIVE) < 0.001f);
    assert(fabsf(inactive.density - (float)HM_SHADOW_DENSITY_INACTIVE) < 0.001f);
    assert(active.offset_y == (int32_t)HM_SHADOW_OFFSET_ACTIVE_PT);
    assert(inactive.offset_y == (int32_t)HM_SHADOW_OFFSET_INACTIVE_PT);
    assert(active.rim_color == 0x000000u && active.inner_rim_color == 0xFFFFFFu);
    assert(active.inner_rim_density != inactive.inner_rim_density);

    sl_shadow_params_t patch;
    memset(&patch, 0, sizeof(patch));
    patch.std_dev = 11.5f;
    patch.rim_density = 0.2f;
    patch.inner_rim_color = 0xFFEEDD;
    sl_shadow_params_t merged = active;
    sl_shadow_merge_override(&merged, &patch, (1u << 0) | (1u << 4) | (1u << 9));
    assert(fabsf(merged.std_dev - 11.5f) < 0.001f);
    assert(fabsf(merged.rim_density - 0.2f) < 0.001f);
    assert(merged.inner_rim_color == 0xFFEEDD);
    assert(fabsf(merged.density - active.density) < 0.001f);
    assert(merged.offset_y == active.offset_y);
    assert(merged.rim_radius == active.rim_radius);
}

static void test_shadow_geometry_and_rims(void) {
    enum { W = 640, H = 480 };
    uint32_t black[W * H];
    uint32_t plain[W * H];
    for (int i = 0; i < W * H; i++) {
        black[i] = 0xff808080u;
        plain[i] = 0xff808080u;
    }
    int32_t wx = 120, wy = 100, ww = 400, wh = 280;
    sl_clip_rect_t dirty = {0, 0, W, H};
    float cr = 10.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params(1, &p);
    sl_draw_window_shadow_bgra((uint8_t *)black, W, H, W * 4u, dirty, wx, wy, ww, wh, cr, &p, 1.0f,
                               1.0f);
    for (int y = wy + 40; y < wy + wh - 40; y++)
        for (int x = wx + 40; x < wx + ww - 40; x++)
            assert(black[y * W + x] == 0xff808080u);

    int bottom_y = wy + wh + 10;
    int top_y = wy - 10;
    int mid_x = wx + ww / 2;
    uint32_t bottom_px = black[bottom_y * W + mid_x];
    uint32_t top_px = black[top_y * W + mid_x];
    assert((bottom_px & 0xffu) < (top_px & 0xffu));
    assert(bottom_px != 0xff808080u);
    assert(top_px != 0xff808080u);

    sl_shadow_params_t no_rim = p;
    no_rim.flags = SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM;
    sl_draw_window_shadow_bgra((uint8_t *)plain, W, H, W * 4u, dirty, wx, wy, ww, wh, cr, &no_rim,
                               1.0f, 1.0f);
    int rim_y = wy + wh;
    assert(plain[rim_y * W + mid_x] != black[rim_y * W + mid_x]);

    uint32_t inner[128 * 96];
    for (int i = 0; i < 128 * 96; i++)
        inner[i] = 0xff404040u;
    sl_clip_rect_t small_dirty = {0, 0, 128, 96};
    sl_draw_window_shadow_bgra((uint8_t *)inner, 128, 96, 128 * 4u, small_dirty, 20, 20, 80, 50,
                               8.0f, &p, 1.0f, 1.0f);
    uint32_t edge_inside = inner[(20 + 25) * 128 + 20];
    assert(edge_inside != 0xff404040u);
    assert((edge_inside & 0xffu) > 0x40u);

    sl_shadow_params_t inactive;
    sl_shadow_default_params(0, &inactive);
    uint32_t active_fb[W * H];
    uint32_t inactive_fb[W * H];
    for (int i = 0; i < W * H; i++) {
        active_fb[i] = 0xff808080u;
        inactive_fb[i] = 0xff808080u;
    }
    sl_draw_window_shadow_bgra((uint8_t *)active_fb, W, H, W * 4u, dirty, wx, wy, ww, wh, cr, &p,
                               1.0f, 1.0f);
    sl_draw_window_shadow_bgra((uint8_t *)inactive_fb, W, H, W * 4u, dirty, wx, wy, ww, wh, cr,
                               &inactive, 1.0f, 1.0f);
    assert(active_fb[bottom_y * W + mid_x] != inactive_fb[bottom_y * W + mid_x]);
}

static void test_nine_part_cache_edges_and_repeatability(void) {
    enum { W = 1100, H = 500 };
    uint32_t *a = (uint32_t *)malloc((size_t)W * H * 4u);
    uint32_t *b = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(a != NULL && b != NULL);
    for (int i = 0; i < W * H; i++)
        a[i] = b[i] = 0xff202020u;
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_shadow_params_t p;
    sl_shadow_default_params(1, &p);
    sl_draw_window_shadow_bgra((uint8_t *)a, W, H, W * 4u, dirty, 120, 60, 860, 380, 12.0f, &p,
                               1.0f, 1.0f);
    sl_draw_window_shadow_bgra((uint8_t *)b, W, H, W * 4u, dirty, 120, 60, 860, 380, 12.0f, &p,
                               1.0f, 1.0f);
    assert(memcmp(a, b, (size_t)W * H * 4u) == 0);

    uint32_t *c = (uint32_t *)malloc((size_t)W * H * 4u);
    assert(c != NULL);
    for (int i = 0; i < W * H; i++)
        c[i] = 0xff202020u;
    sl_draw_window_shadow_bgra((uint8_t *)c, W, H, W * 4u, dirty, 120, 60, 1000, 380, 12.0f, &p,
                               1.0f, 1.0f);
    for (int dy = -55; dy < -4; dy += 3)
        assert(a[(60 + dy) * W + 120 + 430] == c[(60 + dy) * W + 120 + 500]);
    for (int dx = -80; dx < -4; dx += 3)
        assert(a[(60 + 190) * W + 120 + dx] == c[(60 + 190) * W + 120 + dx]);
    for (int k = 0; k < 64; k++) {
        int x = 120 + (k * 13) % 860;
        int y = 60 + (k * 17) % 380;
        assert(a[y * W + x] == c[y * W + x]);
    }
    free(a);
    free(b);
    free(c);
}

static void test_small_window_fallback_and_scale(void) {
    enum { W = 160, H = 140 };
    uint32_t fb[W * H];
    fill_canvas(fb, W, H);
    sl_clip_rect_t dirty = {0, 0, W, H};
    sl_shadow_params_t p;
    sl_shadow_default_params(1, &p);
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, 50, 40, 30, 24, 6.0f, &p, 1.0f,
                               2.0f);
    uint32_t *orig = (uint32_t *)malloc(sizeof(fb));
    assert(orig != NULL);
    memcpy(orig, fb, sizeof(fb));
    fill_canvas(fb, W, H);
    sl_draw_window_shadow_bgra((uint8_t *)fb, W, H, W * 4u, dirty, 50, 40, 30, 24, 6.0f, &p, 1.0f,
                               2.0f);
    assert(memcmp(orig, fb, sizeof(fb)) == 0);
    int changed = 0;
    for (int i = 0; i < W * H; i++) {
        if (fb[i] != canvas_px(i))
            changed++;
    }
    assert(changed > 100);
    free(orig);
}

int main(void) {
    test_defaults_radius_and_overrides();
    test_shadow_geometry_and_rims();
    test_nine_part_cache_edges_and_repeatability();
    test_small_window_fallback_and_scale();
    printf("PASS p1_live80_shadow_model_test\n");
    return 0;
}
