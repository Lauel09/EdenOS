/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_INTERNAL_H
#define DOCK_INTERNAL_H

#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>
#include <dispatch/dispatch.h>
#include <notify.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include "SkyLight/SkyLight.h"
#import <CoreUI/CoreUI.h>
#import <CoreUI/HarmonyTheme.h>
#import <CoreUI/CoreUISymbols.h>
#include "CoreServices/LaunchServices/LaunchServices.h"
#include "../SkyLightServer/CARenderProto.h"
#include "eden/HarmonyMetrics.h"
#include "eden/SurfaceBackBuffer.h"
#include "eden/EdenDiag.h"
#include "DockIPC.h"

#define DOCK_MAX_TILES 24
#define DOCK_MAX_PINNED 16
#define DOCK_MAX_TILE_WIDS 16
#define DOCK_MAX_STACK_APPS 16
#define DOCK_ICON_CACHE_SZ 32
#define DOCK_ICON_TEX_DIM 128
#define DOCK_SYM_CACHE_SZ 32

#define DOCK_TILE_BASE 44
#define DOCK_TILE_GAP 10
#define DOCK_PAD_X 16
#define DOCK_PILL_H 62
#define DOCK_HEIGHT 128
#define DOCK_PILL_Y (DOCK_HEIGHT - DOCK_PILL_H - 6)
#define DOCK_MAG_RADIUS 112.0f
#define DOCK_MAG_BOOST 0.46f

#define TIP_MAX_W 280
#define TIP_MAX_H 32

#define CTX_MENU_W 224
#define CTX_ROW_H 26
#define CTX_PAD_Y 6
#define CTX_MAX_ITEMS 6
#define CTX_MAX_H 180

#define STACK_COLS 4
#define STACK_CELL_W 88
#define STACK_CELL_H 84
#define STACK_HEADER_H 34
#define STACK_PAD_X 14
#define STACK_PAD_Y 10
#define STACK_MAX_W (STACK_PAD_X * 2 + STACK_COLS * STACK_CELL_W)
#define STACK_MAX_H (STACK_HEADER_H + STACK_PAD_Y * 2 + 3 * STACK_CELL_H)

typedef enum dock_tile_kind {
    DOCK_TILE_PINNED = 0,
    DOCK_TILE_TRANSIENT = 1,
    DOCK_TILE_MINIMIZED = 2,
    DOCK_TILE_STACK_APPS = 3,
    DOCK_TILE_STACK_DOWNLOADS = 4
} dock_tile_kind_t;

typedef struct dock_tile {
    int used;
    dock_tile_kind_t kind;
    int is_pinned;
    int is_minimized;
    int is_running;
    uint32_t wid;
    uint32_t wids[DOCK_MAX_TILE_WIDS];
    int wid_count;
    pid_t pid;
    char name[64];
    char win_title[CA_TITLE_MAX];
    char exec_name[64];
    char bundle_id[64];
    char app_path[256];
    char badge[DOCK_BADGE_MAX];
    int base_x;    /* resting center x inside dock surface */
    int local_x;   /* magnified center x inside dock surface */
    int draw_size; /* magnified icon size in px */
    float scale;   /* current magnification factor (1.0 .. 1.46) */
    int icon_src;  /* LSIconSourceKind */
    uint8_t cr, cg, cb;
} dock_tile_t;

typedef struct dock_icon_entry {
    int used;
    char path[256];
    int source_kind;
    uint64_t last_use;
    uint32_t pixels[DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM]; /* premul BGRA */
} dock_icon_entry_t;

typedef struct dock_sym_entry {
    int used;
    char key[96];
    int dim;
    uint32_t *pixels; /* dim * dim premul BGRA */
} dock_sym_entry_t;

typedef struct dock_ctx_item {
    int action;
    int enabled;
    int is_sep;
    char label[48];
    int y0, y1;
} dock_ctx_item_t;

enum {
    CTX_ACT_NONE = 0,
    CTX_ACT_OPEN_OR_SHOW = 1,
    CTX_ACT_KEEP_IN_DOCK = 2,
    CTX_ACT_REMOVE_FROM_DOCK = 3,
    CTX_ACT_QUIT = 4
};

typedef struct dock_stack_app {
    char name[64];
    char bundle_id[64];
    char app_path[256];
    int icon_src;
    uint8_t cr, cg, cb;
} dock_stack_app_t;

/* ---- Dynamic CoreUI & CoreText Bindings (works with both Makefile & direct clang gates) ---- */

typedef const void *dock_CTFontRef;
typedef const void *dock_CTLineRef;
typedef uint32_t dock_CTLineTruncationType;
enum { DOCK_CT_TRUNCATION_END = 1 };

typedef struct dock_badge_entry {
    int used;
    char key[64];
    char badge[DOCK_BADGE_MAX];
} dock_badge_entry_t;

/* Shared CoreUI / CoreText font handles (defined in DockRenderer.m) */
extern dock_CTFontRef g_font_tip;
extern dock_CTFontRef g_font_ctx;
extern dock_CTFontRef g_font_hdr;
extern dock_CTFontRef g_font_hdr_sub;
extern dock_CTFontRef g_font_stack;
extern dock_CTFontRef g_font_badge;

