/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "Popups/SUIPopoverHost.h"
#include "Popups/SUIWiFiPopover.h"

#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* ---- Fake HSUISurfaceWindow backend (captures rendered BGRA pixels) ---- */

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

static bool fw_create_surface(void *ctx, int32_t wPx, int32_t hPx, void **outSurface,
                              size_t *outBpr) {
    (void)ctx;
    FakeSurface *s = (FakeSurface *)calloc(1, sizeof(FakeSurface));
    assert(s != NULL);
    s->width = wPx;
    s->height = hPx;
    s->bpr = (size_t)wPx * 4u;
    s->pixels = (uint8_t *)calloc((size_t)hPx, s->bpr);
    assert(s->pixels != NULL);
    if (outSurface)
        *outSurface = s;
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

static HSUISurfaceWindowOps make_fake_window_ops(FakeWindowBackend *b) {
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

/* ---- Fake Overlay Transport ---- */

typedef struct FakeOverlayBus {
    int nextToken;
    uint64_t state;
} FakeOverlayBus;

static uint32_t fo_register(void *ctx, const char *topic, int *outToken, dispatch_queue_t queue,
                            HSUIOverlayNotifyHandler handler, void *handlerContext) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    (void)topic;
    (void)queue;
    (void)handler;
    (void)handlerContext;
    if (outToken)
        *outToken = ++bus->nextToken;
    return 0;
}

static uint32_t fo_cancel(void *ctx, int token) {
    (void)ctx;
    (void)token;
    return 0;
}

static uint32_t fo_set_state(void *ctx, int token, uint64_t state) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    (void)token;
    bus->state = state;
    return 0;
}

static uint32_t fo_get_state(void *ctx, int token, uint64_t *outState) {
    FakeOverlayBus *bus = (FakeOverlayBus *)ctx;
    (void)token;
    if (outState)
        *outState = bus->state;
    return 0;
}

static uint32_t fo_post(void *ctx, const char *topic) {
    (void)ctx;
    (void)topic;
    return 0;
}

static pid_t fo_get_pid(void *ctx) {
    (void)ctx;
    return 9001;
}

static HSUIOverlayTransport make_fake_transport(FakeOverlayBus *bus) {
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

/* ---- Spy Allocator for Secure TextField Zero-Wipe Verification ---- */

typedef struct WipeAllocRecord {
    void *ptr;
    size_t size;
} WipeAllocRecord;

typedef struct WipeSpyAllocator {
    pthread_mutex_t mu;
    WipeAllocRecord active[64];
    int activeCount;
    int allocCalls;
    int freeCalls;
    int nonZeroFrees;
} WipeSpyAllocator;

static void *spy_alloc(void *ctx, size_t size) {
    WipeSpyAllocator *s = (WipeSpyAllocator *)ctx;
    void *p = calloc(1, size);
    assert(p != NULL);
    pthread_mutex_lock(&s->mu);
    s->allocCalls++;
    assert(s->activeCount < 64);
    s->active[s->activeCount].ptr = p;
    s->active[s->activeCount].size = size;
    s->activeCount++;
    pthread_mutex_unlock(&s->mu);
    return p;
}

static void spy_free(void *ctx, void *ptr, size_t size) {
    WipeSpyAllocator *s = (WipeSpyAllocator *)ctx;
    if (!ptr)
        return;
    pthread_mutex_lock(&s->mu);
    s->freeCalls++;
    size_t checkSz = size;
    for (int i = 0; i < s->activeCount; i++) {
        if (s->active[i].ptr == ptr) {
            if (checkSz == 0)
                checkSz = s->active[i].size;
            s->active[i] = s->active[s->activeCount - 1];
            s->activeCount--;
            break;
        }
    }
    const unsigned char *bytes = (const unsigned char *)ptr;
    for (size_t i = 0; i < checkSz; i++) {
        if (bytes[i] != 0) {
            s->nonZeroFrees++;
            break;
        }
    }
    pthread_mutex_unlock(&s->mu);
    free(ptr);
}

/* ---- Fake Wi-Fi / CoreWLAN Backend ---- */

typedef struct FakeWiFiBackend {
    pthread_mutex_t mu;
    pthread_t uiThread;
    bool calledOnUiThread;

    SUIWiFiSnapshot snapshot;
    SUIWiFiNetworkEntry rawNetworks[16];
    size_t rawNetworkCount;

    char expectedPassword[64];
    bool failOpenJoin;
    char openJoinError[96];
    char lastJoinedSsid[64];
    char lastJoinedPass[64];
    bool lastJoinedHadPassword;

    int queryCalls;
    int scanCalls;
    int setPowerCalls;
    int associateCalls;
    int disassociateCalls;
    int openSettingsCalls;
    int stateChangedCalls;
} FakeWiFiBackend;

static void fake_wifi_assert_bg(FakeWiFiBackend *b) {
    if (pthread_equal(pthread_self(), b->uiThread)) {
        b->calledOnUiThread = true;
    }
}

static bool fake_wifi_query(void *ctx, SUIWiFiSnapshot *outSnap) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    pthread_mutex_lock(&b->mu);
    fake_wifi_assert_bg(b);
    b->queryCalls++;
    if (outSnap)
        *outSnap = b->snapshot;
    pthread_mutex_unlock(&b->mu);
    return true;
}

