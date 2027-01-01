/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "Popups/SUIPopoverHost.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Unit-test-only stub for CoreUI symbol rasterizer (offscreen render harness links real CoreUISymbols.m). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize, double scale,
                                          double r, double g, double b, double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scale;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

/* ---- Fake HSUISurfaceWindow backend ---- */

typedef struct FakeSurface {
    int width;
    int height;
    size_t bpr;
    uint8_t *pixels;
} FakeSurface;

typedef struct FakeWindowBackend {
    uint32_t nextWid;
    int visible;
    int lastX, lastY, lastW, lastH;
    int drawCount;
    int attachCount;
    int hideCount;
    int showCount;
    FakeSurface *attached;
} FakeWindowBackend;

static bool fw_create_window(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, int32_t level,
                             bool opaque, uint32_t *outWid) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)level;
    (void)opaque;
    b->lastX = x;
    b->lastY = y;
    b->lastW = w;
    b->lastH = h;
    if (outWid)
        *outWid = ++b->nextWid;
    return true;
}

static void fw_release_window(void *ctx, uint32_t wid) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    b->visible = 0;
}

static bool fw_set_shape(void *ctx, uint32_t wid, int32_t x, int32_t y, int32_t w, int32_t h) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    b->lastX = x;
    b->lastY = y;
    b->lastW = w;
    b->lastH = h;
    return true;
}

static bool fw_set_level(void *ctx, uint32_t wid, int32_t level) {
    (void)ctx;
    (void)wid;
    (void)level;
    return true;
}

static bool fw_order(void *ctx, uint32_t wid, bool visible) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    b->visible = visible ? 1 : 0;
    if (visible)
        b->showCount++;
    else
        b->hideCount++;
    return true;
}

static bool fw_set_surface(void *ctx, uint32_t wid, void *surface) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    b->attached = (FakeSurface *)surface;
    b->attachCount++;
    return true;
}

static bool fw_flush(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    (void)ctx;
    (void)wid;
    (void)wPx;
    (void)hPx;
    return true;
}

static bool fw_set_material(void *ctx, uint32_t wid, int32_t material, int32_t appearance,
                            float blurRadiusPx, float cornerRadiusPx, float tintOpacity) {
    (void)ctx;
    (void)wid;
    (void)material;
    (void)appearance;
    (void)blurRadiusPx;
    (void)cornerRadiusPx;
    (void)tintOpacity;
    return true;
}

static bool fw_set_shadow(void *ctx, uint32_t wid, double stdDevPx, double density,
                          int32_t offsetXPx, int32_t offsetYPx, int32_t flags) {
    (void)ctx;
    (void)wid;
    (void)stdDevPx;
    (void)density;
    (void)offsetXPx;
    (void)offsetYPx;
    (void)flags;
    return true;
}

static bool fw_create_surface(void *ctx, int32_t wPx, int32_t hPx, void **outSurfaceHandle,
                              size_t *outBpr) {
    (void)ctx;
    FakeSurface *s = (FakeSurface *)calloc(1, sizeof(FakeSurface));
    assert(s != NULL);
    s->width = wPx;
    s->height = hPx;
    s->bpr = (size_t)wPx * 4u + 64u; /* padded stride to exercise real bpr */
    s->pixels = (uint8_t *)calloc(1, s->bpr * (size_t)hPx);
    assert(s->pixels != NULL);
    if (outSurfaceHandle)
        *outSurfaceHandle = s;
    if (outBpr)
        *outBpr = s->bpr;
    return true;
}

static void fw_release_surface(void *ctx, void *surface) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    FakeSurface *s = (FakeSurface *)surface;
    if (!s)
        return;
    if (b->attached == s)
        b->attached = NULL;
    free(s->pixels);
    free(s);
}

static void *fw_lock_surface(void *ctx, void *surface) {
    (void)ctx;
    FakeSurface *s = (FakeSurface *)surface;
    return s ? s->pixels : NULL;
}

static void fw_unlock_surface(void *ctx, void *surface) {
    (void)ctx;
    (void)surface;
}

