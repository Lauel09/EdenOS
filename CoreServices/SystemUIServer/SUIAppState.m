/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import <CoreUI/HarmonyTheme.h>

#include "SUIAppState.h"
#include "Popups/SUIHudOSD.h"
#include "Popups/SUIPopoverHost.h"
#include "Popups/SUISoundPopover.h"
#include "Popups/SUIWiFiPopover.h"
#include "Popups/SUIClockPopover.h"
#include "Popups/SUIAppearancePopover.h"
#include "eden_hidd_fnkeys.h"
#include "IOKit/graphics/IOGraphicsBrightness.h"

#include <IOKit/IOKitLib.h>
#include <IOKit/IOMessage.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <limits.h>
#include <math.h>
#include <net/if.h>
#include <netinet/in.h>
#include <notify.h>
#include <servers/bootstrap.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#include <SystemConfiguration/SCDynamicStore.h>

extern char **environ;
extern int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode);

extern IOReturn IODisplayGetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float *value);
extern IOReturn IODisplaySetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float value);

#define SUI_BRIGHTNESS_DOMAIN CFSTR("com.apple.windowserver")
#define SUI_BRIGHTNESS_PREF_KEY CFSTR("EdenDisplayBrightness")
#define SUI_BRIGHTNESS_PARAM_KEY CFSTR("brightness") /* kIODisplayBrightnessKey */
#define SUI_BRIGHTNESS_SETTLE_S 0.5
#define SUI_BRIGHTNESS_RESTORE_SUPPRESS_NS 500000000ULL
#define SUI_BRIGHTNESS_EPSILON 0.0005f
#define SUI_BRIGHTNESS_MAX_WATCHED 8

typedef struct {
    io_service_t service;
    io_object_t interest;
} SUIWatchedDisplay;

typedef struct {
    IONotificationPortRef notify_port;
    CFRunLoopSourceRef notify_source;
    CFRunLoopRef runloop;
    io_iterator_t publish_iter;
    io_iterator_t terminate_iter;
    SUIWatchedDisplay watched[SUI_BRIGHTNESS_MAX_WATCHED];
    io_service_t active;
    CFRunLoopTimerRef timer;
    bool applied;
    bool have_value;
    uint64_t restore_suppress_until_ns;
    float persisted;
    float last_seen;
} SUIBrightnessState;

static SUIBrightnessState g_brightness = {
    .publish_iter = IO_OBJECT_NULL,
    .terminate_iter = IO_OBJECT_NULL,
    .active = IO_OBJECT_NULL,
};

static void sui_brightness_timer_cb(CFRunLoopTimerRef timer, void *info);
static void sui_brightness_pick_active(void);
static uint64_t sui_mono_now_ns(void);

static float sui_brightness_clamp(float value) {
    if (value < 0.0f)
        return 0.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

static bool sui_brightness_read(io_service_t service, float *outValue) {
    float value = 0.0f;
    if (service == IO_OBJECT_NULL)
        return false;
    if (IODisplayGetFloatParameter(service, 0, SUI_BRIGHTNESS_PARAM_KEY, &value) != kIOReturnSuccess)
        return false;
    if (outValue)
        *outValue = sui_brightness_clamp(value);
    return true;
}

static bool sui_brightness_load_saved(float *outValue) {
    CFPreferencesSynchronize(SUI_BRIGHTNESS_DOMAIN, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef prop =
        CFPreferencesCopyValue(SUI_BRIGHTNESS_PREF_KEY, SUI_BRIGHTNESS_DOMAIN,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (!prop)
        return false;
    bool ok = false;
    if (CFGetTypeID(prop) == CFNumberGetTypeID()) {
        double value = 0.0;
        if (CFNumberGetValue((CFNumberRef)prop, kCFNumberDoubleType, &value) && isfinite(value)) {
            *outValue = sui_brightness_clamp((float)value);
            ok = true;
        }
    }
    CFRelease(prop);
    return ok;
}

static void sui_brightness_save(float value) {
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberFloatType, &value);
    if (!num)
        return;
    CFPreferencesSetValue(SUI_BRIGHTNESS_PREF_KEY, num, SUI_BRIGHTNESS_DOMAIN,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(SUI_BRIGHTNESS_DOMAIN, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFRelease(num);
}

static void sui_brightness_cancel_timer(void) {
    if (g_brightness.timer == NULL)
        return;
    CFRunLoopTimerRef timer = g_brightness.timer;
    g_brightness.timer = NULL;
    CFRunLoopTimerInvalidate(timer);
    if (g_brightness.runloop != NULL)
        CFRunLoopRemoveTimer(g_brightness.runloop, timer, kCFRunLoopDefaultMode);
    CFRelease(timer);
}

static void sui_brightness_arm_timer(void) {
    if (g_sui.main_runloop == NULL)
        return;
    CFAbsoluteTime fire_at = CFAbsoluteTimeGetCurrent() + SUI_BRIGHTNESS_SETTLE_S;
    if (g_brightness.timer != NULL) {
        CFRunLoopTimerSetNextFireDate(g_brightness.timer, fire_at);
        return;
    }
    CFRunLoopTimerRef timer =
        CFRunLoopTimerCreate(kCFAllocatorDefault, fire_at, 0, 0, 0, sui_brightness_timer_cb, NULL);
    if (timer == NULL)
        return;
    CFRunLoopAddTimer(g_sui.main_runloop, timer, kCFRunLoopDefaultMode);
    g_brightness.timer = timer;
}

static void sui_brightness_timer_cb(CFRunLoopTimerRef timer, void *info) {
    (void)info;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (g_brightness.timer == timer) {
        CFRunLoopTimerInvalidate(timer);
        if (g_brightness.runloop != NULL)
            CFRunLoopRemoveTimer(g_brightness.runloop, timer, kCFRunLoopDefaultMode);
        CFRelease(timer);
        g_brightness.timer = NULL;
    }
    if (g_brightness.have_value &&
        fabsf(g_brightness.last_seen - g_brightness.persisted) > SUI_BRIGHTNESS_EPSILON) {
        sui_brightness_save(g_brightness.last_seen);
        g_brightness.persisted = g_brightness.last_seen;
    }
    [pool release];
}

static void sui_brightness_observe(float current) {
    if (!g_brightness.have_value)
        return;
    current = sui_brightness_clamp(current);
    bool changed = (fabsf(current - g_brightness.last_seen) > SUI_BRIGHTNESS_EPSILON);
    if (changed) {
        g_brightness.last_seen = current;
        sui_brightness_arm_timer();
    }
    uint64_t now = sui_mono_now_ns();
    bool restoring_echo = (g_brightness.restore_suppress_until_ns != 0 &&
                           now < g_brightness.restore_suppress_until_ns);
    if (restoring_echo && !changed)
        return;
    g_brightness.restore_suppress_until_ns = 0;
    if (g_brightness.applied && g_sui.hud_osd != NULL)
        SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_DISPLAY_BRIGHTNESS, current, false);
}

static uint64_t sui_mono_now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sui_post_notify_state(const char *topic, uint64_t state) {
    int tok = -1;
    if (notify_register_check(topic, &tok) == NOTIFY_STATUS_OK && tok >= 0) {
        (void)notify_set_state(tok, state);
        (void)notify_cancel(tok);
    }
    (void)notify_post(topic);
}

void sui_brightness_step_and_osd(int direction) {
    if (direction == 0)
        return;
    uint64_t now = sui_mono_now_ns();
    if (g_brightness.active == IO_OBJECT_NULL)
        sui_brightness_pick_active();
    if (g_brightness.active == IO_OBJECT_NULL)
        return;

    float cur = g_brightness.last_seen;
    if (!sui_brightness_read(g_brightness.active, &cur))
        return;
    /* Dedupe against an immediate kernel IOHIDSystem step within 120ms. */
    if (g_sui.last_brightness_key_ns != 0 && now >= g_sui.last_brightness_key_ns &&
        (now - g_sui.last_brightness_key_ns) < 120000000ULL &&
        fabsf(cur - g_brightness.last_seen) > SUI_BRIGHTNESS_EPSILON) {
        g_brightness.last_seen = cur;
        g_sui.last_brightness_key_ns = now;
        if (g_sui.hud_osd != NULL)
            SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_DISPLAY_BRIGHTNESS, cur, false);
        return;
    }

    int32_t cur_i = (int32_t)llroundf(sui_brightness_clamp(cur) * 100.0f);
    int32_t next_i = IODisplayBrightnessStepValue(cur_i, 0, 100, direction, 0);
    float next_f = sui_brightness_clamp((float)next_i / 100.0f);
    g_brightness.restore_suppress_until_ns = 0;
    if (IODisplaySetFloatParameter(g_brightness.active, 0, SUI_BRIGHTNESS_PARAM_KEY, next_f) ==
        kIOReturnSuccess) {
        g_brightness.last_seen = next_f;
        g_sui.last_brightness_key_ns = now;
        sui_brightness_arm_timer();
        if (g_sui.hud_osd != NULL)
            SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_DISPLAY_BRIGHTNESS, next_f, false);
    } else if (fabsf(next_f - cur) <= SUI_BRIGHTNESS_EPSILON) {
        g_sui.last_brightness_key_ns = now;
        if (g_sui.hud_osd != NULL)
            SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_DISPLAY_BRIGHTNESS, next_f, false);
    }
}

