/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.h -- Minimal CARenderServer compositor & display
 * presentation engine hosted inside SkyLightServer (com.apple.CARenderServer).
 * CANON Phase 4D + Desktop GUI Basics.
 */
#ifndef _CA_RENDER_SERVER_CORE_H_
#define _CA_RENDER_SERVER_CORE_H_

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <mach/mach.h>
#include <IOSurface/IOSurfaceRef.h>
#include "CARenderProto.h"
#include "SLBackdropBlur.h"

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
    int resize_blit;
    int resize_part;
    int32_t resize_scale_num_w, resize_scale_den_w;
    int32_t resize_scale_num_h, resize_scale_den_h;
    int dragging;
    int menubar_extra;
    int traffic_hover;
    int hover_button;   /* 0=none, 1=close, 2=minimize, 3=zoom */
    int pressed_button; /* 0=none, 1=close, 2=minimize, 3=zoom */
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
    uint32_t content_rev;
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

/* Padded backdrop-blur source expansion for a damaged clip.  Each target has
 * the window frame that triggers expansion and the padded blur ROI the clip
 * must cover once it touches that window.  Expansion is repeated to a fixed
 * point because one target's ROI can pull in another target that was already
 * visited in the same pass. */
#define CA_BLUR_CLIP_MAX_PASSES 128
#define CA_BLUR_CLIP_MAX_TARGETS 65
typedef struct ca_blur_clip_target {
    ca_dirty_rect_t frame;
    ca_dirty_rect_t roi;
} ca_blur_clip_target_t;

static inline int ca_window_uses_backdrop_blur(int32_t material, int blur_enabled) {
    if (material <= SL_BACKDROP_MATERIAL_NONE || material > SL_BACKDROP_MATERIAL_MAX)
        return 0;
    if (blur_enabled)
        return 1;
    /* Modern non-High-Contrast Dock, Popover, and Menu surfaces run the
     * FluidTouch optical glass pipeline even when global backdrop blur is OFF
     * (matches apply_backdrop_fast_or_blur_bgra in CARenderServerCore.c). */
    return (sl_backdrop_theme_supports_blur() && !sl_backdrop_get_harmony_high_contrast() &&
            (material == SL_BACKDROP_MATERIAL_DOCK || material == SL_BACKDROP_MATERIAL_POPOVER ||
             material == SL_BACKDROP_MATERIAL_MENU));
}

static inline int32_t ca_window_backdrop_blur_pad(int32_t material, float blur_r) {
    int32_t pad = sl_backdrop_blur_pad(blur_r);
    /* SLFluidTouch caps its mip-pyramid sampling halo at 48 px. */
    if (sl_backdrop_theme_supports_blur() && !sl_backdrop_get_harmony_high_contrast() &&
        (material == SL_BACKDROP_MATERIAL_DOCK || material == SL_BACKDROP_MATERIAL_POPOVER ||
         material == SL_BACKDROP_MATERIAL_MENU || material == SL_BACKDROP_MATERIAL_HUD_WINDOW)) {
        if (pad < 48)
            pad = 48;
    }
    return pad;
}

static inline size_t ca_collect_blur_clip_targets_for_mode(ca_blur_clip_target_t *targets,
                                                           size_t max_targets,
                                                           const ca_window_snapshot_t *wins,
                                                           size_t nwins, uint32_t disp_w,
                                                           int32_t menubar_h, int32_t titlebar_h,
                                                           float scale, int blur_enabled) {
    if (targets == NULL || max_targets == 0)
        return 0;
    size_t n = 0;
    /* The menu bar is a full-width backdrop-blurred surface drawn by the
     * compositor itself when global backdrop blur is enabled.  Any dirty clip
     * touching it must recomposite clean background across the padded blur ROI,
     * or the blur samples stale finished-bar pixels outside the clip. */
    if (blur_enabled && disp_w > 0 && menubar_h > 0 && n < max_targets) {
        float blur_r = sl_backdrop_resolve_blur_radius(SL_BACKDROP_MATERIAL_MENUBAR, 0.0f, scale);
        int32_t pad = sl_backdrop_blur_pad(blur_r);
        targets[n].frame = (ca_dirty_rect_t){0, 0, (int32_t)disp_w, menubar_h};
        targets[n].roi = (ca_dirty_rect_t){-pad, -pad, (int32_t)disp_w + pad, menubar_h + pad};
        n++;
    }
    for (size_t wi = 0; wins != NULL && wi < nwins && n < max_targets; wi++) {
        const ca_window_snapshot_t *w = &wins[wi];
        if (w->menubar_extra || w->w <= 0 || w->h <= 0 ||
            !ca_window_uses_backdrop_blur(w->backdrop_material, blur_enabled))
            continue;
        int32_t fx = w->x;
        int32_t fy = w->titled ? (w->y - titlebar_h) : w->y;
        int32_t fw = w->w;
        int32_t fh = w->titled ? (w->h + titlebar_h) : w->h;
        float blur_r =
            sl_backdrop_resolve_blur_radius(w->backdrop_material, w->backdrop_blur_radius, scale);
        int32_t pad = ca_window_backdrop_blur_pad(w->backdrop_material, blur_r);
        int32_t roi_y0 = fy - pad;
        if (menubar_h > 0 && fy >= menubar_h && roi_y0 < menubar_h)
            roi_y0 = menubar_h;
        targets[n].frame = (ca_dirty_rect_t){fx, fy, fx + fw, fy + fh};
        targets[n].roi = (ca_dirty_rect_t){fx - pad, roi_y0, fx + fw + pad, fy + fh + pad};
        n++;
    }
    return n;
}

static inline size_t ca_collect_blur_clip_targets(ca_blur_clip_target_t *targets,
                                                  size_t max_targets,
                                                  const ca_window_snapshot_t *wins, size_t nwins,
                                                  uint32_t disp_w, int32_t menubar_h,
                                                  int32_t titlebar_h, float scale) {
    return ca_collect_blur_clip_targets_for_mode(targets, max_targets, wins, nwins, disp_w,
                                                 menubar_h, titlebar_h, scale, 1);
}

static inline int ca_blur_clip_expand(ca_dirty_rect_t *clip, const ca_blur_clip_target_t *targets,
                                      size_t ntargets, int max_passes) {
    if (clip == NULL)
        return 0;
    if (max_passes < 1)
        max_passes = 1;
    for (int pass = 0; pass < max_passes; pass++) {
        int changed = 0;
        for (size_t i = 0; i < ntargets; i++) {
            const ca_blur_clip_target_t *t = &targets[i];
            int hit = clip->x0 < t->frame.x1 && t->frame.x0 < clip->x1 && clip->y0 < t->frame.y1 &&
                      t->frame.y0 < clip->y1;
            if (!hit)
                continue;
            if (t->roi.x0 < clip->x0) {
                clip->x0 = t->roi.x0;
                changed = 1;
            }
            if (t->roi.y0 < clip->y0) {
                clip->y0 = t->roi.y0;
                changed = 1;
            }
            if (t->roi.x1 > clip->x1) {
                clip->x1 = t->roi.x1;
                changed = 1;
            }
            if (t->roi.y1 > clip->y1) {
                clip->y1 = t->roi.y1;
                changed = 1;
            }
        }
        if (!changed)
            return 1;
    }
    return 0;
}

/* Return the highest window index (exclusive) eligible for conservative opaque
 * occlusion culling on `dirty`.  When backdrop blur is enabled, an opaque
 * window ABOVE a blurred window whose padded blur ROI intersects `dirty` must
 * not skip drawing lower layers (the blurred window samples them before the
 * higher opaque window draws).  Outside every blurred window's padded ROI — or
 * strictly below the lowest intersecting blurred window — opaque occlusion
 * culling remains bit-for-bit exact. */
static inline size_t ca_occlusion_max_index_for_clip_for_mode(ca_dirty_rect_t dirty,
                                                              const ca_window_snapshot_t *wins,
                                                              size_t nwins, int blur_enabled,
                                                              int include_fluid_touch,
                                                              int32_t titlebar_h, float scale) {
    if ((!blur_enabled && !include_fluid_touch) || wins == NULL || nwins == 0)
        return nwins;
    for (size_t wi = 0; wi < nwins; wi++) {
        const ca_window_snapshot_t *w = &wins[wi];
        if (w->menubar_extra || w->w <= 0 || w->h <= 0 ||
            !ca_window_uses_backdrop_blur(w->backdrop_material, blur_enabled))
            continue;
        int32_t fx = w->x;
        int32_t fy = w->titled ? (w->y - titlebar_h) : w->y;
        int32_t fw = w->w;
        int32_t fh = w->titled ? (w->h + titlebar_h) : w->h;
        float blur_r =
            sl_backdrop_resolve_blur_radius(w->backdrop_material, w->backdrop_blur_radius, scale);
        int32_t pad = ca_window_backdrop_blur_pad(w->backdrop_material, blur_r);
        int32_t rx0 = fx - pad;
        int32_t ry0 = fy - pad;
        int32_t rx1 = fx + fw + pad;
        int32_t ry1 = fy + fh + pad;
        if (dirty.x0 < rx1 && rx0 < dirty.x1 && dirty.y0 < ry1 && ry0 < dirty.y1)
            return wi;
    }
    return nwins;
}

static inline size_t ca_occlusion_max_index_for_clip(ca_dirty_rect_t dirty,
                                                     const ca_window_snapshot_t *wins, size_t nwins,
                                                     int blur_enabled, int32_t titlebar_h,
                                                     float scale) {
    return ca_occlusion_max_index_for_clip_for_mode(dirty, wins, nwins, blur_enabled, 0, titlebar_h,
                                                    scale);
}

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

/* Implemented by SkyLightServer.c: snapshots visible windows sorted back-to-front
 * and marks each snapshotted surface in-use until sls_release_visible_windows(). */
size_t sls_collect_visible_windows(ca_window_snapshot_t *out, size_t max_count);
void sls_release_visible_windows(ca_window_snapshot_t *wins, size_t nwins);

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

int32_t ca_scaled_menubar_h(float scale);

int32_t ca_render_server_get_titlebar_height(void);
int32_t ca_render_server_get_menubar_height(void);
int32_t ca_render_server_get_menubar_shadow_height(void);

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

/* Visual bounds from resolved shadow parameters (points scaled internally). */
struct sl_shadow_params;
void ca_window_visual_bounds_shadow(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                                    const struct sl_shadow_params *shadow, ca_dirty_rect_t *out);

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
void ca_render_server_sync_blur_policy(int enabled, const char *theme_id, uint32_t high_contrast);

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

/* GitHub #149: during a live resize (and briefly after mouse-up for a stale
 * surface) a mismatched backing surface is drawn at the surface-to-window
 * scale captured at resize start, anchored to the fixed edge, instead of being
 * stretched to the changing frame. Outside that latched window the normal
 * scaling blit stays in effect. */
static inline int ca_use_resize_blit_scaled(int resize_blit, int32_t ww, int32_t wh, int32_t surf_w,
                                            int32_t surf_h) {
    return resize_blit && (surf_w != ww || surf_h != wh);
}

/* True when surf matches the frame at the scale captured at resize start. */
static inline int ca_resize_surface_matches_frame(int32_t ww, int32_t wh, int32_t surf_w,
                                                  int32_t surf_h, int32_t scale_num_w,
                                                  int32_t scale_den_w, int32_t scale_num_h,
                                                  int32_t scale_den_h) {
    if (ww <= 0 || wh <= 0 || surf_w <= 0 || surf_h <= 0)
        return 0;
    int valid_w = scale_num_w > 0 && scale_den_w > 0;
    int valid_h = scale_num_h > 0 && scale_den_h > 0;
    int64_t num_w = valid_w ? scale_num_w : 1;
    int64_t den_w = valid_w ? scale_den_w : 1;
    int64_t num_h = valid_h ? scale_num_h : 1;
    int64_t den_h = valid_h ? scale_den_h : 1;
    int64_t expect_w = ((int64_t)ww * den_w + num_w / 2) / num_w;
    int64_t expect_h = ((int64_t)wh * den_h + num_h / 2) / num_h;
    int64_t dx = (int64_t)surf_w - expect_w;
    int64_t dy = (int64_t)surf_h - expect_h;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    return dx <= 1 && dy <= 1;
}

/* Blit a surface at the captured surface-to-window scale, anchored to the
 * edge opposite the dragged resize part. */
