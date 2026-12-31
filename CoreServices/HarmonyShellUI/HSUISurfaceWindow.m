/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

#include "HSUISurfaceWindow.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOSurface/IOSurface.h>
#include <math.h>
#include <os/lock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(HSUI_HOST_TEST)
#include <SkyLight/SkyLight.h>
#endif

struct HSUISurfaceWindow {
    os_unfair_lock lock;
    HSUISurfaceWindowOps ops;
    uint32_t wid;
    void *surface;
    eden_back_buffer_t backBuffer;

    uint32_t surfaceKind;
    int32_t windowLevel;
    double originXPt;
    double originYPt;
    double widthPt;
    double heightPt;
    double backingScale;
    int32_t originXPx;
    int32_t originYPx;
    int32_t widthPx;
    int32_t heightPx;
    size_t bytesPerRow;
    size_t surfaceAllocBytes;

    /* Staged resized surface drawn before attaching so no blank frame shows. */
    void *pendingSurface;
    double pendingOriginXPt;
    double pendingOriginYPt;
    double pendingWidthPt;
    double pendingHeightPt;
    double pendingBackingScale;
    int32_t pendingOriginXPx;
    int32_t pendingOriginYPx;
    int32_t pendingWidthPx;
    int32_t pendingHeightPx;
    size_t pendingBytesPerRow;
    size_t pendingSurfaceAllocBytes;
    bool pendingResize;

    bool drawing;
    bool opaque;
    bool allowBackdropBlur;
    bool visible;

    bool hasTheme;
    CUIHarmonyThemeFamily themeFamily;
    bool dark;
    bool themeEnableBackdropBlur;
    bool themeNoShadowRim;
    double cornerRadiusPt;
};

/* ==========================================================================
 * Production SkyLight + IOSurface Backend (EdenOS)
 * ========================================================================== */

#if !defined(HSUI_HOST_TEST)

static CGSConnectionID hsui_sls_cid(void) {
    return SLSMainConnectionID();
}

static bool hsui_sls_create_window(void *ctx, int32_t xPx, int32_t yPx, int32_t wPx, int32_t hPx,
                                   int32_t level, bool opaque, uint32_t *outWid) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || !outWid || wPx <= 0 || hPx <= 0) {
        return false;
    }
    CGRect rect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != kSLSErrorSuccess || !rgn) {
        return false;
    }
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 2, (float)xPx, (float)yPx, rgn, &wid);
    SLSReleaseRegion(rgn);
    if (rc != kSLSErrorSuccess || wid == 0) {
        return false;
    }
    (void)SLSSetWindowLevel(cid, wid, level);
    (void)SLSSetWindowOpacity(cid, wid, opaque);
    *outWid = (uint32_t)wid;
    return true;
}

static void hsui_sls_release_window(void *ctx, uint32_t wid) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid != 0 && wid != 0) {
        (void)SLSOrderWindow(cid, (CGSWindowID)wid, kCGSOrderOut, 0);
        (void)SLSReleaseWindow(cid, (CGSWindowID)wid);
    }
}

static bool hsui_sls_set_window_shape(void *ctx, uint32_t wid, int32_t xPx, int32_t yPx,
                                      int32_t wPx, int32_t hPx) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0 || wPx <= 0 || hPx <= 0) {
        return false;
    }
    CGRect rect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != kSLSErrorSuccess || !rgn) {
        return false;
    }
    int rc = SLSSetWindowShape(cid, (CGSWindowID)wid, (float)xPx, (float)yPx, rgn);
    SLSReleaseRegion(rgn);
    return rc == kSLSErrorSuccess;
}

static bool hsui_sls_set_window_level(void *ctx, uint32_t wid, int32_t level) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0) {
        return false;
    }
    return SLSSetWindowLevel(cid, (CGSWindowID)wid, level) == kSLSErrorSuccess;
}

static bool hsui_sls_order_window(void *ctx, uint32_t wid, bool visible) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0) {
        return false;
    }
    CGSWindowOrderingMode mode = visible ? kCGSOrderAbove : kCGSOrderOut;
    return SLSOrderWindow(cid, (CGSWindowID)wid, mode, 0) == kSLSErrorSuccess;
}