void sui_volume_step_and_osd(int direction, bool toggle_mute) {
    float cur_vol = 0.75f;
    int cur_muted = 0;
    pthread_mutex_lock(&g_sui.lock);
    cur_vol = g_sui.audio_vol;
    cur_muted = g_sui.audio_muted;
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.audio_dev != kAudioObjectUnknown)
        sui_read_audio_state(g_sui.audio_dev, &cur_vol, &cur_muted);

    if (toggle_mute) {
        int next_muted = cur_muted ? 0 : 1;
        if (sui_set_hal_mute(next_muted) != 0) {
            pthread_mutex_lock(&g_sui.lock);
            g_sui.audio_muted = next_muted;
            cur_vol = g_sui.audio_vol;
            sui_render_locked();
            pthread_mutex_unlock(&g_sui.lock);
        }
        if (g_sui.hud_osd != NULL) {
            SUIHudOSDShow(g_sui.hud_osd, next_muted ? SUI_HUD_MUTE : SUI_HUD_VOLUME, cur_vol,
                          next_muted != 0);
        }
        return;
    }

    const float step = 1.0f / 16.0f;
    float next_vol = cur_vol + (direction > 0 ? step : -step);
    if (next_vol < 0.0f)
        next_vol = 0.0f;
    if (next_vol > 1.0f)
        next_vol = 1.0f;
    /* Snap cleanly to 1/16 grid (matches macOS 16-bar HUD). */
    next_vol = roundf(next_vol * 16.0f) / 16.0f;
    bool next_muted = (next_vol <= 0.001f);
    if (direction > 0 && cur_muted)
        (void)sui_set_hal_mute(0);
    if (sui_set_hal_volume(next_vol) != 0) {
        pthread_mutex_lock(&g_sui.lock);
        g_sui.audio_vol = next_vol;
        g_sui.audio_muted = next_muted ? 1 : 0;
        sui_render_locked();
        pthread_mutex_unlock(&g_sui.lock);
    } else if (next_muted && !cur_muted) {
        (void)sui_set_hal_mute(1);
    }
    if (g_sui.hud_osd != NULL) {
        SUIHudOSDShow(g_sui.hud_osd, next_muted ? SUI_HUD_MUTE : SUI_HUD_VOLUME, next_vol,
                      next_muted);
    }
}

static bool sui_has_kbd_backlight_service(void) {
    static const char *const kClasses[] = {"EdenKeyboardBacklight", "AppleSMC", NULL};
    for (int i = 0; kClasses[i] != NULL; i++) {
        CFMutableDictionaryRef match = IOServiceMatching(kClasses[i]);
        if (!match)
            continue;
        io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault, match);
        if (svc != IO_OBJECT_NULL) {
            IOObjectRelease(svc);
            return true;
        }
    }
    return false;
}

void sui_handle_media_key(int media_action, bool down) {
    if (!down)
        return;
    switch ((eden_hidd_media_action_t)media_action) {
    case EDEN_MEDIA_BRIGHTNESS_UP:
        sui_brightness_step_and_osd(+1);
        break;
    case EDEN_MEDIA_BRIGHTNESS_DOWN:
        sui_brightness_step_and_osd(-1);
        break;
    case EDEN_MEDIA_VOLUME_UP:
        sui_volume_step_and_osd(+1, false);
        break;
    case EDEN_MEDIA_VOLUME_DOWN:
        sui_volume_step_and_osd(-1, false);
        break;
    case EDEN_MEDIA_MUTE:
        sui_volume_step_and_osd(0, true);
        break;
    case EDEN_MEDIA_KBD_BRIGHTNESS_UP:
    case EDEN_MEDIA_KBD_BRIGHTNESS_DOWN:
    case EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE: {
        if (!sui_has_kbd_backlight_service())
            break;
        float lvl = g_sui.kbd_backlight_level;
        if (media_action == EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE) {
            lvl = (lvl > 0.01f) ? 0.0f : 0.75f;
        } else {
            float delta = (media_action == EDEN_MEDIA_KBD_BRIGHTNESS_UP) ? (1.0f / 16.0f)
                                                                       : -(1.0f / 16.0f);
            lvl = roundf((lvl + delta) * 16.0f) / 16.0f;
            if (lvl < 0.0f)
                lvl = 0.0f;
            if (lvl > 1.0f)
                lvl = 1.0f;
        }
        g_sui.kbd_backlight_level = lvl;
        sui_post_notify_state("org.edenos.kbdbacklight.step", (uint64_t)llroundf(lvl * 100.0f));
        if (g_sui.hud_osd != NULL)
            SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_KEYBOARD_BRIGHTNESS, lvl, lvl <= 0.001f);
        break;
    }
    case EDEN_MEDIA_PLAY_PAUSE:
    case EDEN_MEDIA_NEXT_TRACK:
    case EDEN_MEDIA_PREV_TRACK:
    case EDEN_MEDIA_FAST_FORWARD:
    case EDEN_MEDIA_REWIND: {
        int nx = eden_hidd_media_to_nx_keytype((eden_hidd_media_action_t)media_action);
        if (nx >= 0)
            sui_post_notify_state("org.edenos.media.key", (uint64_t)(uint32_t)nx);
        break;
    }
    case EDEN_MEDIA_SPOTLIGHT:
        (void)notify_post("org.edenos.beacon.toggle");
        break;
    case EDEN_MEDIA_MISSION_CONTROL:
        (void)notify_post("org.edenos.compositor.missionControl");
        break;
    case EDEN_MEDIA_LAUNCHPAD:
        (void)notify_post("org.edenos.dock.launchpad");
        break;
    default:
        break;
    }
}

static void sui_brightness_unselect(void) {
    sui_brightness_cancel_timer();
    if (g_brightness.have_value &&
        fabsf(g_brightness.last_seen - g_brightness.persisted) > SUI_BRIGHTNESS_EPSILON) {
        sui_brightness_save(g_brightness.last_seen);
        g_brightness.persisted = g_brightness.last_seen;
    }
    g_brightness.active = IO_OBJECT_NULL;
    g_brightness.applied = false;
    g_brightness.have_value = false;
    g_brightness.restore_suppress_until_ns = 0;
    g_brightness.persisted = 0.0f;
    g_brightness.last_seen = 0.0f;
}

static void sui_brightness_select(io_service_t service, float current) {
    float saved = 0.0f;

    g_brightness.active = service;
    if (sui_brightness_load_saved(&saved)) {
        (void)IODisplaySetFloatParameter(service, 0, SUI_BRIGHTNESS_PARAM_KEY, saved);
        g_brightness.persisted = saved;
        g_brightness.last_seen = saved;
        g_brightness.restore_suppress_until_ns =
            sui_mono_now_ns() + SUI_BRIGHTNESS_RESTORE_SUPPRESS_NS;
    } else {
        current = sui_brightness_clamp(current);
        g_brightness.persisted = current;
        g_brightness.last_seen = current;
        g_brightness.restore_suppress_until_ns = 0;
    }
    g_brightness.have_value = true;
    g_brightness.applied = true;
}

