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
void ca_render_server_get_display_metrics(uint32_t *out_present_seq, uint32_t *out_w,
                                          uint32_t *out_h, float *out_scale);

/* HiDPI-scaled physical chrome metrics (26px @ 1x, 52px @ 2x). */
static inline int32_t ca_scaled_titlebar_h(float scale) {
    return (scale >= 1.5f) ? (CA_TITLEBAR_HEIGHT * 2) : CA_TITLEBAR_HEIGHT;
}

static inline int32_t ca_scaled_menubar_h(float scale) {
    return (scale >= 1.5f) ? (CA_MENUBAR_HEIGHT * 2) : CA_MENUBAR_HEIGHT;
}

int32_t ca_render_server_get_titlebar_height(void);
int32_t ca_render_server_get_menubar_height(void);

/* Attempt dynamic modeset via IOVirtIOGPU / framebuffer and reprobe /dev/fb. */
int ca_render_server_set_display_mode(uint32_t width, uint32_t height);

/* SkyLightServer hook invoked after display modeset / reprobe (outside g_ca_lock). */
void sls_on_display_modeset(uint32_t disp_w, uint32_t disp_h);

/* Damage tracking & event-paced kqueue compositor wakeup */
void ca_damage_init(void);
void ca_damage_mark_rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1);
void ca_damage_mark_full(void);
void ca_damage_notify(void);
int ca_damage_has_pending(void);

/* Compute full visual bounding box of a window (including titlebar, border, shadow). */
void ca_window_visual_bounds(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                             ca_dirty_rect_t *out);

/* Extended visual bounds including shadows for untitled/backdrop windows. */
void ca_window_visual_bounds_ex(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                                int has_shadow, ca_dirty_rect_t *out);

/* Composite ONLY pending dirty bounding rect into /dev/fb.
 * Returns 1 if presented, 0 if no damage was pending (0 redundant presents). */
int ca_render_server_composite_dirty(uint32_t *out_present_seq, uint32_t *out_crc,
                                     uint32_t *out_disp_w, uint32_t *out_disp_h);

/* Mark full screen dirty and composite/present immediately. */
int ca_render_server_composite_and_present(uint32_t *out_present_seq, uint32_t *out_crc,
                                           uint32_t *out_disp_w, uint32_t *out_disp_h);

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
int ca_render_server_hw_cursor_available(void);
void ca_render_server_hw_cursor_move(int32_t x, int32_t y);
void ca_render_server_hw_cursor_update(int32_t x, int32_t y, int32_t hot_x, int32_t hot_y,
                                       int visible);
int ca_render_server_hw_cursor_set_shape(uint32_t shape, int32_t *out_hx, int32_t *out_hy);
int ca_render_server_hw_cursor_set_bitmap(const uint8_t *rgba_pixels, uint32_t width,
                                          uint32_t height, int32_t hot_x, int32_t hot_y);

/* Evict a destroyed/closed IOSurfaceID from the Vulkan compositor LRU cache. */
void ca_render_server_evict_surface(uint32_t iosurface_id);

/* Synchronize Harmony opt-in backdrop blur and theme style under g_ca_lock. */
void ca_render_server_sync_blur_policy(int enabled, uint32_t theme_family, uint32_t high_contrast);

/* Query total bytes currently allocated in the active backend's blur cache. */
size_t ca_render_server_get_blur_cache_bytes(void);

/* P8-PERF-3: Capture client reference counting for lazy comp_surface mirroring. */
uint32_t ca_render_server_capture_attach(void);
uint32_t ca_render_server_capture_detach(void);
uint32_t ca_render_server_capture_count(void);

/* P2-LIVE-14 / P1-LIVE-33: Non-blocking present info snapshot & safe Mach reply helper. */
typedef enum {
    CA_REPLY_OK = 0,
    CA_REPLY_DEAD_PORT = 1,
    CA_REPLY_TIMED_OUT = 2,
    CA_REPLY_ERROR = 3,
} ca_reply_status_t;

static inline ca_reply_status_t ca_classify_reply_kr(int kr) {
    if (kr == 0)
        return CA_REPLY_OK;
    /* MACH_SEND_INVALID_DEST (0x10000003), MACH_SEND_INVALID_REPLY (0x10000009),
     * MACH_SEND_INVALID_RIGHT (0x1000000a): client timed out or tore down reply port. */
    if (kr == 0x10000003 || kr == 0x10000009 || kr == 0x1000000a)
        return CA_REPLY_DEAD_PORT;
    /* MACH_SEND_TIMED_OUT (0x10000004) */
    if (kr == 0x10000004)
        return CA_REPLY_TIMED_OUT;
    return CA_REPLY_ERROR;
}

kern_return_t ca_send_mach_reply(mach_msg_header_t *rep, mach_msg_size_t size, const char *tag);
void ca_render_server_get_fast_present_info(uint32_t *out_present_seq, uint32_t *out_crc,
                                            uint32_t *out_disp_w, uint32_t *out_disp_h);
uint64_t ca_render_server_get_dead_reply_count(void);

/* Adaptive O(border) 9-slice LUT shadow selector for slow software compositing
 * (e.g. amd64 TCG) and 2x interactive drag/resize. Stays active across brief
 * small-dirty-rect dips when the average software frame exceeds 40ms. */
static inline int ca_should_use_fast_sw_shadow(int interactive_drag_resize, float backing_scale,
                                               uint64_t last_frame_us, uint64_t avg_frame_us,
                                               uint64_t perf_frames) {
    int slow_avg = (perf_frames >= 3ULL && avg_frame_us > 40000ULL);
    if (last_frame_us > 50000ULL || slow_avg)
        return 1;
    if (interactive_drag_resize && (backing_scale >= 1.5f || last_frame_us > 12000ULL ||
                                    (perf_frames >= 3ULL && avg_frame_us > 12000ULL)))
        return 1;
    return 0;
}