static size_t fw_get_alloc_size(void *ctx, void *surface) {
    (void)ctx;
    FakeSurface *s = (FakeSurface *)surface;
    return s ? s->bpr * (size_t)s->height : 0u;
}

/* ---- Fake HSUIOverlayTransport ---- */

#define TEST_SHIELD_TOPIC "org.edenos.skylight.shieldStateChanged"

typedef struct FakeSub {
    bool active;
    int token;
    char topic[128];
    dispatch_queue_t queue;
    HSUIOverlayNotifyHandler handler;
    void *handlerCtx;
} FakeSub;

typedef struct FakeOverlayBus {
    int nextToken;
    uint64_t topicStates[8];
    char topicNames[8][128];
    int topicCount;
    FakeSub subs[16];
} FakeOverlayBus;

static int fo_topic_index(FakeOverlayBus *bus, const char *topic, bool create) {
    for (int i = 0; i < bus->topicCount; i++) {
        if (strcmp(bus->topicNames[i], topic) == 0)
            return i;
    }
    if (!create || bus->topicCount >= 8)
        return -1;
    int idx = bus->topicCount++;
    strncpy(bus->topicNames[idx], topic, sizeof(bus->topicNames[idx]) - 1);
    bus->topicStates[idx] = 0;
    return idx;
}

static void fo_bus_set_topic_state(FakeOverlayBus *bus, const char *topic, uint64_t state,
                                   bool post) {
    int tidx = fo_topic_index(bus, topic, true);
    assert(tidx >= 0);
    bus->topicStates[tidx] = state;
    if (!post)
        return;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && strcmp(bus->subs[i].topic, topic) == 0 && bus->subs[i].handler) {
            FakeSub sub = bus->subs[i];
            if (sub.queue) {
                dispatch_async(sub.queue, ^{
                    sub.handler(sub.token, sub.handlerCtx);
                });
            } else {
                sub.handler(sub.token, sub.handlerCtx);
            }
        }
    }
}

static uint32_t fo_register(void *ctx, const char *topic, int *outToken, dispatch_queue_t queue,
                            HSUIOverlayNotifyHandler handler, void *handlerContext) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    int slot = -1;
    for (int i = 0; i < 16; i++) {
        if (!bus->subs[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return 1;
    (void)fo_topic_index(bus, topic, true);
    int tok = ++bus->nextToken;
    bus->subs[slot].active = true;
    bus->subs[slot].token = tok;
    strncpy(bus->subs[slot].topic, topic, sizeof(bus->subs[slot].topic) - 1);
    bus->subs[slot].queue = queue;
    bus->subs[slot].handler = handler;
    bus->subs[slot].handlerCtx = handlerContext;
    if (outToken)
        *outToken = tok;
    return 0;
}

static uint32_t fo_cancel(void *ctx, int token) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            bus->subs[i].active = false;
            return 0;
        }
    }
    return 0;
}

static uint32_t fo_set_state(void *ctx, int token, uint64_t state) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            int tidx = fo_topic_index(bus, bus->subs[i].topic, true);
            if (tidx >= 0)
                bus->topicStates[tidx] = state;
            return 0;
        }
    }
    return 0;
}

static uint32_t fo_get_state(void *ctx, int token, uint64_t *outState) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            int tidx = fo_topic_index(bus, bus->subs[i].topic, false);
            if (outState)
                *outState = (tidx >= 0) ? bus->topicStates[tidx] : 0;
            return 0;
        }
    }
    if (outState)
        *outState = 0;
    return 0;
}

static uint32_t fo_post(void *ctx, const char *topic) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    int tidx = fo_topic_index(bus, topic, false);
    uint64_t state = (tidx >= 0) ? bus->topicStates[tidx] : 0;
    fo_bus_set_topic_state(bus, topic, state, true);
    return 0;
}

static pid_t fo_get_pid(void *ctx) {
    (void)ctx;
    return 4242;
}

/* ---- Mock Popover Providers ---- */

