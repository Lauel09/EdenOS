/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "Popups/SUIAppearancePopover.h"
#include "Popups/SUIClockPopover.h"
#include "Popups/SUIPopoverHost.h"
#include "SUIAppState.h"
#include "SUIStatusStrip.h"

#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Host stand-ins for SkyLight / SystemUIServer.m seams used by SUIAppState.m ---- */

static int g_test_saved_dark = 0;
static int g_test_sls_set_calls = 0;
static int g_test_sls_last_dark = -1;
static unsigned int g_test_sls_last_cid = 0;

CFPropertyListRef CFPreferencesCopyValue(CFStringRef key, CFStringRef appName, CFStringRef user,
                                         CFStringRef host) {
    (void)user;
    (void)host;
    if (key != NULL && appName != NULL &&
        CFStringCompare(key, CFSTR("AppleInterfaceStyle"), 0) == kCFCompareEqualTo &&
        CFStringCompare(appName, kCFPreferencesAnyApplication, 0) == kCFCompareEqualTo) {
        return g_test_saved_dark ? CFRetain(CFSTR("Dark")) : NULL;
    }
    return NULL;
}

Boolean CFPreferencesSynchronize(CFStringRef appName, CFStringRef user, CFStringRef host) {
    (void)user;
    (void)host;
    return appName != NULL &&
                   CFStringCompare(appName, kCFPreferencesAnyApplication, 0) == kCFCompareEqualTo
               ? true
               : false;
}

int SLSGetDisplayBackingScaleFactor(unsigned int display, double *outScale) {
    (void)display;
    if (outScale)
        *outScale = 1.0;
    return 0;
}

int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode) {
    g_test_sls_set_calls++;
    g_test_sls_last_dark = darkMode;
    g_test_sls_last_cid = (unsigned int)cid;
    return 0;
}

int SLSGetHarmonyPreferences(CGSConnectionID cid, SLHarmonyPreferences *outPrefs) {
    (void)cid;
    (void)outPrefs;
    return 1;
}

int SLSSetHarmonyPreferences(CGSConnectionID cid, const SLHarmonyPreferences *prefs) {
    (void)cid;
    (void)prefs;
    return 0;
}

void SUIStatusStripDestroy(SUIStatusStrip *strip) {
    (void)strip;
}

bool SUIStatusStripApplyTheme(SUIStatusStrip *strip, const HSUITheme *theme) {
    (void)strip;
    (void)theme;
    return false;
}

void SUISoundPopoverDestroy(SUISoundPopover *popover) {
    (void)popover;
}

bool SUISoundPopoverIsDragging(const SUISoundPopover *popover) {
    (void)popover;
    return false;
}

bool SUISoundPopoverSyncExternalState(SUISoundPopover *popover, float volume, bool muted) {
    (void)popover;
    (void)volume;
    (void)muted;
    return false;
}

void SUIWiFiPopoverDestroy(SUIWiFiPopover *popover) {
    (void)popover;
}

void LSRecentItemsAddApplication(CFStringRef path) {
    (void)path;
}

void sui_render_locked(void) {}
void sui_render_menu_locked(void) {}
void sui_render_submenu_locked(void) {}
void sui_write_ready_locked(void) {}
void sui_invalidate_sym_cache_locked(void) {}
void sui_apply_window_materials_locked(void) {}

/* Unit-test-only stub for CoreUI symbol rasterizer. */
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
    int flushCount;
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
    s->bpr = (size_t)wPx * 4u + 32u;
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

static HSUISurfaceWindowOps make_window_ops(FakeWindowBackend *b) {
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

/* ---- Fake Overlay Transport with Lock-State Topic ---- */

typedef struct FakeOverlayBus {
    int nextToken;
    int shieldToken;
    uint64_t overlayState;
    uint64_t shieldState;
    dispatch_queue_t shieldQueue;
    HSUIOverlayNotifyHandler shieldHandler;
    void *shieldHandlerCtx;
} FakeOverlayBus;

static uint32_t fo_register(void *ctx, const char *topic, int *outToken, dispatch_queue_t queue,
                            HSUIOverlayNotifyHandler handler, void *handlerContext) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    int tok = ++bus->nextToken;
    if (outToken)
        *outToken = tok;
    if (topic && strstr(topic, "shield") != NULL) {
        bus->shieldToken = tok;
        bus->shieldQueue = queue;
        bus->shieldHandler = handler;
        bus->shieldHandlerCtx = handlerContext;
    }
    return 0;
}

static uint32_t fo_cancel(void *ctx, int token) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    if (token == bus->shieldToken) {
        bus->shieldToken = 0;
        bus->shieldHandler = NULL;
    }
    return 0;
}

static uint32_t fo_set_state(void *ctx, int token, uint64_t state) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    if (token == bus->shieldToken)
        bus->shieldState = state;
    else
        bus->overlayState = state;
    return 0;
}

static uint32_t fo_get_state(void *ctx, int token, uint64_t *outState) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    if (outState)
        *outState = (token == bus->shieldToken) ? bus->shieldState : bus->overlayState;
    return 0;
}

static uint32_t fo_post(void *ctx, const char *topic) {
    (void)ctx;
    (void)topic;
    return 0;
}

