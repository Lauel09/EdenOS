/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIHudOSD.m -- Harmony brightness / volume OSD HUD indicator.
 */

#include "SUIHudOSD.h"

#include <CoreFoundation/CoreFoundation.h>
#include <HarmonyShellUI/HSUIStyle.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct SUIHudOSD {
    pthread_mutex_t lock;
    HSUISurfaceWindowOps windowOps;
    bool hasCustomWindowOps;
    HSUISurfaceWindow *window;
    HSUITheme theme;
    bool hasTheme;
    bool locked;
    int displayWidthPt;
    int displayHeightPt;
    double backingScale;
    SUIHudState state;
    SUIHudLayout layout;
    CFRunLoopTimerRef dismissTimer;
    CFRunLoopRef timerRunLoop;
};

static uint64_t sui_hud_now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

float SUIHudClampLevel(float level) {
    if (!isfinite(level) || level <= 0.0f)
        return 0.0f;
    if (level >= 1.0f)
        return 1.0f;
    return level;
}

int SUIHudComputeFilledSegments(float level, bool muted) {
    if (muted)
        return 0;
    float clamped = SUIHudClampLevel(level);
    if (clamped <= 0.001f)
        return 0;
    int filled = (int)llroundf(clamped * (float)SUI_HUD_SEGMENT_COUNT);
    if (filled < 0)
        filled = 0;
    if (filled > SUI_HUD_SEGMENT_COUNT)
        filled = SUI_HUD_SEGMENT_COUNT;
    return filled;
}

const char *SUIHudSymbolForKind(SUIHudKind kind, float level, bool muted) {
    float clamped = SUIHudClampLevel(level);
    switch (kind) {
    case SUI_HUD_DISPLAY_BRIGHTNESS:
        return (clamped < 0.35f) ? "sun.min.fill" : "sun.max.fill";
    case SUI_HUD_KEYBOARD_BRIGHTNESS:
        return "keyboard";
    case SUI_HUD_MUTE:
        return "speaker.slash.fill";
    case SUI_HUD_SCREENSHOT:
        return "camera.fill";
    case SUI_HUD_VOLUME:
    default:
        if (muted)
            return "speaker.slash.fill";
        if (clamped > 0.66f)
            return "speaker.wave.3.fill";
        if (clamped > 0.33f)
            return "speaker.wave.2.fill";
        if (clamped > 0.02f)
            return "speaker.wave.1.fill";
        return "speaker.fill";
    }
}

const char *SUIHudLabelForKind(SUIHudKind kind, bool muted) {
    switch (kind) {
    case SUI_HUD_DISPLAY_BRIGHTNESS:
        return "Display";
    case SUI_HUD_KEYBOARD_BRIGHTNESS:
        return "Keyboard";
    case SUI_HUD_MUTE:
        return "Muted";
    case SUI_HUD_SCREENSHOT:
        return "Screenshot";
    case SUI_HUD_VOLUME:
    default:
        return muted ? "Muted" : "Sound";
    }
}

void SUIHudStateInit(SUIHudState *state, uint64_t timeoutNs) {
    if (!state)
        return;
    memset(state, 0, sizeof(*state));
    state->timeoutNs = (timeoutNs > 0) ? timeoutNs : SUI_HUD_DEFAULT_TIMEOUT_NS;
}

void SUIHudStateShow(SUIHudState *state, SUIHudKind kind, float level, bool muted, uint64_t nowNs) {
    if (!state)
        return;
    if (state->timeoutNs == 0)
        state->timeoutNs = SUI_HUD_DEFAULT_TIMEOUT_NS;
    bool effectiveMuted = muted || (kind == SUI_HUD_MUTE);
    state->kind = kind;
    state->level = SUIHudClampLevel(level);
    state->muted = effectiveMuted;
    state->filledSegments = SUIHudComputeFilledSegments(state->level, effectiveMuted);
    state->visible = true;
    state->lastShowNs = nowNs;
    state->dismissAtNs = nowNs + state->timeoutNs;
    state->showCount++;
}

