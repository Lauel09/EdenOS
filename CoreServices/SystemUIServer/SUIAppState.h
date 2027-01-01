/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_APP_STATE_H
#define SUI_APP_STATE_H

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOSurface/IOSurface.h>
#include <SystemConfiguration/SCNetworkReachability.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>

#include "SkyLight/SkyLight.h"
#include "../SkyLightServer/CARenderProto.h"
#include "../../include/eden/HarmonyMetrics.h"
#include "../../include/eden/SurfaceBackBuffer.h"
#include <HarmonyShellUI/HSUITheme.h>

#include "StatusBarIPC.h"
#include "SUIAppMenuStore.h"
#include "SUIClockTimer.h"
#include "SUIStatusStrip.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SUI_ACT_ACTIVATE_MENU_ROW
#define SUI_ACT_ACTIVATE_MENU_ROW 12u
#endif

double sui_menubar_height_pt(void);
#define SUI_STRIP_H ((int)llround(sui_menubar_height_pt()))
#define SUI_MENU_W 228
#define SUI_MENU_H 320
#define SUI_SUBMENU_W 196
#define SUI_SUBMENU_H 160
#define SUI_MENU_ROW_H 24
#define SUI_MENU_SEP_H 11
#define SUI_MENU_PAD_Y 5
#define SUI_MENU_HIGHLIGHT_INSET 5
#define SUI_MENU_CHECK_X 10
#define SUI_MENU_TITLE_X 26
#define SUI_MENU_CHEVRON_R 18
#define SUI_MENU_SCROLL_BTN_H 18
#define SUI_MAX_MENU_DEPTH 6
#define SUI_MAX_MENU_ROWS 512

typedef struct SUIPopoverHost SUIPopoverHost;
typedef struct SUIHudOSD SUIHudOSD;
typedef struct SUISoundPopover SUISoundPopover;
typedef struct SUIWiFiPopover SUIWiFiPopover;
typedef struct SUIClockPopover SUIClockPopover;
typedef struct SUIAppearancePopover SUIAppearancePopover;

typedef struct sui_client_item {
    int used;
    uint32_t item_id;
    int32_t pid;
    mach_port_t callback_port;
    float length;
    uint32_t visible;
    uint32_t icon_surface_id;
    IOSurfaceRef icon_surface;
    char title[SUI_TITLE_MAX];
    int32_t local_x;
    int32_t local_w;
} sui_client_item_t;

typedef struct SUIAppState {
    pthread_mutex_t lock;
    dispatch_queue_t ui_queue;
    CFRunLoopRef main_runloop;
    CFRunLoopTimerRef clock_timer;
    SUIClockScheduler clock_sched;
    SCNetworkReachabilityRef net_reach;
    dispatch_source_t sigterm_src;
    dispatch_source_t sigint_src;

    IOHIDEventSystemClientRef hid_client;
    volatile sig_atomic_t dispatching_synth_key;
    volatile sig_atomic_t stop;

    sui_client_item_t items[SUI_MAX_CLIENT_ITEMS];
    uint32_t next_item_id;
    sui_app_menu_store_t app_menus;

    mach_port_t carender;
    mach_port_t dead_port;
    CGSConnectionID cid;
    SUIStatusStrip *status_strip;

    uint32_t active_popover;
    int pop_x;
    int pop_y;
    int pop_w;
    int pop_h;
    SUIPopoverHost *popover_host;
    SUIHudOSD *hud_osd;
    SUISoundPopover *sound_popover;
    SUIWiFiPopover *wifi_popover;
    SUIClockPopover *clock_popover;
    SUIAppearancePopover *appearance_popover;

    int disp_w_px;
    int disp_h_px;
    int disp_w;
    int disp_h;
    int strip_x;
    int strip_w;
    double scale;
    int scale_i;

    int clock_x, clock_w;
    int theme_x, theme_w;
    int wifi_x, wifi_w;
    int vol_x, vol_w;
    int hover_item_id;
    int hover_builtin;

    int dark_mode;
    int last_sls_dark;
    uint32_t harmony_family;
    uint32_t harmony_accent;
    uint32_t harmony_blur;
    int harmony_notify_tok;
    int wallpaper_top_notify_tok;
    int8_t wallpaper_top_dark; /* 0=unset, 1=light wallpaper, 2=dark wallpaper */
    int display_geom_notify_tok;
    int menubar_state_notify_tok;
    int window_list_notify_tok;
    int grab_dismiss_notify_tok;
    int server_restart_notify_tok;
    int clock_change_notify_tok;
    int eden_clock_change_notify_tok;
    int tz_change_notify_tok;
    int eden_tz_change_notify_tok;
    int wake_notify_tok;
    int eden_wake_notify_tok;
    int screenshot_notify_tok;
    bool locked;
    HSUITheme hsui_theme;
    bool hsui_theme_valid;
    HSUIThemeObserver *theme_observer;

    char clock_str[24];
    char date_str[48];
    char tz_str[32];
    int clock_show_seconds;
    int wifi_up;
    int net_up;
    int wifi_rssi;
    char wifi_ssid[48];
    char ipv4_str[32];
    char if_name[16];
    char dns_str[64];

    AudioDeviceID audio_dev;
    int audio_muted;
    float audio_vol;
    float kbd_backlight_level;
    uint64_t last_brightness_key_ns;

    uint32_t dismiss_count;
    uint32_t dead_reap_count;
    uint32_t theme_change_count;
    uint32_t audio_callback_count;
} SUIAppState;