static void sui_brightness_pick_active(void) {
    if (g_brightness.active != IO_OBJECT_NULL)
        return;
    for (unsigned i = 0; i < SUI_BRIGHTNESS_MAX_WATCHED; i++) {
        float value = 0.0f;
        if (g_brightness.watched[i].service != IO_OBJECT_NULL &&
            sui_brightness_read(g_brightness.watched[i].service, &value)) {
            sui_brightness_select(g_brightness.watched[i].service, value);
            return;
        }
    }
}

static void sui_brightness_remove_watch(io_service_t service) {
    if (service == g_brightness.active)
        sui_brightness_unselect();
    for (unsigned i = 0; i < SUI_BRIGHTNESS_MAX_WATCHED; i++) {
        if (g_brightness.watched[i].service != service)
            continue;
        if (g_brightness.watched[i].interest != IO_OBJECT_NULL) {
            IOObjectRelease(g_brightness.watched[i].interest);
            g_brightness.watched[i].interest = IO_OBJECT_NULL;
        }
        IOObjectRelease(g_brightness.watched[i].service);
        g_brightness.watched[i].service = IO_OBJECT_NULL;
        break;
    }
    sui_brightness_pick_active();
}

static void sui_brightness_interest_cb(void *refcon, io_service_t service, uint32_t messageType,
                                       void *messageArgument) {
    (void)refcon;
    (void)messageArgument;
    if (service == IO_OBJECT_NULL)
        return;
    if (messageType == kIOMessageServiceIsTerminated) {
        if (service == g_brightness.active)
            sui_brightness_unselect();
        return;
    }
    if (messageType != kIOMessageServicePropertyChange)
        return;
    if (service == g_brightness.active) {
        float value = 0.0f;
        if (sui_brightness_read(service, &value))
            sui_brightness_observe(value);
        else {
            sui_brightness_unselect();
            sui_brightness_pick_active();
        }
    } else if (g_brightness.active == IO_OBJECT_NULL) {
        float value = 0.0f;
        if (sui_brightness_read(service, &value))
            sui_brightness_select(service, value);
    }
}

static bool sui_brightness_add_watch(io_service_t service) {
    if (service == IO_OBJECT_NULL || g_brightness.notify_port == NULL)
        return false;
    unsigned slot = SUI_BRIGHTNESS_MAX_WATCHED;
    for (unsigned i = 0; i < SUI_BRIGHTNESS_MAX_WATCHED; i++) {
        if (g_brightness.watched[i].service == service)
            return false;
        if (g_brightness.watched[i].service == IO_OBJECT_NULL && slot == SUI_BRIGHTNESS_MAX_WATCHED)
            slot = i;
    }
    if (slot == SUI_BRIGHTNESS_MAX_WATCHED)
        return false;
    io_object_t interest = IO_OBJECT_NULL;
    if (IOServiceAddInterestNotification(g_brightness.notify_port, service, kIOGeneralInterest,
                                         sui_brightness_interest_cb, NULL,
                                         &interest) != KERN_SUCCESS ||
        interest == IO_OBJECT_NULL)
        return false;
    g_brightness.watched[slot].service = service;
    g_brightness.watched[slot].interest = interest;
    if (g_brightness.active == IO_OBJECT_NULL) {
        float value = 0.0f;
        if (sui_brightness_read(service, &value))
            sui_brightness_select(service, value);
    }
    return true;
}

static void sui_brightness_publish_cb(void *refcon, io_iterator_t iterator) {
    (void)refcon;
    io_service_t service;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        if (!sui_brightness_add_watch(service))
            IOObjectRelease(service);
    }
    sui_brightness_pick_active();
}

static void sui_brightness_terminate_cb(void *refcon, io_iterator_t iterator) {
    (void)refcon;
    io_service_t service;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        sui_brightness_remove_watch(service);
        IOObjectRelease(service);
    }
}

void sui_start_brightness_persistence(void) {
    if (g_brightness.notify_port != NULL)
        return;
    if (g_sui.main_runloop == NULL)
        return;
    IONotificationPortRef port = IONotificationPortCreate(kIOMasterPortDefault);
    if (port == NULL)
        return;
    CFRunLoopSourceRef source = IONotificationPortGetRunLoopSource(port);
    if (source != NULL)
        CFRunLoopAddSource(g_sui.main_runloop, source, kCFRunLoopDefaultMode);
    g_brightness.notify_port = port;
    g_brightness.notify_source = source;
    g_brightness.runloop = g_sui.main_runloop;

    CFMutableDictionaryRef match_pub = IOServiceMatching("IODisplay");
    if (match_pub && IOServiceAddMatchingNotification(port, kIOFirstMatchNotification, match_pub,
                                                      sui_brightness_publish_cb, NULL,
                                                      &g_brightness.publish_iter) == KERN_SUCCESS) {
        sui_brightness_publish_cb(NULL, g_brightness.publish_iter);
    }
    CFMutableDictionaryRef match_term = IOServiceMatching("IODisplay");
    if (match_term && IOServiceAddMatchingNotification(
                          port, kIOTerminatedNotification, match_term, sui_brightness_terminate_cb,
                          NULL, &g_brightness.terminate_iter) == KERN_SUCCESS) {
        sui_brightness_terminate_cb(NULL, g_brightness.terminate_iter);
    }
}

void sui_stop_brightness_persistence(void) {
    sui_brightness_cancel_timer();
    if (g_brightness.have_value && g_brightness.active != IO_OBJECT_NULL) {
        float current = 0.0f;
        if (sui_brightness_read(g_brightness.active, &current))
            g_brightness.last_seen = current;
    }
    if (g_brightness.have_value &&
        fabsf(g_brightness.last_seen - g_brightness.persisted) > SUI_BRIGHTNESS_EPSILON) {
        sui_brightness_save(g_brightness.last_seen);
        g_brightness.persisted = g_brightness.last_seen;
    }
    for (unsigned i = 0; i < SUI_BRIGHTNESS_MAX_WATCHED; i++) {
        if (g_brightness.watched[i].interest != IO_OBJECT_NULL)
            IOObjectRelease(g_brightness.watched[i].interest);
        if (g_brightness.watched[i].service != IO_OBJECT_NULL)
            IOObjectRelease(g_brightness.watched[i].service);
        g_brightness.watched[i].interest = IO_OBJECT_NULL;
        g_brightness.watched[i].service = IO_OBJECT_NULL;
    }
    if (g_brightness.publish_iter != IO_OBJECT_NULL) {
        IOObjectRelease(g_brightness.publish_iter);
        g_brightness.publish_iter = IO_OBJECT_NULL;
    }
    if (g_brightness.terminate_iter != IO_OBJECT_NULL) {
        IOObjectRelease(g_brightness.terminate_iter);
        g_brightness.terminate_iter = IO_OBJECT_NULL;
    }
    if (g_brightness.notify_port != NULL) {
        if (g_brightness.runloop != NULL && g_brightness.notify_source != NULL)
            CFRunLoopRemoveSource(g_brightness.runloop, g_brightness.notify_source,
                                  kCFRunLoopDefaultMode);
        IONotificationPortDestroy(g_brightness.notify_port);
        g_brightness.notify_port = NULL;
        g_brightness.notify_source = NULL;
        g_brightness.runloop = NULL;
    }
    g_brightness.active = IO_OBJECT_NULL;
    g_brightness.applied = false;
    g_brightness.have_value = false;
    g_brightness.persisted = 0.0f;
    g_brightness.last_seen = 0.0f;
}