/* Shared present-completion VBlank page for CoreVideo CVDisplayLink pacing. */
#define EDEN_DISPLAY_VBLANK_PATH "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL /* "EDVBVLNK" */

#if __has_include(<eden/HarmonyMetrics.h>)
#include <eden/HarmonyMetrics.h>

/* Window hit-test parts (shared by SkyLightServer and host/guest unit tests). */
#ifndef WM_PART_CONTENT
#define WM_PART_CONTENT 0
#define WM_PART_TITLEBAR 1
#define WM_PART_CLOSE 2
#define WM_PART_MINIMIZE 3
#define WM_PART_ZOOM 4
#define WM_PART_RESIZE_L 10
#define WM_PART_RESIZE_R 11
#define WM_PART_RESIZE_T 12
#define WM_PART_RESIZE_B 13
#define WM_PART_RESIZE_TL 14
#define WM_PART_RESIZE_TR 15
#define WM_PART_RESIZE_BL 16
#define WM_PART_RESIZE_BR 17
#endif

#ifndef WM_MIN_WIN_W
#define WM_MIN_WIN_W 160
#define WM_MIN_WIN_H 100
#define WM_RESIZE_EDGE 6
#define WM_RESIZE_CORNER 12
#endif

/* CSD chrome is drawn by the app in points at the display scale. The surface size
 * says nothing about it: a 1:1 surface on a 2x display still has 2x chrome. */
static inline int sls_csd_control_hit(int32_t dx, int32_t dy, int index, double scale) {
    double x = HM_CSD_CONTROL_INSET_PT + index * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
    double y = (HM_CSD_TITLEBAR_HEIGHT_PT - HM_CSD_CONTROL_SIZE_PT) * 0.5;
    return dx >= hm_pt_to_px(x, scale) && dx < hm_pt_to_px(x + HM_CSD_CONTROL_SIZE_PT, scale) &&
           dy >= hm_pt_to_px(y, scale) && dy < hm_pt_to_px(y + HM_CSD_CONTROL_SIZE_PT, scale);
}

/* Pure window-rect hit-tester shared between SkyLightServer wm_hit_test_locked
 * and host/guest regression tests. Returns 1 if (px, py) hits the window. */
static inline int sls_hit_test_window_rect(int32_t px, int32_t py, int32_t wx, int32_t wy,
                                           int32_t ww, int32_t wh, int titled, int menubar_extra,
                                           int32_t level, int32_t tb_h, double disp_scale,
                                           int *out_part) {
    int hit = 0;
    int part = WM_PART_CONTENT;
    int smul = (tb_h > CA_TITLEBAR_HEIGHT) ? 2 : 1;
    double ssd_scale = hm_clamp_scale(disp_scale > 0.0 ? disp_scale : (double)smul);

    if (titled) {
        int edge = hm_pt_to_px(WM_RESIZE_EDGE, ssd_scale);
        int corner = hm_pt_to_px(WM_RESIZE_CORNER, ssd_scale);
        int tb_y = wy - tb_h;
        int x0 = wx - edge;
        int x1 = wx + ww + edge;
        int y0 = tb_y - edge;
        int y1 = wy + wh + edge;
        if (px >= x0 && px < x1 && py >= y0 && py < y1) {
            hit = 1;
            int on_l = (px < wx + edge);
            int on_r = (px >= wx + ww - edge);
            int on_t = (py < tb_y + edge);
            int on_b = (py >= wy + wh - edge);
            int corner_l = (px < wx + corner);
            int corner_r = (px >= wx + ww - corner);
            int corner_t = (py < tb_y + corner);
            int corner_b = (py >= wy + wh - corner);
            if (px >= wx + 6 * smul && px <= wx + 22 * smul && py >= tb_y + 4 * smul &&
                py <= wy - 4 * smul)
                part = WM_PART_CLOSE;
            else if (px >= wx + 26 * smul && px <= wx + 42 * smul && py >= tb_y + 4 * smul &&
                     py <= wy - 4 * smul)
                part = WM_PART_MINIMIZE;
            else if (px >= wx + 46 * smul && px <= wx + 62 * smul && py >= tb_y + 4 * smul &&
                     py <= wy - 4 * smul)
                part = WM_PART_ZOOM;
            else if ((on_l && corner_t) || (on_t && corner_l))
                part = WM_PART_RESIZE_TL;
            else if ((on_r && corner_t) || (on_t && corner_r))
                part = WM_PART_RESIZE_TR;
            else if ((on_l && corner_b) || (on_b && corner_l))
                part = WM_PART_RESIZE_BL;
            else if ((on_r && corner_b) || (on_b && corner_r))
                part = WM_PART_RESIZE_BR;
            else if (on_l)
                part = WM_PART_RESIZE_L;
            else if (on_r)
                part = WM_PART_RESIZE_R;
            else if (on_t)
                part = WM_PART_RESIZE_T;
            else if (on_b)
                part = WM_PART_RESIZE_B;
            else if (py >= tb_y && py < wy)
                part = WM_PART_TITLEBAR;
            else
                part = WM_PART_CONTENT;
        }
    } else if (!menubar_extra && level == 0 && ww >= WM_MIN_WIN_W && wh >= WM_MIN_WIN_H) {
        /* Client-side decorated normal app window (NSThemeFrame 32pt titlebar) */
        double csd_scale = ssd_scale;
        int edge = hm_pt_to_px(WM_RESIZE_EDGE, csd_scale);
        int corner = hm_pt_to_px(WM_RESIZE_CORNER, csd_scale);
        int csd_tb_h = hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, csd_scale);
        int x0 = wx - edge;
        int x1 = wx + ww + edge;
        int y0 = wy - edge;
        int y1 = wy + wh + edge;
        if (px >= x0 && px < x1 && py >= y0 && py < y1) {
            hit = 1;
            int on_l = (px < wx + edge);
            int on_r = (px >= wx + ww - edge);
            int on_t = (py < wy + edge);
            int on_b = (py >= wy + wh - edge);
            int corner_l = (px < wx + corner);
            int corner_r = (px >= wx + ww - corner);
            int corner_t = (py < wy + corner);
            int corner_b = (py >= wy + wh - corner);
            if (sls_csd_control_hit(px - wx, py - wy, 0, csd_scale))
                part = WM_PART_CLOSE;
            else if (sls_csd_control_hit(px - wx, py - wy, 1, csd_scale))
                part = WM_PART_MINIMIZE;
            else if (sls_csd_control_hit(px - wx, py - wy, 2, csd_scale))
                part = WM_PART_ZOOM;
            else if ((on_l && corner_t) || (on_t && corner_l))
                part = WM_PART_RESIZE_TL;
            else if ((on_r && corner_t) || (on_t && corner_r))
                part = WM_PART_RESIZE_TR;
            else if ((on_l && corner_b) || (on_b && corner_l))
                part = WM_PART_RESIZE_BL;
            else if ((on_r && corner_b) || (on_b && corner_r))
                part = WM_PART_RESIZE_BR;
            else if (on_l)
                part = WM_PART_RESIZE_L;
            else if (on_r)
                part = WM_PART_RESIZE_R;
            else if (on_t)
                part = WM_PART_RESIZE_T;
            else if (on_b)
                part = WM_PART_RESIZE_B;
            else if (py >= wy && py < wy + csd_tb_h)
                part = WM_PART_TITLEBAR;
            else
                part = WM_PART_CONTENT;
        }
    } else {
        if (px >= wx && px < wx + ww && py >= wy && py < wy + wh) {
            hit = 1;
            part = WM_PART_CONTENT;
        }
    }
    if (out_part != NULL)
        *out_part = part;
    return hit;
}

