/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.h -- Minimal CARenderServer compositor & display
 * presentation engine hosted inside SkyLightServer (com.apple.CARenderServer).
 * CANON Phase 4D + Desktop GUI Basics.
 */
#ifndef _CA_RENDER_SERVER_CORE_H_
#define _CA_RENDER_SERVER_CORE_H_

#include <stddef.h>
#include <stdint.h>
#include <mach/mach.h>
#include <IOSurface/IOSurfaceRef.h>
#include "CARenderProto.h"

typedef struct ca_window_snapshot {
    uint32_t wid;
    int32_t x, y, w, h;
    int32_t level;
    uint64_t z_order;
    float alpha;
    int opaque;
    int titled;
    int focused;
    int zoomed;
    int resizing;
    int dragging;
    int menubar_extra;
    int traffic_hover;
    int hover_button; /* 0=none, 1=close, 2=minimize, 3=zoom */
    int32_t backdrop_material;
    int32_t backdrop_appearance;
    float backdrop_blur_radius;
    float backdrop_corner_radius;
    float backdrop_tint_opacity;
    int shadow_custom;
    float shadow_std_dev;
    float shadow_density;
    int32_t shadow_offset_x;
    int32_t shadow_offset_y;
    int32_t shadow_flags;
    char title[CA_TITLE_MAX];
    IOSurfaceRef surface; /* retained by collector, released by compositor */
} ca_window_snapshot_t;

typedef struct ca_desktop_snapshot {
    int session_ready;
    int login_mode;
    int has_status_bar;
    int dark_mode;
    int cursor_visible;
    int32_t cursor_x;
    int32_t cursor_y;
    uint32_t cursor_shape;
    int cursor_w, cursor_h, cursor_hx, cursor_hy;
    uint8_t cursor_bitmap[CA_CURSOR_MAX * CA_CURSOR_MAX * 4];
    uint32_t focused_wid;
    char active_app[CA_TITLE_MAX];
    char active_title[CA_TITLE_MAX];
    char active_menu[CA_MENU_ITEMS_MAX];
    int switcher_active;
    int switcher_count;
    int switcher_selected;
    char switcher_apps[CA_SWITCHER_MAX_APPS][CA_TITLE_MAX];
    int min_anim_active;
    int min_anim_reverse;
    int32_t min_src_x, min_src_y, min_src_w, min_src_h;
    int32_t min_dst_x, min_dst_y, min_dst_w, min_dst_h;
    float min_progress;
    IOSurfaceRef min_anim_surface; /* retained by snapshot, released by compositor */
    int shield_active;
    uint32_t theme_family;      /* SL_HARMONY_THEME_MODERN / CLASSIC */
    uint32_t accent_color;      /* SL_HARMONY_ACCENT_* */
    uint32_t reduce_motion;     /* 0/1 */
    uint32_t increase_contrast; /* 0/1 */
    int drag_overlay_active;
    int32_t drag_overlay_x;
    int32_t drag_overlay_y;
    int32_t drag_overlay_w;
    int32_t drag_overlay_h;
    uint32_t drag_overlay_op;
    IOSurfaceRef drag_overlay_surface; /* retained by snapshot, released by compositor */
} ca_desktop_snapshot_t;

typedef struct ca_dirty_rect {
    int32_t x0, y0, x1, y1;
} ca_dirty_rect_t;

typedef struct ca_server_stats {
    uint32_t active_windows;
    uint32_t active_surfaces;
    uint32_t active_connections;
} ca_server_stats_t;

typedef struct ca_choreography_stats {
    uint32_t anim_active;
    uint32_t shield_active;
    uint32_t shield_blocked_events;
    uint32_t session_resets;
} ca_choreography_stats_t;

/* Implemented by SkyLightServer.c: snapshots visible windows sorted back-to-front. */
size_t sls_collect_visible_windows(ca_window_snapshot_t *out, size_t max_count);

/* Implemented by SkyLightServer.c: snapshots cursor & desktop session state. */
void sls_get_desktop_snapshot(ca_desktop_snapshot_t *out);

/* Implemented by SkyLightServer.c: returns live window/surface/connection counts. */
void sls_get_server_stats(ca_server_stats_t *out);

/* Implemented by SkyLightServer.c: returns choreography state counters. */
void sls_get_choreography_stats(ca_choreography_stats_t *out);

/* Implemented by SkyLightServer.c: broadcasts live backing scale change to clients. */
void sls_broadcast_scale_change(float scale, uint32_t scale_changes);

/* Implemented by SkyLightServer.c: steps active animations on compositor vblank.
 * Returns 1 if animations remain active, 0 when idle. */
int sls_step_animations_vblank(void);

/* Query runtime-discovered display size (returns 0,0 if display unavailable). */
void ca_render_server_get_display_size(uint32_t *out_w, uint32_t *out_h);

/* Query runtime display telemetry (present_seq, width, height, backing_scale). */
void ca_render_server_get_display_metrics(uint32_t *out_present_seq,
                                          uint32_t *out_w,
                                          uint32_t *out_h,
                                          float *out_scale);

