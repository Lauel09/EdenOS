/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HarmonyMetrics.h -- Canonical resolution-independent & HiDPI layout contract
 * for Harmony Shell, WindowServer, Dock, MenuBar, AppKit, and all Harmony apps.
 *
 * Rules:
 *   1. All layout geometry is expressed in logical POINTS (CGFloat / double).
 *   2. Never hardcode raw pixel sizes or assume 1x / 2x scale.
 *   3. Convert points <-> backing pixels ONLY via hm_pt_to_px() / hm_px_to_pt()
 *      using the active display/window backingScaleFactor (clamped to [1.0, 4.0]).
 *   4. All interactive targets MUST meet or exceed HM_MIN_HIT_TARGET_PT.
 */

#ifndef EDEN_HARMONY_METRICS_H
#define EDEN_HARMONY_METRICS_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 1. Canonical Shell & Chrome Metrics (Logical Points)
 * ========================================================================== */

#define HM_MENUBAR_HEIGHT_PT 26.0
#define HM_MENUBAR_HEIGHT_CLASSIC_PT 24.0
#define HM_TITLEBAR_HEIGHT_PT 28.0
#define HM_TITLEBAR_HEIGHT_CLASSIC_PT 24.0
#define HM_TOOLBAR_HEIGHT_PT 38.0
/* App-drawn (CSD) window chrome: NSThemeFrame draws it, SkyLightServer hit-tests it. */
#define HM_CSD_TITLEBAR_HEIGHT_PT 28.0
#define HM_CSD_CONTROL_SIZE_PT 16.0
#define HM_CSD_CONTROL_INSET_PT 10.0
#define HM_CSD_CONTROL_GAP_PT 8.0
#define HM_DOCK_ICON_DEFAULT_PT 48.0
#define HM_DOCK_ICON_MIN_PT 32.0
#define HM_DOCK_ICON_MAX_PT 72.0
#define HM_DOCK_PADDING_PT 6.0
#define HM_DOCK_BOTTOM_MARGIN_PT 6.0
#define HM_CORNER_RADIUS_WINDOW_PT 10.0
#define HM_CORNER_RADIUS_CONTROL_PT 6.0
#define HM_MIN_HIT_TARGET_PT 22.0
#define HM_SPACING_XS_PT 4.0
#define HM_SPACING_SM_PT 8.0
#define HM_SPACING_MD_PT 12.0
#define HM_SPACING_LG_PT 16.0
#define HM_SPACING_XL_PT 24.0

/* Theme family discriminators (matches SL_HARMONY_THEME_* and CUIHarmonyThemeFamily*) */
#define HM_THEME_FAMILY_MODERN 0u
#define HM_THEME_FAMILY_CLASSIC 1u

/* Shell surface kinds for hm_shell_surface_corner_radius_pt() */
#define HM_SHELL_SURFACE_DOCK 0u
#define HM_SHELL_SURFACE_POPOVER 1u
#define HM_SHELL_SURFACE_MENU 2u
#define HM_SHELL_SURFACE_TOOLTIP 3u
#define HM_SHELL_SURFACE_STACK 4u

/* Canonical macOS-aligned window levels */
#define HM_WIN_LEVEL_NORMAL 0
#define HM_WIN_LEVEL_FLOATING 3
#define HM_WIN_LEVEL_MODAL 8
#define HM_WIN_LEVEL_DOCK 20
#define HM_WIN_LEVEL_MAIN_MENU 24
#define HM_WIN_LEVEL_STATUS 25
#define HM_WIN_LEVEL_POPUP_MENU 101
#define HM_WIN_LEVEL_SHIELD                                                                        \
    2147483629 /* matches CA_SHIELDING_WINDOW_LEVEL / kCGShieldingWindowLevel */