static size_t fake_wifi_scan(void *ctx, SUIWiFiNetworkEntry *outNets, size_t maxNets) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    pthread_mutex_lock(&b->mu);
    fake_wifi_assert_bg(b);
    b->scanCalls++;
    size_t n = b->rawNetworkCount;
    if (n > maxNets)
        n = maxNets;
    for (size_t i = 0; i < n; i++)
        outNets[i] = b->rawNetworks[i];
    pthread_mutex_unlock(&b->mu);
    return n;
}

static bool fake_wifi_set_power(void *ctx, bool powerOn) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    pthread_mutex_lock(&b->mu);
    fake_wifi_assert_bg(b);
    b->setPowerCalls++;
    b->snapshot.powerOn = powerOn;
    if (!powerOn) {
        b->snapshot.connected = false;
        b->snapshot.connectedSsid[0] = '\0';
        b->snapshot.wifiIpv4[0] = '\0';
    }
    pthread_mutex_unlock(&b->mu);
    return true;
}

static bool fake_wifi_associate(void *ctx, const char *ssid, const char *bssid,
                                const char *password, char *outErrBuf, size_t errBufSz) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    (void)bssid;
    pthread_mutex_lock(&b->mu);
    fake_wifi_assert_bg(b);
    b->associateCalls++;
    snprintf(b->lastJoinedSsid, sizeof(b->lastJoinedSsid), "%s", ssid ? ssid : "");
    b->lastJoinedHadPassword = (password != NULL && password[0] != '\0');
    snprintf(b->lastJoinedPass, sizeof(b->lastJoinedPass), "%s", password ? password : "");

    bool secured = false;
    int rssi = -55;
    for (size_t i = 0; i < b->rawNetworkCount; i++) {
        if (ssid && strcmp(b->rawNetworks[i].ssid, ssid) == 0) {
            secured = b->rawNetworks[i].secured;
            rssi = b->rawNetworks[i].rssi;
            break;
        }
    }
    bool ok = true;
    if (secured) {
        if (!password || strcmp(password, b->expectedPassword) != 0) {
            ok = false;
            if (outErrBuf && errBufSz > 0)
                snprintf(outErrBuf, errBufSz, "Incorrect password");
        }
    } else if (b->failOpenJoin) {
        ok = false;
        if (outErrBuf && errBufSz > 0)
            snprintf(outErrBuf, errBufSz, "%s", b->openJoinError);
    }
    if (ok) {
        b->snapshot.powerOn = true;
        b->snapshot.connected = true;
        snprintf(b->snapshot.connectedSsid, sizeof(b->snapshot.connectedSsid), "%s",
                 ssid ? ssid : "");
        b->snapshot.connectedRssi = rssi;
        b->snapshot.connectedSecured = secured;
        snprintf(b->snapshot.wifiIpv4, sizeof(b->snapshot.wifiIpv4), "192.168.1.42");
    }
    pthread_mutex_unlock(&b->mu);
    return ok;
}

static bool fake_wifi_disassociate(void *ctx) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    pthread_mutex_lock(&b->mu);
    fake_wifi_assert_bg(b);
    b->disassociateCalls++;
    b->snapshot.connected = false;
    b->snapshot.connectedSsid[0] = '\0';
    b->snapshot.wifiIpv4[0] = '\0';
    pthread_mutex_unlock(&b->mu);
    return true;
}

static void fake_wifi_open_settings(void *ctx) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    pthread_mutex_lock(&b->mu);
    b->openSettingsCalls++;
    pthread_mutex_unlock(&b->mu);
}

static void fake_wifi_on_state_changed(void *ctx, const SUIWiFiSnapshot *snap) {
    FakeWiFiBackend *b = (FakeWiFiBackend *)ctx;
    (void)snap;
    pthread_mutex_lock(&b->mu);
    b->stateChangedCalls++;
    pthread_mutex_unlock(&b->mu);
}

static SUIWiFiBackendOps make_fake_wifi_ops(FakeWiFiBackend *b) {
    SUIWiFiBackendOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.ctx = b;
    ops.querySnapshot = fake_wifi_query;
    ops.scanNetworks = fake_wifi_scan;
    ops.setPower = fake_wifi_set_power;
    ops.associate = fake_wifi_associate;
    ops.disassociate = fake_wifi_disassociate;
    ops.openWiFiSettings = fake_wifi_open_settings;
    ops.onStateChanged = fake_wifi_on_state_changed;
    return ops;
}