/* Cmd+Tab Application Switcher state machine & HiDPI HUD layout (P1-LIVE-3).
 * Shared between SkyLightServer.c, SLChromeRender.c, CARenderServerCore.c,
 * and host ASan/UBSan unit tests. */
typedef struct sls_switcher_state {
    int cmd_left;
    int cmd_right;
    int shift_left;
    int shift_right;
    int ctrl_left;
    int ctrl_right;
    int alt_left;
    int alt_right;
    int active;
    int count;
    int selected;
    int suppress_tab_up;
    int suppress_esc_up;
    int suppress_lock_q_up;
    int suppress_beacon_space_up;
} sls_switcher_state_t;

typedef enum {
    SLS_SW_ACT_NONE = 0,
    SLS_SW_ACT_OPEN_OR_STEP = 1,
    SLS_SW_ACT_COMMIT = 2,
    SLS_SW_ACT_CANCEL = 3,
    SLS_SW_ACT_SWALLOW = 4,
    SLS_SW_ACT_SHIELD_BLOCKED = 5,
    SLS_SW_ACT_LOCK_SCREEN = 6,
    SLS_SW_ACT_TOGGLE_BEACON = 7,
} sls_switcher_key_action_t;

static inline sls_switcher_key_action_t sls_switcher_handle_key(sls_switcher_state_t *st,
                                                                uint32_t usage, int down,
                                                                int shield_active, int app_count,
                                                                int *out_consumed) {
    if (out_consumed != NULL)
        *out_consumed = 0;
    if (st == NULL)
        return SLS_SW_ACT_NONE;

    if (usage == 0xE3u)
        st->cmd_left = (down != 0);
    else if (usage == 0xE7u)
        st->cmd_right = (down != 0);
    else if (usage == 0xE1u)
        st->shift_left = (down != 0);
    else if (usage == 0xE5u)
        st->shift_right = (down != 0);
    else if (usage == 0xE0u)
        st->ctrl_left = (down != 0);
    else if (usage == 0xE4u)
        st->ctrl_right = (down != 0);
    else if (usage == 0xE2u)
        st->alt_left = (down != 0);
    else if (usage == 0xE6u)
        st->alt_right = (down != 0);

    int cmd_held = st->cmd_left || st->cmd_right;
    int shift_held = st->shift_left || st->shift_right;
    int ctrl_held = st->ctrl_left || st->ctrl_right;
    int alt_held = st->alt_left || st->alt_right;

    /* Swallow the matching 'q' key-up from Ctrl+Cmd+Q even if the Lock-Screen
     * shield has already activated in between key-down and key-up (P2-LIVE-20). */
    if (usage == 0x14u && down == 0 && st->suppress_lock_q_up) {
        st->suppress_lock_q_up = 0;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SWALLOW;
    }

    /* Swallow the matching Space key-up from Cmd+Space so the previously
     * focused app never receives a stray space (P1-LIVE-3). */
    if (usage == 0x2Cu && down == 0 && st->suppress_beacon_space_up) {
        st->suppress_beacon_space_up = 0;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SWALLOW;
    }

    if (shield_active) {
        st->active = 0;
        st->suppress_tab_up = 0;
        st->suppress_esc_up = 0;
        if (cmd_held && down != 0 &&
            (usage == 0x2Bu || usage == 0x14u || usage == 0x1Au || usage == 0x10u ||
             usage == 0x0Bu || usage == 0x35u || usage == 0x2Cu)) {
            if (out_consumed != NULL)
                *out_consumed = 1;
            return SLS_SW_ACT_SHIELD_BLOCKED;
        }
        return SLS_SW_ACT_NONE;
    }

    /* Ctrl+Cmd+Q: intercept and suppress delivery to focused clients (P2-LIVE-20). */
    if (!st->active && ctrl_held && cmd_held && usage == 0x14u && down != 0) {
        st->suppress_lock_q_up = 1;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_LOCK_SCREEN;
    }

    /* Cmd+Space: launch or toggle Beacon.app (P1-LIVE-3). */
    if (!st->active && cmd_held && !ctrl_held && !alt_held && usage == 0x2Cu && down != 0) {
        st->suppress_beacon_space_up = 1;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_TOGGLE_BEACON;
    }

    if (cmd_held && usage == 0x2Bu && down != 0) {
        if (app_count <= 0)
            return SLS_SW_ACT_NONE;
        st->count = app_count;
        st->suppress_tab_up = 1;
        if (!st->active) {
            st->active = 1;
            st->selected = (app_count > 1) ? (shift_held ? (app_count - 1) : 1) : 0;
        } else if (shift_held) {
            st->selected = (st->selected - 1 + app_count) % app_count;
        } else {
            st->selected = (st->selected + 1) % app_count;
        }
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_OPEN_OR_STEP;
    }

    if (usage == 0x2Bu && down == 0 && (st->active || st->suppress_tab_up)) {
        st->suppress_tab_up = 0;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SWALLOW;
    }

    if (!cmd_held && (usage == 0xE3u || usage == 0xE7u) && st->active) {
        st->active = 0;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_COMMIT;
    }

    if (usage == 0x29u && down != 0 && st->active) {
        st->active = 0;
        st->suppress_esc_up = 1;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_CANCEL;
    }

    if (usage == 0x29u && down == 0 && st->suppress_esc_up) {
        st->suppress_esc_up = 0;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SWALLOW;
    }

    if (st->active && usage != 0xE3u && usage != 0xE7u && usage != 0xE1u && usage != 0xE5u) {
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SWALLOW;
    }

    return SLS_SW_ACT_NONE;
}