bool SUIHudStateTick(SUIHudState *state, uint64_t nowNs) {
    if (!state || !state->visible)
        return false;
    if (nowNs >= state->dismissAtNs) {
        state->visible = false;
        state->dismissCount++;
        return true;
    }
    return false;
}

void SUIHudStateHide(SUIHudState *state) {
    if (!state || !state->visible)
        return;
    state->visible = false;
    state->dismissCount++;
}

void SUIHudComputeRectForMenuBarPt(int displayWidthPt, int displayHeightPt, double widthPt,
                                   double heightPt, double menuBarHeightPt, double *outXPt,
                                   double *outYPt) {
    double dw = (displayWidthPt > 0) ? (double)displayWidthPt : 1280.0;
    double dh = (displayHeightPt > 0) ? (double)displayHeightPt : 800.0;
    double mbPt = (menuBarHeightPt > 0.0) ? menuBarHeightPt : HM_MENUBAR_HEIGHT_PT;
    double x = floor((dw - widthPt) * 0.5);
    /* Lower-third centered placement (~78% height). */
    double y = floor(dh * 0.78 - heightPt * 0.5);
    double margin = HM_SPACING_LG_PT;
    if (x + widthPt > dw - margin)
        x = dw - widthPt - margin;
    if (x < margin)
        x = margin;
    if (y + heightPt > dh - margin)
        y = dh - heightPt - margin;
    if (y < mbPt + margin)
        y = mbPt + margin;
    if (outXPt)
        *outXPt = x;
    if (outYPt)
        *outYPt = y;
}

void SUIHudComputeRectPt(int displayWidthPt, int displayHeightPt, double widthPt, double heightPt,
                         double *outXPt, double *outYPt) {
    SUIHudComputeRectForMenuBarPt(displayWidthPt, displayHeightPt, widthPt, heightPt,
                                  HM_MENUBAR_HEIGHT_PT, outXPt, outYPt);
}

void SUIHudComputeLayout(const HSUITheme *theme, SUIHudLayout *outLayout) {
    if (!outLayout)
        return;
    memset(outLayout, 0, sizeof(*outLayout));
    outLayout->valid = true;
    outLayout->widthPt = SUI_HUD_WIDTH_PT;
    outLayout->heightPt = SUI_HUD_HEIGHT_PT;

    double cr = HSUIThemeCornerRadiusForSurface(theme, HM_SHELL_SURFACE_POPOVER);
    if (cr <= 0.0)
        cr = 12.0;
    outLayout->cornerRadiusPt = cr;

    double padX = HM_SPACING_LG_PT;
    double padY = HM_SPACING_MD_PT;
    double innerW = outLayout->widthPt - 2.0 * padX;

    outLayout->iconSizePt = 24.0;
    outLayout->iconBoxPt = HSUIRectMake(padX, padY, 28.0, 28.0);
    outLayout->iconCenterXPt = outLayout->iconBoxPt.x + outLayout->iconBoxPt.width * 0.5;
    outLayout->iconCenterYPt = outLayout->iconBoxPt.y + outLayout->iconBoxPt.height * 0.5;

    outLayout->labelRectPt =
        HSUIRectMake(padX + 36.0, padY, innerW - 36.0, 28.0);

    double meterY = outLayout->heightPt - padY - 10.0;
    double meterH = 8.0;
    double gap = 3.0;
    double segW =
        floor((innerW - gap * (double)(SUI_HUD_SEGMENT_COUNT - 1)) / (double)SUI_HUD_SEGMENT_COUNT);
    if (segW < 4.0)
        segW = 4.0;
    double totalMeterW =
        segW * (double)SUI_HUD_SEGMENT_COUNT + gap * (double)(SUI_HUD_SEGMENT_COUNT - 1);
    double meterX = floor((outLayout->widthPt - totalMeterW) * 0.5);
    outLayout->meterRectPt = HSUIRectMake(meterX, meterY, totalMeterW, meterH);

    for (int i = 0; i < SUI_HUD_SEGMENT_COUNT; i++) {
        outLayout->segmentRectsPt[i] =
            HSUIRectMake(meterX + (double)i * (segW + gap), meterY, segW, meterH);
    }
}