/* Window shadow model (macOS sent values, logical points). */
#define HM_SHADOW_STDEV_ACTIVE_PT 20.0
#define HM_SHADOW_STDEV_INACTIVE_PT 12.0
#define HM_SHADOW_STDEV_BORDERLESS_PT 8.0
#define HM_SHADOW_DENSITY_ACTIVE 0.70
#define HM_SHADOW_DENSITY_INACTIVE 0.45
#define HM_SHADOW_DENSITY_BORDERLESS 0.30
#define HM_SHADOW_OFFSET_ACTIVE_PT 18.0
#define HM_SHADOW_OFFSET_INACTIVE_PT 8.0
#define HM_SHADOW_OFFSET_BORDERLESS_PT 4.0
#define HM_SHADOW_RIM_DENSITY_ACTIVE 0.95
#define HM_SHADOW_RIM_DENSITY_INACTIVE 0.85
#define HM_SHADOW_RIM_DENSITY_BORDERLESS 0.85
#define HM_SHADOW_RIM_RADIUS_ACTIVE_PT 2.0
#define HM_SHADOW_RIM_RADIUS_INACTIVE_PT 2.0
#define HM_SHADOW_RIM_RADIUS_BORDERLESS_PT 2.0
#define HM_SHADOW_INNER_RIM_DENSITY_ACTIVE 0.20
#define HM_SHADOW_INNER_RIM_DENSITY_INACTIVE 0.18
#define HM_SHADOW_INNER_RIM_DENSITY_BORDERLESS 0.20
#define HM_SHADOW_INNER_RIM_RADIUS_ACTIVE_PT 3.0
#define HM_SHADOW_INNER_RIM_RADIUS_INACTIVE_PT 3.0
#define HM_SHADOW_INNER_RIM_RADIUS_BORDERLESS_PT 3.0
#define HM_SHADOW_RADIUS_SCALE 1.0
#define HM_SHADOW_MAX_STDEV 128.0

/* ==========================================================================
 * 2. Semantic Typography Scale (Logical Points)
 * ========================================================================== */

#define HM_FONT_CAPTION_PT 11.0
#define HM_FONT_BODY_PT 13.0
#define HM_FONT_SUBHEAD_PT 14.0
#define HM_FONT_HEADLINE_PT 15.0
#define HM_FONT_TITLE3_PT 17.0
#define HM_FONT_TITLE2_PT 20.0
#define HM_FONT_TITLE1_PT 24.0
#define HM_FONT_LARGE_TITLE_PT 28.0
#define HM_FONT_MENUBAR_PT 13.0
#define HM_FONT_MONO_PT 12.0

/* ==========================================================================
 * 3. Canonical Harmony Brand Palette (sRGB 0xRRGGBB)
 * ========================================================================== */

#define HM_COLOR_EMERALD_HEX 0x1F7A63u
#define HM_COLOR_JADE_HEX 0x34B391u
#define HM_COLOR_AMBER_HEX 0xC88A2Eu
#define HM_COLOR_INDIGO_HEX 0x4A6FA5u
#define HM_COLOR_CORAL_HEX 0xC94A4Au
#define HM_COLOR_LIGHT_BG_HEX 0xF6F5F1u
#define HM_COLOR_DARK_BG_HEX 0x141716u

/* ==========================================================================
 * 3b. System Settings Grid (Harmony Settings; draw + hit-test share these)
 * ========================================================================== */

/* Shared grid & page window width: opening a page changes only the height. */
#define HM_SS_WIN_WIDTH_PT 640.0
/* Toolbar row 2 of the unified two-row header (navigation + search). */
#define HM_SS_TOOLBAR_H_PT 44.0
#define HM_SS_SEARCH_W_PT 240.0
#define HM_SS_SEARCH_H_PT 26.0
#define HM_SS_NAV_BTN_PT 28.0
#define HM_SS_NAV_GAP_PT 8.0
#define HM_SS_SHOW_ALL_W_PT 74.0
/* Optional in-page tab strip (pages whose content exceeds the fit budget). */
#define HM_SS_TAB_STRIP_H_PT 34.0
/* Grid: four bands (group names kept for accessibility, no visible label),
   8 equal 75pt columns (20 + 8*75 + 20 = 640), alternating tints + hairlines. */