typedef struct MockProvider {
    int widthPt;
    int heightPt;
    int openCount;
    int closeCount;
    int drawCount;
    int moveCount;
    int upCount;
    int scrollCount;
    int keyCount;
    int textCount;
    int themeCount;
    double lastMoveX;
    double lastMoveY;
    bool captureOnDown;
    char lastText[32];
} MockProvider;

static void mp_open(void *ctx, SUIPopoverHost *host) {
    (void)host;
    ((MockProvider *)ctx)->openCount++;
}

static void mp_close(void *ctx) {
    ((MockProvider *)ctx)->closeCount++;
}

static void mp_measure(void *ctx, const HSUITheme *theme, int *w, int *h) {
    (void)theme;
    MockProvider *m = (MockProvider *)ctx;
    *w = m->widthPt;
    *h = m->heightPt;
}

static void mp_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int w, int h) {
    (void)theme;
    MockProvider *m = (MockProvider *)ctx;
    m->drawCount++;
    HSUICanvasFillRoundedRectPt(canvas, HSUIRectMake(0.0, 0.0, (double)w, (double)h), 10.0,
                                HSUIColorFromRGBA8(51, 102, 204, 255));
}

static bool mp_down(void *ctx, double lx, double ly, bool *outCaptured) {
    (void)lx;
    (void)ly;
    MockProvider *m = (MockProvider *)ctx;
    if (outCaptured)
        *outCaptured = m->captureOnDown;
    return true;
}

static bool mp_move(void *ctx, double lx, double ly, bool dragging) {
    (void)dragging;
    MockProvider *m = (MockProvider *)ctx;
    m->moveCount++;
    m->lastMoveX = lx;
    m->lastMoveY = ly;
    return true;
}

static bool mp_up(void *ctx, double lx, double ly) {
    (void)lx;
    (void)ly;
    ((MockProvider *)ctx)->upCount++;
    return true;
}

static bool mp_scroll(void *ctx, double lx, double ly, double dy) {
    (void)lx;
    (void)ly;
    (void)dy;
    ((MockProvider *)ctx)->scrollCount++;
    return true;
}

static bool mp_key(void *ctx, uint32_t usage, uint32_t mods) {
    (void)mods;
    MockProvider *m = (MockProvider *)ctx;
    m->keyCount++;
    return usage == 0x28; /* consume Return only, leave Esc to host */
}

static bool mp_text(void *ctx, const char *utf8) {
    MockProvider *m = (MockProvider *)ctx;
    m->textCount++;
    strncpy(m->lastText, utf8 ? utf8 : "", sizeof(m->lastText) - 1);
    return true;
}

static void mp_theme(void *ctx, const HSUITheme *theme) {
    (void)theme;
    ((MockProvider *)ctx)->themeCount++;
}

typedef struct DismissLog {
    int count;
    uint32_t lastKind;
    HSUIOverlayDismissReason lastReason;
} DismissLog;

static void on_dismiss_notice(uint32_t kind, HSUIOverlayDismissReason reason, void *ctx) {
    DismissLog *dl = (DismissLog *)ctx;
    dl->count++;
    dl->lastKind = kind;
    dl->lastReason = reason;
}

static void test_origin_clamping(void) {
    int x = 0, y = 0;
    SUIPopoverHostComputeOrigin(1084, 268, 1280, 26, &x, &y);
    assert(x == 950 && y == 30);

    SUIPopoverHostComputeOrigin(1250, 268, 1280, 26, &x, &y);
    assert(x == 1280 - 268 - 8 && y == 30);

    SUIPopoverHostComputeOrigin(10, 268, 1280, 26, &x, &y);
    assert(x == 8 && y == 30);
    printf("PASS: test_origin_clamping\n");
}

