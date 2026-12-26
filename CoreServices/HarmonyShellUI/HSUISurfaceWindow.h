/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef HARMONY_SHELL_UI_SURFACE_WINDOW_H
#define HARMONY_SHELL_UI_SURFACE_WINDOW_H

#include "HSUICanvas.h"
#include "HSUITheme.h"

#include <eden/HarmonyMetrics.h>
#include <eden/SurfaceBackBuffer.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HSUISurfaceWindow HSUISurfaceWindow;

/* Window creation descriptor. All geometry is in logical points. */
typedef struct HSUISurfaceWindowDesc {
    uint32_t surfaceKind; /* HM_SHELL_SURFACE_DOCK / POPOVER / MENU / TOOLTIP / STACK */
    int32_t windowLevel;  /* Canonical HM_WIN_LEVEL_* from HarmonyMetrics.h */
    double originXPt;
    double originYPt;
    double widthPt;
    double heightPt;
    double backingScale;    /* Continuous [1.0, 4.0], clamped via hm_clamp_scale() */
    bool opaque;            /* Default false (premultiplied translucent shell surface) */
    bool allowBackdropBlur; /* Default false; blur stays OFF unless both this & theme opt in */
    const HSUITheme *theme; /* Optional initial theme snapshot */
} HSUISurfaceWindowDesc;

/*
 * Injectable backend operations for SkyLight / IOSurface.
 * Pass NULL to HSUISurfaceWindowCreateWithOps() (or use HSUISurfaceWindowCreate())
 * to use the real SkyLight + IOSurface backend on EdenOS.
 * Unit tests supply a mock vtable to verify locking, OOM, real bytes-per-row, and
 * auto-resize invariants without a live window server.
 */
typedef struct HSUISurfaceWindowOps {
    void *ctx;
    bool (*createWindow)(void *ctx, int32_t xPx, int32_t yPx, int32_t wPx, int32_t hPx,
                         int32_t level, bool opaque, uint32_t *outWid);
    void (*releaseWindow)(void *ctx, uint32_t wid);
    bool (*setWindowShape)(void *ctx, uint32_t wid, int32_t xPx, int32_t yPx, int32_t wPx,
                           int32_t hPx);
    bool (*setWindowLevel)(void *ctx, uint32_t wid, int32_t level);
    bool (*orderWindow)(void *ctx, uint32_t wid, bool visible);
    bool (*setWindowSurface)(void *ctx, uint32_t wid, void *surfaceHandle);
    bool (*flushWindow)(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx);
    bool (*setBackdropMaterial)(void *ctx, uint32_t wid, int32_t material, int32_t appearance,
                                float blurRadiusPx, float cornerRadiusPx, float tintOpacity);
    /* stdDevPt, offsetXPt and offsetYPt are points; SkyLight scales them. */
    bool (*setShadowAndRim)(void *ctx, uint32_t wid, double stdDevPt, double density,
                            int32_t offsetXPt, int32_t offsetYPt, int32_t flags);
    bool (*createSurface)(void *ctx, int32_t wPx, int32_t hPx, void **outSurfaceHandle,
                          size_t *outBytesPerRow);
    void (*releaseSurface)(void *ctx, void *surfaceHandle);
    void *(*lockSurface)(void *ctx, void *surfaceHandle);
    void (*unlockSurface)(void *ctx, void *surfaceHandle);
    /* Optional: return real allocated byte size of surfaceHandle (defaults to
     * IOSurfaceGetAllocSize() in production, or bytesPerRow * heightPx if NULL). */
    size_t (*getSurfaceAllocSize)(void *ctx, void *surfaceHandle);
    /* Optional: override eden_back_buffer_begin() (NULL uses default eden_back_buffer_begin). */
    uint8_t *(*beginBackBuffer)(void *ctx, eden_back_buffer_t *backBuffer, size_t size);
} HSUISurfaceWindowOps;

