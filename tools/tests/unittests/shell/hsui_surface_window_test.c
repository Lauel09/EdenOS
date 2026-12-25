/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "HSUISurfaceWindow.h"

#include <CoreGraphics/CoreGraphics.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Unit-test-only stub; the offscreen render matrix links real CoreUISymbols.m (Correction G). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize,
                                          double scaleFactor, double r, double g, double b,
                                          double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scaleFactor;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

typedef struct FakeSurface {
    int32_t widthPx;
    int32_t heightPx;
    size_t bytesPerRow;
    uint8_t *pixels;
    bool locked;
    int lockCount;
    int unlockCount;
} FakeSurface;

typedef struct MockBackend {
    uint32_t nextWid;
    uint32_t activeWid;
    int32_t lastX, lastY, lastW, lastH;
    int32_t lastLevel;
    bool visible;
    int createSurfaceCalls;
    int releaseSurfaceCalls;
    int setSurfaceCalls;
    int flushCalls;
    int releaseWindowCalls;

    int32_t lastMaterial;
    int32_t lastAppearance;
    float lastBlurPx;
    float lastCornerPx;
    double lastShadowStdDevPx;
    int32_t lastShadowOffsetYPx;

    size_t extraRowPaddingBytes;
    bool failCreateSurface;
    bool failBeginBackBuffer;
    bool failLockSurface;

    FakeSurface *attachedSurface;
    bool sawLockedDuringDraw;
} MockBackend;

static bool mock_create_window(void *ctx, int32_t xPx, int32_t yPx, int32_t wPx, int32_t hPx,
                               int32_t level, bool opaque, uint32_t *outWid) {
    (void)opaque;
    MockBackend *m = (MockBackend *)ctx;
    m->activeWid = ++m->nextWid;
    m->lastX = xPx;
    m->lastY = yPx;
    m->lastW = wPx;
    m->lastH = hPx;
    m->lastLevel = level;
    *outWid = m->activeWid;
    return true;
}

static void mock_release_window(void *ctx, uint32_t wid) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->releaseWindowCalls++;
    m->activeWid = 0;
}

static bool mock_set_window_shape(void *ctx, uint32_t wid, int32_t xPx, int32_t yPx, int32_t wPx,
                                  int32_t hPx) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->lastX = xPx;
    m->lastY = yPx;
    m->lastW = wPx;
    m->lastH = hPx;
    return true;
}

static bool mock_set_window_level(void *ctx, uint32_t wid, int32_t level) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->lastLevel = level;
    return true;
}

static bool mock_order_window(void *ctx, uint32_t wid, bool visible) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->visible = visible;
    return true;
}

static bool mock_set_window_surface(void *ctx, uint32_t wid, void *surfaceHandle) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->setSurfaceCalls++;
    m->attachedSurface = (FakeSurface *)surfaceHandle;
    return true;
}

static bool mock_flush_window(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    assert(wPx == m->lastW && hPx == m->lastH);
    /* Surface MUST already be unlocked before flushing. */
    assert(m->attachedSurface && !m->attachedSurface->locked);
    m->flushCalls++;
    return true;
}

static bool mock_set_backdrop(void *ctx, uint32_t wid, int32_t material, int32_t appearance,
                              float blurRadiusPx, float cornerRadiusPx, float tintOpacity) {
    (void)tintOpacity;
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->lastMaterial = material;
    m->lastAppearance = appearance;
    m->lastBlurPx = blurRadiusPx;
    m->lastCornerPx = cornerRadiusPx;
    return true;
}

static bool mock_set_shadow(void *ctx, uint32_t wid, double stdDevPx, double density,
                            int32_t offsetXPx, int32_t offsetYPx, int32_t flags) {
    (void)density;
    (void)offsetXPx;
    (void)flags;
    MockBackend *m = (MockBackend *)ctx;
    assert(wid == m->activeWid);
    m->lastShadowStdDevPx = stdDevPx;
    m->lastShadowOffsetYPx = offsetYPx;
    return true;
}

static bool mock_create_surface(void *ctx, int32_t wPx, int32_t hPx, void **outSurfaceHandle,
                                size_t *outBytesPerRow) {
    MockBackend *m = (MockBackend *)ctx;
    m->createSurfaceCalls++;
    if (m->failCreateSurface) {
        return false;
    }
    FakeSurface *s = (FakeSurface *)calloc(1, sizeof(FakeSurface));
    assert(s != NULL);
    s->widthPx = wPx;
    s->heightPx = hPx;
    /* Deliberately simulate 64-byte aligned IOSurface stride with real row padding. */
    size_t rawBpr = (size_t)wPx * 4u + m->extraRowPaddingBytes;
    s->bytesPerRow = (rawBpr + 63u) & ~63u;
    s->pixels = (uint8_t *)calloc((size_t)hPx, s->bytesPerRow);
    assert(s->pixels != NULL);
    /* Poison initial surface bytes so we verify eden_back_buffer_end() overwrites everything. */
    memset(s->pixels, 0xCC, s->bytesPerRow * (size_t)hPx);
    *outSurfaceHandle = s;
    *outBytesPerRow = s->bytesPerRow;
    return true;
}

