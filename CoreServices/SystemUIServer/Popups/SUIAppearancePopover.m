/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIAppearancePopover.h"

#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HSUI_HOST_TEST
#include "SUIAppState.h"
#endif

struct SUIAppearancePopover {
    pthread_mutex_t lock;
    SUIAppearanceBackendOps backend;

    SUIPopoverHost *host;
    bool open;

    bool dark;
    uint32_t family;
    bool blur; /* Strictly false by default; opt-in only. */

    int hoveredTarget;
    int focusedTarget;
    SUIAppearanceLayout lastLayout;
};

static uint32_t sui_appear_sanitize_family(uint32_t fam) {
    return (fam == (uint32_t)CUIHarmonyThemeFamilyClassic) ? (uint32_t)CUIHarmonyThemeFamilyClassic
                                                           : (uint32_t)CUIHarmonyThemeFamilyModern;
}

#ifndef HSUI_HOST_TEST
static void sui_appear_live_get_state(bool *outDark, uint32_t *outFamily, bool *outBlur) {
    pthread_mutex_lock(&g_sui.lock);
    if (outDark)
        *outDark = (g_sui.dark_mode != 0);
    if (outFamily)
        *outFamily = sui_appear_sanitize_family(g_sui.harmony_family);
    if (outBlur)
        *outBlur = (g_sui.harmony_blur != 0);
    pthread_mutex_unlock(&g_sui.lock);
}
#endif

static void sui_appear_live_set_dark(bool dark) {
#ifndef HSUI_HOST_TEST
    sui_apply_harmony_prefs(dark ? 1 : 0, -1, -1);
#else
    (void)dark;
#endif
}

static void sui_appear_live_set_family(uint32_t family) {
#ifndef HSUI_HOST_TEST
    sui_apply_harmony_prefs(-1, (int)sui_appear_sanitize_family(family), -1);
#else
    (void)family;
#endif
}

static void sui_appear_live_set_blur(bool enabled) {
#ifndef HSUI_HOST_TEST
    sui_apply_harmony_prefs(-1, -1, enabled ? 1 : 0);
#else
    (void)enabled;
#endif
}

static void sui_appear_live_open_settings(void) {
#ifndef HSUI_HOST_TEST
    (void)sui_open_system_settings();
#endif
}

