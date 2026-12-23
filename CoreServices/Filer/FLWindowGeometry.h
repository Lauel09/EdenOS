/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FLWindowGeometry.h -- Pure-C window work-area, zoom-frame, clamping,
 * CSD titlebar/Zoom-pill hit-testing, and sidebar row coordinate geometry
 * for Atlas.app (CoreServices/Filer).
 *
 * All shell/chrome constants are sourced strictly from <eden/HarmonyMetrics.h>
 * so Filer and host ASan/UBSan tests share identical pixel-aligned math.
 */

#ifndef FL_WINDOW_GEOMETRY_H
#define FL_WINDOW_GEOMETRY_H

#include <math.h>
#include <stdint.h>

#if defined(__has_include)
#if __has_include(<eden/HarmonyMetrics.h>)
#include <eden/HarmonyMetrics.h>
#else
#include "../../include/eden/HarmonyMetrics.h"
#endif
#else
#include <eden/HarmonyMetrics.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 1. Canonical Atlas Layout Constants (Logical Points)
 * ========================================================================== */

#define FL_MIN_WINDOW_WIDTH_PT 760.0
#define FL_MIN_WINDOW_HEIGHT_PT 480.0
#define FL_DOCK_SHELF_ROOM_PT 22.0

#define FL_SIDEBAR_TOP_PAD_PT 12.0
#define FL_SIDEBAR_HEADER_HEIGHT_PT 20.0
#define FL_SIDEBAR_HEADER_PITCH_PT 22.0
#define FL_SIDEBAR_ROW_HEIGHT_PT 28.0
#define FL_SIDEBAR_ROW_PITCH_PT 30.0
#define FL_SIDEBAR_SECTION_GAP_PT 12.0

typedef struct {
    double x;
    double y;
    double width;
    double height;
} FLRectPt;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} FLRectPx;

typedef enum {
    FL_CSD_HIT_NONE = 0,
    FL_CSD_HIT_CLOSE = 1,
    FL_CSD_HIT_MINIMIZE = 2,
    FL_CSD_HIT_ZOOM = 3,
    FL_CSD_HIT_TITLEBAR_DRAG = 4,
    FL_CSD_HIT_CONTENT = 5,
} FLCSDHitRegion;

typedef enum {
    FL_CSD_CTRL_CLOSE = 0,
    FL_CSD_CTRL_MINIMIZE = 1,
    FL_CSD_CTRL_ZOOM = 2,
} FLCSDControlIndex;

/* ==========================================================================
 * 2. Work Area, Clamping & Zoom Frame (Bottom-Left Logical Points)
 * ========================================================================== */

static inline double fl_dock_reserve_pt(void) {
    return HM_DOCK_ICON_DEFAULT_PT + (2.0 * HM_DOCK_PADDING_PT) + HM_DOCK_BOTTOM_MARGIN_PT +
           FL_DOCK_SHELF_ROOM_PT;
}

static inline FLRectPt fl_rect_intersect(FLRectPt a, FLRectPt b) {
    double min_x = (a.x > b.x) ? a.x : b.x;
    double min_y = (a.y > b.y) ? a.y : b.y;
    double max_ax = a.x + a.width;
    double max_bx = b.x + b.width;
    double max_ay = a.y + a.height;
    double max_by = b.y + b.height;
    double max_x = (max_ax < max_bx) ? max_ax : max_bx;
    double max_y = (max_ay < max_by) ? max_ay : max_by;
    FLRectPt r;
    if (max_x <= min_x || max_y <= min_y) {
        r.x = 0.0;
        r.y = 0.0;
        r.width = 0.0;
        r.height = 0.0;
        return r;
    }
    r.x = min_x;
    r.y = min_y;
    r.width = max_x - min_x;
    r.height = max_y - min_y;
    return r;
}

/* Pixel-align a rect inward so its edges sit on integer backing pixels without
 * ever expanding outside the original bounds (prevents MenuBar/Dock bleed). */
static inline FLRectPt fl_pixel_align_rect_inward(FLRectPt r, double scale) {
    double s = hm_clamp_scale(scale);
    double min_x = ceil(r.x * s) / s;
    double min_y = ceil(r.y * s) / s;
    double max_x = floor((r.x + r.width) * s) / s;
    double max_y = floor((r.y + r.height) * s) / s;
    FLRectPt out;
    out.x = min_x;
    out.y = min_y;
    out.width = (max_x > min_x) ? (max_x - min_x) : 0.0;
    out.height = (max_y > min_y) ? (max_y - min_y) : 0.0;
    return out;
}

