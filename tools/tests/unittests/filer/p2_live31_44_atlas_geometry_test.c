/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live31_44_atlas_geometry_test.c -- Host macOS ASan/UBSan unit test for:
 *   - P2-LIVE-44: Atlas zoomed work-area pixel alignment, CSD Zoom-pill hitbox
 *                 matching HarmonyMetrics.h at 1x & 2x, and windowDidResize:
 *                 clamp/redraw invariant.
 *   - P2-LIVE-31: Post-drag (+250,+80) sidebar row hit-testing (including the
 *                 2pt inter-row pitch band) at 1x & 2x.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/Filer/FLWindowGeometry.h"

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(int cond, const char *name, const char *detail) {
    g_checks++;
    if (cond) {
        printf("PASS [%02d] %s (%s)\n", g_checks, name, detail);
    } else {
        g_fails++;
        printf("FAIL [%02d] %s (%s)\n", g_checks, name, detail);
    }
}

static int is_pixel_aligned(double val_pt, double scale) {
    double px = val_pt * scale;
    return fabs(px - round(px)) < 1e-6;
}

/* Pre-fix buggy helpers used to prove pre-fix failure mode before fix. */
static int prefix_frame_needs_clamp(FLRectPt cur, FLRectPt clamped) {
    return (fabs(cur.x - clamped.x) > 0.5 || fabs(cur.y - clamped.y) > 0.5 ||
            fabs(cur.width - clamped.width) > 0.5 || fabs(cur.height - clamped.height) > 0.5)
               ? 1
               : 0;
}

static int prefix_sidebar_hit_test_strict(double x_pt, double y_pt, double sidebar_w_pt,
                                          int fav_count) {
    if (x_pt < 0.0 || x_pt >= sidebar_w_pt) {
        return -1;
    }
    double fav_top = FL_SIDEBAR_TOP_PAD_PT + FL_SIDEBAR_HEADER_PITCH_PT;
    for (int i = 0; i < fav_count; i++) {
        double ry = fav_top + (double)i * FL_SIDEBAR_ROW_PITCH_PT;
        /* Pre-fix: row frame was 28pt tall inside a 30pt pitch -> 2pt dead gap. */
        if (y_pt >= ry && y_pt < ry + FL_SIDEBAR_ROW_HEIGHT_PT) {
            return i;
        }
    }
    return -1;
}

static void test_work_area_and_zoom_scales(void) {
    const double scales[2] = {1.0, 2.0};
    for (int si = 0; si < 2; si++) {
        double s = scales[si];
        FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
        /* Fractional visibleFrame simulates non-pixel-aligned screen metrics. */
        FLRectPt visible = {0.3, 88.3, 1279.4, 683.4};
        FLRectPt wa = fl_work_area_pt(screen, visible, 1, s);

        int aligned = is_pixel_aligned(wa.x, s) && is_pixel_aligned(wa.y, s) &&
                      is_pixel_aligned(wa.width, s) && is_pixel_aligned(wa.height, s);
        int below_menubar = (wa.y + wa.height) <= (screen.height - HM_MENUBAR_HEIGHT_PT + 1e-6);
        int above_dock = wa.y >= fl_dock_reserve_pt() - 1e-6;
        char buf[160];
        snprintf(buf, sizeof(buf), "scale=%.0fx wa=(%.2f,%.2f,%.2f,%.2f)", s, wa.x, wa.y, wa.width,
                 wa.height);
        check_cond(aligned && below_menubar && above_dock, "work_area_pixel_aligned", buf);

        FLRectPt zoomed =
            fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, s);
        FLRectPt reclamped = fl_clamp_frame_to_work_area(zoomed, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                         FL_MIN_WINDOW_HEIGHT_PT, s);
        int zoom_aligned = is_pixel_aligned(zoomed.x, s) && is_pixel_aligned(zoomed.y, s) &&
                           is_pixel_aligned(zoomed.width, s) && is_pixel_aligned(zoomed.height, s);
        int idempotent = (fl_frame_needs_clamp(zoomed, reclamped, s) == 0);
        snprintf(buf, sizeof(buf), "scale=%.0fx zoom=(%.2f,%.2f,%.2f,%.2f) idemp=%d", s, zoomed.x,
                 zoomed.y, zoomed.width, zoomed.height, idempotent);
        check_cond(zoom_aligned && idempotent, "zoom_frame_aligned_and_idempotent", buf);
    }
}