#define HM_SS_GRID_BANDS_N 4
#define HM_SS_GRID_COLS_N 8
#define HM_SS_GRID_BAND_H_PT 112.0
#define HM_SS_GRID_HAIRLINE_PT 1.0
#define HM_SS_GROUP_LABEL_H_PT 0.0
#define HM_SS_CONTENT_X_PT 20.0
#define HM_SS_GRID_COL_W_PT 75.0
#define HM_SS_TILE_W_PT 75.0
#define HM_SS_TILE_H_PT 112.0
#define HM_SS_TILE_GAP_X_PT 0.0
#define HM_SS_TILE_ICON_PT 56.0
#define HM_SS_TILE_ICON_TOP_PT 12.0
#define HM_SS_TILE_TITLE_H_PT 30.0
#define HM_SS_TILE_TITLE_LINE_H_PT 13.0
/* Page body padding around pane cards. */
#define HM_SS_PAGE_PAD_BOTTOM_PT 24.0
#define HM_SS_FOCUS_RING_PT 2.0

static inline double hm_ss_grid_content_h_pt(void) {
    return HM_SS_TOOLBAR_H_PT + (double)HM_SS_GRID_BANDS_N * HM_SS_GRID_BAND_H_PT +
           (double)(HM_SS_GRID_BANDS_N - 1) * HM_SS_GRID_HAIRLINE_PT;
}

static inline double hm_ss_page_content_h_pt(double pane_h, double tab_strip_h) {
    return HM_SS_TOOLBAR_H_PT + tab_strip_h + pane_h + HM_SS_PAGE_PAD_BOTTOM_PT;
}

static inline double hm_ss_tile_x_pt(unsigned column) {
    return HM_SS_CONTENT_X_PT + (double)column * HM_SS_GRID_COL_W_PT;
}

static inline double hm_ss_band_y_pt(unsigned band) {
    return (double)band * (HM_SS_GRID_BAND_H_PT + HM_SS_GRID_HAIRLINE_PT);
}

static inline double hm_ss_tile_y_pt(unsigned band) {
    return hm_ss_band_y_pt(band);
}

static inline double hm_ss_tile_label_y_pt(unsigned band) {
    return hm_ss_tile_y_pt(band) + HM_SS_TILE_ICON_TOP_PT + HM_SS_TILE_ICON_PT + 4.0;
}

/* ==========================================================================
 * 4. Backing Scale Factor & Pixel Conversion Helpers
 * ========================================================================== */

static inline double hm_clamp_scale(double scale) {
    if (!isfinite(scale) || scale < 1.0) {
        return 1.0;
    }
    if (scale > 4.0) {
        return 4.0;
    }
    return scale;
}

/* Convert logical points to integer backing pixels (rounded to nearest pixel). */
static inline int32_t hm_pt_to_px(double pt, double scale) {
    double s = hm_clamp_scale(scale);
    return (int32_t)llround(pt * s);
}

/* Convert backing pixels to logical points. */
static inline double hm_px_to_pt(double px, double scale) {
    double s = hm_clamp_scale(scale);
    return px / s;
}

/* Align a logical point coordinate onto the physical pixel grid to prevent blur. */
static inline double hm_pixel_align(double pt, double scale) {
    double s = hm_clamp_scale(scale);
    return floor(pt * s + 0.5) / s;
}

/* Choose a sane default backing scale from physical framebuffer size when
 * no explicit HiDPI mode was requested by the display/compositor. */
static inline double hm_default_scale_for_pixels(int32_t width_px, int32_t height_px) {
    if (width_px >= 2560 && height_px >= 1440) {
        return 2.0;
    }
    return 1.0;
}

/* Compute safe desktop work area (in logical points) excluding MenuBar and Dock. */
typedef struct {
    double x;
    double y;
    double width;
    double height;
} HarmonyRectPt;