static pid_t fo_get_pid(void *ctx) {
    (void)ctx;
    return 9002;
}

static void fo_emit_shield(FakeOverlayBus *bus, bool locked) {
    bus->shieldState = locked ? 1u : 0u;
    if (bus->shieldHandler && bus->shieldQueue) {
        int tok = bus->shieldToken;
        HSUIOverlayNotifyHandler fn = bus->shieldHandler;
        void *hctx = bus->shieldHandlerCtx;
        dispatch_sync(bus->shieldQueue, ^{
            fn(tok, hctx);
        });
    }
}

static HSUIOverlayTransport make_overlay_transport(FakeOverlayBus *bus) {
    HSUIOverlayTransport tr;
    memset(&tr, 0, sizeof(tr));
    tr.context = bus;
    tr.registerDispatch = fo_register;
    tr.cancelToken = fo_cancel;
    tr.setState = fo_set_state;
    tr.getState = fo_get_state;
    tr.postTopic = fo_post;
    tr.getPid = fo_get_pid;
    return tr;
}

/* ---- Helpers ---- */

static bool rect_eq(HSUIRectPt a, HSUIRectPt b) {
    return fabs(a.x - b.x) < 1e-6 && fabs(a.y - b.y) < 1e-6 && fabs(a.width - b.width) < 1e-6 &&
           fabs(a.height - b.height) < 1e-6;
}

static bool rect_inside(HSUIRectPt r, double w, double h) {
    return r.width > 0.0 && r.height > 0.0 && r.x >= -0.001 && r.y >= -0.001 &&
           r.x + r.width <= w + 0.001 && r.y + r.height <= h + 0.001;
}

static bool rects_overlap(HSUIRectPt a, HSUIRectPt b) {
    return (a.x < b.x + b.width - 0.5) && (a.x + a.width > b.x + 0.5) &&
           (a.y < b.y + b.height - 0.5) && (a.y + a.height > b.y + 0.5);
}

static size_t count_non_empty_pixels(const FakeSurface *s) {
    if (!s || !s->pixels)
        return 0;
    size_t count = 0;
    for (int y = 0; y < s->height; y++) {
        const uint8_t *row = s->pixels + (size_t)y * s->bpr;
        for (int x = 0; x < s->width; x++) {
            if (row[x * 4 + 3] > 0)
                count++;
        }
    }
    return count;
}

static void sample_pixel_bgra(const FakeSurface *s, int px, int py, uint8_t out[4]) {
    assert(s != NULL && s->pixels != NULL);
    assert(px >= 0 && px < s->width && py >= 0 && py < s->height);
    const uint8_t *p = s->pixels + (size_t)py * s->bpr + (size_t)px * 4u;
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
    out[3] = p[3];
}

/* ---- Mock Clock Backend ---- */

typedef struct MockClockBackend {
    struct tm current;
    int openSettingsCalls;
} MockClockBackend;

static bool mock_clock_get_time(void *ctx, struct tm *outTm) {
    MockClockBackend *m = (MockClockBackend *)ctx;
    if (!outTm)
        return false;
    *outTm = m->current;
    return true;
}

static void mock_clock_open_settings(void *ctx) {
    MockClockBackend *m = (MockClockBackend *)ctx;
    m->openSettingsCalls++;
}

/* ---- Mock Appearance Backend ---- */

typedef struct MockAppearBackend {
    bool dark;
    uint32_t family;
    bool blur;
    int setDarkCalls;
    int setFamilyCalls;
    int setBlurCalls;
    int openSettingsCalls;
    SUIPopoverHost *host;
} MockAppearBackend;

static void mock_appear_get_state(void *ctx, bool *outDark, uint32_t *outFamily, bool *outBlur) {
    MockAppearBackend *m = (MockAppearBackend *)ctx;
    if (outDark)
        *outDark = m->dark;
    if (outFamily)
        *outFamily = m->family;
    if (outBlur)
        *outBlur = m->blur;
}

static void mock_appear_apply_theme(MockAppearBackend *m) {
    if (!m->host)
        return;
    HSUITheme t;
    CUIHarmonyAppearance app = m->dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
    if (HSUIThemeLoadFor((CUIHarmonyThemeFamily)m->family, app, CUIHarmonyAccentSage, m->blur,
                         false, &t)) {
        SUIPopoverHostApplyTheme(m->host, &t);
    }
}

static void mock_appear_set_dark(void *ctx, bool dark) {
    MockAppearBackend *m = (MockAppearBackend *)ctx;
    m->dark = dark;
    m->setDarkCalls++;
    mock_appear_apply_theme(m);
}

static void mock_appear_set_family(void *ctx, uint32_t family) {
    MockAppearBackend *m = (MockAppearBackend *)ctx;
    m->family = family;
    m->setFamilyCalls++;
    mock_appear_apply_theme(m);
}

static void mock_appear_set_blur(void *ctx, bool enabled) {
    MockAppearBackend *m = (MockAppearBackend *)ctx;
    m->blur = enabled;
    m->setBlurCalls++;
    mock_appear_apply_theme(m);
}