static void mock_release_surface(void *ctx, void *surfaceHandle) {
    MockBackend *m = (MockBackend *)ctx;
    FakeSurface *s = (FakeSurface *)surfaceHandle;
    assert(s != NULL);
    assert(!s->locked);
    if (m->attachedSurface == s) {
        m->attachedSurface = NULL;
    }
    free(s->pixels);
    free(s);
    m->releaseSurfaceCalls++;
}

static void *mock_lock_surface(void *ctx, void *surfaceHandle) {
    MockBackend *m = (MockBackend *)ctx;
    FakeSurface *s = (FakeSurface *)surfaceHandle;
    assert(s != NULL);
    assert(!s->locked);
    if (m->failLockSurface) {
        return NULL;
    }
    s->locked = true;
    s->lockCount++;
    return s->pixels;
}

static void mock_unlock_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    FakeSurface *s = (FakeSurface *)surfaceHandle;
    assert(s != NULL);
    assert(s->locked);
    s->locked = false;
    s->unlockCount++;
}

static uint8_t *mock_begin_back_buffer(void *ctx, eden_back_buffer_t *backBuffer, size_t size) {
    MockBackend *m = (MockBackend *)ctx;
    /* Surface MUST be unlocked when eden_back_buffer_begin() runs. */
    if (m->attachedSurface) {
        assert(!m->attachedSurface->locked);
    }
    if (m->failBeginBackBuffer) {
        return NULL;
    }
    return eden_back_buffer_begin(backBuffer, size);
}

static HSUISurfaceWindowOps make_ops(MockBackend *m) {
    HSUISurfaceWindowOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.ctx = m;
    ops.createWindow = mock_create_window;
    ops.releaseWindow = mock_release_window;
    ops.setWindowShape = mock_set_window_shape;
    ops.setWindowLevel = mock_set_window_level;
    ops.orderWindow = mock_order_window;
    ops.setWindowSurface = mock_set_window_surface;
    ops.flushWindow = mock_flush_window;
    ops.setBackdropMaterial = mock_set_backdrop;
    ops.setShadowAndRim = mock_set_shadow;
    ops.createSurface = mock_create_surface;
    ops.releaseSurface = mock_release_surface;
    ops.lockSurface = mock_lock_surface;
    ops.unlockSurface = mock_unlock_surface;
    ops.beginBackBuffer = mock_begin_back_buffer;
    return ops;
}

typedef struct DrawProbe {
    MockBackend *mock;
    HSUIColor fillColor;
    int drawCalls;
} DrawProbe;

static void draw_probe_fn(HSUICanvas *canvas, void *userCtx) {
    DrawProbe *p = (DrawProbe *)userCtx;
    p->drawCalls++;
    /* Correction E invariant: IOSurface MUST be UNLOCKED throughout draw! */
    assert(p->mock->attachedSurface != NULL);
    if (p->mock->attachedSurface->locked) {
        p->mock->sawLockedDuringDraw = true;
    }
    assert(!p->mock->attachedSurface->locked);
    /* Canvas MUST use the surface's real padded bytesPerRow, NOT widthPx*4! */
    assert(canvas->bytesPerRow == p->mock->attachedSurface->bytesPerRow);
    assert(canvas->widthPx == p->mock->attachedSurface->widthPx);
    assert(canvas->heightPx == p->mock->attachedSurface->heightPx);
    HSUICanvasFillRectPx(canvas, 0, 0, canvas->widthPx, canvas->heightPx, p->fillColor);
}