/*
 * Draw callback invoked by HSUISurfaceWindowDraw().
 * Runs synchronously with the IOSurface UNLOCKED and with the window state lock
 * NOT held while drawing into the private eden_back_buffer_t. Read-only
 * HSUISurfaceWindowGet* accessors are safe inside drawFn, but mutating calls
 * (HSUISurfaceWindowSetFrame, HSUISurfaceWindowDraw, HSUISurfaceWindowDestroy)
 * MUST NOT be called from inside drawFn (reentrant SetFrame/Draw return false).
 * The IOSurface is locked only afterwards for the single eden_back_buffer_end()
 * publish copy.
 */
typedef void (*HSUISurfaceWindowDrawFn)(HSUICanvas *canvas, void *userCtx);

/* Create a shell surface window backed by SkyLight + IOSurface. */
HSUISurfaceWindow *HSUISurfaceWindowCreate(const HSUISurfaceWindowDesc *desc);

/* Create a shell surface window with explicit backend operations (for testing). */
HSUISurfaceWindow *HSUISurfaceWindowCreateWithOps(const HSUISurfaceWindowDesc *desc,
                                                  const HSUISurfaceWindowOps *ops);

/* Release window, IOSurface, and private back buffer. */
void HSUISurfaceWindowDestroy(HSUISurfaceWindow *win);

/*
 * Update logical frame (in points) and/or backing scale ([1.0, 4.0]).
 * When pixel dimensions change, allocates the new IOSurface (querying its real
 * bytes-per-row and allocation size) and stages it without attaching it yet;
 * the next HSUISurfaceWindowDraw() renders into the new surface first and then
 * commits surface + shape atomically (avoiding blank frames and rolling back to
 * the previous surface if setWindowShape fails).
 * On surface allocation or move failure, preserves previous state and returns false.
 */
bool HSUISurfaceWindowSetFrame(HSUISurfaceWindow *win, double originXPt, double originYPt,
                               double widthPt, double heightPt, double backingScale);

/* Update window level (use canonical HM_WIN_LEVEL_* constants). */
bool HSUISurfaceWindowSetLevel(HSUISurfaceWindow *win, int32_t windowLevel);

/* Apply live theme snapshot (corner radius from hm_shell_surface_corner_radius_pt,
 * appearance, shadow/rim, and opt-in backdrop blur which defaults to OFF). */
bool HSUISurfaceWindowApplyTheme(HSUISurfaceWindow *win, const HSUITheme *theme);

/* Show (order above) or hide (order out) the window. */
bool HSUISurfaceWindowShow(HSUISurfaceWindow *win);
bool HSUISurfaceWindowHide(HSUISurfaceWindow *win);

/*
 * Flicker-free double-buffered draw pass:
 *   1. Allocates/clears the private back buffer via eden_back_buffer_begin()
 *      using the surface's real bytes-per-row (IOSurface remains UNLOCKED).
 *      Returns false cleanly if eden_back_buffer_begin() returns NULL.
 *   2. Invokes drawFn(&canvas, userCtx) on the private back buffer (IOSurface UNLOCKED).
 *   3. Locks the IOSurface ONLY for the final eden_back_buffer_end() copy, unlocks it,
 *      and flushes the window.
 */
bool HSUISurfaceWindowDraw(HSUISurfaceWindow *win, HSUISurfaceWindowDrawFn drawFn, void *userCtx);

/* Accessors (thread-safe snapshots). */
uint32_t HSUISurfaceWindowGetWindowID(const HSUISurfaceWindow *win);
int32_t HSUISurfaceWindowGetWidthPx(const HSUISurfaceWindow *win);
int32_t HSUISurfaceWindowGetHeightPx(const HSUISurfaceWindow *win);
size_t HSUISurfaceWindowGetBytesPerRow(const HSUISurfaceWindow *win);
double HSUISurfaceWindowGetBackingScale(const HSUISurfaceWindow *win);
double HSUISurfaceWindowGetCornerRadiusPt(const HSUISurfaceWindow *win);
bool HSUISurfaceWindowIsVisible(const HSUISurfaceWindow *win);
HarmonyRectPt HSUISurfaceWindowGetFramePt(const HSUISurfaceWindow *win);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_SHELL_UI_SURFACE_WINDOW_H */