static void mock_appear_open_settings(void *ctx) {
    MockAppearBackend *m = (MockAppearBackend *)ctx;
    m->openSettingsCalls++;
}

/* ---- Dismiss Tracker ---- */

typedef struct DismissTracker {
    int count;
    uint32_t lastKind;
    HSUIOverlayDismissReason lastReason;
} DismissTracker;

static void on_popover_dismissed(uint32_t kind, HSUIOverlayDismissReason reason, void *ctx) {
    DismissTracker *d = (DismissTracker *)ctx;
    d->count++;
    d->lastKind = kind;
    d->lastReason = reason;
}

/* ---- Tests ---- */

static void test_clock_calendar_math(void) {
    /* Leap years */
    assert(SUIClockIsLeapYear(2000) == true);
    assert(SUIClockIsLeapYear(2024) == true);
    assert(SUIClockIsLeapYear(1900) == false);
    assert(SUIClockIsLeapYear(2025) == false);
    assert(SUIClockIsLeapYear(2026) == false);

    /* Days in month */
    assert(SUIClockDaysInMonth(2024, 2) == 29);
    assert(SUIClockDaysInMonth(2025, 2) == 28);
    assert(SUIClockDaysInMonth(2026, 4) == 30);
    assert(SUIClockDaysInMonth(2026, 12) == 31);
    assert(SUIClockDaysInMonth(2026, 0) == 30);
    assert(SUIClockDaysInMonth(2026, 13) == 30);

    /* First weekday of month (0=Sun..6=Sat) */
    assert(SUIClockFirstWeekdayOfMonth(2024, 2) == 4);  /* Thu Feb 1, 2024 */
    assert(SUIClockFirstWeekdayOfMonth(2025, 2) == 6);  /* Sat Feb 1, 2025 */
    assert(SUIClockFirstWeekdayOfMonth(2026, 3) == 0);  /* Sun Mar 1, 2026 */
    assert(SUIClockFirstWeekdayOfMonth(2026, 12) == 2); /* Tue Dec 1, 2026 */
    printf("[PASS] test_clock_calendar_math\n");
}