/* Count distinct pixel luma values in a logical-pt box inside FakeSurface to confirm
 * real text/controls were drawn (mirrors gui_probes.py WIFI_LABELS check). */
static int count_distinct_luma_in_pt_box(const FakeSurface *surf, double scale, int x0, int y0,
                                         int x1, int y1) {
    assert(surf != NULL && surf->pixels != NULL);
    int px0 = (int)floor(x0 * scale);
    int py0 = (int)floor(y0 * scale);
    int px1 = (int)ceil(x1 * scale);
    int py1 = (int)ceil(y1 * scale);
    if (px0 < 0)
        px0 = 0;
    if (py0 < 0)
        py0 = 0;
    if (px1 > surf->width)
        px1 = surf->width;
    if (py1 > surf->height)
        py1 = surf->height;
    assert(px1 > px0 && py1 > py0);

    bool seen[256];
    memset(seen, 0, sizeof(seen));
    int distinct = 0;
    for (int y = py0; y < py1; y++) {
        const uint8_t *row = surf->pixels + (size_t)y * surf->bpr;
        for (int x = px0; x < px1; x++) {
            uint8_t b = row[x * 4 + 0];
            uint8_t g = row[x * 4 + 1];
            uint8_t r = row[x * 4 + 2];
            uint8_t luma = (uint8_t)((r * 30u + g * 59u + b * 11u) / 100u);
            if (!seen[luma]) {
                seen[luma] = true;
                distinct++;
            }
        }
    }
    return distinct;
}

static bool find_item_rect(const HSUILayoutResult *layout, int32_t itemId, HSUIRectPt *outRect) {
    if (!layout || !outRect)
        return false;
    for (size_t i = 0; i < layout->itemCount; i++) {
        if (layout->items[i].itemId == itemId) {
            *outRect = layout->items[i].hitRectPt;
            return true;
        }
    }
    return false;
}

static bool find_item_frame(const HSUILayoutResult *layout, int32_t itemId, HSUIRectPt *outRect) {
    if (!layout || !outRect)
        return false;
    for (size_t i = 0; i < layout->itemCount; i++) {
        if (layout->items[i].itemId == itemId) {
            *outRect = layout->items[i].framePt;
            return true;
        }
    }
    return false;
}

static void click_item(SUIPopoverHost *host, const HSUILayoutResult *layout, int32_t itemId) {
    HSUIRectPt r;
    assert(find_item_rect(layout, itemId, &r));
    int popX = 0, popY = 0, popW = 0, popH = 0;
    SUIPopoverHostGetRectPt(host, &popX, &popY, &popW, &popH);
    double sx = (double)popX + r.x + r.width * 0.5;
    double sy = (double)popY + r.y + r.height * 0.5;
    assert(SUIPopoverHostHandlePointerDown(host, sx, sy));
    assert(SUIPopoverHostHandlePointerUp(host, sx, sy));
}

/* ==========================================================================
 * Test 1: Zero synchronous RPC/scan on UI thread + dedup & RSSI sorting
 * ========================================================================== */