static void test_host_lifecycle_capture_resize_switch_lock(void) {
    FakeWindowBackend wb;
    memset(&wb, 0, sizeof(wb));
    HSUISurfaceWindowOps wops = {
        .ctx = &wb,
        .createWindow = fw_create_window,
        .releaseWindow = fw_release_window,
        .setWindowShape = fw_set_shape,
        .setWindowLevel = fw_set_level,
        .orderWindow = fw_order,
        .setWindowSurface = fw_set_surface,
        .flushWindow = fw_flush,
        .setBackdropMaterial = fw_set_material,
        .setShadowAndRim = fw_set_shadow,
        .createSurface = fw_create_surface,
        .releaseSurface = fw_release_surface,
        .lockSurface = fw_lock_surface,
        .unlockSurface = fw_unlock_surface,
        .getSurfaceAllocSize = fw_get_alloc_size,
    };

    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUIOverlayTransport trans = {
        .context = &bus,
        .registerDispatch = fo_register,
        .cancelToken = fo_cancel,
        .setState = fo_set_state,
        .getState = fo_get_state,
        .postTopic = fo_post,
        .getPid = fo_get_pid,
    };

    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentTeal, false, false, &theme));

    dispatch_queue_t q = dispatch_queue_create("test.sui.popover.host", DISPATCH_QUEUE_SERIAL);
    DismissLog dlog;
    memset(&dlog, 0, sizeof(dlog));

    SUIPopoverHostConfig cfg = {
        .callbackQueue = q,
        .windowOps = &wops,
        .overlayTrans = &trans,
        .backingScale = 2.0,
        .displayWidthPt = 1280,
        .menubarHeightPt = 26,
        .initialTheme = &theme,
        .onDismissed = on_dismiss_notice,
        .onDismissedCtx = &dlog,
    };
    SUIPopoverHost *host = SUIPopoverHostCreate(&cfg);
    assert(host != NULL);

    MockProvider p1 = {.widthPt = 268, .heightPt = 192, .captureOnDown = true};
    MockProvider p2 = {.widthPt = 280, .heightPt = 240, .captureOnDown = false};
    SUIPopoverProvider prov1 = {
        .ctx = &p1,
        .onOpen = mp_open,
        .onClose = mp_close,
        .measure = mp_measure,
        .draw = mp_draw,
        .pointerDown = mp_down,
        .pointerMove = mp_move,
        .pointerUp = mp_up,
        .scroll = mp_scroll,
        .keyDown = mp_key,
        .textInput = mp_text,
        .themeChanged = mp_theme,
    };
    SUIPopoverProvider prov2 = prov1;
    prov2.ctx = &p2;

    SUIPopoverHostRegister(host, 1, &prov1);
    SUIPopoverHostRegister(host, 2, &prov2);
    assert(SUIPopoverHostHasProvider(host, 1));
    assert(!SUIPopoverHostHasProvider(host, 3));

    /* 1. Open popover 1 at anchor 1084 (Sound position) */
    assert(SUIPopoverHostOpen(host, 1, 1084));
    assert(SUIPopoverHostGetActiveKind(host) == 1);
    assert(wb.visible == 1);
    assert(p1.openCount == 1 && p1.drawCount == 1);
    int px = 0, py = 0, pw = 0, ph = 0;
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    assert(px == 950 && py == 30 && pw == 268 && ph == 192);
    assert(wb.attached != NULL && wb.attached->width == 536 && wb.attached->height == 384);

    /* 2. Dynamic auto-resize on redraw */
    p1.heightPt = 248;
    assert(SUIPopoverHostRedraw(host));
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    assert(ph == 248);
    assert(wb.attached != NULL && wb.attached->height == 496);

    /* 3. Pointer drag capture outside popover bounds */
    assert(SUIPopoverHostHandlePointerDown(host, 1000.0, 104.0));
    assert(SUIPopoverHostIsPointerCaptured(host));
    /* Drag far outside popover bounds -> still captured & delivered with local coords */
    assert(SUIPopoverHostHandlePointerMove(host, 400.0, 600.0, true));
    assert(p1.moveCount == 1);
    assert(p1.lastMoveX == 400.0 - 950.0 && p1.lastMoveY == 600.0 - 30.0);
    assert(SUIPopoverHostHandlePointerUp(host, 400.0, 600.0));
    assert(!SUIPopoverHostIsPointerCaptured(host));
    assert(p1.upCount == 1);

    /* 4. Scroll, key, text routing */
    assert(SUIPopoverHostHandleScroll(host, 1000.0, 104.0, 1.0));
    assert(p1.scrollCount == 1);
    assert(!SUIPopoverHostHandleScroll(host, 100.0, 100.0, 1.0));
    assert(SUIPopoverHostHandleKeyDown(host, 0x28, 0));
    assert(!SUIPopoverHostHandleKeyDown(host, 0x04, 0));
    assert(SUIPopoverHostHandleTextInput(host, "a"));
    assert(strcmp(p1.lastText, "a") == 0);

    /* 5. Theme change + scale update + async redraw */
    HSUITheme darkTheme;
    memset(&darkTheme, 0, sizeof(darkTheme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyClassic, CUIHarmonyAppearanceDark,
                            CUIHarmonyAccentIndigo, false, false, &darkTheme));
    SUIPopoverHostApplyTheme(host, &darkTheme);
    assert(p1.themeCount == 1);
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    assert(py == 26);
    SUIPopoverHostRequestRedrawAsync(host);
    dispatch_sync(q, ^{
                  });
    assert(p1.drawCount >= 3);

    /* 6. Switch directly from popover 1 -> popover 2 without stale dismiss */
    assert(SUIPopoverHostOpen(host, 2, 1116));
    assert(SUIPopoverHostGetActiveKind(host) == 2);
    assert(wb.visible == 1);
    assert(p1.closeCount == 1);
    assert(p2.openCount == 1 && p2.drawCount == 1);
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    assert(pw == 280 && ph == 240);

    /* 7. Lock-screen suppression */
    SUIPopoverHostSetLocked(host, true);
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(wb.visible == 0);
    assert(p2.closeCount == 1);
    assert(!SUIPopoverHostOpen(host, 1, 1084));
    assert(SUIPopoverHostGetActiveKind(host) == 0);

    /* Unlock allows reopening */
    SUIPopoverHostSetLocked(host, false);
    assert(SUIPopoverHostOpen(host, 1, 1084));
    assert(SUIPopoverHostGetActiveKind(host) == 1);

    /* Escape key (HID 0x29) when unconsumed by provider dismisses popover */
    assert(SUIPopoverHostHandleKeyDown(host, 0x29, 0));
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(wb.visible == 0);

    /* Reopen and explicit close */
    assert(SUIPopoverHostOpen(host, 1, 1084));
    assert(SUIPopoverHostGetActiveKind(host) == 1);
    SUIPopoverHostClose(host);
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(wb.visible == 0);

    SUIPopoverHostDestroy(host);
    dispatch_release(q);
    printf("PASS: test_host_lifecycle_capture_resize_switch_lock\n");
}