static void test_csd_zoom_pill_hitbox(void) {
    const double scales[2] = {1.0, 2.0};
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt visible = {0.0, 0.0, 0.0, 0.0};

    for (int si = 0; si < 2; si++) {
        double s = scales[si];
        FLRectPt wa = fl_work_area_pt(screen, visible, 0, s);
        FLRectPt zoomed =
            fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, s);

        FLRectPx close_r = fl_csd_control_rect_px(zoomed, screen.height, s, FL_CSD_CTRL_CLOSE);
        FLRectPx min_r = fl_csd_control_rect_px(zoomed, screen.height, s, FL_CSD_CTRL_MINIMIZE);
        FLRectPx zoom_r = fl_csd_control_rect_px(zoomed, screen.height, s, FL_CSD_CTRL_ZOOM);

        int32_t cx = close_r.x + close_r.width / 2;
        int32_t cy = close_r.y + close_r.height / 2;
        int32_t mx = min_r.x + min_r.width / 2;
        int32_t my = min_r.y + min_r.height / 2;
        int32_t zx = zoom_r.x + zoom_r.width / 2;
        int32_t zy = zoom_r.y + zoom_r.height / 2;

        FLCSDHitRegion h_close = fl_csd_hit_test_px(zoomed, screen.height, s, cx, cy);
        FLCSDHitRegion h_min = fl_csd_hit_test_px(zoomed, screen.height, s, mx, my);
        FLCSDHitRegion h_zoom = fl_csd_hit_test_px(zoomed, screen.height, s, zx, zy);
        FLCSDHitRegion h_zoom_tl = fl_csd_hit_test_px(zoomed, screen.height, s, zoom_r.x, zoom_r.y);
        FLCSDHitRegion h_zoom_br = fl_csd_hit_test_px(
            zoomed, screen.height, s, zoom_r.x + zoom_r.width - 1, zoom_r.y + zoom_r.height - 1);
        FLCSDHitRegion h_drag = fl_csd_hit_test_px(
            zoomed, screen.height, s, zoom_r.x + zoom_r.width + hm_pt_to_px(24.0, s), zy);
        FLCSDHitRegion h_content =
            fl_csd_hit_test_px(zoomed, screen.height, s, zx,
                               fl_window_top_down_px(zoomed, screen.height, s).y +
                                   hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT + 10.0, s));

        char buf[160];
        snprintf(buf, sizeof(buf), "scale=%.0fx zoom_center=(%d,%d) zoom_px=(%d,%d,%dx%d)", s, zx,
                 zy, zoom_r.x, zoom_r.y, zoom_r.width, zoom_r.height);
        check_cond(h_close == FL_CSD_HIT_CLOSE && h_min == FL_CSD_HIT_MINIMIZE &&
                       h_zoom == FL_CSD_HIT_ZOOM && h_zoom_tl == FL_CSD_HIT_ZOOM &&
                       h_zoom_br == FL_CSD_HIT_ZOOM && h_drag == FL_CSD_HIT_TITLEBAR_DRAG &&
                       h_content == FL_CSD_HIT_CONTENT,
                   "csd_zoom_pill_and_titlebar_hitboxes", buf);
    }
}

static void test_resize_clamp_2x_drift(void) {
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt zero = {0.0, 0.0, 0.0, 0.0};
    double s = 2.0;
    FLRectPt wa = fl_work_area_pt(screen, zero, 0, s);
    FLRectPt zoomed =
        fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, s);

    /* Simulate a 0.35pt (0.7px at 2x) sub-point drift after resize. */
    FLRectPt drifted = zoomed;
    drifted.x += 0.35;
    FLRectPt clamped = fl_clamp_frame_to_work_area(drifted, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                   FL_MIN_WINDOW_HEIGHT_PT, s);

    int prefix_detected = prefix_frame_needs_clamp(drifted, clamped);
    int postfix_detected = fl_frame_needs_clamp(drifted, clamped, s);
    char buf[160];
    snprintf(buf, sizeof(buf), "drift=0.35pt@2x prefix_caught=%d postfix_caught=%d",
             prefix_detected, postfix_detected);
    check_cond(prefix_detected == 0 && postfix_detected == 1, "resize_2x_subpoint_clamp_detection",
               buf);
}

