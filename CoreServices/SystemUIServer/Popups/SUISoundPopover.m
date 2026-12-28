/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUISoundPopover.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef HSUI_HOST_TEST
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include "SUIAppState.h"
#endif

#define SUI_SOUND_DEFAULT_THROTTLE_NS 33000000ull
#define SUI_SOUND_MAX_ITEMS 16u

struct SUISoundPopover {
    pthread_mutex_t lock;
    dispatch_queue_t halQueue;
    SUISoundBackendOps backend;

    SUIPopoverHost *host;
    bool open;

    SUISoundDevice devices[SUI_SOUND_MAX_DEVICES];
    size_t deviceCount;
    uint32_t defaultDeviceId;

    float volume;
    bool muted;
    int lastStripTier;

    bool dragging;
    float pendingVol;
    bool hasPendingVol;
    float lastCommittedVol;
    uint64_t lastCommitNs;
    uint64_t dragThrottleNs;

    HSUIControlsState controlsState;
    HSUILayoutResult lastLayout;
    HSUIPopoverItem items[SUI_SOUND_MAX_ITEMS];
    size_t itemCount;
    char pctBuf[16];
};

static uint64_t sui_sound_now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static float sui_sound_clamp_vol(float v) {
    if (!isfinite(v) || v < 0.0f)
        return 0.0f;
    if (v > 1.0f)
        return 1.0f;
    return v;
}

static int sui_sound_wave_tier(float vol, bool muted) {
    if (muted)
        return -1;
    if (vol > 0.66f)
        return 3;
    if (vol > 0.33f)
        return 2;
    if (vol > 0.02f)
        return 1;
    return 0;
}

static const char *sui_sound_symbol_name(float vol, bool muted) {
    int tier = sui_sound_wave_tier(vol, muted);
    if (tier < 0)
        return "speaker.slash.fill";
    if (tier == 3)
        return "speaker.wave.3.fill";
    if (tier == 2)
        return "speaker.wave.2.fill";
    if (tier == 1)
        return "speaker.wave.1.fill";
    return "speaker.fill";
}

static HSUIKeyCode sui_sound_map_hid_key(uint32_t hidUsage) {
    switch (hidUsage) {
    case 0x50:
        return HSUIKeyLeft;
    case 0x4F:
        return HSUIKeyRight;
    case 0x52:
        return HSUIKeyUp;
    case 0x51:
        return HSUIKeyDown;
    case 0x28:
    case 0x58:
        return HSUIKeyReturn;
    case 0x29:
        return HSUIKeyEscape;
    case 0x2C:
        return HSUIKeySpace;
    case 0x2B:
        return HSUIKeyTab;
    default:
        return HSUIKeyNone;
    }
}

#ifndef HSUI_HOST_TEST
static bool sui_hal_device_has_output(AudioDeviceID dev) {
    AudioObjectPropertyAddress cfgAddr = {kAudioDevicePropertyStreamConfiguration,
                                          kAudioObjectPropertyScopeOutput,
                                          kAudioObjectPropertyElementMain};
    UInt32 dataSize = 0;
    if (AudioObjectGetPropertyDataSize(dev, &cfgAddr, 0, NULL, &dataSize) != noErr ||
        dataSize < sizeof(AudioBufferList)) {
        return false;
    }
    AudioBufferList *list = (AudioBufferList *)malloc(dataSize);
    if (!list)
        return false;
    bool hasOut = false;
    if (AudioObjectGetPropertyData(dev, &cfgAddr, 0, NULL, &dataSize, list) == noErr) {
        UInt32 channels = 0;
        for (UInt32 i = 0; i < list->mNumberBuffers; i++)
            channels += list->mBuffers[i].mNumberChannels;
        hasOut = (channels > 0);
    }
    free(list);
    return hasOut;
}

static void sui_hal_device_name(AudioDeviceID dev, char *out, size_t outSz) {
    snprintf(out, outSz, "Output Device %u", (unsigned)dev);
    CFStringRef nameRef = NULL;
    UInt32 sz = sizeof(nameRef);
    AudioObjectPropertyAddress nameAddr = {
        kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(dev, &nameAddr, 0, NULL, &sz, &nameRef) == noErr &&
        nameRef != NULL) {
        char buf[64] = "";
        if (CFStringGetCString(nameRef, buf, sizeof(buf), kCFStringEncodingUTF8) && buf[0] != '\0')
            snprintf(out, outSz, "%s", buf);
        CFRelease(nameRef);
    }
}

