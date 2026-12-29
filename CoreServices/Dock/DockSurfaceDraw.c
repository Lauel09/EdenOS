/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockSurfaceDraw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t dock_hm_family(const HSUITheme *theme) {
    if (!theme)
        return HM_THEME_FAMILY_MODERN;
    return (theme->family == CUIHarmonyThemeFamilyClassic) ? HM_THEME_FAMILY_CLASSIC
                                                           : HM_THEME_FAMILY_MODERN;
}

void dock_surface_fallback_theme(HSUITheme *out, int dark, uint32_t family, uint32_t blur) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    out->valid = true;
    out->family = (family == CUIHarmonyThemeFamilyClassic) ? CUIHarmonyThemeFamilyClassic
                                                           : CUIHarmonyThemeFamilyModern;
    out->appearance = dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
    out->accent = CUIHarmonyAccentTeal;
    out->dark = (dark != 0);
    out->highContrast = false;
    out->classicBevel = (out->family == CUIHarmonyThemeFamilyClassic);
    out->backdropBlurEnabled = (blur != 0);
    out->reduceMotion = false;

    if (out->dark) {
        out->palette.windowBackground = HSUIColorFromRGBA8(32, 36, 44, 232);
        out->palette.underPageBackground = HSUIColorFromRGBA8(24, 28, 34, 255);
        out->palette.controlBackground = HSUIColorFromRGBA8(54, 60, 72, 255);
        out->palette.titlebarBackground = HSUIColorFromRGBA8(38, 42, 50, 255);
        out->palette.titlebarBottom = HSUIColorFromRGBA8(24, 28, 34, 255);
        out->palette.menuBackground = HSUIColorFromRGBA8(34, 38, 46, 240);
        out->palette.label = HSUIColorFromRGBA8(244, 247, 252, 255);
        out->palette.secondaryLabel = HSUIColorFromRGBA8(186, 194, 208, 255);
        out->palette.tertiaryLabel = HSUIColorFromRGBA8(136, 142, 154, 255);
        out->palette.separator = HSUIColorFromRGBA8(255, 255, 255, 42);
    } else {
        out->palette.windowBackground = HSUIColorFromRGBA8(244, 246, 250, 228);
        out->palette.underPageBackground = HSUIColorFromRGBA8(236, 239, 245, 255);
        out->palette.controlBackground = HSUIColorFromRGBA8(255, 255, 255, 255);
        out->palette.titlebarBackground = HSUIColorFromRGBA8(242, 244, 248, 255);
        out->palette.titlebarBottom = HSUIColorFromRGBA8(222, 226, 234, 255);
        out->palette.menuBackground = HSUIColorFromRGBA8(248, 249, 252, 242);
        out->palette.label = HSUIColorFromRGBA8(22, 26, 36, 255);
        out->palette.secondaryLabel = HSUIColorFromRGBA8(84, 94, 112, 255);
        out->palette.tertiaryLabel = HSUIColorFromRGBA8(134, 142, 156, 255);
        out->palette.separator = HSUIColorFromRGBA8(20, 28, 42, 38);
    }

    out->palette.accent = HSUIColorFromRGBA8(15, 118, 110, 255);
    out->palette.accentText = HSUIColorFromRGBA8(255, 255, 255, 255);
    out->palette.selectedContentBackground = out->palette.accent;
    out->palette.unemphasizedSelectedContentBackground =
        HSUIColorScaleAlpha(out->palette.accent, 0.35);
    out->palette.keyboardFocusIndicator = HSUIColorScaleAlpha(out->palette.accent, 0.65);
    out->palette.link = out->palette.accent;
    out->palette.systemRed = HSUIColorFromRGBA8(255, 59, 48, 255);
    out->palette.systemOrange = HSUIColorFromRGBA8(255, 149, 0, 255);
    out->palette.systemGreen = HSUIColorFromRGBA8(52, 199, 89, 255);
    out->palette.systemBlue = HSUIColorFromRGBA8(10, 132, 255, 255);

    out->metrics.windowCornerRadius = out->classicBevel ? 6.0 : 12.0;
    out->metrics.controlCornerRadius = out->classicBevel ? 4.0 : 6.0;
    out->metrics.cardCornerRadius = out->classicBevel ? 5.0 : 10.0;
    out->metrics.menuCornerRadius = out->classicBevel ? 4.0 : 10.0;
    out->metrics.spacingUnit = HM_SPACING_SM_PT;
    out->metrics.cardInset = HM_SPACING_MD_PT;
    out->metrics.borderWidth = 1.0;
    out->metrics.classicBevelStrength = out->classicBevel ? 1.0 : 0.0;
    out->metrics.ambientShadowRadius = 16.0;
    out->metrics.contactShadowRadius = 4.0;
    out->metrics.titlebarFontSize = HM_FONT_SUBHEAD_PT;
    out->metrics.bodyFontSize = HM_FONT_BODY_PT;
    out->metrics.captionFontSize = HM_FONT_CAPTION_PT;
}