static void test_unlocked_draw_and_real_bpr(void) {
    MockBackend m;
    memset(&m, 0, sizeof(m));
    m.extraRowPaddingBytes = 32; /* Guarantee BPR > widthPx * 4 */

    HSUISurfaceWindowOps ops = make_ops(&m);
    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_POPOVER;
    desc.windowLevel = HM_WIN_LEVEL_POPUP_MENU;
    desc.originXPt = 100.0;
    desc.originYPt = 26.0;
    desc.widthPt = 101.0; /* Odd width so 1.5x produces non-aligned pixel width */
    desc.heightPt = 60.0;
    desc.backingScale = 1.5;

    HSUISurfaceWindow *win = HSUISurfaceWindowCreateWithOps(&desc, &ops);
    assert(win != NULL);
    assert(HSUISurfaceWindowGetWindowID(win) == 1);
    assert(HSUISurfaceWindowGetWidthPx(win) == hm_pt_to_px(101.0, 1.5));
    assert(HSUISurfaceWindowGetHeightPx(win) == hm_pt_to_px(60.0, 1.5));
    assert(HSUISurfaceWindowGetBytesPerRow(win) > (size_t)HSUISurfaceWindowGetWidthPx(win) * 4u);
    assert(fabs(HSUISurfaceWindowGetBackingScale(win) - 1.5) < 1e-6);
    assert(fabs(HSUISurfaceWindowGetCornerRadiusPt(win) -
                hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_POPOVER,
                                                  HM_THEME_FAMILY_MODERN)) < 1e-6);
    /* Blur MUST be OFF by default. */
    assert(m.lastBlurPx == 0.0f);
    assert(fabsf(m.lastCornerPx - (float)(12.0 * 1.5)) < 1e-3f);

    /* Draw pass: verify IOSurface stays unlocked during draw and locked once for publish. */
    DrawProbe probe;
    probe.mock = &m;
    probe.fillColor = HSUIColorFromRGBA8(0x20, 0x80, 0xC0, 0xFF);
    probe.drawCalls = 0;

    assert(HSUISurfaceWindowDraw(win, draw_probe_fn, &probe));
    assert(probe.drawCalls == 1);
    assert(!m.sawLockedDuringDraw);
    assert(m.attachedSurface->lockCount == 1);
    assert(m.attachedSurface->unlockCount == 1);
    assert(!m.attachedSurface->locked);
    assert(m.flushCalls == 1);

    /* Verify pixel values on row 0 AND last row at real padded BPR (BGRA order). */
    size_t bpr = m.attachedSurface->bytesPerRow;
    int32_t lastRow = m.attachedSurface->heightPx - 1;
    int32_t lastCol = m.attachedSurface->widthPx - 1;
    const uint8_t *px0 = m.attachedSurface->pixels;
    const uint8_t *pxLast =
        m.attachedSurface->pixels + (size_t)lastRow * bpr + (size_t)lastCol * 4u;
    assert(px0[0] == 0xC0 && px0[1] == 0x80 && px0[2] == 0x20 && px0[3] == 0xFF);
    assert(pxLast[0] == 0xC0 && pxLast[1] == 0x80 && pxLast[2] == 0x20 && pxLast[3] == 0xFF);
    /* Padding bytes past widthPx*4 were cleared to 0 by eden_back_buffer_begin, not left 0xCC. */
    assert(m.attachedSurface->pixels[(size_t)m.attachedSurface->widthPx * 4u] == 0x00);

    HSUISurfaceWindowDestroy(win);
    assert(m.releaseWindowCalls == 1);
    assert(m.releaseSurfaceCalls == 1);
}

static void test_null_back_buffer_and_lock_failure(void) {
    MockBackend m;
    memset(&m, 0, sizeof(m));
    HSUISurfaceWindowOps ops = make_ops(&m);

    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_MENU;
    desc.windowLevel = HM_WIN_LEVEL_POPUP_MENU;
    desc.originXPt = 10.0;
    desc.originYPt = 26.0;
    desc.widthPt = 120.0;
    desc.heightPt = 80.0;
    desc.backingScale = 2.0;

    HSUISurfaceWindow *win = HSUISurfaceWindowCreateWithOps(&desc, &ops);
    assert(win != NULL);

    /* Correction E: handle NULL eden_back_buffer_begin() cleanly without locking or flushing. */
    DrawProbe probe;
    probe.mock = &m;
    probe.fillColor = HSUIColorFromRGBA8(0xFF, 0x00, 0x00, 0xFF);
    probe.drawCalls = 0;

    m.failBeginBackBuffer = true;
    assert(!HSUISurfaceWindowDraw(win, draw_probe_fn, &probe));
    assert(probe.drawCalls == 0);
    assert(m.attachedSurface->lockCount == 0);
    assert(m.flushCalls == 0);
    m.failBeginBackBuffer = false;

    /* Lock failure must not flush or corrupt state. */
    m.failLockSurface = true;
    assert(!HSUISurfaceWindowDraw(win, draw_probe_fn, &probe));
    assert(probe.drawCalls == 1);
    assert(m.flushCalls == 0);
    m.failLockSurface = false;

    /* Next normal draw succeeds cleanly. */
    assert(HSUISurfaceWindowDraw(win, draw_probe_fn, &probe));
    assert(m.flushCalls == 1);

    HSUISurfaceWindowDestroy(win);
}