static void test_clock_popover_layout_render_and_interactions(void) {
    FakeWindowBackend fw;
    memset(&fw, 0, sizeof(fw));
    HSUISurfaceWindowOps wops = make_window_ops(&fw);

    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUIOverlayTransport tr = make_overlay_transport(&bus);

    HSUITheme theme;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentSage, false, false, &theme));

    dispatch_queue_t q = dispatch_queue_create("test.sui.clock", DISPATCH_QUEUE_SERIAL);
    DismissTracker dt;
    memset(&dt, 0, sizeof(dt));

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = q;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.shieldStateTopic = "org.edenos.skylight.shieldStateChanged";
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 28;
    hcfg.initialTheme = &theme;
    hcfg.onDismissed = on_popover_dismissed;
    hcfg.onDismissedCtx = &dt;

    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    MockClockBackend mclk;
    memset(&mclk, 0, sizeof(mclk));
    mclk.current.tm_year = 2024 - 1900; /* Leap year Feb 2024 */
    mclk.current.tm_mon = 1;            /* February (0-based) */
    mclk.current.tm_mday = 29;
    mclk.current.tm_wday = 4; /* Thursday */
    mclk.current.tm_hour = 14;
    mclk.current.tm_min = 35;
    mclk.current.tm_sec = 0;

    SUIClockBackendOps cbops = {
        .ctx = &mclk,
        .getCurrentTime = mock_clock_get_time,
        .openDateTimeSettings = mock_clock_open_settings,
    };
    SUIClockPopoverConfig ccfg = {.backend = &cbops};
    SUIClockPopover *pop = SUIClockPopoverCreate(&ccfg);
    assert(pop != NULL);

    SUIPopoverProvider prov = SUIClockPopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 4, &prov);

    assert(SUIPopoverHostOpen(host, 4, 1210));
    assert(SUIPopoverHostGetActiveKind(host) == 4);
    assert(fw.visible == 1);
    assert(fw.attached != NULL);
    assert(count_non_empty_pixels(fw.attached) > 5000);

    SUIClockCalendarInfo cal;
    assert(SUIClockPopoverGetCalendarInfo(pop, &cal));
    assert(cal.year == 2024 && cal.month == 2 && cal.today == 29);
    assert(cal.daysInMonth == 29 && cal.firstWeekday == 4 && cal.numRows == 5);

    SUIClockLayout lay;
    assert(SUIClockPopoverGetLastLayout(pop, &lay));
    assert(lay.valid);
    assert(lay.dayCount == 29);
    assert(lay.todayIndex == 28);
    assert(rect_eq(lay.settingsRowRectPt, lay.settingsHitRectPt));
    assert(rect_inside(lay.settingsHitRectPt, lay.widthPt, lay.totalHeightPt));
    for (int i = 0; i < lay.dayCount; i++) {
        assert(rect_inside(lay.dayCellsPt[i], lay.widthPt, lay.totalHeightPt));
        for (int j = i + 1; j < lay.dayCount; j++) {
            assert(!rects_overlap(lay.dayCellsPt[i], lay.dayCellsPt[j]));
        }
    }

    /* Verify today cell contains accent-colored pixels from its pill highlight. */
    HSUIRectPt todayCell = lay.dayCellsPt[lay.todayIndex];
    int x0 = (int)floor(todayCell.x * 2.0);
    int y0 = (int)floor(todayCell.y * 2.0);
    int x1 = (int)ceil((todayCell.x + todayCell.width) * 2.0);
    int y1 = (int)ceil((todayCell.y + todayCell.height) * 2.0);
    uint8_t expR = (uint8_t)lrint(theme.palette.accent.r * 255.0);
    uint8_t expG = (uint8_t)lrint(theme.palette.accent.g * 255.0);
    uint8_t expB = (uint8_t)lrint(theme.palette.accent.b * 255.0);
    int accentHits = 0;
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            uint8_t bgra[4] = {0};
            sample_pixel_bgra(fw.attached, px, py, bgra);
            if (bgra[3] >= 240 && abs((int)bgra[2] - (int)expR) <= 12 &&
                abs((int)bgra[1] - (int)expG) <= 12 && abs((int)bgra[0] - (int)expB) <= 12) {
                accentHits++;
            }
        }
    }
    assert(accentHits >= 100);

    /* Minute tick test */
    char t1[32], d1[64], tz1[32];
    SUIClockPopoverGetTimeStrings(pop, t1, sizeof(t1), d1, sizeof(d1), tz1, sizeof(tz1));
    assert(strcmp(t1, "2:35 PM") == 0);
    assert(SUIClockPopoverRefreshTime(pop, false) == false);

    mclk.current.tm_min = 36;
    int flushesBefore = fw.flushCount;
    assert(SUIClockPopoverRefreshTime(pop, false) == true);
    dispatch_sync(q, ^{
                  });
    SUIClockPopoverGetTimeStrings(pop, t1, sizeof(t1), d1, sizeof(d1), tz1, sizeof(tz1));
    assert(strcmp(t1, "2:36 PM") == 0);
    assert(fw.flushCount > flushesBefore);

    /* Clicking on a calendar day does NOT trigger Settings */
    int px = 0, py = 0, pw = 0, ph = 0;
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    double dayCenterX = (double)px + lay.dayCellsPt[0].x + lay.dayCellsPt[0].width * 0.5;
    double dayCenterY = (double)py + lay.dayCellsPt[0].y + lay.dayCellsPt[0].height * 0.5;
    assert(SUIPopoverHostHandlePointerDown(host, dayCenterX, dayCenterY));
    assert(SUIPopoverHostHandlePointerUp(host, dayCenterX, dayCenterY));
    assert(mclk.openSettingsCalls == 0);
    assert(SUIPopoverHostGetActiveKind(host) == 4);

    /* Clicking Settings row invokes openDateTimeSettings and closes popover */
    double setX = (double)px + lay.settingsHitRectPt.x + lay.settingsHitRectPt.width * 0.5;
    double setY = (double)py + lay.settingsHitRectPt.y + lay.settingsHitRectPt.height * 0.5;
    assert(SUIPopoverHostHandlePointerDown(host, setX, setY));
    (void)SUIPopoverHostHandlePointerUp(host, setX, setY);
    assert(mclk.openSettingsCalls == 1);
    assert(SUIPopoverHostGetActiveKind(host) == 0);

    /* Reopen and test keyboard navigation: Down focuses Settings, Return triggers it */
    assert(SUIPopoverHostOpen(host, 4, 1210));
    assert(SUIPopoverHostHandleKeyDown(host, 0x51, 0)); /* Down arrow */
    assert(SUIPopoverHostHandleKeyDown(host, 0x28, 0)); /* Return */
    assert(mclk.openSettingsCalls == 2);
    assert(SUIPopoverHostGetActiveKind(host) == 0);

    /* Reopen and test Esc dismissal */
    assert(SUIPopoverHostOpen(host, 4, 1210));
    assert(SUIPopoverHostHandleKeyDown(host, 0x29, 0)); /* Esc */
    assert(mclk.openSettingsCalls == 2);
    assert(SUIPopoverHostGetActiveKind(host) == 0);

    /* Render sweep at 1x, 1.5x, 2x across Dark/Classic */
    const double scales[3] = {1.0, 1.5, 2.0};
    for (int s = 0; s < 3; s++) {
        SUIPopoverHostSetDisplayMetrics(host, 1280, scales[s]);
        HSUITheme t;
        assert(HSUIThemeLoadFor(s % 2 == 0 ? CUIHarmonyThemeFamilyModern
                                           : CUIHarmonyThemeFamilyClassic,
                                s == 1 ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                                CUIHarmonyAccentSage, false, false, &t));
        SUIPopoverHostApplyTheme(host, &t);
        assert(SUIPopoverHostOpen(host, 4, 1210));
        assert(fw.attached != NULL);
        assert(count_non_empty_pixels(fw.attached) > 1000);
        SUIPopoverHostClose(host);
    }

    SUIPopoverHostDestroy(host);
    SUIClockPopoverDestroy(pop);
    dispatch_release(q);
    printf("[PASS] test_clock_popover_layout_render_and_interactions\n");
}

