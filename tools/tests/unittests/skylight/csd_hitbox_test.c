/* SPDX-License-Identifier: MPL-2.0 */
/*
 * csd_hitbox_test.c -- Host ASan/UBSan regression test for P1-LIVE-31 (QA-62)
 * and P0-LIVE-11: SkyLightServer CSD & SSD hit-testing parity across 1x
 * (1280x800, 1920x1080) and 2x HiDPI (2560x1600@2x) displays.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "CARenderServerCore.h"
#include "eden/EdenDiag.h"
#include "eden/HarmonyMetrics.h"

static void check_csd_1x_surface(const char *label, int32_t disp_w, int32_t disp_h,
                                 double disp_scale, uint32_t surf_w, uint32_t surf_h) {
    (void)disp_w;
    (void)disp_h;
    int32_t wx = 180;
    int32_t wy = 120;
    int32_t ww = 960;
    int32_t wh = 620;
    int32_t tb_h = ca_scaled_titlebar_h((float)disp_scale);
    int part = -1;

    double eff = sls_csd_effective_scale(ww, wh, surf_w, surf_h, disp_scale);
    EDEN_ASSERT_MSG(fabs(eff - 1.0) < 1e-6, "1x-window CSD surface must resolve to 1.0x hitboxes");

    /* Close button: x=[10..26], y=[8..24] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 18, wy + 15, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CLOSE, "dx=+18, dy=+15 must hit WM_PART_CLOSE");

    /* Minimize button: x=[34..50], y=[8..24] (QA-62 regression: dx=+43, dy=+15) */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 43, wy + 15, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_MINIMIZE,
                    "dx=+43, dy=+15 must hit WM_PART_MINIMIZE, never WM_PART_CLOSE");

    /* Zoom button: x=[58..74], y=[8..24] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 66, wy + 15, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_ZOOM, "dx=+66, dy=+15 must hit WM_PART_ZOOM");

    /* Titlebar drag zone: dy=+16, dx=+180 (inside 32px NSThemeFrame titlebar) */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 180, wy + 16, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_TITLEBAR, "dx=+180, dy=+16 must hit WM_PART_TITLEBAR");

    /* Toolbar content below 32px titlebar (QA-62 regression: dy=+55 List/Grid buttons) */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 180, wy + 55, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT,
                    "dy=+55 must hit WM_PART_CONTENT, never WM_PART_TITLEBAR");

    /* Boundary check right below 32px titlebar */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 180, wy + 32, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT, "dy=+32 must hit WM_PART_CONTENT");

    printf("CHECK %s: ok (eff_scale=%.1f)\n", label, eff);
}

static void check_csd_true_2x_upscaled(void) {
    /* Compositor-upscaled 2x CSD window: 960x620 surface blitted to 1920x1240 on 2560x1600@2x */
    int32_t wx = 100;
    int32_t wy = 100;
    int32_t ww = 1920;
    int32_t wh = 1240;
    uint32_t surf_w = 960;
    uint32_t surf_h = 620;
    int32_t tb_h = ca_scaled_titlebar_h(2.0f);
    int part = -1;

    double eff = sls_csd_effective_scale(ww, wh, surf_w, surf_h, 2.0);
    EDEN_ASSERT_MSG(fabs(eff - 2.0) < 1e-6,
                    "2x-upscaled CSD surface must resolve to 2.0x hitboxes");

    /* Close: [20..52], y=[12..52] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 36, wy + 30, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, 2.0, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CLOSE, "2x CSD Close must hit [20..52]");

    /* Minimize: [68..100], y=[12..52] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 86, wy + 30, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, 2.0, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_MINIMIZE, "2x CSD Minimize must hit [68..100]");

    /* Zoom: [116..148], y=[12..52] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 132, wy + 30, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, 2.0, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_ZOOM, "2x CSD Zoom must hit [116..148]");

    /* Titlebar: y in [0..64) */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 360, wy + 55, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, 2.0, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_TITLEBAR, "2x CSD dy=+55 must hit 64px titlebar");

    /* Content: y >= 64 */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 360, wy + 68, wx, wy, ww, wh, 0, 0, 0, surf_w, surf_h,
                                         tb_h, 2.0, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT, "2x CSD dy=+68 must hit content");

    printf("CHECK csd_true_2x_upscaled: ok (eff_scale=%.1f)\n", eff);
}

static void check_ssd_parity(const char *label, double disp_scale) {
    int32_t wx = 200;
    int32_t wy = 200;
    int32_t ww = 800;
    int32_t wh = 500;
    int32_t tb_h = ca_scaled_titlebar_h((float)disp_scale);
    int smul = (tb_h > CA_TITLEBAR_HEIGHT) ? 2 : 1;
    int32_t tb_y = wy - tb_h;
    int part = -1;

    /* Close: x+[6..22]*smul, y=[tb_y+4*smul .. wy-4*smul] */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 14 * smul, tb_y + 12 * smul, wx, wy, ww, wh, 1, 0, 0,
                                         (uint32_t)ww, (uint32_t)wh, tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CLOSE, "SSD Close must scale with display scale");

    /* Minimize: x+[26..42]*smul */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 34 * smul, tb_y + 12 * smul, wx, wy, ww, wh, 1, 0, 0,
                                         (uint32_t)ww, (uint32_t)wh, tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_MINIMIZE, "SSD Minimize must scale with display scale");

    /* Zoom: x+[46..62]*smul */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 54 * smul, tb_y + 12 * smul, wx, wy, ww, wh, 1, 0, 0,
                                         (uint32_t)ww, (uint32_t)wh, tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_ZOOM, "SSD Zoom must scale with display scale");

    /* Titlebar drag: center of server-side titlebar */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 260, tb_y + tb_h / 2, wx, wy, ww, wh, 1, 0, 0,
                                         (uint32_t)ww, (uint32_t)wh, tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_TITLEBAR, "SSD Titlebar drag must hit WM_PART_TITLEBAR");

    /* Content */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 260, wy + 20, wx, wy, ww, wh, 1, 0, 0, (uint32_t)ww,
                                         (uint32_t)wh, tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT, "SSD Content must hit WM_PART_CONTENT");

    printf("CHECK %s: ok (tb_h=%d smul=%d)\n", label, tb_h, smul);
}

int main(void) {
    /* 1x displays with 1:1 CSD surface */
    check_csd_1x_surface("csd_1280x800_1x", 1280, 800, 1.0, 960, 620);
    check_csd_1x_surface("csd_1920x1080_1x", 1920, 1080, 1.0, 960, 620);

    /* 2x HiDPI display with 1:1 window-pixel CSD surface (QA-62 primary case) */
    check_csd_1x_surface("csd_2560x1600_2x_1to1_surf", 2560, 1600, 2.0, 960, 620);

    /* 2x HiDPI display with 2x supersampled backing store blitted into 1x window rect */
    check_csd_1x_surface("csd_2560x1600_2x_supersampled_surf", 2560, 1600, 2.0, 1920, 1240);

    /* 2x HiDPI display with true 2x compositor-upscaled CSD surface */
    check_csd_true_2x_upscaled();

    /* SSD (w->titled) server-side titlebar parity at 1x and 2x */
    check_ssd_parity("ssd_1280x800_1x", 1.0);
    check_ssd_parity("ssd_2560x1600_2x", 2.0);

    EDEN_LOG_INFO("SKYLIGHT", "csd_hitbox_test passed across 1x and 2x HiDPI modes");
    return 0;
}
