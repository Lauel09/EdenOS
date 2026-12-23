/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live31_44_atlas_geometry_test.c -- Host ASan/UBSan unit tests for
 * Atlas.app (CoreServices/Filer) production geometry & SkyLightServer
 * production CSD hit-testing:
 *   - P2-LIVE-31: Post-drag (+250,+80 pt) frame clamping & pixel alignment
 *     at 1x and 2x HiDPI so sidebar content coordinates never drift.
 *   - P2-LIVE-44: Pixel-aligned standard zoom frame (fl_standard_zoom_frame)
 *     paired with production sls_csd_control_hit / sls_hit_test_window_rect
 *     from CoreServices/SkyLightServer/CARenderServerCore.h so clicking the
 *     zoomed Zoom pill hits WM_PART_ZOOM (never WM_PART_TITLEBAR), and
 *     negative checks proving broken 1x-scale or drifted inputs fail.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "../../../../CoreServices/Filer/FLWindowGeometry.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define CHECK(cond, msg, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: " msg "\n", ##__VA_ARGS__);                                     \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static int is_pixel_aligned(double v_pt, double scale) {
    double px = v_pt * scale;
    return fabs(px - round(px)) < 1e-6;
}

static void frame_pt_to_top_down_px(FLRectPt f, double screen_h_pt, double scale, int32_t *out_wx,
                                    int32_t *out_wy, int32_t *out_ww, int32_t *out_wh) {
    double top_pt = screen_h_pt - (f.y + f.height);
    *out_wx = hm_pt_to_px(f.x, scale);
    *out_wy = hm_pt_to_px(top_pt, scale);
    *out_ww = hm_pt_to_px(f.width, scale);
    *out_wh = hm_pt_to_px(f.height, scale);
}

/* --------------------------------------------------------------------------
 * Test 1: Work area, standard zoom frame, clamping, and pixel-grid alignment
 *         at 1x and 2x HiDPI (production FLWindowGeometry.h helpers)
 * -------------------------------------------------------------------------- */
static void test_work_area_and_zoom_alignment(double scale) {
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    /* Deliberately pass slightly fractional visibleFrame bounds to verify
     * inward pixel alignment never bleeds into MenuBar or Dock. */
    FLRectPt visible = {0.25, fl_dock_reserve_pt() + 0.25, 1279.5,
                        800.0 - HM_MENUBAR_HEIGHT_PT - fl_dock_reserve_pt() - 0.5};

    FLRectPt wa = fl_work_area_pt(screen, visible, 1, scale);
    CHECK(wa.width > 800.0 && wa.height > 480.0,
          "scale=%.1f: work area must fit Atlas min size (got %.2fx%.2f)", scale, wa.width,
          wa.height);
    CHECK(wa.y >= fl_dock_reserve_pt(), "scale=%.1f: work area y=%.2f clears dock reserve %.2f",
          scale, wa.y, fl_dock_reserve_pt());
    CHECK(wa.y + wa.height <= screen.height - HM_MENUBAR_HEIGHT_PT + 1e-6,
          "scale=%.1f: work area top %.2f clears menubar %.2f", scale, wa.y + wa.height,
          screen.height - HM_MENUBAR_HEIGHT_PT);
    CHECK(is_pixel_aligned(wa.x, scale) && is_pixel_aligned(wa.y, scale) &&
              is_pixel_aligned(wa.width, scale) && is_pixel_aligned(wa.height, scale),
          "scale=%.1f: work area must sit on exact pixel grid", scale);

    FLRectPt zoomed =
        fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, scale);
    CHECK(is_pixel_aligned(zoomed.x, scale) && is_pixel_aligned(zoomed.y, scale) &&
              is_pixel_aligned(zoomed.width, scale) && is_pixel_aligned(zoomed.height, scale),
          "scale=%.1f: standard zoom frame must sit on exact pixel grid", scale);
    CHECK(zoomed.x >= wa.x && zoomed.y >= wa.y && zoomed.x + zoomed.width <= wa.x + wa.width &&
              zoomed.y + zoomed.height <= wa.y + wa.height,
          "scale=%.1f: standard zoom frame must stay strictly inside work area", scale);

    /* Idempotency: clamping an already-zoomed frame must produce zero delta. */
    FLRectPt reclamped = fl_clamp_frame_to_work_area(zoomed, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                     FL_MIN_WINDOW_HEIGHT_PT, scale);
    CHECK(fl_frame_needs_clamp(zoomed, reclamped, scale) == 0,
          "scale=%.1f: zoomed frame must be strictly idempotent under clamp", scale);

    /* Broken-input negative proof: sub-pixel drift (0.35pt) MUST be caught by
     * fl_frame_needs_clamp and snapped back onto the pixel grid. */
    FLRectPt drifted = zoomed;
    drifted.y += 0.35;
    FLRectPt snapped = fl_clamp_frame_to_work_area(drifted, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                   FL_MIN_WINDOW_HEIGHT_PT, scale);
    CHECK(fl_frame_needs_clamp(drifted, snapped, scale) == 1,
          "scale=%.1f: sub-pixel drifted frame must trigger fl_frame_needs_clamp", scale);
    CHECK(is_pixel_aligned(snapped.y, scale),
          "scale=%.1f: clamped drifted frame must snap back to pixel grid", scale);
}

