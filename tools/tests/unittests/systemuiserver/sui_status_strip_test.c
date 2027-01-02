/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "Popups/SUIPopoverHost.h"
#include "Popups/SUISoundPopover.h"
#include "SUIStatusStrip.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void release_pixel_buf(void *info, const void *data, size_t size) {
    (void)data;
    (void)size;
    free(info);
}

/* Unit-test-only stub for CoreUI symbol rasterizer (draws solid tinted square). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize, double scale,
                                          double r, double g, double b, double a) {
    (void)symbolName;
    int px = (int)llround(pointSize * scale);
    if (px < 4)
        px = 4;
    size_t bpr = (size_t)px * 4u;
    uint8_t *buf = (uint8_t *)calloc(bpr * (size_t)px, 1u);
    if (!buf)
        return NULL;
    uint8_t ua = (uint8_t)llround(fmax(0.0, fmin(1.0, a)) * 255.0);
    uint8_t ur = (uint8_t)llround(fmax(0.0, fmin(1.0, r * a)) * 255.0);
    uint8_t ug = (uint8_t)llround(fmax(0.0, fmin(1.0, g * a)) * 255.0);
    uint8_t ub = (uint8_t)llround(fmax(0.0, fmin(1.0, b * a)) * 255.0);
    for (int y = 0; y < px; y++) {
        for (int x = 0; x < px; x++) {
            uint8_t *p = buf + (size_t)y * bpr + (size_t)x * 4u;
            p[0] = ub;
            p[1] = ug;
            p[2] = ur;
            p[3] = ua;
        }
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp =
        CGDataProviderCreateWithData(buf, buf, bpr * (size_t)px, release_pixel_buf);
    CGBitmapInfo info =
        (CGBitmapInfo)kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst;
    CGImageRef img = CGImageCreate((size_t)px, (size_t)px, 8, 32, bpr, cs, info, dp, NULL, false,
                                   kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return img;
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
    int flushCount;
    int orderInCount;
    int orderOutCount;
    int lastFlushSeq;
    int lastOrderInSeq;
    int eventSeq;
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
    if (visible) {
        b->orderInCount++;
        b->lastOrderInSeq = ++b->eventSeq;
    } else {
        b->orderOutCount++;
    }
    return true;
}

static bool fw_set_surface(void *ctx, uint32_t wid, void *surface) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    b->attached = (FakeSurface *)surface;
    return true;
}

static bool fw_flush(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)wid;
    (void)wPx;
    (void)hPx;
    b->flushCount++;
    b->lastFlushSeq = ++b->eventSeq;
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
    FakeSurface *s = (FakeSurface *)calloc(1u, sizeof(FakeSurface));
    assert(s != NULL);
    s->width = wPx;
    s->height = hPx;
    s->bpr = (size_t)wPx * 4u + 16u; /* Deliberately padded to verify real BPR handling */
    s->pixels = (uint8_t *)calloc(s->bpr * (size_t)hPx, 1u);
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

static HSUISurfaceWindowOps make_fake_ops(FakeWindowBackend *b) {
    HSUISurfaceWindowOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.ctx = b;
    ops.createWindow = fw_create_window;
    ops.releaseWindow = fw_release_window;
    ops.setWindowShape = fw_set_shape;
    ops.setWindowLevel = fw_set_level;
    ops.orderWindow = fw_order;
    ops.setWindowSurface = fw_set_surface;
    ops.flushWindow = fw_flush;
    ops.setBackdropMaterial = fw_set_material;
    ops.setShadowAndRim = fw_set_shadow;
    ops.createSurface = fw_create_surface;
    ops.releaseSurface = fw_release_surface;
    ops.lockSurface = fw_lock_surface;
    ops.unlockSurface = fw_unlock_surface;
    ops.getSurfaceAllocSize = fw_get_alloc_size;
    return ops;
}

/* ---- Fake HSUIOverlayTransport for shield-state lock tests ---- */

typedef struct FakeSub {
    int token;
    char topic[128];
    uint64_t state;
    HSUIOverlayNotifyHandler cb;
    void *ctx;
    dispatch_queue_t q;
    bool active;
} FakeSub;

typedef struct FakeOverlayBus {
    int nextTok;
    uint64_t shieldState;
    FakeSub subs[16];
} FakeOverlayBus;

static uint32_t fb_register(void *ctx, const char *topic, int *outToken, dispatch_queue_t queue,
                            HSUIOverlayNotifyHandler cb, void *cbCtx) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (!bus->subs[i].active) {
            bus->subs[i].active = true;
            bus->subs[i].token = ++bus->nextTok;
            snprintf(bus->subs[i].topic, sizeof(bus->subs[i].topic), "%s", topic ? topic : "");
            bus->subs[i].cb = cb;
            bus->subs[i].ctx = cbCtx;
            bus->subs[i].q = queue;
            if (topic && strstr(topic, "shieldStateChanged"))
                bus->subs[i].state = bus->shieldState;
            else
                bus->subs[i].state = 0;
            if (outToken)
                *outToken = bus->subs[i].token;
            return 0;
        }
    }
    return 1;
}

