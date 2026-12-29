/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* GitHub #413 host regression: during a live resize with a stale client
 * surface the occluder must cover only the blitted surface rect, leaving the
 * uncovered frame gap exposed so old borders / software pointer trails are
 * repainted over by the background instead of being treated as opaque. */
#include <stdint.h>
#include <stdio.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static void occluder(int32_t x, int32_t y, int32_t w, int32_t h, int titled, const char *title,
                     float scale, int resize_blit, int part, int32_t snw, int32_t sdw, int32_t snh,
                     int32_t sdh, int32_t sw, int32_t sh, int32_t *ox, int32_t *oy, int32_t *ow,
                     int32_t *oh) {
    ca_window_surface_occluder_rect(x, y, w, h, titled, title, scale, resize_blit, part, snw, sdw,
                                    snh, sdh, sw, sh, ox, oy, ow, oh);
}

int main(void) {
    int32_t x, y, w, h;
    /* Growing the right edge: stale 500px surface sits at the left edge of a
     * 600px frame; the 100px right gap must stay exposed. */
    occluder(100, 50, 600, 400, 0, "Atlas", 1.0f, 1, WM_PART_RESIZE_R, 600, 600, 400, 400, 500, 400,
             &x, &y, &w, &h);
    check("grow_right_gap_exposed", x == 100 && y == 50 && w == 500 && h == 400);

    /* Growing the left edge anchors the stale surface to the right edge. */
    occluder(100, 50, 600, 400, 0, "Atlas", 1.0f, 1, WM_PART_RESIZE_L, 600, 600, 400, 400, 500, 400,
             &x, &y, &w, &h);
    check("grow_left_gap_exposed", x == 200 && y == 50 && w == 500 && h == 400);

    /* Shrinking the right edge: the stale surface is larger than the frame,
     * so the clipped blit still covers the full window. */
    occluder(100, 50, 400, 300, 0, "Atlas", 1.0f, 1, WM_PART_RESIZE_R, 400, 500, 300, 400, 500, 400,
             &x, &y, &w, &h);
    check("shrink_right_covers_frame", x == 100 && y == 50 && w == 400 && h == 300);

    /* 1x surface in a 2x frame scales to the full window at the latched
     * captured scale, so the occluder still matches the frame. */
    occluder(40, 80, 432, 160, 0, "Atlas", 2.0f, 1, WM_PART_RESIZE_R, 240, 120, 160, 80, 168, 80,
             &x, &y, &w, &h);
    check("hidpi_scaled_surface_covers_frame", x == 40 && y == 80 && w == 336 && h == 160);

    /* Titled Alacritty chrome crop bypasses the no-stretch blit path. */
    occluder(20, 20, 800, 600, 1, "Alacritty", 1.0f, 1, WM_PART_RESIZE_R, 800, 800, 600, 600, 760,
             600, &x, &y, &w, &h);
    check("alacritty_crop_keeps_frame_occluder", x == 20 && y == 20 && w == 800 && h == 600);

    /* Normal (non-resize) scaling blit fills the whole frame. */
    occluder(10, 10, 500, 300, 0, "Atlas", 1.0f, 0, 0, 500, 500, 300, 300, 400, 300, &x, &y, &w,
             &h);
    check("normal_scaling_covers_frame", x == 10 && y == 10 && w == 500 && h == 300);

    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
