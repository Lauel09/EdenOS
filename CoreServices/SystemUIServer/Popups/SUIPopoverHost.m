/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIPopoverHost.h"

#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct SUIPopoverHost {
    pthread_mutex_t lock;
    pthread_mutex_t drawLock; /* Serializes HSUISurfaceWindow resize/draw; always outside lock. */
    dispatch_queue_t queue;
    bool ownsQueue;

    HSUISurfaceWindowOps windowOps;
    bool hasCustomWindowOps;

    HSUISurfaceWindow *window;
    HSUIOverlayCoordinator *coordinator;
    uint64_t overlayId;

    HSUITheme theme;
    bool hasTheme;

    double backingScale;
    int displayWidthPt;
    int menubarHeightPt;
    bool locked;

    SUIPopoverProvider providers[SUI_POPOVER_MAX_KINDS];
    bool providerPresent[SUI_POPOVER_MAX_KINDS];

    uint32_t activeKind;
    int anchorXPt;
    int xPt;
    int yPt;
    int wPt;
    int hPt;
    bool pointerCaptured;

    SUIPopoverDismissNoticeFn onDismissed;
    void *onDismissedCtx;
    SUIPopoverLockStateNoticeFn onLockStateChanged;
    void *onLockStateChangedCtx;
};

typedef struct SUIPopoverDrawCtx {
    SUIPopoverProvider provider;
    HSUITheme theme;
    int wPt;
    int hPt;
} SUIPopoverDrawCtx;

static void sui_popover_draw_trampoline(HSUICanvas *canvas, void *userCtx) {
    SUIPopoverDrawCtx *dc = (SUIPopoverDrawCtx *)userCtx;
    if (!dc || !dc->provider.draw)
        return;
    dc->provider.draw(dc->provider.ctx, canvas, &dc->theme, dc->wPt, dc->hPt);
}

void SUIPopoverHostComputeOrigin(int anchorXPt, int widthPt, int displayWidthPt,
                                 int menubarHeightPt, int *outXPt, int *outYPt) {
    int px = anchorXPt - widthPt / 2;
    if (px + widthPt > displayWidthPt - 8)
        px = displayWidthPt - widthPt - 8;
    if (px < 8)
        px = 8;
    if (outXPt)
        *outXPt = px;
    if (outYPt)
        *outYPt = menubarHeightPt + 4;
}

static void sui_popover_overlay_dismiss_cb(uint64_t overlayId, HSUIOverlayDismissReason reason,
                                           void *userCtx) {
    SUIPopoverHost *host = (SUIPopoverHost *)userCtx;
    if (!host)
        return;

    SUIPopoverProvider closingProvider;
    memset(&closingProvider, 0, sizeof(closingProvider));
    uint32_t closedKind = 0;
    HSUISurfaceWindow *winToHide = NULL;
    SUIPopoverDismissNoticeFn noticeFn = NULL;
    void *noticeCtx = NULL;

    pthread_mutex_lock(&host->lock);
    if (host->activeKind == 0 || host->overlayId != overlayId) {
        pthread_mutex_unlock(&host->lock);
        return;
    }
    closedKind = host->activeKind;
    if (closedKind < SUI_POPOVER_MAX_KINDS && host->providerPresent[closedKind])
        closingProvider = host->providers[closedKind];
    host->activeKind = 0;
    host->overlayId = 0;
    host->pointerCaptured = false;
    winToHide = host->window;
    noticeFn = host->onDismissed;
    noticeCtx = host->onDismissedCtx;
    pthread_mutex_unlock(&host->lock);

    if (winToHide)
        (void)HSUISurfaceWindowHide(winToHide);
    if (closingProvider.onClose)
        closingProvider.onClose(closingProvider.ctx);
    if (noticeFn)
        noticeFn(closedKind, reason, noticeCtx);
}