static bool hsui_sls_set_window_surface(void *ctx, uint32_t wid, void *surfaceHandle) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0 || !surfaceHandle) {
        return false;
    }
    return SLSSetWindowSurface(cid, (CGSWindowID)wid, (IOSurfaceRef)surfaceHandle) ==
           kSLSErrorSuccess;
}

static bool hsui_sls_flush_window(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0 || wPx <= 0 || hPx <= 0) {
        return false;
    }
    CGRect flushRect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    return SLSFlushWindow(cid, (CGSWindowID)wid, NULL, flushRect) == kSLSErrorSuccess;
}

static bool hsui_sls_set_backdrop_material(void *ctx, uint32_t wid, int32_t material,
                                           int32_t appearance, float blurRadiusPx,
                                           float cornerRadiusPx, float tintOpacity) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0) {
        return false;
    }
    return SLSWindowSetBackdropMaterial(cid, (CGSWindowID)wid, material, appearance, blurRadiusPx,
                                        cornerRadiusPx, tintOpacity) == kSLSErrorSuccess;
}

static bool hsui_sls_set_shadow_and_rim(void *ctx, uint32_t wid, double stdDevPt, double density,
                                        int32_t offsetXPt, int32_t offsetYPt, int32_t flags) {
    (void)ctx;
    CGSConnectionID cid = hsui_sls_cid();
    if (cid == 0 || wid == 0) {
        return false;
    }
    return SLSSetWindowShadowAndRimParameters(cid, (CGSWindowID)wid, (CGFloat)stdDevPt,
                                              (CGFloat)density, offsetXPt, offsetYPt,
                                              flags) == kSLSErrorSuccess;
}

static bool hsui_sls_create_surface(void *ctx, int32_t wPx, int32_t hPx, void **outSurfaceHandle,
                                    size_t *outBytesPerRow) {
    (void)ctx;
    if (!outSurfaceHandle || !outBytesPerRow || wPx <= 0 || hPx <= 0) {
        return false;
    }
    int bpe = 4;
    int bprHint = wPx * bpe;
    int pf = (int)0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!props) {
        return false;
    }
    CFNumberRef nW = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &wPx);
    CFNumberRef nH = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &hPx);
    CFNumberRef nBPE = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bprHint);
    CFNumberRef nPF = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pf);

    IOSurfaceRef surf = NULL;
    if (nW && nH && nBPE && nBPR && nPF) {
        CFDictionarySetValue(props, kIOSurfaceWidth, nW);
        CFDictionarySetValue(props, kIOSurfaceHeight, nH);
        CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
        CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
        CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
        surf = IOSurfaceCreate(props);
    }

    if (nW) {
        CFRelease(nW);
    }
    if (nH) {
        CFRelease(nH);
    }
    if (nBPE) {
        CFRelease(nBPE);
    }
    if (nBPR) {
        CFRelease(nBPR);
    }
    if (nPF) {
        CFRelease(nPF);
    }
    CFRelease(props);

    if (!surf) {
        return false;
    }
    size_t realBpr = IOSurfaceGetBytesPerRow(surf);
    if (realBpr < (size_t)wPx * 4u) {
        CFRelease(surf);
        return false;
    }
    *outSurfaceHandle = (void *)surf;
    *outBytesPerRow = realBpr;
    return true;
}

static void hsui_sls_release_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (surfaceHandle) {
        CFRelease((IOSurfaceRef)surfaceHandle);
    }
}

static void *hsui_sls_lock_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (!surfaceHandle) {
        return NULL;
    }
    IOSurfaceRef surf = (IOSurfaceRef)surfaceHandle;
    if (IOSurfaceLock(surf, 0, NULL) != 0) {
        return NULL;
    }
    void *base = IOSurfaceGetBaseAddress(surf);
    if (!base) {
        (void)IOSurfaceUnlock(surf, 0, NULL);
        return NULL;
    }
    return base;
}

static void hsui_sls_unlock_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (surfaceHandle) {
        (void)IOSurfaceUnlock((IOSurfaceRef)surfaceHandle, 0, NULL);
    }
}

static size_t hsui_sls_get_surface_alloc_size(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (!surfaceHandle) {
        return 0;
    }
    return IOSurfaceGetAllocSize((IOSurfaceRef)surfaceHandle);
}

