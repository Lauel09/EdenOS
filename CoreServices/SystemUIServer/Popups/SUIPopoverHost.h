/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_POPOVER_HOST_H
#define SUI_POPOVER_HOST_H

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUIOverlayCoordinator.h>
#include <HarmonyShellUI/HSUISurfaceWindow.h>
#include <HarmonyShellUI/HSUITheme.h>

#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_POPOVER_MAX_KINDS 8

typedef struct SUIPopoverHost SUIPopoverHost;

/*
 * Content provider implemented by each HarmonyShellUI-backed status popover.
 * All callbacks run synchronously on the caller/UI thread unless documented
 * otherwise; heavy I/O or scans MUST be dispatched to a background queue by the
 * provider and report back via SUIPopoverHostRequestRedraw().
 */
typedef struct SUIPopoverProvider {
    void *ctx;
    void (*onOpen)(void *ctx, SUIPopoverHost *host);
    void (*onClose)(void *ctx);
    void (*measure)(void *ctx, const HSUITheme *theme, int *outWidthPt, int *outHeightPt);
    void (*draw)(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt, int heightPt);
    bool (*pointerDown)(void *ctx, double lx, double ly, bool *outCaptured);
    bool (*pointerMove)(void *ctx, double lx, double ly, bool dragging);
    bool (*pointerUp)(void *ctx, double lx, double ly);
    bool (*scroll)(void *ctx, double lx, double ly, double dy);
    bool (*keyDown)(void *ctx, uint32_t hidUsage, uint32_t modifiers);
    bool (*textInput)(void *ctx, const char *utf8);
    void (*themeChanged)(void *ctx, const HSUITheme *theme);
} SUIPopoverProvider;

typedef void (*SUIPopoverDismissNoticeFn)(uint32_t closedKind, HSUIOverlayDismissReason reason,
                                          void *userCtx);
typedef void (*SUIPopoverLockStateNoticeFn)(bool locked, void *userCtx);

typedef struct SUIPopoverHostConfig {
    dispatch_queue_t callbackQueue;
    const HSUISurfaceWindowOps *windowOps;    /* NULL = live SkyLight + IOSurface */
    const HSUIOverlayTransport *overlayTrans; /* NULL = live notifyd transport */
    const char *shieldStateTopic;             /* e.g. CA_SHIELD_STATE_NOTIFY_NAME */
    const char *inputGrabDismissedTopic;      /* NULL defaults to HSUI_INPUT_GRAB_DISMISSED_TOPIC */
    double backingScale;
    int displayWidthPt;
    int menubarHeightPt;
    const HSUITheme *initialTheme;
    SUIPopoverDismissNoticeFn onDismissed;
    void *onDismissedCtx;
    SUIPopoverLockStateNoticeFn onLockStateChanged;
    void *onLockStateChangedCtx;
} SUIPopoverHostConfig;

SUIPopoverHost *SUIPopoverHostCreate(const SUIPopoverHostConfig *config);
void SUIPopoverHostDestroy(SUIPopoverHost *host);

/* Register a HarmonyShellUI provider for a popover kind (SUI_POPOVER_*). */
void SUIPopoverHostRegister(SUIPopoverHost *host, uint32_t kind,
                            const SUIPopoverProvider *provider);
bool SUIPopoverHostHasProvider(const SUIPopoverHost *host, uint32_t kind);

/* Open/close/redraw a registered popover anchored horizontally at anchorXPt. */
bool SUIPopoverHostOpen(SUIPopoverHost *host, uint32_t kind, int anchorXPt);
void SUIPopoverHostClose(SUIPopoverHost *host);
bool SUIPopoverHostRedraw(SUIPopoverHost *host);

/* Safe to invoke from background worker threads (dispatches onto callbackQueue). */
void SUIPopoverHostRequestRedrawAsync(SUIPopoverHost *host);

/* Geometry, scale, theme, and lock-state synchronization. */
void SUIPopoverHostSetDisplayMetrics(SUIPopoverHost *host, int displayWidthPt, double backingScale);
void SUIPopoverHostApplyTheme(SUIPopoverHost *host, const HSUITheme *theme);
void SUIPopoverHostSetLocked(SUIPopoverHost *host, bool locked);

/* Input routing in logical screen coordinates (points). */
bool SUIPopoverHostHandlePointerDown(SUIPopoverHost *host, double screenXPt, double screenYPt);
bool SUIPopoverHostHandlePointerMove(SUIPopoverHost *host, double screenXPt, double screenYPt,
                                     bool leftButtonDown);
bool SUIPopoverHostHandlePointerUp(SUIPopoverHost *host, double screenXPt, double screenYPt);
bool SUIPopoverHostHandleScroll(SUIPopoverHost *host, double screenXPt, double screenYPt,
                                double deltaY);
bool SUIPopoverHostHandleKeyDown(SUIPopoverHost *host, uint32_t hidUsage, uint32_t modifiers);
bool SUIPopoverHostHandleTextInput(SUIPopoverHost *host, const char *utf8);

/* State inspection. */
uint32_t SUIPopoverHostGetActiveKind(const SUIPopoverHost *host);
bool SUIPopoverHostIsLocked(const SUIPopoverHost *host);
bool SUIPopoverHostIsPointerCaptured(const SUIPopoverHost *host);
void SUIPopoverHostGetRectPt(const SUIPopoverHost *host, int *outX, int *outY, int *outW,
                             int *outH);

/* Pure layout helper: compute clamped popover origin (exposed for host unit tests). */
void SUIPopoverHostComputeOrigin(int anchorXPt, int widthPt, int displayWidthPt,
                                 int menubarHeightPt, int *outXPt, int *outYPt);

#ifdef __cplusplus
}
#endif

#endif /* SUI_POPOVER_HOST_H */