static uint32_t fb_cancel(void *ctx, int token) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            bus->subs[i].active = false;
            return 0;
        }
    }
    return 1;
}

static uint32_t fb_get_state(void *ctx, int token, uint64_t *outState) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            if (strstr(bus->subs[i].topic, "shieldStateChanged"))
                *outState = bus->shieldState;
            else
                *outState = bus->subs[i].state;
            return 0;
        }
    }
    return 1;
}

static uint32_t fb_set_state(void *ctx, int token, uint64_t state) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && bus->subs[i].token == token) {
            bus->subs[i].state = state;
            return 0;
        }
    }
    return 1;
}

static uint32_t fb_post(void *ctx, const char *topic) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    for (int i = 0; i < 16; i++) {
        if (bus->subs[i].active && strcmp(bus->subs[i].topic, topic) == 0 && bus->subs[i].cb) {
            int tok = bus->subs[i].token;
            HSUIOverlayNotifyHandler cb = bus->subs[i].cb;
            void *cbCtx = bus->subs[i].ctx;
            dispatch_async(bus->subs[i].q, ^{
                cb(tok, cbCtx);
            });
        }
    }
    return 0;
}

static pid_t fb_get_pid(void *ctx) {
    (void)ctx;
    return 4242;
}

static void fb_set_shield(FakeOverlayBus *bus, uint64_t state, const char *topic) {
    bus->shieldState = state;
    (void)fb_post(bus, topic);
}

static HSUIOverlayTransport make_fake_bus(FakeOverlayBus *bus) {
    HSUIOverlayTransport t;
    memset(&t, 0, sizeof(t));
    t.context = bus;
    t.registerDispatch = fb_register;
    t.cancelToken = fb_cancel;
    t.getState = fb_get_state;
    t.setState = fb_set_state;
    t.postTopic = fb_post;
    t.getPid = fb_get_pid;
    return t;
}

static HSUITheme make_test_theme(bool dark, bool classic) {
    HSUITheme t;
    bool ok = HSUIThemeLoadFor(classic ? CUIHarmonyThemeFamilyClassic : CUIHarmonyThemeFamilyModern,
                               dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                               CUIHarmonyAccentTeal, false, false, &t);
    assert(ok && t.valid);
    return t;
}

static size_t count_non_zero_pixels_in_rect(const FakeSurface *s, double scale, HSUIRectPt r) {
    assert(s != NULL && s->pixels != NULL);
    int x0 = (int)floor(r.x * scale);
    int y0 = (int)floor(r.y * scale);
    int x1 = (int)ceil((r.x + r.width) * scale);
    int y1 = (int)ceil((r.y + r.height) * scale);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > s->width)
        x1 = s->width;
    if (y1 > s->height)
        y1 = s->height;
    size_t nonZero = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const uint8_t *p = s->pixels + (size_t)y * s->bpr + (size_t)x * 4u;
            if (p[3] > 0)
                nonZero++;
        }
    }
    return nonZero;
}