static inline HarmonyRectPt hm_work_area_pt(double screen_w_pt, double screen_h_pt,
                                            double dock_reserved_bottom_pt) {
    HarmonyRectPt r;
    double top = HM_MENUBAR_HEIGHT_PT;
    double bottom = dock_reserved_bottom_pt > 0.0 ? dock_reserved_bottom_pt : 0.0;
    r.x = 0.0;
    r.y = top;
    r.width = screen_w_pt > 0.0 ? screen_w_pt : 0.0;
    r.height = (screen_h_pt - top - bottom) > 0.0 ? (screen_h_pt - top - bottom) : 0.0;
    return r;
}

/* Compute responsive Dock icon size so the Dock never overflows narrow displays. */
static inline double hm_dock_icon_size_pt(double screen_w_pt, size_t item_count) {
    if (item_count == 0 || screen_w_pt <= 0.0) {
        return HM_DOCK_ICON_DEFAULT_PT;
    }
    double max_dock_w = screen_w_pt * 0.85;
    double avail_per_item =
        (max_dock_w - 2.0 * HM_DOCK_PADDING_PT) / (double)item_count - HM_SPACING_SM_PT;
    if (avail_per_item >= HM_DOCK_ICON_DEFAULT_PT) {
        return HM_DOCK_ICON_DEFAULT_PT;
    }
    if (avail_per_item < HM_DOCK_ICON_MIN_PT) {
        return HM_DOCK_ICON_MIN_PT;
    }
    return floor(avail_per_item);
}

static inline double hm_menubar_height_pt(uint32_t theme_family) {
    return (theme_family == HM_THEME_FAMILY_CLASSIC) ? HM_MENUBAR_HEIGHT_CLASSIC_PT
                                                     : HM_MENUBAR_HEIGHT_PT;
}

static inline double hm_titlebar_height_pt(uint32_t theme_family) {
    return (theme_family == HM_THEME_FAMILY_CLASSIC) ? HM_TITLEBAR_HEIGHT_CLASSIC_PT
                                                     : HM_TITLEBAR_HEIGHT_PT;
}

static inline double hm_popover_corner_radius_pt(uint32_t theme_family) {
    return (theme_family == HM_THEME_FAMILY_CLASSIC) ? 6.0 : 12.0;
}

static inline double hm_menu_corner_radius_pt(uint32_t theme_family) {
    return (theme_family == HM_THEME_FAMILY_CLASSIC) ? 5.0 : 10.0;
}

static inline double hm_dock_corner_radius_pt(uint32_t theme_family) {
    return (theme_family == HM_THEME_FAMILY_CLASSIC) ? 6.0 : 16.0;
}

static inline double hm_shell_surface_corner_radius_pt(uint32_t kind, uint32_t theme_family) {
    switch (kind) {
    case HM_SHELL_SURFACE_DOCK:
        return hm_dock_corner_radius_pt(theme_family);
    case HM_SHELL_SURFACE_MENU:
        return hm_menu_corner_radius_pt(theme_family);
    case HM_SHELL_SURFACE_TOOLTIP:
        return (theme_family == HM_THEME_FAMILY_CLASSIC) ? 4.0 : 8.0;
    case HM_SHELL_SURFACE_STACK:
    case HM_SHELL_SURFACE_POPOVER:
    default:
        return hm_popover_corner_radius_pt(theme_family);
    }
}

#define HM_ROUNDED_CORNER_MAX_LEVEL HM_WIN_LEVEL_DOCK

/* Shared rounded-corner eligibility predicate for both AppKit (NSThemeFrame /
 * NSWindow) and SkyLightServer (ca_resolve_window_corner_radius_px):
 * titled, non-borderless windows below level 20 that do not cover the whole display. */
static inline int hm_window_should_round_corners(int is_titled, int is_borderless, int32_t level,
                                                 double win_w, double win_h, double disp_w,
                                                 double disp_h) {
    if (!is_titled || is_borderless) {
        return 0;
    }
    if (level >= HM_ROUNDED_CORNER_MAX_LEVEL) {
        return 0;
    }
    if (disp_w > 0.0 && disp_h > 0.0 && win_w >= disp_w && win_h >= disp_h) {
        return 0;
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HARMONY_METRICS_H */