void SUIHudDrawContent(HSUICanvas *canvas, const HSUITheme *theme, const SUIHudState *state,
                       const SUIHudLayout *layout) {
    if (!canvas || !theme || !state || !layout || !layout->valid)
        return;

    bool isClassic = (theme->family == CUIHarmonyThemeFamilyClassic) ||
                     (strcmp(theme->styles.popoverStyle, "classic") == 0);
    HSUIRectPt bounds = HSUIRectMake(0.0, 0.0, layout->widthPt, layout->heightPt);
    HSUIColor bg = isClassic ? theme->palette.windowBackground
                             : HSUIColorScaleAlpha(theme->palette.windowBackground,
                                                   theme->backdropBlurEnabled ? 0.78 : 0.94);

    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    HSUICanvasFillRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bg);

    double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
    HSUIColor border = isClassic ? theme->palette.controlButtonBorder : theme->palette.separator;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout->cornerRadiusPt, bw, border);

    const HSUIStyleOps *style = HSUIStyleResolve(theme->styles.popoverStyle);
    if (style && style->drawSurfaceAccent)
        style->drawSurfaceAccent(canvas, theme, bounds, layout->cornerRadiusPt);

    const char *sym = SUIHudSymbolForKind(state->kind, state->level, state->muted);
    HSUIColor iconTint = state->muted ? theme->palette.secondaryLabel : theme->palette.label;
    (void)HSUICanvasDrawSymbol(canvas, layout->iconCenterXPt, layout->iconCenterYPt, sym,
                               layout->iconSizePt, iconTint);

    const char *label = SUIHudLabelForKind(state->kind, state->muted);
    double labelPt = (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize
                                                         : HM_FONT_BODY_PT;
    HSUICanvasDrawText(canvas, layout->labelRectPt, label, labelPt, HSUIFontStyleSemibold,
                       HSUITextAlignLeft, theme->palette.label, true, NULL, NULL);

    /* Percentage readout on the right side of the header row. */
    char pctBuf[16];
    if (state->kind == SUI_HUD_SCREENSHOT) {
        snprintf(pctBuf, sizeof(pctBuf), "Saved");
    } else if (state->muted) {
        snprintf(pctBuf, sizeof(pctBuf), "Off");
    } else {
        int pct = (int)llroundf(SUIHudClampLevel(state->level) * 100.0f);
        snprintf(pctBuf, sizeof(pctBuf), "%d%%", pct);
    }
    double capPt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                          : HM_FONT_CAPTION_PT;
    HSUICanvasDrawText(canvas, layout->labelRectPt, pctBuf, capPt, HSUIFontStyleMedium,
                       HSUITextAlignRight, theme->palette.secondaryLabel, false, NULL, NULL);

    /* 16-segment meter bar. */
    HSUIColor emptyFill =
        HSUIColorScaleAlpha(theme->palette.tertiaryLabel, theme->dark ? 0.32 : 0.28);
    HSUIColor filledFill = isClassic ? theme->palette.accent : theme->palette.label;
    double segRad = isClassic ? 1.5 : 2.5;
    for (int i = 0; i < SUI_HUD_SEGMENT_COUNT; i++) {
        HSUIColor fill = (i < state->filledSegments) ? filledFill : emptyFill;
        HSUICanvasFillRoundedRectPt(canvas, layout->segmentRectsPt[i], segRad, fill);
    }
}

typedef struct SUIHudDrawCtx {
    HSUITheme theme;
    SUIHudState state;
    SUIHudLayout layout;
} SUIHudDrawCtx;