/* ---- Test 1: Dynamic width & built-in coordinate invariance ---- */
static void test_dynamic_width_and_invariance(void) {
    HSUITheme theme = make_test_theme(false, false);

    SUIStatusStripSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.clockText = "Thu 9:41 AM";
    snap.wifiUp = true;
    snap.netUp = true;
    snap.audioVolume = 0.72f;

    SUIStatusStripLayout baseLayout;
    assert(SUIStatusStripComputeLayout(&theme, 1280.0, 26.0, 2.0, &snap, &baseLayout));

    /* With 0 client items, strip MUST be dramatically narrower than the old 540pt fixed bar. */
    assert(baseLayout.widthPt < 280.0);
    assert(baseLayout.widthPt > 180.0);
    assert(fabs((baseLayout.originXPt + baseLayout.widthPt) - 1280.0) < 0.01);
    assert(!baseLayout.hasDivider);
    assert(baseLayout.visibleClientCount == 0);

    /* Built-in right-to-left anchors at 1280pt must match SkyLight/GUI gate coordinates. */
    double baseClockScreenX = baseLayout.originXPt + baseLayout.clockRect.x;
    double baseAppearScreenX = baseLayout.originXPt + baseLayout.appearanceRect.x;
    double baseWifiScreenX = baseLayout.originXPt + baseLayout.wifiRect.x;
    double baseSoundScreenX = baseLayout.originXPt + baseLayout.soundRect.x;

    assert(baseLayout.clockRect.width >= 104.0);
    assert(fabs((baseClockScreenX + baseLayout.clockRect.width) - 1270.0) < 0.01);

    /* Verify standard GUI gate click targets hit the exact right built-ins. */
    SUIStatusStripHitResult hSound = SUIStatusStripHitTestLayout(
        &baseLayout, baseSoundScreenX + baseLayout.soundRect.width * 0.5, 13.0);
    assert(hSound.kind == SUI_STRIP_HIT_BUILTIN && hSound.builtinPopover == SUI_POPOVER_SOUND);

    SUIStatusStripHitResult hWifi = SUIStatusStripHitTestLayout(
        &baseLayout, baseWifiScreenX + baseLayout.wifiRect.width * 0.5, 13.0);
    assert(hWifi.kind == SUI_STRIP_HIT_BUILTIN && hWifi.builtinPopover == SUI_POPOVER_NETWORK);

    SUIStatusStripHitResult hAppear = SUIStatusStripHitTestLayout(
        &baseLayout, baseAppearScreenX + baseLayout.appearanceRect.width * 0.5, 13.0);
    assert(hAppear.kind == SUI_STRIP_HIT_BUILTIN &&
           hAppear.builtinPopover == SUI_POPOVER_APPEARANCE);

    SUIStatusStripHitResult hClock = SUIStatusStripHitTestLayout(
        &baseLayout, baseClockScreenX + baseLayout.clockRect.width * 0.5, 13.0);
    assert(hClock.kind == SUI_STRIP_HIT_BUILTIN && hClock.builtinPopover == SUI_POPOVER_CLOCK);

    /* Clock width must not jitter horizontally between narrow and wide times. */
    snap.clockText = "Fri 1:11 AM";
    SUIStatusStripLayout narrowClock;
    assert(SUIStatusStripComputeLayout(&theme, 1280.0, 26.0, 2.0, &snap, &narrowClock));
    assert(fabs((narrowClock.originXPt + narrowClock.soundRect.x) - baseSoundScreenX) < 0.01);
    assert(fabs((narrowClock.originXPt + narrowClock.wifiRect.x) - baseWifiScreenX) < 0.01);

    /* Adding client items widens the strip dynamically WITHOUT moving built-ins! */
    SUIStatusStripClientItem clients[3];
    memset(clients, 0, sizeof(clients));
    clients[0].itemId = 10;
    snprintf(clients[0].title, sizeof(clients[0].title), "VPN");
    clients[0].visible = true;

    clients[1].itemId = 20;
    snprintf(clients[1].title, sizeof(clients[1].title), "Backup 98%%");
    clients[1].visible = true;

    clients[2].itemId = 30;
    snprintf(clients[2].title, sizeof(clients[2].title), "Hidden");
    clients[2].visible = false;

    snap.clockText = "Thu 9:41 AM";
    snap.clientItems = clients;
    snap.clientItemCount = 3;

    SUIStatusStripLayout expanded;
    assert(SUIStatusStripComputeLayout(&theme, 1280.0, 26.0, 2.0, &snap, &expanded));
    assert(expanded.widthPt > baseLayout.widthPt + 80.0);
    assert(expanded.hasDivider);
    assert(expanded.visibleClientCount == 2);
    assert(expanded.clientIds[0] == 10 && expanded.clientIds[1] == 20);

    /* Built-ins stayed at the exact same screen X coordinates! */
    assert(fabs((expanded.originXPt + expanded.clockRect.x) - baseClockScreenX) < 0.01);
    assert(fabs((expanded.originXPt + expanded.appearanceRect.x) - baseAppearScreenX) < 0.01);
    assert(fabs((expanded.originXPt + expanded.wifiRect.x) - baseWifiScreenX) < 0.01);
    assert(fabs((expanded.originXPt + expanded.soundRect.x) - baseSoundScreenX) < 0.01);

    /* Hit-testing client items matches their exact computed screen rects. */
    for (size_t k = 0; k < expanded.visibleClientCount; k++) {
        double cx =
            expanded.originXPt + expanded.clientRects[k].x + expanded.clientRects[k].width * 0.5;
        SUIStatusStripHitResult hr = SUIStatusStripHitTestLayout(&expanded, cx, 13.0);
        assert(hr.kind == SUI_STRIP_HIT_CLIENT_ITEM);
        assert(hr.clientItemId == expanded.clientIds[k]);
        assert(fabs(hr.screenRect.x - (expanded.originXPt + expanded.clientRects[k].x)) < 0.01);
        assert(fabs(hr.screenRect.width - expanded.clientRects[k].width) < 0.01);
    }

    /* Points outside the strip never hit anything. */
    assert(SUIStatusStripHitTestLayout(&expanded, expanded.originXPt - 1.0, 13.0).kind ==
           SUI_STRIP_HIT_NONE);
    assert(SUIStatusStripHitTestLayout(&expanded, 1200.0, -1.0).kind == SUI_STRIP_HIT_NONE);
    assert(SUIStatusStripHitTestLayout(&expanded, 1200.0, 26.0).kind == SUI_STRIP_HIT_NONE);

    /* Narrow display gracefully clamps width and drops client items that don't fit. */
    SUIStatusStripLayout narrowDisp;
    assert(SUIStatusStripComputeLayout(&theme, 260.0, 26.0, 1.0, &snap, &narrowDisp));
    assert(narrowDisp.widthPt <= 260.0);
    assert(narrowDisp.originXPt >= 0.0);
    assert(narrowDisp.visibleClientCount < 2);

    printf("PASS test_dynamic_width_and_invariance\n");
}