static inline void ca_resize_blit_rect(int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                                       int32_t surf_w, int32_t surf_h, int32_t resize_part,
                                       int32_t scale_num_w, int32_t scale_den_w,
                                       int32_t scale_num_h, int32_t scale_den_h, int32_t *out_x,
                                       int32_t *out_y, int32_t *out_w, int32_t *out_h) {
    int valid_w = scale_num_w > 0 && scale_den_w > 0;
    int valid_h = scale_num_h > 0 && scale_den_h > 0;
    int64_t num_w = valid_w ? scale_num_w : 1;
    int64_t den_w = valid_w ? scale_den_w : 1;
    int64_t num_h = valid_h ? scale_num_h : 1;
    int64_t den_h = valid_h ? scale_den_h : 1;
    int64_t bw = ((int64_t)surf_w * num_w + den_w / 2) / den_w;
    int64_t bh = ((int64_t)surf_h * num_h + den_h / 2) / den_h;
    if (bw < 1)
        bw = 1;
    if (bh < 1)
        bh = 1;
    int anchor_right = (resize_part == WM_PART_RESIZE_L || resize_part == WM_PART_RESIZE_TL ||
                        resize_part == WM_PART_RESIZE_BL);
    int anchor_bottom = (resize_part == WM_PART_RESIZE_T || resize_part == WM_PART_RESIZE_TL ||
                         resize_part == WM_PART_RESIZE_TR);
    if (out_w != NULL)
        *out_w = (int32_t)bw;
    if (out_h != NULL)
        *out_h = (int32_t)bh;
    if (out_x != NULL)
        *out_x = wx + (anchor_right ? (ww - (int32_t)bw) : 0);
    if (out_y != NULL)
        *out_y = wy + (anchor_bottom ? (wh - (int32_t)bh) : 0);
}

/* P1-LIVE-72: Compute effective per-window min/max pixel limits (falling back
 * to WM_MIN_WIN_W/H when the app has not specified a minimum, and leaving max
 * unconstrained when max <= 0). */
static inline void sls_effective_size_limits(int32_t min_w, int32_t min_h, int32_t max_w,
                                             int32_t max_h, int32_t *out_min_w, int32_t *out_min_h,
                                             int32_t *out_max_w, int32_t *out_max_h) {
    int32_t eff_min_w = (min_w > 0) ? min_w : WM_MIN_WIN_W;
    int32_t eff_min_h = (min_h > 0) ? min_h : WM_MIN_WIN_H;
    int32_t eff_max_w = (max_w > 0) ? max_w : 0;
    int32_t eff_max_h = (max_h > 0) ? max_h : 0;
    if (eff_max_w > 0 && eff_max_w < eff_min_w)
        eff_max_w = eff_min_w;
    if (eff_max_h > 0 && eff_max_h < eff_min_h)
        eff_max_h = eff_min_h;
    if (out_min_w != NULL)
        *out_min_w = eff_min_w;
    if (out_min_h != NULL)
        *out_min_h = eff_min_h;
    if (out_max_w != NULL)
        *out_max_w = eff_max_w;
    if (out_max_h != NULL)
        *out_max_h = eff_max_h;
}

static inline void sls_clamp_win_size(int32_t *w, int32_t *h, int32_t min_w, int32_t min_h,
                                      int32_t max_w, int32_t max_h) {
    int32_t emin_w = 0, emin_h = 0, emax_w = 0, emax_h = 0;
    sls_effective_size_limits(min_w, min_h, max_w, max_h, &emin_w, &emin_h, &emax_w, &emax_h);
    if (w != NULL) {
        if (*w < emin_w)
            *w = emin_w;
        if (emax_w > 0 && *w > emax_w)
            *w = emax_w;
    }
    if (h != NULL) {
        if (*h < emin_h)
            *h = emin_h;
        if (emax_h > 0 && *h > emax_h)
            *h = emax_h;
    }
}

/* CSD chrome is drawn by the app in points at the display scale. The surface size
 * says nothing about it: a 1:1 surface on a 2x display still has 2x chrome. */
static inline int sls_csd_control_hit(int32_t dx, int32_t dy, int index, double scale) {
    double x = HM_CSD_CONTROL_INSET_PT + index * (HM_CSD_CONTROL_SIZE_PT + HM_CSD_CONTROL_GAP_PT);
    double y = (HM_CSD_TITLEBAR_HEIGHT_PT - HM_CSD_CONTROL_SIZE_PT) * 0.5;
    return dx >= hm_pt_to_px(x, scale) && dx < hm_pt_to_px(x + HM_CSD_CONTROL_SIZE_PT, scale) &&
           dy >= hm_pt_to_px(y, scale) && dy < hm_pt_to_px(y + HM_CSD_CONTROL_SIZE_PT, scale);
}

static inline uint32_t sls_wm_part_to_control_button(int part) {
    if (part == WM_PART_CLOSE)
        return 1u;
    if (part == WM_PART_MINIMIZE)
        return 2u;
    if (part == WM_PART_ZOOM)
        return 3u;
    return 0u;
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
        /* Client-side decorated normal app window (NSThemeFrame 28pt titlebar) */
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
    int suppress_screenshot_s_up;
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
    SLS_SW_ACT_SCREENSHOT = 8,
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

    /* Swallow the matching 's' key-up from Cmd+Shift+S so the previously
     * focused app never receives a stray key-up (#509). */
    if (usage == 0x16u && down == 0 && st->suppress_screenshot_s_up) {
        st->suppress_screenshot_s_up = 0;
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
             usage == 0x0Bu || usage == 0x35u || usage == 0x2Cu ||
             (usage == 0x16u && shift_held))) {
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

    /* Cmd+Shift+S: trigger lossless display screenshot (#509). */
    if (!st->active && cmd_held && shift_held && !ctrl_held && !alt_held && usage == 0x16u &&
        down != 0) {
        st->suppress_screenshot_s_up = 1;
        if (out_consumed != NULL)
            *out_consumed = 1;
        return SLS_SW_ACT_SCREENSHOT;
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

/* P2-LIVE-22: Scale Alacritty's client NSThemeFrame CSD titlebar crop by
 * backing_scale via HarmonyMetrics so @1x crops 28px and @2x crops 56px,
 * leaving zero clipped duplicate titlebar and zero bottom clipping (crop_bot=0). */
static inline void ca_alacritty_surface_crop(int titled, int32_t win_h, const char *title,
                                             float backing_scale, int32_t *out_crop_top,
                                             int32_t *out_crop_bot) {
    int32_t top = 0;
    int32_t bot = 0;
    double sc = hm_clamp_scale((double)(backing_scale >= 1.0f ? backing_scale : 1.0f));
    int32_t min_h = hm_pt_to_px(80.0, sc);
    if (titled && win_h > min_h && ca_ascii_contains_ci(title, "Alacritty")) {
        top = hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, sc);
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
    int32_t mb_h = ca_scaled_menubar_h((float)sc);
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

/* Effective opaque surface rect inside the server window frame.  During a
 * live resize the no-stretch latch draws a stale surface at its start scale
 * anchored to the fixed edge, so the surface can cover only part of the new
 * frame.  Occlusion culling must use the blitted rect; otherwise the
 * uncovered gap keeps stale pixels (old borders / software pointer trails,
 * GitHub #413). */
static inline void ca_window_surface_occluder_rect(int32_t x, int32_t y, int32_t w, int32_t h,
                                                   int titled, const char *title, float scale,
                                                   int resize_blit, int resize_part,
                                                   int32_t scale_num_w, int32_t scale_den_w,
                                                   int32_t scale_num_h, int32_t scale_den_h,
                                                   int32_t surf_w, int32_t surf_h, int32_t *out_x,
                                                   int32_t *out_y, int32_t *out_w, int32_t *out_h) {
    int32_t rx = x, ry = y, rw = w, rh = h;
    if (surf_w > 0 && surf_h > 0) {
        int32_t crop_top = 0, crop_bot = 0;
        ca_alacritty_surface_crop(titled, surf_h, title, scale, &crop_top, &crop_bot);
        if (crop_top == 0 && crop_bot == 0 &&
            ca_use_resize_blit_scaled(resize_blit, w, h, surf_w, surf_h)) {
            int32_t bx = x, by = y, bw = w, bh = h;
            ca_resize_blit_rect(x, y, w, h, surf_w, surf_h, resize_part, scale_num_w, scale_den_w,
                                scale_num_h, scale_den_h, &bx, &by, &bw, &bh);
            int32_t ex0 = (bx > rx) ? bx : rx;
            int32_t ey0 = (by > ry) ? by : ry;
            int32_t ex1 = (bx + bw < rx + rw) ? bx + bw : rx + rw;
            int32_t ey1 = (by + bh < ry + rh) ? by + bh : ry + rh;
            if (ex1 <= ex0 || ey1 <= ey0) {
                rw = 0;
                rh = 0;
            } else {
                rx = ex0;
                ry = ey0;
                rw = ex1 - ex0;
                rh = ey1 - ey0;
            }
        }
    }
    if (out_x != NULL)
        *out_x = rx;
    if (out_y != NULL)
        *out_y = ry;
    if (out_w != NULL)
        *out_w = rw;
    if (out_h != NULL)
        *out_h = rh;
}

#endif

/* P1-LIVE-44: Opaque-window compositing & multi-window Z-order invariants.
 * Normal opaque windows without a translucent backdrop material must occlude
 * underlying windows even if their client backing IOSurface (e.g. OpenGL/Mesa)
 * leaves alpha < 255 in opaque client pixels. */
static inline int ca_window_should_force_opaque(int opaque, int has_backdrop) {
    return (opaque != 0 && !has_backdrop) ? 1 : 0;
}

static inline uint32_t ca_div255_u32(uint32_t t) {
    return (t + 1u + (t >> 8)) >> 8;
}

#if defined(__aarch64__)
static inline uint16x8_t ca_div255_u16_neon(uint16x8_t t) {
    return vshrq_n_u16(vaddq_u16(t, vaddq_u16(vdupq_n_u16(1u), vshrq_n_u16(t, 8))), 8);
}
#endif

static inline uint32_t ca_opacity_88(float opacity) {
    if (!(opacity > 0.0f))
        return 0u;
    if (opacity >= 1.0f)
        return 256u;
    return (uint32_t)lroundf(opacity * 256.0f);
}

static inline uint32_t ca_composite_surface_pixel_bgra(uint32_t dst, uint32_t spx, int force_opaque,
                                                       uint32_t op88) {
    if (op88 == 0u)
        return dst;
    if (op88 > 256u)
        op88 = 256u;
    uint32_t sb = spx & 0xffu;
    uint32_t sg = (spx >> 8) & 0xffu;
    uint32_t sr = (spx >> 16) & 0xffu;
    uint32_t sa = force_opaque ? 255u : ((spx >> 24) & 0xffu);
    if (op88 < 256u) {
        sb = (sb * op88) >> 8;
        sg = (sg * op88) >> 8;
        sr = (sr * op88) >> 8;
        sa = (sa * op88) >> 8;
    }
    if (sa == 0u)
        return dst;
    if (sa == 255u)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t inv = 255u - sa;
    uint32_t rb = sb + ca_div255_u32(db * inv);
    uint32_t rg = sg + ca_div255_u32(dg * inv);
    uint32_t rr = sr + ca_div255_u32(dr * inv);
    if (rb > 255u)
        rb = 255u;
    if (rg > 255u)
        rg = 255u;
    if (rr > 255u)
        rr = 255u;
    return (255u << 24) | (rr << 16) | (rg << 8) | rb;
}

/* P1-LIVE-67: Vectorized 1:1 opaque BGRA span blit (sets alpha=0xFF).
 * Uses ARM64 NEON (16 px/iter) on aarch64 and portable 64-bit word ops
 * (zero AVX) on x86_64 so both architectures avoid scalar per-pixel loops. */
static inline void ca_blit_opaque_span_bgra(uint32_t *dst, const uint32_t *src, int32_t n) {
    if (dst == NULL || src == NULL || n <= 0)
        return;
    int32_t i = 0;
#if defined(__aarch64__)
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    for (; i + 16 <= n; i += 16) {
        uint32x4_t v0 = vorrq_u32(vld1q_u32(src + i), alpha_mask);
        uint32x4_t v1 = vorrq_u32(vld1q_u32(src + i + 4), alpha_mask);
        uint32x4_t v2 = vorrq_u32(vld1q_u32(src + i + 8), alpha_mask);
        uint32x4_t v3 = vorrq_u32(vld1q_u32(src + i + 12), alpha_mask);
        vst1q_u32(dst + i, v0);
        vst1q_u32(dst + i + 4, v1);
        vst1q_u32(dst + i + 8, v2);
        vst1q_u32(dst + i + 12, v3);
    }
    for (; i + 4 <= n; i += 4) {
        vst1q_u32(dst + i, vorrq_u32(vld1q_u32(src + i), alpha_mask));
    }
#else
    for (; i + 2 <= n; i += 2) {
        uint64_t pair = 0ULL;
        __builtin_memcpy(&pair, src + i, sizeof(pair));
        pair |= 0xff000000ff000000ULL;
        __builtin_memcpy(dst + i, &pair, sizeof(pair));
    }
#endif
    for (; i < n; i++)
        dst[i] = src[i] | 0xff000000u;
}

/* P1-LIVE-67: Compute the conservative 100%-opaque interior rectangle of a
 * window (insetting any rounded top/bottom corner bands and 1px outer edges)
 * so front-to-back occlusion culling skips buried wallpaper/window overdraw
 * with bit-for-bit identical output (preserving APP-SUBLIME-TEXT-12 corners
 * and P1-LIVE-44 occlusion). Returns 1 if non-empty, 0 otherwise. */
static inline int ca_window_safe_opaque_rect(int32_t x, int32_t y, int32_t w, int32_t h, int opaque,
                                             int has_backdrop, float alpha, int menubar_extra,
                                             int has_surface, float corner_radius,
                                             int clip_top_corners, int clip_bottom_corners,
                                             ca_dirty_rect_t *out) {
    if (out == NULL || !has_surface || menubar_extra != 0 || w <= 2 || h <= 2)
        return 0;
    if (!ca_window_should_force_opaque(opaque, has_backdrop) || alpha < 0.999f)
        return 0;
    float r = corner_radius;
    if (r > (float)w * 0.5f)
        r = (float)w * 0.5f;
    if (r > (float)h * 0.5f)
        r = (float)h * 0.5f;
    int32_t cr_band = 0;
    if (r > 0.5f) {
        int32_t ri = (int32_t)r;
        cr_band = ri + (((float)ri < r) ? 1 : 0) + 2;
    }
    int32_t top_inset = (clip_top_corners && cr_band > 1) ? cr_band : 1;
    int32_t bot_inset = (clip_bottom_corners && cr_band > 1) ? cr_band : 1;
    int32_t x0 = x + 1;
    int32_t x1 = x + w - 1;
    int32_t y0 = y + top_inset;
    int32_t y1 = y + h - bot_inset;
    if (x0 >= x1 || y0 >= y1)
        return 0;
    out->x0 = x0;
    out->y0 = y0;
    out->x1 = x1;
    out->y1 = y1;
    return 1;
}

/* P1-LIVE-67: Subtract occluder rect b from rect a into 0..4 non-overlapping
 * strips (top, bottom, left, right). Returns the number of exposed strips. */
static inline int ca_rect_subtract(ca_dirty_rect_t a, ca_dirty_rect_t b, ca_dirty_rect_t out[4]) {
    if (out == NULL || a.x0 >= a.x1 || a.y0 >= a.y1)
        return 0;
    int32_t ix0 = (a.x0 > b.x0) ? a.x0 : b.x0;
    int32_t iy0 = (a.y0 > b.y0) ? a.y0 : b.y0;
    int32_t ix1 = (a.x1 < b.x1) ? a.x1 : b.x1;
    int32_t iy1 = (a.y1 < b.y1) ? a.y1 : b.y1;
    if (ix0 >= ix1 || iy0 >= iy1) {
        out[0] = a;
        return 1;
    }
    int n = 0;
    if (a.y0 < iy0) {
        out[n++] = (ca_dirty_rect_t){a.x0, a.y0, a.x1, iy0};
    }
    if (iy1 < a.y1) {
        out[n++] = (ca_dirty_rect_t){a.x0, iy1, a.x1, a.y1};
    }
    if (a.x0 < ix0) {
        out[n++] = (ca_dirty_rect_t){a.x0, iy0, ix0, iy1};
    }
    if (ix1 < a.x1) {
        out[n++] = (ca_dirty_rect_t){ix1, iy0, a.x1, iy1};
    }
    return n;
}

static inline void ca_blend_span_bgra(uint32_t *dst, const uint32_t *src, int32_t n,
                                      uint32_t op88) {
    if (dst == NULL || src == NULL || n <= 0 || op88 == 0u)
        return;
    if (op88 > 256u)
        op88 = 256u;
    int32_t i = 0;
#if defined(__aarch64__)
    static const uint8_t k_alpha_idx[16] = {3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15};
    const uint8x16_t alpha_tbl = vld1q_u8(k_alpha_idx);
    const uint8x16_t v255 = vdupq_n_u8(255u);
    const uint16x8_t v1 = vdupq_n_u16(1u);
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    const uint16_t op_u16 = (uint16_t)op88;
    for (; i + 4 <= n; i += 4) {
        uint32_t s0 = src[i];
        uint32_t s1 = src[i + 1];
        uint32_t s2 = src[i + 2];
        uint32_t s3 = src[i + 3];
        if (((s0 | s1 | s2 | s3) & 0xff000000u) == 0u)
            continue;
        if (op88 >= 256u && ((s0 & s1 & s2 & s3) & 0xff000000u) == 0xff000000u) {
            vst1q_u32(dst + i, vld1q_u32(src + i));
            continue;
        }
        uint8x16_t sv = vld1q_u8((const uint8_t *)(src + i));
        if (op88 < 256u) {
            uint16x8_t slo = vshrq_n_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(sv)), op_u16), 8);
            uint16x8_t shi = vshrq_n_u16(vmulq_n_u16(vmovl_u8(vget_high_u8(sv)), op_u16), 8);
            sv = vcombine_u8(vmovn_u16(slo), vmovn_u16(shi));
        }
        uint8x16_t sa = vqtbl1q_u8(sv, alpha_tbl);
        uint8x16_t ia = vsubq_u8(v255, sa);
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = vmull_u8(vget_low_u8(dv), vget_low_u8(ia));
        uint16x8_t dhi = vmull_u8(vget_high_u8(dv), vget_high_u8(ia));
        dlo = vshrq_n_u16(vaddq_u16(dlo, vaddq_u16(v1, vshrq_n_u16(dlo, 8))), 8);
        dhi = vshrq_n_u16(vaddq_u16(dhi, vaddq_u16(v1, vshrq_n_u16(dhi, 8))), 8);
        uint8x16_t dscaled = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        uint8x16_t out = vqaddq_u8(sv, dscaled);
        out = vreinterpretq_u8_u32(vorrq_u32(vreinterpretq_u32_u8(out), alpha_mask));
        uint8x16_t zero_mask = vceqzq_u8(sa);
        out = vbslq_u8(zero_mask, dv, out);
        vst1q_u8((uint8_t *)(dst + i), out);
    }
#else
    for (; i + 4 <= n; i += 4) {
        uint32_t s0 = src[i];
        uint32_t s1 = src[i + 1];
        uint32_t s2 = src[i + 2];
        uint32_t s3 = src[i + 3];
        if (((s0 | s1 | s2 | s3) & 0xff000000u) == 0u)
            continue;
        if (op88 >= 256u && ((s0 & s1 & s2 & s3) & 0xff000000u) == 0xff000000u) {
            dst[i] = s0;
            dst[i + 1] = s1;
            dst[i + 2] = s2;
            dst[i + 3] = s3;
            continue;
        }
        for (int32_t k = 0; k < 4; k++) {
            uint32_t spx = src[i + k];
            if ((spx & 0xff000000u) == 0u)
                continue;
            if (op88 >= 256u && (spx & 0xff000000u) == 0xff000000u) {
                dst[i + k] = spx;
                continue;
            }
            dst[i + k] = ca_composite_surface_pixel_bgra(dst[i + k], spx, 0, op88);
        }
    }
#endif
    for (; i < n; i++) {
        dst[i] = ca_composite_surface_pixel_bgra(dst[i], src[i], 0, op88);
    }
}

