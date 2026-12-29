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

static void dock_pill_layout_metrics(const HSUITheme *theme, dock_orientation_t orient,
                                     dock_style_layout_metrics_t *out) {
    (void)orient;
    if (!out)
        return;
    out->pill_extra_cross_pt =
        (theme && theme->valid) ? theme->metrics.dockPillExtraCross : 6.0;
    out->edge_margin_pt =
        (theme && theme->valid) ? theme->metrics.dockEdgeMargin : HM_DOCK_BOTTOM_MARGIN_PT;
    out->outer_pad_pt =
        (theme && theme->valid) ? theme->metrics.dockOuterPad : HM_SPACING_XS_PT;
    out->baseline_inset_pt =
        (theme && theme->valid && theme->metrics.dockBaselineInset > 0.0)
            ? theme->metrics.dockBaselineInset
            : 12.0;
    out->render_baseline_inset_pt = 11.0;
    out->sep_cross_inset_pt = 10.0;
    out->indicator_edge_inset_pt = 5.5;
    out->corner_radius_pt = HSUIThemeCornerRadiusForSurface(theme, HM_SHELL_SURFACE_DOCK);
    out->pressed_icon_radius_ratio = 0.22;
}

static bool dock_pill_hit_shape(const HSUITheme *theme, dock_orientation_t orient,
                                HSUIRectPt bounds_pt, double lx_pt, double ly_pt) {
    (void)theme;
    (void)orient;
    return lx_pt >= bounds_pt.x && lx_pt < bounds_pt.x + bounds_pt.width &&
           ly_pt >= bounds_pt.y && ly_pt < bounds_pt.y + bounds_pt.height;
}

static void dock_pill_draw_background(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, HSUIRectPt bounds_pt) {
    (void)orient;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_DOCK, bounds_pt);
}

static void dock_pill_draw_separator(HSUICanvas *canvas, const HSUITheme *theme,
                                     dock_orientation_t orient, double x_pt, double y_pt,
                                     double length_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || length_pt <= 0.0)
        return;
    HSUIColor sep = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.32 : 0.34);
    if (orient == DOCK_ORIENT_BOTTOM) {
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(x_pt, y_pt, 1.0, length_pt), 0.5, sep);
    } else {
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(x_pt, y_pt, length_pt, 1.0), 0.5, sep);
    }
}

static void dock_pill_draw_indicator(HSUICanvas *canvas, const HSUITheme *theme,
                                     dock_orientation_t orient, double cx_pt, double cy_pt) {
    (void)orient;
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    HSUIColor col = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.88 : 0.78);
    HSUICanvasFillCirclePt(canvas, cx_pt, cy_pt, 2.0, col);
}

static void dock_pill_draw_badge(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
                                 double icon_right_pt, double icon_top_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !badge || !badge[0])
        return;
    double font_pt = 10.5;
    double tw = HSUICanvasMeasureText(badge, font_pt, HSUIFontStyleBold, canvas->scale);
    double bw = ceil(tw) + 10.0;
    if (bw < 17.0)
        bw = 17.0;
    double bh = 16.0;
    double bx = icon_right_pt - bw + 5.0;
    double by = icon_top_pt - 4.0;

    HSUIColor badge_bg =
        theme->dark ? HSUIColorFromRGBA8(232, 52, 46, 255) : HSUIColorFromRGBA8(218, 38, 34, 255);
    HSUIColor ink = HSUIColorFromRGBA8(255, 255, 255, 255);
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(bx, by + 1.0, bw, bh), bh * 0.5,
                                HSUIColorFromRGBA8(0, 0, 0, 64));
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(bx, by, bw, bh), bh * 0.5, badge_bg);
    HSUICanvasDrawText(canvas, HSUIRectMake(bx + 2.0, by - 0.5, fmax(1.0, bw - 4.0), bh), badge,
                       font_pt, HSUIFontStyleBold, HSUITextAlignCenter, ink, true, NULL, NULL);
}

static bool dock_pill_draw_tooltip(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return false;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_TOOLTIP,
                               HSUIRectMake(0.0, 0.0, w_pt, h_pt));

    if (!utf8 || !utf8[0])
        return true;
    double font_pt = (theme->metrics.captionFontSize > 0.0) ? (theme->metrics.captionFontSize + 1.0)
                                                            : (HM_FONT_CAPTION_PT + 1.0);
    if (font_pt < 12.0)
        font_pt = 12.0;
    double pad_x = HM_SPACING_SM_PT;
    HSUIRectPt box = HSUIRectMake(pad_x, -1.0, fmax(1.0, w_pt - pad_x * 2.0), h_pt);
    bool truncated = false;
    (void)HSUICanvasDrawText(canvas, box, utf8, font_pt, HSUIFontStyleMedium, HSUITextAlignCenter,
                             theme->palette.label, true, &truncated, NULL);
    return !truncated;
}

static void dock_pill_draw_reflection(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, HSUIRectPt icon_dst_pt,
                                      const uint32_t *premul_bgra, int src_w, int src_h) {
    (void)canvas;
    (void)theme;
    (void)orient;
    (void)icon_dst_pt;
    (void)premul_bgra;
    (void)src_w;
    (void)src_h;
}

const dock_style_ops_t kDockStylePill = {
    .name = "pill",
    .layout_metrics = dock_pill_layout_metrics,
    .hit_shape = dock_pill_hit_shape,
    .draw_background = dock_pill_draw_background,
    .draw_separator = dock_pill_draw_separator,
    .draw_indicator = dock_pill_draw_indicator,
    .draw_badge = dock_pill_draw_badge,
    .draw_tooltip = dock_pill_draw_tooltip,
    .draw_reflection = dock_pill_draw_reflection,
};