static void sui_appear_compute_layout(const HSUITheme *theme, SUIAppearanceLayout *out) {
    memset(out, 0, sizeof(*out));
    if (!theme)
        return;

    double padX = theme->metrics.cardInset > 0.0 ? theme->metrics.cardInset : HM_SPACING_MD_PT;
    double padY = HM_SPACING_SM_PT + 2.0;
    double gapS = theme->metrics.spacingUnit > 0.0 ? theme->metrics.spacingUnit : HM_SPACING_SM_PT;
    double width = SUI_APPEARANCE_POPOVER_WIDTH_PT;
    double innerW = width - 2.0 * padX;

    out->valid = true;
    out->widthPt = width;
    out->cornerRadiusPt = hm_popover_corner_radius_pt((uint32_t)theme->family);
    out->paddingXPt = padX;
    out->paddingYPt = padY;

    double y = padY;

    /* Header row */
    out->headerRectPt = HSUIRectMake(padX, y, innerW, 22.0);
    y += 22.0 + gapS;

    out->headerSepYPt = y;
    y += 1.0 + gapS;

    /* Light / Dark side-by-side visual cards */
    double cardGap = gapS;
    double halfW = floor((innerW - cardGap) * 0.5);
    double modeCardH = 66.0;
    if (modeCardH < HM_MIN_HIT_TARGET_PT)
        modeCardH = HM_MIN_HIT_TARGET_PT;
    out->modeCards[0] = HSUIRectMake(padX, y, halfW, modeCardH);
    out->modeCards[1] =
        HSUIRectMake(padX + halfW + cardGap, y, innerW - halfW - cardGap, modeCardH);
    y += modeCardH + gapS + 2.0;

    /* Theme style heading + Modern / Classic side-by-side cards */
    out->styleHeaderPt = HSUIRectMake(padX, y, innerW, 16.0);
    y += 16.0 + HM_SPACING_XS_PT;

    double styleCardH = 34.0;
    if (styleCardH < HM_MIN_HIT_TARGET_PT)
        styleCardH = HM_MIN_HIT_TARGET_PT;
    out->styleCards[0] = HSUIRectMake(padX, y, halfW, styleCardH);
    out->styleCards[1] =
        HSUIRectMake(padX + halfW + cardGap, y, innerW - halfW - cardGap, styleCardH);
    y += styleCardH + gapS;

    /* Divider before opt-in Backdrop Blur switch */
    out->blurSepYPt = y;
    y += 1.0 + HM_SPACING_XS_PT;

    double blurRowH = 34.0;
    if (blurRowH < HM_MIN_HIT_TARGET_PT)
        blurRowH = HM_MIN_HIT_TARGET_PT;
    out->blurRowRectPt = HSUIRectMake(padX - 4.0, y, innerW + 8.0, blurRowH);
    double swW = 36.0;
    double swH = 20.0;
    out->blurSwitchRectPt = HSUIRectMake(padX + innerW - swW, y + (blurRowH - swH) * 0.5, swW, swH);
    y += blurRowH + HM_SPACING_XS_PT;

    /* Divider before Settings footer row */
    out->footerSepYPt = y;
    y += 1.0 + HM_SPACING_XS_PT;

    double rowH = 28.0;
    if (rowH < HM_MIN_HIT_TARGET_PT)
        rowH = HM_MIN_HIT_TARGET_PT;
    out->settingsRowRectPt = HSUIRectMake(padX - 4.0, y, innerW + 8.0, rowH);
    y += rowH + padY;

    out->totalHeightPt = ceil(y);

    /* Unified hit table: drawing and hit-testing consume these exact rects. */
    out->targetRectsPt[SUI_APPEAR_TARGET_LIGHT] = out->modeCards[0];
    out->targetRectsPt[SUI_APPEAR_TARGET_DARK] = out->modeCards[1];
    out->targetRectsPt[SUI_APPEAR_TARGET_MODERN] = out->styleCards[0];
    out->targetRectsPt[SUI_APPEAR_TARGET_CLASSIC] = out->styleCards[1];
    out->targetRectsPt[SUI_APPEAR_TARGET_BLUR] = out->blurRowRectPt;
    out->targetRectsPt[SUI_APPEAR_TARGET_SETTINGS] = out->settingsRowRectPt;
}

static int sui_appear_hit_test(const SUIAppearanceLayout *layout, double lx, double ly) {
    if (!layout || !layout->valid)
        return SUI_APPEAR_TARGET_NONE;
    HSUIPointPt pt = {lx, ly};
    for (int i = 0; i < SUI_APPEAR_TARGET_COUNT; i++) {
        if (HSUIRectContainsPoint(layout->targetRectsPt[i], pt))
            return i;
    }
    return SUI_APPEAR_TARGET_NONE;
}