SUIAppState g_sui = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .next_item_id = 1,
    .pop_y = SUI_STRIP_H + 4,
    .disp_w_px = (int)CA_DEFAULT_DISP_WIDTH,
    .disp_h_px = (int)CA_DEFAULT_DISP_HEIGHT,
    .disp_w = (int)CA_DEFAULT_DISP_WIDTH,
    .disp_h = (int)CA_DEFAULT_DISP_HEIGHT,
    .strip_x = (int)CA_DEFAULT_DISP_WIDTH,
    .strip_w = 0,
    .scale = 1.0,
    .scale_i = 1,
    .last_sls_dark = -1,
    .harmony_family = CUIHarmonyThemeFamilyModern,
    .harmony_accent = CUIHarmonyAccentTeal,
    .harmony_blur = 0,
    .harmony_notify_tok = -1,
    .display_geom_notify_tok = -1,
    .menubar_state_notify_tok = -1,
    .window_list_notify_tok = -1,
    .grab_dismiss_notify_tok = -1,
    .server_restart_notify_tok = -1,
    .clock_change_notify_tok = -1,
    .eden_clock_change_notify_tok = -1,
    .tz_change_notify_tok = -1,
    .eden_tz_change_notify_tok = -1,
    .wake_notify_tok = -1,
    .eden_wake_notify_tok = -1,
    .locked = false,
    .clock_str = "Sat 12:00 AM",
    .date_str = "Saturday, January 1, 2026",
    .tz_str = "UTC",
    .ipv4_str = "Not Connected",
    .if_name = "en0",
    .dns_str = "None",
    .audio_dev = kAudioObjectUnknown,
    .audio_vol = 0.75f,
};

void SUIAppStateInit(void) {
    sui_menu_store_init(&g_sui.app_menus);
    if (g_sui.ui_queue == NULL) {
        g_sui.ui_queue =
            dispatch_queue_create("com.edenos.systemuiserver.ui", DISPATCH_QUEUE_SERIAL);
    }
    HSUITheme loaded;
    memset(&loaded, 0, sizeof(loaded));
    if (HSUIThemeLoadCurrent(&loaded)) {
        g_sui.hsui_theme = loaded;
        g_sui.hsui_theme_valid = true;
    }
}

void SUIAppStateDestroy(void) {
    sui_stop_brightness_persistence();
    sui_menu_store_destroy(&g_sui.app_menus);
    if (g_sui.status_strip != NULL) {
        SUIStatusStripDestroy(g_sui.status_strip);
        g_sui.status_strip = NULL;
    }
    if (g_sui.theme_observer != NULL) {
        HSUIThemeObserverDestroy(g_sui.theme_observer);
        g_sui.theme_observer = NULL;
    }
    if (g_sui.popover_host != NULL) {
        SUIPopoverHostDestroy(g_sui.popover_host);
        g_sui.popover_host = NULL;
    }
    if (g_sui.sound_popover != NULL) {
        SUISoundPopoverDestroy(g_sui.sound_popover);
        g_sui.sound_popover = NULL;
    }
    if (g_sui.wifi_popover != NULL) {
        SUIWiFiPopoverDestroy(g_sui.wifi_popover);
        g_sui.wifi_popover = NULL;
    }
    if (g_sui.clock_popover != NULL) {
        SUIClockPopoverDestroy(g_sui.clock_popover);
        g_sui.clock_popover = NULL;
    }
    if (g_sui.appearance_popover != NULL) {
        SUIAppearancePopoverDestroy(g_sui.appearance_popover);
        g_sui.appearance_popover = NULL;
    }
    if (g_sui.ui_queue != NULL) {
        dispatch_release(g_sui.ui_queue);
        g_sui.ui_queue = NULL;
    }
}

int sui_refresh_carender_port(void) {
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) != KERN_SUCCESS ||
        fresh == MACH_PORT_NULL)
        return -1;
    if (g_sui.carender != MACH_PORT_NULL && g_sui.carender != fresh)
        mach_port_deallocate(mach_task_self(), g_sui.carender);
    g_sui.carender = fresh;
    return 0;
}

pid_t sui_find_running_pid(const char *app_name, const char *exec_name) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(sz / sizeof(struct kinfo_proc));
    pid_t my_pid = getpid();
    pid_t found = 0;
    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid)
            continue;
        const char *comm = procs[i].kp_proc.p_comm;
        if (!comm[0])
            continue;
        if ((app_name && app_name[0] && strcasecmp(comm, app_name) == 0) ||
            (exec_name && exec_name[0] && strcasecmp(comm, exec_name) == 0)) {
            found = p;
            break;
        }
    }
    free(procs);
    return found;
}

int sui_focus_app_window(const char *title_primary, const char *title_alt, uint32_t *out_wid) {
    if (out_wid)
        *out_wid = 0;
    if (g_sui.carender == MACH_PORT_NULL && sui_refresh_carender_port() != 0)
        return -1;

    uint32_t target_wid = 0;
    mach_port_t lrep = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &lrep) == KERN_SUCCESS) {
        ca_msg_win_list_req_t lreq;
        memset(&lreq, 0, sizeof(lreq));
        lreq.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        lreq.header.msgh_size = sizeof(lreq);
        lreq.header.msgh_remote_port = g_sui.carender;
        lreq.header.msgh_local_port = lrep;
        lreq.header.msgh_id = CA_MSG_WIN_LIST;
        if (mach_msg(&lreq.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(lreq), 0,
                     MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
            union {
                ca_msg_win_list_rep_t rep;
                unsigned char raw[4096];
            } rbuf;
            memset(&rbuf, 0, sizeof(rbuf));
            if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), lrep,
                         1000, MACH_PORT_NULL) == KERN_SUCCESS &&
                rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 && rbuf.rep.status == 0) {
                uint32_t n = rbuf.rep.count;
                if (n > CA_WIN_LIST_MAX)
                    n = CA_WIN_LIST_MAX;
                for (uint32_t i = 0; i < n; i++) {
                    const ca_win_info_t *wi = &rbuf.rep.wins[i];
                    if (wi->wid == 0 || wi->level >= 20 || !wi->title[0])
                        continue;
                    if ((title_primary &&
                         strncasecmp(wi->title, title_primary, strlen(title_primary)) == 0) ||
                        (title_alt && strncasecmp(wi->title, title_alt, strlen(title_alt)) == 0)) {
                        target_wid = wi->wid;
                        break;
                    }
                }
            }
        }
        mach_port_destroy(mach_task_self(), lrep);
    }

    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_sui.carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_ACTIVATE;
    req.wid = target_wid;
    req.unminimize = 1;
    if (title_primary && title_primary[0])
        strncpy(req.title, title_primary, CA_TITLE_MAX - 1);

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_activate_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1000, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
            if (out_wid)
                *out_wid = rbuf.rep.wid ? rbuf.rep.wid : target_wid;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

extern void LSRecentItemsAddApplication(CFStringRef path);

static void sui_record_recent_app_launch(const char *path) {
    if (!path || !path[0])
        return;
    char bundle[PATH_MAX];
    const char *marker = strstr(path, "/Contents/MacOS/");
    size_t len = marker ? (size_t)(marker - path) : strlen(path);
    while (len > 1 && path[len - 1] == '/')
        len--;
    if (len == 0 || len >= sizeof(bundle))
        return;
    memcpy(bundle, path, len);
    bundle[len] = '\0';
    if (access(bundle, F_OK) != 0)
        return;
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, bundle, kCFStringEncodingUTF8);
    if (s) {
        LSRecentItemsAddApplication(s);
        CFRelease(s);
    }
}

int sui_spawn_app_async(const char *const *candidates) {
    if (!candidates)
        return -1;
    for (int i = 0; candidates[i] != NULL; i++) {
        const char *path = candidates[i];
        if (access(path, X_OK) != 0)
            continue;
        pid_t pid = 0;
        char *argv[2] = {(char *)path, NULL};
        int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
        if (rc == 0) {
            sui_record_recent_app_launch(path);
            fprintf(stderr, "SYSTEMUISERVER: launched '%s' pid=%d\n", path, (int)pid);
            return 0;
        }
        fprintf(stderr, "SYSTEMUISERVER: posix_spawn('%s') failed rc=%d\n", path, rc);
    }
    return -1;
}