extern SUIAppState g_sui;

/* Initialize g_sui defaults and queues. */
void SUIAppStateInit(void);
void SUIAppStateDestroy(void);

/* SkyLight / CARenderServer & single-instance Settings helpers. */
int sui_refresh_carender_port(void);
pid_t sui_find_running_pid(const char *app_name, const char *exec_name);
int sui_focus_app_window(const char *title_primary, const char *title_alt, uint32_t *out_wid);
int sui_spawn_app_async(const char *const *candidates);
int sui_launch_or_focus_settings(const char *const *candidates);
int sui_open_system_settings(void);
int sui_open_system_settings_page(const char *pane);

/* Display geometry query. */
int sui_query_display_geometry(int *out_w_px, int *out_h_px, double *out_scale);

/* Appearance / Harmony theme synchronization. */
int sui_query_comp_state(int *out_dark, int *out_locked);
int sui_sync_harmony_prefs(int pre_dark, int *out_dark, uint32_t *out_family, uint32_t *out_accent,
                           uint32_t *out_blur);
void sui_apply_harmony_theme_id(const char *theme_id);
int sui_read_cf_dark_mode(void);
void sui_apply_harmony_prefs(int new_dark, int new_family, int new_blur);
void sui_apply_appearance_toggle(int new_dark);
void sui_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                          const void *object, CFDictionaryRef userInfo);

/* Display brightness persistence (com.apple.windowserver). */
void sui_start_brightness_persistence(void);
void sui_stop_brightness_persistence(void);

/* Fn / Consumer / Apple vendor media key handling + Harmony OSD. */
void sui_brightness_step_and_osd(int direction);
void sui_volume_step_and_osd(int direction, bool toggle_mute);
void sui_handle_media_key(int media_action, bool down);

/* CoreAudio HAL helpers. */
void sui_read_audio_state(AudioDeviceID dev, float *out_vol, int *out_muted);
int sui_set_hal_volume(float vol);
int sui_set_hal_mute(int muted);
void sui_init_audio_listeners(void);

/* System status readers (Clock, Network/DNS, Audio, Theme). */
void sui_read_dns_servers(char *out, size_t out_sz);
void sui_refresh_clock_only(void);
void sui_refresh_system_status(void);

/* Hooks implemented by SystemUIServer.m (menu bar + strip + legacy popovers). */
int sui_server_bootstrap_windows(void);
void sui_server_start_services(mach_port_t svc);
void sui_server_shutdown(void);

void sui_render_locked(void);
void sui_write_ready_locked(void);
void sui_apply_window_materials_locked(void);
void sui_invalidate_sym_cache_locked(void);
void sui_sync_menubar_titles_locked(void);
void sui_close_menu_locked(int count_dismiss);
void sui_render_menu_locked(void);
void sui_render_submenu_locked(void);
void sui_dismiss_all_locked(void);
void sui_set_locked_locked(int locked);
void sui_close_popover_locked(void);

#ifdef __cplusplus
}
#endif

#endif /* SUI_APP_STATE_H */
