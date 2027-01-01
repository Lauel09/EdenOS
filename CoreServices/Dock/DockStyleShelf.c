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
#include <string.h>

/*
 * OS X 10.9 Mavericks Classic Dock style.
 *
 * Geometry measured from 512 Pixels Aqua Screenshot Library
 * 10-9-Mavericks-Desktop.png (2880x1800, 2 px/pt):
 *   - Bottom shelf height: 51.0 pt (front face 3.0 pt + bright lip 1.0 pt + sloped glass 47.0 pt)
 *   - Side perspective slope: dx/dy = 0.591 (30.6 deg from vertical)
 *   - Icon baseline: 22.0 pt from bottom (~43% icon overlap above shelf back edge)
 *   - Reflection: 18.0 pt tall below icon, clipped above front lip, alpha fade 0.30 -> 0.02
 *   - Running indicator: 16.5 x 4.0 pt soft blue-white oval glow centered 2.5 pt from bottom
 *   - Separator: angled perspective line (dx/dy = +0.36, ~20 deg)
 *   - Badge: glossy red circle with crisp 1.5 pt white ring + drop shadow
 *   - Left / Right: flat dark translucent strip touching screen edge with 8 pt rounded inner corners
 */

#define MAV_SHELF_FRONT_FACE_PT 3.0
#define MAV_SHELF_LIP_PT 1.0
#define MAV_SHELF_LIP_TOTAL_PT (MAV_SHELF_FRONT_FACE_PT + MAV_SHELF_LIP_PT)
#define MAV_SHELF_SLOPE_DX_DY 0.591
#define MAV_SHELF_SEP_SLOPE_DX_DY 0.36
#define MAV_SHELF_REFL_HEIGHT_PT 18.0
#define MAV_SIDE_CORNER_RADIUS_PT 8.0

static inline double mav_clamp01(double v) {
    if (v <= 0.0)
        return 0.0;
    if (v >= 1.0)
        return 1.0;
    return v;
}

static inline uint8_t mav_lerp_u8(int a, int b, double t) {
    double v = (double)a + (double)(b - a) * t;
    if (v < 0.0)
        v = 0.0;
    if (v > 255.0)
        v = 255.0;
    return (uint8_t)(v + 0.5);
}

static double mav_shelf_top_inset_pt(double width_pt, double sloped_h_pt) {
    double inset = sloped_h_pt * MAV_SHELF_SLOPE_DX_DY;
    double max_inset = width_pt * 0.18;
    if (inset > max_inset)
        inset = max_inset;
    if (inset < 0.0)
        inset = 0.0;
    return inset;
}

static void dock_shelf_layout_metrics(const HSUITheme *theme, dock_orientation_t orient,
                                      dock_style_layout_metrics_t *out) {
    if (!out)
        return;
    out->menu_bar_height_pt = (theme && theme->valid && theme->metrics.menuBarHeight > 0.0)
                                  ? theme->metrics.menuBarHeight
                                  : HM_MENUBAR_HEIGHT_PT;
    bool vert = (orient == DOCK_ORIENT_LEFT || orient == DOCK_ORIENT_RIGHT);
    if (vert) {
        /* Left/Right: flat dark translucent strip touching screen edge. */
        out->pill_extra_cross_pt = 4.0;
        out->edge_margin_pt = 0.0;
        out->outer_pad_pt = 0.0;
        out->baseline_inset_pt = 10.0;
        out->render_baseline_inset_pt = 10.0;
        out->sep_cross_inset_pt = 9.0;
        out->indicator_edge_inset_pt = 3.5;
        out->corner_radius_pt = MAV_SIDE_CORNER_RADIUS_PT;
        out->pressed_icon_radius_ratio = 1.0 / 6.0;
        return;
    }

    out->pill_extra_cross_pt = (theme && theme->valid) ? theme->metrics.dockPillExtraCross : -12.0;
    out->edge_margin_pt = (theme && theme->valid) ? theme->metrics.dockEdgeMargin : 0.0;
    out->outer_pad_pt = (theme && theme->valid) ? theme->metrics.dockOuterPad : 0.0;
    out->baseline_inset_pt = (theme && theme->valid && theme->metrics.dockBaselineInset > 0.0)
                                 ? theme->metrics.dockBaselineInset
                                 : 22.0;
    out->render_baseline_inset_pt = out->baseline_inset_pt;
    out->sep_cross_inset_pt = 4.0;
    out->indicator_edge_inset_pt = 2.5;
    out->corner_radius_pt = 0.0;
    out->pressed_icon_radius_ratio = 1.0 / 6.0;
}