static void sui_appear_activate_target(SUIAppearancePopover *pop, int target) {
    if (!pop || target < 0 || target >= SUI_APPEAR_TARGET_COUNT)
        return;

    SUIPopoverHost *host = NULL;
    SUIAppearanceBackendOps ops;
    bool newBlur = false;
    bool changed = false;

    pthread_mutex_lock(&pop->lock);
    host = pop->host;
    ops = pop->backend;
    switch (target) {
    case SUI_APPEAR_TARGET_LIGHT:
        changed = pop->dark;
        pop->dark = false;
        break;
    case SUI_APPEAR_TARGET_DARK:
        changed = !pop->dark;
        pop->dark = true;
        break;
    case SUI_APPEAR_TARGET_MODERN:
        changed = (pop->family != (uint32_t)CUIHarmonyThemeFamilyModern);
        pop->family = (uint32_t)CUIHarmonyThemeFamilyModern;
        break;
    case SUI_APPEAR_TARGET_CLASSIC:
        changed = (pop->family != (uint32_t)CUIHarmonyThemeFamilyClassic);
        pop->family = (uint32_t)CUIHarmonyThemeFamilyClassic;
        break;
    case SUI_APPEAR_TARGET_BLUR:
        pop->blur = !pop->blur;
        newBlur = pop->blur;
        changed = true;
        break;
    case SUI_APPEAR_TARGET_SETTINGS:
        break;
    default:
        break;
    }
    pthread_mutex_unlock(&pop->lock);

    switch (target) {
    case SUI_APPEAR_TARGET_LIGHT:
        if (changed) {
            if (ops.setDarkMode)
                ops.setDarkMode(ops.ctx, false);
            else
                sui_appear_live_set_dark(false);
        }
        break;
    case SUI_APPEAR_TARGET_DARK:
        if (changed) {
            if (ops.setDarkMode)
                ops.setDarkMode(ops.ctx, true);
            else
                sui_appear_live_set_dark(true);
        }
        break;
    case SUI_APPEAR_TARGET_MODERN:
        if (changed) {
            if (ops.setThemeFamily)
                ops.setThemeFamily(ops.ctx, (uint32_t)CUIHarmonyThemeFamilyModern);
            else
                sui_appear_live_set_family((uint32_t)CUIHarmonyThemeFamilyModern);
        }
        break;
    case SUI_APPEAR_TARGET_CLASSIC:
        if (changed) {
            if (ops.setThemeFamily)
                ops.setThemeFamily(ops.ctx, (uint32_t)CUIHarmonyThemeFamilyClassic);
            else
                sui_appear_live_set_family((uint32_t)CUIHarmonyThemeFamilyClassic);
        }
        break;
    case SUI_APPEAR_TARGET_BLUR:
        if (ops.setBackdropBlur)
            ops.setBackdropBlur(ops.ctx, newBlur);
        else
            sui_appear_live_set_blur(newBlur);
        break;
    case SUI_APPEAR_TARGET_SETTINGS:
        if (host)
            SUIPopoverHostClose(host);
        if (ops.openAppearanceSettings)
            ops.openAppearanceSettings(ops.ctx);
        else
            sui_appear_live_open_settings();
        break;
    default:
        break;
    }
}

/* ==========================================================================
 * SUIPopoverProvider Callbacks
 * ========================================================================== */

static void sui_appear_on_open(void *ctx, SUIPopoverHost *host) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop)
        return;

    SUIAppearanceBackendOps ops;
    pthread_mutex_lock(&pop->lock);
    pop->host = host;
    pop->open = true;
    pop->hoveredTarget = SUI_APPEAR_TARGET_NONE;
    pop->focusedTarget = SUI_APPEAR_TARGET_NONE;
    ops = pop->backend;
    pthread_mutex_unlock(&pop->lock);

    bool d = false;
    uint32_t f = (uint32_t)CUIHarmonyThemeFamilyModern;
    bool b = false;
    if (ops.getState) {
        ops.getState(ops.ctx, &d, &f, &b);
        pthread_mutex_lock(&pop->lock);
        pop->dark = d;
        pop->family = sui_appear_sanitize_family(f);
        pop->blur = b;
        pthread_mutex_unlock(&pop->lock);
    } else {
#ifndef HSUI_HOST_TEST
        sui_appear_live_get_state(&d, &f, &b);
        pthread_mutex_lock(&pop->lock);
        pop->dark = d;
        pop->family = sui_appear_sanitize_family(f);
        pop->blur = b;
        pthread_mutex_unlock(&pop->lock);
#endif
    }
}

static void sui_appear_on_close(void *ctx) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->open = false;
    pop->hoveredTarget = SUI_APPEAR_TARGET_NONE;
    pop->focusedTarget = SUI_APPEAR_TARGET_NONE;
    pthread_mutex_unlock(&pop->lock);
}