typedef struct LockNoticeLog {
    int count;
    int lockCount;
    int unlockCount;
    bool lastLocked;
} LockNoticeLog;

static void on_lock_notice(bool locked, void *ctx) {
    LockNoticeLog *ll = (LockNoticeLog *)ctx;
    ll->count++;
    if (locked)
        ll->lockCount++;
    else
        ll->unlockCount++;
    ll->lastLocked = locked;
}

static void test_shield_topic_lock_unlock_and_startup_locked(void) {
    FakeWindowBackend wb;
    memset(&wb, 0, sizeof(wb));
    HSUISurfaceWindowOps wops = {
        .ctx = &wb,
        .createWindow = fw_create_window,
        .releaseWindow = fw_release_window,
        .setWindowShape = fw_set_shape,
        .setWindowLevel = fw_set_level,
        .orderWindow = fw_order,
        .setWindowSurface = fw_set_surface,
        .flushWindow = fw_flush,
        .setBackdropMaterial = fw_set_material,
        .setShadowAndRim = fw_set_shadow,
        .createSurface = fw_create_surface,
        .releaseSurface = fw_release_surface,
        .lockSurface = fw_lock_surface,
        .unlockSurface = fw_unlock_surface,
        .getSurfaceAllocSize = fw_get_alloc_size,
    };

    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentTeal, false, false, &theme));

    /* Scenario 1 & 2: Lock with a popover open, then unlock. */
    {
        FakeOverlayBus bus;
        memset(&bus, 0, sizeof(bus));
        fo_bus_set_topic_state(&bus, TEST_SHIELD_TOPIC, 0, false);
        HSUIOverlayTransport trans = {
            .context = &bus,
            .registerDispatch = fo_register,
            .cancelToken = fo_cancel,
            .setState = fo_set_state,
            .getState = fo_get_state,
            .postTopic = fo_post,
            .getPid = fo_get_pid,
        };
        dispatch_queue_t q = dispatch_queue_create("test.sui.shield.live", DISPATCH_QUEUE_SERIAL);
        DismissLog dlog;
        LockNoticeLog llog;
        memset(&dlog, 0, sizeof(dlog));
        memset(&llog, 0, sizeof(llog));

        SUIPopoverHostConfig cfg = {
            .callbackQueue = q,
            .windowOps = &wops,
            .overlayTrans = &trans,
            .shieldStateTopic = TEST_SHIELD_TOPIC,
            .backingScale = 1.0,
            .displayWidthPt = 1280,
            .menubarHeightPt = 26,
            .initialTheme = &theme,
            .onDismissed = on_dismiss_notice,
            .onDismissedCtx = &dlog,
            .onLockStateChanged = on_lock_notice,
            .onLockStateChangedCtx = &llog,
        };
        SUIPopoverHost *host = SUIPopoverHostCreate(&cfg);
        assert(host != NULL);
        assert(!SUIPopoverHostIsLocked(host));

        MockProvider p1 = {.widthPt = 268, .heightPt = 192, .captureOnDown = false};
        SUIPopoverProvider prov1 = {
            .ctx = &p1,
            .onOpen = mp_open,
            .onClose = mp_close,
            .measure = mp_measure,
            .draw = mp_draw,
        };
        SUIPopoverHostRegister(host, 1, &prov1);
        assert(SUIPopoverHostOpen(host, 1, 1084));
        assert(SUIPopoverHostGetActiveKind(host) == 1 && wb.visible == 1);

        /* Lock screen while popover is open */
        fo_bus_set_topic_state(&bus, TEST_SHIELD_TOPIC, 1, true);
        dispatch_sync(q, ^{
                      });
        assert(SUIPopoverHostIsLocked(host));
        assert(SUIPopoverHostGetActiveKind(host) == 0);
        assert(wb.visible == 0);
        assert(p1.closeCount == 1);
        assert(dlog.count == 1 && dlog.lastKind == 1 &&
               dlog.lastReason == HSUI_OVERLAY_DISMISS_LOCKED);
        assert(llog.lockCount == 1 && llog.lastLocked);
        /* Opening while locked must be refused */
        assert(!SUIPopoverHostOpen(host, 1, 1084));

        /* Unlock screen */
        fo_bus_set_topic_state(&bus, TEST_SHIELD_TOPIC, 0, true);
        dispatch_sync(q, ^{
                      });
        assert(!SUIPopoverHostIsLocked(host));
        assert(llog.unlockCount == 1 && !llog.lastLocked);
        /* Reopening after unlock must succeed */
        assert(SUIPopoverHostOpen(host, 1, 1084));
        assert(SUIPopoverHostGetActiveKind(host) == 1 && wb.visible == 1);

        SUIPopoverHostDestroy(host);
        dispatch_release(q);
    }

    /* Scenario 3: Start SystemUIServer while lock shield is ALREADY active (state == 1). */
    {
        FakeOverlayBus bus;
        memset(&bus, 0, sizeof(bus));
        fo_bus_set_topic_state(&bus, TEST_SHIELD_TOPIC, 1, false);
        HSUIOverlayTransport trans = {
            .context = &bus,
            .registerDispatch = fo_register,
            .cancelToken = fo_cancel,
            .setState = fo_set_state,
            .getState = fo_get_state,
            .postTopic = fo_post,
            .getPid = fo_get_pid,
        };
        dispatch_queue_t q = dispatch_queue_create("test.sui.shield.boot", DISPATCH_QUEUE_SERIAL);
        LockNoticeLog llog;
        memset(&llog, 0, sizeof(llog));

        SUIPopoverHostConfig cfg = {
            .callbackQueue = q,
            .windowOps = &wops,
            .overlayTrans = &trans,
            .shieldStateTopic = TEST_SHIELD_TOPIC,
            .backingScale = 1.0,
            .displayWidthPt = 1280,
            .menubarHeightPt = 26,
            .initialTheme = &theme,
            .onLockStateChanged = on_lock_notice,
            .onLockStateChangedCtx = &llog,
        };
        SUIPopoverHost *host = SUIPopoverHostCreate(&cfg);
        assert(host != NULL);
        assert(SUIPopoverHostIsLocked(host));

        MockProvider p1 = {.widthPt = 268, .heightPt = 192, .captureOnDown = false};
        SUIPopoverProvider prov1 = {
            .ctx = &p1,
            .onOpen = mp_open,
            .onClose = mp_close,
            .measure = mp_measure,
            .draw = mp_draw,
        };
        SUIPopoverHostRegister(host, 1, &prov1);
        assert(!SUIPopoverHostOpen(host, 1, 1084));
        assert(SUIPopoverHostGetActiveKind(host) == 0);

        /* Unlock transitions host to interactive */
        fo_bus_set_topic_state(&bus, TEST_SHIELD_TOPIC, 0, true);
        dispatch_sync(q, ^{
                      });
        assert(!SUIPopoverHostIsLocked(host));
        assert(llog.unlockCount == 1);
        assert(SUIPopoverHostOpen(host, 1, 1084));
        assert(SUIPopoverHostGetActiveKind(host) == 1);

        SUIPopoverHostDestroy(host);
        dispatch_release(q);
    }

    printf("PASS: test_shield_topic_lock_unlock_and_startup_locked\n");
}

