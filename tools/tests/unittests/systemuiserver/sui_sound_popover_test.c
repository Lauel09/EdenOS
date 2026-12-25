/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "Popups/SUIPopoverHost.h"
#include "Popups/SUISoundPopover.h"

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

/* ---- Mock Audio HAL Backend ---- */

typedef struct MockAudioBackend {
    pthread_mutex_t lock;
    SUISoundDevice devices[2];
    size_t deviceCount;
    float devVol[2];
    bool devMuted[2];
    uint32_t defaultDevId;

    int listCalls;
    int setVolCalls;
    float lastCommittedVol;
    uint32_t lastCommittedDev;
    int setMuteCalls;
    bool lastCommittedMute;
    int setDefDevCalls;
    int openSettingsCalls;
    int stateChangedCalls;
    int stripRedrawCount;
} MockAudioBackend;

static int mock_dev_index_locked(const MockAudioBackend *m, uint32_t devId) {
    for (size_t i = 0; i < m->deviceCount; i++) {
        if (m->devices[i].deviceId == devId)
            return (int)i;
    }
    return 0;
}

static size_t mock_list_devices(void *ctx, SUISoundDevice *outDevices, size_t maxDevices) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    m->listCalls++;
    size_t n = m->deviceCount < maxDevices ? m->deviceCount : maxDevices;
    for (size_t i = 0; i < n; i++) {
        outDevices[i] = m->devices[i];
        outDevices[i].isDefault = (m->devices[i].deviceId == m->defaultDevId);
    }
    pthread_mutex_unlock(&m->lock);
    return n;
}

static bool mock_get_vol_mute(void *ctx, uint32_t deviceId, float *outVolume, bool *outMuted) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    int idx = mock_dev_index_locked(m, deviceId);
    if (outVolume)
        *outVolume = m->devVol[idx];
    if (outMuted)
        *outMuted = m->devMuted[idx];
    pthread_mutex_unlock(&m->lock);
    return true;
}

static bool mock_set_vol(void *ctx, uint32_t deviceId, float volume) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    int idx = mock_dev_index_locked(m, deviceId);
    m->devVol[idx] = volume;
    m->setVolCalls++;
    m->lastCommittedVol = volume;
    m->lastCommittedDev = deviceId;
    pthread_mutex_unlock(&m->lock);
    return true;
}

static bool mock_set_mute(void *ctx, uint32_t deviceId, bool muted) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    int idx = mock_dev_index_locked(m, deviceId);
    m->devMuted[idx] = muted;
    m->setMuteCalls++;
    m->lastCommittedMute = muted;
    pthread_mutex_unlock(&m->lock);
    return true;
}

static bool mock_set_default_dev(void *ctx, uint32_t deviceId) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    m->defaultDevId = deviceId;
    for (size_t i = 0; i < m->deviceCount; i++)
        m->devices[i].isDefault = (m->devices[i].deviceId == deviceId);
    m->setDefDevCalls++;
    pthread_mutex_unlock(&m->lock);
    return true;
}

static void mock_open_settings(void *ctx) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    pthread_mutex_lock(&m->lock);
    m->openSettingsCalls++;
    pthread_mutex_unlock(&m->lock);
}