/* Shared global Dock state (defined in main.m) */
extern double g_backing_scale;
extern pthread_mutex_t g_lock;
extern dock_tile_t g_tiles[DOCK_MAX_TILES];
extern int g_tile_count;
extern volatile sig_atomic_t g_stop;
extern volatile sig_atomic_t g_child_exited;
extern volatile sig_atomic_t g_child_reap_seq;

extern char g_pinned_paths[DOCK_MAX_PINNED][256];
extern int g_pinned_count;
extern int g_prefs_loaded;

extern dock_icon_entry_t g_icon_cache[DOCK_ICON_CACHE_SZ];
extern uint64_t g_icon_clock;
extern dock_sym_entry_t g_sym_cache[DOCK_SYM_CACHE_SZ];

extern mach_port_t g_carender;
extern CGSConnectionID g_cid;

extern CGSWindowID g_pill_wid;
extern IOSurfaceRef g_pill_surf;
extern int g_pill_surf_w, g_pill_surf_h;
extern int g_pill_x, g_pill_y, g_pill_w, g_pill_h;
extern int g_pill_dark_applied;
extern int g_pill_family_applied;
extern int g_pill_blur_applied;

extern CGSWindowID g_wid;
extern IOSurfaceRef g_surf;
extern int g_surf_w, g_surf_h;

extern int g_tile_base_px;
extern int g_tile_gap_px;
extern int g_sep_gap_px;
extern int g_pad_x_px;
extern int g_pill_h_px;
extern int g_pill_y_local;
extern float g_mag_radius_px;
extern int g_dock_rect_x, g_dock_rect_y, g_dock_rect_w, g_dock_rect_h;

extern CGSWindowID g_tip_wid;
extern IOSurfaceRef g_tip_surf;
extern int g_tip_surf_w, g_tip_surf_h;
extern int g_tip_visible;
extern int g_tip_x, g_tip_y, g_tip_w, g_tip_h;
extern int g_tip_dark_applied;
extern int g_tip_family_applied;
extern int g_tip_blur_applied;
extern char g_tip_text_applied[128];
extern int g_tip_render_w, g_tip_render_h;
extern int g_tip_render_dark;
extern double g_tip_render_scale;
extern int g_hover_render_pending;
extern int g_hover_render_urgent;
extern uint64_t g_last_hover_render_ms;
extern uint64_t g_last_rendered_layout_hash;

extern CGSWindowID g_ctx_wid;
extern IOSurfaceRef g_ctx_surf;
extern int g_ctx_surf_w, g_ctx_surf_h;
extern int g_ctx_open;
extern int g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h;
extern int g_ctx_tile_idx;
extern dock_tile_t g_ctx_target;
extern dock_ctx_item_t g_ctx_items[CTX_MAX_ITEMS];
extern int g_ctx_item_count;
extern int g_ctx_hover_row;

extern CGSWindowID g_stack_wid;
extern IOSurfaceRef g_stack_surf;
extern int g_stack_surf_w, g_stack_surf_h;
extern int g_stack_open;
extern dock_tile_kind_t g_stack_kind;
extern int g_stack_x, g_stack_y, g_stack_w, g_stack_h;
extern dock_stack_app_t g_stack_apps[DOCK_MAX_STACK_APPS];
extern int g_stack_app_count;
extern int g_stack_hover_idx;

extern int g_disp_w;
extern int g_disp_h;
extern int g_dock_x, g_dock_y, g_dock_w, g_dock_h;
extern int g_cur_x, g_cur_y;
extern uint64_t g_last_hid_move_ms;
extern uint64_t g_last_abs_hid_ms;
extern eden_back_buffer_t g_back;
extern uint32_t g_prev_btn;
extern uint64_t g_btn_senders[4];
extern uint32_t g_btn_masks[4];
extern int g_btn_sender_count;
extern int g_ctrl_left, g_ctrl_right;

extern int g_hover_idx;
extern int g_hover_active;
extern int g_hover_local_x;
extern int g_press_idx;
extern int g_dark_mode;
extern int g_last_sls_dark;
extern uint32_t g_harmony_family;
extern uint32_t g_harmony_accent;
extern uint32_t g_harmony_blur;

extern int g_ctx_needs_order_out;
extern int g_dock_bounds_dirty;
extern int g_dock_rect_dirty;
extern int g_desired_dock_rect_x, g_desired_dock_rect_y, g_desired_dock_rect_w,
    g_desired_dock_rect_h;

extern int g_bounce_active;
extern char g_bounce_name[64];
extern char g_bounce_path[256];
extern uint64_t g_bounce_start_ms;
extern int g_bounce_offset_y;

extern dock_badge_entry_t g_badges[16];
extern int (*g_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize);

uint64_t dock_now_ms(void);
void dock_signal_event(uint32_t bits);
void dock_notify_sigchld_from_signal(void);
void dock_watch_running_tiles(void);

#include "DockLaunchGuard.h"
#include "DockProcessWatcher.h"
#include "DockEventLoop.h"
#include "DockLayout.h"
#include "DockRenderer.h"
#include "DockProcessTracker.h"
#include "DockWindowTracker.h"
#include "DockTooltip.h"
#include "DockContextMenu.h"
#include "DockStackPopover.h"
#include "DockIPCServer.h"
#include "DockInput.h"

#endif /* DOCK_INTERNAL_H */