static bool dock_shelf_hit_shape(const HSUITheme *theme, dock_orientation_t orient,
                                 HSUIRectPt bounds_pt, double lx_pt, double ly_pt) {
    (void)theme;
    if (bounds_pt.width <= 0.0 || bounds_pt.height <= 0.0)
        return false;
    double px = lx_pt - bounds_pt.x;
    double py = ly_pt - bounds_pt.y;
    if (px < 0.0 || px >= bounds_pt.width || py < 0.0 || py >= bounds_pt.height)
        return false;

    if (orient == DOCK_ORIENT_BOTTOM) {
        double sloped_h = fmax(1.0, bounds_pt.height - MAV_SHELF_LIP_TOTAL_PT);
        if (py >= sloped_h)
            return true; /* Front lip & vertical face span full width. */
        double top_inset = mav_shelf_top_inset_pt(bounds_pt.width, sloped_h);
        double t = mav_clamp01(py / sloped_h); /* 0 at back edge, 1 at front lip */
        double cur_inset = top_inset * (1.0 - t);
        return px >= cur_inset && px < bounds_pt.width - cur_inset;
    }

    /* Left / Right flat strip: rounded inner corners (8 pt), square outer edge. */
    double r = fmin(MAV_SIDE_CORNER_RADIUS_PT, fmin(bounds_pt.width, bounds_pt.height) * 0.5);
    bool check_corner = false;
    double cx = 0.0, cy = 0.0;
    if (orient == DOCK_ORIENT_LEFT && px > bounds_pt.width - r) {
        cx = bounds_pt.width - r;
        if (py < r) {
            cy = r;
            check_corner = true;
        } else if (py > bounds_pt.height - r) {
            cy = bounds_pt.height - r;
            check_corner = true;
        }
    } else if (orient == DOCK_ORIENT_RIGHT && px < r) {
        cx = r;
        if (py < r) {
            cy = r;
            check_corner = true;
        } else if (py > bounds_pt.height - r) {
            cy = bounds_pt.height - r;
            check_corner = true;
        }
    }
    if (check_corner) {
        double dx = px - cx;
        double dy = py - cy;
        return (dx * dx + dy * dy) <= (r * r);
    }
    return true;
}