/* --------------------------------------------------------------------------
 * Test 2: P2-LIVE-44 -- Production SkyLightServer CSD hit-test on zoomed
 *         Atlas window at 1x and 2x (sls_csd_control_hit &
 *         sls_hit_test_window_rect from CARenderServerCore.h)
 * -------------------------------------------------------------------------- */
static void test_production_csd_zoom_pill_hit_test(double scale) {
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt wa = fl_work_area_pt(screen, screen, 0, scale);
    FLRectPt zoomed =
        fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, scale);

    int32_t wx = 0, wy = 0, ww = 0, wh = 0;
    frame_pt_to_top_down_px(zoomed, screen.height, scale, &wx, &wy, &ww, &wh);
    int32_t tb_h = ca_scaled_titlebar_h((float)scale);

    /* Compute physical pixel center and corners of each CSD pill from HarmonyMetrics. */
    double pill_y_pt = (HM_CSD_TITLEBAR_HEIGHT_PT - HM_CSD_CONTROL_SIZE_PT) * 0.5;
    int32_t pill_size_px = hm_pt_to_px(HM_CSD_CONTROL_SIZE_PT, scale);

    const int expected_parts[3] = {WM_PART_CLOSE, WM_PART_MINIMIZE, WM_PART_ZOOM};
    for (int idx = 0; idx < 3; idx++) {
        double pill_x_pt =
            HM_CSD_CONTROL_INSET_PT + idx * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
        int32_t dx_left = hm_pt_to_px(pill_x_pt, scale);
        int32_t dy_top = hm_pt_to_px(pill_y_pt, scale);
        int32_t dx_mid = dx_left + pill_size_px / 2;
        int32_t dy_mid = dy_top + pill_size_px / 2;

        CHECK(sls_csd_control_hit(dx_mid, dy_mid, idx, scale) == 1,
              "scale=%.1f: sls_csd_control_hit center failed for pill %d", scale, idx);

        int part = -1;
        int hit = sls_hit_test_window_rect(wx + dx_mid, wy + dy_mid, wx, wy, ww, wh, 0, 0, 0, tb_h,
                                           scale, &part);
        CHECK(hit == 1 && part == expected_parts[idx],
              "scale=%.1f: pill %d center expected part=%d got hit=%d part=%d", scale, idx,
              expected_parts[idx], hit, part);

        /* Also verify top-left and bottom-right interior pixels of Zoom pill. */
        if (idx == 2) {
            int p_tl = -1, p_br = -1;
            int h_tl = sls_hit_test_window_rect(wx + dx_left, wy + dy_top, wx, wy, ww, wh, 0, 0, 0,
                                                tb_h, scale, &p_tl);
            int h_br = sls_hit_test_window_rect(wx + dx_left + pill_size_px - 1,
                                                wy + dy_top + pill_size_px - 1, wx, wy, ww, wh, 0,
                                                0, 0, tb_h, scale, &p_br);
            CHECK(h_tl == 1 && p_tl == WM_PART_ZOOM,
                  "scale=%.1f: zoom pill top-left must hit WM_PART_ZOOM (got %d)", scale, p_tl);
            CHECK(h_br == 1 && p_br == WM_PART_ZOOM,
                  "scale=%.1f: zoom pill bottom-right must hit WM_PART_ZOOM (got %d)", scale, p_br);
        }
    }

    /* Titlebar drag area right of the Zoom pill must hit WM_PART_TITLEBAR. */
    int32_t drag_x = wx + hm_pt_to_px(180.0, scale);
    int32_t drag_y = wy + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT * 0.5, scale);
    int drag_part = -1;
    int drag_hit =
        sls_hit_test_window_rect(drag_x, drag_y, wx, wy, ww, wh, 0, 0, 0, tb_h, scale, &drag_part);
    CHECK(drag_hit == 1 && drag_part == WM_PART_TITLEBAR,
          "scale=%.1f: titlebar drag zone expected WM_PART_TITLEBAR got hit=%d part=%d", scale,
          drag_hit, drag_part);

    /* Content area below CSD titlebar must hit WM_PART_CONTENT. */
    int32_t content_x = wx + hm_pt_to_px(80.0, scale);
    int32_t content_y = wy + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT + 40.0, scale);
    int content_part = -1;
    int content_hit = sls_hit_test_window_rect(content_x, content_y, wx, wy, ww, wh, 0, 0, 0, tb_h,
                                               scale, &content_part);
    CHECK(content_hit == 1 && content_part == WM_PART_CONTENT,
          "scale=%.1f: sidebar/content area expected WM_PART_CONTENT got hit=%d part=%d", scale,
          content_hit, content_part);

    /* Negative/broken-case proof for P2-LIVE-44: at 2x Retina, if SkyLightServer
     * mistakenly hit-tests with 1x scale (pre-fix bug), clicking the real 2x Zoom
     * pill center falls outside the 1x pill box and misclassifies as WM_PART_TITLEBAR
     * (triggering wm drag-start instead of un-zoom). */
    if (scale >= 2.0) {
        double zoom_x_pt =
            HM_CSD_CONTROL_INSET_PT + 2.0 * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
        int32_t zoom_cx_2x = wx + hm_pt_to_px(zoom_x_pt + HM_CSD_CONTROL_SIZE_PT * 0.5, scale);
        int32_t zoom_cy_2x = wy + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT * 0.5, scale);
        int broken_part = -1;
        int broken_hit = sls_hit_test_window_rect(zoom_cx_2x, zoom_cy_2x, wx, wy, ww, wh, 0, 0, 0,
                                                  CA_TITLEBAR_HEIGHT, 1.0, &broken_part);
        CHECK(broken_hit == 1 && broken_part != WM_PART_ZOOM,
              "scale=%.1f: negative proof failed (1x scale unexpectedly hit WM_PART_ZOOM)", scale);
    }
}