static void sui_popover_lock_state_cb(bool locked, void *userCtx) {
    SUIPopoverHost *host = (SUIPopoverHost *)userCtx;
    if (!host)
        return;

    SUIPopoverLockStateNoticeFn cb = NULL;
    void *cbCtx = NULL;
    bool needClose = false;

    pthread_mutex_lock(&host->lock);
    host->locked = locked;
    if (locked && host->activeKind != 0)
        needClose = true;
    cb = host->onLockStateChanged;
    cbCtx = host->onLockStateChangedCtx;
    pthread_mutex_unlock(&host->lock);

    if (needClose)
        SUIPopoverHostClose(host);
    if (cb)
        cb(locked, cbCtx);
}

SUIPopoverHost *SUIPopoverHostCreate(const SUIPopoverHostConfig *config) {
    if (!config)
        return NULL;
    SUIPopoverHost *host = (SUIPopoverHost *)calloc(1, sizeof(SUIPopoverHost));
    if (!host)
        return NULL;

    pthread_mutex_init(&host->lock, NULL);
    pthread_mutex_init(&host->drawLock, NULL);
    if (config->callbackQueue) {
        host->queue = config->callbackQueue;
        dispatch_retain(host->queue);
        host->ownsQueue = false;
    } else {
        host->queue = dispatch_queue_create("com.edenos.sui.popover-host", DISPATCH_QUEUE_SERIAL);
        host->ownsQueue = true;
    }
    if (config->windowOps) {
        host->windowOps = *config->windowOps;
        host->hasCustomWindowOps = true;
    }
    host->backingScale = hm_clamp_scale(config->backingScale > 0.0 ? config->backingScale : 1.0);
    host->displayWidthPt = config->displayWidthPt > 0 ? config->displayWidthPt : 1280;
    host->menubarHeightPt = config->menubarHeightPt > 0 ? config->menubarHeightPt : 26;
    host->onDismissed = config->onDismissed;
    host->onDismissedCtx = config->onDismissedCtx;
    host->onLockStateChanged = config->onLockStateChanged;
    host->onLockStateChangedCtx = config->onLockStateChangedCtx;

    if (config->initialTheme && config->initialTheme->valid) {
        host->theme = *config->initialTheme;
        host->hasTheme = true;
    } else {
        HSUITheme loaded;
        memset(&loaded, 0, sizeof(loaded));
        if (HSUIThemeLoadCurrent(&loaded)) {
            host->theme = loaded;
            host->hasTheme = true;
        }
    }

    HSUIOverlayCoordinatorConfig ocfg;
    memset(&ocfg, 0, sizeof(ocfg));
    ocfg.callbackQueue = host->queue;
    ocfg.transport = config->overlayTrans;
    ocfg.overlayOpenedTopic = HSUI_OVERLAY_OPENED_TOPIC;
    ocfg.shieldStateTopic = config->shieldStateTopic;
    ocfg.inputGrabDismissedTopic = config->inputGrabDismissedTopic
                                       ? config->inputGrabDismissedTopic
                                       : HSUI_INPUT_GRAB_DISMISSED_TOPIC;
    ocfg.lockStateCallback = sui_popover_lock_state_cb;
    ocfg.lockStateContext = host;
    host->coordinator = HSUIOverlayCoordinatorCreate(&ocfg);
    if (host->coordinator && HSUIOverlayCoordinatorIsLocked(host->coordinator))
        host->locked = true;

    return host;
}

void SUIPopoverHostDestroy(SUIPopoverHost *host) {
    if (!host)
        return;
    pthread_mutex_lock(&host->lock);
    host->onDismissed = NULL;
    host->onDismissedCtx = NULL;
    pthread_mutex_unlock(&host->lock);
    SUIPopoverHostClose(host);

    if (host->coordinator) {
        HSUIOverlayCoordinatorDestroy(host->coordinator);
        host->coordinator = NULL;
    }
    pthread_mutex_lock(&host->drawLock);
    if (host->window) {
        HSUISurfaceWindowDestroy(host->window);
        host->window = NULL;
    }
    pthread_mutex_unlock(&host->drawLock);
    if (host->queue) {
        dispatch_release(host->queue);
        host->queue = NULL;
    }
    pthread_mutex_destroy(&host->drawLock);
    pthread_mutex_destroy(&host->lock);
    free(host);
}