static void dock_shelf_draw_side_strip(HSUICanvas *canvas, const HSUITheme *theme,
                                       dock_orientation_t orient, HSUIRectPt bounds_pt) {
    double sc = canvas->scale;
    int32_t x0 = hm_pt_to_px(bounds_pt.x, sc);
    int32_t y0 = hm_pt_to_px(bounds_pt.y, sc);
    int32_t x1 = hm_pt_to_px(bounds_pt.x + bounds_pt.width, sc);
    int32_t y1 = hm_pt_to_px(bounds_pt.y + bounds_pt.height, sc);
    int32_t rw = x1 - x0;
    int32_t rh = y1 - y0;
    if (rw <= 0 || rh <= 0)
        return;

    double r_px = fmin(MAV_SIDE_CORNER_RADIUS_PT * sc, fmin((double)rw, (double)rh) * 0.5);
    bool left_dock = (orient == DOCK_ORIENT_LEFT);

    /* Mavericks left/right Dock: flat, dark, translucent vertical strip (drawn by Dock, no blur). */
    uint8_t fill_r = theme->dark ? 16 : 26;
    uint8_t fill_g = theme->dark ? 19 : 30;
    uint8_t fill_b = theme->dark ? 24 : 38;
    uint8_t fill_a = theme->dark ? 196 : 176;
    uint8_t rim_a = theme->dark ? 64 : 88;
    double bw_px = fmax(1.0, sc);

    for (int32_t y = 0; y < rh; y++) {
        double fy = (double)y + 0.5;
        for (int32_t x = 0; x < rw; x++) {
            double fx = (double)x + 0.5;
            /* Distance to inner edge / rounded inner corners (outer screen edge is square). */
            double sdf = -1e6;
            if (left_dock) {
                double dx_right = fx - (double)rw;
                double dy_top = -fy;
                double dy_bot = fy - (double)rh;
                sdf = fmax(dx_right, fmax(dy_top, dy_bot));
                if (fx > (double)rw - r_px && fy < r_px) {
                    double d = hypot(fx - ((double)rw - r_px), fy - r_px) - r_px;
                    sdf = d;
                } else if (fx > (double)rw - r_px && fy > (double)rh - r_px) {
                    double d = hypot(fx - ((double)rw - r_px), fy - ((double)rh - r_px)) - r_px;
                    sdf = d;
                }
            } else {
                double dx_left = -fx;
                double dy_top = -fy;
                double dy_bot = fy - (double)rh;
                sdf = fmax(dx_left, fmax(dy_top, dy_bot));
                if (fx < r_px && fy < r_px) {
                    double d = hypot(fx - r_px, fy - r_px) - r_px;
                    sdf = d;
                } else if (fx < r_px && fy > (double)rh - r_px) {
                    double d = hypot(fx - r_px, fy - ((double)rh - r_px)) - r_px;
                    sdf = d;
                }
            }

            double cov = mav_clamp01(0.5 - sdf);
            if (cov <= 0.001)
                continue;
            uint8_t a = (uint8_t)((double)fill_a * cov + 0.5);
            HSUICanvasPutPixelStraightPx(canvas, x0 + x, y0 + y,
                                         HSUIColorFromRGBA8(fill_r, fill_g, fill_b, a));

            /* Thin light inner border along top, bottom, and inner edge. */
            double inner_cov = mav_clamp01(0.5 - (sdf + bw_px));
            double ring = cov - inner_cov;
            bool on_screen_edge = left_dock ? (fx < bw_px) : (fx > (double)rw - bw_px);
            if (ring > 0.01 && !on_screen_edge) {
                uint8_t ra = (uint8_t)((double)rim_a * ring + 0.5);
                HSUICanvasPutPixelStraightPx(canvas, x0 + x, y0 + y,
                                             HSUIColorFromRGBA8(255, 255, 255, ra));
            }
        }
    }
}