double dock_surface_corner_radius_pt(uint32_t surface_kind, const HSUITheme *theme) {
    return hm_shell_surface_corner_radius_pt(surface_kind, dock_hm_family(theme));
}

static inline double dock_clamp01(double v) {
    if (v <= 0.0)
        return 0.0;
    if (v >= 1.0)
        return 1.0;
    return v;
}

static double dock_rounded_box_sdf(double px, double py, double w, double h, double r) {
    double hx = w * 0.5;
    double hy = h * 0.5;
    double qx = fabs(px - hx) - (hx - r);
    double qy = fabs(py - hy) - (hy - r);
    double ox = qx > 0.0 ? qx : 0.0;
    double oy = qy > 0.0 ? qy : 0.0;
    double m = qx > qy ? qx : qy;
    return sqrt(ox * ox + oy * oy) + (m < 0.0 ? m : 0.0) - r;
}

/* Draw a smooth cosine-tapered Modern top specular rim strictly inside the 1pt
 * outer border so the highlight stays crisp along the top edge and fades
 * invisibly down the upper left/right rounded walls without an abrupt cutoff. */
static void dock_surface_draw_modern_top_rim(HSUICanvas *canvas, HSUIRectPt bounds_pt,
                                             double radius_pt, HSUIColor top_hi) {
    if (!canvas || !canvas->pixels || bounds_pt.width <= 0.0 || bounds_pt.height <= 0.0 ||
        top_hi.a8 == 0) {
        return;
    }

    double sc = canvas->scale;
    int32_t x0 = hm_pt_to_px(bounds_pt.x, sc);
    int32_t y0 = hm_pt_to_px(bounds_pt.y, sc);
    int32_t x1 = hm_pt_to_px(bounds_pt.x + bounds_pt.width, sc);
    int32_t y1 = hm_pt_to_px(bounds_pt.y + bounds_pt.height, sc);
    int32_t rw = x1 - x0;
    int32_t rh = y1 - y0;

    int32_t inset_px = (int32_t)ceil(1.0 * sc);
    if (inset_px < 1)
        inset_px = 1;
    int32_t ix0 = x0 + inset_px;
    int32_t iy0 = y0 + inset_px;
    int32_t irw = rw - 2 * inset_px;
    int32_t irh = rh - 2 * inset_px;
    if (irw <= 0 || irh <= 0)
        return;

    double rad_px = (isfinite(radius_pt) && radius_pt > 0.0) ? (radius_pt * sc) : 0.0;
    if (rad_px * 2.0 > (double)rw)
        rad_px = (double)rw * 0.5;
    if (rad_px * 2.0 > (double)rh)
        rad_px = (double)rh * 0.5;
    double irad = rad_px - (double)inset_px;
    if (irad < 0.0)
        irad = 0.0;
    if (irad * 2.0 > (double)irw)
        irad = (double)irw * 0.5;
    if (irad * 2.0 > (double)irh)
        irad = (double)irh * 0.5;

    int32_t rim_px = (int32_t)floor(sc + 1e-6);
    if (rim_px < 1)
        rim_px = 1;
    if (rim_px * 2 > irh) {
        rim_px = irh / 2;
        if (rim_px < 1)
            rim_px = 1;
    }
    double bw_px = (double)rim_px;

    double fade_h = fmin((double)irh * 0.65, irad + 12.0 * sc);
    if (fade_h < bw_px + 2.0)
        fade_h = fmin((double)irh, bw_px + 2.0);
    double fade_span = fmax(1.0, fade_h - bw_px);

    int32_t max_y = (int32_t)ceil(fade_h);
    if (max_y > irh)
        max_y = irh;
    int32_t side_band = (int32_t)ceil(fmax(irad, bw_px)) + 2;

    for (int32_t y = 0; y < max_y; y++) {
        double fy = (double)y + 0.5;
        double fade = 1.0;
        if (fy > bw_px) {
            double t = dock_clamp01((fy - bw_px) / fade_span);
            fade = 0.5 * (1.0 + cos(M_PI * t));
        }
        if (fade <= 0.002)
            continue;

        bool top_strip = (fy <= bw_px + 1.5);
        for (int32_t x = 0; x < irw; x++) {
            if (!top_strip && x >= side_band && x < irw - side_band) {
                x = irw - side_band - 1;
                continue;
            }
            double fx = (double)x + 0.5;
            double sdf = dock_rounded_box_sdf(fx, fy, (double)irw, (double)irh, irad);
            double outer_cov = dock_clamp01(0.5 - sdf);
            double inner_cov = dock_clamp01(0.5 - (sdf + bw_px));
            double ring_cov = outer_cov - inner_cov;
            if (ring_cov <= 0.001)
                continue;

            uint8_t pa = (uint8_t)((double)top_hi.a8 * ring_cov * fade + 0.5);
            if (pa == 0)
                continue;
            HSUICanvasPutPixelStraightPx(canvas, ix0 + x, iy0 + y,
                                         HSUIColorFromRGBA8(top_hi.r8, top_hi.g8, top_hi.b8, pa));
        }
    }
}