typedef struct sls_switcher_hud_layout {
    int32_t tile_w;
    int32_t gap;
    int32_t pad_x;
    int32_t pad_y;
    int32_t panel_w;
    int32_t panel_h;
    int32_t px;
    int32_t py;
    int32_t tile_h;
    int32_t icon_sz;
    int32_t icon_pad_y;
    int32_t label_gap_y;
    int32_t label_h;
    int32_t margin_l;
    int32_t margin_r;
    int32_t margin_t;
    int32_t margin_b;
    int32_t dirty_y0;
    int32_t dirty_y1;
} sls_switcher_hud_layout_t;

static inline void sls_switcher_compute_layout(uint32_t disp_w, uint32_t disp_h, int32_t mb_h,
                                               int app_count, float backing_scale,
                                               sls_switcher_hud_layout_t *out) {
    if (out == NULL)
        return;
    double sc = hm_clamp_scale((double)(backing_scale >= 1.0f ? backing_scale : 1.0f));
    int count = (app_count > 0) ? app_count : 1;
    if (count > CA_SWITCHER_MAX_APPS)
        count = CA_SWITCHER_MAX_APPS;

    out->tile_w = hm_pt_to_px(118.0, sc);
    out->gap = hm_pt_to_px(10.0, sc);
    out->pad_x = hm_pt_to_px(18.0, sc);
    out->pad_y = hm_pt_to_px(12.0, sc);
    out->panel_h = hm_pt_to_px(118.0, sc);
    out->tile_h = out->panel_h - 2 * out->pad_y;
    out->icon_sz = hm_pt_to_px(56.0, sc);
    out->icon_pad_y = hm_pt_to_px(8.0, sc);
    out->label_gap_y = hm_pt_to_px(5.0, sc);
    out->label_h = hm_pt_to_px(20.0, sc);

    int32_t outer_margin_x = hm_pt_to_px(20.0, sc);
    int32_t max_w = (int32_t)disp_w - 2 * outer_margin_x;
    if (max_w < out->tile_w)
        max_w = (int32_t)disp_w;
    int32_t panel_w = 2 * out->pad_x + count * out->tile_w + (count - 1) * out->gap;
    if (panel_w > max_w)
        panel_w = max_w;
    out->panel_w = panel_w;
    out->px = ((int32_t)disp_w - out->panel_w) / 2;
    out->py = ((int32_t)disp_h - out->panel_h) / 2;
    if (out->py < mb_h)
        out->py = mb_h;

    out->margin_l = hm_pt_to_px(52.0, sc);
    out->margin_r = hm_pt_to_px(52.0, sc);
    out->margin_t = hm_pt_to_px(32.0, sc);
    out->margin_b = hm_pt_to_px(64.0, sc);

    int32_t y0 = out->py - out->margin_t - hm_pt_to_px(12.0, sc);
    if (y0 < mb_h)
        y0 = mb_h;
    int32_t y1 = out->py + out->panel_h + out->margin_b + hm_pt_to_px(8.0, sc);
    if (y1 > (int32_t)disp_h)
        y1 = (int32_t)disp_h;
    out->dirty_y0 = y0;
    out->dirty_y1 = y1;
}

/* Strict-C11 ASCII case-insensitive substring match (safe under -std=c11). */
static inline int ca_ascii_contains_ci(const char *haystack, const char *needle) {
    if (haystack == NULL || needle == NULL || needle[0] == '\0')
        return 0;
    for (const char *h = haystack; *h != '\0'; h++) {
        const char *p = h;
        const char *q = needle;
        while (*p != '\0' && *q != '\0') {
            unsigned char cp = (unsigned char)*p;
            unsigned char cq = (unsigned char)*q;
            if (cp >= 'A' && cp <= 'Z')
                cp = (unsigned char)(cp + ('a' - 'A'));
            if (cq >= 'A' && cq <= 'Z')
                cq = (unsigned char)(cq + ('a' - 'A'));
            if (cp != cq)
                break;
            p++;
            q++;
        }
        if (*q == '\0')
            return 1;
    }
    return 0;
}

/* P2-LIVE-22: Scale Alacritty's client NSThemeFrame 32pt titlebar crop by
 * backing_scale via HarmonyMetrics so @1x crops 32px and @2x crops 64px,
 * leaving zero clipped duplicate titlebar and zero bottom clipping (crop_bot=0). */