static void sui_appear_measure(void *ctx, const HSUITheme *theme, int *outWidthPt,
                               int *outHeightPt) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop || !theme)
        return;
    SUIAppearanceLayout layout;
    sui_appear_compute_layout(theme, &layout);
    pthread_mutex_lock(&pop->lock);
    pop->lastLayout = layout;
    pthread_mutex_unlock(&pop->lock);
    if (outWidthPt)
        *outWidthPt = (int)ceil(layout.widthPt);
    if (outHeightPt)
        *outHeightPt = (int)ceil(layout.totalHeightPt);
}

static void sui_appear_draw_card(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt rect,
                                 const char *symbolName, const char *label, bool active,
                                 bool hovered, bool focused, bool compact) {
    double rad = theme->metrics.cardCornerRadius > 0.0 ? theme->metrics.cardCornerRadius
                                                       : HM_CORNER_RADIUS_CONTROL_PT;
    if (compact && theme->metrics.controlCornerRadius > 0.0)
        rad = theme->metrics.controlCornerRadius;

    HSUIColor fill = active ? theme->palette.accent : theme->palette.controlBackground;
    if (!active && hovered)
        fill = HSUIColorWithAlpha(theme->palette.selectedContentBackground, 0.28);
    HSUICanvasFillRoundedRectPt(canvas, rect, rad, fill);

    if (theme->classicBevel && theme->metrics.classicBevelStrength > 0.0) {
        double s = theme->metrics.classicBevelStrength;
        HSUICanvasDrawClassicBevelPt(canvas, rect, rad,
                                     HSUIColorWithAlpha(theme->palette.windowBackground, 0.35 * s),
                                     HSUIColorWithAlpha(theme->palette.separator, 0.50 * s));
    }

    HSUIColor border = active ? theme->palette.accent : theme->palette.separator;
    HSUICanvasStrokeRoundedRectPt(canvas, rect, rad, active ? 1.5 : 1.0, border);

    if (focused) {
        HSUIRectPt focusRect =
            HSUIRectMake(rect.x - 1.5, rect.y - 1.5, rect.width + 3.0, rect.height + 3.0);
        HSUICanvasStrokeRoundedRectPt(canvas, focusRect, rad + 1.5, 1.5,
                                      theme->palette.keyboardFocusIndicator);
    }

    HSUIColor ink =
        active ? HSUIThemeContrastingInk(theme, theme->palette.accent) : theme->palette.label;

    if (!compact) {
        double cx = rect.x + rect.width * 0.5;
        (void)HSUICanvasDrawSymbol(canvas, cx, rect.y + 24.0, symbolName, 18.0, ink);
        HSUIRectPt lblBox = HSUIRectMake(rect.x + 6.0, rect.y + 42.0, rect.width - 12.0, 18.0);
        HSUICanvasDrawText(canvas, lblBox, label, HM_FONT_BODY_PT - 1.0, HSUIFontStyleSemibold,
                           HSUITextAlignCenter, ink, true, NULL, NULL);
    } else {
        double cy = rect.y + rect.height * 0.5;
        (void)HSUICanvasDrawSymbol(canvas, rect.x + 16.0, cy, symbolName, 13.5, ink);
        HSUIRectPt lblBox = HSUIRectMake(rect.x + 28.0, rect.y, rect.width - 34.0, rect.height);
        HSUICanvasDrawText(canvas, lblBox, label, HM_FONT_BODY_PT - 1.0, HSUIFontStyleSemibold,
                           HSUITextAlignLeft, ink, true, NULL, NULL);
    }
}

