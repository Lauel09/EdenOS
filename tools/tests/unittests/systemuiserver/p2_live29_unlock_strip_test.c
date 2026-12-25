/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host ASan/UBSan unit test for P2-LIVE-29: SystemUIServer post-unlock
 * status strip recovery via SUIStatusStrip (HarmonyShellUI).
 *
 * Verifies against the real SUIStatusStrip implementation:
 *   1. Lock keeps the status-strip window ordered-in (never orders out) and
 *      renders a sanitized strip (no active popover or hover highlight).
 *   2. While locked, SUIStatusStripIsLocked() is true, hit-testing refuses all
 *      input (built-in icons and third-party status items), and SUIStatusStripRender()
 *      suppresses pixel flushes while still tracking layout/theme/display updates.
 *   3. Unlock clears locked state, renders fresh status-strip pixels (with all
 *      4 built-in regions: Sound, Wi-Fi, Appearance, Clock) strictly BEFORE
 *      ordering the window above the menubar (lastFlushSeq < lastOrderInSeq),
 *      and restores hit-testing.
 *   4. Repeated lock/unlock calls are idempotent (no redundant flushes/orders).
 *   5. Negative/positive pixel check on the real rendered BGRA surface proves
 *      all 4 regions carry ink after unlock, and mutating Sound/Wi-Fi/Appearance
 *      to transparent (bare-clock regression) is caught.
 */

#include "SUIStatusStrip.h"

#include <CoreGraphics/CoreGraphics.h>
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void release_pixel_buf(void *info, const void *data, size_t size) {
    (void)data;
    (void)size;
    free(info);
}

/* Unit-test stub for CoreUI symbol rasterizer (draws solid tinted square). */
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

typedef struct FakeSurface {
    int width;
    int height;
    size_t bpr;
    uint8_t *pixels;
} FakeSurface;

typedef struct FakeWindowBackend {
    uint32_t nextWid;
    int visible;
    int flushCount;
    int orderInCount;
    int orderOutCount;
    int eventSeq;
    int lastFlushSeq;
    int lastOrderInSeq;
    FakeSurface *attached;
} FakeWindowBackend;

static bool fw_create_window(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, int32_t level,
                             bool opaque, uint32_t *outWid) {
    FakeWindowBackend *b = (FakeWindowBackend *)ctx;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)level;
    (void)opaque;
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
    (void)ctx;
    (void)wid;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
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
    if (!outSurfaceHandle)
        return false;
    FakeSurface *s = (FakeSurface *)calloc(1u, sizeof(FakeSurface));
    assert(s != NULL);
    s->width = wPx;
    s->height = hPx;
    s->bpr = (size_t)wPx * 4u + 16u;
    s->pixels = (uint8_t *)calloc(s->bpr * (size_t)hPx, 1u);
    assert(s->pixels != NULL);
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

static int count_ink_pixels(const FakeSurface *surf, HSUIRectPt rectPt, double scale) {
    assert(surf != NULL && surf->pixels != NULL);
    int x0 = (int)floor(rectPt.x * scale);
    int y0 = (int)floor(rectPt.y * scale);
    int x1 = (int)ceil((rectPt.x + rectPt.width) * scale);
    int y1 = (int)ceil((rectPt.y + rectPt.height) * scale);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > surf->width)
        x1 = surf->width;
    if (y1 > surf->height)
        y1 = surf->height;
    int ink = 0;
    for (int y = y0; y < y1; y++) {
        const uint8_t *row = surf->pixels + (size_t)y * surf->bpr;
        for (int x = x0; x < x1; x++) {
            uint8_t a = row[x * 4 + 3];
            if (a >= 32)
                ink++;
        }
    }
    return ink;
}

static void clear_rect_alpha(FakeSurface *surf, HSUIRectPt rectPt, double scale) {
    assert(surf != NULL && surf->pixels != NULL);
    int x0 = (int)floor(rectPt.x * scale);
    int y0 = (int)floor(rectPt.y * scale);
    int x1 = (int)ceil((rectPt.x + rectPt.width) * scale);
    int y1 = (int)ceil((rectPt.y + rectPt.height) * scale);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > surf->width)
        x1 = surf->width;
    if (y1 > surf->height)
        y1 = surf->height;
    for (int y = y0; y < y1; y++) {
        uint8_t *row = surf->pixels + (size_t)y * surf->bpr;
        for (int x = x0; x < x1; x++) {
            row[x * 4 + 0] = 0;
            row[x * 4 + 1] = 0;
            row[x * 4 + 2] = 0;
            row[x * 4 + 3] = 0;
        }
    }
}