static HSUISurfaceWindowOps hsui_default_ops(void) {
    HSUISurfaceWindowOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.createWindow = hsui_sls_create_window;
    ops.releaseWindow = hsui_sls_release_window;
    ops.setWindowShape = hsui_sls_set_window_shape;
    ops.setWindowLevel = hsui_sls_set_window_level;
    ops.orderWindow = hsui_sls_order_window;
    ops.setWindowSurface = hsui_sls_set_window_surface;
    ops.flushWindow = hsui_sls_flush_window;
    ops.setBackdropMaterial = hsui_sls_set_backdrop_material;
    ops.setShadowAndRim = hsui_sls_set_shadow_and_rim;
    ops.createSurface = hsui_sls_create_surface;
    ops.releaseSurface = hsui_sls_release_surface;
    ops.lockSurface = hsui_sls_lock_surface;
    ops.unlockSurface = hsui_sls_unlock_surface;
    ops.getSurfaceAllocSize = hsui_sls_get_surface_alloc_size;
    return ops;
}

#else

static HSUISurfaceWindowOps hsui_default_ops(void) {
    HSUISurfaceWindowOps ops;
    memset(&ops, 0, sizeof(ops));
    return ops;
}

#endif /* !HSUI_HOST_TEST */

/* ==========================================================================
 * Internal Helpers
 * ========================================================================== */

static int32_t hsui_backdrop_material_for_kind(uint32_t surfaceKind) {
    switch (surfaceKind) {
    case HM_SHELL_SURFACE_DOCK:
        return 6; /* SLBackdropMaterialDock */
    case HM_SHELL_SURFACE_MENU:
        return 2; /* SLBackdropMaterialMenu */
    case HM_SHELL_SURFACE_TOOLTIP:
        return 5; /* SLBackdropMaterialHUDWindow */
    case HM_SHELL_SURFACE_STACK:
    case HM_SHELL_SURFACE_POPOVER:
    default:
        return 3; /* SLBackdropMaterialPopover */
    }
}

static void hsui_apply_material_locked(HSUISurfaceWindow *win) {
    if (!win || win->wid == 0) {
        return;
    }
    double cornerPt = win->cornerRadiusPt;
    if (cornerPt <= 0.0) {
        cornerPt = HSUIThemeCornerRadiusForSurface(NULL, win->surfaceKind);
        win->cornerRadiusPt = cornerPt;
    }

    double scale = win->backingScale;
    float cornerPx = (float)(cornerPt * scale);

    /* Blur is strictly OFF by default unless both window AND theme opt in. */
    bool blurOn = (win->allowBackdropBlur && win->hasTheme && win->themeEnableBackdropBlur);
    float blurPx = blurOn ? (float)(24.0 * scale) : 0.0f;

    int32_t material = hsui_backdrop_material_for_kind(win->surfaceKind);
    int32_t appearance = win->dark ? 2 : 1; /* Dark : Light */

    if (win->ops.setBackdropMaterial) {
        (void)win->ops.setBackdropMaterial(win->ops.ctx, win->wid, material, appearance, blurPx,
                                           cornerPx, -1.0f);
    }

    if (win->ops.setShadowAndRim) {
        if (win->themeNoShadowRim) {
            (void)win->ops.setShadowAndRim(win->ops.ctx, win->wid, 0.0, 0.0, 0, 0, 0);
        } else {
            double stdDevPt = (win->surfaceKind == HM_SHELL_SURFACE_MENU) ? 16.0 : 18.0;
            double density = (win->surfaceKind == HM_SHELL_SURFACE_MENU) ? 0.38 : 0.42;
            double offsetYPt = (win->surfaceKind == HM_SHELL_SURFACE_MENU) ? 6.0 : 8.0;
            if (win->surfaceKind == HM_SHELL_SURFACE_TOOLTIP) {
                stdDevPt = 10.0;
                density = 0.30;
                offsetYPt = 4.0;
            }
            (void)win->ops.setShadowAndRim(win->ops.ctx, win->wid, stdDevPt, density, 0,
                                           (int32_t)lround(offsetYPt), 0);
        }
    }
}