static void sui_appear_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt,
                            int heightPt) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop || !canvas || !theme || !theme->valid)
        return;
    (void)widthPt;
    (void)heightPt;

    SUIAppearanceLayout layout;
    sui_appear_compute_layout(theme, &layout);

    bool dark = false;
    uint32_t family = (uint32_t)CUIHarmonyThemeFamilyModern;
    bool blur = false;
    int hovered = SUI_APPEAR_TARGET_NONE;
    int focused = SUI_APPEAR_TARGET_NONE;

    pthread_mutex_lock(&pop->lock);
    pop->lastLayout = layout;
    dark = pop->dark;
    family = pop->family;
    blur = pop->blur;
    hovered = pop->hoveredTarget;
    focused = pop->focusedTarget;
    pthread_mutex_unlock(&pop->lock);

    HSUIRectPt bounds = HSUIRectMake(0.0, 0.0, layout.widthPt, layout.totalHeightPt);
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));

    HSUIColor bg = theme->palette.menuBackground;
    if (!theme->backdropBlurEnabled && bg.a < 0.96)
        bg = HSUIColorWithAlpha(bg, 0.96);
    HSUICanvasFillRoundedRectPt(canvas, bounds, layout.cornerRadiusPt, bg);

    if (theme->classicBevel && theme->metrics.classicBevelStrength > 0.0) {
        double s = theme->metrics.classicBevelStrength;
        HSUICanvasDrawClassicBevelPt(canvas, bounds, layout.cornerRadiusPt,
                                     HSUIColorWithAlpha(theme->palette.windowBackground, 0.35 * s),
                                     HSUIColorWithAlpha(theme->palette.separator, 0.55 * s));
    }

    double borderW = theme->metrics.borderWidth > 0.0 ? theme->metrics.borderWidth : 1.0;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout.cornerRadiusPt, borderW,
                                  theme->palette.separator);

    /* Header */
    double hCy = layout.headerRectPt.y + layout.headerRectPt.height * 0.5;
    (void)HSUICanvasDrawSymbol(canvas, layout.headerRectPt.x + 8.0, hCy,
                               dark ? "moon.fill" : "sun.max.fill", 14.5, theme->palette.label);
    const char *modeLabel = dark ? "Dark" : "Light";
    double modeW =
        HSUICanvasMeasureText(modeLabel, HM_FONT_CAPTION_PT, HSUIFontStyleSemibold, canvas->scale);
    HSUIRectPt titleBox =
        HSUIRectMake(layout.headerRectPt.x + 22.0, layout.headerRectPt.y,
                     layout.headerRectPt.width - 26.0 - modeW, layout.headerRectPt.height);
    HSUICanvasDrawText(canvas, titleBox, "Appearance", HM_FONT_BODY_PT, HSUIFontStyleSemibold,
                       HSUITextAlignLeft, theme->palette.label, true, NULL, NULL);
    HSUIRectPt modeBox = HSUIRectMake(layout.headerRectPt.x + layout.headerRectPt.width - modeW,
                                      layout.headerRectPt.y, modeW, layout.headerRectPt.height);
    HSUICanvasDrawText(canvas, modeBox, modeLabel, HM_FONT_CAPTION_PT, HSUIFontStyleSemibold,
                       HSUITextAlignRight, theme->palette.secondaryLabel, false, NULL, NULL);

    HSUICanvasDrawHairlineH(canvas, layout.paddingXPt, layout.headerSepYPt,
                            layout.widthPt - 2.0 * layout.paddingXPt, theme->palette.separator);

    /* Light & Dark visual cards */
    sui_appear_draw_card(canvas, theme, layout.modeCards[0], "sun.max.fill", "Light", !dark,
                         hovered == SUI_APPEAR_TARGET_LIGHT, focused == SUI_APPEAR_TARGET_LIGHT,
                         false);
    sui_appear_draw_card(canvas, theme, layout.modeCards[1], "moon.fill", "Dark", dark,
                         hovered == SUI_APPEAR_TARGET_DARK, focused == SUI_APPEAR_TARGET_DARK,
                         false);

    /* Theme Style cards: Modern vs Classic */
    HSUICanvasDrawText(canvas, layout.styleHeaderPt, "Theme Style", HM_FONT_CAPTION_PT,
                       HSUIFontStyleSemibold, HSUITextAlignLeft, theme->palette.secondaryLabel,
                       true, NULL, NULL);
    bool isClassic = (family == (uint32_t)CUIHarmonyThemeFamilyClassic);
    sui_appear_draw_card(canvas, theme, layout.styleCards[0], "sparkles", "Modern", !isClassic,
                         hovered == SUI_APPEAR_TARGET_MODERN, focused == SUI_APPEAR_TARGET_MODERN,
                         true);
    sui_appear_draw_card(canvas, theme, layout.styleCards[1], "paintbrush.fill", "Classic",
                         isClassic, hovered == SUI_APPEAR_TARGET_CLASSIC,
                         focused == SUI_APPEAR_TARGET_CLASSIC, true);

    /* Opt-in Backdrop Blur switch row (OFF by default) */
    HSUICanvasDrawHairlineH(canvas, layout.paddingXPt, layout.blurSepYPt,
                            layout.widthPt - 2.0 * layout.paddingXPt, theme->palette.separator);

    double rowRad = theme->metrics.controlCornerRadius > 0.0 ? theme->metrics.controlCornerRadius
                                                             : HM_CORNER_RADIUS_CONTROL_PT;
    if (hovered == SUI_APPEAR_TARGET_BLUR) {
        HSUICanvasFillRoundedRectPt(
            canvas, layout.blurRowRectPt, rowRad,
            HSUIColorWithAlpha(theme->palette.selectedContentBackground, 0.16));
    }
    if (focused == SUI_APPEAR_TARGET_BLUR) {
        HSUICanvasStrokeRoundedRectPt(canvas, layout.blurRowRectPt, rowRad, 1.5,
                                      theme->palette.keyboardFocusIndicator);
    }

    double blurLabelW = layout.blurSwitchRectPt.x - (layout.paddingXPt + 6.0);
    HSUIRectPt blurTitleBox =
        HSUIRectMake(layout.paddingXPt, layout.blurRowRectPt.y + 3.0, blurLabelW, 15.0);
    HSUIRectPt blurSubBox =
        HSUIRectMake(layout.paddingXPt, layout.blurRowRectPt.y + 18.0, blurLabelW, 13.0);
    HSUICanvasDrawText(canvas, blurTitleBox, "Backdrop Blur", HM_FONT_BODY_PT - 0.5,
                       HSUIFontStyleMedium, HSUITextAlignLeft, theme->palette.label, true, NULL,
                       NULL);
    HSUICanvasDrawText(canvas, blurSubBox, blur ? "Enabled (opt-in)" : "Off by default",
                       HM_FONT_CAPTION_PT - 0.5, HSUIFontStyleRegular, HSUITextAlignLeft,
                       theme->palette.secondaryLabel, true, NULL, NULL);

    /* Pill switch drawn strictly from live theme tokens (matches HSUIControls switch) */
    HSUIRectPt sw = layout.blurSwitchRectPt;
    double swRad = sw.height * 0.5;
    HSUIColor trackFill =
        blur ? theme->palette.accent
             : HSUIColorScaleAlpha(theme->palette.separator, theme->dark ? 0.90 : 0.78);
    HSUICanvasFillRoundedRectPt(canvas, sw, swRad, trackFill);
    HSUICanvasStrokeRoundedRectPt(
        canvas, sw, swRad, 1.0,
        blur ? theme->palette.accent
             : HSUIColorScaleAlpha(theme->palette.secondaryLabel, theme->dark ? 0.55 : 0.45));
    double knobR = (sw.height - 4.0) * 0.5;
    double knobCx = blur ? (sw.x + sw.width - 2.0 - knobR) : (sw.x + 2.0 + knobR);
    double knobCy = sw.y + sw.height * 0.5;
    HSUIColor knobFill = theme->dark ? theme->palette.label : theme->palette.controlBackground;
    HSUICanvasFillCirclePt(canvas, knobCx, knobCy, knobR, knobFill);

    /* Footer separator + Settings row */
    HSUICanvasDrawHairlineH(canvas, layout.paddingXPt, layout.footerSepYPt,
                            layout.widthPt - 2.0 * layout.paddingXPt, theme->palette.separator);

    HSUIColor setTextInk = theme->palette.label;
    HSUIColor setIconInk = theme->palette.secondaryLabel;
    if (hovered == SUI_APPEAR_TARGET_SETTINGS) {
        HSUICanvasFillRoundedRectPt(canvas, layout.settingsRowRectPt, rowRad,
                                    theme->palette.selectedContentBackground);
        setTextInk = HSUIThemeContrastingInk(theme, theme->palette.selectedContentBackground);
        setIconInk = setTextInk;
    }
    if (focused == SUI_APPEAR_TARGET_SETTINGS) {
        HSUICanvasStrokeRoundedRectPt(canvas, layout.settingsRowRectPt, rowRad, 1.5,
                                      theme->palette.keyboardFocusIndicator);
    }

    double sCy = layout.settingsRowRectPt.y + layout.settingsRowRectPt.height * 0.5;
    (void)HSUICanvasDrawSymbol(canvas, layout.settingsRowRectPt.x + 12.0, sCy, "gearshape", 13.5,
                               setIconInk);
    HSUIRectPt settingsText =
        HSUIRectMake(layout.settingsRowRectPt.x + 26.0, layout.settingsRowRectPt.y,
                     layout.settingsRowRectPt.width - 32.0, layout.settingsRowRectPt.height);
    HSUICanvasDrawText(canvas, settingsText, "Appearance Settings...", HM_FONT_BODY_PT,
                       HSUIFontStyleRegular, HSUITextAlignLeft, setTextInk, true, NULL, NULL);
}