static inline void ca_alacritty_surface_crop(int titled, int32_t win_h, const char *title,
                                             float backing_scale, int32_t *out_crop_top,
                                             int32_t *out_crop_bot) {
    int32_t top = 0;
    int32_t bot = 0;
    double sc = hm_clamp_scale((double)(backing_scale >= 1.0f ? backing_scale : 1.0f));
    int32_t min_h = hm_pt_to_px(80.0, sc);
    if (titled && win_h > min_h && ca_ascii_contains_ci(title, "Alacritty")) {
        top = hm_pt_to_px(32.0, sc);
        if (top >= win_h)
            top = 0;
        bot = 0;
    }
    if (out_crop_top != NULL)
        *out_crop_top = top;
    if (out_crop_bot != NULL)
        *out_crop_bot = bot;
}

/* P2-LIVE-25: Compute source IOSurface row range [y0, y0 + span) directly in
 * backing-surface pixel coordinates (independent of resized window height rh)
 * so bottom-right resize at @2x never inflates crop_top_px when rh < sh or
 * exposes client NSThemeFrame chrome when rh > sh. */
static inline void ca_surface_crop_src_rows(uint32_t surf_h, int32_t crop_top_px,
                                            int32_t crop_bot_px, uint32_t *out_y0,
                                            uint32_t *out_span) {
    uint32_t y0 = 0;
    uint32_t yb = 0;
    if (surf_h == 0) {
        if (out_y0 != NULL)
            *out_y0 = 0;
        if (out_span != NULL)
            *out_span = 0;
        return;
    }
    if (crop_top_px > 0) {
        y0 = ((uint32_t)crop_top_px < surf_h) ? (uint32_t)crop_top_px : (surf_h - 1u);
    }
    if (crop_bot_px > 0) {
        uint32_t rem = (surf_h > y0 + 1u) ? (surf_h - y0 - 1u) : 0u;
        yb = ((uint32_t)crop_bot_px <= rem) ? (uint32_t)crop_bot_px : rem;
    }
    uint32_t span = (surf_h > y0 + yb) ? (surf_h - y0 - yb) : 1u;
    if (out_y0 != NULL)
        *out_y0 = y0;
    if (out_span != NULL)
        *out_span = span;
}

static inline void ca_surface_crop_uv_y(uint32_t surf_h, int32_t crop_top_px, int32_t crop_bot_px,
                                        float *out_uv_off_y, float *out_uv_scale_y) {
    if (surf_h == 0 || (crop_top_px <= 0 && crop_bot_px <= 0)) {
        if (out_uv_off_y != NULL)
            *out_uv_off_y = 0.0f;
        if (out_uv_scale_y != NULL)
            *out_uv_scale_y = 1.0f;
        return;
    }
    uint32_t y0 = 0, span = 0;
    ca_surface_crop_src_rows(surf_h, crop_top_px, crop_bot_px, &y0, &span);
    if (out_uv_off_y != NULL)
        *out_uv_off_y = (float)y0 / (float)surf_h;
    if (out_uv_scale_y != NULL)
        *out_uv_scale_y = (float)span / (float)surf_h;
}

/* P1-LIVE-51: Clamp normal non-menubar/non-fullscreen window Y below the top
 * Menu Bar (CSD: y >= mb_h; SSD: y >= mb_h + tb_h) so AppKit CSD windows such
 * as Hex Fiend cannot place their titlebar behind the Menu Bar, while exempting
 * fullscreen windows, menubar extras, high-level overlays (Dock/MenuBar/Shield),
 * and thin untitled menu-bar strip windows. */
static inline int32_t sls_clamp_window_y_below_menubar(int32_t y, int32_t w, int32_t h, int titled,
                                                       int menubar_extra, int32_t level,
                                                       uint32_t disp_w, uint32_t disp_h,
                                                       float backing_scale) {
    if (menubar_extra != 0 || level >= 20)
        return y;
    if (disp_w > 0 && disp_h > 0 && w >= (int32_t)disp_w && h >= (int32_t)disp_h)
        return y;
    double sc = hm_clamp_scale((double)(backing_scale >= 1.0f ? backing_scale : 1.0f));
    int32_t mb_h = hm_pt_to_px((double)CA_MENUBAR_HEIGHT, sc);
    int32_t tb_h = hm_pt_to_px((double)CA_TITLEBAR_HEIGHT, sc);
    int32_t strip_tol = hm_pt_to_px(4.0, sc);
    if (!titled && h > 0 && h <= mb_h + strip_tol)
        return y;
    int32_t min_y = titled ? (mb_h + tb_h) : mb_h;
    return (y < min_y) ? min_y : y;
}

/* P2-LIVE-1: Optically center single-line chrome text (titlebar/menubar) in
 * Quartz bottom-left coordinates [0, box_h] using capHeight when available,
 * clamped so ascenders and descenders never clip at 1x (26px) or 2x (52px). */
static inline double ca_chrome_text_baseline_y(double box_h, double asc, double desc,
                                               double cap_h) {
    if (box_h <= 0.0)
        return 0.0;
    double abs_desc = (desc < 0.0) ? -desc : desc;
    double fallback = (box_h - (asc - abs_desc)) * 0.5;
    double y = (cap_h > 0.0) ? ((box_h - cap_h) * 0.5) : fallback;
    double min_y = abs_desc + 0.5;
    double max_y = box_h - asc - 0.5;
    if (min_y <= max_y) {
        if (y < min_y)
            y = min_y;
        if (y > max_y)
            y = max_y;
    } else {
        y = fallback;
        if (y < 0.0)
            y = 0.0;
        if (y > box_h)
            y = box_h;
    }
    return y;
}
#endif

/* P1-LIVE-44: Opaque-window compositing & multi-window Z-order invariants.
 * Normal opaque windows without a translucent backdrop material must occlude
 * underlying windows even if their client backing IOSurface (e.g. OpenGL/Mesa)
 * leaves alpha < 255 in opaque client pixels. */
static inline int ca_window_should_force_opaque(int opaque, int has_backdrop) {
    return (opaque != 0 && !has_backdrop) ? 1 : 0;
}