static void test_appearance_popover_controls_and_lock_suppression(void) {
    FakeWindowBackend fw;
    memset(&fw, 0, sizeof(fw));
    HSUISurfaceWindowOps wops = make_window_ops(&fw);

    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUIOverlayTransport tr = make_overlay_transport(&bus);

    HSUITheme theme;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentSage, false, false, &theme));

    dispatch_queue_t q = dispatch_queue_create("test.sui.appear", DISPATCH_QUEUE_SERIAL);
    DismissTracker dt;
    memset(&dt, 0, sizeof(dt));

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = q;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.shieldStateTopic = "org.edenos.skylight.shieldStateChanged";
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 28;
    hcfg.initialTheme = &theme;
    hcfg.onDismissed = on_popover_dismissed;
    hcfg.onDismissedCtx = &dt;

    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    MockAppearBackend ma;
    memset(&ma, 0, sizeof(ma));
    ma.dark = false;
    ma.family = CUIHarmonyThemeFamilyModern;
    ma.blur = false; /* Opt-in OFF by default */
    ma.host = host;

    SUIAppearanceBackendOps abops = {
        .ctx = &ma,
        .getState = mock_appear_get_state,
        .setDarkMode = mock_appear_set_dark,
        .setThemeFamily = mock_appear_set_family,
        .setBackdropBlur = mock_appear_set_blur,
        .openAppearanceSettings = mock_appear_open_settings,
    };
    SUIAppearancePopoverConfig acfg = {
        .backend = &abops,
        .initialDark = false,
        .initialFamily = CUIHarmonyThemeFamilyModern,
        .initialBlur = false,
    };
    SUIAppearancePopover *pop = SUIAppearancePopoverCreate(&acfg);
    assert(pop != NULL);
    assert(SUIAppearancePopoverIsDark(pop) == false);
    assert(SUIAppearancePopoverGetFamily(pop) == CUIHarmonyThemeFamilyModern);
    assert(SUIAppearancePopoverIsBackdropBlurEnabled(pop) == false);

    SUIPopoverProvider prov = SUIAppearancePopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 3, &prov);

    assert(SUIPopoverHostOpen(host, 3, 1146));
    assert(SUIPopoverHostGetActiveKind(host) == 3);
    assert(fw.attached != NULL);
    assert(count_non_empty_pixels(fw.attached) > 5000);

    SUIAppearanceLayout lay;
    assert(SUIAppearancePopoverGetLastLayout(pop, &lay));
    assert(lay.valid);
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_LIGHT], lay.modeCards[0]));
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_DARK], lay.modeCards[1]));
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_MODERN], lay.styleCards[0]));
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_CLASSIC], lay.styleCards[1]));
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_BLUR], lay.blurRowRectPt));
    assert(rect_eq(lay.targetRectsPt[SUI_APPEAR_TARGET_SETTINGS], lay.settingsRowRectPt));
    for (int i = 0; i < SUI_APPEAR_TARGET_COUNT; i++) {
        assert(rect_inside(lay.targetRectsPt[i], lay.widthPt, lay.totalHeightPt));
        for (int j = i + 1; j < SUI_APPEAR_TARGET_COUNT; j++) {
            assert(!rects_overlap(lay.targetRectsPt[i], lay.targetRectsPt[j]));
        }
    }

    int px = 0, py = 0, pw = 0, ph = 0;
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);

    /* Click Dark card */
    HSUIRectPt r = lay.targetRectsPt[SUI_APPEAR_TARGET_DARK];
    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(
        SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(ma.dark == true && ma.setDarkCalls == 1);
    assert(SUIAppearancePopoverIsDark(pop) == true);

    /* Click Classic card (Classic hides the Backdrop Blur row per #469) */
    r = lay.targetRectsPt[SUI_APPEAR_TARGET_CLASSIC];
    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(
        SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(ma.family == CUIHarmonyThemeFamilyClassic && ma.setFamilyCalls == 1);
    assert(SUIAppearancePopoverGetFamily(pop) == CUIHarmonyThemeFamilyClassic);

    /* Switch back to Modern so the Backdrop Blur row is visible and interactive */
    r = lay.targetRectsPt[SUI_APPEAR_TARGET_MODERN];
    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(
        SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(ma.family == CUIHarmonyThemeFamilyModern && ma.setFamilyCalls == 2);
    assert(SUIAppearancePopoverGetFamily(pop) == CUIHarmonyThemeFamilyModern);

    /* Click Backdrop Blur row -> turns ON, click again -> turns OFF */
    r = lay.targetRectsPt[SUI_APPEAR_TARGET_BLUR];
    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(
        SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(ma.blur == true && ma.setBlurCalls == 1);
    assert(SUIAppearancePopoverIsBackdropBlurEnabled(pop) == true);

    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(
        SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    assert(ma.blur == false && ma.setBlurCalls == 2);
    assert(SUIAppearancePopoverIsBackdropBlurEnabled(pop) == false);

    /* Keyboard navigation: focus is on BLUR(4); Down->SETTINGS(5), Down->LIGHT(0), Return->Light */
    assert(SUIPopoverHostHandleKeyDown(host, 0x51, 0)); /* Down -> target 5 (Settings) */
    assert(SUIPopoverHostHandleKeyDown(host, 0x51, 0)); /* Down -> wraps to target 0 (Light) */
    assert(SUIPopoverHostHandleKeyDown(host, 0x28, 0)); /* Return -> Light */
    assert(ma.dark == false && ma.setDarkCalls == 2);
    assert(SUIAppearancePopoverIsDark(pop) == false);

    /* External theme sync updates popover state */
    HSUITheme extTheme;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceDark,
                            CUIHarmonyAccentSage, false, false, &extTheme));
    SUIPopoverHostApplyTheme(host, &extTheme);
    assert(SUIAppearancePopoverIsDark(pop) == true);
    assert(SUIAppearancePopoverGetFamily(pop) == CUIHarmonyThemeFamilyModern);

    /* Lock screen while popover is open: dismisses and suppresses re-open until unlock */
    fo_emit_shield(&bus, true);
    assert(SUIPopoverHostIsLocked(host) == true);
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(dt.lastReason == HSUI_OVERLAY_DISMISS_LOCKED);
    assert(SUIPopoverHostOpen(host, 3, 1146) == false);

    /* Unlock restores opening */
    fo_emit_shield(&bus, false);
    assert(SUIPopoverHostIsLocked(host) == false);
    assert(SUIPopoverHostOpen(host, 3, 1146) == true);

    /* Click Settings row closes popover and opens Appearance Settings */
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    r = lay.targetRectsPt[SUI_APPEAR_TARGET_SETTINGS];
    assert(
        SUIPopoverHostHandlePointerDown(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5));
    (void)SUIPopoverHostHandlePointerUp(host, px + r.x + r.width * 0.5, py + r.y + r.height * 0.5);
    assert(ma.openSettingsCalls == 1);
    assert(SUIPopoverHostGetActiveKind(host) == 0);

    /* Startup while already locked suppresses opening immediately */
    SUIPopoverHostDestroy(host);
    bus.shieldState = 1u;
    host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);
    SUIPopoverHostRegister(host, 3, &prov);
    assert(SUIPopoverHostIsLocked(host) == true);
    assert(SUIPopoverHostOpen(host, 3, 1146) == false);

    SUIPopoverHostDestroy(host);
    SUIAppearancePopoverDestroy(pop);
    dispatch_release(q);
    printf("[PASS] test_appearance_popover_controls_and_lock_suppression\n");
}

static double pixel_luma(const uint8_t bgra[4]) {
    return 0.2126 * (double)bgra[2] + 0.7152 * (double)bgra[1] + 0.0722 * (double)bgra[0];
}

static void assert_bevel_raised_dark(const FakeSurface *s, HSUIRectPt rect, double scale,
                                     const char *label) {
    int x0 = (int)floor(rect.x * scale + 0.5);
    int y0 = (int)floor(rect.y * scale + 0.5);
    int x1 = (int)floor((rect.x + rect.width) * scale + 0.5);
    int y1 = (int)floor((rect.y + rect.height) * scale + 0.5);
    int midX = (x0 + x1) / 2;
    int insetPx = (int)ceil(1.0 * scale);
    if (insetPx < 1)
        insetPx = 1;
    int bevelPx = (int)floor(scale + 1e-6);
    if (bevelPx < 1)
        bevelPx = 1;

    int pyTop = y0 + insetPx;
    int pyFill = y0 + insetPx + bevelPx + 2;
    int pyBot = y1 - insetPx - 1;

    uint8_t topPx[4] = {0}, fillPx[4] = {0}, botPx[4] = {0};
    sample_pixel_bgra(s, midX, pyTop, topPx);
    sample_pixel_bgra(s, midX, pyFill, fillPx);
    sample_pixel_bgra(s, midX, pyBot, botPx);

    double topLum = pixel_luma(topPx);
    double fillLum = pixel_luma(fillPx);
    double botLum = pixel_luma(botPx);

    if (!(topLum > fillLum + 1.0 && botLum < fillLum - 1.0)) {
        fprintf(stderr,
                "FAIL [%s @ %.1fx]: expected raised Classic Dark bevel (top > fill > bot), got "
                "top=%.2f fill=%.2f bot=%.2f (topRGB=%u,%u,%u fillRGB=%u,%u,%u botRGB=%u,%u,%u)\n",
                label, scale, topLum, fillLum, botLum, topPx[2], topPx[1], topPx[0], fillPx[2],
                fillPx[1], fillPx[0], botPx[2], botPx[1], botPx[0]);
        assert(topLum > fillLum + 1.0);
        assert(botLum < fillLum - 1.0);
    }
}

static void assert_selected_tile_no_bevel(const FakeSurface *s, HSUIRectPt rect, double scale,
                                          const char *label) {
    int x0 = (int)floor(rect.x * scale + 0.5);
    int y0 = (int)floor(rect.y * scale + 0.5);
    int x1 = (int)floor((rect.x + rect.width) * scale + 0.5);
    int y1 = (int)floor((rect.y + rect.height) * scale + 0.5);
    int midX = (x0 + x1) / 2;
    int insetPx = (int)ceil(1.0 * scale);
    if (insetPx < 1)
        insetPx = 1;
    int bevelPx = (int)floor(scale + 1e-6);
    if (bevelPx < 1)
        bevelPx = 1;

    /* Innermost bevel rows (uncovered even by the 1.5pt active border stroke). */
    int pyTopInner = y0 + insetPx + bevelPx - 1;
    int pyFill = y0 + insetPx + bevelPx + 2;
    int pyBotInner = y1 - insetPx - bevelPx;

    uint8_t topPx[4] = {0}, fillPx[4] = {0}, botPx[4] = {0};
    sample_pixel_bgra(s, midX, pyTopInner, topPx);
    sample_pixel_bgra(s, midX, pyFill, fillPx);
    sample_pixel_bgra(s, midX, pyBotInner, botPx);

    int maxTopDiff = abs((int)topPx[0] - (int)fillPx[0]);
    if (abs((int)topPx[1] - (int)fillPx[1]) > maxTopDiff)
        maxTopDiff = abs((int)topPx[1] - (int)fillPx[1]);
    if (abs((int)topPx[2] - (int)fillPx[2]) > maxTopDiff)
        maxTopDiff = abs((int)topPx[2] - (int)fillPx[2]);

    int maxBotDiff = abs((int)botPx[0] - (int)fillPx[0]);
    if (abs((int)botPx[1] - (int)fillPx[1]) > maxBotDiff)
        maxBotDiff = abs((int)botPx[1] - (int)fillPx[1]);
    if (abs((int)botPx[2] - (int)fillPx[2]) > maxBotDiff)
        maxBotDiff = abs((int)botPx[2] - (int)fillPx[2]);

    if (maxTopDiff > 1 || maxBotDiff > 1) {
        fprintf(stderr,
                "FAIL [%s @ %.1fx]: stray bevel line inside selected tile (topDiff=%d botDiff=%d, "
                "topRGB=%u,%u,%u fillRGB=%u,%u,%u botRGB=%u,%u,%u)\n",
                label, scale, maxTopDiff, maxBotDiff, topPx[2], topPx[1], topPx[0], fillPx[2],
                fillPx[1], fillPx[0], botPx[2], botPx[1], botPx[0]);
        assert(maxTopDiff <= 1);
        assert(maxBotDiff <= 1);
    }
}

static void test_clock_and_appearance_classic_dark_bevel_and_selected_tiles(void) {
    FakeWindowBackend fw;
    memset(&fw, 0, sizeof(fw));
    HSUISurfaceWindowOps wops = make_window_ops(&fw);

    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUIOverlayTransport tr = make_overlay_transport(&bus);

    HSUITheme classicDark;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyClassic, CUIHarmonyAppearanceDark,
                            CUIHarmonyAccentSage, false, false, &classicDark));
    assert(classicDark.metrics.bevelStrength > 0.0 && classicDark.dark);

    HSUITheme classicLight;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyClassic, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentSage, false, false, &classicLight));
    assert(classicLight.metrics.bevelStrength > 0.0 && !classicLight.dark);

    dispatch_queue_t q = dispatch_queue_create("test.sui.classic_bevel", DISPATCH_QUEUE_SERIAL);
    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = q;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.shieldStateTopic = "org.edenos.skylight.shieldStateChanged";
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 28;
    hcfg.initialTheme = &classicDark;

    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    MockClockBackend mclk;
    memset(&mclk, 0, sizeof(mclk));
    mclk.current.tm_year = 2026 - 1900;
    mclk.current.tm_mon = 11;
    mclk.current.tm_mday = 26;
    mclk.current.tm_wday = 6;
    mclk.current.tm_hour = 10;
    mclk.current.tm_min = 15;
    SUIClockBackendOps cbops = {
        .ctx = &mclk,
        .getCurrentTime = mock_clock_get_time,
        .openDateTimeSettings = mock_clock_open_settings,
    };
    SUIClockPopoverConfig ccfg = {.backend = &cbops};
    SUIClockPopover *clkPop = SUIClockPopoverCreate(&ccfg);
    assert(clkPop != NULL);
    SUIPopoverProvider clkProv = SUIClockPopoverMakeProvider(clkPop);
    SUIPopoverHostRegister(host, 4, &clkProv);

    MockAppearBackend ma;
    memset(&ma, 0, sizeof(ma));
    ma.dark = true;
    ma.family = CUIHarmonyThemeFamilyClassic;
    ma.blur = false;
    ma.host = host;
    SUIAppearanceBackendOps abops = {
        .ctx = &ma,
        .getState = mock_appear_get_state,
        .setDarkMode = mock_appear_set_dark,
        .setThemeFamily = mock_appear_set_family,
        .setBackdropBlur = mock_appear_set_blur,
        .openAppearanceSettings = mock_appear_open_settings,
    };
    SUIAppearancePopoverConfig acfg = {
        .backend = &abops,
        .initialDark = true,
        .initialFamily = CUIHarmonyThemeFamilyClassic,
        .initialBlur = false,
    };
    SUIAppearancePopover *appPop = SUIAppearancePopoverCreate(&acfg);
    assert(appPop != NULL);
    SUIPopoverProvider appProv = SUIAppearancePopoverMakeProvider(appPop);
    SUIPopoverHostRegister(host, 3, &appProv);

    const double scales[3] = {1.0, 1.5, 2.0};
    for (int i = 0; i < 3; i++) {
        double sc = scales[i];
        SUIPopoverHostSetDisplayMetrics(host, 1280, sc);

        /* 1. Classic Dark: Clock container bevel must be lighter on top, darker on bottom. */
        SUIPopoverHostApplyTheme(host, &classicDark);
        assert(SUIPopoverHostOpen(host, 4, 1210));
        assert(fw.attached != NULL);
        SUIClockLayout clkLay;
        assert(SUIClockPopoverGetLastLayout(clkPop, &clkLay));
        assert_bevel_raised_dark(fw.attached,
                                 HSUIRectMake(0.0, 0.0, clkLay.widthPt, clkLay.totalHeightPt), sc,
                                 "Clock container Classic Dark");
        SUIPopoverHostClose(host);

        /* 2. Classic Dark: Appearance container + unselected tiles raised, selected tiles clean. */
        ma.dark = true;
        ma.family = CUIHarmonyThemeFamilyClassic;
        SUIPopoverHostApplyTheme(host, &classicDark);
        assert(SUIPopoverHostOpen(host, 3, 1146));
        assert(fw.attached != NULL);
        SUIAppearanceLayout appLay;
        assert(SUIAppearancePopoverGetLastLayout(appPop, &appLay));
        assert_bevel_raised_dark(fw.attached,
                                 HSUIRectMake(0.0, 0.0, appLay.widthPt, appLay.totalHeightPt), sc,
                                 "Appearance container Classic Dark");
        assert_bevel_raised_dark(fw.attached, appLay.modeCards[0], sc,
                                 "Appearance Light card (unselected) Classic Dark");
        assert_bevel_raised_dark(fw.attached, appLay.styleCards[0], sc,
                                 "Appearance Modern card (unselected) Classic Dark");
        assert_selected_tile_no_bevel(fw.attached, appLay.modeCards[1], sc,
                                      "Appearance Dark card (selected) Classic Dark");
        assert_selected_tile_no_bevel(fw.attached, appLay.styleCards[1], sc,
                                      "Appearance Classic card (selected) Classic Dark");
        SUIPopoverHostClose(host);

        /* 3. Classic Light: selected (accent-filled) tiles must have no stray bevel line. */
        ma.dark = false;
        ma.family = CUIHarmonyThemeFamilyClassic;
        SUIPopoverHostApplyTheme(host, &classicLight);
        assert(SUIPopoverHostOpen(host, 3, 1146));
        assert(fw.attached != NULL);
        assert(SUIAppearancePopoverGetLastLayout(appPop, &appLay));
        assert_selected_tile_no_bevel(fw.attached, appLay.modeCards[0], sc,
                                      "Appearance Light card (selected) Classic Light");
        assert_selected_tile_no_bevel(fw.attached, appLay.styleCards[1], sc,
                                      "Appearance Classic card (selected) Classic Light");
        SUIPopoverHostClose(host);
    }

    SUIPopoverHostDestroy(host);
    SUIClockPopoverDestroy(clkPop);
    SUIAppearancePopoverDestroy(appPop);
    dispatch_release(q);
    printf("[PASS] test_clock_and_appearance_classic_dark_bevel_and_selected_tiles\n");
}