static void test_async_scan_dedup_and_sort(const HSUITheme *theme) {
    FakeWindowBackend fwb;
    memset(&fwb, 0, sizeof(fwb));
    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUISurfaceWindowOps wops = make_fake_window_ops(&fwb);
    HSUIOverlayTransport tr = make_fake_transport(&bus);

    dispatch_queue_t uiQ = dispatch_queue_create("test.wifi.ui.1", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_t scanQ = dispatch_queue_create("test.wifi.scan.1", DISPATCH_QUEUE_SERIAL);
    dispatch_suspend(scanQ);

    FakeWiFiBackend fwifi;
    memset(&fwifi, 0, sizeof(fwifi));
    pthread_mutex_init(&fwifi.mu, NULL);
    fwifi.uiThread = pthread_self();
    fwifi.snapshot.hasHardware = true;
    fwifi.snapshot.powerOn = true;
    fwifi.snapshot.connected = true;
    snprintf(fwifi.snapshot.connectedSsid, sizeof(fwifi.snapshot.connectedSsid), "HomeNet");
    fwifi.snapshot.connectedRssi = -48;
    fwifi.snapshot.connectedSecured = true;
    snprintf(fwifi.snapshot.wifiIpv4, sizeof(fwifi.snapshot.wifiIpv4), "10.0.0.15");
    fwifi.snapshot.ethernet.active = true;
    snprintf(fwifi.snapshot.ethernet.ifName, sizeof(fwifi.snapshot.ethernet.ifName), "en0");
    snprintf(fwifi.snapshot.ethernet.ipv4, sizeof(fwifi.snapshot.ethernet.ipv4), "10.0.2.15");
    snprintf(fwifi.snapshot.ethernet.dns, sizeof(fwifi.snapshot.ethernet.dns), "10.0.2.3");

    /* Unsorted + duplicate SSIDs + connected SSID that must be filtered out. */
    SUIWiFiNetworkEntry raw[] = {
        {"HomeNet", "00:11:22:33:44:01", -48, 2, true, true},
        {"CafeGuest", "00:11:22:33:44:02", -75, 0, false, false},
        {"Office5G", "00:11:22:33:44:03", -62, 2, true, false},
        {"CafeGuest", "00:11:22:33:44:04", -52, 0, false, false}, /* stronger dup */
        {"LabMesh", "00:11:22:33:44:05", -44, 2, true, false},
    };
    fwifi.rawNetworkCount = sizeof(raw) / sizeof(raw[0]);
    memcpy(fwifi.rawNetworks, raw, sizeof(raw));

    SUIWiFiBackendOps beOps = make_fake_wifi_ops(&fwifi);
    SUIWiFiPopoverConfig wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    wcfg.backend = &beOps;
    wcfg.scanQueue = scanQ;
    SUIWiFiPopover *pop = SUIWiFiPopoverCreate(&wcfg);
    assert(pop != NULL);

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = uiQ;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 26;
    hcfg.initialTheme = theme;
    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    SUIPopoverProvider prov = SUIWiFiPopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 2u, &prov);

    /* Opening while scanQ is suspended MUST return immediately with 0 backend calls. */
    assert(SUIPopoverHostOpen(host, 2u, 1114));
    assert(fwifi.queryCalls == 0);
    assert(fwifi.scanCalls == 0);
    assert(!fwifi.calledOnUiThread);
    assert(SUIWiFiPopoverIsScanning(pop));

    /* Release scanQ and drain async work. */
    dispatch_resume(scanQ);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    assert(!fwifi.calledOnUiThread);
    assert(fwifi.queryCalls >= 1);
    assert(fwifi.scanCalls == 1);
    assert(!SUIWiFiPopoverIsScanning(pop));
    assert(SUIWiFiPopoverGetNetworkCount(pop) == 3u);

    SUIWiFiNetworkEntry e0, e1, e2;
    assert(SUIWiFiPopoverGetNetwork(pop, 0, &e0));
    assert(SUIWiFiPopoverGetNetwork(pop, 1, &e1));
    assert(SUIWiFiPopoverGetNetwork(pop, 2, &e2));
    /* Sorted descending by RSSI, deduped keeping stronger -52 for CafeGuest, HomeNet omitted. */
    assert(strcmp(e0.ssid, "LabMesh") == 0 && e0.rssi == -44);
    assert(strcmp(e1.ssid, "CafeGuest") == 0 && e1.rssi == -52 && !e1.secured);
    assert(strcmp(e2.ssid, "Office5G") == 0 && e2.rssi == -62 && e2.secured);

    SUIPopoverHostClose(host);
    SUIPopoverHostDestroy(host);
    SUIWiFiPopoverDestroy(pop);
    pthread_mutex_destroy(&fwifi.mu);
    dispatch_release(scanQ);
    dispatch_release(uiQ);
    printf("PASS: test_async_scan_dedup_and_sort\n");
}

/* ==========================================================================
 * Test 2: Rendered pixels in all 3 WIFI_LABELS boxes (1x & 2x, all 3 states)
 * ========================================================================== */