static bool hsui_validate_ops(const HSUISurfaceWindowOps *ops) {
    if (!ops) {
        return false;
    }
    return ops->createWindow && ops->releaseWindow && ops->setWindowShape && ops->orderWindow &&
           ops->setWindowSurface && ops->flushWindow && ops->createSurface && ops->releaseSurface &&
           ops->lockSurface && ops->unlockSurface;
}

static int32_t hsui_dim_px(double pt, double scale) {
    int32_t px = hm_pt_to_px(pt, scale);
    return (px > 0) ? px : 1;
}

static size_t hsui_surface_alloc_size(const HSUISurfaceWindowOps *ops, void *surf, size_t bpr,
                                      int32_t hPx) {
    if (!ops || !surf || hPx <= 0) {
        return 0;
    }
    if (ops->getSurfaceAllocSize) {
        return ops->getSurfaceAllocSize(ops->ctx, surf);
    }
    size_t heightSz = (size_t)hPx;
    if (bpr > SIZE_MAX / heightSz) {
        return 0;
    }
    return bpr * heightSz;
}

static bool hsui_validate_surface_geometry(int32_t wPx, int32_t hPx, size_t bpr, size_t allocBytes,
                                           size_t *outTotalBytes) {
    if (wPx <= 0 || hPx <= 0 || bpr < (size_t)wPx * 4u) {
        return false;
    }
    size_t heightSz = (size_t)hPx;
    if (bpr > SIZE_MAX / heightSz) {
        return false;
    }
    size_t totalBytes = bpr * heightSz;
    if (allocBytes < totalBytes) {
        return false;
    }
    if (outTotalBytes) {
        *outTotalBytes = totalBytes;
    }
    return true;
}

/* ==========================================================================
 * Public API
 * ========================================================================== */

HSUISurfaceWindow *HSUISurfaceWindowCreate(const HSUISurfaceWindowDesc *desc) {
    return HSUISurfaceWindowCreateWithOps(desc, NULL);
}

HSUISurfaceWindow *HSUISurfaceWindowCreateWithOps(const HSUISurfaceWindowDesc *desc,
                                                  const HSUISurfaceWindowOps *ops) {
    if (!desc || !isfinite(desc->widthPt) || !isfinite(desc->heightPt) || desc->widthPt <= 0.0 ||
        desc->heightPt <= 0.0 || !isfinite(desc->originXPt) || !isfinite(desc->originYPt)) {
        return NULL;
    }

    HSUISurfaceWindowOps resolved = ops ? *ops : hsui_default_ops();
    if (!hsui_validate_ops(&resolved)) {
        return NULL;
    }

    double scale = hm_clamp_scale(desc->backingScale);
    int32_t xPx = hm_pt_to_px(desc->originXPt, scale);
    int32_t yPx = hm_pt_to_px(desc->originYPt, scale);
    int32_t wPx = hsui_dim_px(desc->widthPt, scale);
    int32_t hPx = hsui_dim_px(desc->heightPt, scale);

    HSUISurfaceWindow *win = (HSUISurfaceWindow *)calloc(1, sizeof(HSUISurfaceWindow));
    if (!win) {
        return NULL;
    }
    win->lock = OS_UNFAIR_LOCK_INIT;
    win->ops = resolved;
    win->surfaceKind = desc->surfaceKind;
    win->windowLevel = desc->windowLevel;
    win->originXPt = desc->originXPt;
    win->originYPt = desc->originYPt;
    win->widthPt = desc->widthPt;
    win->heightPt = desc->heightPt;
    win->backingScale = scale;
    win->originXPx = xPx;
    win->originYPx = yPx;
    win->widthPx = wPx;
    win->heightPx = hPx;
    win->opaque = desc->opaque;
    win->allowBackdropBlur = desc->allowBackdropBlur;
    win->visible = false;

    if (desc->theme && desc->theme->valid) {
        win->hasTheme = true;
        win->themeFamily = desc->theme->family;
        win->dark = desc->theme->dark;
        win->themeEnableBackdropBlur = desc->theme->backdropBlurEnabled;
        win->themeNoShadowRim = (win->surfaceKind == HM_SHELL_SURFACE_DOCK &&
                                 strcmp(desc->theme->styles.dockShape, "shelf") == 0);
        win->cornerRadiusPt = HSUIThemeCornerRadiusForSurface(desc->theme, win->surfaceKind);
    } else {
        win->hasTheme = false;
        win->themeFamily = CUIHarmonyThemeFamilyModern;
        win->dark = false;
        win->themeEnableBackdropBlur = false;
        win->cornerRadiusPt = HSUIThemeCornerRadiusForSurface(NULL, win->surfaceKind);
    }

    if (!win->ops.createWindow(win->ops.ctx, xPx, yPx, wPx, hPx, desc->windowLevel, desc->opaque,
                               &win->wid) ||
        win->wid == 0) {
        free(win);
        return NULL;
    }

    void *surf = NULL;
    size_t bpr = 0;
    if (!win->ops.createSurface(win->ops.ctx, wPx, hPx, &surf, &bpr) || !surf) {
        win->ops.releaseWindow(win->ops.ctx, win->wid);
        free(win);
        return NULL;
    }
    size_t allocBytes = hsui_surface_alloc_size(&win->ops, surf, bpr, hPx);
    if (!hsui_validate_surface_geometry(wPx, hPx, bpr, allocBytes, NULL)) {
        win->ops.releaseSurface(win->ops.ctx, surf);
        win->ops.releaseWindow(win->ops.ctx, win->wid);
        free(win);
        return NULL;
    }

    if (!win->ops.setWindowSurface(win->ops.ctx, win->wid, surf)) {
        win->ops.releaseSurface(win->ops.ctx, surf);
        win->ops.releaseWindow(win->ops.ctx, win->wid);
        free(win);
        return NULL;
    }

    win->surface = surf;
    win->bytesPerRow = bpr;
    win->surfaceAllocBytes = allocBytes;
    hsui_apply_material_locked(win);
    return win;
}