/* ---- Test 2: Live window rendering, dynamic resize, icon blit, scale & theme ---- */
static void test_render_resize_icon_and_scales(void) {
    FakeWindowBackend wb;
    memset(&wb, 0, sizeof(wb));
    HSUISurfaceWindowOps ops = make_fake_ops(&wb);
    HSUITheme lightModern = make_test_theme(false, false);

    SUIStatusStripConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.displayWidthPt = 1280.0;
    cfg.heightPt = 26.0;
    cfg.backingScale = 1.0;
    cfg.windowLevel = 26;
    cfg.initialTheme = &lightModern;
    cfg.windowOps = &ops;

    SUIStatusStrip *strip = SUIStatusStripCreate(&cfg);
    assert(strip != NULL);
    assert(SUIStatusStripGetWindowID(strip) == 1);
    assert(wb.visible == 1);

    /* Render 0 client items at 1x. */
    SUIStatusStripSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.clockText = "Thu 9:41 AM";
    snap.wifiUp = true;
    snap.netUp = true;
    snap.audioVolume = 0.5f;
    assert(SUIStatusStripRender(strip, &snap));
    assert(wb.flushCount == 1);
    SUIStatusStripLayout l0 = SUIStatusStripGetLayout(strip);
    assert(wb.lastW == (int)llround(l0.widthPt));
    assert(wb.lastX == (int)llround(l0.originXPt));
    assert(wb.attached != NULL);
    assert(count_non_zero_pixels_in_rect(wb.attached, 1.0, l0.soundRect) > 16);
    assert(count_non_zero_pixels_in_rect(wb.attached, 1.0, l0.wifiRect) > 16);
    assert(count_non_zero_pixels_in_rect(wb.attached, 1.0, l0.appearanceRect) > 16);
    assert(count_non_zero_pixels_in_rect(wb.attached, 1.0, l0.clockRect) > 16);

    /* Add a client item with a premultiplied BGRA icon and hover pill -> window grows! */
    uint8_t iconPx[16 * 16 * 4];
    for (size_t i = 0; i < 16 * 16; i++) {
        iconPx[i * 4 + 0] = 220;
        iconPx[i * 4 + 1] = 140;
        iconPx[i * 4 + 2] = 40;
        iconPx[i * 4 + 3] = 255;
    }
    SUIStatusStripClientItem ci;
    memset(&ci, 0, sizeof(ci));
    ci.itemId = 42;
    snprintf(ci.title, sizeof(ci.title), "Sync");
    ci.visible = true;
    ci.iconPixels = iconPx;
    ci.iconWidthPx = 16;
    ci.iconHeightPx = 16;
    ci.iconBytesPerRow = 16 * 4;

    snap.clientItems = &ci;
    snap.clientItemCount = 1;
    snap.hoverItemId = 42;
    assert(SUIStatusStripRender(strip, &snap));
    SUIStatusStripLayout l1 = SUIStatusStripGetLayout(strip);
    assert(l1.widthPt > l0.widthPt + 40.0);
    assert(wb.lastW == (int)llround(l1.widthPt));
    assert(count_non_zero_pixels_in_rect(wb.attached, 1.0, l1.clientRects[0]) > 100);

    /* Switch to 1.5x Dark Classic, then 2.0x Dark Modern -> backing pixels scale cleanly. */
    HSUITheme darkClassic = make_test_theme(true, true);
    assert(SUIStatusStripApplyTheme(strip, &darkClassic));
    assert(SUIStatusStripSetDisplayMetrics(strip, 1280.0, 1.5));
    snap.darkMode = true;
    snap.audioMuted = true;
    snap.wifiUp = false;
    snap.netUp = false;
    assert(SUIStatusStripRender(strip, &snap));
    assert(wb.attached->height == (int)llround(22.0 * 1.5));

    HSUITheme darkModern = make_test_theme(true, false);
    assert(SUIStatusStripApplyTheme(strip, &darkModern));
    assert(SUIStatusStripSetDisplayMetrics(strip, 1440.0, 2.0));
    snap.clientItems = NULL;
    snap.clientItemCount = 0;
    snap.hoverItemId = 0;
    assert(SUIStatusStripRender(strip, &snap));
    SUIStatusStripLayout l2 = SUIStatusStripGetLayout(strip);
    assert(l2.widthPt < l1.widthPt); /* Shrank back when client item removed */
    assert(fabs((l2.originXPt + l2.widthPt) - 1440.0) < 0.01);
    assert(wb.attached->height == 60);

    SUIStatusStripDestroy(strip);
    printf("PASS test_render_resize_icon_and_scales\n");
}