static void dock_shelf_draw_background(HSUICanvas *canvas, const HSUITheme *theme,
                                       dock_orientation_t orient, HSUIRectPt bounds_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    if (bounds_pt.width <= 0.0 || bounds_pt.height <= 0.0)
        return;

    if (orient == DOCK_ORIENT_LEFT || orient == DOCK_ORIENT_RIGHT) {
        dock_shelf_draw_side_strip(canvas, theme, orient, bounds_pt);
        return;
    }

    double sc = canvas->scale;
    int32_t x0 = hm_pt_to_px(bounds_pt.x, sc);
    int32_t y0 = hm_pt_to_px(bounds_pt.y, sc);
    int32_t x1 = hm_pt_to_px(bounds_pt.x + bounds_pt.width, sc);
    int32_t y1 = hm_pt_to_px(bounds_pt.y + bounds_pt.height, sc);
    int32_t rw = x1 - x0;
    int32_t rh = y1 - y0;
    if (rw <= 0 || rh <= 0)
        return;

    double front_face_px = fmax(2.0, MAV_SHELF_FRONT_FACE_PT * sc);
    double lip_px = fmax(1.0, MAV_SHELF_LIP_PT * sc);
    double lip_top_y = fmax(1.0, (double)rh - front_face_px - lip_px);
    double front_top_y = fmax(lip_top_y + 1.0, (double)rh - front_face_px);
    double top_inset_px =
        mav_shelf_top_inset_pt(bounds_pt.width,
                               fmax(1.0, bounds_pt.height - MAV_SHELF_LIP_TOTAL_PT)) *
        sc;
    bool dark = theme->dark;

    /* Sloped frosted glass palette (Light = Mavericks cool glass; Dark = darker slate glass).
     * Classic never blurs in SkyLightServer; the Dock draws the translucent glass directly. */
    int top_r = dark ? 40 : 210;
    int top_g = dark ? 46 : 224;
    int top_b = dark ? 56 : 238;
    int bot_r = dark ? 58 : 230;
    int bot_g = dark ? 66 : 238;
    int bot_b = dark ? 78 : 246;
    double top_a = dark ? 0.58 : 0.48;
    double bot_a = dark ? 0.82 : 0.82;

    /* Bright front specular lip + front vertical thickness face. */
    uint8_t lip_r = dark ? 190 : 255;
    uint8_t lip_g = dark ? 204 : 255;
    uint8_t lip_b = dark ? 222 : 255;
    uint8_t lip_a = dark ? 150 : 248;

    uint8_t face_r = dark ? 34 : 142;
    uint8_t face_g = dark ? 38 : 154;
    uint8_t face_b = dark ? 46 : 165;
    uint8_t face_a = dark ? 216 : 204;

    double bw_px = fmax(1.0, sc);

    for (int32_t y = 0; y < rh; y++) {
        double fy = (double)y + 0.5;
        if (fy >= front_top_y) {
            /* Front vertical thickness face touching screen bottom edge. */
            double ft = mav_clamp01((fy - front_top_y) / fmax(1.0, (double)rh - front_top_y));
            uint8_t r = mav_lerp_u8(face_r + 6, face_r - 8, ft);
            uint8_t g = mav_lerp_u8(face_g + 6, face_g - 8, ft);
            uint8_t b = mav_lerp_u8(face_b + 6, face_b - 8, ft);
            HSUICanvasFillRectPx(canvas, x0, y0 + y, rw, 1, HSUIColorFromRGBA8(r, g, b, face_a));
            continue;
        }
        if (fy >= lip_top_y) {
            /* Crisp bright front specular lip. */
            HSUICanvasFillRectPx(canvas, x0, y0 + y, rw, 1,
                                 HSUIColorFromRGBA8(lip_r, lip_g, lip_b, lip_a));
            continue;
        }

        /* Sloped glass top surface: perspective trapezoid narrower at the back.
         * Use a single scanline fill for the interior span and per-pixel AA only
         * on the 2-4 sloped edge pixels so 60 Hz magnification stays smooth. */
        double t = mav_clamp01(fy / fmax(1.0, lip_top_y));
        double cur_inset = top_inset_px * (1.0 - t);
        double left_x = cur_inset;
        double right_x = (double)rw - cur_inset;

        uint8_t gr = mav_lerp_u8(top_r, bot_r, t);
        uint8_t gg = mav_lerp_u8(top_g, bot_g, t);
        uint8_t gb = mav_lerp_u8(top_b, bot_b, t);
        double ga = top_a + (bot_a - top_a) * t;
        bool on_back_edge = (fy <= bw_px);
        double edge_band = bw_px * 1.35;

        int32_t xmin = (int32_t)floor(left_x - 2.0);
        int32_t xmax = (int32_t)ceil(right_x + 2.0);
        if (xmin < 0)
            xmin = 0;
        if (xmax > rw)
            xmax = rw;

        int32_t inner_x0 = (int32_t)ceil(left_x + edge_band);
        int32_t inner_x1 = (int32_t)floor(right_x - edge_band);
        if (inner_x0 < xmin)
            inner_x0 = xmin;
        if (inner_x1 > xmax)
            inner_x1 = xmax;

        if (inner_x1 > inner_x0) {
            uint8_t pa = (uint8_t)(ga * 255.0 + 0.5);
            HSUICanvasFillRectPx(canvas, x0 + inner_x0, y0 + y, inner_x1 - inner_x0, 1,
                                 HSUIColorFromRGBA8(gr, gg, gb, pa));
            if (on_back_edge) {
                uint8_t ba = (uint8_t)(dark ? 48 : 128);
                HSUICanvasFillRectPx(canvas, x0 + inner_x0, y0 + y, inner_x1 - inner_x0, 1,
                                     HSUIColorFromRGBA8(255, 255, 255, ba));
            }
        } else {
            inner_x0 = xmax;
            inner_x1 = xmax;
        }

        for (int32_t pass = 0; pass < 2; pass++) {
            int32_t seg0 = (pass == 0) ? xmin : inner_x1;
            int32_t seg1 = (pass == 0) ? inner_x0 : xmax;
            for (int32_t x = seg0; x < seg1; x++) {
                double fx = (double)x + 0.5;
                double d_left = fx - left_x;
                double d_right = right_x - fx;
                double d_edge = fmin(d_left, d_right);
                double cov = mav_clamp01(d_edge + 0.5);
                if (cov <= 0.001)
                    continue;

                uint8_t pa = (uint8_t)(ga * 255.0 * cov + 0.5);
                HSUICanvasPutPixelStraightPx(canvas, x0 + x, y0 + y,
                                             HSUIColorFromRGBA8(gr, gg, gb, pa));

                if (on_back_edge) {
                    uint8_t ba = (uint8_t)((dark ? 48.0 : 128.0) * cov + 0.5);
                    HSUICanvasPutPixelStraightPx(canvas, x0 + x, y0 + y,
                                                 HSUIColorFromRGBA8(255, 255, 255, ba));
                } else if (d_edge < edge_band) {
                    double edge_w = mav_clamp01(1.0 - d_edge / edge_band);
                    uint8_t ea = (uint8_t)((dark ? 64.0 : 148.0) * edge_w * cov + 0.5);
                    HSUICanvasPutPixelStraightPx(canvas, x0 + x, y0 + y,
                                                 HSUIColorFromRGBA8(255, 255, 255, ea));
                }
            }
        }
    }
}