static void sui_hud_draw_trampoline(HSUICanvas *canvas, void *userCtx) {
    SUIHudDrawCtx *dc = (SUIHudDrawCtx *)userCtx;
    if (!dc)
        return;
    SUIHudDrawContent(canvas, &dc->theme, &dc->state, &dc->layout);
}

static void sui_hud_cancel_timer_locked(SUIHudOSD *osd) {
    if (!osd->dismissTimer)
        return;
    CFRunLoopTimerRef t = osd->dismissTimer;
    CFRunLoopRef rl = osd->timerRunLoop;
    osd->dismissTimer = NULL;
    osd->timerRunLoop = NULL;
    CFRunLoopTimerInvalidate(t);
    if (rl)
        CFRunLoopRemoveTimer(rl, t, kCFRunLoopCommonModes);
    CFRelease(t);
}

static void sui_hud_timer_cb(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    SUIHudOSD *osd = (SUIHudOSD *)info;
    if (!osd)
        return;
    HSUISurfaceWindow *winToHide = NULL;
    uint64_t now = sui_hud_now_ns();
    pthread_mutex_lock(&osd->lock);
    if (SUIHudStateTick(&osd->state, now)) {
        sui_hud_cancel_timer_locked(osd);
        winToHide = osd->window;
    } else if (osd->state.visible && osd->dismissTimer) {
        double remS = (double)(osd->state.dismissAtNs - now) / 1e9;
        if (remS < 0.05)
            remS = 0.05;
        CFRunLoopTimerSetNextFireDate(osd->dismissTimer, CFAbsoluteTimeGetCurrent() + remS);
    }
    pthread_mutex_unlock(&osd->lock);
    if (winToHide)
        (void)HSUISurfaceWindowHide(winToHide);
}

static void sui_hud_arm_timer_locked(SUIHudOSD *osd) {
    CFRunLoopRef rl = CFRunLoopGetMain();
    if (!rl)
        return;
    double delayS = (double)osd->state.timeoutNs / 1e9;
    CFAbsoluteTime fireAt = CFAbsoluteTimeGetCurrent() + delayS;
    if (osd->dismissTimer) {
        CFRunLoopTimerSetNextFireDate(osd->dismissTimer, fireAt);
        return;
    }
    CFRunLoopTimerContext ctx = {0, osd, NULL, NULL, NULL};
    CFRunLoopTimerRef t =
        CFRunLoopTimerCreate(kCFAllocatorDefault, fireAt, 0, 0, 0, sui_hud_timer_cb, &ctx);
    if (!t)
        return;
    CFRunLoopAddTimer(rl, t, kCFRunLoopCommonModes);
    osd->dismissTimer = t;
    osd->timerRunLoop = rl;
}

static bool sui_hud_ensure_window_locked(SUIHudOSD *osd) {
    if (osd->window)
        return true;
    double ox = 0.0, oy = 0.0;
    double mbPt = (osd->hasTheme && osd->theme.metrics.menuBarHeight > 0.0)
                      ? osd->theme.metrics.menuBarHeight
                      : HM_MENUBAR_HEIGHT_PT;
    SUIHudComputeRectForMenuBarPt(osd->displayWidthPt, osd->displayHeightPt, SUI_HUD_WIDTH_PT,
                                  SUI_HUD_HEIGHT_PT, mbPt, &ox, &oy);
    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_POPOVER;
    desc.windowLevel = HM_WIN_LEVEL_POPUP_MENU;
    desc.originXPt = ox;
    desc.originYPt = oy;
    desc.widthPt = SUI_HUD_WIDTH_PT;
    desc.heightPt = SUI_HUD_HEIGHT_PT;
    desc.backingScale = hm_clamp_scale(osd->backingScale > 0.0 ? osd->backingScale : 1.0);
    desc.opaque = false;
    desc.allowBackdropBlur = osd->hasTheme && osd->theme.backdropBlurEnabled &&
                             (osd->theme.family != CUIHarmonyThemeFamilyClassic);
    desc.theme = osd->hasTheme ? &osd->theme : NULL;

    osd->window = osd->hasCustomWindowOps
                      ? HSUISurfaceWindowCreateWithOps(&desc, &osd->windowOps)
                      : HSUISurfaceWindowCreate(&desc);
    return osd->window != NULL;
}