/* ---- Test 3: Lock/unlock lifecycle (P2-LIVE-29) & start-while-locked ---- */

typedef struct LockHarnessCtx {
    SUIStatusStrip *strip;
    SUIStatusStripSnapshot snap;
    int lockTransitions;
    bool lastLocked;
    int popoverDismissedCount;
    HSUIOverlayDismissReason lastDismissReason;
} LockHarnessCtx;

static void on_host_dismissed(uint32_t closedKind, HSUIOverlayDismissReason reason, void *userCtx) {
    (void)closedKind;
    LockHarnessCtx *lh = (LockHarnessCtx *)userCtx;
    lh->popoverDismissedCount++;
    lh->lastDismissReason = reason;
}

static void on_host_lock_changed(bool locked, void *userCtx) {
    LockHarnessCtx *lh = (LockHarnessCtx *)userCtx;
    lh->lockTransitions++;
    lh->lastLocked = locked;
    if (lh->strip) {
        if (locked) {
            lh->snap.activePopover = SUI_POPOVER_NONE;
            lh->snap.hoverBuiltin = 0;
            lh->snap.hoverItemId = 0;
        }
        SUIStatusStripSetLocked(lh->strip, locked, &lh->snap);
    }
}

static void test_lock_unlock_and_start_while_locked(void) {
    const char *kShieldTopic = "org.edenos.skylight.shieldStateChanged";
    dispatch_queue_t q = dispatch_queue_create("test.sui.strip.lock", DISPATCH_QUEUE_SERIAL);
    HSUITheme theme = make_test_theme(false, false);

    /* Part A: Lock with popover open, then unlock. */
    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    bus.shieldState = 0;
    HSUIOverlayTransport trans = make_fake_bus(&bus);

    FakeWindowBackend stripWb;
    memset(&stripWb, 0, sizeof(stripWb));
    HSUISurfaceWindowOps stripOps = make_fake_ops(&stripWb);

    FakeWindowBackend popWb;
    memset(&popWb, 0, sizeof(popWb));
    HSUISurfaceWindowOps popOps = make_fake_ops(&popWb);

    SUIStatusStripConfig scfg;
    memset(&scfg, 0, sizeof(scfg));
    scfg.displayWidthPt = 1280.0;
    scfg.heightPt = 26.0;
    scfg.backingScale = 2.0;
    scfg.initialTheme = &theme;
    scfg.windowOps = &stripOps;
    SUIStatusStrip *strip = SUIStatusStripCreate(&scfg);
    assert(strip != NULL);

    LockHarnessCtx lh;
    memset(&lh, 0, sizeof(lh));
    lh.strip = strip;
    lh.snap.clockText = "Thu 9:41 AM";
    lh.snap.wifiUp = true;
    lh.snap.audioVolume = 0.6f;
    lh.snap.activePopover = SUI_POPOVER_SOUND;
    lh.snap.hoverBuiltin = SUI_POPOVER_SOUND;
    assert(SUIStatusStripRender(strip, &lh.snap));

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = q;
    hcfg.windowOps = &popOps;
    hcfg.overlayTrans = &trans;
    hcfg.shieldStateTopic = kShieldTopic;
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 26;
    hcfg.initialTheme = &theme;
    hcfg.onDismissed = on_host_dismissed;
    hcfg.onDismissedCtx = &lh;
    hcfg.onLockStateChanged = on_host_lock_changed;
    hcfg.onLockStateChangedCtx = &lh;

    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);
    assert(!SUIPopoverHostIsLocked(host));

    SUISoundPopoverConfig sndCfg;
    memset(&sndCfg, 0, sizeof(sndCfg));
    sndCfg.initialVolume = 0.6f;
    SUISoundPopover *sound = SUISoundPopoverCreate(&sndCfg);
    assert(sound != NULL);
    SUIPopoverProvider sndProv = SUISoundPopoverMakeProvider(sound);
    SUIPopoverHostRegister(host, SUI_POPOVER_SOUND, &sndProv);

    /* Open Sound popover while unlocked. */
    assert(SUIPopoverHostOpen(host, SUI_POPOVER_SOUND, 1084));
    assert(SUIPopoverHostGetActiveKind(host) == SUI_POPOVER_SOUND);

    int flushesBeforeLock = stripWb.flushCount;
    int orderOutBeforeLock = stripWb.orderOutCount;

    /* Trigger lock screen via SkyLight shield-state topic. */
    fb_set_shield(&bus, 1, kShieldTopic);
    dispatch_sync(q, ^{
                  });

    assert(SUIPopoverHostIsLocked(host));
    assert(SUIPopoverHostGetActiveKind(host) == SUI_POPOVER_NONE);
    assert(lh.popoverDismissedCount == 1);
    assert(lh.lastDismissReason == HSUI_OVERLAY_DISMISS_LOCKED);
    assert(SUIStatusStripIsLocked(strip));

    /* P2-LIVE-29: Strip rendered clean pass on lock AND NEVER ordered out! */
    assert(stripWb.flushCount == flushesBeforeLock + 1);
    assert(stripWb.orderOutCount == orderOutBeforeLock);
    assert(stripWb.visible == 1);

    /* While locked: further renders are suppressed, hit-tests return NONE, popovers refused. */
    int flushesWhileLocked = stripWb.flushCount;
    assert(SUIStatusStripRender(strip, &lh.snap));
    assert(stripWb.flushCount == flushesWhileLocked);
    SUIStatusStripLayout lockedLayout = SUIStatusStripGetLayout(strip);
    assert(
        SUIStatusStripHitTest(strip, lockedLayout.originXPt + lockedLayout.soundRect.x + 10.0, 13.0)
            .kind == SUI_STRIP_HIT_NONE);
    assert(!SUIPopoverHostOpen(host, SUI_POPOVER_SOUND, 1084));

    /* Unlock: strip clears locked, renders fresh strip BEFORE ordering above! */
    int orderInBeforeUnlock = stripWb.orderInCount;
    fb_set_shield(&bus, 0, kShieldTopic);
    dispatch_sync(q, ^{
                  });

    assert(!SUIPopoverHostIsLocked(host));
    assert(!SUIStatusStripIsLocked(strip));
    assert(stripWb.flushCount == flushesWhileLocked + 1);
    assert(stripWb.orderInCount == orderInBeforeUnlock + 1);
    assert(stripWb.lastFlushSeq < stripWb.lastOrderInSeq);
    assert(
        SUIStatusStripHitTest(strip, lockedLayout.originXPt + lockedLayout.soundRect.x + 10.0, 13.0)
            .kind == SUI_STRIP_HIT_BUILTIN);

    SUIPopoverHostDestroy(host);
    SUISoundPopoverDestroy(sound);
    SUIStatusStripDestroy(strip);

    /* Part B: Start SystemUIServer while already locked (initial shield state == 1). */
    FakeOverlayBus lockedBus;
    memset(&lockedBus, 0, sizeof(lockedBus));
    lockedBus.shieldState = 1;
    HSUIOverlayTransport lockedTrans = make_fake_bus(&lockedBus);

    FakeWindowBackend stripWb2;
    memset(&stripWb2, 0, sizeof(stripWb2));
    HSUISurfaceWindowOps stripOps2 = make_fake_ops(&stripWb2);

    FakeWindowBackend popWb2;
    memset(&popWb2, 0, sizeof(popWb2));
    HSUISurfaceWindowOps popOps2 = make_fake_ops(&popWb2);

    scfg.windowOps = &stripOps2;
    SUIStatusStrip *strip2 = SUIStatusStripCreate(&scfg);
    assert(strip2 != NULL);

    LockHarnessCtx lh2;
    memset(&lh2, 0, sizeof(lh2));
    lh2.strip = strip2;
    lh2.snap.clockText = "Thu 9:41 AM";

    hcfg.windowOps = &popOps2;
    hcfg.overlayTrans = &lockedTrans;
    hcfg.onDismissedCtx = &lh2;
    hcfg.onLockStateChangedCtx = &lh2;
    SUIPopoverHost *host2 = SUIPopoverHostCreate(&hcfg);
    assert(host2 != NULL);

    /* Host MUST detect initial locked state immediately at registration. */
    assert(SUIPopoverHostIsLocked(host2));
    if (SUIPopoverHostIsLocked(host2))
        SUIStatusStripSetLocked(strip2, true, &lh2.snap);
    assert(SUIStatusStripIsLocked(strip2));

    SUISoundPopover *sound2 = SUISoundPopoverCreate(&sndCfg);
    assert(sound2 != NULL);
    SUIPopoverProvider sndProv2 = SUISoundPopoverMakeProvider(sound2);
    SUIPopoverHostRegister(host2, SUI_POPOVER_SOUND, &sndProv2);

    /* Opening popover while started-locked MUST be refused. */
    assert(!SUIPopoverHostOpen(host2, SUI_POPOVER_SOUND, 1084));
    assert(SUIPopoverHostGetActiveKind(host2) == SUI_POPOVER_NONE);

    /* Unlocking later allows popovers and strip interaction normally. */
    fb_set_shield(&lockedBus, 0, kShieldTopic);
    dispatch_sync(q, ^{
                  });
    assert(!SUIPopoverHostIsLocked(host2));
    assert(!SUIStatusStripIsLocked(strip2));
    assert(SUIPopoverHostOpen(host2, SUI_POPOVER_SOUND, 1084));
    assert(SUIPopoverHostGetActiveKind(host2) == SUI_POPOVER_SOUND);

    SUIPopoverHostDestroy(host2);
    SUISoundPopoverDestroy(sound2);
    SUIStatusStripDestroy(strip2);
    dispatch_release(q);

    printf("PASS test_lock_unlock_and_start_while_locked\n");
}