void SUIPopoverHostRegister(SUIPopoverHost *host, uint32_t kind,
                            const SUIPopoverProvider *provider) {
    if (!host || kind == 0 || kind >= SUI_POPOVER_MAX_KINDS)
        return;
    pthread_mutex_lock(&host->lock);
    if (provider) {
        host->providers[kind] = *provider;
        host->providerPresent[kind] = true;
    } else {
        memset(&host->providers[kind], 0, sizeof(host->providers[kind]));
        host->providerPresent[kind] = false;
    }
    pthread_mutex_unlock(&host->lock);
}

bool SUIPopoverHostHasProvider(const SUIPopoverHost *host, uint32_t kind) {
    if (!host || kind == 0 || kind >= SUI_POPOVER_MAX_KINDS)
        return false;
    return host->providerPresent[kind];
}

static bool sui_popover_ensure_window_locked(SUIPopoverHost *host, int xPt, int yPt, int wPt,
                                             int hPt) {
    if (host->window)
        return true;

    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_POPOVER;
    desc.windowLevel = HM_WIN_LEVEL_POPUP_MENU;
    desc.originXPt = (double)xPt;
    desc.originYPt = (double)yPt;
    desc.widthPt = (double)wPt;
    desc.heightPt = (double)hPt;
    desc.backingScale = host->backingScale;
    desc.opaque = false;
    desc.allowBackdropBlur = false;
    desc.theme = host->hasTheme ? &host->theme : NULL;

    if (host->hasCustomWindowOps)
        host->window = HSUISurfaceWindowCreateWithOps(&desc, &host->windowOps);
    else
        host->window = HSUISurfaceWindowCreate(&desc);
    return host->window != NULL;
}

