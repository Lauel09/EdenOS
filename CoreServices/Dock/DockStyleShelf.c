/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockStyle.h"
#include "DockSurfaceDraw.h"

#include <math.h>
#include <stdio.h>

static void dock_shelf_layout_metrics(const HSUITheme *theme, dock_orientation_t orient,
                                      dock_style_layout_metrics_t *out) {
    (void)orient;
    if (!out)
        return;
    out->pill_extra_cross_pt =
        (theme && theme->valid) ? theme->metrics.dockPillExtraCross : 0.0;
    out->edge_margin_pt = (theme && theme->valid) ? theme->metrics.dockEdgeMargin : 0.0;
    out->outer_pad_pt = (theme && theme->valid) ? theme->metrics.dockOuterPad : 0.0;
    out->baseline_inset_pt =
        (theme && theme->valid && theme->metrics.dockBaselineInset > 0.0)
            ? theme->metrics.dockBaselineInset
            : 8.0;
    out->render_baseline_inset_pt = 9.0;
    out->sep_cross_inset_pt = 9.0;
    out->indicator_edge_inset_pt = 4.5;
    out->corner_radius_pt = HSUIThemeCornerRadiusForSurface(theme, HM_SHELL_SURFACE_DOCK);
    out->pressed_icon_radius_ratio = 1.0 / 6.0;
}

static bool dock_shelf_hit_shape(const HSUITheme *theme, dock_orientation_t orient,
                                 HSUIRectPt bounds_pt, double lx_pt, double ly_pt) {
    (void)theme;
    (void)orient;
    return lx_pt >= bounds_pt.x && lx_pt < bounds_pt.x + bounds_pt.width &&
           ly_pt >= bounds_pt.y && ly_pt < bounds_pt.y + bounds_pt.height;
}

static void dock_shelf_draw_background(HSUICanvas *canvas, const HSUITheme *theme,
                                       dock_orientation_t orient, HSUIRectPt bounds_pt) {
    (void)orient;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_DOCK, bounds_pt);
}

static void dock_shelf_draw_separator(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, double x_pt, double y_pt,
                                      double length_pt) {
    kDockStylePill.draw_separator(canvas, theme, orient, x_pt, y_pt, length_pt);
}

static void dock_shelf_draw_indicator(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, double cx_pt, double cy_pt) {
    kDockStylePill.draw_indicator(canvas, theme, orient, cx_pt, cy_pt);
}

static void dock_shelf_draw_badge(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
                                  double icon_right_pt, double icon_top_pt) {
    kDockStylePill.draw_badge(canvas, theme, badge, icon_right_pt, icon_top_pt);
}

static bool dock_shelf_draw_tooltip(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8) {
    return kDockStylePill.draw_tooltip(canvas, theme, utf8);
}

static void dock_shelf_draw_reflection(HSUICanvas *canvas, const HSUITheme *theme,
                                       dock_orientation_t orient, HSUIRectPt icon_dst_pt,
                                       const uint32_t *premul_bgra, int src_w, int src_h) {
    /* PR A: no visible change; Mavericks shelf icon reflections arrive in PR B. */
    (void)canvas;
    (void)theme;
    (void)orient;
    (void)icon_dst_pt;
    (void)premul_bgra;
    (void)src_w;
    (void)src_h;
}

const dock_style_ops_t kDockStyleShelf = {
    .name = "shelf",
    .layout_metrics = dock_shelf_layout_metrics,
    .hit_shape = dock_shelf_hit_shape,
    .draw_background = dock_shelf_draw_background,
    .draw_separator = dock_shelf_draw_separator,
    .draw_indicator = dock_shelf_draw_indicator,
    .draw_badge = dock_shelf_draw_badge,
    .draw_tooltip = dock_shelf_draw_tooltip,
    .draw_reflection = dock_shelf_draw_reflection,
};