static bool verify_all_four_regions_have_ink(const FakeSurface *surf,
                                             const SUIStatusStripLayout *lay, double scale) {
    int soundInk = count_ink_pixels(surf, lay->soundRect, scale);
    int wifiInk = count_ink_pixels(surf, lay->wifiRect, scale);
    int appInk = count_ink_pixels(surf, lay->appearanceRect, scale);
    int clockInk = count_ink_pixels(surf, lay->clockRect, scale);
    return (soundInk >= 12 && wifiInk >= 12 && appInk >= 12 && clockInk >= 12);
}

static void test_lock_unlock_lifecycle_and_pixels(const HSUITheme *lightTheme,
                                                  const HSUITheme *darkTheme) {
    FakeWindowBackend fwb;
    memset(&fwb, 0, sizeof(fwb));
    HSUISurfaceWindowOps ops = make_fake_ops(&fwb);

    SUIStatusStripConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.displayWidthPt = 1280.0;
    cfg.heightPt = 26.0;
    cfg.backingScale = 2.0;
    cfg.windowLevel = 26;
    cfg.initialTheme = lightTheme;
    cfg.windowOps = &ops;

    SUIStatusStrip *strip = SUIStatusStripCreate(&cfg);
    assert(strip != NULL);
    assert(fwb.visible == 1);
    assert(fwb.orderOutCount == 0);
    assert(!SUIStatusStripIsLocked(strip));

    SUIStatusStripClientItem client;
    memset(&client, 0, sizeof(client));
    client.itemId = 42;
    client.visible = true;
    snprintf(client.title, sizeof(client.title), "VPN");

    SUIStatusStripSnapshot activeSnap;
    memset(&activeSnap, 0, sizeof(activeSnap));
    activeSnap.clockText = "Mon 09:41 AM";
    activeSnap.darkMode = false;
    activeSnap.wifiUp = true;
    activeSnap.netUp = true;
    activeSnap.audioVolume = 0.75f;
    activeSnap.audioMuted = false;
    activeSnap.activePopover = SUI_POPOVER_SOUND;
    activeSnap.hoverBuiltin = SUI_POPOVER_NETWORK;
    activeSnap.hoverItemId = 42;
    activeSnap.clientItems = &client;
    activeSnap.clientItemCount = 1u;

    assert(SUIStatusStripRender(strip, &activeSnap));
    assert(fwb.flushCount == 1);

    SUIStatusStripLayout lay = SUIStatusStripGetLayout(strip);
    /* Unlocked hit-testing must hit all 4 built-ins and the third-party item. */
    SUIStatusStripHitResult hSound = SUIStatusStripHitTest(
        strip, lay.originXPt + lay.soundRect.x + lay.soundRect.width * 0.5, 13.0);
    assert(hSound.kind == SUI_STRIP_HIT_BUILTIN && hSound.builtinPopover == SUI_POPOVER_SOUND);
    SUIStatusStripHitResult hClient = SUIStatusStripHitTest(
        strip, lay.originXPt + lay.clientRects[0].x + lay.clientRects[0].width * 0.5, 13.0);
    assert(hClient.kind == SUI_STRIP_HIT_CLIENT_ITEM && hClient.clientItemId == 42u);

    /* 1. Lock transition: MUST keep strip ordered-in (never order out!) and flush a clean strip. */
    int flushesBeforeLock = fwb.flushCount;
    SUIStatusStripSetLocked(strip, true, &activeSnap);
    assert(SUIStatusStripIsLocked(strip));
    assert(fwb.visible == 1);
    assert(fwb.orderOutCount == 0);
    assert(fwb.flushCount == flushesBeforeLock + 1);

    /* Idempotent repeat lock must not flush or reorder. */
    SUIStatusStripSetLocked(strip, true, &activeSnap);
    assert(fwb.flushCount == flushesBeforeLock + 1);
    assert(fwb.orderOutCount == 0);

    /* 2. While locked: input hit-tests are blocked and renders do not flush pixels. */
    assert(SUIStatusStripHitTest(strip, lay.originXPt + lay.soundRect.x + 10.0, 13.0).kind ==
           SUI_STRIP_HIT_NONE);
    assert(SUIStatusStripHitTest(strip, lay.originXPt + lay.clockRect.x + 10.0, 13.0).kind ==
           SUI_STRIP_HIT_NONE);
    assert(SUIStatusStripHitTest(strip, lay.originXPt + lay.clientRects[0].x + 5.0, 13.0).kind ==
           SUI_STRIP_HIT_NONE);

    int flushesWhileLocked = fwb.flushCount;
    assert(SUIStatusStripApplyTheme(strip, darkTheme));
    SUIStatusStripSnapshot lockedSnap = activeSnap;
    lockedSnap.darkMode = true;
    lockedSnap.activePopover = SUI_POPOVER_NONE;
    lockedSnap.hoverBuiltin = 0;
    lockedSnap.hoverItemId = 0;
    assert(SUIStatusStripRender(strip, &lockedSnap));
    assert(fwb.flushCount == flushesWhileLocked);

    /* 3. Unlock transition: MUST render fresh pixels BEFORE ordering above. */
    int orderInBeforeUnlock = fwb.orderInCount;
    SUIStatusStripSetLocked(strip, false, &lockedSnap);
    assert(!SUIStatusStripIsLocked(strip));
    assert(fwb.visible == 1);
    assert(fwb.orderOutCount == 0);
    assert(fwb.flushCount == flushesWhileLocked + 1);
    assert(fwb.orderInCount == orderInBeforeUnlock + 1);
    assert(fwb.lastFlushSeq < fwb.lastOrderInSeq);

    /* Idempotent repeat unlock must not flush or reorder again. */
    SUIStatusStripSetLocked(strip, false, &lockedSnap);
    assert(fwb.flushCount == flushesWhileLocked + 1);
    assert(fwb.orderInCount == orderInBeforeUnlock + 1);

    /* Hit-testing restored across all 4 built-ins after unlock. */
    lay = SUIStatusStripGetLayout(strip);
    assert(
        SUIStatusStripHitTest(strip, lay.originXPt + lay.soundRect.x + 10.0, 13.0).builtinPopover ==
        SUI_POPOVER_SOUND);
    assert(
        SUIStatusStripHitTest(strip, lay.originXPt + lay.wifiRect.x + 10.0, 13.0).builtinPopover ==
        SUI_POPOVER_NETWORK);
    assert(SUIStatusStripHitTest(strip, lay.originXPt + lay.appearanceRect.x + 10.0, 13.0)
               .builtinPopover == SUI_POPOVER_APPEARANCE);
    assert(
        SUIStatusStripHitTest(strip, lay.originXPt + lay.clockRect.x + 10.0, 13.0).builtinPopover ==
        SUI_POPOVER_CLOCK);

    /* 4. Post-unlock rendered framebuffer MUST have ink in all 4 regions (positive proof). */
    assert(fwb.attached != NULL);
    assert(verify_all_four_regions_have_ink(fwb.attached, &lay, 2.0));

    /* 5. Negative proof (pre-fix P2-LIVE-29 bare-clock regression): clearing
     * Sound/Wi-Fi/Appearance icons while leaving Clock MUST fail the check. */
    clear_rect_alpha(fwb.attached, lay.soundRect, 2.0);
    clear_rect_alpha(fwb.attached, lay.wifiRect, 2.0);
    clear_rect_alpha(fwb.attached, lay.appearanceRect, 2.0);
    assert(count_ink_pixels(fwb.attached, lay.clockRect, 2.0) >= 12);
    assert(!verify_all_four_regions_have_ink(fwb.attached, &lay, 2.0));

    SUIStatusStripDestroy(strip);
    printf("PASS: test_lock_unlock_lifecycle_and_pixels\n");
}

int main(void) {
    HSUITheme lightTheme, darkTheme;
    memset(&lightTheme, 0, sizeof(lightTheme));
    memset(&darkTheme, 0, sizeof(darkTheme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentTeal, false, false, &lightTheme));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceDark,
                            CUIHarmonyAccentTeal, false, false, &darkTheme));

    test_lock_unlock_lifecycle_and_pixels(&lightTheme, &darkTheme);

    printf("P2-LIVE-29 unlock-strip unit tests: ALL PASS\n");
    return 0;
}
