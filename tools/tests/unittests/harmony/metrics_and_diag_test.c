/* SPDX-License-Identifier: MPL-2.0 */
/*
 * metrics_and_diag_test.c -- Host ASan/UBSan unit test for HarmonyMetrics.h and EdenDiag.h.
 *
 * Verifies resolution/HiDPI scaling invariants across 1024x768@1x, 1280x800@1x,
 * 1920x1080@1x, 2560x1600@2x, and 3840x2160@2x plus degenerate inputs.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "eden/EdenDiag.h"
#include "eden/HarmonyMetrics.h"

EDEN_STATIC_ASSERT(sizeof(HarmonyRectPt) == 4 * sizeof(double), "HarmonyRectPt must be 4 doubles");

static void check_display_mode(int32_t w_px, int32_t h_px, double scale) {
    double s = hm_clamp_scale(scale);
    double w_pt = hm_px_to_pt((double)w_px, s);
    double h_pt = hm_px_to_pt((double)h_px, s);
    double dock_icon = hm_dock_icon_size_pt(w_pt, 12);
    double dock_reserve = dock_icon + 2.0 * HM_DOCK_PADDING_PT + HM_DOCK_BOTTOM_MARGIN_PT;

    EDEN_ASSERT_MSG(w_pt > 0.0 && h_pt > 0.0, "logical point dimensions must be positive");
    EDEN_ASSERT_MSG(dock_icon >= HM_DOCK_ICON_MIN_PT && dock_icon <= HM_DOCK_ICON_MAX_PT,
                    "dock icon size within bounds");

    HarmonyRectPt work = hm_work_area_pt(w_pt, h_pt, dock_reserve);
    EDEN_ASSERT_MSG(work.x >= 0.0 && work.y >= HM_MENUBAR_HEIGHT_PT, "work area clears menubar");
    EDEN_ASSERT_MSG(work.width > 0.0 && work.width <= w_pt + 1e-6, "work area width in bounds");
    EDEN_ASSERT_MSG(work.height > 0.0 && (work.y + work.height) <= h_pt + 1e-6,
                    "work area clears dock and fits display");

    /* Point -> pixel -> point roundtrip for aligned coordinates must be exact */
    double aligned = hm_pixel_align(17.3, s);
    int32_t px = hm_pt_to_px(aligned, s);
    double rt = hm_px_to_pt((double)px, s);
    EDEN_ASSERT_MSG(fabs(rt - aligned) < 1e-6, "aligned pt->px->pt roundtrip must be exact");

    printf("CHECK mode_%dx%d_%.0fx: ok work=%.1fx%.1f dock_icon=%.1f\n", w_px, h_px, s, work.width,
           work.height, dock_icon);
}