static inline void ca_blend_2layer_span_bgra(uint32_t *dst, const uint32_t *src_bottom,
                                             const uint32_t *src_top, int32_t n,
                                             uint32_t op_bottom88, uint32_t op_top88) {
    if (dst == NULL || src_bottom == NULL || src_top == NULL || n <= 0)
        return;
    for (int32_t i = 0; i < n; i++) {
        uint32_t px = ca_composite_surface_pixel_bgra(dst[i], src_bottom[i], 0, op_bottom88);
        dst[i] = ca_composite_surface_pixel_bgra(px, src_top[i], 0, op_top88);
    }
}

static inline void ca_blend_3layer_span_bgra(uint32_t *dst, const uint32_t *src_bottom,
                                             const uint32_t *src_mid, const uint32_t *src_top,
                                             int32_t n, uint32_t op_bottom88, uint32_t op_mid88,
                                             uint32_t op_top88) {
    if (dst == NULL || src_bottom == NULL || src_mid == NULL || src_top == NULL || n <= 0)
        return;
    for (int32_t i = 0; i < n; i++) {
        uint32_t px = ca_composite_surface_pixel_bgra(dst[i], src_bottom[i], 0, op_bottom88);
        px = ca_composite_surface_pixel_bgra(px, src_mid[i], 0, op_mid88);
        dst[i] = ca_composite_surface_pixel_bgra(px, src_top[i], 0, op_top88);
    }
}

/* P1-LIVE-67 Slice 3: Vectorized premultiplied solid-color SrcOver span fill
 * (used for translucent chrome fills and 9-slice shadow strips). */