static void test_post_drag_sidebar_hit_testing(void) {
    const double scales[2] = {1.0, 2.0};
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt pre_drag = {160.0, 118.0, 960.0, 584.0};
    /* +250pt right, +80pt down in top-down screen coords => y -= 80pt in AppKit bottom-left. */
    FLRectPt post_drag = {pre_drag.x + 250.0, pre_drag.y - 80.0, pre_drag.width, pre_drag.height};
    const double sidebar_w = 212.0;
    const int fav_count = 5; /* Applications, Desktop, Documents, Downloads, Home */
    const int loc_count = 2; /* EdenOS, Trash */
    const int downloads_row = 3;

    for (int si = 0; si < 2; si++) {
        double s = scales[si];
        FLRectPx win_px = fl_window_top_down_px(post_drag, screen.height, s);
        FLRectPt dl_rect = fl_sidebar_row_rect_pt(0, downloads_row, fav_count, sidebar_w);

        /* 1. Click center of Downloads row after +250,+80 drag. */
        int32_t click_x_px = win_px.x + hm_pt_to_px(80.0, s);
        int32_t click_y_px =
            win_px.y + hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT + dl_rect.y + dl_rect.height * 0.5, s);

        double sb_x = 0.0;
        double sb_y = 0.0;
        int in_sb = fl_screen_px_to_sidebar_flipped_pt(post_drag, screen.height, s, click_x_px,
                                                       click_y_px, &sb_x, &sb_y);
        int sec = -1;
        int row = -1;
        int hit =
            fl_sidebar_hit_test_flipped_pt(sb_x, sb_y, sidebar_w, fav_count, loc_count, &sec, &row);
        char buf[160];
        snprintf(buf, sizeof(buf), "scale=%.0fx click=(%d,%d) sb=(%.1f,%.1f) sec=%d row=%d", s,
                 click_x_px, click_y_px, sb_x, sb_y, sec, row);
        check_cond(in_sb == 1 && hit == 1 && sec == 0 && row == downloads_row,
                   "post_drag_downloads_first_click", buf);

        /* 2. Click in the 2pt inter-row pitch margin (y = row.y + 29.0):
         *    pre-fix strict height=28.0 dropped it; post-fix pitch hit-test catches it. */
        double gap_y = dl_rect.y + FL_SIDEBAR_ROW_HEIGHT_PT + 1.0;
        int prefix_gap_row = prefix_sidebar_hit_test_strict(80.0, gap_y, sidebar_w, fav_count);
        int gap_sec = -1;
        int gap_row = -1;
        int postfix_gap_hit = fl_sidebar_hit_test_flipped_pt(80.0, gap_y, sidebar_w, fav_count,
                                                             loc_count, &gap_sec, &gap_row);
        snprintf(buf, sizeof(buf), "scale=%.0fx gap_y=%.1f prefix=%d postfix=%d(row=%d)", s, gap_y,
                 prefix_gap_row, postfix_gap_hit, gap_row);
        check_cond(prefix_gap_row == -1 && postfix_gap_hit == 1 && gap_sec == 0 &&
                       gap_row == downloads_row,
                   "sidebar_pitch_gap_first_click", buf);

        /* 3. Locations section row 0 (EdenOS) also resolves accurately post-drag. */
        FLRectPt loc_rect = fl_sidebar_row_rect_pt(1, 0, fav_count, sidebar_w);
        int loc_sec = -1;
        int loc_row = -1;
        int loc_hit =
            fl_sidebar_hit_test_flipped_pt(80.0, loc_rect.y + loc_rect.height * 0.5, sidebar_w,
                                           fav_count, loc_count, &loc_sec, &loc_row);
        snprintf(buf, sizeof(buf), "scale=%.0fx loc_y=%.1f sec=%d row=%d", s, loc_rect.y, loc_sec,
                 loc_row);
        check_cond(loc_hit == 1 && loc_sec == 1 && loc_row == 0, "post_drag_locations_row_hit",
                   buf);
    }
}

/* Optional pre-fix verification mode: fails deliberately on pre-fix logic to
 * record pre-fix failure evidence before applying the fix. */
static int run_prefix_failure_demo(void) {
    FLRectPt screen = {0.0, 0.0, 1280.0, 800.0};
    FLRectPt zero = {0.0, 0.0, 0.0, 0.0};
    FLRectPt wa = fl_work_area_pt(screen, zero, 0, 2.0);
    FLRectPt zoomed =
        fl_standard_zoom_frame(wa, FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT, 2.0);
    FLRectPt drifted = zoomed;
    drifted.x += 0.35;
    FLRectPt clamped = fl_clamp_frame_to_work_area(drifted, wa, FL_MIN_WINDOW_WIDTH_PT,
                                                   FL_MIN_WINDOW_HEIGHT_PT, 2.0);

    int fails = 0;
    if (!prefix_frame_needs_clamp(drifted, clamped)) {
        printf("PRE-FIX FAIL [P2-LIVE-44]: 0.35pt@2x drift missed by >0.5pt clamp tolerance\n");
        fails++;
    }
    FLRectPt dl_rect = fl_sidebar_row_rect_pt(0, 3, 5, 212.0);
    double gap_y = dl_rect.y + FL_SIDEBAR_ROW_HEIGHT_PT + 1.0;
    if (prefix_sidebar_hit_test_strict(80.0, gap_y, 212.0, 5) != 3) {
        printf("PRE-FIX FAIL [P2-LIVE-31]: Downloads 2pt pitch-band click (y=%.1f) dropped\n",
               gap_y);
        fails++;
    }
    printf("PRE-FIX SUMMARY: FAILS=%d (expected >0)\n", fails);
    return (fails > 0) ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--prefix-fail-check") == 0) {
        return run_prefix_failure_demo();
    }

    test_work_area_and_zoom_scales();
    test_csd_zoom_pill_hitbox();
    test_resize_clamp_2x_drift();
    test_post_drag_sidebar_hit_testing();

    printf("P2-LIVE-31-44-ATLAS-GEOMETRY: checks=%d FAILS=%d\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