static const char *const kSettingsPaths[] = {
    "/System/Applications/System Settings.app/Contents/MacOS/System Settings",
    "/Applications/System Settings.app/Contents/MacOS/System Settings",
    "/System/Applications/SystemSettings.app/Contents/MacOS/SystemSettings",
    "/Applications/SystemSettings.app/Contents/MacOS/SystemSettings",
    NULL,
};

static void sui_settings_post_pane(const char *pane) {
    if (!pane || !pane[0])
        return;
    @autoreleasepool {
        NSString *paneStr = [NSString stringWithUTF8String:pane];
        if (paneStr.length == 0)
            return;
        [[NSDistributedNotificationCenter defaultCenter]
            postNotificationName:@"com.edenos.SystemSettings.SelectPane"
                          object:paneStr
                        userInfo:@{@"pane" : paneStr}
              deliverImmediately:YES];
    }
    fprintf(stderr, "SYSTEMUISERVER: posted Settings pane '%s'\n", pane);
}

static int sui_spawn_settings_page(const char *const *candidates, const char *pane) {
    if (!candidates)
        return -1;
    for (int i = 0; candidates[i] != NULL; i++) {
        const char *path = candidates[i];
        if (access(path, X_OK) != 0)
            continue;
        pid_t pid = 0;
        char *argvNoPane[2] = {(char *)path, NULL};
        char *argvWithPane[4] = {(char *)path, "--pane", (char *)pane, NULL};
        char **argv = (pane && pane[0]) ? argvWithPane : argvNoPane;
        int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
        if (rc == 0) {
            sui_record_recent_app_launch(path);
            if (pane && pane[0])
                fprintf(stderr, "SYSTEMUISERVER: launched '%s' pid=%d pane='%s'\n", path, (int)pid,
                        pane);
            else
                fprintf(stderr, "SYSTEMUISERVER: launched '%s' pid=%d\n", path, (int)pid);
            return 0;
        }
        fprintf(stderr, "SYSTEMUISERVER: posix_spawn('%s') failed rc=%d\n", path, rc);
    }
    return -1;
}

int sui_launch_or_focus_settings(const char *const *candidates) {
    pid_t existing = sui_find_running_pid("System Settings", "SystemSettings");
    if (existing > 0) {
        uint32_t wid = 0;
        int rc = sui_focus_app_window("System Settings", "SystemSettings", &wid);
        fprintf(stderr, "SYSTEMUISERVER: focused existing 'System Settings' pid=%d wid=%u rc=%d\n",
                (int)existing, wid, rc);
        return 0;
    }
    return sui_spawn_settings_page(candidates, NULL);
}

int sui_open_system_settings_page(const char *pane) {
    pid_t existing = sui_find_running_pid("System Settings", "SystemSettings");
    if (existing > 0) {
        if (pane && pane[0])
            sui_settings_post_pane(pane);
        uint32_t wid = 0;
        int rc = sui_focus_app_window("System Settings", "SystemSettings", &wid);
        fprintf(
            stderr,
            "SYSTEMUISERVER: focused existing 'System Settings' pid=%d wid=%u rc=%d pane='%s'\n",
            (int)existing, wid, rc, (pane && pane[0]) ? pane : "");
        return 0;
    }
    return sui_spawn_settings_page(kSettingsPaths, pane);
}

int sui_open_system_settings(void) {
    return sui_open_system_settings_page(NULL);
}

int sui_query_display_geometry(int *out_w_px, int *out_h_px, double *out_scale) {
    if (g_sui.carender == MACH_PORT_NULL && sui_refresh_carender_port() != 0)
        return -1;
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS)
        return -1;

    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_sui.carender;
    u.req.header.msgh_local_port = rp;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;
    kern_return_t kr =
        mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), rp, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), rp);
    if (kr != KERN_SUCCESS) {
        if (kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT)
            (void)sui_refresh_carender_port();
        return -1;
    }
    if (u.rep.disp_width == 0 || u.rep.disp_height == 0)
        return -1;

    if (out_w_px)
        *out_w_px = (int)u.rep.disp_width;
    if (out_h_px)
        *out_h_px = (int)u.rep.disp_height;
    if (out_scale) {
        double backing_scale = 1.0;
        if (SLSGetDisplayBackingScaleFactor(0, &backing_scale) == kSLSErrorSuccess &&
            backing_scale >= 1.0)
            *out_scale = hm_clamp_scale(backing_scale);
        else
            *out_scale = hm_clamp_scale(1.0);
    }
    return 0;
}

int sui_query_comp_state(int *out_dark, int *out_locked) {
    if (out_dark)
        *out_dark = -1;
    if (out_locked)
        *out_locked = -1;
    if (g_sui.carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_sui.carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_comp_stats_rep_t rep;
            unsigned char raw[256];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply, 500,
                     MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.status == 0) {
            if (out_dark)
                *out_dark = rbuf.rep.dark_mode ? 1 : 0;
            if (out_locked)
                *out_locked = (rbuf.rep.shield_active != 0) ? 1 : 0;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

int sui_sync_harmony_prefs(int pre_dark, int *out_dark, uint32_t *out_family, uint32_t *out_accent,
                           uint32_t *out_blur) {
    int dark = pre_dark;
    if (dark < 0) {
        /* The saved appearance preference is authoritative at session startup
         * and refresh; push it to SkyLight so the menu bar backdrop follows on
         * the first frame instead of trusting stale compositor stats. */
        dark = sui_read_cf_dark_mode();
        if (g_sui.cid != 0)
            (void)SLSSetAppearanceMode(g_sui.cid, dark);
    }
    if (dark < 0)
        dark = g_sui.dark_mode;
    uint32_t fam = g_sui.harmony_family;
    uint32_t acc = g_sui.harmony_accent;
    uint32_t blur = g_sui.harmony_blur;
    if (g_sui.cid != 0) {
        SLHarmonyPreferences hp;
        memset(&hp, 0, sizeof(hp));
        if (SLSGetHarmonyPreferences(g_sui.cid, &hp) == kSLSErrorSuccess) {
            fam = hp.theme_family;
            acc = hp.accent_color;
            blur = hp.enable_backdrop_blur ? 1u : 0u;
        }
    }
    int changed = (dark != g_sui.dark_mode || fam != g_sui.harmony_family ||
                   acc != g_sui.harmony_accent || blur != g_sui.harmony_blur);
    if (out_dark)
        *out_dark = dark;
    if (out_family)
        *out_family = fam;
    if (out_accent)
        *out_accent = acc;
    if (out_blur)
        *out_blur = blur;
    return changed;
}

int sui_read_cf_dark_mode(void) {
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFTypeRef val =
        CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int dark = 0;
    if (val != NULL) {
        if (CFGetTypeID(val) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)val, CFSTR("Dark"), kCFCompareCaseInsensitive) ==
                kCFCompareEqualTo) {
            dark = 1;
        }
        CFRelease(val);
    }
    return dark;
}