typedef struct FakeGrabRecorder {
    FakeOverlayBus *bus;
    int acquireCount;
    int releaseCount;
    uint32_t lastAcquiredWid;
    uint32_t lastAcquiredFlags;
    uint32_t lastReleasedWid;
} FakeGrabRecorder;

static uint32_t gr_register(void *ctx, const char *topic, int *outToken, dispatch_queue_t q,
                            HSUIOverlayNotifyHandler handler, void *hctx) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_register(r->bus, topic, outToken, q, handler, hctx);
}

static uint32_t gr_cancel(void *ctx, int token) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_cancel(r->bus, token);
}

static uint32_t gr_set_state(void *ctx, int token, uint64_t state) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_set_state(r->bus, token, state);
}

static uint32_t gr_get_state(void *ctx, int token, uint64_t *outState) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_get_state(r->bus, token, outState);
}

static uint32_t gr_post(void *ctx, const char *topic) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_post(r->bus, topic);
}

static pid_t gr_get_pid(void *ctx) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    return fo_get_pid(r->bus);
}

static bool gr_acquire(void *ctx, uint32_t wid, uint32_t flags) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    r->acquireCount++;
    r->lastAcquiredWid = wid;
    r->lastAcquiredFlags = flags;
    return true;
}

static void gr_release(void *ctx, uint32_t wid) {
    FakeGrabRecorder *r = (FakeGrabRecorder *)ctx;
    r->releaseCount++;
    r->lastReleasedWid = wid;
}