void dock_surface_draw_backdrop(HSUICanvas *canvas, const HSUITheme *theme, uint32_t surface_kind,
                                HSUIRectPt bounds_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    if (bounds_pt.width <= 0.0 || bounds_pt.height <= 0.0)
        return;

    double radius = dock_surface_corner_radius_pt(surface_kind, theme);
    double max_r = fmin(bounds_pt.width, bounds_pt.height) * 0.5;
    if (radius > max_r)
        radius = max_r;

    HSUIColor base_bg =
        (surface_kind == HM_SHELL_SURFACE_MENU || surface_kind == HM_SHELL_SURFACE_TOOLTIP)
            ? theme->palette.menuBackground
            : theme->palette.windowBackground;

    if (!theme->backdropBlurEnabled) {
        /* Blur OFF (default): render anti-aliased rounded chrome directly in the
         * surface so corners are genuinely rounded even at level >= 20. */
        double alpha = (surface_kind == HM_SHELL_SURFACE_DOCK) ? (theme->dark ? 0.86 : 0.88) : 0.96;
        HSUIColor fill = HSUIColorWithAlpha(base_bg, alpha);
        HSUICanvasFillRoundedRectPt(canvas, bounds_pt, radius, fill);
    }
    /* Blur ON: leave the surface interior clear; SkyLightServer owns the
     * frosted backdrop blur and material tint. */

    double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
    HSUIColor border =
        HSUIColorWithAlpha(theme->palette.label, theme->classicBevel ? (theme->dark ? 0.26 : 0.24)
                                                                     : (theme->dark ? 0.20 : 0.16));
    HSUICanvasStrokeRoundedRectPt(canvas, bounds_pt, radius, bw, border);

    if (!theme->classicBevel) {
        /* Modern smooth top specular highlight rim inside the rounded outer border. */
        HSUIColor top_hi = HSUIColorFromRGBA8(255, 255, 255, theme->dark ? 44 : 156);
        dock_surface_draw_modern_top_rim(canvas, bounds_pt, radius, top_hi);
    } else {
        /* HarmonyShellUI pixel-aligned rounded Classic bevel (PR #41). */
        HSUIColor top_hi, bot_sh;
        HSUIThemeGetClassicBevelColors(theme, &top_hi, &bot_sh);
        HSUICanvasDrawClassicBevelPt(canvas, bounds_pt, radius, top_hi, bot_sh);
    }
}

void dock_surface_draw_pill(HSUICanvas *canvas, const HSUITheme *theme) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_DOCK,
                               HSUIRectMake(0.0, 0.0, w_pt, h_pt));
}

double dock_surface_measure_tooltip_pt(const char *utf8, const HSUITheme *theme, double scale) {
    if (!utf8 || !utf8[0])
        return 0.0;
    double font_pt = (theme && theme->valid && theme->metrics.captionFontSize > 0.0)
                         ? (theme->metrics.captionFontSize + 1.0)
                         : HM_FONT_CAPTION_PT + 1.0;
    if (font_pt < 12.0)
        font_pt = 12.0;
    double text_w = HSUICanvasMeasureText(utf8, font_pt, HSUIFontStyleMedium, scale);
    double pad_x = HM_SPACING_SM_PT;
    /* Include both horizontal padding margins plus a small safety margin for glyph
     * subpixel rounding so short labels never truncate with an ellipsis. */
    return ceil(text_w) + pad_x * 2.0 + 4.0;
}

bool dock_surface_draw_tooltip(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8) {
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

bool dock_surface_draw_ctx_menu(HSUICanvas *canvas, const HSUITheme *theme,
                                const HSUIPopoverItem *items, const HSUILayoutResult *layout,
                                const HSUIControlsState *state) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !layout || !layout->valid)
        return false;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));

    HSUITheme draw_theme = *theme;
    if (draw_theme.backdropBlurEnabled) {
        draw_theme.palette.menuBackground =
            HSUIColorWithAlpha(draw_theme.palette.menuBackground, draw_theme.dark ? 0.20 : 0.22);
    }
    return HSUIControlsDraw(canvas, &draw_theme, items, layout, state);
}