static bool sui_appear_pointer_down(void *ctx, double lx, double ly, bool *outCaptured) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop)
        return false;
    if (outCaptured)
        *outCaptured = false;

    int hit = SUI_APPEAR_TARGET_NONE;
    pthread_mutex_lock(&pop->lock);
    hit = sui_appear_hit_test(&pop->lastLayout, lx, ly);
    if (hit != SUI_APPEAR_TARGET_NONE)
        pop->focusedTarget = hit;
    pthread_mutex_unlock(&pop->lock);

    if (hit != SUI_APPEAR_TARGET_NONE) {
        sui_appear_activate_target(pop, hit);
        return (hit != SUI_APPEAR_TARGET_SETTINGS);
    }
    return false;
}

static bool sui_appear_pointer_move(void *ctx, double lx, double ly, bool dragging) {
    (void)dragging;
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop)
        return false;

    bool changed = false;
    pthread_mutex_lock(&pop->lock);
    int hit = sui_appear_hit_test(&pop->lastLayout, lx, ly);
    if (hit != pop->hoveredTarget) {
        pop->hoveredTarget = hit;
        changed = true;
    }
    pthread_mutex_unlock(&pop->lock);
    return changed;
}

static bool sui_appear_key_down(void *ctx, uint32_t hidUsage, uint32_t modifiers) {
    (void)modifiers;
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop)
        return false;

    /* Esc (0x29): let SUIPopoverHost dismiss. */
    if (hidUsage == 0x29)
        return false;

    /* Left/Right/Up/Down/Tab cycle focus across the 6 interactive controls. */
    if (hidUsage == 0x4F || hidUsage == 0x51 || hidUsage == 0x2B) {
        pthread_mutex_lock(&pop->lock);
        if (pop->focusedTarget < 0)
            pop->focusedTarget = SUI_APPEAR_TARGET_LIGHT;
        else
            pop->focusedTarget = (pop->focusedTarget + 1) % SUI_APPEAR_TARGET_COUNT;
        pthread_mutex_unlock(&pop->lock);
        return true;
    }
    if (hidUsage == 0x50 || hidUsage == 0x52) {
        pthread_mutex_lock(&pop->lock);
        if (pop->focusedTarget <= 0)
            pop->focusedTarget = SUI_APPEAR_TARGET_COUNT - 1;
        else
            pop->focusedTarget -= 1;
        pthread_mutex_unlock(&pop->lock);
        return true;
    }

    /* Return (0x28/0x58) or Space (0x2C) activates the focused control. */
    if (hidUsage == 0x28 || hidUsage == 0x58 || hidUsage == 0x2C) {
        int target = SUI_APPEAR_TARGET_NONE;
        pthread_mutex_lock(&pop->lock);
        target = pop->focusedTarget;
        pthread_mutex_unlock(&pop->lock);
        if (target != SUI_APPEAR_TARGET_NONE) {
            sui_appear_activate_target(pop, target);
            return true;
        }
    }
    return false;
}