static inline void ca_blend_solid_span_bgra(uint32_t *dst, int32_t n, uint8_t sr, uint8_t sg,
                                            uint8_t sb, uint8_t sa) {
    if (dst == NULL || n <= 0 || sa == 0u)
        return;
    uint32_t spx = ((uint32_t)sa << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
    int32_t i = 0;
    if (sa == 255u) {
#if defined(__aarch64__)
        uint32x4_t v = vdupq_n_u32(spx);
        for (; i + 16 <= n; i += 16) {
            vst1q_u32(dst + i, v);
            vst1q_u32(dst + i + 4, v);
            vst1q_u32(dst + i + 8, v);
            vst1q_u32(dst + i + 12, v);
        }
        for (; i + 4 <= n; i += 4)
            vst1q_u32(dst + i, v);
#else
        uint64_t pair = ((uint64_t)spx << 32) | (uint64_t)spx;
        for (; i + 2 <= n; i += 2)
            __builtin_memcpy(dst + i, &pair, sizeof(pair));
#endif
        for (; i < n; i++)
            dst[i] = spx;
        return;
    }
    uint32_t ia = 255u - (uint32_t)sa;
#if defined(__aarch64__)
    const uint8x16_t sv = vreinterpretq_u8_u32(vdupq_n_u32(spx));
    const uint8x16_t vov = vdupq_n_u8((uint8_t)ia);
    for (; i + 4 <= n; i += 4) {
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = ca_div255_u16_neon(vmull_u8(vget_low_u8(dv), vget_low_u8(vov)));
        uint16x8_t dhi = ca_div255_u16_neon(vmull_u8(vget_high_u8(dv), vget_high_u8(vov)));
        uint8x16_t dscaled = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        vst1q_u8((uint8_t *)(dst + i), vqaddq_u8(sv, dscaled));
    }
#endif
    for (; i < n; i++) {
        uint32_t d = dst[i];
        uint32_t ob = (uint32_t)sb + ca_div255_u32((d & 0xffu) * ia);
        uint32_t og = (uint32_t)sg + ca_div255_u32(((d >> 8) & 0xffu) * ia);
        uint32_t or_ = (uint32_t)sr + ca_div255_u32(((d >> 16) & 0xffu) * ia);
        uint32_t oa = (uint32_t)sa + ca_div255_u32(((d >> 24) & 0xffu) * ia);
        if (ob > 255u)
            ob = 255u;
        if (og > 255u)
            og = 255u;
        if (or_ > 255u)
            or_ = 255u;
        if (oa > 255u)
            oa = 255u;
        dst[i] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
    }
}

/* P1-LIVE-67 Slice 3: Fast row copy for /dev/fb dirty-rect flushes.
 * Uses 64-byte unrolled NEON load/store on aarch64 and memcpy on x86_64. */
static inline void ca_fb_copy_row(uint8_t *dst, const uint8_t *src, size_t bytes) {
    if (dst == NULL || src == NULL || bytes == 0u)
        return;
#if defined(__aarch64__)
    size_t off = 0u;
    for (; off + 64u <= bytes; off += 64u) {
        uint8x16_t v0 = vld1q_u8(src + off);
        uint8x16_t v1 = vld1q_u8(src + off + 16u);
        uint8x16_t v2 = vld1q_u8(src + off + 32u);
        uint8x16_t v3 = vld1q_u8(src + off + 48u);
        vst1q_u8(dst + off, v0);
        vst1q_u8(dst + off + 16u, v1);
        vst1q_u8(dst + off + 32u, v2);
        vst1q_u8(dst + off + 48u, v3);
    }
    for (; off + 16u <= bytes; off += 16u) {
        vst1q_u8(dst + off, vld1q_u8(src + off));
    }
    if (off < bytes)
        memcpy(dst + off, src + off, bytes - off);
#else
    memcpy(dst, src, bytes);
#endif
}

/* Sort non-overlapping dirty rects top-to-bottom (y0 ascending, then x0
 * ascending) so write-only /dev/fb presentation streams sequentially in
 * scanline order with a single clean pass per composite. */
static inline void ca_sort_dirty_rects_scanline(ca_dirty_rect_t *rects, int count) {
    if (rects == NULL || count < 2)
        return;
    for (int i = 1; i < count; i++) {
        ca_dirty_rect_t key = rects[i];
        int j = i - 1;
        while (j >= 0 &&
               (rects[j].y0 > key.y0 || (rects[j].y0 == key.y0 && rects[j].x0 > key.x0))) {
            rects[j + 1] = rects[j];
            j--;
        }
        rects[j + 1] = key;
    }
}

/* Stream write-only BGRA32 dirty rects from cached RAM into /dev/fb VRAM.
 * Never reads from fb_dst; returns total pixels written. */
static inline uint64_t ca_fb_present_dirty_rects_bgra32(uint8_t *fb_dst, uint32_t fb_stride,
                                                        uint32_t fb_w, uint32_t fb_h,
                                                        const uint8_t *ram_src, size_t src_stride,
                                                        const ca_dirty_rect_t *rects, int count) {
    if (fb_dst == NULL || ram_src == NULL || rects == NULL || count <= 0 || fb_w == 0u ||
        fb_h == 0u || fb_stride < fb_w * 4u || src_stride < (size_t)fb_w * 4u)
        return 0ULL;
    uint64_t pixels = 0ULL;
    for (int i = 0; i < count; i++) {
        int32_t x0 = rects[i].x0 < 0 ? 0 : rects[i].x0;
        int32_t y0 = rects[i].y0 < 0 ? 0 : rects[i].y0;
        int32_t x1 = rects[i].x1 > (int32_t)fb_w ? (int32_t)fb_w : rects[i].x1;
        int32_t y1 = rects[i].y1 > (int32_t)fb_h ? (int32_t)fb_h : rects[i].y1;
        if (x0 >= x1 || y0 >= y1)
            continue;
        int32_t w = x1 - x0;
        int32_t h = y1 - y0;
        if (x0 == 0 && x1 == (int32_t)fb_w && src_stride == (size_t)fb_stride) {
            size_t y_off = (size_t)y0 * (size_t)fb_stride;
            size_t bytes = (size_t)h * (size_t)fb_stride;
            ca_fb_copy_row(fb_dst + y_off, ram_src + y_off, bytes);
        } else {
            size_t x_off = (size_t)x0 * 4u;
            size_t row_bytes = (size_t)w * 4u;
            for (int32_t y = y0; y < y1; y++) {
                ca_fb_copy_row(fb_dst + (size_t)y * (size_t)fb_stride + x_off,
                               ram_src + (size_t)y * src_stride + x_off, row_bytes);
            }
        }
        pixels += (uint64_t)w * (uint64_t)h;
    }
    return pixels;
}

static inline int64_t ca_dirty_rect_area(ca_dirty_rect_t r) {
    int64_t w = (int64_t)r.x1 - (int64_t)r.x0;
    int64_t h = (int64_t)r.y1 - (int64_t)r.y0;
    return (w > 0 && h > 0) ? (w * h) : 0;
}

static inline ca_dirty_rect_t ca_dirty_rect_union(ca_dirty_rect_t a, ca_dirty_rect_t b) {
    ca_dirty_rect_t u;
    u.x0 = a.x0 < b.x0 ? a.x0 : b.x0;
    u.y0 = a.y0 < b.y0 ? a.y0 : b.y0;
    u.x1 = a.x1 > b.x1 ? a.x1 : b.x1;
    u.y1 = a.y1 > b.y1 ? a.y1 : b.y1;
    return u;
}

static inline int64_t ca_dirty_rect_intersect_area(ca_dirty_rect_t a, ca_dirty_rect_t b) {
    int32_t ix0 = a.x0 > b.x0 ? a.x0 : b.x0;
    int32_t iy0 = a.y0 > b.y0 ? a.y0 : b.y0;
    int32_t ix1 = a.x1 < b.x1 ? a.x1 : b.x1;
    int32_t iy1 = a.y1 < b.y1 ? a.y1 : b.y1;
    if (ix1 <= ix0 || iy1 <= iy0)
        return 0;
    return (int64_t)(ix1 - ix0) * (int64_t)(iy1 - iy0);
}

/* P1-LIVE-67 Slice 3: Tight dirty-rect coalescer.
 * Coalesces overlapping/adjacent rects only when the union adds <= 25% dead
 * area (or one rect contains the other), preventing diagonal drag / dock+window
 * updates from inflating into full-screen bounding boxes. */
static inline void ca_dirty_rects_add(ca_dirty_rect_t *rects, int *count, int max_rects,
                                      ca_dirty_rect_t nr, int32_t pad) {
    if (rects == NULL || count == NULL || max_rects <= 0 || nr.x1 <= nr.x0 || nr.y1 <= nr.y0)
        return;
    int merged = 1;
    while (merged) {
        merged = 0;
        for (int i = 0; i < *count; i++) {
            ca_dirty_rect_t r = rects[i];
            if (!(r.x0 - pad <= nr.x1 && nr.x0 - pad <= r.x1 && r.y0 - pad <= nr.y1 &&
                  nr.y0 - pad <= r.y1))
                continue;
            ca_dirty_rect_t u = ca_dirty_rect_union(r, nr);
            int64_t u_area = ca_dirty_rect_area(u);
            int64_t a_area = ca_dirty_rect_area(r);
            int64_t b_area = ca_dirty_rect_area(nr);
            int64_t inter = ca_dirty_rect_intersect_area(r, nr);
            int64_t wasted = u_area - (a_area + b_area - inter);
            if (u_area == a_area || u_area == b_area || wasted * 4 <= u_area) {
                nr = u;
                rects[i] = rects[*count - 1];
                (*count)--;
                merged = 1;
                break;
            }
        }
    }
    if (*count < max_rects) {
        rects[(*count)++] = nr;
        return;
    }
    int best_i = 0;
    int64_t best_wasted = INT64_MAX;
    for (int i = 0; i < *count; i++) {
        ca_dirty_rect_t u = ca_dirty_rect_union(rects[i], nr);
        int64_t wasted =
            ca_dirty_rect_area(u) - (ca_dirty_rect_area(rects[i]) + ca_dirty_rect_area(nr) -
                                     ca_dirty_rect_intersect_area(rects[i], nr));
        if (wasted < best_wasted) {
            best_wasted = wasted;
            best_i = i;
        }
    }
    rects[best_i] = ca_dirty_rect_union(rects[best_i], nr);
}

/* P1-LIVE-67 Slice 4: Shared rounded-rect SDF matching SLBackdropBlur.c bit-for-bit. */
static inline float ca_rounded_rect_sdf(float px, float py, float cx, float cy, float hw, float hh,
                                        float r) {
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float outside = (ox > 0.0f && oy > 0.0f) ? sqrtf(ox * ox + oy * oy) : (ox + oy);
    float inside = (qx > qy ? qx : qy);
    if (inside > 0.0f)
        inside = 0.0f;
    return outside + inside - r;
}

static inline float ca_clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline void ca_darken_span_bgra(uint32_t *dst, int32_t n, uint32_t sa) {
    if (dst == NULL || n <= 0 || sa == 0u)
        return;
    if (sa >= 255u) {
        int32_t i = 0;
#if defined(__aarch64__)
        const uint32x4_t vblack = vdupq_n_u32(0xff000000u);
        for (; i + 4 <= n; i += 4)
            vst1q_u32(dst + i, vblack);
#endif
        for (; i < n; i++)
            dst[i] = 0xff000000u;
        return;
    }
    uint32_t inv = 255u - sa;
    int32_t i = 0;
#if defined(__aarch64__)
    const uint8x16_t vinv = vdupq_n_u8((uint8_t)inv);
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    for (; i + 4 <= n; i += 4) {
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = ca_div255_u16_neon(vmull_u8(vget_low_u8(dv), vget_low_u8(vinv)));
        uint16x8_t dhi = ca_div255_u16_neon(vmull_u8(vget_high_u8(dv), vget_high_u8(vinv)));
        uint8x16_t out = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        out = vreinterpretq_u8_u32(vorrq_u32(vreinterpretq_u32_u8(out), alpha_mask));
        vst1q_u8((uint8_t *)(dst + i), out);
    }
#endif
    for (; i < n; i++) {
        uint32_t d = dst[i];
        uint32_t rb = ca_div255_u32((d & 0xffu) * inv);
        uint32_t g = ca_div255_u32(((d >> 8) & 0xffu) * inv);
        uint32_t r = ca_div255_u32(((d >> 16) & 0xffu) * inv);
        dst[i] = 0xff000000u | (r << 16) | (g << 8) | rb;
    }
}

static inline void ca_darken_span_lut_bgra(uint32_t *dst, const uint8_t *sa_buf, int32_t n) {
    if (dst == NULL || sa_buf == NULL || n <= 0)
        return;
    int32_t i = 0;
#if defined(__aarch64__)
    const uint8x16_t v255 = vdupq_n_u8(255u);
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    for (; i + 4 <= n; i += 4) {
        uint32_t a0 = sa_buf[i];
        uint32_t a1 = sa_buf[i + 1];
        uint32_t a2 = sa_buf[i + 2];
        uint32_t a3 = sa_buf[i + 3];
        if ((a0 | a1 | a2 | a3) == 0u)
            continue;
        uint8_t sa_arr[16] = {(uint8_t)a0, (uint8_t)a0, (uint8_t)a0, (uint8_t)a0,
                              (uint8_t)a1, (uint8_t)a1, (uint8_t)a1, (uint8_t)a1,
                              (uint8_t)a2, (uint8_t)a2, (uint8_t)a2, (uint8_t)a2,
                              (uint8_t)a3, (uint8_t)a3, (uint8_t)a3, (uint8_t)a3};
        uint8x16_t sav = vld1q_u8(sa_arr);
        uint8x16_t inv = vsubq_u8(v255, sav);
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = ca_div255_u16_neon(vmull_u8(vget_low_u8(dv), vget_low_u8(inv)));
        uint16x8_t dhi = ca_div255_u16_neon(vmull_u8(vget_high_u8(dv), vget_high_u8(inv)));
        uint8x16_t out = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        out = vreinterpretq_u8_u32(vorrq_u32(vreinterpretq_u32_u8(out), alpha_mask));
        out = vbslq_u8(vceqzq_u8(sav), dv, out);
        vst1q_u8((uint8_t *)(dst + i), out);
    }
#endif
    for (; i < n; i++) {
        uint32_t sa = sa_buf[i];
        if (sa == 0u)
            continue;
        uint32_t inv = 255u - sa;
        uint32_t d = dst[i];
        uint32_t rb = ca_div255_u32((d & 0xffu) * inv);
        uint32_t g = ca_div255_u32(((d >> 8) & 0xffu) * inv);
        uint32_t r = ca_div255_u32(((d >> 16) & 0xffu) * inv);
        dst[i] = 0xff000000u | (r << 16) | (g << 8) | rb;
    }
}

static inline void ca_blend_straight_solid_span_bgra(uint32_t *dst, int32_t n, uint32_t sr,
                                                     uint32_t sg, uint32_t sb, uint32_t sa) {
    if (dst == NULL || n <= 0 || sa == 0u)
        return;
    if (sa >= 255u) {
        uint32_t solid = 0xff000000u | ((sr & 0xffu) << 16) | ((sg & 0xffu) << 8) | (sb & 0xffu);
        int32_t i = 0;
#if defined(__aarch64__)
        const uint32x4_t vsolid = vdupq_n_u32(solid);
        for (; i + 4 <= n; i += 4)
            vst1q_u32(dst + i, vsolid);
#endif
        for (; i < n; i++)
            dst[i] = solid;
        return;
    }
    uint32_t inv = 255u - sa;
    uint32_t pb = ca_div255_u32((sb & 0xffu) * sa);
    uint32_t pg = ca_div255_u32((sg & 0xffu) * sa);
    uint32_t pr = ca_div255_u32((sr & 0xffu) * sa);
    int32_t i = 0;
#if defined(__aarch64__)
    const uint32_t solid = 0xff000000u | (pr << 16) | (pg << 8) | pb;
    const uint8x16_t vs = vreinterpretq_u8_u32(vdupq_n_u32(solid));
    const uint8x16_t vinv = vdupq_n_u8((uint8_t)inv);
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    for (; i + 4 <= n; i += 4) {
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = ca_div255_u16_neon(vmull_u8(vget_low_u8(dv), vget_low_u8(vinv)));
        uint16x8_t dhi = ca_div255_u16_neon(vmull_u8(vget_high_u8(dv), vget_high_u8(vinv)));
        uint8x16_t dscaled = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        uint8x16_t out = vqaddq_u8(vs, dscaled);
        out = vreinterpretq_u8_u32(vorrq_u32(vreinterpretq_u32_u8(out), alpha_mask));
        vst1q_u8((uint8_t *)(dst + i), out);
    }
#endif
    for (; i < n; i++) {
        uint32_t d = dst[i];
        uint32_t ob = pb + ca_div255_u32((d & 0xffu) * inv);
        uint32_t og = pg + ca_div255_u32(((d >> 8) & 0xffu) * inv);
        uint32_t or_ = pr + ca_div255_u32(((d >> 16) & 0xffu) * inv);
        if (ob > 255u)
            ob = 255u;
        if (og > 255u)
            og = 255u;
        if (or_ > 255u)
            or_ = 255u;
        dst[i] = 0xff000000u | (or_ << 16) | (og << 8) | ob;
    }
}

/* P1-LIVE-67 Slice 4: Vectorized rounded-rect backdrop tint fill matching
 * SLBackdropBlur.c's !sl_backdrop_blur_is_enabled() fast path bit-for-bit. */
static inline void ca_backdrop_tint_rounded_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                                 uint32_t stride, ca_dirty_rect_t dirty, int32_t wx,
                                                 int32_t wy, int32_t ww, int32_t wh,
                                                 float corner_radius, uint32_t tr, uint32_t tg,
                                                 uint32_t tb, uint32_t a_u8) {
    if (base == NULL || ww <= 0 || wh <= 0 || a_u8 == 0u)
        return;
    int32_t vx0 = dirty.x0 > wx ? dirty.x0 : wx;
    int32_t vy0 = dirty.y0 > wy ? dirty.y0 : wy;
    int32_t vx1 = dirty.x1 < (wx + ww) ? dirty.x1 : (wx + ww);
    int32_t vy1 = dirty.y1 < (wy + wh) ? dirty.y1 : (wy + wh);
    if (vx0 < 0)
        vx0 = 0;
    if (vy0 < 0)
        vy0 = 0;
    if (vx1 > (int32_t)fb_w)
        vx1 = (int32_t)fb_w;
    if (vy1 > (int32_t)fb_h)
        vy1 = (int32_t)fb_h;
    if (vx0 >= vx1 || vy0 >= vy1)
        return;

    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cr = corner_radius;
    if (cr < 0.0f)
        cr = 0.0f;
    if (cr > hw)
        cr = hw;
    if (cr > hh)
        cr = hh;
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;
    int32_t mid_x0 = wx + cr_band;
    int32_t mid_x1 = wx + ww - cr_band;

    for (int32_t py = vy0; py < vy1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        int in_y_corner = (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
        if (!in_y_corner) {
            ca_blend_straight_solid_span_bgra(drow + vx0, vx1 - vx0, tr, tg, tb, a_u8);
            continue;
        }
        int32_t lx1 = (mid_x0 < vx1) ? mid_x0 : vx1;
        for (int32_t px = vx0; px < lx1; px++) {
            float d = ca_rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
            if (d >= 0.5f)
                continue;
            uint32_t pa = a_u8;
            if (d > -0.5f) {
                float cov = 0.5f - d;
                pa = (uint32_t)lroundf((float)pa * cov);
                if (pa == 0u)
                    continue;
            }
            ca_blend_straight_solid_span_bgra(drow + px, 1, tr, tg, tb, pa);
        }
        int32_t sx0 = (vx0 > mid_x0) ? vx0 : mid_x0;
        int32_t sx1 = (vx1 < mid_x1) ? vx1 : mid_x1;
        if (sx0 < sx1)
            ca_blend_straight_solid_span_bgra(drow + sx0, sx1 - sx0, tr, tg, tb, a_u8);
        int32_t rx0 = (mid_x1 > vx0) ? mid_x1 : vx0;
        if (rx0 < lx1)
            rx0 = lx1;
        for (int32_t px = rx0; px < vx1; px++) {
            float d = ca_rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
            if (d >= 0.5f)
                continue;
            uint32_t pa = a_u8;
            if (d > -0.5f) {
                float cov = 0.5f - d;
                pa = (uint32_t)lroundf((float)pa * cov);
                if (pa == 0u)
                    continue;
            }
            ca_blend_straight_solid_span_bgra(drow + px, 1, tr, tg, tb, pa);
        }
    }
}

/* P1-LIVE-67 Slice 4: Vectorized premultiplied BGRA rounded-corner blitter.
 * Bit-exact to SLBackdropBlur.c sl_blit_iosurface_rounded_cropped_bgra(),
 * routing all non-corner rows and straight middle spans of corner rows through
 * NEON/SWAR ca_blend_span_bgra() when 1:1 in X. */
static inline void ca_blit_rounded_premul_bgra_buf(uint8_t *dst_base, uint32_t dst_stride,
                                                   ca_dirty_rect_t clip, int32_t rx0, int32_t ry0,
                                                   int32_t rw, int32_t rh, const uint8_t *src_base,
                                                   size_t sw, size_t sh, size_t sbpr, float opacity,
                                                   float corner_radius, int clip_top_corners,
                                                   int clip_bottom_corners, int32_t crop_top_px,
                                                   int32_t crop_bottom_px) {
    if (src_base == NULL || dst_base == NULL || rw <= 0 || rh <= 0 || sw == 0 || sh == 0 ||
        sbpr < sw * 4u || opacity <= 0.0f || clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return;

    size_t src_y0 = 0;
    if (crop_top_px > 0) {
        src_y0 = (size_t)(((int64_t)crop_top_px * (int64_t)sh + rh / 2) / rh);
        if (src_y0 >= sh)
            src_y0 = sh - 1;
    }
    size_t src_y_bot = 0;
    if (crop_bottom_px > 0) {
        src_y_bot = (size_t)(((int64_t)crop_bottom_px * (int64_t)sh + rh / 2) / rh);
        if (src_y0 + src_y_bot >= sh)
            src_y_bot = (sh > src_y0 + 1) ? (sh - src_y0 - 1) : 0;
    }

    float hw = (float)rw * 0.5f;
    float hh = (float)rh * 0.5f;
    float cx = (float)rx0 + hw;
    float cy = (float)ry0 + hh;
    float cr = ca_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;
    int32_t mid_x0 = rx0 + cr_band;
    int32_t mid_x1 = rx0 + rw - cr_band;

    float op = ca_clampf(opacity, 0.0f, 1.0f);
    uint32_t op88 = ca_opacity_88(op);
    size_t eff_sh = (sh > src_y0 + src_y_bot) ? (sh - src_y0 - src_y_bot) : 1;
    int is_1to1_x = (rw == (int32_t)sw);
    int is_1to1_y = (rh == (int32_t)eff_sh);

    for (int32_t y = clip.y0; y < clip.y1; y++) {
        size_t sy = is_1to1_y ? ((size_t)(y - ry0) + src_y0)
                              : (src_y0 + (size_t)(((int64_t)(y - ry0) * (int64_t)eff_sh) / rh));
        if (sy >= sh)
            sy = sh - 1;
        const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
        uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);

        int in_top_band = clip_top_corners && cr_band > 0 && (y - ry0) < cr_band;
        int in_bot_band = clip_bottom_corners && cr_band > 0 && (ry0 + rh - 1 - y) < cr_band;
        int in_y_corner = in_top_band || in_bot_band;

        if (!in_y_corner && is_1to1_x) {
            ca_blend_span_bgra(drow + clip.x0, srow + (clip.x0 - rx0), clip.x1 - clip.x0, op88);
            continue;
        }

        if (in_y_corner && is_1to1_x) {
            int32_t lx1 = (mid_x0 < clip.x1) ? mid_x0 : clip.x1;
            for (int32_t x = clip.x0; x < lx1; x++) {
                float d = ca_rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, cr);
                float cov = ca_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                uint32_t mask88 = (uint32_t)lroundf(cov * (float)op88);
                if (mask88 == 0u)
                    continue;
                ca_blend_span_bgra(drow + x, srow + (x - rx0), 1, mask88);
            }
            int32_t sx0 = (clip.x0 > mid_x0) ? clip.x0 : mid_x0;
            int32_t sx1 = (clip.x1 < mid_x1) ? clip.x1 : mid_x1;
            if (sx0 < sx1)
                ca_blend_span_bgra(drow + sx0, srow + (sx0 - rx0), sx1 - sx0, op88);
            int32_t r_x0 = (mid_x1 > clip.x0) ? mid_x1 : clip.x0;
            if (r_x0 < lx1)
                r_x0 = lx1;
            for (int32_t x = r_x0; x < clip.x1; x++) {
                float d = ca_rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, cr);
                float cov = ca_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                uint32_t mask88 = (uint32_t)lroundf(cov * (float)op88);
                if (mask88 == 0u)
                    continue;
                ca_blend_span_bgra(drow + x, srow + (x - rx0), 1, mask88);
            }
            continue;
        }

        uint64_t sx_step = ((uint64_t)sw << 16) / (uint64_t)rw;
        uint64_t sx_acc = (uint64_t)(clip.x0 - rx0) * sx_step;
        for (int32_t x = clip.x0; x < clip.x1; x++, sx_acc += sx_step) {
            uint32_t mask88 = op88;
            if (in_y_corner && ((x - rx0) < cr_band || (rx0 + rw - 1 - x) < cr_band)) {
                float d = ca_rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, cr);
                float cov = ca_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                mask88 = (uint32_t)lroundf(cov * (float)op88);
                if (mask88 == 0u)
                    continue;
            }
            size_t sx = (size_t)(sx_acc >> 16);
            if (sx >= sw)
                sx = sw - 1;
            ca_blend_span_bgra(drow + x, srow + sx, 1, mask88);
        }
    }
}

