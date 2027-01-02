/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "HSUIStyle.h"

#include <eden/HarmonyMetrics.h>

static void hsui_modern_draw_surface_chrome(HSUICanvas *canvas, const HSUITheme *theme,
                                            const HSUILayoutResult *layout) {
    if (!canvas || !theme || !layout)
        return;
    HSUIRectPt bounds = HSUIRectMake(0.0, 0.0, layout->widthPt, layout->totalHeightPt);
    HSUIColor bg = (layout->surfaceKind == HM_SHELL_SURFACE_MENU) ? theme->palette.menuBackground
                                                                  : theme->palette.windowBackground;
    /* Modern non-High-Contrast popovers and menus let SkyLightServer's 3-pass
     * Gaussian backdrop blur + material tint provide the clean macOS glass
     * surface with no muddy client wash. High Contrast / Reduce Transparency
     * paints a solid opaque surface. */
    if (!theme->highContrast) {
        /* Ultra-subtle 6% glass wash keeps interior pixels non-zero for
         * offscreen hit/alpha tests while letting SkyLight's 3-pass Gaussian
         * blur + material tint dominate the visual surface. */
        HSUICanvasFillRoundedRectPt(canvas, bounds, layout->cornerRadiusPt,
                                    HSUIColorWithAlpha(bg, 0.06));
        HSUIColor rim = theme->dark ? HSUIColorFromRGBA8(255, 255, 255, 42)
                                    : HSUIColorFromRGBA8(255, 255, 255, 132);
        HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, 1.0, rim);
    } else {
        bg = HSUIColorWithAlpha(bg, 1.0);
        HSUICanvasFillRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bg);
        double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
        HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bw,
                                      theme->palette.separator);
    }
}

static void hsui_modern_draw_surface_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                            HSUIRectPt bounds, double radiusPt) {
    (void)canvas;
    (void)theme;
    (void)bounds;
    (void)radiusPt;
}

static void hsui_modern_draw_textfield_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                              HSUIRectPt box, double radiusPt) {
    (void)canvas;
    (void)theme;
    (void)box;
    (void)radiusPt;
}

static void hsui_modern_draw_button_accent(HSUICanvas *canvas, const HSUITheme *theme,
                                           HSUIRectPt box, double radiusPt, bool active) {
    (void)canvas;
    (void)theme;
    (void)box;
    (void)radiusPt;
    (void)active;
}

static double hsui_modern_pill_badge_radius_pt(const HSUITheme *theme, double sidePt) {
    (void)theme;
    return sidePt * 0.5;
}

const HSUIStyleOps kHSUIStyleModern = {
    .name = "modern",
    .drawSurfaceChrome = hsui_modern_draw_surface_chrome,
    .drawSurfaceAccent = hsui_modern_draw_surface_accent,
    .drawTextFieldAccent = hsui_modern_draw_textfield_accent,
    .drawButtonAccent = hsui_modern_draw_button_accent,
    .pillBadgeRadiusPt = hsui_modern_pill_badge_radius_pt,
};
