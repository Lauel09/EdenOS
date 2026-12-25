/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_SOUND_POPOVER_H
#define SUI_SOUND_POPOVER_H

#include "SUIPopoverHost.h"

#include <HarmonyShellUI/HSUIControls.h>
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_SOUND_MAX_DEVICES 4u
#define SUI_SOUND_POPOVER_WIDTH_PT 268.0

typedef enum SUISoundItemId {
    SUI_SOUND_ITEM_HEADER = 1,
    SUI_SOUND_ITEM_VOLUME = 2,
    SUI_SOUND_ITEM_MUTE = 3,
    SUI_SOUND_ITEM_DEVICES_HEADER = 4,
    SUI_SOUND_ITEM_DEVICE_BASE = 100,
    SUI_SOUND_ITEM_SETTINGS = 200
} SUISoundItemId;

typedef struct SUISoundDevice {
    uint32_t deviceId;
    char name[64];
    bool isDefault;
} SUISoundDevice;

/*
 * Injectable audio backend vtable. NULL fields fall back to the live CoreAudio
 * HAL implementation on EdenOS. Unit tests supply mock callbacks to verify
 * layout, slider drag capture, throttled async commits, mute, and device
 * switching deterministically under ASan/UBSan.
 */
typedef struct SUISoundBackendOps {
    void *ctx;
    size_t (*listOutputDevices)(void *ctx, SUISoundDevice *outDevices, size_t maxDevices);
    bool (*getVolumeAndMute)(void *ctx, uint32_t deviceId, float *outVolume, bool *outMuted);
    bool (*setVolume)(void *ctx, uint32_t deviceId, float volume);
    bool (*setMute)(void *ctx, uint32_t deviceId, bool muted);
    bool (*setDefaultOutputDevice)(void *ctx, uint32_t deviceId);
    void (*openSoundSettings)(void *ctx);
    void (*onStateChanged)(void *ctx, uint32_t deviceId, float volume, bool muted,
                           bool stripRedrawNeeded);
} SUISoundBackendOps;

typedef struct SUISoundPopoverConfig {
    const SUISoundBackendOps *backend; /* NULL = live CoreAudio HAL backend */
    dispatch_queue_t halQueue;         /* NULL = private serial queue */
    float initialVolume;
    bool initialMuted;
    uint32_t initialDeviceId;
    uint64_t dragThrottleNs; /* 0 = default 33ms */
} SUISoundPopoverConfig;

typedef struct SUISoundPopover SUISoundPopover;

SUISoundPopover *SUISoundPopoverCreate(const SUISoundPopoverConfig *config);
void SUISoundPopoverDestroy(SUISoundPopover *popover);

/* Build the SUIPopoverProvider struct for SUIPopoverHostRegister(). */
SUIPopoverProvider SUISoundPopoverMakeProvider(SUISoundPopover *popover);

/*
 * Sync an external CoreAudio HAL change (hardware volume key, System Settings,
 * or IPC action) into the popover. Ignored while the user is actively dragging
 * the slider or when the state already matches, avoiding redundant repaints.
 * Returns true if the popover's displayed state changed and an async redraw was
 * requested.
 */
bool SUISoundPopoverSyncExternalState(SUISoundPopover *popover, float volume, bool muted);

/* Wait for any queued async HAL work to finish (for shutdown & unit tests). */
void SUISoundPopoverDrainAsyncWork(SUISoundPopover *popover);

/* State & layout inspection (for unit tests and offscreen render harness). */
float SUISoundPopoverGetVolume(const SUISoundPopover *popover);
bool SUISoundPopoverIsMuted(const SUISoundPopover *popover);
bool SUISoundPopoverIsDragging(const SUISoundPopover *popover);
uint32_t SUISoundPopoverGetDefaultDeviceId(const SUISoundPopover *popover);
bool SUISoundPopoverGetLastLayout(const SUISoundPopover *popover, HSUILayoutResult *outLayout);

#ifdef __cplusplus
}
#endif

#endif /* SUI_SOUND_POPOVER_H */