void sui_apply_harmony_theme_id(const char *theme_id) {
    char resolved[CUI_HARMONY_THEME_ID_MAX] = "modern";
    (void)CUIHarmonyThemeResolveId(theme_id ? theme_id : "modern", resolved, sizeof(resolved));
    uint32_t legacyFam = (uint32_t)CUIHarmonyThemeLegacyFamilyFromId(resolved);

    pthread_mutex_lock(&g_sui.lock);
    int dark = g_sui.dark_mode;
    uint32_t acc = g_sui.harmony_accent;
    uint32_t blur = g_sui.harmony_blur;
    pthread_mutex_unlock(&g_sui.lock);

    CFStringRef harmonyDomain = CFSTR("org.edenos.Harmony");
    CFStringRef cfId =
        CFStringCreateWithCString(kCFAllocatorDefault, resolved, kCFStringEncodingUTF8);
    if (cfId) {
        CFPreferencesSetAppValue(CFSTR("ThemeId"), cfId, harmonyDomain);
        CFRelease(cfId);
    }
    CFPreferencesSetAppValue(CFSTR("ThemeFamily"),
                             (legacyFam == (uint32_t)CUIHarmonyThemeFamilyClassic)
                                 ? CFSTR("Classic")
                                 : CFSTR("Modern"),
                             harmonyDomain);
    CFPreferencesAppSynchronize(harmonyDomain);

    if (g_sui.cid != 0) {
        SLHarmonyPreferences hp;
        memset(&hp, 0, sizeof(hp));
        hp.mask = SLHarmonyPrefThemeId | SLHarmonyPrefThemeFamily;
        hp.theme_family = legacyFam;
        snprintf(hp.theme_id, sizeof(hp.theme_id), "%s", resolved);
        (void)SLSSetHarmonyPreferences(g_sui.cid, &hp);
    }

    HSUITheme refreshed;
    memset(&refreshed, 0, sizeof(refreshed));
    bool got_theme = HSUIThemeLoadForId(resolved,
                                        dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                                        (CUIHarmonyAccent)acc, blur != 0, false, &refreshed);

    pthread_mutex_lock(&g_sui.lock);
    g_sui.harmony_family = legacyFam;
    if (got_theme) {
        g_sui.hsui_theme = refreshed;
        g_sui.hsui_theme_valid = true;
        if (g_sui.status_strip != NULL)
            (void)SUIStatusStripApplyTheme(g_sui.status_strip, &refreshed);
    }
    g_sui.theme_change_count++;
    sui_invalidate_sym_cache_locked();
    sui_apply_window_materials_locked();
    sui_render_locked();
    sui_render_menu_locked();
    sui_render_submenu_locked();
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.popover_host != NULL && got_theme)
        SUIPopoverHostApplyTheme(g_sui.popover_host, &refreshed);

    notify_post("org.edenos.harmony.themeChanged");
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(dist, CFSTR("AppleInterfaceThemeChangedNotification"),
                                             NULL, NULL, true);
    }
    fprintf(stderr, "SYSTEMUISERVER: harmony theme updated id=%s dark=%d blur=%u\n", resolved, dark,
            blur);
}

void sui_apply_harmony_prefs(int new_dark, int new_family, int new_blur) {
    pthread_mutex_lock(&g_sui.lock);
    int cur_dark = g_sui.dark_mode;
    uint32_t cur_fam = g_sui.harmony_family;
    uint32_t cur_acc = g_sui.harmony_accent;
    uint32_t cur_blur = g_sui.harmony_blur;
    pthread_mutex_unlock(&g_sui.lock);

    int dark = (new_dark >= 0) ? (new_dark ? 1 : 0) : cur_dark;
    uint32_t fam = (new_family >= 0)
                       ? (((uint32_t)new_family == (uint32_t)CUIHarmonyThemeFamilyClassic)
                              ? (uint32_t)CUIHarmonyThemeFamilyClassic
                              : (uint32_t)CUIHarmonyThemeFamilyModern)
                       : cur_fam;
    uint32_t blur = (new_blur >= 0) ? (new_blur ? 1u : 0u) : cur_blur;

    if (new_dark >= 0) {
        CFTypeRef val = dark ? (CFTypeRef)CFSTR("Dark") : NULL;
        CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), val, kCFPreferencesAnyApplication,
                              kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                                 kCFPreferencesAnyHost);
        if (g_sui.cid != 0)
            (void)SLSSetAppearanceMode(g_sui.cid, dark);
        g_sui.last_sls_dark = dark;
    }

    if (new_family >= 0 || new_blur >= 0) {
        CFStringRef harmonyDomain = CFSTR("org.edenos.Harmony");
        if (new_family >= 0) {
            int32_t f32 = (int32_t)fam;
            CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &f32);
            if (num) {
                CFPreferencesSetAppValue(CFSTR("ThemeFamily"), num, harmonyDomain);
                CFRelease(num);
            }
        }
        if (new_blur >= 0) {
            CFPreferencesSetAppValue(CFSTR("EnableBackdropBlur"),
                                     blur ? kCFBooleanTrue : kCFBooleanFalse, harmonyDomain);
        }
        CFPreferencesAppSynchronize(harmonyDomain);

        if (g_sui.cid != 0) {
            SLHarmonyPreferences hp;
            memset(&hp, 0, sizeof(hp));
            if (new_family >= 0) {
                hp.mask |= SLHarmonyPrefThemeFamily;
                hp.theme_family = fam;
            }
            if (new_blur >= 0) {
                hp.mask |= SLHarmonyPrefBackdropBlur;
                hp.enable_backdrop_blur = blur;
            }
            (void)SLSSetHarmonyPreferences(g_sui.cid, &hp);
        }
    }

    HSUITheme refreshed;
    memset(&refreshed, 0, sizeof(refreshed));
    bool got_theme = HSUIThemeLoadFor((CUIHarmonyThemeFamily)fam,
                                      dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                                      (CUIHarmonyAccent)cur_acc, blur != 0, false, &refreshed);

    pthread_mutex_lock(&g_sui.lock);
    int changed =
        (g_sui.dark_mode != dark || g_sui.harmony_family != fam || g_sui.harmony_blur != blur);
    g_sui.dark_mode = dark;
    g_sui.harmony_family = fam;
    g_sui.harmony_blur = blur;
    if (got_theme) {
        g_sui.hsui_theme = refreshed;
        g_sui.hsui_theme_valid = true;
        if (g_sui.status_strip != NULL)
            (void)SUIStatusStripApplyTheme(g_sui.status_strip, &refreshed);
    }
    if (changed) {
        g_sui.theme_change_count++;
        sui_invalidate_sym_cache_locked();
    }
    sui_apply_window_materials_locked();
    sui_render_locked();
    sui_render_menu_locked();
    sui_render_submenu_locked();
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.popover_host != NULL && got_theme)
        SUIPopoverHostApplyTheme(g_sui.popover_host, &refreshed);

    notify_post("org.edenos.harmony.themeChanged");
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(dist, CFSTR("AppleInterfaceThemeChangedNotification"),
                                             NULL, NULL, true);
    }
    fprintf(stderr, "SYSTEMUISERVER: harmony prefs updated dark=%d family=%u blur=%u\n", dark, fam,
            blur);
}

void sui_apply_appearance_toggle(int new_dark) {
    sui_apply_harmony_prefs(new_dark ? 1 : 0, -1, -1);
}

void sui_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                          const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)object;
    (void)userInfo;
    int dark = g_sui.dark_mode;
    uint32_t fam = g_sui.harmony_family, acc = g_sui.harmony_accent, blur = g_sui.harmony_blur;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    if (name != NULL && CFStringCompare(name, CFSTR("AppleInterfaceThemeChangedNotification"), 0) ==
                            kCFCompareEqualTo) {
        int cf_dark = sui_read_cf_dark_mode();
        if (cf_dark != dark) {
            dark = cf_dark;
            if (g_sui.cid != 0)
                (void)SLSSetAppearanceMode(g_sui.cid, dark);
        }
    }
    g_sui.last_sls_dark = dark;
    HSUITheme refreshed;
    memset(&refreshed, 0, sizeof(refreshed));
    bool got_theme = HSUIThemeLoadFor((CUIHarmonyThemeFamily)fam,
                                      dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                                      (CUIHarmonyAccent)acc, blur != 0, false, &refreshed);

    pthread_mutex_lock(&g_sui.lock);
    g_sui.dark_mode = dark;
    g_sui.harmony_family = fam;
    g_sui.harmony_accent = acc;
    g_sui.harmony_blur = blur;
    if (got_theme) {
        g_sui.hsui_theme = refreshed;
        g_sui.hsui_theme_valid = true;
        if (g_sui.status_strip != NULL)
            (void)SUIStatusStripApplyTheme(g_sui.status_strip, &refreshed);
    }
    g_sui.theme_change_count++;
    sui_invalidate_sym_cache_locked();
    sui_apply_window_materials_locked();
    sui_render_locked();
    sui_render_menu_locked();
    sui_render_submenu_locked();
    sui_write_ready_locked();
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.popover_host != NULL && got_theme)
        SUIPopoverHostApplyTheme(g_sui.popover_host, &refreshed);

    fprintf(stderr,
            "SYSTEMUISERVER: observed Harmony theme change dark=%d family=%u accent=%u blur=%u\n",
            dark, fam, acc, blur);
}