/* Compute safe, pixel-aligned logical work area (AppKit bottom-left coordinates)
 * excluding HM_MENUBAR_HEIGHT_PT at top and fl_dock_reserve_pt() at bottom. */
static inline FLRectPt fl_work_area_pt(FLRectPt screen, FLRectPt visible, int has_visible,
                                       double scale) {
    if (screen.width <= 0.0 || screen.height <= 0.0) {
        screen.x = 0.0;
        screen.y = 0.0;
        screen.width = 1280.0;
        screen.height = 800.0;
    }
    double dock_reserve = fl_dock_reserve_pt();
    HarmonyRectPt wa = hm_work_area_pt(screen.width, screen.height, dock_reserve);
    FLRectPt harmony_area;
    harmony_area.x = screen.x + wa.x;
    harmony_area.y = screen.y + dock_reserve;
    harmony_area.width = wa.width;
    harmony_area.height = (wa.height > 240.0) ? wa.height : 240.0;

    FLRectPt chosen = harmony_area;
    if (has_visible && visible.width > 100.0 && visible.height > 100.0) {
        FLRectPt inter = fl_rect_intersect(visible, harmony_area);
        if (inter.width >= 320.0 && inter.height >= 240.0) {
            chosen = inter;
        }
    }
    return fl_pixel_align_rect_inward(chosen, scale);
}

/* Clamp a window frame strictly inside work_area and snap to the physical pixel
 * grid using hm_pixel_align() so CSD titlebar/control geometry never drifts. */
static inline FLRectPt fl_clamp_frame_to_work_area(FLRectPt frame, FLRectPt wa, double min_w,
                                                   double min_h, double scale) {
    double s = hm_clamp_scale(scale);
    FLRectPt r = frame;

    if (r.width > wa.width) {
        r.width = wa.width;
    }
    if (r.height > wa.height) {
        r.height = wa.height;
    }
    if (min_w > 0.0 && wa.width >= min_w && r.width < min_w) {
        r.width = min_w;
    }
    if (min_h > 0.0 && wa.height >= min_h && r.height < min_h) {
        r.height = min_h;
    }

    r.width = hm_pixel_align(r.width, s);
    r.height = hm_pixel_align(r.height, s);
    if (r.width > wa.width) {
        r.width = floor(wa.width * s) / s;
    }
    if (r.height > wa.height) {
        r.height = floor(wa.height * s) / s;
    }

    r.x = hm_pixel_align(r.x, s);
    r.y = hm_pixel_align(r.y, s);

    double wa_max_x = wa.x + wa.width;
    double wa_max_y = wa.y + wa.height;

    if (r.x < wa.x) {
        r.x = wa.x;
    }
    if (r.x + r.width > wa_max_x) {
        double cand = wa_max_x - r.width;
        r.x = (cand > wa.x) ? floor(cand * s) / s : wa.x;
    }
    if (r.y < wa.y) {
        r.y = wa.y;
    }
    if (r.y + r.height > wa_max_y) {
        double cand = wa_max_y - r.height;
        r.y = (cand > wa.y) ? floor(cand * s) / s : wa.y;
    }
    return r;
}

/* Compute the standard (zoomed) frame strictly pixel-aligned inside work_area
 * using HM_SPACING_XS_PT inset. Guaranteed idempotent under fl_clamp_frame_to_work_area(). */
static inline FLRectPt fl_standard_zoom_frame(FLRectPt wa, double min_w, double min_h,
                                              double scale) {
    double inset = HM_SPACING_XS_PT;
    double min_inset_w = ((min_w > 0.0) ? min_w : FL_MIN_WINDOW_WIDTH_PT) + 2.0 * inset;
    double min_inset_h = ((min_h > 0.0) ? min_h : FL_MIN_WINDOW_HEIGHT_PT) + 2.0 * inset;
    FLRectPt target = wa;
    if (wa.width > min_inset_w && wa.height > min_inset_h) {
        target.x = wa.x + inset;
        target.y = wa.y + inset;
        target.width = wa.width - 2.0 * inset;
        target.height = wa.height - 2.0 * inset;
    }
    return fl_clamp_frame_to_work_area(target, wa, min_w, min_h, scale);
}