static inline uint32_t ca_composite_surface_pixel_bgra(uint32_t dst, uint32_t spx, int force_opaque,
                                                       uint32_t eff_alpha_u8) {
    if (eff_alpha_u8 == 0u)
        return dst;
    uint32_t sb = spx & 0xffu;
    uint32_t sg = (spx >> 8) & 0xffu;
    uint32_t sr = (spx >> 16) & 0xffu;
    uint32_t sa = force_opaque ? 255u : ((spx >> 24) & 0xffu);
    if (eff_alpha_u8 < 255u) {
        sb = (sb * eff_alpha_u8 + 127u) / 255u;
        sg = (sg * eff_alpha_u8 + 127u) / 255u;
        sr = (sr * eff_alpha_u8 + 127u) / 255u;
        sa = (sa * eff_alpha_u8 + 127u) / 255u;
    }
    if (sa == 0u)
        return dst;
    if (sa == 255u)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t ia = 255u - sa;
    uint32_t rb = sb + (db * ia + 127u) / 255u;
    uint32_t rg = sg + (dg * ia + 127u) / 255u;
    uint32_t rr = sr + (dr * ia + 127u) / 255u;
    if (rb > 255u)
        rb = 255u;
    if (rg > 255u)
        rg = 255u;
    if (rr > 255u)
        rr = 255u;
    return (255u << 24) | (rr << 16) | (rg << 8) | rb;
}

typedef struct sls_zorder_item {
    uint32_t wid;
    uint64_t app_id;
    int32_t level;
    uint64_t z_order;
    int onscreen;
    int minimized;
    int closed_by_wm;
    int menubar_extra;
    int has_surface;
} sls_zorder_item_t;

static inline int sls_is_normal_focusable_window(const sls_zorder_item_t *w) {
    if (w == NULL)
        return 0;
    return (w->onscreen && !w->minimized && !w->closed_by_wm && !w->menubar_extra &&
            w->level < 20 && w->has_surface)
               ? 1
               : 0;
}

/* Stable back-to-front sort: ascending (level, z_order). */
static inline void sls_sort_zorder_back_to_front(sls_zorder_item_t *items, size_t n) {
    if (items == NULL || n < 2)
        return;
    for (size_t i = 1; i < n; i++) {
        sls_zorder_item_t key = items[i];
        size_t j = i;
        while (j > 0 && (items[j - 1].level > key.level ||
                         (items[j - 1].level == key.level && items[j - 1].z_order > key.z_order))) {
            items[j] = items[j - 1];
            j--;
        }
        items[j] = key;
    }
}

/* Returns 1 if focused_wid is strictly topmost among all onscreen normal windows. */
static inline int sls_focused_is_topmost_normal(const sls_zorder_item_t *items, size_t n,
                                                uint32_t focused_wid) {
    if (items == NULL || focused_wid == 0)
        return 0;
    const sls_zorder_item_t *f = NULL;
    for (size_t i = 0; i < n; i++) {
        if (items[i].wid == focused_wid) {
            f = &items[i];
            break;
        }
    }
    if (!sls_is_normal_focusable_window(f))
        return 0;
    for (size_t i = 0; i < n; i++) {
        const sls_zorder_item_t *w = &items[i];
        if (w == f || !sls_is_normal_focusable_window(w))
            continue;
        if (w->level > f->level || (w->level == f->level && w->z_order >= f->z_order))
            return 0;
    }
    return 1;
}

/* Raise target_wid (and its onscreen normal app siblings) strictly above all other
 * normal windows (< 20), normalizing level drift so target_wid can never remain
 * trapped beneath another normal window. Returns 1 if target_wid was raised. */
static inline int sls_raise_app_zorder(sls_zorder_item_t *items, size_t n, uint32_t target_wid,
                                       uint64_t *next_z) {
    if (items == NULL || target_wid == 0 || next_z == NULL)
        return 0;
    sls_zorder_item_t *target = NULL;
    int32_t max_normal_level = 0;
    for (size_t i = 0; i < n; i++) {
        if (items[i].wid == target_wid)
            target = &items[i];
        if (sls_is_normal_focusable_window(&items[i]) && items[i].level > max_normal_level)
            max_normal_level = items[i].level;
    }
    if (target == NULL)
        return 0;
    if (!target->menubar_extra && target->level < 20) {
        if (target->level < max_normal_level)
            target->level = max_normal_level;
        if (target->app_id != 0) {
            for (size_t i = 0; i < n; i++) {
                sls_zorder_item_t *w = &items[i];
                if (w == target || w->app_id != target->app_id)
                    continue;
                if (!w->onscreen || w->minimized || w->closed_by_wm)
                    continue;
                if (w->menubar_extra || w->level >= 20)
                    continue;
                if (w->level < target->level)
                    w->level = target->level;
                w->z_order = ++(*next_z);
            }
        }
    }
    target->z_order = ++(*next_z);
    return 1;
}

/* Select the best window index to activate among matched normal windows:
 * prefers onscreen non-minimized windows, breaking ties by highest (level, z_order).
 * Falls back to highest (level, z_order) among matched non-closed windows.
 * Returns -1 if no eligible candidate matched. */
static inline int sls_select_activate_candidate(const sls_zorder_item_t *items, const int *matched,
                                                size_t n) {
    if (items == NULL || matched == NULL || n == 0)
        return -1;
    int best_idx = -1;
    int best_onscreen = -1;
    int32_t best_level = 0;
    uint64_t best_z = 0;
    for (size_t i = 0; i < n; i++) {
        if (!matched[i])
            continue;
        const sls_zorder_item_t *w = &items[i];
        if (w->closed_by_wm || !w->has_surface || w->menubar_extra || w->level >= 20)
            continue;
        int is_live = (w->onscreen && !w->minimized) ? 1 : 0;
        if (best_idx < 0 || is_live > best_onscreen ||
            (is_live == best_onscreen &&
             (w->level > best_level || (w->level == best_level && w->z_order > best_z)))) {
            best_idx = (int)i;
            best_onscreen = is_live;
            best_level = w->level;
            best_z = w->z_order;
        }
    }
    return best_idx;
}