static void dock_shelf_draw_separator(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, double x_pt, double y_pt,
                                      double length_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || length_pt <= 0.0)
        return;

    if (orient == DOCK_ORIENT_LEFT || orient == DOCK_ORIENT_RIGHT) {
        /* Horizontal engraved divider on flat dark side strip. */
        HSUICanvasDrawHairlineH(canvas, x_pt, y_pt, length_pt, HSUIColorFromRGBA8(0, 0, 0, 128));
        HSUICanvasDrawHairlineH(canvas, x_pt, y_pt + 1.0, length_pt,
                                HSUIColorFromRGBA8(255, 255, 255, 64));
        return;
    }

    /* Bottom shelf: angled perspective separator slanted outward toward the front lip. */
    double sc = canvas->scale;
    int32_t y0 = hm_pt_to_px(y_pt, sc);
    int32_t y1 = hm_pt_to_px(y_pt + length_pt, sc);
    double mid_y = 0.5 * (double)(y0 + y1);
    double cx_px = x_pt * sc;
    int32_t w_px = canvas->widthPx;
    int32_t h_px = canvas->heightPx;

    uint8_t dark_a = theme->dark ? 140 : 96;
    uint8_t hi_a = theme->dark ? 54 : 132;
    double half_w = fmax(0.75, 0.75 * sc);

    for (int32_t py = y0; py < y1; py++) {
        if (py < 0 || py >= h_px)
            continue;
        double lx = cx_px + ((double)py - mid_y) * MAV_SHELF_SEP_SLOPE_DX_DY;
        int32_t ix0 = (int32_t)floor(lx - half_w - 1.5);
        int32_t ix1 = (int32_t)ceil(lx + half_w + sc + 1.5);
        for (int32_t px = ix0; px <= ix1; px++) {
            if (px < 0 || px >= w_px)
                continue;
            double d_dark = fabs(((double)px + 0.5) - lx);
            double cov_d = mav_clamp01((half_w + 0.5) - d_dark);
            if (cov_d > 0.01) {
                HSUICanvasPutPixelStraightPx(
                    canvas, px, py,
                    HSUIColorFromRGBA8(16, 22, 30, (uint8_t)((double)dark_a * cov_d + 0.5)));
            }
            double d_hi = fabs(((double)px + 0.5) - (lx + sc * 1.1));
            double cov_h = mav_clamp01((half_w * 0.8 + 0.5) - d_hi);
            if (cov_h > 0.01) {
                HSUICanvasPutPixelStraightPx(
                    canvas, px, py,
                    HSUIColorFromRGBA8(255, 255, 255, (uint8_t)((double)hi_a * cov_h + 0.5)));
            }
        }
    }
}