static void test_rendered_wifi_labels_boxes(const HSUITheme *theme) {
    /* Exact local boxes from gui_probes.py WIFI_LABELS minus pop origin (982, 30):
     * Box 1: (18, 14, 138, 32)
     * Box 2: (18, 60, 238, 84)
     * Box 3: (18, 130, 238, 160) */
    const double scales[2] = {1.0, 2.0};
    for (int sIdx = 0; sIdx < 2; sIdx++) {
        double scale = scales[sIdx];
        for (int stateCase = 0; stateCase < 3; stateCase++) {
            FakeWindowBackend fwb;
            memset(&fwb, 0, sizeof(fwb));
            FakeOverlayBus bus;
            memset(&bus, 0, sizeof(bus));
            HSUISurfaceWindowOps wops = make_fake_window_ops(&fwb);
            HSUIOverlayTransport tr = make_fake_transport(&bus);
            dispatch_queue_t uiQ = dispatch_queue_create("test.wifi.ui.2", DISPATCH_QUEUE_SERIAL);

            FakeWiFiBackend fwifi;
            memset(&fwifi, 0, sizeof(fwifi));
            pthread_mutex_init(&fwifi.mu, NULL);
            fwifi.uiThread = pthread_self();
            fwifi.snapshot.ethernet.active = true;
            snprintf(fwifi.snapshot.ethernet.ifName, sizeof(fwifi.snapshot.ethernet.ifName), "en0");
            snprintf(fwifi.snapshot.ethernet.ipv4, sizeof(fwifi.snapshot.ethernet.ipv4),
                     "10.0.2.15");
            snprintf(fwifi.snapshot.ethernet.dns, sizeof(fwifi.snapshot.ethernet.dns), "10.0.2.3");

            if (stateCase == 0) {
                /* Case 0: No Wi-Fi hardware (QEMU Ethernet-only VM!) */
                fwifi.snapshot.hasHardware = false;
                fwifi.snapshot.powerOn = false;
            } else if (stateCase == 1) {
                /* Case 1: Wi-Fi hardware present, power OFF */
                fwifi.snapshot.hasHardware = true;
                fwifi.snapshot.powerOn = false;
            } else {
                /* Case 2: Wi-Fi ON, connected + nearby networks */
                fwifi.snapshot.hasHardware = true;
                fwifi.snapshot.powerOn = true;
                fwifi.snapshot.connected = true;
                snprintf(fwifi.snapshot.connectedSsid, sizeof(fwifi.snapshot.connectedSsid),
                         "EdenCorp");
                fwifi.snapshot.connectedRssi = -50;
                fwifi.snapshot.connectedSecured = true;
                snprintf(fwifi.snapshot.wifiIpv4, sizeof(fwifi.snapshot.wifiIpv4), "192.168.1.9");
                SUIWiFiNetworkEntry raw[] = {
                    {"Neighbor5G", "aa:bb:cc:dd:ee:01", -60, 2, true, false},
                };
                fwifi.rawNetworkCount = 1;
                fwifi.rawNetworks[0] = raw[0];
            }

            SUIWiFiBackendOps beOps = make_fake_wifi_ops(&fwifi);
            SUIWiFiPopoverConfig wcfg;
            memset(&wcfg, 0, sizeof(wcfg));
            wcfg.backend = &beOps;
            wcfg.initialSnapshot = &fwifi.snapshot;
            SUIWiFiPopover *pop = SUIWiFiPopoverCreate(&wcfg);
            assert(pop != NULL);

            SUIPopoverHostConfig hcfg;
            memset(&hcfg, 0, sizeof(hcfg));
            hcfg.callbackQueue = uiQ;
            hcfg.windowOps = &wops;
            hcfg.overlayTrans = &tr;
            hcfg.backingScale = scale;
            hcfg.displayWidthPt = 1280;
            hcfg.menubarHeightPt = 26;
            hcfg.initialTheme = theme;
            SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
            assert(host != NULL);

            SUIPopoverProvider prov = SUIWiFiPopoverMakeProvider(pop);
            SUIPopoverHostRegister(host, 2u, &prov);
            assert(SUIPopoverHostOpen(host, 2u, 1114));
            SUIWiFiPopoverDrainAsyncWork(pop);
            dispatch_sync(uiQ, ^{
                          });
            assert(SUIPopoverHostRedraw(host));

            int d1 = count_distinct_luma_in_pt_box(fwb.attached, scale, 18, 14, 138, 32);
            int d2 = count_distinct_luma_in_pt_box(fwb.attached, scale, 18, 60, 238, 84);
            int d3 = count_distinct_luma_in_pt_box(fwb.attached, scale, 18, 130, 238, 160);
            assert(d1 >= 4);
            assert(d2 >= 4);
            assert(d3 >= 4);

            /* Verify Ethernet section is separated from Wi-Fi section. */
            HSUILayoutResult lay;
            assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
            HSUIRectPt ethHdr, ethInfo;
            assert(find_item_rect(&lay, SUI_WIFI_ITEM_ETHERNET_HEADER, &ethHdr));
            assert(find_item_rect(&lay, SUI_WIFI_ITEM_ETHERNET_INFO, &ethInfo));
            assert(ethInfo.y >= ethHdr.y + ethHdr.height);

            SUIPopoverHostClose(host);
            SUIPopoverHostDestroy(host);
            SUIWiFiPopoverDestroy(pop);
            pthread_mutex_destroy(&fwifi.mu);
            dispatch_release(uiQ);
        }
    }
    printf("PASS: test_rendered_wifi_labels_boxes\n");
}

/* ==========================================================================
 * Test 3: Power toggle + Open & Secured join + Password zero-wipe
 * ========================================================================== */