bool SUIPopoverHostOpen(SUIPopoverHost *host, uint32_t kind, int anchorXPt) {
    if (!host || kind == 0 || kind >= SUI_POPOVER_MAX_KINDS)
        return false;

    pthread_mutex_lock(&host->lock);
    bool isLocked =
        host->locked || (host->coordinator && HSUIOverlayCoordinatorIsLocked(host->coordinator));
    if (isLocked || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    if (!host->hasTheme) {
        HSUITheme loaded;
        memset(&loaded, 0, sizeof(loaded));
        if (HSUIThemeLoadCurrent(&loaded)) {
            host->theme = loaded;
            host->hasTheme = true;
        } else {
            pthread_mutex_unlock(&host->lock);
            return false;
        }
    }

    uint32_t prevKind = host->activeKind;
    SUIPopoverProvider prevProvider;
    memset(&prevProvider, 0, sizeof(prevProvider));
    if (prevKind != 0 && prevKind < SUI_POPOVER_MAX_KINDS && host->providerPresent[prevKind])
        prevProvider = host->providers[prevKind];

    SUIPopoverProvider nextProvider = host->providers[kind];
    HSUITheme themeSnap = host->theme;
    int dispW = host->displayWidthPt;
    int barH = host->menubarHeightPt;
    double scale = host->backingScale;
    pthread_mutex_unlock(&host->lock);

    if (prevKind != 0 && prevKind != kind && prevProvider.onClose)
        prevProvider.onClose(prevProvider.ctx);
    if (nextProvider.onOpen)
        nextProvider.onOpen(nextProvider.ctx, host);

    int wPt = 268;
    int hPt = 192;
    if (nextProvider.measure)
        nextProvider.measure(nextProvider.ctx, &themeSnap, &wPt, &hPt);
    if (wPt < 120)
        wPt = 120;
    if (hPt < 64)
        hPt = 64;

    int xPt = 0, yPt = 0;
    SUIPopoverHostComputeOrigin(anchorXPt, wPt, dispW, barH, &xPt, &yPt);

    pthread_mutex_lock(&host->drawLock);
    pthread_mutex_lock(&host->lock);
    if (!sui_popover_ensure_window_locked(host, xPt, yPt, wPt, hPt)) {
        pthread_mutex_unlock(&host->lock);
        pthread_mutex_unlock(&host->drawLock);
        return false;
    }
    HSUISurfaceWindow *win = host->window;
    HSUIOverlayCoordinator *coord = host->coordinator;
    host->activeKind = kind;
    host->overlayId = 0;
    host->anchorXPt = anchorXPt;
    host->xPt = xPt;
    host->yPt = yPt;
    host->wPt = wPt;
    host->hPt = hPt;
    host->pointerCaptured = false;
    pthread_mutex_unlock(&host->lock);

    (void)HSUISurfaceWindowSetFrame(win, (double)xPt, (double)yPt, (double)wPt, (double)hPt, scale);
    (void)HSUISurfaceWindowApplyTheme(win, &themeSnap);

    SUIPopoverDrawCtx dc;
    dc.provider = nextProvider;
    dc.theme = themeSnap;
    dc.wPt = wPt;
    dc.hPt = hPt;
    bool drawn = HSUISurfaceWindowDraw(win, sui_popover_draw_trampoline, &dc);
    pthread_mutex_unlock(&host->drawLock);
    if (!drawn) {
        pthread_mutex_lock(&host->lock);
        host->activeKind = 0;
        pthread_mutex_unlock(&host->lock);
        return false;
    }

    uint64_t oid = 0;
    if (coord) {
        CGRect rect = CGRectMake((CGFloat)xPt, (CGFloat)yPt, (CGFloat)wPt, (CGFloat)hPt);
        if (!HSUIOverlayCoordinatorBeginOverlay(coord, rect, sui_popover_overlay_dismiss_cb, host,
                                                &oid)) {
            pthread_mutex_lock(&host->lock);
            host->activeKind = 0;
            pthread_mutex_unlock(&host->lock);
            if (nextProvider.onClose)
                nextProvider.onClose(nextProvider.ctx);
            return false;
        }
        pthread_mutex_lock(&host->lock);
        host->overlayId = oid;
        pthread_mutex_unlock(&host->lock);
    }

    (void)HSUISurfaceWindowShow(win);

    /* Acquire SkyLight modal input grab after ordering the popover onscreen.
     * SystemUIServer owns the status strip and popover on one connection and has
     * no main app window, so HSUI_INPUT_GRAB_DEFAULT keeps clicks on the status
     * strip (toggle/switch) inside the grab while swallowing outside clicks. */
    if (coord && oid != 0) {
        uint32_t popWid = HSUISurfaceWindowGetWindowID(win);
        if (popWid != 0u) {
            (void)HSUIOverlayCoordinatorAcquireInputGrab(coord, oid, popWid,
                                                         HSUI_INPUT_GRAB_DEFAULT);
        }
    }
    return true;
}

void SUIPopoverHostClose(SUIPopoverHost *host) {
    if (!host)
        return;

    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    uint64_t oid = host->overlayId;
    HSUIOverlayCoordinator *coord = host->coordinator;
    HSUISurfaceWindow *win = host->window;
    SUIPopoverProvider provider;
    memset(&provider, 0, sizeof(provider));
    SUIPopoverDismissNoticeFn noticeFn = NULL;
    void *noticeCtx = NULL;
    if (kind != 0 && kind < SUI_POPOVER_MAX_KINDS && host->providerPresent[kind])
        provider = host->providers[kind];
    if (kind != 0) {
        noticeFn = host->onDismissed;
        noticeCtx = host->onDismissedCtx;
    }
    host->activeKind = 0;
    host->overlayId = 0;
    host->pointerCaptured = false;
    pthread_mutex_unlock(&host->lock);

    if (kind == 0)
        return;

    if (win) {
        pthread_mutex_lock(&host->drawLock);
        (void)HSUISurfaceWindowHide(win);
        pthread_mutex_unlock(&host->drawLock);
    }
    if (coord && oid != 0)
        (void)HSUIOverlayCoordinatorDismiss(coord, oid);
    if (provider.onClose)
        provider.onClose(provider.ctx);
    if (noticeFn)
        noticeFn(kind, HSUI_OVERLAY_DISMISS_MANUAL, noticeCtx);
}

bool SUIPopoverHostRedraw(SUIPopoverHost *host) {
    if (!host)
        return false;

    pthread_mutex_lock(&host->drawLock);
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind] ||
        !host->window || !host->hasTheme) {
        pthread_mutex_unlock(&host->lock);
        pthread_mutex_unlock(&host->drawLock);
        return false;
    }
    SUIPopoverProvider provider = host->providers[kind];
    HSUITheme themeSnap = host->theme;
    HSUISurfaceWindow *win = host->window;
    HSUIOverlayCoordinator *coord = host->coordinator;
    uint64_t oid = host->overlayId;
    int anchorX = host->anchorXPt;
    int dispW = host->displayWidthPt;
    int barH = host->menubarHeightPt;
    int curX = host->xPt;
    int curY = host->yPt;
    int curW = host->wPt;
    int curH = host->hPt;
    double scale = host->backingScale;
    pthread_mutex_unlock(&host->lock);

    int newW = curW;
    int newH = curH;
    if (provider.measure)
        provider.measure(provider.ctx, &themeSnap, &newW, &newH);
    if (newW < 120)
        newW = 120;
    if (newH < 64)
        newH = 64;

    int newX = curX, newY = curY;
    SUIPopoverHostComputeOrigin(anchorX, newW, dispW, barH, &newX, &newY);

    bool rectUpdated = false;
    if (newX != curX || newY != curY || newW != curW || newH != curH) {
        if (HSUISurfaceWindowSetFrame(win, (double)newX, (double)newY, (double)newW, (double)newH,
                                      scale)) {
            pthread_mutex_lock(&host->lock);
            host->xPt = newX;
            host->yPt = newY;
            host->wPt = newW;
            host->hPt = newH;
            pthread_mutex_unlock(&host->lock);
            rectUpdated = true;
        }
    }

    SUIPopoverDrawCtx dc;
    dc.provider = provider;
    dc.theme = themeSnap;
    dc.wPt = newW;
    dc.hPt = newH;
    bool drawn = HSUISurfaceWindowDraw(win, sui_popover_draw_trampoline, &dc);
    pthread_mutex_unlock(&host->drawLock);

    if (rectUpdated && coord && oid != 0) {
        HSUIOverlayCoordinatorUpdateRect(
            coord, oid, CGRectMake((CGFloat)newX, (CGFloat)newY, (CGFloat)newW, (CGFloat)newH));
    }
    return drawn;
}