static size_t sui_hal_list_output_devices(void *ctx, SUISoundDevice *outDevices,
                                          size_t maxDevices) {
    (void)ctx;
    if (!outDevices || maxDevices == 0)
        return 0;

    AudioDeviceID defaultDev = kAudioObjectUnknown;
    UInt32 defSz = sizeof(defaultDev);
    AudioObjectPropertyAddress defAddr = {kAudioHardwarePropertyDefaultOutputDevice,
                                          kAudioObjectPropertyScopeGlobal,
                                          kAudioObjectPropertyElementMain};
    (void)AudioObjectGetPropertyData(kAudioObjectSystemObject, &defAddr, 0, NULL, &defSz,
                                     &defaultDev);

    AudioObjectPropertyAddress devsAddr = {kAudioHardwarePropertyDevices,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    UInt32 dataSize = 0;
    size_t count = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devsAddr, 0, NULL, &dataSize) ==
            noErr &&
        dataSize >= sizeof(AudioDeviceID)) {
        size_t total = dataSize / sizeof(AudioDeviceID);
        AudioDeviceID *ids = (AudioDeviceID *)malloc(total * sizeof(AudioDeviceID));
        if (ids) {
            if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &devsAddr, 0, NULL, &dataSize,
                                           ids) == noErr) {
                /* Put the active default output device first so it is never truncated. */
                for (size_t i = 0; i < total && count < maxDevices; i++) {
                    if (ids[i] == defaultDev && defaultDev != kAudioObjectUnknown &&
                        sui_hal_device_has_output(ids[i])) {
                        outDevices[count].deviceId = (uint32_t)ids[i];
                        sui_hal_device_name(ids[i], outDevices[count].name,
                                            sizeof(outDevices[count].name));
                        outDevices[count].isDefault = true;
                        count++;
                        break;
                    }
                }
                for (size_t i = 0; i < total && count < maxDevices; i++) {
                    if (ids[i] == defaultDev)
                        continue;
                    if (!sui_hal_device_has_output(ids[i]))
                        continue;
                    outDevices[count].deviceId = (uint32_t)ids[i];
                    sui_hal_device_name(ids[i], outDevices[count].name,
                                        sizeof(outDevices[count].name));
                    outDevices[count].isDefault = false;
                    count++;
                }
            }
            free(ids);
        }
    }

    if (count == 0) {
        outDevices[0].deviceId = (uint32_t)defaultDev;
        if (defaultDev != kAudioObjectUnknown)
            sui_hal_device_name(defaultDev, outDevices[0].name, sizeof(outDevices[0].name));
        else
            snprintf(outDevices[0].name, sizeof(outDevices[0].name), "Built-in Output");
        outDevices[0].isDefault = true;
        count = 1;
    }
    return count;
}

static bool sui_hal_get_vol_mute(void *ctx, uint32_t deviceId, float *outVolume, bool *outMuted) {
    (void)ctx;
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state((AudioDeviceID)deviceId, &vol, &muted);
    if (outVolume)
        *outVolume = sui_sound_clamp_vol(vol);
    if (outMuted)
        *outMuted = (muted != 0);
    return true;
}

static bool sui_hal_set_vol(void *ctx, uint32_t deviceId, float volume) {
    (void)ctx;
    AudioDeviceID dev = (AudioDeviceID)deviceId;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return false;
    }
    Float32 v = sui_sound_clamp_vol(volume);
    AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                        kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    return AudioObjectSetPropertyData(dev, &vaddr, 0, NULL, sizeof(v), &v) == noErr;
}

static bool sui_hal_set_mute(void *ctx, uint32_t deviceId, bool muted) {
    (void)ctx;
    AudioDeviceID dev = (AudioDeviceID)deviceId;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return false;
    }
    UInt32 m = muted ? 1u : 0u;
    AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    return AudioObjectSetPropertyData(dev, &maddr, 0, NULL, sizeof(m), &m) == noErr;
}

static bool sui_hal_set_default_device(void *ctx, uint32_t deviceId) {
    (void)ctx;
    AudioDeviceID dev = (AudioDeviceID)deviceId;
    if (dev == kAudioObjectUnknown)
        return false;
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    return AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(dev),
                                      &dev) == noErr;
}

static void sui_hal_open_settings(void *ctx) {
    (void)ctx;
    (void)sui_open_system_settings_page("sound");
}
#endif