static void test_power_join_and_password_zero_wipe(const HSUITheme *theme) {
    FakeWindowBackend fwb;
    memset(&fwb, 0, sizeof(fwb));
    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUISurfaceWindowOps wops = make_fake_window_ops(&fwb);
    HSUIOverlayTransport tr = make_fake_transport(&bus);
    dispatch_queue_t uiQ = dispatch_queue_create("test.wifi.ui.3", DISPATCH_QUEUE_SERIAL);

    WipeSpyAllocator spy;
    memset(&spy, 0, sizeof(spy));
    pthread_mutex_init(&spy.mu, NULL);
    HSUITextFieldAllocator alloc;
    alloc.ctx = &spy;
    alloc.allocFn = spy_alloc;
    alloc.freeFn = spy_free;

    FakeWiFiBackend fwifi;
    memset(&fwifi, 0, sizeof(fwifi));
    pthread_mutex_init(&fwifi.mu, NULL);
    fwifi.uiThread = pthread_self();
    fwifi.snapshot.hasHardware = true;
    fwifi.snapshot.powerOn = true;
    snprintf(fwifi.expectedPassword, sizeof(fwifi.expectedPassword), "SuperSecretPassphrase99!");
    SUIWiFiNetworkEntry raw[] = {
        {"OpenLobby", "11:22:33:44:55:01", -50, 0, false, false},
        {"SecureVault", "11:22:33:44:55:02", -58, 2, true, false},
    };
    fwifi.rawNetworkCount = 2;
    memcpy(fwifi.rawNetworks, raw, sizeof(raw));

    SUIWiFiBackendOps beOps = make_fake_wifi_ops(&fwifi);
    SUIWiFiPopoverConfig wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    wcfg.backend = &beOps;
    wcfg.textFieldAllocator = &alloc;
    SUIWiFiPopover *pop = SUIWiFiPopoverCreate(&wcfg);
    assert(pop != NULL);

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = uiQ;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 26;
    hcfg.initialTheme = theme;
    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    SUIPopoverProvider prov = SUIWiFiPopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 2u, &prov);
    assert(SUIPopoverHostOpen(host, 2u, 1114));
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    /* Click OpenLobby (index 0): joins immediately with no password. */
    HSUILayoutResult lay;
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    assert(!fwifi.calledOnUiThread);
    assert(fwifi.associateCalls == 1);
    assert(strcmp(fwifi.lastJoinedSsid, "OpenLobby") == 0);
    assert(!fwifi.lastJoinedHadPassword);
    SUIWiFiSnapshot snap;
    assert(SUIWiFiPopoverGetSnapshot(pop, &snap));
    assert(snap.connected && strcmp(snap.connectedSsid, "OpenLobby") == 0);

    /* Click SecureVault (now index 0 since OpenLobby is connected & excluded):
     * MUST open inline password prompt without calling associate yet. */
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    assert(fwifi.associateCalls == 1);
    char promptSsid[64] = "";
    assert(SUIWiFiPopoverIsPasswordPromptOpen(pop, promptSsid, sizeof(promptSsid)));
    assert(strcmp(promptSsid, "SecureVault") == 0);

    /* Type wrong password + Return (HID 0x28) -> stays open with error. */
    assert(SUIPopoverHostHandleTextInput(host, "WrongPass"));
    assert(SUIPopoverHostHandleKeyDown(host, 0x28u, 0));
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });
    assert(fwifi.associateCalls == 2);
    assert(SUIWiFiPopoverIsPasswordPromptOpen(pop, NULL, 0));

    /* Esc (HID 0x29) cancels prompt (must NOT dismiss entire popover) and zero-wipes buffer. */
    assert(SUIPopoverHostHandleKeyDown(host, 0x29u, 0));
    assert(!SUIWiFiPopoverIsPasswordPromptOpen(pop, NULL, 0));
    assert(SUIPopoverHostGetActiveKind(host) == 2u);

    /* Re-open prompt for SecureVault, type long password (forcing growth), submit. */
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    assert(SUIWiFiPopoverIsPasswordPromptOpen(pop, NULL, 0));

    assert(SUIPopoverHostHandleTextInput(host, "SuperSecret"));
    assert(SUIPopoverHostHandleTextInput(host, "Passphrase99!"));
    assert(SUIPopoverHostHandleKeyDown(host, 0x28u, 0));
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    assert(!fwifi.calledOnUiThread);
    assert(fwifi.associateCalls == 3);
    assert(strcmp(fwifi.lastJoinedSsid, "SecureVault") == 0);
    assert(fwifi.lastJoinedHadPassword);
    assert(!SUIWiFiPopoverIsPasswordPromptOpen(pop, NULL, 0));
    assert(SUIWiFiPopoverGetSnapshot(pop, &snap));
    assert(snap.connected && strcmp(snap.connectedSsid, "SecureVault") == 0);

    /* Toggle Wi-Fi power switch OFF on background queue. */
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_POWER_SWITCH);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    assert(!fwifi.calledOnUiThread);
    assert(fwifi.setPowerCalls == 1);
    assert(SUIWiFiPopoverGetSnapshot(pop, &snap));
    assert(!snap.powerOn && !snap.connected);

    /* Click Wi-Fi Settings footer. */
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_SETTINGS);
    SUIWiFiPopoverDrainAsyncWork(pop);
    assert(fwifi.openSettingsCalls == 1);

    SUIPopoverHostClose(host);
    SUIPopoverHostDestroy(host);
    SUIWiFiPopoverDestroy(pop);

    /* Every freed password allocation must have been zero-wiped before free(). */
    assert(spy.allocCalls > 0);
    assert(spy.freeCalls == spy.allocCalls);
    assert(spy.activeCount == 0);
    assert(spy.nonZeroFrees == 0);

    pthread_mutex_destroy(&spy.mu);
    pthread_mutex_destroy(&fwifi.mu);
    dispatch_release(uiQ);
    printf("PASS: test_power_join_and_password_zero_wipe\n");
}

