/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SLFluidTouch.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void test_fluid_touch_primitives(void) {
    /* Quarter-circle bevel R(t) = 1 - sqrt(t * (2 - t)) */
    assert(fabsf(sl_fluid_touch_bevel(0.0f) - 1.0f) < 1e-5f);
    assert(fabsf(sl_fluid_touch_bevel(1.0f) - 0.0f) < 1e-5f);
    assert(sl_fluid_touch_bevel(0.25f) > sl_fluid_touch_bevel(0.75f));

    /* Smoothing polynomial P(x) ~= 0.5 * erfc(x / sqrt(2)) */
    assert(fabsf(sl_fluid_touch_poly_tail(0.0f, 1.0f) - 0.5f) < 1e-5f);
    assert(sl_fluid_touch_poly_tail(-1.0f, 1.0f) > 0.8f);
    assert(sl_fluid_touch_poly_tail(1.0f, 1.0f) < 0.2f);
    assert(fabsf(sl_fluid_touch_poly_tail(0.0f, 0.70703125f) - 0.5f) < 1e-5f);

    /* Squircle SDF: negative inside, ~0 on boundary, positive outside */
    float d, nx, ny;
    sl_fluid_touch_squircle_sdf(0.0f, 0.0f, 100.0f, 40.0f, 18.0f, 0.85f, &d, &nx, &ny);
    assert(d < -30.0f);
    sl_fluid_touch_squircle_sdf(100.0f, 0.0f, 100.0f, 40.0f, 18.0f, 0.85f, &d, &nx, &ny);
    assert(fabsf(d) < 1.0f);
    assert(nx > 0.9f);
    sl_fluid_touch_squircle_sdf(120.0f, 60.0f, 100.0f, 40.0f, 18.0f, 0.85f, &d, &nx, &ny);
    assert(d > 10.0f);
    assert(nx > 0.0f && ny > 0.0f);
}

static void test_fluid_touch_render_dock_and_popover(void) {
    const uint32_t W = 320, H = 160;
    const uint32_t stride = W * 4u;
    uint8_t *fb = (uint8_t *)malloc((size_t)H * stride);
    assert(fb != NULL);

    /* High-contrast diagonal gradient + stripe backdrop */
    for (uint32_t y = 0; y < H; y++) {
        uint32_t *row = (uint32_t *)(fb + (size_t)y * stride);
        for (uint32_t x = 0; x < W; x++) {
            uint8_t r = (uint8_t)((x * 255u) / W);
            uint8_t g = (uint8_t)((y * 255u) / H);
            uint8_t b = (uint8_t)(((x / 8u + y / 8u) & 1u) ? 210u : 40u);
            row[x] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    }

    uint32_t corner_before = ((uint32_t *)fb)[0];
    uint32_t center_before = ((uint32_t *)(fb + 80u * stride))[160];

    sl_backdrop_preset_t preset;
    memset(&preset, 0, sizeof(preset));
    preset.blur_radius = 22.0f;
    preset.saturation = 1.28f;
    preset.corner_radius = 18.0f;
    preset.light_r = 245;
    preset.light_g = 242;
    preset.light_b = 236;
    preset.light_tint_alpha = 0.08f;
    preset.dark_r = 28;
    preset.dark_g = 30;
    preset.dark_b = 34;
    preset.dark_tint_alpha = 0.12f;

    sl_fluid_touch_params_t params;
    sl_fluid_touch_preset_for_material(SL_BACKDROP_MATERIAL_DOCK, &preset, 0, 0, -1.0f, 1.0f,
                                       &params);
    sl_clip_rect_t dirty = {0, 0, (int32_t)W, (int32_t)H};
    sl_fluid_touch_apply_bgra(fb, W, H, stride, dirty, 40, 40, 240, 80, 18.0f, 1.0f, 1.0f,
                              &params);

    /* Outside pill must be untouched; inside pill must be transformed cleanly. */
    assert(((uint32_t *)fb)[0] == corner_before);
    assert(((uint32_t *)(fb + 80u * stride))[160] != center_before);

    /* Also exercise Popover dark preset */
    sl_fluid_touch_preset_for_material(SL_BACKDROP_MATERIAL_POPOVER, &preset, 1, 1, -1.0f, 2.0f,
                                       &params);
    sl_fluid_touch_apply_bgra(fb, W, H, stride, dirty, 20, 20, 200, 120, 32.0f, 1.0f, 2.0f,
                              &params);

    free(fb);
}

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void test_fluid_touch_cache_speedup(void) {
    const uint32_t W = 320, H = 160, stride = W * 4u;
    uint8_t *bg = (uint8_t *)malloc((size_t)H * stride);
    uint8_t *fb1 = (uint8_t *)malloc((size_t)H * stride);
    uint8_t *fb2 = (uint8_t *)malloc((size_t)H * stride);
    assert(bg && fb1 && fb2);
    for (uint32_t y = 0; y < H; y++) {
        uint32_t *row = (uint32_t *)(bg + (size_t)y * stride);
        for (uint32_t x = 0; x < W; x++)
            row[x] = 0xFF000000u | ((x & 0xFFu) << 16) | ((y & 0xFFu) << 8) | 0x60u;
    }
    sl_backdrop_preset_t preset;
    memset(&preset, 0, sizeof(preset));
    preset.blur_radius = 22.0f;
    preset.saturation = 1.28f;
    preset.corner_radius = 18.0f;
    preset.light_r = 245;
    preset.light_g = 242;
    preset.light_b = 236;
    preset.light_tint_alpha = 0.08f;
    sl_fluid_touch_params_t params;
    sl_fluid_touch_preset_for_material(SL_BACKDROP_MATERIAL_DOCK, &preset, 0, 0, -1.0f, 1.0f,
                                       &params);
    sl_clip_rect_t dirty = {0, 0, (int32_t)W, (int32_t)H};

    memcpy(fb1, bg, (size_t)H * stride);
    uint64_t t0 = now_ns();
    sl_fluid_touch_apply_bgra(fb1, W, H, stride, dirty, 40, 40, 240, 80, 18.0f, 1.0f, 1.0f,
                              &params);
    uint64_t cold_ns = now_ns() - t0;

    uint64_t warm_total = 0;
    for (int i = 0; i < 5; i++) {
        memcpy(fb2, bg, (size_t)H * stride);
        uint64_t tw0 = now_ns();
        sl_fluid_touch_apply_bgra(fb2, W, H, stride, dirty, 40, 40, 240, 80, 18.0f, 1.0f, 1.0f,
                                  &params);
        warm_total += now_ns() - tw0;
    }
    uint64_t warm_ns = warm_total / 5u;
    assert(memcmp(fb1, fb2, (size_t)H * stride) == 0);
    printf("fluid_touch_cache: cold=%lluus warm=%lluus\n",
           (unsigned long long)(cold_ns / 1000u), (unsigned long long)(warm_ns / 1000u));
    assert(warm_ns * 5u < cold_ns);
    free(bg);
    free(fb1);
    free(fb2);
}

int main(void) {
    test_fluid_touch_primitives();
    test_fluid_touch_render_dock_and_popover();
    test_fluid_touch_cache_speedup();
    printf("PASS fluid_touch_test\n");
    return 0;
}