static void sui_sound_populate_default_device_locked(SUISoundPopover *pop) {
    if (pop->deviceCount > 0)
        return;
    pop->devices[0].deviceId = pop->defaultDeviceId;
    snprintf(pop->devices[0].name, sizeof(pop->devices[0].name), "Built-in Output");
    pop->devices[0].isDefault = true;
    pop->deviceCount = 1;
}

static void sui_sound_build_items_locked(SUISoundPopover *pop) {
    sui_sound_populate_default_device_locked(pop);
    memset(pop->items, 0, sizeof(pop->items));

    int effPct = pop->muted ? 0 : (int)llroundf(pop->volume * 100.0f);
    if (effPct < 0)
        effPct = 0;
    if (effPct > 100)
        effPct = 100;
    snprintf(pop->pctBuf, sizeof(pop->pctBuf), "%d%%", effPct);

    size_t n = 0;

    /* 0: Header ("Sound" + speaker symbol + live percentage readout) */
    pop->items[n].kind = HSUIControlKindHeader;
    pop->items[n].itemId = SUI_SOUND_ITEM_HEADER;
    pop->items[n].enabled = true;
    pop->items[n].symbolName = sui_sound_symbol_name(pop->volume, pop->muted);
    pop->items[n].label = "Sound";
    pop->items[n].secondaryText = pop->pctBuf;
    n++;

    /* 1: Output Volume slider (placed directly under Header so the track sits at y~70pt) */
    pop->items[n].kind = HSUIControlKindSlider;
    pop->items[n].itemId = SUI_SOUND_ITEM_VOLUME;
    pop->items[n].enabled = true;
    pop->items[n].label = "Output Volume";
    pop->items[n].sliderValue = pop->muted ? 0.0 : (double)pop->volume;
    pop->items[n].sliderMin = 0.0;
    pop->items[n].sliderMax = 1.0;
    pop->items[n].sliderStep = 0.05;
    n++;

    /* 2: Separator */
    pop->items[n].kind = HSUIControlKindSeparator;
    pop->items[n].enabled = false;
    n++;

    /* 3: Mute Output switch */
    pop->items[n].kind = HSUIControlKindSwitch;
    pop->items[n].itemId = SUI_SOUND_ITEM_MUTE;
    pop->items[n].enabled = true;
    pop->items[n].symbolName = "speaker.slash.fill";
    pop->items[n].label = "Mute Output";
    pop->items[n].checked = pop->muted;
    n++;

    /* 4: Separator */
    pop->items[n].kind = HSUIControlKindSeparator;
    pop->items[n].enabled = false;
    n++;

    /* 5: Output Device header */
    pop->items[n].kind = HSUIControlKindHeader;
    pop->items[n].itemId = SUI_SOUND_ITEM_DEVICES_HEADER;
    pop->items[n].enabled = true;
    pop->items[n].label = "Output Device";
    n++;

    /* 6..: CoreAudio output device rows */
    for (size_t i = 0; i < pop->deviceCount && i < SUI_SOUND_MAX_DEVICES; i++) {
        pop->items[n].kind = HSUIControlKindMenuRow;
        pop->items[n].itemId = SUI_SOUND_ITEM_DEVICE_BASE + (int32_t)i;
        pop->items[n].enabled = true;
        pop->items[n].label = pop->devices[i].name;
        pop->items[n].checked = pop->devices[i].isDefault;
        n++;
    }

    /* Trailing Separator + Sound Settings... */
    pop->items[n].kind = HSUIControlKindSeparator;
    pop->items[n].enabled = false;
    n++;

    pop->items[n].kind = HSUIControlKindMenuRow;
    pop->items[n].itemId = SUI_SOUND_ITEM_SETTINGS;
    pop->items[n].enabled = true;
    pop->items[n].symbolName = "gearshape";
    pop->items[n].label = "Sound Settings...";
    n++;

    pop->itemCount = n;
}

static void sui_sound_notify_state_changed(SUISoundPopover *pop, uint32_t devId, float vol,
                                           bool muted, bool forceStripRedraw) {
    bool stripRedraw = forceStripRedraw;
    int tier = sui_sound_wave_tier(vol, muted);
    void (*cb)(void *, uint32_t, float, bool, bool) = NULL;
    void *cbCtx = NULL;

    pthread_mutex_lock(&pop->lock);
    if (tier != pop->lastStripTier) {
        pop->lastStripTier = tier;
        stripRedraw = true;
    }
    cb = pop->backend.onStateChanged;
    cbCtx = pop->backend.ctx;
    pthread_mutex_unlock(&pop->lock);

    if (cb)
        cb(cbCtx, devId, vol, muted, stripRedraw);
}

