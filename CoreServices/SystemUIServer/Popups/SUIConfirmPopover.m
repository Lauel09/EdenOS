/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIConfirmPopover.m -- Confirmation dialog popover for Restart and Shut Down.
 */
#include "SUIConfirmPopover.h"

#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HSUI_HOST_TEST
#include "SUIAppState.h"
#endif

struct SUIConfirmPopover {
    pthread_mutex_t lock;
    SUIConfirmBackendOps backend;
    SUIPopoverHost *host;
    bool open;
    int action;
    int hoveredTarget;
    int focusedTarget;
    SUIConfirmLayout lastLayout;
};

static const char *sui_confirm_title_for_action(int action) {
    if (action == (int)SUI_CONFIRM_RESTART)
        return "Are you sure you want to restart this computer?";
    if (action == (int)SUI_CONFIRM_SHUTDOWN)
        return "Are you sure you want to shut down this computer?";
    return "Are you sure?";
}

static const char *sui_confirm_button_for_action(int action) {
    if (action == (int)SUI_CONFIRM_RESTART)
        return "Restart";
    if (action == (int)SUI_CONFIRM_SHUTDOWN)
        return "Shut Down";
    return "OK";
}

static void sui_confirm_compute_layout(const HSUITheme *theme, SUIConfirmLayout *out) {
    memset(out, 0, sizeof(*out));
    if (!theme)
        return;
    double padX = theme->metrics.cardInset > 0.0 ? theme->metrics.cardInset : HM_SPACING_MD_PT;
    if (padX < 16.0)
        padX = 16.0;
    double padY = 16.0;
    double width = SUI_CONFIRM_POPOVER_WIDTH_PT;
    double innerW = width - 2.0 * padX;

    out->valid = true;
    out->widthPt = width;
    out->cornerRadiusPt = hm_popover_corner_radius_pt((uint32_t)theme->family);
    out->paddingXPt = padX;
    out->paddingYPt = padY;

    double y = padY;
    out->titleRectPt = HSUIRectMake(padX, y, innerW, 22.0);
    y += 22.0 + 4.0;
    out->messageRectPt = HSUIRectMake(padX, y, innerW, 18.0);
    y += 18.0 + 18.0;

    double btnH = 30.0;
    if (btnH < HM_MIN_HIT_TARGET_PT)
        btnH = HM_MIN_HIT_TARGET_PT;
    double btnW = 104.0;
    double gap = 10.0;
    out->acceptRectPt = HSUIRectMake(padX + innerW - btnW, y, btnW, btnH);
    out->cancelRectPt = HSUIRectMake(out->acceptRectPt.x - gap - btnW, y, btnW, btnH);
    y += btnH + padY;
    out->totalHeightPt = ceil(y);

    out->targetRectsPt[SUI_CONFIRM_TARGET_CANCEL] = out->cancelRectPt;
    out->targetRectsPt[SUI_CONFIRM_TARGET_ACCEPT] = out->acceptRectPt;
}

static int sui_confirm_hit_test(const SUIConfirmLayout *layout, double lx, double ly) {
    if (!layout || !layout->valid)
        return SUI_CONFIRM_TARGET_NONE;
    HSUIPointPt pt = {lx, ly};
    for (int i = 0; i < SUI_CONFIRM_TARGET_COUNT; i++) {
        if (HSUIRectContainsPoint(layout->targetRectsPt[i], pt))
            return i;
    }
    return SUI_CONFIRM_TARGET_NONE;
}

static void sui_confirm_draw_button(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt rect,
                                    const char *label, bool primary, bool hovered, bool focused) {
    double rad = theme->metrics.controlCornerRadius > 0.0 ? theme->metrics.controlCornerRadius
                                                           : HM_CORNER_RADIUS_CONTROL_PT;
    HSUIColor fill = primary ? theme->palette.accent : theme->palette.controlBackground;
    if (!primary && hovered)
        fill = HSUIColorWithAlpha(theme->palette.selectedContentBackground, 0.28);
    if (primary && hovered)
        fill = HSUIThemeContrastingInk(theme, theme->palette.accent);
    HSUICanvasFillRoundedRectPt(canvas, rect, rad, fill);
    if (!primary) {
        HSUICanvasStrokeRoundedRectPt(canvas, rect, rad, 1.0, theme->palette.separator);
    }
    if (theme->classicBevel && theme->metrics.classicBevelStrength > 0.0) {
        HSUIColor topHi, botSh;
        HSUIThemeGetClassicBevelColors(theme, &topHi, &botSh);
        HSUICanvasDrawClassicBevelPt(canvas, rect, rad, topHi, botSh);
    }
    if (focused) {
        HSUIRectPt focusRect =
            HSUIRectMake(rect.x - 1.5, rect.y - 1.5, rect.width + 3.0, rect.height + 3.0);
        HSUICanvasStrokeRoundedRectPt(canvas, focusRect, rad + 1.5, 1.5,
                                      theme->palette.keyboardFocusIndicator);
    }
    HSUIColor ink = primary ? HSUIThemeContrastingInk(theme, theme->palette.accent)
                            : theme->palette.label;
    if (primary && hovered)
        ink = theme->palette.accent;
    HSUICanvasDrawText(canvas, rect, label, HM_FONT_BODY_PT - 0.5, HSUIFontStyleSemibold,
                       HSUITextAlignCenter, ink, true, NULL, NULL);
}