#if __has_include(<eden/HarmonyMetrics.h>)
#include <math.h>

#define CA_CSD_CORNER_COMPOSITING_V1 1

/* APP-SUBLIME-TEXT-12: Resolve rounded-corner radius in physical pixels for
 * compositing CSD/SSD windows and shell surfaces. Preserves explicit
 * corner_override >= 0 (e.g. NSBorderlessWindowMask = 0.0f) and keeps
 * fullscreen windows, menubar extras, and ordinary high-level overlays
 * (level >= 20) square. Borderless non-opaque shell surfaces (menus,
 * popovers, Dock with blur) that publish a real backdrop material and a
 * rounded-corner override are drawn rounded inside their IOSurface, so their
 * compositor tint/rim/shadow must use that same radius instead of the square
 * app-panel fallback. Normal CSD windows with no explicit override (< 0)
 * inherit the shared HarmonyMetrics radius (HM_CORNER_RADIUS_WINDOW_PT in
 * Modern, 6.0pt in Classic). */
static inline float ca_resolve_window_corner_radius_px(float base_cr, float corner_override,
                                                       int titled, int opaque, int32_t material,
                                                       int menubar_extra, int32_t level, int32_t w,
                                                       int32_t h, uint32_t disp_w, uint32_t disp_h,
                                                       float window_corner_radius_pt,
                                                       float backing_scale) {
    (void)material;
    if (menubar_extra != 0)
        return 0.0f;
    /* Shell surfaces (Dock pill, tooltips, popovers, menus) publish their
     * corner radius even with blur off (material None), so they keep the
     * cached rounded-rect shadow path instead of the alpha-shape path. */
    int shell_surface = (titled == 0 && opaque == 0 && corner_override > 0.5f) ? 1 : 0;
    if (shell_surface)
        return base_cr;
    int is_borderless =
        (corner_override >= 0.0f && corner_override <= 0.5f && base_cr <= 0.5f) ? 1 : 0;
    int is_titled = (titled != 0 || corner_override > 0.5f || base_cr > 0.5f ||
                     (corner_override < 0.0f && w >= WM_MIN_WIN_W && h >= WM_MIN_WIN_H))
                        ? 1
                        : 0;
    if (!hm_window_should_round_corners(is_titled, is_borderless, level, (double)w, (double)h,
                                        (double)disp_w, (double)disp_h))
        return 0.0f;
    if (corner_override >= 0.0f)
        return base_cr;
    if (base_cr > 0.5f)
        return base_cr;
    if (!titled && w >= WM_MIN_WIN_W && h >= WM_MIN_WIN_H) {
        double sc = hm_clamp_scale((double)(backing_scale >= 1.0f ? backing_scale : 1.0f));
        double pt = (window_corner_radius_pt > 0.0f) ? (double)window_corner_radius_pt
                                                     : HM_CORNER_RADIUS_WINDOW_PT;
        return (float)(pt * sc);
    }
    return base_cr;
}