static void dock_shelf_draw_indicator(HSUICanvas *canvas, const HSUITheme *theme,
                                      dock_orientation_t orient, double cx_pt, double cy_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;

    /* Soft blue-white Mavericks light on the front lip (16.5 x 4.0 pt horizontal oval,
     * or vertical 4.0 x 14.0 pt oval on left/right strips). */
    double sc = canvas->scale;
    bool vert = (orient == DOCK_ORIENT_LEFT || orient == DOCK_ORIENT_RIGHT);
    double rx_px = (vert ? 2.6 : 8.25) * sc;
    double ry_px = (vert ? 7.0 : 2.6) * sc;
    double cx_px = cx_pt * sc;
    double cy_px = cy_pt * sc;

    int32_t x0 = (int32_t)floor(cx_px - rx_px - 1.0);
    int32_t x1 = (int32_t)ceil(cx_px + rx_px + 1.0);
    int32_t y0 = (int32_t)floor(cy_px - ry_px - 1.0);
    int32_t y1 = (int32_t)ceil(cy_px + ry_px + 1.0);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > canvas->widthPx)
        x1 = canvas->widthPx;
    if (y1 > canvas->heightPx)
        y1 = canvas->heightPx;

    for (int32_t py = y0; py < y1; py++) {
        double dy = (((double)py + 0.5) - cy_px) / fmax(1.0, ry_px);
        for (int32_t px = x0; px < x1; px++) {
            double dx = (((double)px + 0.5) - cx_px) / fmax(1.0, rx_px);
            double r2 = dx * dx + dy * dy;
            if (r2 >= 1.0)
                continue;
            double falloff = 1.0 - sqrt(r2);
            /* Smooth luminous halo + bright white core. */
            double core = mav_clamp01((falloff - 0.30) / 0.70);
            uint8_t r = mav_lerp_u8(125, 255, core);
            uint8_t g = mav_lerp_u8(205, 255, core);
            uint8_t b = 255;
            uint8_t a = (uint8_t)(mav_clamp01(0.75 * falloff + 0.35 * core) * 255.0 + 0.5);
            if (a > 0) {
                HSUICanvasPutPixelStraightPx(canvas, px, py, HSUIColorFromRGBA8(r, g, b, a));
            }
        }
    }
}