static void sui_confirm_on_open(void *ctx, SUIPopoverHost *host) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->host = host;
    pop->open = true;
    pop->hoveredTarget = SUI_CONFIRM_TARGET_NONE;
    pop->focusedTarget = SUI_CONFIRM_TARGET_CANCEL;
    pthread_mutex_unlock(&pop->lock);
}

static void sui_confirm_on_close(void *ctx) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->open = false;
    pop->hoveredTarget = SUI_CONFIRM_TARGET_NONE;
    pthread_mutex_unlock(&pop->lock);
}

static void sui_confirm_measure(void *ctx, const HSUITheme *theme, int *outWidthPt,
                                int *outHeightPt) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop || !theme)
        return;
    SUIConfirmLayout layout;
    sui_confirm_compute_layout(theme, &layout);
    pthread_mutex_lock(&pop->lock);
    pop->lastLayout = layout;
    pthread_mutex_unlock(&pop->lock);
    if (outWidthPt)
        *outWidthPt = (int)ceil(layout.widthPt);
    if (outHeightPt)
        *outHeightPt = (int)ceil(layout.totalHeightPt);
}

static void sui_confirm_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt,
                             int heightPt) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop || !canvas || !theme || !theme->valid)
        return;
    (void)widthPt;
    (void)heightPt;

    SUIConfirmLayout layout;
    sui_confirm_compute_layout(theme, &layout);
    int action = SUI_CONFIRM_NONE;
    int hovered = SUI_CONFIRM_TARGET_NONE;
    int focused = SUI_CONFIRM_TARGET_NONE;
    pthread_mutex_lock(&pop->lock);
    pop->lastLayout = layout;
    action = pop->action;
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
        HSUIColor topHi, botSh;
        HSUIThemeGetClassicBevelColors(theme, &topHi, &botSh);
        HSUICanvasDrawClassicBevelPt(canvas, bounds, layout.cornerRadiusPt, topHi, botSh);
    }
    double borderW = theme->metrics.borderWidth > 0.0 ? theme->metrics.borderWidth : 1.0;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout.cornerRadiusPt, borderW,
                                  theme->palette.separator);

    HSUICanvasDrawText(canvas, layout.titleRectPt, sui_confirm_title_for_action(action),
                       HM_FONT_BODY_PT, HSUIFontStyleSemibold, HSUITextAlignLeft,
                       theme->palette.label, true, NULL, NULL);
    HSUICanvasDrawText(canvas, layout.messageRectPt,
                       "Open applications will be asked to quit.", HM_FONT_CAPTION_PT + 0.5,
                       HSUIFontStyleRegular, HSUITextAlignLeft, theme->palette.secondaryLabel, true,
                       NULL, NULL);

    sui_confirm_draw_button(canvas, theme, layout.cancelRectPt, "Cancel", false,
                            hovered == SUI_CONFIRM_TARGET_CANCEL,
                            focused == SUI_CONFIRM_TARGET_CANCEL);
    sui_confirm_draw_button(canvas, theme, layout.acceptRectPt, sui_confirm_button_for_action(action),
                            true, hovered == SUI_CONFIRM_TARGET_ACCEPT,
                            focused == SUI_CONFIRM_TARGET_ACCEPT);
}

static void sui_confirm_activate(SUIConfirmPopover *pop, int target) {
    if (!pop || target < 0 || target >= SUI_CONFIRM_TARGET_COUNT)
        return;
    SUIPopoverHost *host = NULL;
    SUIConfirmBackendOps ops;
    int action = SUI_CONFIRM_NONE;
    pthread_mutex_lock(&pop->lock);
    host = pop->host;
    ops = pop->backend;
    action = pop->action;
    pop->focusedTarget = target;
    pthread_mutex_unlock(&pop->lock);

    if (host)
        SUIPopoverHostClose(host);
    if (target == SUI_CONFIRM_TARGET_ACCEPT) {
        if (ops.onConfirm)
            ops.onConfirm(ops.ctx, action);
    } else if (ops.onCancel) {
        ops.onCancel(ops.ctx);
    }
}

