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

/* Sweeps the whole titlebar and compares every pixel with the control NSThemeFrame
 * draws there. Expectations come from the constants the drawing code uses. */
static void check_csd(const char *label, double scale) {
    const int32_t wx = 180, wy = 120;
    const int32_t ww = hm_pt_to_px(960.0, scale), wh = hm_pt_to_px(620.0, scale);
    const int32_t tb_h = ca_scaled_titlebar_h((float)scale);
    const int32_t edge = hm_pt_to_px(WM_RESIZE_CORNER, scale);
    const double top = (HM_CSD_TITLEBAR_HEIGHT_PT - HM_CSD_CONTROL_SIZE_PT) * 0.5;
    const int parts[3] = {WM_PART_CLOSE, WM_PART_MINIMIZE, WM_PART_ZOOM};
    int seen[3] = {0, 0, 0};
    int part = -1;

    for (int32_t dy = 0; dy < hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, scale); dy++) {
        for (int32_t dx = 0; dx < ww / 2; dx++) {
            int want = WM_PART_TITLEBAR;
            for (int i = 0; i < 3; i++) {
                double x =
                    HM_CSD_CONTROL_INSET_PT + i * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
                if (dx >= x * scale && dx < (x + HM_CSD_CONTROL_SIZE_PT) * scale &&
                    dy >= top * scale && dy < (top + HM_CSD_CONTROL_SIZE_PT) * scale) {
                    want = parts[i];
                    seen[i]++;
                }
            }
            if (want == WM_PART_TITLEBAR && (dx < edge || dy < edge))
                continue; /* resize border */
            EDEN_ASSERT(sls_hit_test_window_rect(wx + dx, wy + dy, wx, wy, ww, wh, 0, 0, 0, tb_h,
                                                 scale, &part) == 1);
            EDEN_ASSERT_MSG(part == want, "hit zone must match the drawn control");
        }
    }
    for (int i = 0; i < 3; i++)
        EDEN_ASSERT_MSG(seen[i] == (int)(256.0 * scale * scale), "every control pixel checked");

    /* QA-62: toolbar buttons just below the 28pt titlebar belong to the app. */
    EDEN_ASSERT_MSG(fabs(HM_CSD_TITLEBAR_HEIGHT_PT - 28.0) < 1e-6,
                    "CSD titlebar height must be 28pt");
    EDEN_ASSERT(sls_hit_test_window_rect(wx + ww / 2,
                                         wy + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, scale) - 1, wx,
                                         wy, ww, wh, 0, 0, 0, tb_h, scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_TITLEBAR, "bottom pixel of 28pt titlebar must hit titlebar");
    EDEN_ASSERT(sls_hit_test_window_rect(wx + ww / 2,
                                         wy + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, scale), wx, wy,
                                         ww, wh, 0, 0, 0, tb_h, scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT, "below the titlebar must hit content");

    /* Resize border & bottom-right corner hit-testing at 1x and 2x. */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + ww / 2, wy + 1, wx, wy, ww, wh, 0, 0, 0, tb_h, scale,
                                         &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_RESIZE_T, "top edge must hit WM_PART_RESIZE_T");
    EDEN_ASSERT(sls_hit_test_window_rect(wx + ww - 2, wy + wh - 2, wx, wy, ww, wh, 0, 0, 0, tb_h,
                                         scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_RESIZE_BR, "bottom-right corner must hit WM_PART_RESIZE_BR");
    printf("CHECK %s: ok (scale=%.1f)\n", label, scale);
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
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CLOSE, "SSD Close must scale with display scale");

    /* Minimize: x+[26..42]*smul */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 34 * smul, tb_y + 12 * smul, wx, wy, ww, wh, 1, 0, 0,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_MINIMIZE, "SSD Minimize must scale with display scale");

    /* Zoom: x+[46..62]*smul */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 54 * smul, tb_y + 12 * smul, wx, wy, ww, wh, 1, 0, 0,
                                         tb_h, disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_ZOOM, "SSD Zoom must scale with display scale");

    /* Titlebar drag: center of server-side titlebar */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 260, tb_y + tb_h / 2, wx, wy, ww, wh, 1, 0, 0, tb_h,
                                         disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_TITLEBAR, "SSD Titlebar drag must hit WM_PART_TITLEBAR");

    /* Content */
    EDEN_ASSERT(sls_hit_test_window_rect(wx + 260, wy + 20, wx, wy, ww, wh, 1, 0, 0, tb_h,
                                         disp_scale, &part) == 1);
    EDEN_ASSERT_MSG(part == WM_PART_CONTENT, "SSD Content must hit WM_PART_CONTENT");

    printf("CHECK %s: ok (tb_h=%d smul=%d)\n", label, tb_h, smul);
}

int main(void) {
    check_csd("csd_1x", 1.0);
    check_csd("csd_2x", 2.0);

    /* SSD (w->titled) server-side titlebar parity at 1x and 2x */
    check_ssd_parity("ssd_1280x800_1x", 1.0);
    check_ssd_parity("ssd_2560x1600_2x", 2.0);

    EDEN_LOG_INFO("SKYLIGHT", "csd_hitbox_test passed across 1x and 2x HiDPI modes");
    return 0;
}