static void sui_sound_dispatch_volume_commit(SUISoundPopover *pop, bool forceNow) {
    uint64_t now = sui_sound_now_ns();
    bool shouldDispatch = false;
    float volToCommit = 0.0f;
    uint32_t devId = 0;
    bool (*setVolFn)(void *, uint32_t, float) = NULL;
    void *backendCtx = NULL;

    pthread_mutex_lock(&pop->lock);
    if (pop->hasPendingVol && pop->backend.setVolume != NULL) {
        bool delta = fabsf(pop->pendingVol - pop->lastCommittedVol) > 0.0005f;
        bool elapsed = (pop->lastCommitNs == 0) || (now - pop->lastCommitNs >= pop->dragThrottleNs);
        if (forceNow || (delta && elapsed)) {
            volToCommit = pop->pendingVol;
            devId = pop->defaultDeviceId;
            pop->lastCommittedVol = volToCommit;
            pop->lastCommitNs = now;
            pop->hasPendingVol = false;
            setVolFn = pop->backend.setVolume;
            backendCtx = pop->backend.ctx;
            shouldDispatch = true;
        }
    }
    pthread_mutex_unlock(&pop->lock);

    if (shouldDispatch && pop->halQueue) {
        dispatch_async(pop->halQueue, ^{
            (void)setVolFn(backendCtx, devId, volToCommit);
        });
    }
}

static void sui_sound_dispatch_mute_commit(SUISoundPopover *pop, uint32_t devId, bool muted) {
    bool (*setMuteFn)(void *, uint32_t, bool) = pop->backend.setMute;
    void *backendCtx = pop->backend.ctx;
    if (!setMuteFn || !pop->halQueue)
        return;
    dispatch_async(pop->halQueue, ^{
        (void)setMuteFn(backendCtx, devId, muted);
    });
}

static void sui_sound_dispatch_refresh(SUISoundPopover *pop) {
    if (!pop || !pop->halQueue)
        return;
    size_t (*listFn)(void *, SUISoundDevice *, size_t) = pop->backend.listOutputDevices;
    bool (*getFn)(void *, uint32_t, float *, bool *) = pop->backend.getVolumeAndMute;
    void *backendCtx = pop->backend.ctx;
    if (!listFn && !getFn)
        return;

    dispatch_async(pop->halQueue, ^{
        SUISoundDevice devs[SUI_SOUND_MAX_DEVICES];
        memset(devs, 0, sizeof(devs));
        size_t cnt = 0;
        if (listFn)
            cnt = listFn(backendCtx, devs, SUI_SOUND_MAX_DEVICES);
        if (cnt > SUI_SOUND_MAX_DEVICES)
            cnt = SUI_SOUND_MAX_DEVICES;

        uint32_t defId = 0;
        if (cnt > 0) {
            defId = devs[0].deviceId;
            for (size_t i = 0; i < cnt; i++) {
                if (devs[i].isDefault) {
                    defId = devs[i].deviceId;
                    break;
                }
            }
        } else {
            pthread_mutex_lock(&pop->lock);
            defId = pop->defaultDeviceId;
            pthread_mutex_unlock(&pop->lock);
        }

        float vol = 0.0f;
        bool muted = false;
        bool gotVol = false;
        if (getFn)
            gotVol = getFn(backendCtx, defId, &vol, &muted);

        bool changed = false;
        SUIPopoverHost *hostToRedraw = NULL;
        pthread_mutex_lock(&pop->lock);
        if (cnt > 0) {
            if (cnt != pop->deviceCount || memcmp(devs, pop->devices, cnt * sizeof(devs[0])) != 0) {
                memcpy(pop->devices, devs, cnt * sizeof(devs[0]));
                pop->deviceCount = cnt;
                pop->defaultDeviceId = defId;
                changed = true;
            }
        }
        if (gotVol && !pop->dragging) {
            float clamped = sui_sound_clamp_vol(vol);
            if (fabsf(clamped - pop->volume) > 0.002f || muted != pop->muted) {
                pop->volume = clamped;
                pop->muted = muted;
                pop->lastCommittedVol = clamped;
                changed = true;
            }
        }
        if (changed && pop->open)
            hostToRedraw = pop->host;
        pthread_mutex_unlock(&pop->lock);

        if (hostToRedraw)
            SUIPopoverHostRequestRedrawAsync(hostToRedraw);
    });
}