static void dock_shelf_draw_badge(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
                                  double icon_right_pt, double icon_top_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !badge || !badge[0])
        return;

    /* Mavericks badge: glossy red circle/pill with crisp 1.5 pt white ring + drop shadow. */
    double font_pt = 11.0;
    double tw = HSUICanvasMeasureText(badge, font_pt, HSUIFontStyleBold, canvas->scale);
    double bh = 19.0;
    double bw = ceil(tw) + 11.0;
    if (bw < bh)
        bw = bh;
    double bx = icon_right_pt - bw + 5.0;
    double by = icon_top_pt - 4.0;

    /* Soft drop shadow */
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(bx, by + 1.5, bw, bh), bh * 0.5,
                                HSUIColorFromRGBA8(0, 0, 0, 88));
    /* Crisp white outer border ring */
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(bx, by, bw, bh), bh * 0.5,
                                HSUIColorFromRGBA8(255, 255, 255, 250));
    /* Inner glossy red fill */
    double ring = 1.5;
    HSUIRectPt inner =
        HSUIRectMake(bx + ring, by + ring, fmax(1.0, bw - ring * 2.0), fmax(1.0, bh - ring * 2.0));
    HSUIColor red_bg =
        theme->dark ? HSUIColorFromRGBA8(216, 40, 36, 255) : HSUIColorFromRGBA8(226, 32, 28, 255);
    HSUICanvasFillRoundedRectPt(canvas, inner, inner.height * 0.5, red_bg);
    /* Subtle upper gloss highlight */
    HSUIRectPt gloss = HSUIRectMake(inner.x + 2.0, inner.y + 0.75, fmax(1.0, inner.width - 4.0),
                                    fmax(1.0, inner.height * 0.42));
    HSUICanvasFillRoundedRectPt(canvas, gloss, gloss.height * 0.5,
                                HSUIColorFromRGBA8(255, 255, 255, 58));

    HSUICanvasDrawText(canvas, HSUIRectMake(bx + 2.0, by - 0.5, fmax(1.0, bw - 4.0), bh), badge,
                       font_pt, HSUIFontStyleBold, HSUITextAlignCenter,
                       HSUIColorFromRGBA8(255, 255, 255, 255), true, NULL, NULL);
}

static bool dock_shelf_draw_tooltip(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return false;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    double rad = fmin(6.0, h_pt * 0.5);

    /* Mavericks floating dark translucent Dock label capsule. */
    HSUIColor bg = theme->backdropBlurEnabled
                       ? HSUIColorFromRGBA8(24, 28, 34, theme->dark ? 204 : 192)
                       : HSUIColorFromRGBA8(28, 32, 38, 238);
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(0.0, 0.0, w_pt, h_pt), rad, bg);
    HSUICanvasStrokeRoundedRectPt(
        canvas, HSUIRectMake(0.5, 0.5, fmax(1.0, w_pt - 1.0), fmax(1.0, h_pt - 1.0)),
        fmax(0.0, rad - 0.5), 1.0, HSUIColorFromRGBA8(255, 255, 255, 76));

    if (!utf8 || !utf8[0])
        return true;
    double font_pt =
        (theme->metrics.captionFontSize > 0.0) ? (theme->metrics.captionFontSize + 1.5) : 12.5;
    double pad_x = HM_SPACING_SM_PT;
    HSUIRectPt box = HSUIRectMake(pad_x, -0.5, fmax(1.0, w_pt - pad_x * 2.0), h_pt);
    bool truncated = false;
    (void)HSUICanvasDrawText(canvas, box, utf8, font_pt, HSUIFontStyleSemibold, HSUITextAlignCenter,
                             HSUIColorFromRGBA8(255, 255, 255, 248), true, &truncated, NULL);
    return !truncated;
}