void HSUISurfaceWindowDestroy(HSUISurfaceWindow *win) {
    if (!win) {
        return;
    }
    os_unfair_lock_lock(&win->lock);
    uint32_t wid = win->wid;
    void *surf = win->surface;
    void *pendingSurf = win->pendingSurface;
    uint8_t *backPixels = win->backBuffer.pixels;
    win->wid = 0;
    win->surface = NULL;
    win->pendingSurface = NULL;
    win->pendingResize = false;
    win->backBuffer.pixels = NULL;
    win->backBuffer.capacity = 0;
    win->visible = false;
    HSUISurfaceWindowOps ops = win->ops;
    os_unfair_lock_unlock(&win->lock);

    if (wid != 0 && ops.releaseWindow) {
        ops.releaseWindow(ops.ctx, wid);
    }
    if (pendingSurf && ops.releaseSurface) {
        ops.releaseSurface(ops.ctx, pendingSurf);
    }
    if (surf && ops.releaseSurface) {
        ops.releaseSurface(ops.ctx, surf);
    }
    free(backPixels);
    free(win);
}

bool HSUISurfaceWindowSetFrame(HSUISurfaceWindow *win, double originXPt, double originYPt,
                               double widthPt, double heightPt, double backingScale) {
    if (!win || !isfinite(originXPt) || !isfinite(originYPt) || !isfinite(widthPt) ||
        !isfinite(heightPt) || widthPt <= 0.0 || heightPt <= 0.0) {
        return false;
    }

    double scale = hm_clamp_scale(backingScale);
    int32_t xPx = hm_pt_to_px(originXPt, scale);
    int32_t yPx = hm_pt_to_px(originYPt, scale);
    int32_t wPx = hsui_dim_px(widthPt, scale);
    int32_t hPx = hsui_dim_px(heightPt, scale);

    os_unfair_lock_lock(&win->lock);
    if (win->wid == 0 || win->drawing) {
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    bool sizePxChanged = (wPx != win->widthPx || hPx != win->heightPx);
    bool scaleChanged = (fabs(scale - win->backingScale) > 1e-6);

    if (sizePxChanged) {
        /*
         * Allocate the resized surface now, but do NOT attach it or change the
         * window shape yet. HSUISurfaceWindowDraw() renders the new content into
         * pendingSurface first, then commits surface + shape atomically (with
         * rollback to win->surface on failure), preventing both blank frames
         * and surface/dimension mismatches.
         */
        void *newSurf = NULL;
        size_t newBpr = 0;
        if (!win->ops.createSurface(win->ops.ctx, wPx, hPx, &newSurf, &newBpr) || !newSurf) {
            os_unfair_lock_unlock(&win->lock);
            return false;
        }
        size_t newAlloc = hsui_surface_alloc_size(&win->ops, newSurf, newBpr, hPx);
        if (!hsui_validate_surface_geometry(wPx, hPx, newBpr, newAlloc, NULL)) {
            win->ops.releaseSurface(win->ops.ctx, newSurf);
            os_unfair_lock_unlock(&win->lock);
            return false;
        }

        if (win->pendingSurface) {
            win->ops.releaseSurface(win->ops.ctx, win->pendingSurface);
        }
        win->pendingSurface = newSurf;
        win->pendingOriginXPt = originXPt;
        win->pendingOriginYPt = originYPt;
        win->pendingWidthPt = widthPt;
        win->pendingHeightPt = heightPt;
        win->pendingBackingScale = scale;
        win->pendingOriginXPx = xPx;
        win->pendingOriginYPx = yPx;
        win->pendingWidthPx = wPx;
        win->pendingHeightPx = hPx;
        win->pendingBytesPerRow = newBpr;
        win->pendingSurfaceAllocBytes = newAlloc;
        win->pendingResize = true;
        os_unfair_lock_unlock(&win->lock);
        return true;
    }

    /* Pixel size matches committed surface: discard any superseded staged resize. */
    if (!win->ops.setWindowShape(win->ops.ctx, win->wid, xPx, yPx, wPx, hPx)) {
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    if (win->pendingSurface) {
        win->ops.releaseSurface(win->ops.ctx, win->pendingSurface);
        win->pendingSurface = NULL;
    }
    win->pendingResize = false;

    win->originXPt = originXPt;
    win->originYPt = originYPt;
    win->widthPt = widthPt;
    win->heightPt = heightPt;
    win->backingScale = scale;
    win->originXPx = xPx;
    win->originYPx = yPx;
    win->widthPx = wPx;
    win->heightPx = hPx;

    if (scaleChanged) {
        hsui_apply_material_locked(win);
    }

    os_unfair_lock_unlock(&win->lock);
    return true;
}

bool HSUISurfaceWindowSetLevel(HSUISurfaceWindow *win, int32_t windowLevel) {
    if (!win) {
        return false;
    }
    os_unfair_lock_lock(&win->lock);
    bool ok = true;
    if (win->wid != 0 && win->ops.setWindowLevel) {
        ok = win->ops.setWindowLevel(win->ops.ctx, win->wid, windowLevel);
    }
    if (ok) {
        win->windowLevel = windowLevel;
    }
    os_unfair_lock_unlock(&win->lock);
    return ok;
}

bool HSUISurfaceWindowApplyTheme(HSUISurfaceWindow *win, const HSUITheme *theme) {
    if (!win || !theme || !theme->valid) {
        return false;
    }
    os_unfair_lock_lock(&win->lock);
    win->hasTheme = true;
    win->themeFamily = theme->family;
    win->dark = theme->dark;
    win->themeEnableBackdropBlur = theme->backdropBlurEnabled;
    win->themeNoShadowRim = (win->surfaceKind == HM_SHELL_SURFACE_DOCK &&
                             strcmp(theme->styles.dockShape, "shelf") == 0);
    win->cornerRadiusPt = HSUIThemeCornerRadiusForSurface(theme, win->surfaceKind);
    hsui_apply_material_locked(win);
    os_unfair_lock_unlock(&win->lock);
    return true;
}

bool HSUISurfaceWindowShow(HSUISurfaceWindow *win) {
    if (!win) {
        return false;
    }
    os_unfair_lock_lock(&win->lock);
    bool ok = (win->wid != 0) && win->ops.orderWindow(win->ops.ctx, win->wid, true);
    if (ok) {
        win->visible = true;
    }
    os_unfair_lock_unlock(&win->lock);
    return ok;
}

bool HSUISurfaceWindowHide(HSUISurfaceWindow *win) {
    if (!win) {
        return false;
    }
    os_unfair_lock_lock(&win->lock);
    bool ok = (win->wid != 0) && win->ops.orderWindow(win->ops.ctx, win->wid, false);
    if (ok) {
        win->visible = false;
    }
    os_unfair_lock_unlock(&win->lock);
    return ok;
}

bool HSUISurfaceWindowDraw(HSUISurfaceWindow *win, HSUISurfaceWindowDrawFn drawFn, void *userCtx) {
    if (!win || !drawFn) {
        return false;
    }

    os_unfair_lock_lock(&win->lock);
    if (win->wid == 0 || win->drawing) {
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    bool usePending = (win->pendingResize && win->pendingSurface != NULL);
    void *targetSurf = usePending ? win->pendingSurface : win->surface;
    int32_t targetW = usePending ? win->pendingWidthPx : win->widthPx;
    int32_t targetH = usePending ? win->pendingHeightPx : win->heightPx;
    size_t targetBpr = usePending ? win->pendingBytesPerRow : win->bytesPerRow;
    size_t cachedAlloc = usePending ? win->pendingSurfaceAllocBytes : win->surfaceAllocBytes;
    double targetScale = usePending ? win->pendingBackingScale : win->backingScale;

    size_t realAlloc = win->ops.getSurfaceAllocSize
                           ? win->ops.getSurfaceAllocSize(win->ops.ctx, targetSurf)
                           : cachedAlloc;
    size_t totalBytes = 0;
    if (!targetSurf ||
        !hsui_validate_surface_geometry(targetW, targetH, targetBpr, realAlloc, &totalBytes)) {
        fprintf(stderr, "HarmonyShellUI: surface size mismatch (%dx%d bpr=%zu alloc=%zu)\n",
                targetW, targetH, targetBpr, realAlloc);
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    /* Step 1: Allocate/clear private back buffer with IOSurface UNLOCKED. */
    uint8_t *backPixels = win->ops.beginBackBuffer
                              ? win->ops.beginBackBuffer(win->ops.ctx, &win->backBuffer, totalBytes)
                              : eden_back_buffer_begin(&win->backBuffer, totalBytes);
    if (!backPixels) {
        fprintf(stderr,
                "HarmonyShellUI: eden_back_buffer_begin failed for %dx%d (bpr=%zu, bytes=%zu)\n",
                targetW, targetH, targetBpr, totalBytes);
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    HSUICanvas canvas;
    if (!HSUICanvasInit(&canvas, backPixels, targetW, targetH, targetBpr, targetScale)) {
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    /* Release state lock during drawFn so read-only accessors never deadlock. */
    win->drawing = true;
    os_unfair_lock_unlock(&win->lock);

    /* Step 2: Render into private back buffer using the surface's real bytesPerRow
     * while the IOSurface remains completely UNLOCKED. */
    drawFn(&canvas, userCtx);

    /* Step 3: Re-acquire lock, re-validate real surface allocation, lock IOSurface
     * ONLY for the single eden_back_buffer_end() publish copy, then unlock it. */
    os_unfair_lock_lock(&win->lock);
    if (win->wid == 0) {
        win->drawing = false;
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    size_t copyAlloc = win->ops.getSurfaceAllocSize
                           ? win->ops.getSurfaceAllocSize(win->ops.ctx, targetSurf)
                           : cachedAlloc;
    if (copyAlloc < totalBytes) {
        fprintf(stderr, "HarmonyShellUI: refusing copy of %zu bytes into surface of %zu bytes\n",
                totalBytes, copyAlloc);
        win->drawing = false;
        os_unfair_lock_unlock(&win->lock);
        return false;
    }

    void *surfaceBase = win->ops.lockSurface(win->ops.ctx, targetSurf);
    if (!surfaceBase) {
        win->drawing = false;
        os_unfair_lock_unlock(&win->lock);
        return false;
    }
    eden_back_buffer_end(&win->backBuffer, surfaceBase, totalBytes);
    win->ops.unlockSurface(win->ops.ctx, targetSurf);

    /* Step 4: If this draw populated a staged resized surface, attach it and
     * update window shape atomically (rolling back to win->surface on failure). */
    if (usePending) {
        void *oldSurf = win->surface;
        if (!win->ops.setWindowSurface(win->ops.ctx, win->wid, targetSurf)) {
            win->ops.releaseSurface(win->ops.ctx, targetSurf);
            win->pendingSurface = NULL;
            win->pendingResize = false;
            win->drawing = false;
            os_unfair_lock_unlock(&win->lock);
            return false;
        }
        if (!win->ops.setWindowShape(win->ops.ctx, win->wid, win->pendingOriginXPx,
                                     win->pendingOriginYPx, targetW, targetH)) {
            /* Roll back to the previous attached surface so size & surface never diverge. */
            if (oldSurf) {
                (void)win->ops.setWindowSurface(win->ops.ctx, win->wid, oldSurf);
            }
            win->ops.releaseSurface(win->ops.ctx, targetSurf);
            win->pendingSurface = NULL;
            win->pendingResize = false;
            win->drawing = false;
            os_unfair_lock_unlock(&win->lock);
            return false;
        }

        bool scaleChanged = (fabs(win->pendingBackingScale - win->backingScale) > 1e-6);
        win->surface = targetSurf;
        win->originXPt = win->pendingOriginXPt;
        win->originYPt = win->pendingOriginYPt;
        win->widthPt = win->pendingWidthPt;
        win->heightPt = win->pendingHeightPt;
        win->backingScale = win->pendingBackingScale;
        win->originXPx = win->pendingOriginXPx;
        win->originYPx = win->pendingOriginYPx;
        win->widthPx = targetW;
        win->heightPx = targetH;
        win->bytesPerRow = targetBpr;
        win->surfaceAllocBytes = copyAlloc;
        win->pendingSurface = NULL;
        win->pendingResize = false;

        if (scaleChanged) {
            hsui_apply_material_locked(win);
        }
        if (oldSurf) {
            win->ops.releaseSurface(win->ops.ctx, oldSurf);
        }
    }

    /* Step 5: Flush window to compositor. */
    bool flushed = win->ops.flushWindow(win->ops.ctx, win->wid, targetW, targetH);
    win->drawing = false;
    os_unfair_lock_unlock(&win->lock);
    return flushed;
}

uint32_t HSUISurfaceWindowGetWindowID(const HSUISurfaceWindow *win) {
    if (!win) {
        return 0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    uint32_t v = w->wid;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

int32_t HSUISurfaceWindowGetWidthPx(const HSUISurfaceWindow *win) {
    if (!win) {
        return 0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    int32_t v = w->pendingResize ? w->pendingWidthPx : w->widthPx;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

int32_t HSUISurfaceWindowGetHeightPx(const HSUISurfaceWindow *win) {
    if (!win) {
        return 0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    int32_t v = w->pendingResize ? w->pendingHeightPx : w->heightPx;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

size_t HSUISurfaceWindowGetBytesPerRow(const HSUISurfaceWindow *win) {
    if (!win) {
        return 0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    size_t v = w->pendingResize ? w->pendingBytesPerRow : w->bytesPerRow;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

double HSUISurfaceWindowGetBackingScale(const HSUISurfaceWindow *win) {
    if (!win) {
        return 1.0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    double v = w->pendingResize ? w->pendingBackingScale : w->backingScale;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

double HSUISurfaceWindowGetCornerRadiusPt(const HSUISurfaceWindow *win) {
    if (!win) {
        return 0.0;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    double v = w->cornerRadiusPt;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

bool HSUISurfaceWindowIsVisible(const HSUISurfaceWindow *win) {
    if (!win) {
        return false;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    bool v = w->visible;
    os_unfair_lock_unlock(&w->lock);
    return v;
}

HarmonyRectPt HSUISurfaceWindowGetFramePt(const HSUISurfaceWindow *win) {
    HarmonyRectPt r = {0.0, 0.0, 0.0, 0.0};
    if (!win) {
        return r;
    }
    HSUISurfaceWindow *w = (HSUISurfaceWindow *)win;
    os_unfair_lock_lock(&w->lock);
    r.x = w->pendingResize ? w->pendingOriginXPt : w->originXPt;
    r.y = w->pendingResize ? w->pendingOriginYPt : w->originYPt;
    r.width = w->pendingResize ? w->pendingWidthPt : w->widthPt;
    r.height = w->pendingResize ? w->pendingHeightPt : w->heightPt;
    os_unfair_lock_unlock(&w->lock);
    return r;
}