static bool sui_sound_apply_event(SUISoundPopover *pop, const HSUIControlEvent *ev,
                                  bool forceCommit) {
    if (!ev || ev->kind == HSUIControlEventNone)
        return false;

    if (ev->kind == HSUIControlEventSliderChanged && ev->itemId == SUI_SOUND_ITEM_VOLUME) {
        float newVol = sui_sound_clamp_vol((float)ev->doubleValue);
        bool unmuteNow = false;
        bool changed = false;
        uint32_t devId = 0;
        pthread_mutex_lock(&pop->lock);
        if (pop->muted && newVol > 0.01f) {
            pop->muted = false;
            unmuteNow = true;
        }
        if (unmuteNow || fabsf(newVol - pop->volume) >= 0.0005f) {
            pop->volume = newVol;
            pop->pendingVol = newVol;
            pop->hasPendingVol = true;
            changed = true;
        }
        devId = pop->defaultDeviceId;
        pthread_mutex_unlock(&pop->lock);

        if (!changed)
            return false;
        if (unmuteNow)
            sui_sound_dispatch_mute_commit(pop, devId, false);
        sui_sound_dispatch_volume_commit(pop, forceCommit);
        sui_sound_notify_state_changed(pop, devId, newVol, false, unmuteNow);
        return true;
    }

    if (ev->kind == HSUIControlEventSwitchToggled && ev->itemId == SUI_SOUND_ITEM_MUTE) {
        bool nextMuted = ev->boolValue;
        float curVol = 0.0f;
        uint32_t devId = 0;
        pthread_mutex_lock(&pop->lock);
        pop->muted = nextMuted;
        curVol = pop->volume;
        devId = pop->defaultDeviceId;
        pthread_mutex_unlock(&pop->lock);

        sui_sound_dispatch_mute_commit(pop, devId, nextMuted);
        sui_sound_notify_state_changed(pop, devId, curVol, nextMuted, true);
        return true;
    }

    if (ev->kind == HSUIControlEventMenuRowActivated) {
        if (ev->itemId == SUI_SOUND_ITEM_SETTINGS) {
            SUIPopoverHost *host = NULL;
            void (*openFn)(void *) = NULL;
            void *backendCtx = NULL;
            pthread_mutex_lock(&pop->lock);
            host = pop->host;
            openFn = pop->backend.openSoundSettings;
            backendCtx = pop->backend.ctx;
            pthread_mutex_unlock(&pop->lock);

            if (host)
                SUIPopoverHostClose(host);
            if (openFn)
                openFn(backendCtx);
            return false;
        }

        if (ev->itemId >= SUI_SOUND_ITEM_DEVICE_BASE &&
            ev->itemId < SUI_SOUND_ITEM_DEVICE_BASE + (int32_t)SUI_SOUND_MAX_DEVICES) {
            size_t idx = (size_t)(ev->itemId - SUI_SOUND_ITEM_DEVICE_BASE);
            uint32_t nextDev = 0;
            bool valid = false;
            bool (*setDefFn)(void *, uint32_t) = NULL;
            bool (*getFn)(void *, uint32_t, float *, bool *) = NULL;
            void *backendCtx = NULL;

            pthread_mutex_lock(&pop->lock);
            if (idx < pop->deviceCount) {
                nextDev = pop->devices[idx].deviceId;
                pop->defaultDeviceId = nextDev;
                for (size_t i = 0; i < pop->deviceCount; i++)
                    pop->devices[i].isDefault = (i == idx);
                setDefFn = pop->backend.setDefaultOutputDevice;
                getFn = pop->backend.getVolumeAndMute;
                backendCtx = pop->backend.ctx;
                valid = true;
            }
            pthread_mutex_unlock(&pop->lock);

            if (valid && pop->halQueue) {
                dispatch_async(pop->halQueue, ^{
                    if (setDefFn)
                        (void)setDefFn(backendCtx, nextDev);
                    if (getFn) {
                        float v = 0.75f;
                        bool m = false;
                        if (getFn(backendCtx, nextDev, &v, &m)) {
                            float clamped = sui_sound_clamp_vol(v);
                            SUIPopoverHost *h = NULL;
                            pthread_mutex_lock(&pop->lock);
                            pop->volume = clamped;
                            pop->muted = m;
                            pop->lastCommittedVol = clamped;
                            if (pop->open)
                                h = pop->host;
                            pthread_mutex_unlock(&pop->lock);
                            sui_sound_notify_state_changed(pop, nextDev, clamped, m, true);
                            if (h)
                                SUIPopoverHostRequestRedrawAsync(h);
                        }
                    }
                });
                return true;
            }
        }
    }

    return false;
}