static bool sui_confirm_pointer_down(void *ctx, double lx, double ly, bool *outCaptured) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop)
        return false;
    if (outCaptured)
        *outCaptured = false;
    int hit = SUI_CONFIRM_TARGET_NONE;
    pthread_mutex_lock(&pop->lock);
    hit = sui_confirm_hit_test(&pop->lastLayout, lx, ly);
    pthread_mutex_unlock(&pop->lock);
    if (hit != SUI_CONFIRM_TARGET_NONE) {
        sui_confirm_activate(pop, hit);
        return false;
    }
    return false;
}

static bool sui_confirm_pointer_move(void *ctx, double lx, double ly, bool dragging) {
    (void)dragging;
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop)
        return false;
    bool changed = false;
    pthread_mutex_lock(&pop->lock);
    int hit = sui_confirm_hit_test(&pop->lastLayout, lx, ly);
    if (hit != pop->hoveredTarget) {
        pop->hoveredTarget = hit;
        changed = true;
    }
    pthread_mutex_unlock(&pop->lock);
    return changed;
}

static bool sui_confirm_key_down(void *ctx, uint32_t hidUsage, uint32_t modifiers) {
    (void)modifiers;
    SUIConfirmPopover *pop = (SUIConfirmPopover *)ctx;
    if (!pop)
        return false;
    if (hidUsage == 0x29) {
        sui_confirm_activate(pop, SUI_CONFIRM_TARGET_CANCEL);
        return true;
    }
    if (hidUsage == 0x50 || hidUsage == 0x52 || hidUsage == 0x51 || hidUsage == 0x4F ||
        hidUsage == 0x2B) {
        pthread_mutex_lock(&pop->lock);
        if (pop->focusedTarget == SUI_CONFIRM_TARGET_CANCEL)
            pop->focusedTarget = SUI_CONFIRM_TARGET_ACCEPT;
        else
            pop->focusedTarget = SUI_CONFIRM_TARGET_CANCEL;
        pthread_mutex_unlock(&pop->lock);
        return true;
    }
    if (hidUsage == 0x28 || hidUsage == 0x58 || hidUsage == 0x2C) {
        int target = SUI_CONFIRM_TARGET_NONE;
        pthread_mutex_lock(&pop->lock);
        target = pop->focusedTarget;
        pthread_mutex_unlock(&pop->lock);
        if (target != SUI_CONFIRM_TARGET_NONE) {
            sui_confirm_activate(pop, target);
            return true;
        }
    }
    return false;
}

SUIConfirmPopover *SUIConfirmPopoverCreate(const SUIConfirmPopoverConfig *config) {
    SUIConfirmPopover *pop = (SUIConfirmPopover *)calloc(1, sizeof(*pop));
    if (!pop)
        return NULL;
    pthread_mutex_init(&pop->lock, NULL);
    pop->hoveredTarget = SUI_CONFIRM_TARGET_NONE;
    pop->focusedTarget = SUI_CONFIRM_TARGET_CANCEL;
    if (config) {
        if (config->backend)
            pop->backend = *config->backend;
        pop->action = config->initialAction;
    }
    return pop;
}

void SUIConfirmPopoverDestroy(SUIConfirmPopover *popover) {
    if (!popover)
        return;
    pthread_mutex_destroy(&popover->lock);
    free(popover);
}

SUIPopoverProvider SUIConfirmPopoverMakeProvider(SUIConfirmPopover *popover) {
    SUIPopoverProvider p;
    memset(&p, 0, sizeof(p));
    p.ctx = popover;
    p.onOpen = sui_confirm_on_open;
    p.onClose = sui_confirm_on_close;
    p.measure = sui_confirm_measure;
    p.draw = sui_confirm_draw;
    p.pointerDown = sui_confirm_pointer_down;
    p.pointerMove = sui_confirm_pointer_move;
    p.keyDown = sui_confirm_key_down;
    return p;
}

void SUIConfirmPopoverSetAction(SUIConfirmPopover *popover, int action) {
    if (!popover)
        return;
    pthread_mutex_lock(&popover->lock);
    popover->action = action;
    SUIPopoverHost *host = popover->open ? popover->host : NULL;
    pthread_mutex_unlock(&popover->lock);
    if (host)
        SUIPopoverHostRequestRedrawAsync(host);
}

int SUIConfirmPopoverGetAction(const SUIConfirmPopover *popover) {
    if (!popover)
        return SUI_CONFIRM_NONE;
    SUIConfirmPopover *mut = (SUIConfirmPopover *)popover;
    pthread_mutex_lock(&mut->lock);
    int action = mut->action;
    pthread_mutex_unlock(&mut->lock);
    return action;
}

bool SUIConfirmPopoverGetLastLayout(const SUIConfirmPopover *popover,
                                    SUIConfirmLayout *outLayout) {
    if (!popover || !outLayout)
        return false;
    SUIConfirmPopover *mut = (SUIConfirmPopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool valid = mut->lastLayout.valid;
    if (valid)
        *outLayout = mut->lastLayout;
    pthread_mutex_unlock(&mut->lock);
    return valid;
}
