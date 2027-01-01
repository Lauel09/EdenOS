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
    /* Modern non-High-Contrast surfaces let SkyLightServer's backdrop material
     * provide the Golden Gate translucent glass (Clear, Frosted, or Tinted),
     * keeping a subtle 22% surface wash so interior pixels stay legible in
     * offscreen tests and combine with SkyLight's popover/menu tint (~58-60%
     * total). High Contrast / Reduce Transparency paints a solid opaque surface. */
    if (!theme->highContrast) {
        bg = HSUIColorWithAlpha(bg, 0.22);
    } else {
        bg = HSUIColorWithAlpha(bg, 1.0);
    }
    HSUICanvasFillRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bg);

    double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bw,
                                  theme->palette.separator);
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