void SUIPopoverHostRequestRedrawAsync(SUIPopoverHost *host) {
    if (!host || !host->queue)
        return;
    dispatch_async(host->queue, ^{
        (void)SUIPopoverHostRedraw(host);
    });
}

void SUIPopoverHostSetDisplayMetrics(SUIPopoverHost *host, int displayWidthPt,
                                     double backingScale) {
    if (!host)
        return;
    double clamped = hm_clamp_scale(backingScale > 0.0 ? backingScale : 1.0);
    pthread_mutex_lock(&host->lock);
    host->displayWidthPt = displayWidthPt > 0 ? displayWidthPt : host->displayWidthPt;
    host->backingScale = clamped;
    bool open = (host->activeKind != 0);
    HSUISurfaceWindow *win = host->window;
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    pthread_mutex_unlock(&host->lock);

    if (win) {
        pthread_mutex_lock(&host->drawLock);
        (void)HSUISurfaceWindowSetFrame(win, (double)x, (double)y, (double)w, (double)h, clamped);
        pthread_mutex_unlock(&host->drawLock);
        if (open)
            (void)SUIPopoverHostRedraw(host);
    }
}

void SUIPopoverHostApplyTheme(SUIPopoverHost *host, const HSUITheme *theme) {
    if (!host || !theme || !theme->valid)
        return;
    SUIPopoverProvider notifyProviders[SUI_POPOVER_MAX_KINDS];
    bool notifyPresent[SUI_POPOVER_MAX_KINDS];
    memset(notifyProviders, 0, sizeof(notifyProviders));
    memset(notifyPresent, 0, sizeof(notifyPresent));

    pthread_mutex_lock(&host->lock);
    host->theme = *theme;
    host->hasTheme = true;
    HSUISurfaceWindow *win = host->window;
    bool open = (host->activeKind != 0);
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    double scale = host->backingScale;
    bool moved = false;
    if (theme->metrics.menuBarHeight > 0.0) {
        host->menubarHeightPt = (int)llround(theme->metrics.menuBarHeight);
        if (open) {
            int newY = host->menubarHeightPt + 4;
            if (newY != host->yPt) {
                host->yPt = newY;
                y = newY;
                moved = true;
            }
        }
    }
    for (int i = 0; i < SUI_POPOVER_MAX_KINDS; i++) {
        notifyPresent[i] = host->providerPresent[i];
        notifyProviders[i] = host->providers[i];
    }
    pthread_mutex_unlock(&host->lock);

    for (int i = 0; i < SUI_POPOVER_MAX_KINDS; i++) {
        if (notifyPresent[i] && notifyProviders[i].themeChanged)
            notifyProviders[i].themeChanged(notifyProviders[i].ctx, theme);
    }
    if (win) {
        pthread_mutex_lock(&host->drawLock);
        (void)HSUISurfaceWindowApplyTheme(win, theme);
        if (moved)
            (void)HSUISurfaceWindowSetFrame(win, (double)x, (double)y, (double)w, (double)h, scale);
        pthread_mutex_unlock(&host->drawLock);
        if (open)
            (void)SUIPopoverHostRedraw(host);
    }
}