void dock_surface_draw_stack_chrome(HSUICanvas *canvas, const HSUITheme *theme, const char *title,
                                    int item_count, double pad_x_pt, double pad_y_pt,
                                    double hdr_h_pt, double cell_h_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_STACK,
                               HSUIRectMake(0.0, 0.0, w_pt, h_pt));

    double title_pt = (theme->metrics.titlebarFontSize > 0.0) ? theme->metrics.titlebarFontSize
                                                              : HM_FONT_SUBHEAD_PT;
    double cap_pt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                           : HM_FONT_CAPTION_PT;
    double body_pt =
        (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize : HM_FONT_BODY_PT;

    double cnt_w = 80.0;
    char cnt_str[32];
    snprintf(cnt_str, sizeof(cnt_str), "%d %s", item_count, item_count == 1 ? "item" : "items");

    HSUIRectPt title_box = HSUIRectMake(pad_x_pt, 2.0, fmax(1.0, w_pt - pad_x_pt * 2.0 - cnt_w),
                                        fmax(1.0, hdr_h_pt - 4.0));
    HSUIRectPt cnt_box =
        HSUIRectMake(w_pt - pad_x_pt - cnt_w, 3.5, cnt_w, fmax(1.0, hdr_h_pt - 5.5));

    HSUICanvasDrawText(canvas, title_box, title ? title : "", title_pt, HSUIFontStyleSemibold,
                       HSUITextAlignLeft, theme->palette.label, true, NULL, NULL);
    HSUICanvasDrawText(canvas, cnt_box, cnt_str, cap_pt, HSUIFontStyleRegular, HSUITextAlignRight,
                       theme->palette.secondaryLabel, true, NULL, NULL);
    HSUIColor hdr_sep = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.16 : 0.14);
    HSUICanvasDrawHairlineH(canvas, pad_x_pt, hdr_h_pt - 1.0, fmax(1.0, w_pt - pad_x_pt * 2.0),
                            hdr_sep);

    if (item_count <= 0) {
        HSUIRectPt empty_box = HSUIRectMake(pad_x_pt, hdr_h_pt + pad_y_pt,
                                            fmax(1.0, w_pt - pad_x_pt * 2.0), cell_h_pt);
        HSUICanvasDrawText(canvas, empty_box, "Folder is empty", body_pt, HSUIFontStyleRegular,
                           HSUITextAlignCenter, theme->palette.secondaryLabel, true, NULL, NULL);
    }
}

void dock_surface_draw_stack_cell_bg(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt cell_pt,
                                     bool hovered) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !hovered)
        return;
    HSUIRectPt r = HSUIRectMake(cell_pt.x + 2.0, cell_pt.y + 2.0, fmax(1.0, cell_pt.width - 4.0),
                                fmax(1.0, cell_pt.height - 4.0));
    double rad = theme->classicBevel ? 4.0 : 9.0;
    HSUIColor fill =
        HSUIColorWithAlpha(theme->palette.selectedContentBackground, theme->dark ? 0.88 : 0.90);
    HSUICanvasFillRoundedRectPt(canvas, r, rad, fill);
}

void dock_surface_draw_stack_cell_label(HSUICanvas *canvas, const HSUITheme *theme,
                                        HSUIRectPt label_pt, const char *name, bool hovered) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !name || !name[0])
        return;
    double cap_pt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                           : HM_FONT_CAPTION_PT;
    HSUIColor col = hovered
                        ? HSUIThemeContrastingInk(theme, theme->palette.selectedContentBackground)
                        : HSUIColorScaleAlpha(theme->palette.label, theme->dark ? 0.94 : 0.92);
    HSUICanvasDrawText(canvas, label_pt, name, cap_pt, HSUIFontStyleRegular, HSUITextAlignCenter,
                       col, true, NULL, NULL);
}

void dock_surface_draw_separator(HSUICanvas *canvas, const HSUITheme *theme, double x_pt,
                                 double y_pt, double height_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || height_pt <= 0.0)
        return;
    HSUIColor sep = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.32 : 0.34);
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(x_pt, y_pt, 1.0, height_pt), 0.5, sep);
}

void dock_surface_draw_separator_h(HSUICanvas *canvas, const HSUITheme *theme, double x_pt,
                                   double y_pt, double width_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || width_pt <= 0.0)
        return;
    HSUIColor sep = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.32 : 0.34);
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(x_pt, y_pt, width_pt, 1.0), 0.5, sep);
}

void dock_surface_draw_running_dot(HSUICanvas *canvas, const HSUITheme *theme, double cx_pt,
                                   double cy_pt) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid)
        return;
    HSUIColor col = HSUIColorWithAlpha(theme->palette.label, theme->dark ? 0.88 : 0.78);
    HSUICanvasFillCirclePt(canvas, cx_pt, cy_pt, 2.0, col);
}