static inline float ca_rrect_cov_inline(float x, float y, float rx0, float ry0, float rw, float rh,
                                        float r, int clip_top, int clip_bot) {
    if (r <= 0.5f || (!clip_top && !clip_bot))
        return 1.0f;
    float cx = 0.0f, cy = 0.0f;
    int in_corner = 0;
    if (clip_top && y < ry0 + r) {
        if (x < rx0 + r) {
            cx = rx0 + r;
            cy = ry0 + r;
            in_corner = 1;
        } else if (x > rx0 + rw - r) {
            cx = rx0 + rw - r;
            cy = ry0 + r;
            in_corner = 1;
        }
    } else if (clip_bot && y > ry0 + rh - r) {
        if (x < rx0 + r) {
            cx = rx0 + r;
            cy = ry0 + rh - r;
            in_corner = 1;
        } else if (x > rx0 + rw - r) {
            cx = rx0 + rw - r;
            cy = ry0 + rh - r;
            in_corner = 1;
        }
    }
    if (!in_corner)
        return 1.0f;
    float dx = x - cx;
    float dy = y - cy;
    float dist = sqrtf(dx * dx + dy * dy) - r;
    if (dist <= -0.5f)
        return 1.0f;
    if (dist >= 0.5f)
        return 0.0f;
    return 0.5f - dist;
}

static inline void ca_blit_rounded_opaque_bgra_buf(
    uint8_t *dst_base, uint32_t dst_stride, int32_t clip_x0, int32_t clip_y0, int32_t clip_x1,
    int32_t clip_y1, int32_t rx0, int32_t ry0, int32_t rw, int32_t rh, const uint32_t *src_base,
    uint32_t sw, uint32_t sh, uint32_t sbpr, float opacity, float corner_radius,
    int clip_top_corners, int clip_bottom_corners, int32_t crop_top_px, int32_t crop_bottom_px) {
    if (dst_base == NULL || src_base == NULL || clip_x0 >= clip_x1 || clip_y0 >= clip_y1 ||
        rw <= 0 || rh <= 0 || sw == 0u || sh == 0u || sbpr < sw * 4u || opacity <= 0.0f)
        return;
    uint32_t op88 = ca_opacity_88(opacity);
    float r = corner_radius;
    if (r > (float)rw * 0.5f)
        r = (float)rw * 0.5f;
    if (r > (float)rh * 0.5f)
        r = (float)rh * 0.5f;
    uint32_t src_y0_u32 = 0u;
    uint32_t sy_span_u32 = 0u;
    ca_surface_crop_src_rows(sh, crop_top_px, crop_bottom_px, &src_y0_u32, &sy_span_u32);
    size_t src_y0 = (size_t)src_y0_u32;
    size_t sy_span = (size_t)sy_span_u32;
    if (sy_span == 0u)
        return;

    int is_1to1_x = (rw == (int32_t)sw);
    int is_1to1_y = (rh == (int32_t)sy_span);
    int32_t cr_band = (r > 0.5f) ? ((int32_t)ceilf(r) + 2) : 0;
    uint64_t step_x = is_1to1_x ? (1ull << 16) : (((uint64_t)sw << 16) / (uint64_t)rw);
    uint64_t start_x =
        is_1to1_x ? 0ull : ((((uint64_t)(clip_x0 - rx0) * (uint64_t)sw) << 16) / (uint64_t)rw);

    for (int32_t y = clip_y0; y < clip_y1; y++) {
        size_t sy = is_1to1_y ? ((size_t)(y - ry0) + src_y0)
                              : (src_y0 + (size_t)(((int64_t)(y - ry0) * (int64_t)sy_span) / rh));
        if (sy >= sh)
            sy = sh - 1u;
        const uint32_t *srow = (const uint32_t *)((const uint8_t *)src_base + sy * (size_t)sbpr);
        uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * (size_t)dst_stride);
        int in_corner_band =
            (cr_band > 0 && ((clip_top_corners && (y - ry0) < cr_band) ||
                             (clip_bottom_corners && (ry0 + rh - 1 - y) < cr_band)));
        if (!in_corner_band && op88 >= 256u && is_1to1_x) {
            ca_blit_opaque_span_bgra(drow + clip_x0, srow + (clip_x0 - rx0), clip_x1 - clip_x0);
            continue;
        }
        if (!in_corner_band && op88 >= 256u) {
            uint64_t acc_x = start_x;
            for (int32_t x = clip_x0; x < clip_x1; x++, acc_x += step_x) {
                size_t sx = (size_t)(acc_x >> 16);
                if (sx >= sw)
                    sx = sw - 1u;
                drow[x] = srow[sx] | 0xff000000u;
            }
            continue;
        }
        if (in_corner_band && op88 >= 256u && is_1to1_x) {
            int32_t mid_x0 = rx0 + cr_band;
            int32_t mid_x1 = rx0 + rw - cr_band;
            if (mid_x0 < clip_x0)
                mid_x0 = clip_x0;
            if (mid_x1 > clip_x1)
                mid_x1 = clip_x1;
            if (mid_x0 < mid_x1) {
                ca_blit_opaque_span_bgra(drow + mid_x0, srow + (mid_x0 - rx0), mid_x1 - mid_x0);
                int32_t segs[2][2] = {{clip_x0, mid_x0}, {mid_x1, clip_x1}};
                for (int s = 0; s < 2; s++) {
                    for (int32_t x = segs[s][0]; x < segs[s][1]; x++) {
                        uint32_t eff88 = op88;
                        float cov = ca_rrect_cov_inline(
                            (float)x + 0.5f, (float)y + 0.5f, (float)rx0, (float)ry0, (float)rw,
                            (float)rh, r, clip_top_corners, clip_bottom_corners);
                        if (cov <= 0.0f)
                            continue;
                        if (cov < 1.0f)
                            eff88 = (uint32_t)lroundf((float)op88 * cov);
                        size_t sx = (size_t)(x - rx0);
                        if (sx >= sw)
                            sx = sw - 1u;
                        uint32_t spx = srow[sx];
                        if (spx == 0u)
                            continue;
                        uint32_t sa = (spx >> 24) & 0xffu;
                        if (sa > 0u && sa < 255u) {
                            drow[x] = ca_composite_surface_pixel_bgra(drow[x], spx, 0, eff88);
                            continue;
                        }
                        if (eff88 >= 256u) {
                            drow[x] = spx | 0xff000000u;
                        } else {
                            drow[x] = ca_composite_surface_pixel_bgra(drow[x], spx, 1, eff88);
                        }
                    }
                }
                continue;
            }
        }
        uint64_t acc_x = start_x;
        for (int32_t x = clip_x0; x < clip_x1; x++, acc_x += step_x) {
            uint32_t eff88 = op88;
            int in_corner_sq =
                (in_corner_band && ((x - rx0) < cr_band || (rx0 + rw - 1 - x) < cr_band));
            if (in_corner_sq) {
                float cov = ca_rrect_cov_inline((float)x + 0.5f, (float)y + 0.5f, (float)rx0,
                                                (float)ry0, (float)rw, (float)rh, r,
                                                clip_top_corners, clip_bottom_corners);
                if (cov <= 0.0f)
                    continue;
                if (cov < 1.0f)
                    eff88 = (uint32_t)lroundf((float)op88 * cov);
            }
            size_t sx = is_1to1_x ? (size_t)(x - rx0) : (size_t)(acc_x >> 16);
            if (sx >= sw)
                sx = sw - 1u;
            uint32_t spx = srow[sx];
            if (in_corner_sq) {
                /* Never stamp transparent premultiplied 0x00000000 corner pixels
                 * from NSThemeFrame as opaque black 0xFF000000, and respect
                 * client AA alpha (0 < sa < 255) inside the corner square so
                 * curved titlebar edges blend cleanly over the wallpaper. */
                if (spx == 0u)
                    continue;
                uint32_t sa = (spx >> 24) & 0xffu;
                if (sa > 0u && sa < 255u) {
                    drow[x] = ca_composite_surface_pixel_bgra(drow[x], spx, 0, eff88);
                    continue;
                }
            }
            if (eff88 >= 256u) {
                drow[x] = spx | 0xff000000u;
            } else {
                drow[x] = ca_composite_surface_pixel_bgra(drow[x], spx, 1, eff88);
            }
        }
    }
}
#endif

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

/* Seeds notifyd state to 0 silently at startup (without broadcasting focusChanged)
 * so new clients read accurate state while surviving apps are not stripped of key
 * focus across a WindowServer restart. Only commits wid=0 if ensure_token and
 * set_state(0) both succeed; on any error, cancels and invalidates *tok_io and
 * resets *st so a later publish retries cleanly. Returns 0 on success, -1 on
 * error. */
static inline int ca_focus_notify_seed_zero(ca_focus_notify_state_t *st, int *tok_io,
                                            int invalid_tok, const ca_focus_notify_ops_t *ops,
                                            void *ctx) {
    if (!st || !tok_io || !ops || !ops->ensure_token || !ops->set_state)
        return -1;
    if (*tok_io == invalid_tok) {
        if (ops->ensure_token(ctx, tok_io) != 0 || *tok_io == invalid_tok) {
            ca_focus_notify_reset(st);
            return -1;
        }
    }
    if (ops->set_state(ctx, *tok_io, 0u) != 0) {
        if (ops->cancel_token)
            ops->cancel_token(ctx, *tok_io);
        *tok_io = invalid_tok;
        ca_focus_notify_reset(st);
        return -1;
    }
    ca_focus_notify_commit(st, 0u);
    return 0;
}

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

/* -------------------------------------------------------------------------
 * P1-LIVE-67: Per-scenario NEON-CA perf counter reset & stage breakdown.
 * Shared between SkyLightServer (CARenderServerCore.c) and host ASan/UBSan
 * unit tests so per-scenario avg/p99/max and stage timings are isolated
 * without boot-time contamination.
 * ------------------------------------------------------------------------- */
#define CA_PERF_RING_CAP 512u
#define CA_PERF_SCENARIO_MAX 64u
#define EDEN_PERF_RESET_TRIGGER_PATH "/tmp/.eden_perf_reset"

typedef struct ca_perf_counters {
    uint64_t frames;
    uint64_t total_us;
    uint64_t max_us;
    uint64_t last_us;
    uint64_t cursor_frames;
    uint64_t cursor_total_us;
    uint64_t ring_us[CA_PERF_RING_CAP];
    uint32_t ring_idx;
    uint32_t ring_count;
    uint32_t last_dirty_rects;
    uint32_t max_dirty_rects;
    uint64_t total_dirty_rects;
    uint64_t full_flushes;
    int last_dirty_w;
    int last_dirty_h;
    uint64_t lock_wait_total_us;
    uint64_t comp_total_us;
    uint64_t fb_present_total_us;
    uint64_t lock_wait_max_us;
    uint64_t comp_max_us;
    uint64_t fb_present_max_us;
    int scenario_active;
    char scenario[CA_PERF_SCENARIO_MAX];
} ca_perf_counters_t;

static inline void ca_perf_sanitize_scenario(const char *raw, char *out, size_t out_cap) {
    if (out == NULL || out_cap == 0u)
        return;
    size_t w = 0u;
    if (raw != NULL) {
        const char *p = raw;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        while (*p != '\0' && w + 1u < out_cap) {
            unsigned char c = (unsigned char)*p++;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                c == '_' || c == '-') {
                out[w++] = (char)c;
            } else if (c == '\r' || c == '\n' || c == ' ' || c == '\t') {
                break;
            }
        }
    }
    if (w == 0u) {
        const char *fallback = "unnamed";
        while (fallback[w] != '\0' && w + 1u < out_cap) {
            out[w] = fallback[w];
            w++;
        }
    }
    out[w] = '\0';
}

static inline void ca_perf_counters_reset(ca_perf_counters_t *p, const char *scenario) {
    if (p == NULL)
        return;
    p->frames = 0ULL;
    p->total_us = 0ULL;
    p->max_us = 0ULL;
    p->last_us = 0ULL;
    p->cursor_frames = 0ULL;
    p->cursor_total_us = 0ULL;
    for (uint32_t i = 0u; i < CA_PERF_RING_CAP; i++)
        p->ring_us[i] = 0ULL;
    p->ring_idx = 0u;
    p->ring_count = 0u;
    p->last_dirty_rects = 0u;
    p->max_dirty_rects = 0u;
    p->total_dirty_rects = 0ULL;
    p->full_flushes = 0ULL;
    p->last_dirty_w = 0;
    p->last_dirty_h = 0;
    p->lock_wait_total_us = 0ULL;
    p->comp_total_us = 0ULL;
    p->fb_present_total_us = 0ULL;
    p->lock_wait_max_us = 0ULL;
    p->comp_max_us = 0ULL;
    p->fb_present_max_us = 0ULL;
    if (scenario != NULL && scenario[0] != '\0') {
        ca_perf_sanitize_scenario(scenario, p->scenario, sizeof(p->scenario));
        p->scenario_active = 1;
    } else {
        p->scenario[0] = '\0';
        p->scenario_active = 0;
    }
}