/* ==========================================================================
 * Test 4: Stale scan after close is ignored (never scans while closed)
 * ========================================================================== */
static void test_stale_scan_ignored_after_close(const HSUITheme *theme) {
    FakeWindowBackend fwb;
    memset(&fwb, 0, sizeof(fwb));
    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUISurfaceWindowOps wops = make_fake_window_ops(&fwb);
    HSUIOverlayTransport tr = make_fake_transport(&bus);

    dispatch_queue_t uiQ = dispatch_queue_create("test.wifi.ui.4", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_t scanQ = dispatch_queue_create("test.wifi.scan.4", DISPATCH_QUEUE_SERIAL);
    dispatch_suspend(scanQ);

    FakeWiFiBackend fwifi;
    memset(&fwifi, 0, sizeof(fwifi));
    pthread_mutex_init(&fwifi.mu, NULL);
    fwifi.uiThread = pthread_self();
    fwifi.snapshot.hasHardware = true;
    fwifi.snapshot.powerOn = true;
    SUIWiFiNetworkEntry raw[] = {{"GhostNet", "aa:bb:cc:dd:ee:ff", -55, 0, false, false}};
    fwifi.rawNetworkCount = 1;
    fwifi.rawNetworks[0] = raw[0];

    SUIWiFiBackendOps beOps = make_fake_wifi_ops(&fwifi);
    SUIWiFiPopoverConfig wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    wcfg.backend = &beOps;
    wcfg.scanQueue = scanQ;
    SUIWiFiPopover *pop = SUIWiFiPopoverCreate(&wcfg);
    assert(pop != NULL);

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = uiQ;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.backingScale = 1.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 26;
    hcfg.initialTheme = theme;
    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    SUIPopoverProvider prov = SUIWiFiPopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 2u, &prov);
    assert(SUIPopoverHostOpen(host, 2u, 1114));
    /* Close BEFORE scanQ executes the queued scan task. */
    SUIPopoverHostClose(host);

    dispatch_resume(scanQ);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    /* Stale generation must be dropped before performing a scan while closed. */
    assert(fwifi.scanCalls == 0);
    assert(SUIWiFiPopoverGetNetworkCount(pop) == 0u);
    assert(!SUIWiFiPopoverIsScanning(pop));

    SUIPopoverHostDestroy(host);
    SUIWiFiPopoverDestroy(pop);
    pthread_mutex_destroy(&fwifi.mu);
    dispatch_release(scanQ);
    dispatch_release(uiQ);
    printf("PASS: test_stale_scan_ignored_after_close\n");
}

/* ==========================================================================
 * Test 5: Failed join of an open network displays error without password prompt
 * ========================================================================== */