/* --------------------------------------------------------------------------
 * Test 3: P2-LIVE-31 -- Post-drag (+250,+80 pt) clamping & sidebar content
 *         hit-testing via production sls_hit_test_window_rect at 1x and 2x
 * -------------------------------------------------------------------------- */
static void test_post_drag_clamping_and_sidebar_hit_region(double scale) {
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt wa = fl_work_area_pt(screen, screen, 0, scale);

    /* Initial centered-ish Atlas window (960x600 pt), then dragged by +250, +80 pt
     * in top-down screen coordinates (+250 X, -80 AppKit Y). */
    FLRectPt initial = {80.0, 120.0, 960.0, 600.0};
    FLRectPt dragged = {initial.x + 250.0, initial.y - 80.0, initial.width, initial.height};
    FLRectPt clamped = fl_clamp_frame_to_work_area(dragged, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                   FL_MIN_WINDOW_HEIGHT_PT, scale);

    CHECK(clamped.x >= wa.x && clamped.x + clamped.width <= wa.x + wa.width,
          "scale=%.1f: post-drag X clamped inside work area (x=%.2f w=%.2f wa=[%.2f..%.2f])", scale,
          clamped.x, clamped.width, wa.x, wa.x + wa.width);
    CHECK(clamped.y >= wa.y && clamped.y + clamped.height <= wa.y + wa.height,
          "scale=%.1f: post-drag Y clamped inside work area (y=%.2f h=%.2f wa=[%.2f..%.2f])", scale,
          clamped.y, clamped.height, wa.y, wa.y + wa.height);
    CHECK(is_pixel_aligned(clamped.x, scale) && is_pixel_aligned(clamped.y, scale),
          "scale=%.1f: post-drag clamped origin must sit on pixel grid", scale);
    CHECK(fl_frame_needs_clamp(clamped,
                               fl_clamp_frame_to_work_area(clamped, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                           FL_MIN_WINDOW_HEIGHT_PT, scale),
                               scale) == 0,
          "scale=%.1f: post-drag clamped frame must be idempotent", scale);

    /* Verify that a click on the Favorites->Downloads sidebar row (row index 2:
     * Home=0, Desktop=1, Downloads=2) inside the post-drag window hits
     * WM_PART_CONTENT in production SkyLightServer hit-testing (never swallowed
     * by titlebar drag or resize border). */
    int32_t wx = 0, wy = 0, ww = 0, wh = 0;
    frame_pt_to_top_down_px(clamped, screen.height, scale, &wx, &wy, &ww, &wh);
    int32_t tb_h = ca_scaled_titlebar_h((float)scale);

    double downloads_y_pt = HM_CSD_TITLEBAR_HEIGHT_PT + FL_SIDEBAR_TOP_PAD_PT +
                            FL_SIDEBAR_HEADER_PITCH_PT + 2.0 * FL_SIDEBAR_ROW_PITCH_PT +
                            FL_SIDEBAR_ROW_HEIGHT_PT * 0.5;
    int32_t click_x = wx + hm_pt_to_px(80.0, scale);
    int32_t click_y = wy + hm_pt_to_px(downloads_y_pt, scale);
    int part = -1;
    int hit =
        sls_hit_test_window_rect(click_x, click_y, wx, wy, ww, wh, 0, 0, 0, tb_h, scale, &part);
    CHECK(hit == 1 && part == WM_PART_CONTENT,
          "scale=%.1f: post-drag Downloads row click must hit WM_PART_CONTENT (got hit=%d part=%d)",
          scale, hit, part);

    /* Negative proof: dragging far offscreen must clamp strictly back inside wa. */
    FLRectPt offscreen = {5000.0, -500.0, 960.0, 600.0};
    FLRectPt rescued = fl_clamp_frame_to_work_area(offscreen, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                   FL_MIN_WINDOW_HEIGHT_PT, scale);
    CHECK(fl_frame_needs_clamp(offscreen, rescued, scale) == 1,
          "scale=%.1f: offscreen drag must require clamping", scale);
    CHECK(rescued.x + rescued.width <= wa.x + wa.width && rescued.y >= wa.y,
          "scale=%.1f: rescued offscreen frame must sit inside work area", scale);
}

int main(void) {
    test_work_area_and_zoom_alignment(1.0);
    test_work_area_and_zoom_alignment(2.0);
    test_production_csd_zoom_pill_hit_test(1.0);
    test_production_csd_zoom_pill_hit_test(2.0);
    test_post_drag_clamping_and_sidebar_hit_region(1.0);
    test_post_drag_clamping_and_sidebar_hit_region(2.0);

    if (g_fails == 0) {
        printf("PASS: p2_live31_44_atlas_geometry_test (all 1x/2x production geometry & CSD "
               "hit-test checks)\n");
        return 0;
    }
    fprintf(stderr, "FAIL: p2_live31_44_atlas_geometry_test (%d failures)\n", g_fails);
    return 1;
}