static void dock_shelf_draw_reflection(HSUICanvas *canvas, const HSUITheme *theme,
                                       dock_orientation_t orient, HSUIRectPt icon_dst_pt,
                                       const uint32_t *premul_bgra, int src_w, int src_h) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !premul_bgra || src_w <= 0 ||
        src_h <= 0) {
        return;
    }
    if (orient != DOCK_ORIENT_BOTTOM)
        return;
    if (strcmp(theme->styles.dockReflection, "shelf") != 0)
        return;

    /* Vertically flipped, softly faded reflection below the icon, clipped above front lip. */
    double sc = canvas->scale;
    double refl_h_pt = fmin(MAV_SHELF_REFL_HEIGHT_PT, icon_dst_pt.height * 0.42);
    double dst_y0_pt = icon_dst_pt.y + icon_dst_pt.height;
    double max_y_pt = ((double)canvas->heightPx / sc) - MAV_SHELF_LIP_TOTAL_PT - 0.5;
    if (dst_y0_pt >= max_y_pt)
        return;
    if (dst_y0_pt + refl_h_pt > max_y_pt)
        refl_h_pt = max_y_pt - dst_y0_pt;
    if (refl_h_pt <= 0.5)
        return;

    int32_t dx0 = hm_pt_to_px(icon_dst_pt.x, sc);
    int32_t dx1 = hm_pt_to_px(icon_dst_pt.x + icon_dst_pt.width, sc);
    int32_t dy0 = hm_pt_to_px(dst_y0_pt, sc);
    int32_t dy1 = hm_pt_to_px(dst_y0_pt + refl_h_pt, sc);
    int32_t dw = dx1 - dx0;
    int32_t dh = dy1 - dy0;
    if (dw <= 0 || dh <= 0)
        return;

    double top_alpha = theme->dark ? 0.24 : 0.30;
    double bot_alpha = 0.02;
    double icon_h_px = fmax(1.0, icon_dst_pt.height * sc);

    for (int32_t ry = 0; ry < dh; ry++) {
        int32_t py = dy0 + ry;
        if (py < 0 || py >= canvas->heightPx)
            continue;
        double t = ((double)ry + 0.5) / (double)dh;
        double fade = top_alpha * (1.0 - t) + bot_alpha * t;
        /* Sample from bottom of source icon upward (vertically mirrored). */
        double src_fy = (double)(src_h - 1) - (((double)ry + 0.5) / icon_h_px) * (double)src_h;
        int sy = (int)floor(src_fy + 0.5);
        if (sy < 0)
            sy = 0;
        if (sy >= src_h)
            sy = src_h - 1;
        const uint32_t *srow = premul_bgra + (size_t)sy * (size_t)src_w;

        for (int32_t rx = 0; rx < dw; rx++) {
            int32_t px = dx0 + rx;
            if (px < 0 || px >= canvas->widthPx)
                continue;
            int sx = (int)(((double)rx + 0.5) * (double)src_w / (double)dw);
            if (sx < 0)
                sx = 0;
            if (sx >= src_w)
                sx = src_w - 1;
            uint32_t sp = srow[sx];
            uint8_t sa = (uint8_t)((sp >> 24) & 0xFFu);
            if (sa == 0)
                continue;
            /* Unpremultiply for PutPixelStraightPx with fade applied. */
            uint8_t sr = (uint8_t)((sp >> 16) & 0xFFu);
            uint8_t sg = (uint8_t)((sp >> 8) & 0xFFu);
            uint8_t sb = (uint8_t)(sp & 0xFFu);
            uint8_t ur = (uint8_t)(((uint32_t)sr * 255u) / sa);
            uint8_t ug = (uint8_t)(((uint32_t)sg * 255u) / sa);
            uint8_t ub = (uint8_t)(((uint32_t)sb * 255u) / sa);
            uint8_t out_a = (uint8_t)((double)sa * fade + 0.5);
            if (out_a > 0) {
                HSUICanvasPutPixelStraightPx(canvas, px, py, HSUIColorFromRGBA8(ur, ug, ub, out_a));
            }
        }
    }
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