static void test_popover_host_input_grab(void) {
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentTeal, false, false, &theme));

    FakeWindowBackend wb;
    memset(&wb, 0, sizeof(wb));
    HSUISurfaceWindowOps wops = {
        .ctx = &wb,
        .createWindow = fw_create_window,
        .releaseWindow = fw_release_window,
        .setWindowShape = fw_set_shape,
        .setWindowLevel = fw_set_level,
        .orderWindow = fw_order,
        .setWindowSurface = fw_set_surface,
        .flushWindow = fw_flush,
        .setBackdropMaterial = fw_set_material,
        .setShadowAndRim = fw_set_shadow,
        .createSurface = fw_create_surface,
        .releaseSurface = fw_release_surface,
        .lockSurface = fw_lock_surface,
        .unlockSurface = fw_unlock_surface,
        .getSurfaceAllocSize = fw_get_alloc_size,
    };

    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    FakeGrabRecorder grec;
    memset(&grec, 0, sizeof(grec));
    grec.bus = &bus;

    HSUIOverlayTransport trans = {
        .context = &grec,
        .registerDispatch = gr_register,
        .cancelToken = gr_cancel,
        .setState = gr_set_state,
        .getState = gr_get_state,
        .postTopic = gr_post,
        .getPid = gr_get_pid,
        .acquireInputGrab = gr_acquire,
        .releaseInputGrab = gr_release,
    };

    dispatch_queue_t q = dispatch_queue_create("test.sui.grab", DISPATCH_QUEUE_SERIAL);
    DismissLog dlog;
    memset(&dlog, 0, sizeof(dlog));

    SUIPopoverHostConfig cfg = {
        .callbackQueue = q,
        .windowOps = &wops,
        .overlayTrans = &trans,
        .shieldStateTopic = TEST_SHIELD_TOPIC,
        .inputGrabDismissedTopic = HSUI_INPUT_GRAB_DISMISSED_TOPIC,
        .backingScale = 1.0,
        .displayWidthPt = 1280,
        .menubarHeightPt = 26,
        .initialTheme = &theme,
        .onDismissed = on_dismiss_notice,
        .onDismissedCtx = &dlog,
    };
    SUIPopoverHost *host = SUIPopoverHostCreate(&cfg);
    assert(host != NULL);

    MockProvider p1 = {.widthPt = 268, .heightPt = 192, .captureOnDown = false};
    SUIPopoverProvider prov1 = {
        .ctx = &p1,
        .onOpen = mp_open,
        .onClose = mp_close,
        .measure = mp_measure,
        .draw = mp_draw,
    };
    SUIPopoverHostRegister(host, 1, &prov1);

    /* Opening acquires SkyLight modal input grab on the popover window ID. */
    assert(SUIPopoverHostOpen(host, 1, 1084));
    assert(grec.acquireCount == 1 && grec.lastAcquiredWid == wb.nextWid &&
           grec.lastAcquiredFlags == HSUI_INPUT_GRAB_DEFAULT);

    /* Outside-click topic from SkyLight dismisses popover automatically without redundant release. */
    uint64_t dismissState =
        ((uint64_t)HSUI_GRAB_DISMISS_OUTSIDE_CLICK << 32) | (uint64_t)wb.nextWid;
    fo_bus_set_topic_state(&bus, HSUI_INPUT_GRAB_DISMISSED_TOPIC, dismissState, true);
    dispatch_sync(q, ^{
                  });
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(wb.visible == 0);
    assert(p1.closeCount == 1);
    assert(dlog.count == 1 && dlog.lastKind == 1 &&
           dlog.lastReason == HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK);
    assert(grec.releaseCount == 0);

    /* Explicit close releases the grab cleanly. */
    assert(SUIPopoverHostOpen(host, 1, 1084));
    assert(grec.acquireCount == 2);
    SUIPopoverHostClose(host);
    assert(grec.releaseCount == 1 && grec.lastReleasedWid == wb.nextWid);

    SUIPopoverHostDestroy(host);
    dispatch_release(q);
    printf("PASS: test_popover_host_input_grab\n");
}

int main(void) {
    test_origin_clamping();
    test_host_lifecycle_capture_resize_switch_lock();
    test_shield_topic_lock_unlock_and_startup_locked();
    test_popover_host_input_grab();
    printf("PASS: sui_popover_host_test (all suites passed)\n");
    return 0;
}