static void sui_appear_theme_changed(void *ctx, const HSUITheme *theme) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)ctx;
    if (!pop || !theme || !theme->valid)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->dark = theme->dark;
    pop->family = sui_appear_sanitize_family((uint32_t)theme->family);
    pop->blur = theme->backdropBlurEnabled;
    pthread_mutex_unlock(&pop->lock);
}

/* ==========================================================================
 * Public Lifecycle & Inspection API
 * ========================================================================== */

SUIAppearancePopover *SUIAppearancePopoverCreate(const SUIAppearancePopoverConfig *config) {
    SUIAppearancePopover *pop = (SUIAppearancePopover *)calloc(1, sizeof(SUIAppearancePopover));
    if (!pop)
        return NULL;
    pthread_mutex_init(&pop->lock, NULL);
    pop->hoveredTarget = SUI_APPEAR_TARGET_NONE;
    pop->focusedTarget = SUI_APPEAR_TARGET_NONE;
    pop->family = (uint32_t)CUIHarmonyThemeFamilyModern;
    pop->blur = false; /* Strictly OFF by default. */
    if (config) {
        if (config->backend)
            pop->backend = *config->backend;
        pop->dark = config->initialDark;
        pop->family = sui_appear_sanitize_family(config->initialFamily);
        pop->blur = config->initialBlur;
    }
    return pop;
}