/* HiDPI-scaled physical chrome metrics (26px @ 1x, 52px @ 2x). */
static inline int32_t ca_scaled_titlebar_h(float scale)
{
    return (scale >= 1.5f) ? (CA_TITLEBAR_HEIGHT * 2) : CA_TITLEBAR_HEIGHT;
}

static inline int32_t ca_scaled_menubar_h(float scale)
{
    return (scale >= 1.5f) ? (CA_MENUBAR_HEIGHT * 2) : CA_MENUBAR_HEIGHT;
}

int32_t ca_render_server_get_titlebar_height(void);
int32_t ca_render_server_get_menubar_height(void);

/* Attempt dynamic modeset via IOVirtIOGPU / framebuffer and reprobe /dev/fb. */
int ca_render_server_set_display_mode(uint32_t width, uint32_t height);

/* Damage tracking & event-paced kqueue compositor wakeup */
void ca_damage_init(void);
void ca_damage_mark_rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1);
void ca_damage_mark_full(void);
void ca_damage_notify(void);
int  ca_damage_has_pending(void);

/* Compute full visual bounding box of a window (including titlebar, border, shadow). */
void ca_window_visual_bounds(int32_t x, int32_t y, int32_t w, int32_t h,
                             int titled, ca_dirty_rect_t *out);

/* Extended visual bounds including shadows for untitled/backdrop windows. */
void ca_window_visual_bounds_ex(int32_t x, int32_t y, int32_t w, int32_t h,
                                int titled, int has_shadow, ca_dirty_rect_t *out);

/* Composite ONLY pending dirty bounding rect into /dev/fb.
 * Returns 1 if presented, 0 if no damage was pending (0 redundant presents). */
int ca_render_server_composite_dirty(uint32_t *out_present_seq,
                                     uint32_t *out_crc,
                                     uint32_t *out_disp_w,
                                     uint32_t *out_disp_h);

/* Mark full screen dirty and composite/present immediately. */
int ca_render_server_composite_and_present(uint32_t *out_present_seq,
                                           uint32_t *out_crc,
                                           uint32_t *out_disp_w,
                                           uint32_t *out_disp_h);

/* Check if top menu bar HH:MM clock changed; marks clock rect dirty if so. */
int ca_render_server_check_clock_dirty(void);

/* Reap CARenderServer contexts whose client PID no longer exists. */
uint32_t ca_render_server_reap_dead_contexts(void);

/* Run event-paced kqueue compositor loop (sleeps at ~0% CPU when idle). */
void ca_render_server_run_compositor_loop(void);

/* Record dead-client teardown latency in microseconds for diagnostics. */
void ca_render_server_record_teardown_us(uint64_t us);

/* Snapshot compositor pacing and dirty-rect statistics. */
void ca_render_server_get_comp_stats(ca_msg_comp_stats_rep_t *out);

/* Returns 1 if msg->msgh_id was handled by CARenderServerCore, 0 otherwise. */
int ca_render_server_dispatch(mach_msg_header_t *h);

/* Initialize display probe & kqueue damage loop (runtime /dev/fb discovery). */
void ca_render_server_init(void);

/* Decoupled VirtIO-GPU hardware cursor plane (0 compositor frames on move). */
int  ca_render_server_hw_cursor_available(void);
void ca_render_server_hw_cursor_move(int32_t x, int32_t y);
void ca_render_server_hw_cursor_update(int32_t x, int32_t y,
                                       int32_t hot_x, int32_t hot_y,
                                       int visible);
int  ca_render_server_hw_cursor_set_shape(uint32_t shape,
                                          int32_t *out_hx,
                                          int32_t *out_hy);
int  ca_render_server_hw_cursor_set_bitmap(const uint8_t *rgba_pixels,
                                           uint32_t width, uint32_t height,
                                           int32_t hot_x, int32_t hot_y);

/* Evict a destroyed/closed IOSurfaceID from the Vulkan compositor LRU cache. */
void ca_render_server_evict_surface(uint32_t iosurface_id);

/* Synchronize Harmony opt-in backdrop blur and theme style under g_ca_lock. */
void ca_render_server_sync_blur_policy(int enabled, uint32_t theme_family,
                                       uint32_t high_contrast);

/* Query total bytes currently allocated in the active backend's blur cache. */
size_t ca_render_server_get_blur_cache_bytes(void);

/* P8-PERF-3: Capture client reference counting for lazy comp_surface mirroring. */
uint32_t ca_render_server_capture_attach(void);
uint32_t ca_render_server_capture_detach(void);
uint32_t ca_render_server_capture_count(void);

/* Shared present-completion VBlank page for CoreVideo CVDisplayLink pacing. */
#define EDEN_DISPLAY_VBLANK_PATH  "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL /* "EDVBVLNK" */

#endif /* _CA_RENDER_SERVER_CORE_H_ */