static void test_classic_menubar_gradient_and_active_highlight(void) {
    HSUITheme classic, modern;
    memset(&classic, 0, sizeof(classic));
    memset(&modern, 0, sizeof(modern));
    assert(HSUIThemeLoadForId("classic", CUIHarmonyAppearanceLight, CUIHarmonyAccentTeal, false,
                              false, &classic));
    assert(HSUIThemeLoadForId("modern", CUIHarmonyAppearanceLight, CUIHarmonyAccentTeal, true,
                              false, &modern));
    assert(strcmp(classic.styles.menuBarStyle, "classic") == 0);
    assert(strcmp(modern.styles.menuBarStyle, "modern") == 0);
    assert(fabs(classic.metrics.menuBarHeight - 22.0) < 1e-6);
    assert(fabs(modern.metrics.menuBarHeight - 30.0) < 1e-6);
    assert(fabs(modern.metrics.menuBarSelectionRadius - 12.0) < 1e-6);
    assert(fabs(modern.metrics.menuBarSelectionInsetY - 3.0) < 1e-6);
    assert(classic.metrics.menuBarSelectionRadius == 0.0);
    assert(classic.metrics.menuBarSelectionInsetY == 0.0);
    assert(classic.palette.menuBarTop.r8 > classic.palette.menuBarBottom.r8);
    assert(classic.palette.menuBarBottom.r8 > classic.palette.menuBarSeparator.r8);
    assert(modern.palette.menuBarTop.r8 == 246 && modern.palette.menuBarTop.g8 == 246 &&
           modern.palette.menuBarTop.b8 == 246 && modern.palette.menuBarTop.a8 == 204);
    assert(modern.palette.menuBarBottom.r8 == 246 && modern.palette.menuBarBottom.a8 == 204);
    assert(modern.palette.menuBarSeparator.a8 == 0);
    assert(modern.palette.menuBarSelectionTop.r8 == 255 &&
           modern.palette.menuBarSelectionTop.g8 == 255 &&
           modern.palette.menuBarSelectionTop.b8 == 255 &&
           modern.palette.menuBarSelectionTop.a8 == 89);
    assert(modern.palette.menuBarSelectionBottom.a8 == 89);
    HSUITheme modernDark;
    memset(&modernDark, 0, sizeof(modernDark));
    assert(HSUIThemeLoadForId("modern", CUIHarmonyAppearanceDark, CUIHarmonyAccentTeal, true, false,
                              &modernDark));
    assert(modernDark.palette.menuBarTop.r8 == 45 && modernDark.palette.menuBarTop.a8 == 230);
    assert(modernDark.palette.menuBarSeparator.a8 == 0);
    assert(modernDark.palette.menuBarSelectionTop.r8 == 0 &&
           modernDark.palette.menuBarSelectionTop.a8 == 46);
    assert(modernDark.palette.menuBarSelectionBottom.a8 == 46);
    assert(modern.palette.menuBarSelectionText.r8 == 20 &&
           modern.palette.menuBarSelectionText.a8 == 255);
    assert(modernDark.palette.menuBarSelectionText.r8 == 255 &&
           modernDark.palette.menuBarSelectionText.a8 == 255);
    assert(classic.palette.menuBarSelectionText.r8 == 255 &&
           classic.palette.menuBarSelectionBorderTop.a8 == 255 &&
           classic.palette.menuBarSelectionBorderBottom.a8 == 255);
    assert(modern.palette.menuBarShadow.a8 > 0);
    assert(classic.palette.menuBarShadow.a8 == 0);
    assert(classic.palette.menuBarCrown.a8 > 0);

    HSUITheme modernHCL, modernHCD;
    memset(&modernHCL, 0, sizeof(modernHCL));
    memset(&modernHCD, 0, sizeof(modernHCD));
    assert(HSUIThemeLoadForId("modern", CUIHarmonyAppearanceHighContrastLight, CUIHarmonyAccentTeal,
                              true, false, &modernHCL));
    assert(HSUIThemeLoadForId("modern", CUIHarmonyAppearanceHighContrastDark, CUIHarmonyAccentTeal,
                              true, false, &modernHCD));
    assert(modernHCL.palette.menuBarTop.r8 == 230 && modernHCL.palette.menuBarTop.a8 == 255);
    assert(modernHCL.palette.menuBarSeparator.a8 > 0);
    assert(modernHCL.palette.menuBarSelectionTop.r8 == 0 &&
           modernHCL.palette.menuBarSelectionTop.a8 == 112);
    assert(modernHCL.palette.menuBarSelectionText.r8 == 255);
    assert(modernHCD.palette.menuBarTop.r8 == 45 && modernHCD.palette.menuBarTop.a8 == 255);
    assert(modernHCD.palette.menuBarSeparator.a8 > 0);
    assert(modernHCD.palette.menuBarSelectionTop.r8 == 255 &&
           modernHCD.palette.menuBarSelectionTop.a8 == 74);

    SUIStatusStripSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.clockText = "Tue 1:00 PM";
    snap.activePopover = SUI_POPOVER_SOUND;
    snap.wifiUp = true;
    snap.audioVolume = 0.6f;

    SUIStatusStripClientItem clientItem;
    memset(&clientItem, 0, sizeof(clientItem));
    clientItem.itemId = 42;
    snprintf(clientItem.title, sizeof(clientItem.title), "App");
    clientItem.visible = true;
    snap.clientItems = &clientItem;
    snap.clientItemCount = 1;

    SUIStatusStripLayout layout;
    assert(SUIStatusStripComputeLayout(&classic, 1440.0, 30.0, 2.0, &snap, &layout));
    int32_t wPx = (int32_t)llround(layout.widthPt * 2.0);
    int32_t hPx = 60;
    size_t bpr = (size_t)wPx * 4u;
    uint8_t *buf = (uint8_t *)calloc(1, bpr * (size_t)hPx);
    assert(buf != NULL);

    HSUICanvas canvas;
    assert(HSUICanvasInit(&canvas, buf, wPx, hPx, bpr, 2.0));
    assert(SUIStatusStripDrawCanvas(&canvas, &classic, &snap, &layout));

    uint8_t *marginPx = buf + 2u * bpr + 2u * 4u;
    assert(marginPx[3] == 0);

    /* Active sound slot: full-height blue Mavericks gradient (B > R at y=2px and y=56px). */
    int32_t sx = (int32_t)llround((layout.soundRect.x + 2.0) * 2.0);
    uint8_t *actTop = buf + 2u * bpr + (size_t)sx * 4u;
    uint8_t *actBot = buf + 56u * bpr + (size_t)sx * 4u;
    assert(actTop[3] == 255 && actBot[3] == 255);
    assert(actTop[0] > actTop[2] + 80);
    assert(actBot[0] > actBot[2] + 80);

    assert(SUIStatusStripDrawCanvas(&canvas, &modern, &snap, &layout));
    assert(buf[2u * bpr + 2u * 4u + 3u] == 0);
    int32_t msx = (int32_t)llround((layout.soundRect.x + 2.0) * 2.0);
    uint8_t *modAct = buf + 30u * bpr + (size_t)msx * 4u;
    /* Modern translucent top bar uses white/Dark ink & selection pill (#0000002E = alpha 46)
     * across both Light and Dark appearances. */
    assert(modAct[3] == 46);

    /* Unhovered third-party client status item must have NO permanent pill background in Modern. */
    assert(layout.visibleClientCount == 1);
    int32_t cx = (int32_t)llround((layout.clientRects[0].x + 2.0) * 2.0);
    uint8_t *clientBg = buf + 30u * bpr + (size_t)cx * 4u;
    assert(clientBg[3] == 0);

    free(buf);
    printf("PASS test_classic_menubar_gradient_and_active_highlight\n");
}

int main(void) {
    test_dynamic_width_and_invariance();
    test_render_resize_icon_and_scales();
    test_lock_unlock_and_start_while_locked();
    test_classic_menubar_gradient_and_active_highlight();
    printf("ALL SUI STATUS STRIP TESTS PASSED\n");
    return 0;
}