void sui_read_audio_state(AudioDeviceID dev, float *out_vol, int *out_muted) {
    float vol = 0.75f;
    int muted = 0;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            dev = kAudioObjectUnknown;
    }
    if (dev != kAudioObjectUnknown) {
        Float32 v = 0.75f;
        UInt32 sz = sizeof(v);
        AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &v) == noErr)
            vol = v;
        UInt32 m = 0;
        sz = sizeof(m);
        AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(dev, &maddr, 0, NULL, &sz, &m) == noErr)
            muted = (m != 0) ? 1 : 0;
    }
    if (out_vol)
        *out_vol = vol;
    if (out_muted)
        *out_muted = muted;
}

static int sui_audio_wave_tier(float vol, int muted) {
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

int sui_set_hal_volume(float vol) {
    if (vol < 0.0f)
        vol = 0.0f;
    if (vol > 1.0f)
        vol = 1.0f;
    AudioDeviceID dev = g_sui.audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return -1;
        g_sui.audio_dev = dev;
    }
    Float32 v = vol;
    AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                        kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectSetPropertyData(dev, &vaddr, 0, NULL, sizeof(v), &v);
    if (st == noErr) {
        int cur_muted = 0;
        pthread_mutex_lock(&g_sui.lock);
        int old_tier = sui_audio_wave_tier(g_sui.audio_vol, g_sui.audio_muted);
        g_sui.audio_vol = v;
        cur_muted = g_sui.audio_muted;
        int new_tier = sui_audio_wave_tier(g_sui.audio_vol, cur_muted);
        if (old_tier != new_tier)
            sui_render_locked();
        else
            sui_write_ready_locked();
        pthread_mutex_unlock(&g_sui.lock);
        if (g_sui.sound_popover != NULL)
            (void)SUISoundPopoverSyncExternalState(g_sui.sound_popover, v, cur_muted != 0);
        return 0;
    }
    return -1;
}

int sui_set_hal_mute(int muted) {
    AudioDeviceID dev = g_sui.audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return -1;
        g_sui.audio_dev = dev;
    }
    UInt32 m = muted ? 1u : 0u;
    AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectSetPropertyData(dev, &maddr, 0, NULL, sizeof(m), &m);
    if (st == noErr) {
        float cur_vol = 0.75f;
        pthread_mutex_lock(&g_sui.lock);
        g_sui.audio_muted = (m != 0) ? 1 : 0;
        cur_vol = g_sui.audio_vol;
        sui_render_locked();
        pthread_mutex_unlock(&g_sui.lock);
        if (g_sui.sound_popover != NULL)
            (void)SUISoundPopoverSyncExternalState(g_sui.sound_popover, cur_vol, m != 0);
        return 0;
    }
    return -1;
}

static OSStatus sui_audio_prop_listener(AudioObjectID inObjectID, UInt32 inNumberAddresses,
                                        const AudioObjectPropertyAddress inAddresses[],
                                        void *inClientData) {
    (void)inNumberAddresses;
    (void)inAddresses;
    (void)inClientData;
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(inObjectID, &vol, &muted);
    bool dragging = (g_sui.sound_popover != NULL && SUISoundPopoverIsDragging(g_sui.sound_popover));
    pthread_mutex_lock(&g_sui.lock);
    g_sui.audio_callback_count++;
    if (dragging) {
        /* Avoid stomping live slider drag state or flushing extra status-strip
         * frames for lagged HAL echoes while the user is actively dragging. */
        sui_write_ready_locked();
        pthread_mutex_unlock(&g_sui.lock);
        return noErr;
    }
    int old_tier = sui_audio_wave_tier(g_sui.audio_vol, g_sui.audio_muted);
    int new_tier = sui_audio_wave_tier(vol, muted);
    g_sui.audio_vol = vol;
    g_sui.audio_muted = muted;
    if (old_tier != new_tier) {
        sui_render_locked();
    } else {
        sui_write_ready_locked();
    }
    pthread_mutex_unlock(&g_sui.lock);
    if (g_sui.sound_popover != NULL)
        (void)SUISoundPopoverSyncExternalState(g_sui.sound_popover, vol, muted != 0);
    return noErr;
}

void sui_init_audio_listeners(void) {
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) == noErr &&
        dev != kAudioObjectUnknown) {
        g_sui.audio_dev = dev;
        AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        (void)AudioObjectAddPropertyListener(dev, &vaddr, sui_audio_prop_listener, NULL);
        (void)AudioObjectAddPropertyListener(dev, &maddr, sui_audio_prop_listener, NULL);
    }
}

void sui_read_dns_servers(char *out, size_t out_sz) {
    out[0] = '\0';
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("SystemUIServer"), NULL, NULL);
    if (store != NULL) {
        CFStringRef keys[2] = {CFSTR("State:/Network/Global/DNS"),
                               CFSTR("Setup:/Network/Global/DNS")};
        for (int k = 0; k < 2 && out[0] == '\0'; k++) {
            CFPropertyListRef pl = SCDynamicStoreCopyValue(store, keys[k]);
            if (pl != NULL) {
                if (CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                    CFArrayRef addrs = (CFArrayRef)CFDictionaryGetValue((CFDictionaryRef)pl,
                                                                        CFSTR("ServerAddresses"));
                    if (addrs != NULL && CFGetTypeID(addrs) == CFArrayGetTypeID()) {
                        CFIndex cnt = CFArrayGetCount(addrs);
                        for (CFIndex i = 0; i < cnt && i < 3; i++) {
                            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(addrs, i);
                            char tmp[32] = "";
                            if (s && CFGetTypeID(s) == CFStringGetTypeID() &&
                                CFStringGetCString(s, tmp, sizeof(tmp), kCFStringEncodingUTF8)) {
                                if (out[0] != '\0')
                                    strncat(out, ", ", out_sz - strlen(out) - 1);
                                strncat(out, tmp, out_sz - strlen(out) - 1);
                            }
                        }
                    }
                }
                CFRelease(pl);
            }
        }
        CFRelease(store);
    }
    if (out[0] == '\0') {
        FILE *f = fopen("/etc/resolv.conf", "r");
        if (f != NULL) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                char ns[64];
                if (sscanf(line, "nameserver %63s", ns) == 1) {
                    if (out[0] != '\0')
                        strncat(out, ", ", out_sz - strlen(out) - 1);
                    strncat(out, ns, out_sz - strlen(out) - 1);
                    if (strlen(out) > 42)
                        break;
                }
            }
            fclose(f);
        }
    }
    if (out[0] == '\0')
        snprintf(out, out_sz, "None");
}