void dock_surface_draw_badge(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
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

void dock_surface_draw_icon_pixels(HSUICanvas *canvas, HSUIRectPt dst_pt,
                                   const uint32_t *premul_bgra, int src_w, int src_h, bool pressed,
                                   bool is_classic) {
    if (!canvas || !canvas->pixels || !premul_bgra || src_w <= 0 || src_h <= 0)
        return;
    if (dst_pt.width <= 0.0 || dst_pt.height <= 0.0)
        return;

    /* Blit premultiplied icon directly without any opaque/grey rectangle behind it. */
    HSUICanvasBlitPremulBGRA(canvas, dst_pt, (const uint8_t *)premul_bgra, src_w, src_h,
                             (size_t)src_w * 4u, 1.0);
    if (pressed) {
        double rad = is_classic ? (dst_pt.width / 6.0) : (dst_pt.width * 0.22);
        HSUICanvasFillRoundedRectPt(canvas, dst_pt, rad, HSUIColorFromRGBA8(10, 16, 28, 72));
    }
}

void dock_surface_draw_squircle_icon(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt dst_pt,
                                     bool pressed, const dock_squircle_style_t *st) {
    if (!canvas || !canvas->pixels || !theme || !st)
        return;
    double sc = canvas->scale;
    int tx = (int)llround(dst_pt.x * sc);
    int ty = (int)llround(dst_pt.y * sc);
    int sz = (int)llround(dst_pt.width * sc);
    if (sz < 8)
        return;

    float half = (float)sz * 0.5f;
    float cx = (float)tx + half;
    float cy = (float)ty + half;
    float p_exp = 4.6f;
    float inv_p = 1.0f / p_exp;
    int dark_mode = theme->dark ? 1 : 0;

    /* 1. Soft diffused drop shadow below squircle */
    int pad = (int)llround(3.0 * sc);
    if (pad < 3)
        pad = 3;
    for (int y = ty - 1; y < ty + sz + pad; y++) {
        float ny = fabsf(((float)y + 0.5f - (cy + 1.8f * (float)sc)) / (half + 1.0f * (float)sc));
        if (ny > 1.22f)
            continue;
        float nyp = powf(ny, p_exp);
        for (int x = tx - pad; x < tx + sz + pad; x++) {
            float nx = fabsf(((float)x + 0.5f - cx) / (half + 0.8f * (float)sc));
            if (nx > 1.22f)
                continue;
            float r = powf(powf(nx, p_exp) + nyp, inv_p);
            if (r >= 1.15f)
                continue;
            float af = (r <= 0.88f) ? 1.0f : (1.15f - r) / 0.27f;
            af = af * af;
            uint8_t sa = (uint8_t)(af * (dark_mode ? 78.0f : 44.0f));
            HSUICanvasPutPixelStraightPx(canvas, x, y, HSUIColorFromRGBA8(6, 10, 20, sa));
        }
    }

    /* 2. Squircle body with vertical gradient + inner top specular + crisp rim */
    for (int y = ty - 1; y <= ty + sz; y++) {
        float fy = ((float)y + 0.5f - (float)ty) / (float)sz;
        float dy = ((float)y + 0.5f - cy) / (half - 0.5f);
        float ady = fabsf(dy);
        if (ady > 1.15f)
            continue;
        float adyp = powf(ady, p_exp);
        float t = fy;
        if (t < 0.0f)
            t = 0.0f;
        if (t > 1.0f)
            t = 1.0f;

        float br = (float)st->top_r + ((float)st->bot_r - (float)st->top_r) * t;
        float bg = (float)st->top_g + ((float)st->bot_g - (float)st->top_g) * t;
        float bb = (float)st->top_b + ((float)st->bot_b - (float)st->top_b) * t;

        for (int x = tx - 1; x <= tx + sz; x++) {
            float dx = ((float)x + 0.5f - cx) / (half - 0.5f);
            float adx = fabsf(dx);
            if (adx > 1.15f)
                continue;
            float r = powf(powf(adx, p_exp) + adyp, inv_p);
            float dist_px = (r - 1.0f) * (half - 0.5f);
            if (dist_px > 0.75f)
                continue;

            float cov = 1.0f;
            if (dist_px > -0.75f) {
                cov = (0.75f - dist_px) / 1.5f;
                if (cov < 0.0f)
                    cov = 0.0f;
                if (cov > 1.0f)
                    cov = 1.0f;
            }

            float rr = br, gg = bg, bb2 = bb;
            if (t < 0.48f) {
                float sheen = (1.0f - t / 0.48f) * 0.14f;
                rr = rr + (255.0f - rr) * sheen;
                gg = gg + (255.0f - gg) * sheen;
                bb2 = bb2 + (255.0f - bb2) * sheen;
            }
            if (dist_px > -1.5f && dist_px <= 0.1f) {
                if (dy < 0.0f) {
                    float rim_k = st->is_generic_app ? (dark_mode ? 0.44f : 0.65f) : 0.32f;
                    float rim = (-dy) * rim_k;
                    rr = rr + (255.0f - rr) * rim;
                    gg = gg + (255.0f - gg) * rim;
                    bb2 = bb2 + (255.0f - bb2) * rim;
                } else {
                    float shade_k = st->is_generic_app ? 0.24f : 0.18f;
                    float shade = dy * shade_k;
                    rr *= (1.0f - shade);
                    gg *= (1.0f - shade);
                    bb2 *= (1.0f - shade);
                }
            }
            if (st->is_generic_app && dist_px > -0.65f && dist_px <= 0.35f) {
                if (dark_mode) {
                    rr = rr + (255.0f - rr) * 0.22f;
                    gg = gg + (255.0f - gg) * 0.22f;
                    bb2 = bb2 + (255.0f - bb2) * 0.22f;
                } else {
                    rr *= 0.84f;
                    gg *= 0.84f;
                    bb2 *= 0.84f;
                }
            }
            if (pressed) {
                rr *= 0.80f;
                gg *= 0.80f;
                bb2 *= 0.80f;
            }
            HSUICanvasPutPixelStraightPx(canvas, x, y,
                                         HSUIColorFromRGBA8((uint8_t)fminf(255.0f, rr + 0.5f),
                                                            (uint8_t)fminf(255.0f, gg + 0.5f),
                                                            (uint8_t)fminf(255.0f, bb2 + 0.5f),
                                                            (uint8_t)(cov * 255.0f + 0.5f)));
        }
    }

    /* 3. Centered CoreUI vector symbol via HSUICanvasDrawSymbol */
    double sym_pt = dst_pt.width * (st->is_generic_app ? 0.56 : 0.52);
    if (sym_pt < 14.0)
        sym_pt = 14.0;
    double sym_cx = dst_pt.x + dst_pt.width * 0.5;
    double sym_cy = dst_pt.y + dst_pt.height * 0.5;

    if (st->is_generic_app) {
        double sx = sym_cx - sym_pt * 0.5;
        double sy = sym_cy - sym_pt * 0.5;
        double wx = sx + sym_pt * (2.5 / 24.0);
        double wy = sy + sym_pt * (4.5 / 24.0);
        double ww = sym_pt * (19.0 / 24.0);
        double wh = sym_pt * (15.0 / 24.0);
        double wr = (sym_pt >= 28.0) ? 3.0 : 2.0;
        double tbh = fmax(4.0, wh * 0.30);

        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(wx, wy + 1.5, ww, wh), wr,
                                    HSUIColorFromRGBA8(0, 0, 0, dark_mode ? 88 : 34));
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(wx, wy, ww, wh), wr,
                                    HSUIColorFromRGBA8(dark_mode ? 38 : 255, dark_mode ? 44 : 255,
                                                       dark_mode ? 56 : 255,
                                                       dark_mode ? 205 : 190));
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(wx, wy, ww, tbh), wr,
                                    HSUIColorFromRGBA8(dark_mode ? 78 : 214, dark_mode ? 88 : 222,
                                                       dark_mode ? 106 : 236,
                                                       dark_mode ? 215 : 205));
        HSUICanvasDrawHairlineH(canvas, wx + 1.0, wy + tbh, fmax(1.0, ww - 2.0),
                                HSUIColorFromRGBA8(dark_mode ? 255 : 42, dark_mode ? 255 : 52,
                                                   dark_mode ? 255 : 70, dark_mode ? 42 : 48));
        double lx = wx + ww * 0.16;
        double lw1 = ww * 0.68;
        double lw2 = ww * 0.46;
        double ly1 = wy + tbh + (wh - tbh) * 0.30;
        double ly2 = wy + tbh + (wh - tbh) * 0.62;
        double lh = (sym_pt >= 32.0) ? 2.0 : 1.0;
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(lx, ly1, lw1, lh), 0.5,
                                    HSUIColorFromRGBA8(dark_mode ? 116 : 52, dark_mode ? 178 : 114,
                                                       dark_mode ? 255 : 210,
                                                       dark_mode ? 150 : 125));
        HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(lx, ly2, lw2, lh), 0.5,
                                    HSUIColorFromRGBA8(dark_mode ? 186 : 92, dark_mode ? 196 : 104,
                                                       dark_mode ? 214 : 124,
                                                       dark_mode ? 120 : 105));
    }

    const char *sym_name = st->symbol ? st->symbol : "app.badge";
    HSUIColor sym_tint = HSUIColorFromRGBA8(st->sym_r, st->sym_g, st->sym_b, 250);
    HSUIColor shd_tint = (st->is_generic_app && !dark_mode) ? HSUIColorFromRGBA8(255, 255, 255, 140)
                                                            : HSUIColorFromRGBA8(0, 0, 0, 64);

    if (!HSUICanvasDrawSymbol(canvas, sym_cx, sym_cy + 1.0, sym_name, sym_pt, shd_tint) &&
        strcmp(sym_name, "app.badge") != 0) {
        (void)HSUICanvasDrawSymbol(canvas, sym_cx, sym_cy + 1.0, "app.badge", sym_pt, shd_tint);
    }
    if (!HSUICanvasDrawSymbol(canvas, sym_cx, sym_cy, sym_name, sym_pt, sym_tint) &&
        strcmp(sym_name, "app.badge") != 0) {
        (void)HSUICanvasDrawSymbol(canvas, sym_cx, sym_cy, "app.badge", sym_pt, sym_tint);
    }
}