void SUIPopoverHostSetLocked(SUIPopoverHost *host, bool locked) {
    if (!host)
        return;
    pthread_mutex_lock(&host->lock);
    host->locked = locked;
    pthread_mutex_unlock(&host->lock);
    if (locked)
        SUIPopoverHostClose(host);
}

bool SUIPopoverHostHandlePointerDown(SUIPopoverHost *host, double screenXPt, double screenYPt) {
    if (!host)
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    SUIPopoverProvider provider = host->providers[kind];
    pthread_mutex_unlock(&host->lock);

    if (screenXPt < (double)x || screenXPt >= (double)(x + w) || screenYPt < (double)y ||
        screenYPt >= (double)(y + h)) {
        return false;
    }

    bool captured = false;
    bool needRedraw = false;
    if (provider.pointerDown)
        needRedraw = provider.pointerDown(provider.ctx, screenXPt - (double)x,
                                          screenYPt - (double)y, &captured);
    pthread_mutex_lock(&host->lock);
    if (host->activeKind == kind)
        host->pointerCaptured = captured;
    pthread_mutex_unlock(&host->lock);

    if (needRedraw)
        (void)SUIPopoverHostRedraw(host);
    return true;
}

bool SUIPopoverHostHandlePointerMove(SUIPopoverHost *host, double screenXPt, double screenYPt,
                                     bool leftButtonDown) {
    if (!host)
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    bool captured = host->pointerCaptured;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    SUIPopoverProvider provider = host->providers[kind];
    pthread_mutex_unlock(&host->lock);

    bool inside = (screenXPt >= (double)x && screenXPt < (double)(x + w) &&
                   screenYPt >= (double)y && screenYPt < (double)(y + h));
    if (!captured && !inside)
        return false;

    bool needRedraw = false;
    if (provider.pointerMove)
        needRedraw = provider.pointerMove(provider.ctx, screenXPt - (double)x,
                                          screenYPt - (double)y, captured && leftButtonDown);
    if (needRedraw)
        (void)SUIPopoverHostRedraw(host);
    return captured || inside;
}