SUIHudOSD *SUIHudOSDCreate(const SUIHudOSDConfig *config) {
    SUIHudOSD *osd = (SUIHudOSD *)calloc(1, sizeof(SUIHudOSD));
    if (!osd)
        return NULL;
    pthread_mutex_init(&osd->lock, NULL);
    osd->displayWidthPt = (config && config->displayWidthPt > 0) ? config->displayWidthPt : 1280;
    osd->displayHeightPt = (config && config->displayHeightPt > 0) ? config->displayHeightPt : 800;
    osd->backingScale =
        hm_clamp_scale((config && config->backingScale > 0.0) ? config->backingScale : 1.0);
    if (config && config->windowOps) {
        osd->windowOps = *config->windowOps;
        osd->hasCustomWindowOps = true;
    }
    if (config && config->initialTheme && config->initialTheme->valid) {
        osd->theme = *config->initialTheme;
        osd->hasTheme = true;
    } else {
        osd->hasTheme = HSUIThemeLoadFallback(&osd->theme, false, false);
    }
    SUIHudStateInit(&osd->state, config ? config->timeoutNs : 0);
    SUIHudComputeLayout(&osd->theme, &osd->layout);
    return osd;
}

void SUIHudOSDDestroy(SUIHudOSD *osd) {
    if (!osd)
        return;
    pthread_mutex_lock(&osd->lock);
    sui_hud_cancel_timer_locked(osd);
    HSUISurfaceWindow *win = osd->window;
    osd->window = NULL;
    pthread_mutex_unlock(&osd->lock);
    if (win)
        HSUISurfaceWindowDestroy(win);
    pthread_mutex_destroy(&osd->lock);
    free(osd);
}

void SUIHudOSDSetDisplayMetrics(SUIHudOSD *osd, int displayWidthPt, int displayHeightPt,
                                double backingScale) {
    if (!osd)
        return;
    pthread_mutex_lock(&osd->lock);
    if (displayWidthPt > 0)
        osd->displayWidthPt = displayWidthPt;
    if (displayHeightPt > 0)
        osd->displayHeightPt = displayHeightPt;
    if (backingScale > 0.0)
        osd->backingScale = hm_clamp_scale(backingScale);
    HSUISurfaceWindow *win = osd->window;
    double ox = 0.0, oy = 0.0;
    double mbPt = (osd->hasTheme && osd->theme.metrics.menuBarHeight > 0.0)
                      ? osd->theme.metrics.menuBarHeight
                      : HM_MENUBAR_HEIGHT_PT;
    SUIHudComputeRectForMenuBarPt(osd->displayWidthPt, osd->displayHeightPt, SUI_HUD_WIDTH_PT,
                                  SUI_HUD_HEIGHT_PT, mbPt, &ox, &oy);
    double sc = osd->backingScale;
    pthread_mutex_unlock(&osd->lock);
    if (win)
        (void)HSUISurfaceWindowSetFrame(win, ox, oy, SUI_HUD_WIDTH_PT, SUI_HUD_HEIGHT_PT, sc);
}

void SUIHudOSDApplyTheme(SUIHudOSD *osd, const HSUITheme *theme) {
    if (!osd || !theme || !theme->valid)
        return;
    pthread_mutex_lock(&osd->lock);
    osd->theme = *theme;
    osd->hasTheme = true;
    SUIHudComputeLayout(&osd->theme, &osd->layout);
    HSUISurfaceWindow *win = osd->window;
    HSUITheme copyTheme = osd->theme;
    bool visible = osd->state.visible;
    SUIHudDrawCtx dc = {osd->theme, osd->state, osd->layout};
    pthread_mutex_unlock(&osd->lock);
    if (win) {
        (void)HSUISurfaceWindowApplyTheme(win, &copyTheme);
        if (visible)
            (void)HSUISurfaceWindowDraw(win, sui_hud_draw_trampoline, &dc);
    }
}