static void sui_sound_on_open(void *ctx, SUIPopoverHost *host) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->host = host;
    pop->open = true;
    pop->dragging = false;
    pop->hasPendingVol = false;
    HSUIControlsStateInit(&pop->controlsState);
    pthread_mutex_unlock(&pop->lock);
    sui_sound_dispatch_refresh(pop);
}

static void sui_sound_on_close(void *ctx) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop)
        return;
    bool flushFinal = false;
    pthread_mutex_lock(&pop->lock);
    pop->open = false;
    pop->dragging = false;
    flushFinal = pop->hasPendingVol;
    HSUIControlsStateInit(&pop->controlsState);
    pthread_mutex_unlock(&pop->lock);
    if (flushFinal)
        sui_sound_dispatch_volume_commit(pop, true);
}

static void sui_sound_measure(void *ctx, const HSUITheme *theme, int *outWidthPt,
                              int *outHeightPt) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop || !theme || !theme->valid)
        return;
    pthread_mutex_lock(&pop->lock);
    sui_sound_build_items_locked(pop);
    HSUILayoutResult layout;
    memset(&layout, 0, sizeof(layout));
    if (HSUIPopoverLayoutCompute(theme, HM_SHELL_SURFACE_POPOVER, SUI_SOUND_POPOVER_WIDTH_PT,
                                 pop->items, pop->itemCount, &layout)) {
        pop->lastLayout = layout;
        if (outWidthPt)
            *outWidthPt = (int)llround(layout.widthPt);
        if (outHeightPt)
            *outHeightPt = (int)llround(layout.totalHeightPt);
    }
    pthread_mutex_unlock(&pop->lock);
}

static void sui_sound_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt,
                           int heightPt) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    (void)heightPt;
    if (!pop || !canvas || !theme || !theme->valid)
        return;
    pthread_mutex_lock(&pop->lock);
    sui_sound_build_items_locked(pop);
    double w = (widthPt > 0) ? (double)widthPt : SUI_SOUND_POPOVER_WIDTH_PT;
    HSUILayoutResult layout;
    memset(&layout, 0, sizeof(layout));
    if (HSUIPopoverLayoutCompute(theme, HM_SHELL_SURFACE_POPOVER, w, pop->items, pop->itemCount,
                                 &layout)) {
        pop->lastLayout = layout;
        (void)HSUIControlsDraw(canvas, theme, pop->items, &pop->lastLayout, &pop->controlsState);
    }
    pthread_mutex_unlock(&pop->lock);
}

static bool sui_sound_pointer_down(void *ctx, double lx, double ly, bool *outCaptured) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop)
        return false;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool redraw = false;
    bool captured = false;

    pthread_mutex_lock(&pop->lock);
    if (pop->lastLayout.valid) {
        sui_sound_build_items_locked(pop);
        redraw = HSUIControlsHandlePointerDown(&pop->lastLayout, pop->items, &pop->controlsState,
                                               ((HSUIPointPt){lx, ly}), &ev);
        captured = (pop->controlsState.capturedIndex >= 0);
        if (captured && pop->controlsState.capturedIndex < (int32_t)pop->itemCount &&
            pop->items[pop->controlsState.capturedIndex].itemId == SUI_SOUND_ITEM_VOLUME) {
            pop->dragging = true;
        }
    }
    pthread_mutex_unlock(&pop->lock);

    if (outCaptured)
        *outCaptured = captured;
    bool applied = sui_sound_apply_event(pop, &ev, false);
    if (ev.kind == HSUIControlEventSliderChanged)
        return applied;
    if (applied)
        redraw = true;
    return redraw;
}