/* Decide whether closing a server-drawn (SSD) window should send graceful
 * SIGTERM to its owning process: true when the window is server-titled (SSD),
 * belongs to a valid user process (pid > 1 and != server_pid), and has no
 * remaining onscreen normal windows. */
static inline int sls_ssd_close_should_terminate(int titled, int32_t owner_pid, int32_t server_pid,
                                                 int remaining_onscreen_normal) {
    if (!titled)
        return 0;
    if (owner_pid <= 1 || owner_pid == server_pid)
        return 0;
    return (remaining_onscreen_normal == 0) ? 1 : 0;
}

#define SLS_PTR_QUEUE_CAP 32u

typedef struct sls_ptr_transition {
    uint32_t target_wid;
    int32_t x;
    int32_t y;
    uint32_t btn;
    uint32_t seq;
} sls_ptr_transition_t;

typedef struct sls_ptr_transition_queue {
    sls_ptr_transition_t items[SLS_PTR_QUEUE_CAP];
    uint32_t head;
    uint32_t count;
} sls_ptr_transition_queue_t;

/* Record a pointer button-down/button-up transition at its exact coordinates.
 * Pure motion events (btn == prev_btn) are never queued and never overwrite
 * pending button transitions (P2-LIVE-43). Returns 1 if queued, 0 otherwise. */
static inline int sls_ptr_queue_push_event(sls_ptr_transition_queue_t *q, uint32_t target_wid,
                                           int32_t x, int32_t y, uint32_t btn, uint32_t prev_btn,
                                           uint32_t seq) {
    if (q == NULL || btn == prev_btn)
        return 0;
    if (q->count >= SLS_PTR_QUEUE_CAP) {
        q->head = (q->head + 1u) % SLS_PTR_QUEUE_CAP;
        q->count = SLS_PTR_QUEUE_CAP - 1u;
    }
    uint32_t idx = (q->head + q->count) % SLS_PTR_QUEUE_CAP;
    q->items[idx].target_wid = target_wid;
    q->items[idx].x = x;
    q->items[idx].y = y;
    q->items[idx].btn = btn;
    q->items[idx].seq = seq;
    q->count++;
    return 1;
}

/* Pop the oldest pending button transition matching query_wid (or untargeted
 * target_wid == 0), preserving exact button-down/button-up coordinates across
 * subsequent pointer motion. Global polls (query_wid == 0) only pop untargeted
 * entries so they cannot steal a window's pending release. Returns 1 if a
 * queued transition was returned, 0 if live state was returned. */
static inline int sls_ptr_queue_pop_or_live(sls_ptr_transition_queue_t *q, uint32_t query_wid,
                                            int32_t live_x, int32_t live_y, uint32_t live_btn,
                                            uint32_t live_seq, int32_t *out_x, int32_t *out_y,
                                            uint32_t *out_btn, uint32_t *out_seq) {
    if (q != NULL && q->count > 0u) {
        for (uint32_t offset = 0; offset < q->count; offset++) {
            uint32_t idx = (q->head + offset) % SLS_PTR_QUEUE_CAP;
            uint32_t twid = q->items[idx].target_wid;
            int matches = (query_wid != 0u) ? (twid == query_wid || twid == 0u) : (twid == 0u);
            if (!matches)
                continue;
            sls_ptr_transition_t ev = q->items[idx];
            for (uint32_t k = offset; k + 1u < q->count; k++) {
                uint32_t dst = (q->head + k) % SLS_PTR_QUEUE_CAP;
                uint32_t src = (q->head + k + 1u) % SLS_PTR_QUEUE_CAP;
                q->items[dst] = q->items[src];
            }
            q->count--;
            if (q->count == 0u)
                q->head = 0u;
            if (out_x != NULL)
                *out_x = ev.x;
            if (out_y != NULL)
                *out_y = ev.y;
            if (out_btn != NULL)
                *out_btn = ev.btn;
            if (out_seq != NULL)
                *out_seq = ev.seq;
            return 1;
        }
    }
    if (out_x != NULL)
        *out_x = live_x;
    if (out_y != NULL)
        *out_y = live_y;
    if (out_btn != NULL)
        *out_btn = live_btn;
    if (out_seq != NULL)
        *out_seq = live_seq;
    return 0;
}

/* Remove all queued pointer transitions targeting wid (e.g. on window close/destroy). */
static inline void sls_ptr_queue_drop_wid(sls_ptr_transition_queue_t *q, uint32_t wid) {
    if (q == NULL || wid == 0u || q->count == 0u)
        return;
    sls_ptr_transition_t kept[SLS_PTR_QUEUE_CAP];
    uint32_t new_count = 0u;
    for (uint32_t offset = 0; offset < q->count; offset++) {
        uint32_t idx = (q->head + offset) % SLS_PTR_QUEUE_CAP;
        if (q->items[idx].target_wid != wid)
            kept[new_count++] = q->items[idx];
    }
    q->head = 0u;
    q->count = new_count;
    for (uint32_t i = 0; i < new_count; i++)
        q->items[i] = kept[i];
}

/* -------------------------------------------------------------------------
 * P2-LIVE-58: VirtIO-GPU hardware cursor top-left coordinate from pointer
 * coordinate and hotspot. QEMU Cocoa renders cursor bitmaps at (pos.x, pos.y)
 * without reliably applying host hotspot shifts across shape changes, so we
 * subtract (hot_x, hot_y) here and pass (0, 0) as the VirtIO hotspot.
 * ------------------------------------------------------------------------- */
static inline void ca_hw_cursor_compute_pos(int32_t x, int32_t y, int32_t hot_x, int32_t hot_y,
                                            uint32_t *out_pos_x, uint32_t *out_pos_y) {
    int32_t hx = (hot_x > 0) ? hot_x : 0;
    int32_t hy = (hot_y > 0) ? hot_y : 0;
    int32_t px = x - hx;
    int32_t py = y - hy;
    if (out_pos_x)
        *out_pos_x = (px > 0) ? (uint32_t)px : 0u;
    if (out_pos_y)
        *out_pos_y = (py > 0) ? (uint32_t)py : 0u;
}

