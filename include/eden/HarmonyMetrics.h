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

#define HM_MENUBAR_HEIGHT_PT          28.0
#define HM_TITLEBAR_HEIGHT_PT         28.0
#define HM_TOOLBAR_HEIGHT_PT          38.0
/* App-drawn (CSD) window chrome: NSThemeFrame draws it, SkyLightServer hit-tests it. */
#define HM_CSD_TITLEBAR_HEIGHT_PT 32.0
#define HM_CSD_CONTROL_SIZE_PT 16.0
#define HM_CSD_CONTROL_INSET_PT 10.0
#define HM_CSD_CONTROL_GAP_PT 8.0
#define HM_DOCK_ICON_DEFAULT_PT       48.0
#define HM_DOCK_ICON_MIN_PT           32.0
#define HM_DOCK_ICON_MAX_PT           72.0
#define HM_DOCK_PADDING_PT             6.0
#define HM_DOCK_BOTTOM_MARGIN_PT       6.0
#define HM_CORNER_RADIUS_WINDOW_PT    10.0
#define HM_CORNER_RADIUS_CONTROL_PT    6.0
#define HM_MIN_HIT_TARGET_PT          22.0
#define HM_SPACING_XS_PT               4.0
#define HM_SPACING_SM_PT               8.0
#define HM_SPACING_MD_PT              12.0
#define HM_SPACING_LG_PT              16.0
#define HM_SPACING_XL_PT              24.0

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

#define HM_FONT_CAPTION_PT            11.0
#define HM_FONT_BODY_PT               13.0
#define HM_FONT_SUBHEAD_PT            14.0
#define HM_FONT_HEADLINE_PT           15.0
#define HM_FONT_TITLE3_PT             17.0
#define HM_FONT_TITLE2_PT             20.0
#define HM_FONT_TITLE1_PT             24.0
#define HM_FONT_LARGE_TITLE_PT        28.0
#define HM_FONT_MENUBAR_PT            13.0
#define HM_FONT_MONO_PT               12.0

/* ==========================================================================
 * 3. Canonical Harmony Brand Palette (sRGB 0xRRGGBB)
 * ========================================================================== */

#define HM_COLOR_EMERALD_HEX          0x1F7A63u
#define HM_COLOR_JADE_HEX             0x34B391u
#define HM_COLOR_AMBER_HEX            0xC88A2Eu
#define HM_COLOR_INDIGO_HEX           0x4A6FA5u
#define HM_COLOR_CORAL_HEX            0xC94A4Au
#define HM_COLOR_LIGHT_BG_HEX         0xF6F5F1u
#define HM_COLOR_DARK_BG_HEX          0x141716u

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

static inline HarmonyRectPt hm_work_area_pt(double screen_w_pt,
                                            double screen_h_pt,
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
    double avail_per_item = (max_dock_w - 2.0 * HM_DOCK_PADDING_PT) / (double)item_count
                            - HM_SPACING_SM_PT;
    if (avail_per_item >= HM_DOCK_ICON_DEFAULT_PT) {
        return HM_DOCK_ICON_DEFAULT_PT;
    }
    if (avail_per_item < HM_DOCK_ICON_MIN_PT) {
        return HM_DOCK_ICON_MIN_PT;
    }
    return floor(avail_per_item);
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HARMONY_METRICS_H */