static inline void ca_perf_counters_record_frame(ca_perf_counters_t *p, uint64_t frame_us,
                                                 uint64_t lock_wait_us, uint64_t comp_us,
                                                 uint64_t fb_present_us, uint32_t flushed_rects,
                                                 int dirty_w, int dirty_h) {
    if (p == NULL)
        return;
    p->frames++;
    p->last_us = frame_us;
    p->total_us += frame_us;
    if (frame_us > p->max_us)
        p->max_us = frame_us;
    p->lock_wait_total_us += lock_wait_us;
    p->comp_total_us += comp_us;
    p->fb_present_total_us += fb_present_us;
    if (lock_wait_us > p->lock_wait_max_us)
        p->lock_wait_max_us = lock_wait_us;
    if (comp_us > p->comp_max_us)
        p->comp_max_us = comp_us;
    if (fb_present_us > p->fb_present_max_us)
        p->fb_present_max_us = fb_present_us;

    if (p->scenario_active || p->frames > 1ULL) {
        p->ring_us[p->ring_idx] = frame_us;
        p->ring_idx = (p->ring_idx + 1u) % CA_PERF_RING_CAP;
        if (p->ring_count < CA_PERF_RING_CAP)
            p->ring_count++;
    }
    p->last_dirty_rects = flushed_rects;
    if (flushed_rects > p->max_dirty_rects)
        p->max_dirty_rects = flushed_rects;
    p->total_dirty_rects += flushed_rects;
    p->last_dirty_w = dirty_w;
    p->last_dirty_h = dirty_h;
    if (dirty_w <= 128 && dirty_h <= 128) {
        p->cursor_frames++;
        p->cursor_total_us += frame_us;
    }
}

static inline uint64_t ca_perf_counters_compute_p99_us(const ca_perf_counters_t *p) {
    if (p == NULL || p->ring_count == 0u)
        return 0ULL;
    uint32_t n = p->ring_count;
    if (n > CA_PERF_RING_CAP)
        n = CA_PERF_RING_CAP;
    uint64_t tmp[CA_PERF_RING_CAP] = {0};
    for (uint32_t i = 0u; i < n; i++)
        tmp[i] = p->ring_us[i];
    for (uint32_t i = 1u; i < n; i++) {
        uint64_t k = tmp[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && tmp[j] > k) {
            tmp[j + 1] = tmp[j];
            j--;
        }
        tmp[j + 1] = k;
    }
    uint32_t idx = (n * 99u) / 100u;
    if (idx >= n)
        idx = n - 1u;
    return tmp[idx];
}

static inline uint64_t ca_perf_counters_avg_us(const ca_perf_counters_t *p) {
    if (p == NULL || p->frames == 0ULL)
        return 0ULL;
    return p->total_us / p->frames;
}

static inline uint64_t ca_perf_stage_avg_us(uint64_t stage_total_us, uint64_t frames) {
    if (frames == 0ULL)
        return 0ULL;
    return stage_total_us / frames;
}

/* Reset NEON-CA perf counters and p99 ring buffer for an isolated scenario. */
void ca_perf_reset_scenario(const char *scenario);

/* Modal input grab state machine for menus and popovers.
 * Outside clicks dismiss the grab and are swallowed through button release
 * (plus a brief input-list blocker linger) so they never reach windows below. */
typedef struct sls_modal_grab {
    int active;
    uint32_t wid;
    uint64_t owner_id;
    uint32_t flags;
    int swallow_until_up;
    uint32_t linger_wid;
    int64_t linger_until_ns;
} sls_modal_grab_t;

typedef enum {
    SLS_MODAL_GRAB_DOWN_PASSTHROUGH = 0,
    SLS_MODAL_GRAB_DOWN_INSIDE = 1,
    SLS_MODAL_GRAB_DOWN_DISMISS = 2,
    SLS_MODAL_GRAB_DOWN_SWALLOW = 3,
} sls_modal_grab_down_t;

static inline int sls_modal_grab_acquire(sls_modal_grab_t *g, uint32_t wid, uint64_t owner_id,
                                         uint32_t flags, int shield_active,
                                         uint32_t *out_replaced_wid) {
    if (out_replaced_wid != NULL)
        *out_replaced_wid = 0u;
    if (g == NULL || wid == 0u || owner_id == 0u)
        return -1;
    if (shield_active)
        return -2;
    if (g->active && (g->wid != wid || g->owner_id != owner_id)) {
        if (out_replaced_wid != NULL)
            *out_replaced_wid = g->wid;
    }
    g->active = 1;
    g->wid = wid;
    g->owner_id = owner_id;
    g->flags = flags;
    g->swallow_until_up = 0;
    g->linger_wid = 0u;
    g->linger_until_ns = 0;
    return 0;
}

static inline int sls_modal_grab_release(sls_modal_grab_t *g, uint32_t wid, uint64_t owner_id) {
    if (g == NULL || !g->active)
        return 0;
    if (owner_id != 0u && g->owner_id != owner_id)
        return -1;
    if (wid != 0u && g->wid != wid)
        return 0;
    g->active = 0;
    g->wid = 0u;
    g->owner_id = 0u;
    g->flags = 0u;
    g->swallow_until_up = 0;
    g->linger_wid = 0u;
    g->linger_until_ns = 0;
    return 1;
}

static inline int sls_modal_grab_force_clear(sls_modal_grab_t *g, uint32_t *out_dismissed_wid) {
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = 0u;
    if (g == NULL)
        return 0;
    g->swallow_until_up = 0;
    g->linger_wid = 0u;
    g->linger_until_ns = 0;
    if (!g->active)
        return 0;
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = g->wid;
    g->active = 0;
    g->wid = 0u;
    g->owner_id = 0u;
    g->flags = 0u;
    return 1;
}

static inline int sls_modal_grab_on_owner_exit(sls_modal_grab_t *g, uint64_t owner_id,
                                               uint32_t *out_dismissed_wid) {
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = 0u;
    if (g == NULL || !g->active || owner_id == 0u || g->owner_id != owner_id)
        return 0;
    return sls_modal_grab_force_clear(g, out_dismissed_wid);
}

static inline int sls_modal_grab_on_window_hidden(sls_modal_grab_t *g, uint32_t wid,
                                                  uint32_t *out_dismissed_wid) {
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = 0u;
    if (g == NULL || !g->active || wid == 0u || g->wid != wid)
        return 0;
    return sls_modal_grab_force_clear(g, out_dismissed_wid);
}

static inline sls_modal_grab_down_t
sls_modal_grab_on_pointer_down(sls_modal_grab_t *g, int point_in_owner, int64_t now_ns,
                               int64_t linger_ns, uint32_t *out_dismissed_wid) {
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = 0u;
    if (g == NULL)
        return SLS_MODAL_GRAB_DOWN_PASSTHROUGH;
    if (g->swallow_until_up) {
        g->linger_until_ns = now_ns + linger_ns;
        return SLS_MODAL_GRAB_DOWN_SWALLOW;
    }
    if (!g->active) {
        g->linger_wid = 0u;
        g->linger_until_ns = 0;
        return SLS_MODAL_GRAB_DOWN_PASSTHROUGH;
    }
    if (point_in_owner)
        return SLS_MODAL_GRAB_DOWN_INSIDE;
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = g->wid;
    g->active = 0;
    g->wid = 0u;
    g->owner_id = 0u;
    g->flags = 0u;
    g->swallow_until_up = 1;
    g->linger_wid = UINT32_MAX;
    g->linger_until_ns = now_ns + linger_ns;
    return SLS_MODAL_GRAB_DOWN_DISMISS;
}

static inline int sls_modal_grab_on_pointer_motion_or_up(sls_modal_grab_t *g, int any_btn_now,
                                                         int64_t now_ns, int64_t linger_ns) {
    if (g == NULL || !g->swallow_until_up)
        return 0;
    g->linger_until_ns = now_ns + linger_ns;
    if (!any_btn_now)
        g->swallow_until_up = 0;
    return 1;
}

typedef enum {
    SLS_MODAL_GRAB_INPUT_NONE = 0,
    SLS_MODAL_GRAB_INPUT_ACTIVE = 1,
    SLS_MODAL_GRAB_INPUT_SWALLOW = 2,
} sls_modal_grab_input_mode_t;

static inline sls_modal_grab_input_mode_t sls_modal_grab_input_mode(const sls_modal_grab_t *g,
                                                                    int64_t now_ns) {
    if (g == NULL)
        return SLS_MODAL_GRAB_INPUT_NONE;
    if (g->active && g->wid != 0u && g->owner_id != 0u)
        return SLS_MODAL_GRAB_INPUT_ACTIVE;
    if (g->swallow_until_up || (g->linger_wid != 0u && now_ns <= g->linger_until_ns))
        return SLS_MODAL_GRAB_INPUT_SWALLOW;
    return SLS_MODAL_GRAB_INPUT_NONE;
}

static inline int sls_modal_grab_input_blocker(const sls_modal_grab_t *g, int64_t now_ns,
                                               uint32_t *out_blocker_wid) {
    if (out_blocker_wid != NULL)
        *out_blocker_wid = 0u;
    if (sls_modal_grab_input_mode(g, now_ns) != SLS_MODAL_GRAB_INPUT_NONE) {
        if (out_blocker_wid != NULL)
            *out_blocker_wid = CA_INPUT_GRAB_BLOCKER_WID;
        return 1;
    }
    return 0;
}

/* Pure owner-metadata helper for ca_win_info_t (CA_MSG_WIN_LIST). */
static inline void sls_win_info_fill_owner(ca_win_info_t *wi, int32_t owner_pid,
                                           const char *app_name) {
    if (wi == NULL)
        return;
    wi->owner_pid = (owner_pid > 0) ? owner_pid : 0;
    wi->app_name[0] = '\0';
    if (app_name != NULL && app_name[0] != '\0') {
        size_t i = 0;
        while (i + 1u < CA_APP_NAME_MAX && app_name[i] != '\0') {
            wi->app_name[i] = app_name[i];
            i++;
        }
        wi->app_name[i] = '\0';
    }
}

/* Per-window interactive input sub-rect hit-testing (window-relative top-left
 * physical pixel coordinates). When disabled or non-positive, the full window
 * bounds remain interactive. Uses 64-bit bounds math to avoid signed overflow. */
static inline int sls_window_input_rect_contains(int32_t px, int32_t py, int32_t wx, int32_t wy,
                                                 int has_input_rect, int32_t ix, int32_t iy,
                                                 int32_t iw, int32_t ih) {
    if (!has_input_rect || iw <= 0 || ih <= 0)
        return 1;
    int64_t x0 = (int64_t)wx + (int64_t)ix;
    int64_t y0 = (int64_t)wy + (int64_t)iy;
    int64_t x1 = x0 + (int64_t)iw;
    int64_t y1 = y0 + (int64_t)ih;
    int64_t p64x = (int64_t)px;
    int64_t p64y = (int64_t)py;
    return (p64x >= x0 && p64x < x1 && p64y >= y0 && p64y < y1) ? 1 : 0;
}

/* Pure window descriptor passed into sls_build_win_list_entries and
 * sls_winlist_snapshot_build so server routing and diffing are unit-testable. */
typedef struct sls_winlist_source {
    int used;
    uint32_t wid;
    uint64_t owner_id;
    int32_t owner_pid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int has_input_rect;
    int32_t input_x;
    int32_t input_y;
    int32_t input_w;
    int32_t input_h;
    int onscreen;
    int minimized;
    int closed_by_wm;
    int menubar_extra;
    int has_surface;
    int32_t level;
    int titled;
    int ignores_mouse_events;
    uint64_t z_order;
    const char *title;
    const char *app_name;
} sls_winlist_source_t;

static inline void sls_win_info_from_source(ca_win_info_t *wi, const sls_winlist_source_t *s,
                                            uint32_t focused_wid) {
    memset(wi, 0, sizeof(*wi));
    wi->wid = s->wid;
    wi->x = s->x;
    wi->y = s->y;
    wi->w = s->w;
    wi->h = s->h;
    wi->level = s->level;
    wi->onscreen = (uint32_t)(s->onscreen ? 1u : 0u);
    wi->minimized = (uint32_t)(s->minimized ? 1u : 0u);
    wi->focused = (s->wid == focused_wid) ? 1u : 0u;
    wi->titled = (uint32_t)(s->titled ? 1u : 0u);
    if (s->title != NULL && s->title[0] != '\0') {
        size_t i = 0;
        while (i + 1u < CA_TITLE_MAX && s->title[i] != '\0') {
            wi->title[i] = s->title[i];
            i++;
        }
        wi->title[i] = '\0';
    }
    sls_win_info_fill_owner(wi, s->owner_pid, s->app_name);
}