bool SUIPopoverHostHandlePointerUp(SUIPopoverHost *host, double screenXPt, double screenYPt) {
    if (!host)
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    bool wasCaptured = host->pointerCaptured;
    host->pointerCaptured = false;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    SUIPopoverProvider provider = host->providers[kind];
    pthread_mutex_unlock(&host->lock);

    bool inside = (screenXPt >= (double)x && screenXPt < (double)(x + w) &&
                   screenYPt >= (double)y && screenYPt < (double)(y + h));
    if (!wasCaptured && !inside)
        return false;

    bool needRedraw = false;
    if (provider.pointerUp)
        needRedraw = provider.pointerUp(provider.ctx, screenXPt - (double)x, screenYPt - (double)y);
    if (needRedraw)
        (void)SUIPopoverHostRedraw(host);
    return true;
}

bool SUIPopoverHostHandleScroll(SUIPopoverHost *host, double screenXPt, double screenYPt,
                                double deltaY) {
    if (!host)
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    int x = host->xPt, y = host->yPt, w = host->wPt, h = host->hPt;
    SUIPopoverProvider provider = host->providers[kind];
    pthread_mutex_unlock(&host->lock);

    if (screenXPt < (double)x || screenXPt >= (double)(x + w) || screenYPt < (double)y ||
        screenYPt >= (double)(y + h))
        return false;

    bool handled = false;
    if (provider.scroll)
        handled =
            provider.scroll(provider.ctx, screenXPt - (double)x, screenYPt - (double)y, deltaY);
    if (handled)
        (void)SUIPopoverHostRedraw(host);
    return handled;
}

bool SUIPopoverHostHandleKeyDown(SUIPopoverHost *host, uint32_t hidUsage, uint32_t modifiers) {
    if (!host)
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    SUIPopoverProvider provider = host->providers[kind];
    HSUIOverlayCoordinator *coord = host->coordinator;
    pthread_mutex_unlock(&host->lock);

    bool consumed = false;
    if (provider.keyDown)
        consumed = provider.keyDown(provider.ctx, hidUsage, modifiers);
    if (!consumed && hidUsage == 0x29) {
        if (coord)
            (void)HSUIOverlayCoordinatorHandleEscape(coord);
        else
            SUIPopoverHostClose(host);
        return true;
    }
    if (consumed)
        (void)SUIPopoverHostRedraw(host);
    return consumed;
}

bool SUIPopoverHostHandleTextInput(SUIPopoverHost *host, const char *utf8) {
    if (!host || !utf8 || !utf8[0])
        return false;
    pthread_mutex_lock(&host->lock);
    uint32_t kind = host->activeKind;
    if (kind == 0 || kind >= SUI_POPOVER_MAX_KINDS || !host->providerPresent[kind]) {
        pthread_mutex_unlock(&host->lock);
        return false;
    }
    SUIPopoverProvider provider = host->providers[kind];
    pthread_mutex_unlock(&host->lock);

    bool consumed = false;
    if (provider.textInput)
        consumed = provider.textInput(provider.ctx, utf8);
    if (consumed)
        (void)SUIPopoverHostRedraw(host);
    return consumed;
}

uint32_t SUIPopoverHostGetActiveKind(const SUIPopoverHost *host) {
    if (!host)
        return 0;
    return host->activeKind;
}

bool SUIPopoverHostIsLocked(const SUIPopoverHost *host) {
    if (!host)
        return false;
    return host->locked ||
           (host->coordinator != NULL && HSUIOverlayCoordinatorIsLocked(host->coordinator));
}

bool SUIPopoverHostIsPointerCaptured(const SUIPopoverHost *host) {
    if (!host)
        return false;
    return host->pointerCaptured;
}

void SUIPopoverHostGetRectPt(const SUIPopoverHost *host, int *outX, int *outY, int *outW,
                             int *outH) {
    if (!host)
        return;
    if (outX)
        *outX = host->xPt;
    if (outY)
        *outY = host->yPt;
    if (outW)
        *outW = host->wPt;
    if (outH)
        *outH = host->hPt;
}