static void mock_state_changed(void *ctx, uint32_t deviceId, float volume, bool muted,
                               bool stripRedrawNeeded) {
    MockAudioBackend *m = (MockAudioBackend *)ctx;
    (void)deviceId;
    (void)volume;
    (void)muted;
    pthread_mutex_lock(&m->lock);
    m->stateChangedCalls++;
    if (stripRedrawNeeded)
        m->stripRedrawCount++;
    pthread_mutex_unlock(&m->lock);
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

static const HSUILayoutItem *find_layout_item(const HSUILayoutResult *layout, int32_t itemId) {
    for (size_t i = 0; i < layout->itemCount; i++) {
        if (layout->items[i].itemId == itemId)
            return &layout->items[i];
    }
    return NULL;
}

static uint8_t *snapshot_rect(const FakeSurface *surf, int x0, int y0, int x1, int y1) {
    assert(surf != NULL && surf->pixels != NULL);
    assert(x0 >= 0 && y0 >= 0 && x1 <= surf->width && y1 <= surf->height && x1 > x0 && y1 > y0);
    size_t rowBytes = (size_t)(x1 - x0) * 4u;
    uint8_t *buf = (uint8_t *)malloc(rowBytes * (size_t)(y1 - y0));
    assert(buf != NULL);
    for (int y = y0; y < y1; y++) {
        memcpy(buf + (size_t)(y - y0) * rowBytes,
               surf->pixels + (size_t)y * surf->bpr + (size_t)x0 * 4u, rowBytes);
    }
    return buf;
}

static int max_channel_diff(const uint8_t *a, const uint8_t *b, size_t bytes) {
    int best = 0;
    for (size_t i = 0; i < bytes; i++) {
        int d = abs((int)a[i] - (int)b[i]);
        if (d > best)
            best = d;
    }
    return best;
}

static bool rect_has_contrast(const uint8_t *buf, int w, int h) {
    /* Verify the crop is not a flat single color (i.e. contains rendered glyph/control ink). */
    const uint8_t *ref = buf;
    for (int i = 1; i < w * h; i++) {
        const uint8_t *p = buf + (size_t)i * 4u;
        if (abs((int)p[0] - (int)ref[0]) > 10 || abs((int)p[1] - (int)ref[1]) > 10 ||
            abs((int)p[2] - (int)ref[2]) > 10) {
            return true;
        }
    }
    return false;
}

int main(void) {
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

    MockAudioBackend audio;
    memset(&audio, 0, sizeof(audio));
    pthread_mutex_init(&audio.lock, NULL);
    audio.deviceCount = 2;
    audio.devices[0].deviceId = 101;
    snprintf(audio.devices[0].name, sizeof(audio.devices[0].name), "VirtIO Audio");
    audio.devices[0].isDefault = true;
    audio.devices[1].deviceId = 202;
    snprintf(audio.devices[1].name, sizeof(audio.devices[1].name), "HDMI Output");
    audio.devices[1].isDefault = false;
    audio.devVol[0] = 0.70f;
    audio.devMuted[0] = false;
    audio.devVol[1] = 0.40f;
    audio.devMuted[1] = false;
    audio.defaultDevId = 101;

    SUISoundBackendOps sops = {
        .ctx = &audio,
        .listOutputDevices = mock_list_devices,
        .getVolumeAndMute = mock_get_vol_mute,
        .setVolume = mock_set_vol,
        .setMute = mock_set_mute,
        .setDefaultOutputDevice = mock_set_default_dev,
        .openSoundSettings = mock_open_settings,
        .onStateChanged = mock_state_changed,
    };

    dispatch_queue_t q = dispatch_queue_create("test.sui.sound", DISPATCH_QUEUE_SERIAL);
    DismissLog dlog;
    memset(&dlog, 0, sizeof(dlog));

    SUIPopoverHostConfig hcfg = {
        .callbackQueue = q,
        .windowOps = &wops,
        .overlayTrans = &trans,
        .backingScale = 1.0,
        .displayWidthPt = 1280,
        .menubarHeightPt = 26,
        .initialTheme = &theme,
        .onDismissed = on_dismiss_notice,
        .onDismissedCtx = &dlog,
    };
    SUIPopoverHost *host = SUIPopoverHostCreate(&hcfg);
    assert(host != NULL);

    SUISoundPopoverConfig scfg = {
        .backend = &sops,
        .initialVolume = 0.70f,
        .initialMuted = false,
        .initialDeviceId = 101,
        .dragThrottleNs = 500000000ull, /* 500ms so rapid drag tests coalescing */
    };
    SUISoundPopover *sound = SUISoundPopoverCreate(&scfg);
    assert(sound != NULL);

    SUIPopoverProvider prov = SUISoundPopoverMakeProvider(sound);
    SUIPopoverHostRegister(host, 2, &prov);

    /* 1. Open popover at Sound anchor (1084), drain async HAL refresh, redraw. */
    assert(SUIPopoverHostOpen(host, 2, 1084));
    SUISoundPopoverDrainAsyncWork(sound);
    dispatch_sync(q, ^{
                  });
    assert(SUIPopoverHostRedraw(host));
    assert(audio.listCalls >= 1);

    int px = 0, py = 0, pw = 0, ph = 0;
    SUIPopoverHostGetRectPt(host, &px, &py, &pw, &ph);
    assert(px == 950 && py == 30 && pw == 268 && ph >= 220 && ph <= 340);
    assert(pw * ph <= 100000); /* Fits under HB-GUI-interact-gate SLIDER_PIXELS budget */

    HSUILayoutResult layout;
    memset(&layout, 0, sizeof(layout));
    assert(SUISoundPopoverGetLastLayout(sound, &layout));
    const HSUILayoutItem *volRow = find_layout_item(&layout, SUI_SOUND_ITEM_VOLUME);
    const HSUILayoutItem *muteRow = find_layout_item(&layout, SUI_SOUND_ITEM_MUTE);
    const HSUILayoutItem *dev1Row = find_layout_item(&layout, SUI_SOUND_ITEM_DEVICE_BASE + 1);
    const HSUILayoutItem *settingsRow = find_layout_item(&layout, SUI_SOUND_ITEM_SETTINGS);
    assert(volRow && muteRow && dev1Row && settingsRow);

    /* Verify slider track sits directly inside HB-GUI-interact-gate SLIDER_Y = 74 local range. */
    double trackMidY = volRow->primaryRectPt.y + volRow->primaryRectPt.height * 0.5;
    assert(trackMidY >= 64.0 && trackMidY <= 84.0);

    /* 2. Capture SOUND_LABELS crops & slider crop BEFORE drag (local coords of pop_x=950, pop_y=30). */
    const int labelBoxes[4][4] = {
        {37, 12, 80, 27},    /* "Sound" */
        {15, 46, 97, 60},    /* "Output Volume" */
        {90, 110, 180, 129}, /* "Mute Output" */
        {15, 151, 190, 185}, /* "Output Device" / first device */
    };
    uint8_t *beforeLabels[4];
    for (int i = 0; i < 4; i++) {
        beforeLabels[i] = snapshot_rect(wb.attached, labelBoxes[i][0], labelBoxes[i][1],
                                        labelBoxes[i][2], labelBoxes[i][3]);
        assert(rect_has_contrast(beforeLabels[i], labelBoxes[i][2] - labelBoxes[i][0],
                                 labelBoxes[i][3] - labelBoxes[i][1]));
    }
    uint8_t *beforeSlider = snapshot_rect(wb.attached, 8, 64, pw - 8, 84);

    /* 3. Drag slider OUTSIDE row & popover bounds, verifying capture, coalescing, and final flush. */
    double trackLeftScreen = (double)px + volRow->primaryRectPt.x;
    double trackW = volRow->primaryRectPt.width;
    double trackYScreen = (double)py + trackMidY;

    assert(SUIPopoverHostHandlePointerDown(host, trackLeftScreen + trackW * 0.20, trackYScreen));
    assert(SUIPopoverHostIsPointerCaptured(host));

    /* External HAL sync while dragging MUST be suppressed. */
    assert(!SUISoundPopoverSyncExternalState(sound, 0.99f, true));

    /* Rapid drag moves far outside the popover vertically & horizontally. */
    for (int i = 0; i < 20; i++) {
        double frac = 0.25 + 0.03 * (double)i;
        double sx = trackLeftScreen + trackW * frac;
        double sy = trackYScreen + 320.0; /* Far outside popover bounds! */
        assert(SUIPopoverHostHandlePointerMove(host, sx, sy, true));
    }
    /* Drag past left edge -> clamps to 0.0 */
    assert(SUIPopoverHostHandlePointerMove(host, (double)px - 150.0, (double)py + 500.0, true));
    assert(SUISoundPopoverGetVolume(sound) <= 0.001f);

    /* Drag back to 0.85 and release outside vertically */
    double targetX = trackLeftScreen + trackW * 0.85;
    assert(SUIPopoverHostHandlePointerMove(host, targetX, (double)py - 90.0, true));
    assert(SUIPopoverHostHandlePointerUp(host, targetX, (double)py - 90.0));
    assert(!SUIPopoverHostIsPointerCaptured(host));

    SUISoundPopoverDrainAsyncWork(sound);
    assert(fabsf(SUISoundPopoverGetVolume(sound) - 0.85f) < 0.03f);
    assert(fabsf(audio.lastCommittedVol - SUISoundPopoverGetVolume(sound)) < 0.001f);
    /* Throttling coalesced the 22 drag steps into far fewer than 22 HAL writes. */
    assert(audio.setVolCalls >= 2 && audio.setVolCalls < 10);

    /* Check SOUND_LABELS stayed 100% pixel-steady while slider row moved. */
    for (int i = 0; i < 4; i++) {
        uint8_t *afterLabel = snapshot_rect(wb.attached, labelBoxes[i][0], labelBoxes[i][1],
                                            labelBoxes[i][2], labelBoxes[i][3]);
        size_t sz = (size_t)(labelBoxes[i][2] - labelBoxes[i][0]) *
                    (size_t)(labelBoxes[i][3] - labelBoxes[i][1]) * 4u;
        assert(max_channel_diff(beforeLabels[i], afterLabel, sz) == 0);
        free(afterLabel);
        free(beforeLabels[i]);
    }
    uint8_t *afterSlider = snapshot_rect(wb.attached, 8, 64, pw - 8, 84);
    assert(max_channel_diff(beforeSlider, afterSlider, (size_t)(pw - 16) * 20u * 4u) > 20);
    free(beforeSlider);
    free(afterSlider);
    printf("PASS: test_sound_layout_labels_and_slider_drag\n");

    /* 4. Scroll wheel & Left/Right arrow keys on slider. */
    float beforeScroll = SUISoundPopoverGetVolume(sound);
    assert(SUIPopoverHostHandleScroll(host, trackLeftScreen + trackW * 0.5, trackYScreen, -1.0));
    SUISoundPopoverDrainAsyncWork(sound);
    assert(SUISoundPopoverGetVolume(sound) < beforeScroll - 0.01f);

    float beforeKey = SUISoundPopoverGetVolume(sound);
    assert(SUIPopoverHostHandleKeyDown(host, 0x4F /* Right arrow */, 0));
    SUISoundPopoverDrainAsyncWork(sound);
    assert(SUISoundPopoverGetVolume(sound) > beforeKey + 0.01f);
    assert(SUIPopoverHostHandleKeyDown(host, 0x50 /* Left arrow */, 0));
    SUISoundPopoverDrainAsyncWork(sound);
    assert(fabsf(SUISoundPopoverGetVolume(sound) - beforeKey) < 0.01f);
    printf("PASS: test_sound_scroll_and_arrow_keys\n");

    /* 5. Mute switch toggle & unmute on drag. */
    double muteCx = (double)px + muteRow->hitRectPt.x + muteRow->hitRectPt.width * 0.5;
    double muteCy = (double)py + muteRow->hitRectPt.y + muteRow->hitRectPt.height * 0.5;
    assert(SUIPopoverHostHandlePointerDown(host, muteCx, muteCy));
    assert(SUIPopoverHostHandlePointerUp(host, muteCx, muteCy));
    SUISoundPopoverDrainAsyncWork(sound);
    assert(SUISoundPopoverIsMuted(sound));
    assert(audio.lastCommittedMute == true);

    /* Dragging slider while muted automatically unmutes. */
    assert(SUIPopoverHostHandlePointerDown(host, trackLeftScreen + trackW * 0.50, trackYScreen));
    assert(SUIPopoverHostHandlePointerUp(host, trackLeftScreen + trackW * 0.50, trackYScreen));
    SUISoundPopoverDrainAsyncWork(sound);
    assert(!SUISoundPopoverIsMuted(sound));
    assert(audio.lastCommittedMute == false);
    printf("PASS: test_sound_mute_and_unmute_on_drag\n");

    /* 6. External HAL state sync when idle. */
    assert(SUISoundPopoverSyncExternalState(sound, 0.35f, false));
    assert(fabsf(SUISoundPopoverGetVolume(sound) - 0.35f) < 0.001f);
    /* Redundant identical sync returns false (no extra repaint). */
    assert(!SUISoundPopoverSyncExternalState(sound, 0.35f, false));
    dispatch_sync(q, ^{
                  });
    printf("PASS: test_sound_external_sync\n");

    /* 7. Output device switching. */
    double dev1Cx = (double)px + dev1Row->hitRectPt.x + dev1Row->hitRectPt.width * 0.5;
    double dev1Cy = (double)py + dev1Row->hitRectPt.y + dev1Row->hitRectPt.height * 0.5;
    assert(SUIPopoverHostHandlePointerDown(host, dev1Cx, dev1Cy));
    assert(SUIPopoverHostHandlePointerUp(host, dev1Cx, dev1Cy));
    SUISoundPopoverDrainAsyncWork(sound);
    dispatch_sync(q, ^{
                  });
    assert(SUISoundPopoverGetDefaultDeviceId(sound) == 202);
    assert(audio.setDefDevCalls == 1 && audio.defaultDevId == 202);
    assert(fabsf(SUISoundPopoverGetVolume(sound) - 0.40f) < 0.001f);
    printf("PASS: test_sound_device_switch\n");

    /* 8. Sound Settings... row closes popover (notifying onDismissed) and opens settings. */
    assert(SUISoundPopoverGetLastLayout(sound, &layout));
    settingsRow = find_layout_item(&layout, SUI_SOUND_ITEM_SETTINGS);
    assert(settingsRow != NULL);
    double setCx = (double)px + settingsRow->hitRectPt.x + settingsRow->hitRectPt.width * 0.5;
    double setCy = (double)py + settingsRow->hitRectPt.y + settingsRow->hitRectPt.height * 0.5;
    int dismissBefore = dlog.count;
    assert(SUIPopoverHostHandlePointerDown(host, setCx, setCy));
    (void)SUIPopoverHostHandlePointerUp(host, setCx, setCy);
    assert(SUIPopoverHostGetActiveKind(host) == 0);
    assert(wb.visible == 0);
    assert(dlog.count == dismissBefore + 1 && dlog.lastKind == 2 &&
           dlog.lastReason == HSUI_OVERLAY_DISMISS_MANUAL);
    assert(audio.openSettingsCalls == 1);
    printf("PASS: test_sound_settings_action_closes_popover\n");

    SUIPopoverHostDestroy(host);
    SUISoundPopoverDestroy(sound);
    pthread_mutex_destroy(&audio.lock);
    dispatch_release(q);
    printf("PASS: sui_sound_popover_test (all suites passed)\n");
    return 0;
}