void SUIHudOSDSetLocked(SUIHudOSD *osd, bool locked) {
    if (!osd)
        return;
    HSUISurfaceWindow *winToHide = NULL;
    pthread_mutex_lock(&osd->lock);
    osd->locked = locked;
    if (locked && osd->state.visible) {
        SUIHudStateHide(&osd->state);
        sui_hud_cancel_timer_locked(osd);
        winToHide = osd->window;
    }
    pthread_mutex_unlock(&osd->lock);
    if (winToHide)
        (void)HSUISurfaceWindowHide(winToHide);
}

void SUIHudOSDShow(SUIHudOSD *osd, SUIHudKind kind, float level, bool muted) {
    if (!osd)
        return;
    uint64_t now = sui_hud_now_ns();
    pthread_mutex_lock(&osd->lock);
    if (osd->locked) {
        pthread_mutex_unlock(&osd->lock);
        return;
    }
    if (!sui_hud_ensure_window_locked(osd)) {
        pthread_mutex_unlock(&osd->lock);
        return;
    }
    SUIHudStateShow(&osd->state, kind, level, muted, now);
    SUIHudComputeLayout(&osd->theme, &osd->layout);
    double ox = 0.0, oy = 0.0;
    double mbPt = (osd->hasTheme && osd->theme.metrics.menuBarHeight > 0.0)
                      ? osd->theme.metrics.menuBarHeight
                      : HM_MENUBAR_HEIGHT_PT;
    SUIHudComputeRectForMenuBarPt(osd->displayWidthPt, osd->displayHeightPt, SUI_HUD_WIDTH_PT,
                                  SUI_HUD_HEIGHT_PT, mbPt, &ox, &oy);
    double sc = osd->backingScale;
    HSUISurfaceWindow *win = osd->window;
    SUIHudDrawCtx dc = {osd->theme, osd->state, osd->layout};
    sui_hud_arm_timer_locked(osd);
    pthread_mutex_unlock(&osd->lock);

    (void)HSUISurfaceWindowSetFrame(win, ox, oy, SUI_HUD_WIDTH_PT, SUI_HUD_HEIGHT_PT, sc);
    if (HSUISurfaceWindowDraw(win, sui_hud_draw_trampoline, &dc))
        (void)HSUISurfaceWindowShow(win);
}

void SUIHudOSDHide(SUIHudOSD *osd) {
    if (!osd)
        return;
    HSUISurfaceWindow *winToHide = NULL;
    pthread_mutex_lock(&osd->lock);
    if (osd->state.visible) {
        SUIHudStateHide(&osd->state);
        sui_hud_cancel_timer_locked(osd);
        winToHide = osd->window;
    }
    pthread_mutex_unlock(&osd->lock);
    if (winToHide)
        (void)HSUISurfaceWindowHide(winToHide);
}

bool SUIHudOSDIsVisible(const SUIHudOSD *osd) {
    if (!osd)
        return false;
    bool vis = false;
    pthread_mutex_lock((pthread_mutex_t *)&osd->lock);
    vis = osd->state.visible;
    pthread_mutex_unlock((pthread_mutex_t *)&osd->lock);
    return vis;
}

bool SUIHudOSDGetState(const SUIHudOSD *osd, SUIHudState *outState) {
    if (!osd || !outState)
        return false;
    pthread_mutex_lock((pthread_mutex_t *)&osd->lock);
    *outState = osd->state;
    pthread_mutex_unlock((pthread_mutex_t *)&osd->lock);
    return true;
}
