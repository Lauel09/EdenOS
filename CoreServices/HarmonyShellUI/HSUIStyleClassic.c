/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "HSUIStyle.h"

#include <eden/HarmonyMetrics.h>

static void hsui_classic_draw_surface_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                             HSUIRectPt bounds, double radiusPt) {
    if (!canvas || !theme || theme->metrics.bevelStrength <= 0.0)
        return;
    HSUIColor topHi, botSh;
    HSUIThemeGetBevelColors(theme, &topHi, &botSh);
    HSUICanvasDrawClassicBevelPt(canvas, bounds, radiusPt, topHi, botSh);
}

static void hsui_classic_draw_surface_chrome(HSUICanvas *canvas, const HSUITheme *theme,
                                             const HSUILayoutResult *layout) {
    if (!canvas || !theme || !layout)
        return;
    HSUIRectPt bounds = HSUIRectMake(0.0, 0.0, layout->widthPt, layout->totalHeightPt);
    HSUIColor bg = (layout->surfaceKind == HM_SHELL_SURFACE_MENU) ? theme->palette.menuBackground
                                                                  : theme->palette.windowBackground;
    HSUICanvasFillRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bg);

    double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bw,
                                  theme->palette.controlButtonBorder);

    hsui_classic_draw_surface_accent(canvas, theme, bounds, layout->cornerRadiusPt);
}

static void hsui_classic_draw_textfield_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                               HSUIRectPt box, double radiusPt) {
    if (!canvas || !theme || theme->metrics.bevelStrength <= 0.0)
        return;
    HSUIColor topSh = theme->dark ? HSUIColorScaleAlpha(theme->palette.underPageBackground, 0.75)
                                  : HSUIColorScaleAlpha(theme->palette.separator, 0.70);
    HSUIColor botHi = theme->dark ? HSUIColorScaleAlpha(theme->palette.label, 0.12)
                                  : HSUIColorScaleAlpha(theme->palette.underPageBackground, 0.50);
    HSUICanvasDrawClassicBevelPt(canvas, box, radiusPt, topSh, botHi);
}

static void hsui_classic_draw_button_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                            HSUIRectPt box, double radiusPt, bool active) {
    if (active)
        return;
    hsui_classic_draw_surface_accent(canvas, theme, box, radiusPt);
}

static double hsui_classic_pill_badge_radius_pt(const HSUITheme *theme, double sidePt) {
    (void)sidePt;
    if (theme && theme->metrics.controlCornerRadius > 0.0)
        return theme->metrics.controlCornerRadius;
    return HM_CORNER_RADIUS_CONTROL_PT;
}

const HSUIStyleOps kHSUIStyleClassic = {
    .name = "classic",
    .drawSurfaceChrome = hsui_classic_draw_surface_chrome,
    .drawSurfaceAccent = hsui_classic_draw_surface_accent,
    .drawTextFieldAccent = hsui_classic_draw_textfield_accent,
    .drawButtonAccent = hsui_classic_draw_button_accent,
    .pillBadgeRadiusPt = hsui_classic_pill_badge_radius_pt,
};