void SUIAppearancePopoverDestroy(SUIAppearancePopover *popover) {
    if (!popover)
        return;
    pthread_mutex_destroy(&popover->lock);
    free(popover);
}

SUIPopoverProvider SUIAppearancePopoverMakeProvider(SUIAppearancePopover *popover) {
    SUIPopoverProvider p;
    memset(&p, 0, sizeof(p));
    p.ctx = popover;
    p.onOpen = sui_appear_on_open;
    p.onClose = sui_appear_on_close;
    p.measure = sui_appear_measure;
    p.draw = sui_appear_draw;
    p.pointerDown = sui_appear_pointer_down;
    p.pointerMove = sui_appear_pointer_move;
    p.keyDown = sui_appear_key_down;
    p.themeChanged = sui_appear_theme_changed;
    return p;
}

bool SUIAppearancePopoverIsDark(const SUIAppearancePopover *popover) {
    if (!popover)
        return false;
    SUIAppearancePopover *mut = (SUIAppearancePopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool v = mut->dark;
    pthread_mutex_unlock(&mut->lock);
    return v;
}

uint32_t SUIAppearancePopoverGetFamily(const SUIAppearancePopover *popover) {
    if (!popover)
        return (uint32_t)CUIHarmonyThemeFamilyModern;
    SUIAppearancePopover *mut = (SUIAppearancePopover *)popover;
    pthread_mutex_lock(&mut->lock);
    uint32_t v = mut->family;
    pthread_mutex_unlock(&mut->lock);
    return v;
}

bool SUIAppearancePopoverIsBackdropBlurEnabled(const SUIAppearancePopover *popover) {
    if (!popover)
        return false;
    SUIAppearancePopover *mut = (SUIAppearancePopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool v = mut->blur;
    pthread_mutex_unlock(&mut->lock);
    return v;
}

bool SUIAppearancePopoverGetLastLayout(const SUIAppearancePopover *popover,
                                       SUIAppearanceLayout *outLayout) {
    if (!popover || !outLayout)
        return false;
    SUIAppearancePopover *mut = (SUIAppearancePopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool valid = mut->lastLayout.valid;
    if (valid)
        *outLayout = mut->lastLayout;
    pthread_mutex_unlock(&mut->lock);
    return valid;
}