/* Return 1 when cur differs from clamped by more than 0.01 physical pixels
 * (0.01 / scale logical points), catching any sub-pixel drift at 1x/2x while
 * remaining strictly idempotent once pixel-aligned. */
static inline int fl_frame_needs_clamp(FLRectPt cur, FLRectPt clamped, double scale) {
    double s = hm_clamp_scale(scale);
    double eps = 0.01 / s;
    if (fabs(cur.x - clamped.x) >= eps || fabs(cur.y - clamped.y) >= eps ||
        fabs(cur.width - clamped.width) >= eps || fabs(cur.height - clamped.height) >= eps) {
        return 1;
    }
    return 0;
}

/* ==========================================================================
 * 3. CSD Titlebar & Zoom-Pill Hit-Testing (Top-Down Physical Pixels)
 * ========================================================================== */

static inline FLRectPx fl_window_top_down_px(FLRectPt win_frame_pt, double screen_h_pt,
                                             double scale) {
    double s = hm_clamp_scale(scale);
    FLRectPx px;
    double top_pt = screen_h_pt - (win_frame_pt.y + win_frame_pt.height);
    px.x = hm_pt_to_px(win_frame_pt.x, s);
    px.y = hm_pt_to_px(top_pt, s);
    px.width = hm_pt_to_px(win_frame_pt.width, s);
    px.height = hm_pt_to_px(win_frame_pt.height, s);
    return px;
}

static inline FLRectPx fl_csd_control_rect_px(FLRectPt win_frame_pt, double screen_h_pt,
                                              double scale, FLCSDControlIndex ctrl) {
    double s = hm_clamp_scale(scale);
    FLRectPx win_px = fl_window_top_down_px(win_frame_pt, screen_h_pt, s);
    double ctrl_x_pt =
        HM_CSD_CONTROL_INSET_PT + (double)ctrl * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
    double ctrl_y_pt = (HM_CSD_TITLEBAR_HEIGHT_PT - HM_CSD_CONTROL_SIZE_PT) * 0.5;
    FLRectPx r;
    r.x = win_px.x + hm_pt_to_px(ctrl_x_pt, s);
    r.y = win_px.y + hm_pt_to_px(ctrl_y_pt, s);
    r.width = hm_pt_to_px(HM_CSD_CONTROL_SIZE_PT, s);
    r.height = hm_pt_to_px(HM_CSD_CONTROL_SIZE_PT, s);
    return r;
}

static inline int fl_point_in_rect_px(int32_t px, int32_t py, FLRectPx r) {
    return (px >= r.x && px < r.x + r.width && py >= r.y && py < r.y + r.height) ? 1 : 0;
}

static inline FLCSDHitRegion fl_csd_hit_test_px(FLRectPt win_frame_pt, double screen_h_pt,
                                                double scale, int32_t px, int32_t py) {
    double s = hm_clamp_scale(scale);
    FLRectPx win_px = fl_window_top_down_px(win_frame_pt, screen_h_pt, s);
    if (!fl_point_in_rect_px(px, py, win_px)) {
        return FL_CSD_HIT_NONE;
    }
    if (fl_point_in_rect_px(
            px, py, fl_csd_control_rect_px(win_frame_pt, screen_h_pt, s, FL_CSD_CTRL_CLOSE))) {
        return FL_CSD_HIT_CLOSE;
    }
    if (fl_point_in_rect_px(
            px, py, fl_csd_control_rect_px(win_frame_pt, screen_h_pt, s, FL_CSD_CTRL_MINIMIZE))) {
        return FL_CSD_HIT_MINIMIZE;
    }
    if (fl_point_in_rect_px(
            px, py, fl_csd_control_rect_px(win_frame_pt, screen_h_pt, s, FL_CSD_CTRL_ZOOM))) {
        return FL_CSD_HIT_ZOOM;
    }
    int32_t titlebar_h_px = hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, s);
    if (py < win_px.y + titlebar_h_px) {
        return FL_CSD_HIT_TITLEBAR_DRAG;
    }
    return FL_CSD_HIT_CONTENT;
}