static bool sui_sound_pointer_move(void *ctx, double lx, double ly, bool dragging) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    (void)dragging;
    if (!pop)
        return false;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool redraw = false;

    pthread_mutex_lock(&pop->lock);
    if (pop->lastLayout.valid) {
        sui_sound_build_items_locked(pop);
        redraw = HSUIControlsHandlePointerMove(&pop->lastLayout, pop->items, &pop->controlsState,
                                               ((HSUIPointPt){lx, ly}), &ev);
    }
    pthread_mutex_unlock(&pop->lock);

    bool applied = sui_sound_apply_event(pop, &ev, false);
    if (ev.kind == HSUIControlEventSliderChanged)
        return applied;
    if (applied)
        redraw = true;
    return redraw;
}

static bool sui_sound_pointer_up(void *ctx, double lx, double ly) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop)
        return false;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool redraw = false;
    bool wasDragging = false;
    float finalVol = 0.0f;
    bool finalMuted = false;
    uint32_t devId = 0;

    pthread_mutex_lock(&pop->lock);
    wasDragging = pop->dragging;
    pop->dragging = false;
    if (pop->lastLayout.valid) {
        sui_sound_build_items_locked(pop);
        redraw = HSUIControlsHandlePointerUp(&pop->lastLayout, pop->items, &pop->controlsState,
                                             ((HSUIPointPt){lx, ly}), &ev);
    }
    finalVol = pop->volume;
    finalMuted = pop->muted;
    devId = pop->defaultDeviceId;
    pthread_mutex_unlock(&pop->lock);

    if (sui_sound_apply_event(pop, &ev, true))
        redraw = true;
    if (wasDragging) {
        sui_sound_dispatch_volume_commit(pop, true);
        sui_sound_notify_state_changed(pop, devId, finalVol, finalMuted, false);
    }
    return redraw;
}

static bool sui_sound_scroll(void *ctx, double lx, double ly, double dy) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    if (!pop)
        return false;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;

    pthread_mutex_lock(&pop->lock);
    if (pop->lastLayout.valid) {
        sui_sound_build_items_locked(pop);
        handled = HSUIControlsHandleScroll(&pop->lastLayout, pop->items, &pop->controlsState,
                                           ((HSUIPointPt){lx, ly}), 0.0, dy, &ev);
    }
    pthread_mutex_unlock(&pop->lock);

    if (sui_sound_apply_event(pop, &ev, true))
        handled = true;
    return handled;
}

static bool sui_sound_key_down(void *ctx, uint32_t hidUsage, uint32_t modifiers) {
    SUISoundPopover *pop = (SUISoundPopover *)ctx;
    (void)modifiers;
    if (!pop)
        return false;

    HSUIKeyCode key = sui_sound_map_hid_key(hidUsage);
    if (key == HSUIKeyNone || key == HSUIKeyEscape)
        return false;

    HSUIControlEvent ev;
    memset(&ev, 0, sizeof(ev));
    bool handled = false;

    pthread_mutex_lock(&pop->lock);
    if (pop->lastLayout.valid) {
        sui_sound_build_items_locked(pop);
        if ((key == HSUIKeyLeft || key == HSUIKeyRight) && pop->controlsState.focusedIndex < 0) {
            for (size_t i = 0; i < pop->itemCount; i++) {
                if (pop->items[i].itemId == SUI_SOUND_ITEM_VOLUME) {
                    pop->controlsState.focusedIndex = (int32_t)i;
                    break;
                }
            }
        }
        handled =
            HSUIControlsHandleKeyDown(&pop->lastLayout, pop->items, &pop->controlsState, key, &ev);
    }
    pthread_mutex_unlock(&pop->lock);

    if (sui_sound_apply_event(pop, &ev, true))
        handled = true;
    return handled;
}