int main(void) {
    /* Standard multi-resolution & HiDPI test matrix (P0-LIVE-11) */
    check_display_mode(1024, 768, 1.0);
    check_display_mode(1280, 800, 1.0);
    check_display_mode(1920, 1080, 1.0);
    check_display_mode(2560, 1600, 2.0);
    check_display_mode(3840, 2160, 2.0);

    /* Default scale heuristics */
    EDEN_ASSERT(fabs(hm_default_scale_for_pixels(1280, 800) - 1.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_default_scale_for_pixels(1920, 1080) - 1.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_default_scale_for_pixels(2560, 1600) - 2.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_default_scale_for_pixels(3840, 2160) - 2.0) < 1e-6);

    /* Degenerate / clamped scale values must never divide by zero or go negative */
    EDEN_ASSERT(fabs(hm_clamp_scale(0.0) - 1.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_clamp_scale(-2.0) - 1.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_clamp_scale(NAN) - 1.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_clamp_scale(10.0) - 4.0) < 1e-6);

    /* Narrow display with many dock icons clamps safely to HM_DOCK_ICON_MIN_PT */
    EDEN_ASSERT(fabs(hm_dock_icon_size_pt(800.0, 40) - HM_DOCK_ICON_MIN_PT) < 1e-6);

    /* Typography constants sanity */
    EDEN_ASSERT(HM_FONT_BODY_PT >= 12.0 && HM_FONT_MENUBAR_PT >= 12.0);
    EDEN_ASSERT(HM_MIN_HIT_TARGET_PT >= 20.0);

    /* Theme-aware height and corner-radius helpers (Modern vs Classic) */
    EDEN_ASSERT(fabs(hm_menubar_height_pt(HM_THEME_FAMILY_MODERN) - 26.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_menubar_height_pt(HM_THEME_FAMILY_CLASSIC) - 24.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_titlebar_height_pt(HM_THEME_FAMILY_MODERN) - 28.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_titlebar_height_pt(HM_THEME_FAMILY_CLASSIC) - 24.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_popover_corner_radius_pt(HM_THEME_FAMILY_MODERN) - 12.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_popover_corner_radius_pt(HM_THEME_FAMILY_CLASSIC) - 6.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_menu_corner_radius_pt(HM_THEME_FAMILY_MODERN) - 10.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_menu_corner_radius_pt(HM_THEME_FAMILY_CLASSIC) - 5.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_dock_corner_radius_pt(HM_THEME_FAMILY_MODERN) - 16.0) < 1e-6);
    EDEN_ASSERT(fabs(hm_dock_corner_radius_pt(HM_THEME_FAMILY_CLASSIC) - 6.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_DOCK, HM_THEME_FAMILY_MODERN) -
             16.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_POPOVER, HM_THEME_FAMILY_MODERN) -
             12.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_MENU, HM_THEME_FAMILY_MODERN) -
             10.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_TOOLTIP, HM_THEME_FAMILY_MODERN) -
             8.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_TOOLTIP, HM_THEME_FAMILY_CLASSIC) -
             4.0) < 1e-6);
    EDEN_ASSERT(
        fabs(hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_STACK, HM_THEME_FAMILY_CLASSIC) -
             6.0) < 1e-6);

    /* Canonical macOS window levels ordering */
    EDEN_ASSERT(HM_WIN_LEVEL_NORMAL == 0);
    EDEN_ASSERT(HM_WIN_LEVEL_FLOATING == 3);
    EDEN_ASSERT(HM_WIN_LEVEL_MODAL == 8);
    EDEN_ASSERT(HM_WIN_LEVEL_DOCK == 20);
    EDEN_ASSERT(HM_WIN_LEVEL_MAIN_MENU == 24);
    EDEN_ASSERT(HM_WIN_LEVEL_STATUS == 25);
    EDEN_ASSERT(HM_WIN_LEVEL_POPUP_MENU == 101);
    EDEN_STATIC_ASSERT(HM_WIN_LEVEL_SHIELD == 2147483629,
                       "HM_WIN_LEVEL_SHIELD must match CA_SHIELDING_WINDOW_LEVEL");
    EDEN_ASSERT(HM_WIN_LEVEL_SHIELD == 2147483629);
    EDEN_ASSERT(
        HM_WIN_LEVEL_NORMAL < HM_WIN_LEVEL_FLOATING && HM_WIN_LEVEL_FLOATING < HM_WIN_LEVEL_MODAL &&
        HM_WIN_LEVEL_MODAL < HM_WIN_LEVEL_DOCK && HM_WIN_LEVEL_DOCK < HM_WIN_LEVEL_MAIN_MENU &&
        HM_WIN_LEVEL_MAIN_MENU < HM_WIN_LEVEL_STATUS &&
        HM_WIN_LEVEL_STATUS < HM_WIN_LEVEL_POPUP_MENU &&
        HM_WIN_LEVEL_POPUP_MENU < HM_WIN_LEVEL_SHIELD);

    EDEN_LOG_INFO("HARMONY", "metrics_and_diag_test passed across all 5 display modes");
    return 0;
}