static int sui_clock_pref_bool(CFStringRef key, int default_val) {
    CFPropertyListRef pv = CFPreferencesCopyValue(
        key, CFSTR("com.apple.menuextra.clock"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int val = default_val;
    if (pv != NULL) {
        if (CFGetTypeID(pv) == CFBooleanGetTypeID()) {
            val = CFBooleanGetValue((CFBooleanRef)pv) ? 1 : 0;
        } else if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            int n = 0;
            if (CFNumberGetValue((CFNumberRef)pv, kCFNumberIntType, &n))
                val = (n != 0) ? 1 : 0;
        }
        CFRelease(pv);
    }
    return val;
}

void sui_refresh_clock_only(void) {
    CFPreferencesSynchronize(CFSTR("com.apple.menuextra.clock"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef tz_pv =
        CFPreferencesCopyValue(CFSTR("TimeZoneName"), CFSTR("com.apple.menuextra.clock"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (tz_pv != NULL) {
        if (CFGetTypeID(tz_pv) == CFStringGetTypeID()) {
            char tz_pref[64];
            if (CFStringGetCString((CFStringRef)tz_pv, tz_pref, sizeof(tz_pref),
                                   kCFStringEncodingUTF8) &&
                tz_pref[0] != '\0') {
                const char *cur_tz = getenv("TZ");
                if (!cur_tz || strcmp(cur_tz, tz_pref) != 0) {
                    setenv("TZ", tz_pref, 1);
                    tzset();
                }
            }
        }
        CFRelease(tz_pv);
    }

    int show_24h = sui_clock_pref_bool(CFSTR("Show24Hour"), 0);
    int show_sec = sui_clock_pref_bool(CFSTR("ShowSeconds"), 0);
    int show_day = sui_clock_pref_bool(CFSTR("ShowDayOfWeek"), 1);

    time_t now = time(NULL);
    struct tm tm_now;
    char cbuf[24], dbuf[48], tzbuf[32];
    if (localtime_r(&now, &tm_now) != NULL) {
        char daybuf[16];
        strftime(daybuf, sizeof(daybuf), "%a", &tm_now);
        char tbuf[16];
        if (show_24h) {
            if (show_sec) {
                snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", tm_now.tm_hour, tm_now.tm_min,
                         tm_now.tm_sec);
            } else {
                snprintf(tbuf, sizeof(tbuf), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
            }
        } else {
            int h12 = tm_now.tm_hour % 12;
            if (h12 == 0)
                h12 = 12;
            const char *ampm = (tm_now.tm_hour >= 12) ? "PM" : "AM";
            if (show_sec) {
                snprintf(tbuf, sizeof(tbuf), "%d:%02d:%02d %s", h12, tm_now.tm_min, tm_now.tm_sec,
                         ampm);
            } else {
                snprintf(tbuf, sizeof(tbuf), "%02d:%02d %s", h12, tm_now.tm_min, ampm);
            }
        }
        if (show_day) {
            snprintf(cbuf, sizeof(cbuf), "%s %s", daybuf, tbuf);
        } else {
            snprintf(cbuf, sizeof(cbuf), "%s", tbuf);
        }
        strftime(dbuf, sizeof(dbuf), "%A, %B %d, %Y", &tm_now);
        const char *tzn = (tm_now.tm_zone && tm_now.tm_zone[0]) ? tm_now.tm_zone : "UTC";
        snprintf(tzbuf, sizeof(tzbuf), "%s", tzn);
    } else {
        snprintf(cbuf, sizeof(cbuf), "Sat 12:00 AM");
        snprintf(dbuf, sizeof(dbuf), "Saturday, January 1, 2026");
        snprintf(tzbuf, sizeof(tzbuf), "UTC");
    }
    pthread_mutex_lock(&g_sui.lock);
    g_sui.clock_show_seconds = show_sec;
    strncpy(g_sui.clock_str, cbuf, sizeof(g_sui.clock_str) - 1);
    g_sui.clock_str[sizeof(g_sui.clock_str) - 1] = '\0';
    strncpy(g_sui.date_str, dbuf, sizeof(g_sui.date_str) - 1);
    g_sui.date_str[sizeof(g_sui.date_str) - 1] = '\0';
    strncpy(g_sui.tz_str, tzbuf, sizeof(g_sui.tz_str) - 1);
    g_sui.tz_str[sizeof(g_sui.tz_str) - 1] = '\0';
    pthread_mutex_unlock(&g_sui.lock);
}

void sui_refresh_system_status(void) {
    sui_refresh_clock_only();

    int dark = g_sui.dark_mode;
    uint32_t fam = g_sui.harmony_family, acc = g_sui.harmony_accent, blur = g_sui.harmony_blur;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    g_sui.last_sls_dark = dark;
    g_sui.harmony_family = fam;
    g_sui.harmony_accent = acc;
    g_sui.harmony_blur = blur;

    int net = 0;
    char ipv4[32] = "Not Connected";
    char ifname[16] = "en0";
    char dns[64] = "";

    /* CoreWLAN queries and scans are owned exclusively by SUIWiFiPopover on its
     * background scanQueue so no CoreWLAN RPC or scan ever runs on the UI/HID thread. */
    int best_prio = 0;
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap != NULL) {
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name)
                continue;
            if ((ifa->ifa_flags & IFF_LOOPBACK) != 0 || strncmp(ifa->ifa_name, "lo", 2) == 0)
                continue;
            int is_en = (strncmp(ifa->ifa_name, "en", 2) == 0);
            int is_up = ((ifa->ifa_flags & IFF_UP) != 0);
            int is_running = ((ifa->ifa_flags & IFF_RUNNING) != 0);
            if (is_en && is_up && is_running && best_prio == 0) {
                strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
                ifname[sizeof(ifname) - 1] = '\0';
            }
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
                uint32_t addr_h = ntohl(sin->sin_addr.s_addr);
                if (addr_h == 0u || (addr_h >> 24) == 127u)
                    continue;
                int is_ll = ((addr_h >> 16) == 0xA9FEu);
                char abuf[INET_ADDRSTRLEN] = "";
                if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                    int prio = 0;
                    if (is_en && is_up && is_running && !is_ll)
                        prio = 5;
                    else if (is_en && is_up && !is_ll)
                        prio = 4;
                    else if (!is_en && is_up && is_running && !is_ll)
                        prio = 3;
                    else if (is_up && !is_ll)
                        prio = 2;
                    else if (is_en && is_up)
                        prio = 1;
                    if (prio > best_prio) {
                        best_prio = prio;
                        strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                        ipv4[sizeof(ipv4) - 1] = '\0';
                        strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
                        ifname[sizeof(ifname) - 1] = '\0';
                        net = 1;
                    }
                }
            }
        }
        freeifaddrs(ifap);
    }

    if (best_prio == 0) {
        int sfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (sfd >= 0) {
            static const char *const k_ifnames[] = {"en0", "en1", NULL};
            for (int i = 0; k_ifnames[i] != NULL; i++) {
                struct ifreq ifr;
                memset(&ifr, 0, sizeof(ifr));
                strncpy(ifr.ifr_name, k_ifnames[i], sizeof(ifr.ifr_name) - 1);
                if (ioctl(sfd, SIOCGIFFLAGS, &ifr) != 0)
                    continue;
                if ((ifr.ifr_flags & IFF_UP) == 0 || (ifr.ifr_flags & IFF_LOOPBACK) != 0)
                    continue;
                memset(&ifr, 0, sizeof(ifr));
                strncpy(ifr.ifr_name, k_ifnames[i], sizeof(ifr.ifr_name) - 1);
                if (ioctl(sfd, SIOCGIFADDR, &ifr) == 0 && ifr.ifr_addr.sa_family == AF_INET) {
                    struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
                    uint32_t addr_h = ntohl(sin->sin_addr.s_addr);
                    if (addr_h != 0u && (addr_h >> 24) != 127u) {
                        char abuf[INET_ADDRSTRLEN] = "";
                        if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                            strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                            ipv4[sizeof(ipv4) - 1] = '\0';
                            strncpy(ifname, k_ifnames[i], sizeof(ifname) - 1);
                            ifname[sizeof(ifname) - 1] = '\0';
                            best_prio = 4;
                            net = 1;
                            break;
                        }
                    }
                }
            }
            close(sfd);
        }
    }

    sui_read_dns_servers(dns, sizeof(dns));

    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(g_sui.audio_dev, &vol, &muted);

    pthread_mutex_lock(&g_sui.lock);
    int dark_changed = (g_sui.dark_mode != dark);
    g_sui.dark_mode = dark;
    g_sui.net_up = net;
    strncpy(g_sui.ipv4_str, ipv4, sizeof(g_sui.ipv4_str) - 1);
    g_sui.ipv4_str[sizeof(g_sui.ipv4_str) - 1] = '\0';
    strncpy(g_sui.if_name, ifname, sizeof(g_sui.if_name) - 1);
    g_sui.if_name[sizeof(g_sui.if_name) - 1] = '\0';
    strncpy(g_sui.dns_str, dns, sizeof(g_sui.dns_str) - 1);
    g_sui.dns_str[sizeof(g_sui.dns_str) - 1] = '\0';
    g_sui.audio_muted = muted;
    g_sui.audio_vol = vol;
    if (dark_changed) {
        sui_invalidate_sym_cache_locked();
        sui_apply_window_materials_locked();
    }
    pthread_mutex_unlock(&g_sui.lock);
    if (g_sui.sound_popover != NULL)
        (void)SUISoundPopoverSyncExternalState(g_sui.sound_popover, vol, muted != 0);
}