SUISoundPopover *SUISoundPopoverCreate(const SUISoundPopoverConfig *config) {
    SUISoundPopover *pop = (SUISoundPopover *)calloc(1, sizeof(SUISoundPopover));
    if (!pop)
        return NULL;

    pthread_mutex_init(&pop->lock, NULL);
    if (config && config->halQueue) {
        pop->halQueue = config->halQueue;
        dispatch_retain(pop->halQueue);
    } else {
        pop->halQueue = dispatch_queue_create("com.edenos.sui.audio-hal", DISPATCH_QUEUE_SERIAL);
    }

    if (config && config->backend) {
        pop->backend = *config->backend;
    }
#ifndef HSUI_HOST_TEST
    if (!pop->backend.listOutputDevices)
        pop->backend.listOutputDevices = sui_hal_list_output_devices;
    if (!pop->backend.getVolumeAndMute)
        pop->backend.getVolumeAndMute = sui_hal_get_vol_mute;
    if (!pop->backend.setVolume)
        pop->backend.setVolume = sui_hal_set_vol;
    if (!pop->backend.setMute)
        pop->backend.setMute = sui_hal_set_mute;
    if (!pop->backend.setDefaultOutputDevice)
        pop->backend.setDefaultOutputDevice = sui_hal_set_default_device;
    if (!pop->backend.openSoundSettings)
        pop->backend.openSoundSettings = sui_hal_open_settings;
#endif

    pop->volume = sui_sound_clamp_vol(config ? config->initialVolume : 0.75f);
    pop->muted = config ? config->initialMuted : false;
    pop->defaultDeviceId = config ? config->initialDeviceId : 0u;
    pop->lastCommittedVol = pop->volume;
    pop->lastStripTier = sui_sound_wave_tier(pop->volume, pop->muted);
    pop->dragThrottleNs = (config && config->dragThrottleNs > 0) ? config->dragThrottleNs
                                                                 : SUI_SOUND_DEFAULT_THROTTLE_NS;

    HSUIControlsStateInit(&pop->controlsState);
    sui_sound_populate_default_device_locked(pop);
    sui_sound_dispatch_refresh(pop);
    return pop;
}

void SUISoundPopoverDestroy(SUISoundPopover *popover) {
    if (!popover)
        return;
    SUISoundPopoverDrainAsyncWork(popover);
    if (popover->halQueue) {
        dispatch_release(popover->halQueue);
        popover->halQueue = NULL;
    }
    pthread_mutex_destroy(&popover->lock);
    free(popover);
}

SUIPopoverProvider SUISoundPopoverMakeProvider(SUISoundPopover *popover) {
    SUIPopoverProvider p;
    memset(&p, 0, sizeof(p));
    p.ctx = popover;
    p.onOpen = sui_sound_on_open;
    p.onClose = sui_sound_on_close;
    p.measure = sui_sound_measure;
    p.draw = sui_sound_draw;
    p.pointerDown = sui_sound_pointer_down;
    p.pointerMove = sui_sound_pointer_move;
    p.pointerUp = sui_sound_pointer_up;
    p.scroll = sui_sound_scroll;
    p.keyDown = sui_sound_key_down;
    return p;
}

bool SUISoundPopoverSyncExternalState(SUISoundPopover *popover, float volume, bool muted) {
    if (!popover)
        return false;
    float clamped = sui_sound_clamp_vol(volume);
    bool changed = false;
    SUIPopoverHost *hostToRedraw = NULL;

    pthread_mutex_lock(&popover->lock);
    if (!popover->dragging) {
        if (fabsf(clamped - popover->volume) > 0.002f || muted != popover->muted) {
            popover->volume = clamped;
            popover->muted = muted;
            popover->lastCommittedVol = clamped;
            popover->lastStripTier = sui_sound_wave_tier(clamped, muted);
            changed = true;
            if (popover->open)
                hostToRedraw = popover->host;
        }
    }
    pthread_mutex_unlock(&popover->lock);

    if (hostToRedraw)
        SUIPopoverHostRequestRedrawAsync(hostToRedraw);
    return changed;
}

void SUISoundPopoverDrainAsyncWork(SUISoundPopover *popover) {
    if (!popover || !popover->halQueue)
        return;
    dispatch_sync(popover->halQueue, ^{
                  });
}

float SUISoundPopoverGetVolume(const SUISoundPopover *popover) {
    return popover ? popover->volume : 0.0f;
}

bool SUISoundPopoverIsMuted(const SUISoundPopover *popover) {
    return popover ? popover->muted : false;
}

bool SUISoundPopoverIsDragging(const SUISoundPopover *popover) {
    if (!popover)
        return false;
    bool d = false;
    pthread_mutex_lock((pthread_mutex_t *)&popover->lock);
    d = popover->dragging;
    pthread_mutex_unlock((pthread_mutex_t *)&popover->lock);
    return d;
}

uint32_t SUISoundPopoverGetDefaultDeviceId(const SUISoundPopover *popover) {
    return popover ? popover->defaultDeviceId : 0u;
}

bool SUISoundPopoverGetLastLayout(const SUISoundPopover *popover, HSUILayoutResult *outLayout) {
    if (!popover || !outLayout || !popover->lastLayout.valid)
        return false;
    *outLayout = popover->lastLayout;
    return true;
}