/* ==========================================================================
 * 4. Post-Drag Sidebar Row Geometry & Hit-Testing (Flipped Stack Points)
 * ========================================================================== */

static inline double fl_sidebar_section_rows_top_pt(int section, int fav_count) {
    double fav_rows_top = FL_SIDEBAR_TOP_PAD_PT + FL_SIDEBAR_HEADER_PITCH_PT;
    if (section <= 0) {
        return fav_rows_top;
    }
    return fav_rows_top + (double)fav_count * FL_SIDEBAR_ROW_PITCH_PT + FL_SIDEBAR_SECTION_GAP_PT +
           FL_SIDEBAR_HEADER_PITCH_PT;
}

static inline FLRectPt fl_sidebar_row_rect_pt(int section, int row_in_section, int fav_count,
                                              double sidebar_w_pt) {
    FLRectPt r;
    r.x = 0.0;
    r.y = fl_sidebar_section_rows_top_pt(section, fav_count) +
          (double)row_in_section * FL_SIDEBAR_ROW_PITCH_PT;
    r.width = sidebar_w_pt;
    r.height = FL_SIDEBAR_ROW_HEIGHT_PT;
    return r;
}

/* Hit-test a point in FLSidebarStackView's flipped coordinate space against all
 * rows using the full row pitch band [row.y, row.y + FL_SIDEBAR_ROW_PITCH_PT)
 * so clicks in the 2pt visual gap between rows never drop navigation. */
static inline int fl_sidebar_hit_test_flipped_pt(double x_pt, double y_pt, double sidebar_w_pt,
                                                 int fav_count, int loc_count, int *out_section,
                                                 int *out_row) {
    if (x_pt < 0.0 || x_pt >= sidebar_w_pt) {
        return 0;
    }
    double fav_top = fl_sidebar_section_rows_top_pt(0, fav_count);
    double fav_end = fav_top + (double)fav_count * FL_SIDEBAR_ROW_PITCH_PT;
    if (fav_count > 0 && y_pt >= fav_top && y_pt < fav_end) {
        int idx = (int)floor((y_pt - fav_top) / FL_SIDEBAR_ROW_PITCH_PT);
        if (idx >= 0 && idx < fav_count) {
            if (out_section) {
                *out_section = 0;
            }
            if (out_row) {
                *out_row = idx;
            }
            return 1;
        }
    }
    double loc_top = fl_sidebar_section_rows_top_pt(1, fav_count);
    double loc_end = loc_top + (double)loc_count * FL_SIDEBAR_ROW_PITCH_PT;
    if (loc_count > 0 && y_pt >= loc_top && y_pt < loc_end) {
        int idx = (int)floor((y_pt - loc_top) / FL_SIDEBAR_ROW_PITCH_PT);
        if (idx >= 0 && idx < loc_count) {
            if (out_section) {
                *out_section = 1;
            }
            if (out_row) {
                *out_row = idx;
            }
            return 1;
        }
    }
    return 0;
}

/* Convert a top-down physical screen click into FLSidebarStackView's flipped
 * logical point coordinates, accounting for HM_CSD_TITLEBAR_HEIGHT_PT. */
static inline int fl_screen_px_to_sidebar_flipped_pt(FLRectPt win_frame_pt, double screen_h_pt,
                                                     double scale, int32_t screen_px_x,
                                                     int32_t screen_px_y, double *out_sb_x_pt,
                                                     double *out_sb_y_pt) {
    double s = hm_clamp_scale(scale);
    FLRectPx win_px = fl_window_top_down_px(win_frame_pt, screen_h_pt, s);
    int32_t titlebar_h_px = hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, s);
    if (screen_px_x < win_px.x || screen_px_x >= win_px.x + win_px.width ||
        screen_px_y < win_px.y + titlebar_h_px || screen_px_y >= win_px.y + win_px.height) {
        return 0;
    }
    if (out_sb_x_pt) {
        *out_sb_x_pt = hm_px_to_pt((double)(screen_px_x - win_px.x), s);
    }
    if (out_sb_y_pt) {
        *out_sb_y_pt = hm_px_to_pt((double)(screen_px_y - (win_px.y + titlebar_h_px)), s);
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* FL_WINDOW_GEOMETRY_H */