/* Build CA_MSG_WIN_LIST entries back-to-front by (level, z_order).
 * - Under an active modal grab (for_input=1): slot 0 is a full-screen synthetic
 *   blocker (CA_INPUT_GRAB_BLOCKER_WID at INT32_MIN), followed by only the grab
 *   owner's eligible windows (including level >= 20 popups, respecting
 *   CA_INPUT_GRAB_WINDOW_ONLY and optional query-point input_rect filtering)
 *   with their real wid and real frame. Other apps' windows are omitted.
 * - Under post-dismiss swallow/linger (for_input=1): only the blocker is emitted.
 * - Under normal input routing with has_query_point=1: windows whose active
 *   input_rect excludes (query_x, query_y) are omitted while included windows
 *   preserve their full (x, y, w, h) frame. */
static inline uint32_t
sls_build_win_list_entries(const sls_winlist_source_t *src, size_t src_count, uint32_t focused_wid,
                           int for_input, int has_query_point, int32_t query_x, int32_t query_y,
                           uint32_t disp_w, uint32_t disp_h, const sls_modal_grab_t *grab,
                           int64_t now_ns, int press_win_hidden, const ca_win_info_t *press_win,
                           ca_win_info_t *out_wins, uint32_t out_cap) {
    if (out_wins == NULL || out_cap == 0u)
        return 0u;
    if (out_cap > CA_WIN_LIST_MAX)
        out_cap = CA_WIN_LIST_MAX;

    sls_modal_grab_input_mode_t grab_mode =
        for_input ? sls_modal_grab_input_mode(grab, now_ns) : SLS_MODAL_GRAB_INPUT_NONE;

    if (grab_mode == SLS_MODAL_GRAB_INPUT_SWALLOW) {
        memset(&out_wins[0], 0, sizeof(out_wins[0]));
        out_wins[0].wid = CA_INPUT_GRAB_BLOCKER_WID;
        out_wins[0].x = 0;
        out_wins[0].y = 0;
        out_wins[0].w = (int32_t)disp_w;
        out_wins[0].h = (int32_t)disp_h;
        out_wins[0].level = INT32_MIN;
        out_wins[0].onscreen = 1u;
        return 1u;
    }

    if (grab_mode == SLS_MODAL_GRAB_INPUT_ACTIVE) {
        memset(&out_wins[0], 0, sizeof(out_wins[0]));
        out_wins[0].wid = CA_INPUT_GRAB_BLOCKER_WID;
        out_wins[0].x = 0;
        out_wins[0].y = 0;
        out_wins[0].w = (int32_t)disp_w;
        out_wins[0].h = (int32_t)disp_h;
        out_wins[0].level = INT32_MIN;
        out_wins[0].onscreen = 1u;

        uint32_t max_real = out_cap - 1u;
        sls_zorder_item_t zitems[CA_WIN_LIST_MAX];
        uint32_t n_real = 0u;
        int has_grab_wid = 0;

        if (src != NULL && max_real > 0u) {
            for (size_t i = 0; i < src_count; i++) {
                const sls_winlist_source_t *s = &src[i];
                if (!s->used || !s->onscreen || s->minimized || s->closed_by_wm)
                    continue;
                if (s->owner_id == 0u || s->owner_id != grab->owner_id)
                    continue;
                if (for_input && s->ignores_mouse_events)
                    continue;
                if ((grab->flags & CA_INPUT_GRAB_WINDOW_ONLY) != 0u && s->wid != grab->wid)
                    continue;
                if (!s->has_surface && s->wid != grab->wid)
                    continue;
                if (has_query_point && !sls_window_input_rect_contains(
                                           query_x, query_y, s->x, s->y, s->has_input_rect,
                                           s->input_x, s->input_y, s->input_w, s->input_h)) {
                    continue;
                }
                sls_zorder_item_t item = {
                    .wid = s->wid,
                    .app_id = (uint64_t)i,
                    .level = s->level,
                    .z_order = s->z_order,
                    .onscreen = s->onscreen,
                    .minimized = s->minimized,
                    .closed_by_wm = s->closed_by_wm,
                    .menubar_extra = s->menubar_extra,
                    .has_surface = s->has_surface ? 1 : 0,
                };
                if (n_real < max_real) {
                    zitems[n_real++] = item;
                    if (s->wid == grab->wid)
                        has_grab_wid = 1;
                } else if (s->wid == grab->wid && !has_grab_wid) {
                    zitems[0] = item;
                    has_grab_wid = 1;
                }
            }
        }
        sls_sort_zorder_back_to_front(zitems, n_real);
        for (uint32_t k = 0; k < n_real; k++) {
            sls_win_info_from_source(&out_wins[1u + k], &src[(size_t)zitems[k].app_id],
                                     focused_wid);
        }
        return 1u + n_real;
    }

    sls_zorder_item_t zitems[CA_WIN_LIST_MAX];
    uint32_t n = 0u;
    if (src != NULL) {
        for (size_t i = 0; i < src_count && n < out_cap; i++) {
            const sls_winlist_source_t *s = &src[i];
            if (!s->used || !s->has_surface || s->closed_by_wm)
                continue;
            /* Click-through windows (ignoresMouseEvents, tooltips) must never
             * block input queries to windows beneath them, including
             * high-level overlays at level >= 20. */
            if (for_input && s->ignores_mouse_events)
                continue;
            /* Input queries with a pointer location must see high-level overlays
             * (Dock tiles, popups, panels) so apps below them do not claim a
             * click that SkyLight routes to the overlay. */
            int include_overlay = for_input && has_query_point && s->level >= 20;
            if (s->menubar_extra || (s->level >= 20 && !include_overlay))
                continue;
            if (for_input && has_query_point &&
                !sls_window_input_rect_contains(query_x, query_y, s->x, s->y, s->has_input_rect,
                                                s->input_x, s->input_y, s->input_w, s->input_h)) {
                continue;
            }
            zitems[n++] = (sls_zorder_item_t){
                .wid = s->wid,
                .app_id = (uint64_t)i,
                .level = s->level,
                .z_order = s->z_order,
                .onscreen = s->onscreen,
                .minimized = s->minimized,
                .closed_by_wm = s->closed_by_wm,
                .menubar_extra = s->menubar_extra,
                .has_surface = 1,
            };
        }
    }
    sls_sort_zorder_back_to_front(zitems, n);
    for (uint32_t k = 0; k < n; k++) {
        sls_win_info_from_source(&out_wins[k], &src[(size_t)zitems[k].app_id], focused_wid);
    }
    if (for_input && press_win_hidden && press_win != NULL && n < out_cap) {
        out_wins[n++] = *press_win;
    }
    return n;
}

/* Exact snapshot of the observable windowListChanged state (membership,
 * back-to-front relative order, visibility, minimized, level, title, focus). */
typedef struct sls_winlist_snapshot_entry {
    uint32_t wid;
    int32_t level;
    uint32_t onscreen;
    uint32_t minimized;
    uint32_t focused;
    uint32_t titled;
    char title[CA_TITLE_MAX];
} sls_winlist_snapshot_entry_t;

typedef struct sls_winlist_snapshot {
    uint32_t count;
    uint32_t focused_wid;
    sls_winlist_snapshot_entry_t entries[CA_WIN_LIST_MAX];
} sls_winlist_snapshot_t;

static inline void sls_winlist_snapshot_build(const sls_winlist_source_t *src, size_t src_count,
                                              uint32_t focused_wid, sls_winlist_snapshot_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    out->focused_wid = focused_wid;
    if (src == NULL || src_count == 0u)
        return;
    sls_zorder_item_t zitems[CA_WIN_LIST_MAX];
    uint32_t n = 0u;
    for (size_t i = 0; i < src_count && n < CA_WIN_LIST_MAX; i++) {
        const sls_winlist_source_t *s = &src[i];
        if (!s->used || !s->has_surface || s->closed_by_wm)
            continue;
        if (s->menubar_extra || s->level >= 20)
            continue;
        zitems[n++] = (sls_zorder_item_t){
            .wid = s->wid,
            .app_id = (uint64_t)i,
            .level = s->level,
            .z_order = s->z_order,
            .onscreen = s->onscreen,
            .minimized = s->minimized,
            .closed_by_wm = s->closed_by_wm,
            .menubar_extra = s->menubar_extra,
            .has_surface = 1,
        };
    }
    sls_sort_zorder_back_to_front(zitems, n);
    out->count = n;
    for (uint32_t k = 0; k < n; k++) {
        const sls_winlist_source_t *s = &src[(size_t)zitems[k].app_id];
        sls_winlist_snapshot_entry_t *e = &out->entries[k];
        e->wid = s->wid;
        e->level = s->level;
        e->onscreen = (uint32_t)(s->onscreen ? 1u : 0u);
        e->minimized = (uint32_t)(s->minimized ? 1u : 0u);
        e->focused = (s->wid == focused_wid) ? 1u : 0u;
        e->titled = (uint32_t)(s->titled ? 1u : 0u);
        if (s->title != NULL && s->title[0] != '\0') {
            size_t j = 0;
            while (j + 1u < CA_TITLE_MAX && s->title[j] != '\0') {
                e->title[j] = s->title[j];
                j++;
            }
            e->title[j] = '\0';
        }
    }
}

static inline int sls_winlist_snapshot_changed(const sls_winlist_snapshot_t *before,
                                               const sls_winlist_snapshot_t *after) {
    if (before == NULL || after == NULL)
        return 1;
    if (before->count != after->count || before->focused_wid != after->focused_wid)
        return 1;
    for (uint32_t i = 0; i < before->count; i++) {
        const sls_winlist_snapshot_entry_t *a = &before->entries[i];
        const sls_winlist_snapshot_entry_t *b = &after->entries[i];
        if (a->wid != b->wid || a->level != b->level || a->onscreen != b->onscreen ||
            a->minimized != b->minimized || a->focused != b->focused || a->titled != b->titled ||
            strcmp(a->title, b->title) != 0) {
            return 1;
        }
    }
    return 0;
}

/* Pure monotonic-counter notifyd publisher helper for event-driven shell topics
 * (windowListChanged, displayGeometryChanged, menuBarStateChanged).
 * Callers hold only the topic's own publish lock (never g_wlock). */
typedef struct sls_topic_counter {
    uint64_t seq;
    int token;
} sls_topic_counter_t;

typedef struct sls_topic_counter_ops {
    int (*ensure_token)(const void *ctx, int *tok_io);
    int (*set_state)(const void *ctx, int tok, uint64_t state);
    int (*post)(const void *ctx);
    void (*cancel_token)(const void *ctx, int tok);
} sls_topic_counter_ops_t;

static inline void sls_topic_counter_init(sls_topic_counter_t *c, int invalid_tok) {
    if (c == NULL)
        return;
    c->seq = 0u;
    c->token = invalid_tok;
}

/* Seed topic state to current seq (0 at startup) silently without posting. */
static inline int sls_topic_counter_seed_zero(sls_topic_counter_t *c, int invalid_tok,
                                              const sls_topic_counter_ops_t *ops, const void *ctx) {
    if (c == NULL || ops == NULL || ops->ensure_token == NULL || ops->set_state == NULL)
        return -1;
    if (c->token == invalid_tok) {
        if (ops->ensure_token(ctx, &c->token) != 0 || c->token == invalid_tok)
            return -1;
    }
    if (ops->set_state(ctx, c->token, c->seq) != 0) {
        if (ops->cancel_token != NULL)
            ops->cancel_token(ctx, c->token);
        c->token = invalid_tok;
        return -1;
    }
    return 0;
}

/* Advance monotonic generation counter and publish (set_state then post).
 * Always increments seq even if notifyd is temporarily unavailable so clients
 * observe a fresh generation once notifyd recovers. */
static inline int sls_topic_counter_bump_and_publish(sls_topic_counter_t *c, int invalid_tok,
                                                     const sls_topic_counter_ops_t *ops,
                                                     const void *ctx) {
    if (c == NULL || ops == NULL || ops->ensure_token == NULL || ops->set_state == NULL ||
        ops->post == NULL)
        return -1;
    c->seq++;
    if (c->token == invalid_tok) {
        if (ops->ensure_token(ctx, &c->token) != 0 || c->token == invalid_tok)
            return -1;
    }
    if (ops->set_state(ctx, c->token, c->seq) != 0 || ops->post(ctx) != 0) {
        if (ops->cancel_token != NULL)
            ops->cancel_token(ctx, c->token);
        c->token = invalid_tok;
        return -1;
    }
    return 0;
}

#endif /* _CA_RENDER_SERVER_CORE_H_ */