static void test_continuous_scale_auto_resize_and_theme(void) {
    MockBackend m;
    memset(&m, 0, sizeof(m));
    HSUISurfaceWindowOps ops = make_ops(&m);

    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_POPOVER;
    desc.windowLevel = HM_WIN_LEVEL_POPUP_MENU;
    desc.originXPt = 50.0;
    desc.originYPt = 26.0;
    desc.widthPt = 200.0;
    desc.heightPt = 100.0;
    desc.backingScale = 0.5; /* Should clamp to 1.0 */

    HSUISurfaceWindow *win = HSUISurfaceWindowCreateWithOps(&desc, &ops);
    assert(win != NULL);
    assert(fabs(HSUISurfaceWindowGetBackingScale(win) - 1.0) < 1e-6);
    assert(HSUISurfaceWindowGetWidthPx(win) == 200);
    assert(HSUISurfaceWindowGetHeightPx(win) == 100);
    assert(m.createSurfaceCalls == 1);

    /* Move without changing pixel size -> no surface reallocation. */
    assert(HSUISurfaceWindowSetFrame(win, 80.0, 30.0, 200.0, 100.0, 1.0));
    assert(m.createSurfaceCalls == 1);
    assert(m.lastX == 80 && m.lastY == 30);

    /* Continuous scale 1.5x -> auto-resizes surface to 300x150 and updates corner radius. */
    assert(HSUISurfaceWindowSetFrame(win, 80.0, 30.0, 200.0, 100.0, 1.5));
    assert(m.createSurfaceCalls == 2);
    assert(m.releaseSurfaceCalls == 1);
    assert(HSUISurfaceWindowGetWidthPx(win) == 300);
    assert(HSUISurfaceWindowGetHeightPx(win) == 150);
    assert(fabsf(m.lastCornerPx - (float)(12.0 * 1.5)) < 1e-3f);

    /* Scale > 4.0 clamps to 4.0. */
    assert(HSUISurfaceWindowSetFrame(win, 80.0, 30.0, 100.0, 50.0, 7.0));
    assert(fabs(HSUISurfaceWindowGetBackingScale(win) - 4.0) < 1e-6);
    assert(HSUISurfaceWindowGetWidthPx(win) == 400);
    assert(HSUISurfaceWindowGetHeightPx(win) == 200);

    /* Failed surface reallocation preserves previous valid surface! */
    FakeSurface *prevSurf = m.attachedSurface;
    m.failCreateSurface = true;
    assert(!HSUISurfaceWindowSetFrame(win, 80.0, 30.0, 300.0, 200.0, 2.0));
    assert(m.attachedSurface == prevSurf);
    assert(HSUISurfaceWindowGetWidthPx(win) == 400);
    m.failCreateSurface = false;

    /* Apply Classic Dark theme with blur OFF -> corner radius updates to Classic popover (6pt). */
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    theme.valid = true;
    theme.family = CUIHarmonyThemeFamilyClassic;
    theme.appearance = CUIHarmonyAppearanceDark;
    theme.dark = true;
    theme.backdropBlurEnabled = false;
    assert(HSUISurfaceWindowApplyTheme(win, &theme));
    assert(fabs(HSUISurfaceWindowGetCornerRadiusPt(win) -
                hm_shell_surface_corner_radius_pt(HM_SHELL_SURFACE_POPOVER,
                                                  HM_THEME_FAMILY_CLASSIC)) < 1e-6);
    assert(m.lastAppearance == 2);
    assert(m.lastBlurPx == 0.0f);
    assert(fabsf(m.lastCornerPx - (float)(6.0 * 4.0)) < 1e-3f);

    /* Show / hide transitions. */
    assert(!HSUISurfaceWindowIsVisible(win));
    assert(HSUISurfaceWindowShow(win));
    assert(HSUISurfaceWindowIsVisible(win) && m.visible);
    assert(HSUISurfaceWindowHide(win));
    assert(!HSUISurfaceWindowIsVisible(win) && !m.visible);

    HSUISurfaceWindowDestroy(win);
    assert(m.releaseSurfaceCalls == m.createSurfaceCalls - 1); /* -1 for failed attempt */
}

int main(void) {
    test_unlocked_draw_and_real_bpr();
    test_null_back_buffer_and_lock_failure();
    test_continuous_scale_auto_resize_and_theme();
    printf("PASS hsui_surface_window_test: unlocked-draw/real-bpr/null-begin/auto-resize ok\n");
    return 0;
}