void dock_surface_draw_trash_icon(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt dst_pt,
                                  bool full, bool pressed) {
    if (!canvas || !canvas->pixels || dst_pt.width <= 1.0 || dst_pt.height <= 1.0)
        return;

    double sc = canvas->scale;
    bool dark = (theme && theme->valid) ? theme->dark : false;
    float press_k = pressed ? 0.80f : 1.0f;

    /* Tapered open wastebasket centered inside dst_pt (no app squircle backdrop). */
    double cx_px = (dst_pt.x + dst_pt.width * 0.5) * sc;
    double top_y = (dst_pt.y + dst_pt.height * 0.16) * sc;
    double bot_y = (dst_pt.y + dst_pt.height * 0.90) * sc;
    double h_px = fmax(4.0, bot_y - top_y);
    double top_hw = dst_pt.width * 0.35 * sc;
    double bot_hw = dst_pt.width * 0.25 * sc;
    double rim_ry = fmax(2.0, dst_pt.height * 0.055 * sc);

    /* 1. Soft contact shadow under basket base */
    double sh_cy = bot_y + 1.5 * sc;
    double sh_rx = bot_hw * 1.08;
    double sh_ry = fmax(1.5, rim_ry * 0.72);
    int sy0 = (int)floor(sh_cy - sh_ry - 1.0);
    int sy1 = (int)ceil(sh_cy + sh_ry + 1.0);
    int sx0 = (int)floor(cx_px - sh_rx - 1.0);
    int sx1 = (int)ceil(cx_px + sh_rx + 1.0);
    for (int y = sy0; y <= sy1; y++) {
        double ny = ((double)y + 0.5 - sh_cy) / sh_ry;
        for (int x = sx0; x <= sx1; x++) {
            double nx = ((double)x + 0.5 - cx_px) / sh_rx;
            double d = sqrt(nx * nx + ny * ny);
            if (d >= 1.0)
                continue;
            double a = (1.0 - d) * (1.0 - d) * (dark ? 95.0 : 58.0);
            HSUICanvasPutPixelStraightPx(canvas, x, y, HSUIColorFromRGBA8(6, 10, 18, (uint8_t)a));
        }
    }

    /* 2. Back interior of open basket + crumpled paper balls when full */
    int py0 = (int)floor(top_y - rim_ry * 2.2);
    int py1 = (int)ceil(bot_y + rim_ry + 1.0);
    int px0 = (int)floor(cx_px - top_hw - 2.0);
    int px1 = (int)ceil(cx_px + top_hw + 2.0);

    if (full) {
        /* Draw 5 overlapping crumpled paper spheres nestled inside & peeking over the rim. */
        static const double kBalls[5][4] = {
            {-0.38, 0.04, 0.34, 0.92},
            {0.34, 0.06, 0.33, 0.88},
            {0.00, -0.05, 0.37, 0.98},
            {-0.18, 0.24, 0.30, 0.84},
            {0.20, 0.26, 0.29, 0.82},
        };
        for (int bi = 0; bi < 5; bi++) {
            double bcx = cx_px + kBalls[bi][0] * top_hw;
            double bcy = top_y + kBalls[bi][1] * h_px;
            double br = kBalls[bi][2] * top_hw;
            double shade_base = kBalls[bi][3];
            int by0 = (int)floor(bcy - br - 1.0);
            int by1 = (int)ceil(bcy + br + 1.0);
            int bx0 = (int)floor(bcx - br - 1.0);
            int bx1 = (int)ceil(bcx + br + 1.0);
            for (int y = by0; y <= by1; y++) {
                double dy = ((double)y + 0.5 - bcy) / br;
                for (int x = bx0; x <= bx1; x++) {
                    double dx = ((double)x + 0.5 - bcx) / br;
                    /* Subtle organic paper crease perturbation */
                    double ang = atan2(dy, dx);
                    double crinkle = 1.0 + 0.06 * sin(ang * 5.0 + (double)bi * 1.7) +
                                     0.04 * cos(ang * 3.0 - (double)bi);
                    double d = sqrt(dx * dx + dy * dy) / crinkle;
                    if (d > 1.05)
                        continue;
                    double cov = dock_clamp01((1.05 - d) / 0.12);
                    double light = 0.86 - 0.22 * dy - 0.10 * dx + 0.06 * sin(dx * 6.0 + dy * 5.0);
                    double v = fmin(1.0, fmax(0.55, shade_base * light)) * 252.0 * press_k;
                    uint8_t r8 = (uint8_t)v;
                    uint8_t g8 = (uint8_t)(v * 0.99);
                    uint8_t b8 = (uint8_t)(v * 0.97);
                    HSUICanvasPutPixelStraightPx(
                        canvas, x, y, HSUIColorFromRGBA8(r8, g8, b8, (uint8_t)(cov * 242.0)));
                }
            }
        }
    }

    /* 3. Tapered translucent metallic/mesh wastebasket front body */
    for (int y = py0; y <= py1; y++) {
        double fy = ((double)y + 0.5 - top_y) / h_px;
        if (fy < -0.02 || fy > 1.04)
            continue;
        double t = dock_clamp01(fy);
        double hw = top_hw + (bot_hw - top_hw) * t;
        /* Gently round the bottom corners */
        double bot_curve = 0.0;
        if (t > 0.88) {
            double bt = (t - 0.88) / 0.12;
            bot_curve = bt * bt * (bot_hw * 0.22);
            hw -= bot_curve;
        }
        if (hw <= 0.5)
            continue;

        for (int x = px0; x <= px1; x++) {
            double dx = ((double)x + 0.5) - cx_px;
            double adx = fabs(dx);
            double edge_d = adx - hw;
            if (edge_d > 0.8)
                continue;
            double cov = dock_clamp01((0.8 - edge_d) / 1.4);
            double nx = dx / hw; /* -1 .. +1 across basket width */

            /* Cylindrical metallic shading + subtle vertical wire ribs */
            double cyl = 0.78 + 0.22 * cos(nx * 1.55) - 0.14 * nx;
            double rib = 0.5 + 0.5 * cos(nx * M_PI * 7.0);
            double rib_k = 0.88 + 0.14 * rib;
            double base_lum = (dark ? 168.0 : 196.0) * cyl * rib_k * (1.0 - 0.14 * t);

            /* Crisp metallic left/right rim edges and bottom band */
            double alpha = (full ? 168.0 : 198.0);
            if (edge_d > -1.8 * sc) {
                base_lum = (dark ? 228.0 : 244.0) * (1.0 - 0.12 * t);
                alpha = 238.0;
            } else if (t > 0.88) {
                base_lum *= 0.90;
                alpha = 228.0;
            } else if (rib > 0.72) {
                alpha = fmin(232.0, alpha + 30.0);
            }

            base_lum *= press_k;
            uint8_t r8 = (uint8_t)fmin(255.0, base_lum * 0.97);
            uint8_t g8 = (uint8_t)fmin(255.0, base_lum * 0.99);
            uint8_t b8 = (uint8_t)fmin(255.0, base_lum * 1.03);
            uint8_t a8 = (uint8_t)(cov * alpha);
            HSUICanvasPutPixelStraightPx(canvas, x, y, HSUIColorFromRGBA8(r8, g8, b8, a8));
        }
    }

    /* 4. Elliptical top rim collar (gives open-basket 3D perspective) */
    int ry0 = (int)floor(top_y - rim_ry - 2.0 * sc);
    int ry1 = (int)ceil(top_y + rim_ry + 2.0 * sc);
    double rim_thick = fmax(1.4, 2.0 * sc);
    for (int y = ry0; y <= ry1; y++) {
        double dy = ((double)y + 0.5 - top_y) / rim_ry;
        for (int x = px0; x <= px1; x++) {
            double dx = ((double)x + 0.5 - cx_px) / top_hw;
            double d = sqrt(dx * dx + dy * dy);
            double dist_px = fabs(d - 1.0) * fmin(top_hw, rim_ry * 2.2);
            if (dist_px > rim_thick)
                continue;
            double cov = dock_clamp01((rim_thick - dist_px) / fmax(1.0, rim_thick * 0.55));
            double lum = ((dy > 0.0) ? (dark ? 236.0 : 248.0) : (dark ? 176.0 : 200.0)) * press_k;
            uint8_t c8 = (uint8_t)fmin(255.0, lum);
            HSUICanvasPutPixelStraightPx(canvas, x, y,
                                         HSUIColorFromRGBA8(c8, c8, (uint8_t)fmin(255.0, lum * 1.02),
                                                            (uint8_t)(cov * 246.0)));
        }
    }
}