/* -------------------------------------------------------------------------
 * P2-LIVE-60: Minimized window ghost-restore guard.
 * kCGSOrderAbove / kCGSOrderBelow must NEVER clear minimized; only explicit
 * unminimize requests (Dock click, Cmd+Tab, CA_WM_ACT_DEMINIATURIZE) restore.
 * ------------------------------------------------------------------------- */
static inline int sls_order_should_unminimize(int minimized, int place, int explicit_unminimize) {
    (void)place;
    return (minimized != 0 && explicit_unminimize != 0) ? 1 : 0;
}

static inline int sls_window_is_hittable(int used, int onscreen, int minimized, int closed_by_wm,
                                         int has_surface) {
    return (used && onscreen && !minimized && !closed_by_wm && has_surface) ? 1 : 0;
}

/* -------------------------------------------------------------------------
 * P1-LIVE-62 / P2-LIVE-27: Scroll-wheel target window routing.
 * Routes scroll events to the hittable window under the pointer, falling back
 * to the focused window if onscreen and not minimized/closed, while honoring
 * any active Lock-Screen shield window. Returns 0 if no target is eligible.
 * ------------------------------------------------------------------------- */
static inline uint32_t sls_select_scroll_target_wid(uint32_t shield_wid, uint32_t hit_wid,
                                                    int hit_onscreen, int hit_minimized,
                                                    int hit_closed, uint32_t focused_wid,
                                                    int focused_onscreen, int focused_minimized,
                                                    int focused_closed, int *out_shield_blocked) {
    if (out_shield_blocked)
        *out_shield_blocked = 0;
    if (shield_wid != 0u) {
        if (out_shield_blocked && hit_wid != shield_wid)
            *out_shield_blocked = 1;
        return shield_wid;
    }
    if (hit_wid != 0u && hit_onscreen && !hit_minimized && !hit_closed)
        return hit_wid;
    if (focused_wid != 0u && focused_onscreen && !focused_minimized && !focused_closed)
        return focused_wid;
    return 0u;
}

/* P2-LIVE-63: Darwin notifyd topic for focus-change push notifications. */
#define CA_FOCUS_CHANGED_NOTIFY_NAME "org.edenos.skylight.focusChanged"

/* Tracks the last focused window ID successfully published via notifyd.
 * Bit 32 = initialized, bits 31..0 = last_published_wid. Stored in a single
 * 64-bit word so lock-ordered readers under g_wlock can check for changes
 * atomically without taking g_focus_pub_lock (lock order: g_focus_pub_lock ->
 * g_wlock, never reverse). */
typedef struct ca_focus_notify_state {
    uint64_t published_packed;
} ca_focus_notify_state_t;

static inline int ca_focus_notify_should_publish(const ca_focus_notify_state_t *st,
                                                 uint32_t focused_wid) {
    if (!st)
        return 0;
    uint64_t packed = __atomic_load_n(&st->published_packed, __ATOMIC_ACQUIRE);
    if ((packed >> 32) != 0ULL && (uint32_t)packed == focused_wid)
        return 0;
    return 1;
}

static inline void ca_focus_notify_commit(ca_focus_notify_state_t *st, uint32_t focused_wid) {
    if (!st)
        return;
    uint64_t packed = (1ULL << 32) | (uint64_t)focused_wid;
    __atomic_store_n(&st->published_packed, packed, __ATOMIC_RELEASE);
}

static inline void ca_focus_notify_reset(ca_focus_notify_state_t *st) {
    if (!st)
        return;
    __atomic_store_n(&st->published_packed, 0ULL, __ATOMIC_RELEASE);
}

typedef struct ca_focus_notify_ops {
    uint32_t (*read_latest_wid)(void *ctx);
    int (*ensure_token)(void *ctx, int *tok_io);
    int (*set_state)(void *ctx, int tok, uint64_t state);
    int (*post)(void *ctx);
    void (*cancel_token)(void *ctx, int tok);
} ca_focus_notify_ops_t;

/* Serialized publisher (caller must hold g_focus_pub_lock, never g_wlock).
 * Re-reads the latest focused_wid via ops->read_latest_wid() so concurrent
 * focus mutations always converge to the newest wid without stale overwrites.
 * Only commits *st after ensure_token/set_state/post all succeed; on any
 * notifyd error, cancels and invalidates *tok_io and resets *st so a later
 * call retries cleanly once notifyd is available. Returns 0 on success, -1 on
 * error. */
static inline int ca_focus_notify_sync(ca_focus_notify_state_t *st, int *tok_io, int invalid_tok,
                                       const ca_focus_notify_ops_t *ops, void *ctx) {
    if (!st || !tok_io || !ops || !ops->read_latest_wid || !ops->ensure_token || !ops->set_state ||
        !ops->post)
        return -1;

    for (int attempt = 0; attempt < 8; attempt++) {
        uint32_t wid = ops->read_latest_wid(ctx);
        if (!ca_focus_notify_should_publish(st, wid))
            return 0;

        if (*tok_io == invalid_tok) {
            if (ops->ensure_token(ctx, tok_io) != 0 || *tok_io == invalid_tok) {
                ca_focus_notify_reset(st);
                return -1;
            }
        }

        if (ops->set_state(ctx, *tok_io, (uint64_t)wid) != 0 || ops->post(ctx) != 0) {
            if (ops->cancel_token)
                ops->cancel_token(ctx, *tok_io);
            *tok_io = invalid_tok;
            ca_focus_notify_reset(st);
            return -1;
        }

        ca_focus_notify_commit(st, wid);

        if (ops->read_latest_wid(ctx) == wid)
            return 0;
    }
    return 0;
}

#endif /* _CA_RENDER_SERVER_CORE_H_ */