static void test_saved_dark_startup_pushes_to_skylight(void) {
    g_sui.cid = 1;
    g_sui.carender = MACH_PORT_NULL;
    g_sui.dark_mode = 0;
    g_sui.last_sls_dark = -1;
    g_sui.harmony_family = CUIHarmonyThemeFamilyModern;
    g_sui.harmony_accent = CUIHarmonyAccentTeal;
    g_sui.harmony_blur = 0;

    g_test_saved_dark = 1;
    g_test_sls_set_calls = 0;
    g_test_sls_last_dark = -1;
    g_test_sls_last_cid = 0;
    int dark = -1;
    uint32_t fam = 99, acc = 99, blur = 99;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    assert(dark == 1);
    assert(fam == CUIHarmonyThemeFamilyModern && acc == CUIHarmonyAccentTeal && blur == 0);
    assert(g_test_sls_set_calls == 1 && g_test_sls_last_dark == 1 && g_test_sls_last_cid == 1);

    g_test_saved_dark = 0;
    g_sui.dark_mode = 1;
    g_test_sls_set_calls = 0;
    g_test_sls_last_dark = -1;
    g_test_sls_last_cid = 0;
    dark = -1;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    assert(dark == 0);
    assert(g_test_sls_set_calls == 1 && g_test_sls_last_dark == 0 && g_test_sls_last_cid == 1);
    printf("[PASS] test_saved_dark_startup_pushes_to_skylight\n");
}

int main(void) {
    test_clock_calendar_math();
    test_clock_popover_layout_render_and_interactions();
    test_appearance_popover_controls_and_lock_suppression();
    test_clock_and_appearance_classic_dark_bevel_and_selected_tiles();
    test_saved_dark_startup_pushes_to_skylight();
    printf("ALL sui_clock_appearance_test PASSED\n");
    return 0;
}