static void test_open_network_join_error(const HSUITheme *theme) {
    FakeWindowBackend fwb;
    memset(&fwb, 0, sizeof(fwb));
    FakeOverlayBus bus;
    memset(&bus, 0, sizeof(bus));
    HSUISurfaceWindowOps wops = make_fake_window_ops(&fwb);
    HSUIOverlayTransport tr = make_fake_transport(&bus);
    dispatch_queue_t uiQ = dispatch_queue_create("test.wifi.ui.5", DISPATCH_QUEUE_SERIAL);

    FakeWiFiBackend fwifi;
    memset(&fwifi, 0, sizeof(fwifi));
    pthread_mutex_init(&fwifi.mu, NULL);
    fwifi.uiThread = pthread_self();
    fwifi.snapshot.hasHardware = true;
    fwifi.snapshot.powerOn = true;
    fwifi.failOpenJoin = true;
    snprintf(fwifi.openJoinError, sizeof(fwifi.openJoinError), "Association timed out");
    SUIWiFiNetworkEntry raw[] = {
        {"OpenCafe", "22:33:44:55:66:01", -51, 0, false, false},
    };
    fwifi.rawNetworkCount = 1;
    fwifi.rawNetworks[0] = raw[0];

    SUIWiFiBackendOps beOps = make_fake_wifi_ops(&fwifi);
    SUIWiFiPopoverConfig wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    wcfg.backend = &beOps;
    SUIWiFiPopover *pop = SUIWiFiPopoverCreate(&wcfg);
    assert(pop != NULL);

    SUIPopoverHostConfig hcfg;
    memset(&hcfg, 0, sizeof(hcfg));
    hcfg.callbackQueue = uiQ;
    hcfg.windowOps = &wops;
    hcfg.overlayTrans = &tr;
    hcfg.backingScale = 2.0;
    hcfg.displayWidthPt = 1280;
    hcfg.menubarHeightPt = 26;
    hcfg.initialTheme = theme;
    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    SUIPopoverProvider prov = SUIWiFiPopoverMakeProvider(pop);
    SUIPopoverHostRegister(host, 2u, &prov);
    assert(SUIPopoverHostOpen(host, 2u, 1114));
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });

    /* Initially no join error is shown. */
    char errBuf[96] = "";
    assert(!SUIWiFiPopoverGetErrorMessage(pop, errBuf, sizeof(errBuf)));
    HSUILayoutResult lay;
    HSUIRectPt errRect;
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    assert(!find_item_frame(&lay, SUI_WIFI_ITEM_JOIN_ERROR, &errRect));

    /* Click OpenCafe -> associate fails on background queue while promptActive == false. */
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });
    assert(SUIPopoverHostRedraw(host));

    assert(!fwifi.calledOnUiThread);
    assert(fwifi.associateCalls == 1);
    assert(!SUIWiFiPopoverIsPasswordPromptOpen(pop, NULL, 0));
    assert(SUIWiFiPopoverGetErrorMessage(pop, errBuf, sizeof(errBuf)));
    assert(strcmp(errBuf, "Association timed out") == 0);

    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    assert(find_item_frame(&lay, SUI_WIFI_ITEM_JOIN_ERROR, &errRect));
    assert(errRect.width > 0.0 && errRect.height > 0.0);
    int dErr = count_distinct_luma_in_pt_box(
        fwb.attached, 2.0, (int)floor(errRect.x), (int)floor(errRect.y),
        (int)ceil(errRect.x + errRect.width), (int)ceil(errRect.y + errRect.height));
    assert(dErr >= 4);

    /* Empty backend error falls back to default message. */
    pthread_mutex_lock(&fwifi.mu);
    fwifi.openJoinError[0] = '\0';
    pthread_mutex_unlock(&fwifi.mu);
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });
    assert(SUIWiFiPopoverGetErrorMessage(pop, errBuf, sizeof(errBuf)));
    assert(strcmp(errBuf, "Could not join network") == 0);

    /* Rescan clears the open-network join error. */
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    click_item(host, &lay, SUI_WIFI_ITEM_RESCAN);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });
    assert(!SUIWiFiPopoverGetErrorMessage(pop, errBuf, sizeof(errBuf)));
    assert(SUIWiFiPopoverGetLastLayout(pop, &lay));
    assert(!find_item_frame(&lay, SUI_WIFI_ITEM_JOIN_ERROR, &errRect));

    /* Subsequent successful open-network join connects cleanly with no error. */
    pthread_mutex_lock(&fwifi.mu);
    fwifi.failOpenJoin = false;
    pthread_mutex_unlock(&fwifi.mu);
    click_item(host, &lay, SUI_WIFI_ITEM_NETWORK_BASE + 0);
    SUIWiFiPopoverDrainAsyncWork(pop);
    dispatch_sync(uiQ, ^{
                  });
    assert(!SUIWiFiPopoverGetErrorMessage(pop, errBuf, sizeof(errBuf)));
    SUIWiFiSnapshot snap;
    assert(SUIWiFiPopoverGetSnapshot(pop, &snap));
    assert(snap.connected && strcmp(snap.connectedSsid, "OpenCafe") == 0);

    SUIPopoverHostClose(host);
    SUIPopoverHostDestroy(host);
    SUIWiFiPopoverDestroy(pop);
    pthread_mutex_destroy(&fwifi.mu);
    dispatch_release(uiQ);
    printf("PASS: test_open_network_join_error\n");
}

int main(void) {
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    bool loaded = HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                                   CUIHarmonyAccentTeal, false, false, &theme);
    assert(loaded);

    test_async_scan_dedup_and_sort(&theme);
    test_rendered_wifi_labels_boxes(&theme);
    test_power_join_and_password_zero_wipe(&theme);
    test_stale_scan_ignored_after_close(&theme);
    test_open_network_join_error(&theme);

    printf("ALL SUI WIFI POPOVER TESTS PASSED\n");
    return 0;
}
