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
#include <stdbool.h>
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
#include <HarmonyShellUI/HarmonyShellUI.h>
#include "CoreServices/LaunchServices/LaunchServices.h"
#include "../SkyLightServer/CARenderProto.h"
#include "eden/HarmonyMetrics.h"
#include "eden/EdenDiag.h"
#include "DockAnim.h"
#include "DockDrag.h"
#include "DockIPC.h"
#include "DockLayoutMath.h"
#include "DockMinimizedMeta.h"
#include "DockOverlayBridge.h"
#include "DockPrefs.h"
#include "DockSessionPolicy.h"
#include "DockState.h"
#include "DockSurfaceDraw.h"
#include "DockTrash.h"
#include "DockLaunchGuard.h"
#include "DockProcessWatcher.h"
#include "DockEventLoop.h"

#define DOCK_MAX_TILE_WIDS 16
#define DOCK_MAX_STACK_ITEMS 32
#define DOCK_ICON_CACHE_SZ 32
#define DOCK_ICON_TEX_DIM 128
#define DOCK_MAX_BADGES 16

#define DOCK_TILE_BASE 44
#define TIP_MAX_W 280
#define TIP_MAX_H 32

#define CTX_MENU_W 232
#define CTX_ROW_H 26
#define CTX_PAD_Y 6
#define CTX_MAX_ITEMS 10
#define CTX_MAX_H 280

#define STACK_COLS 4
#define STACK_CELL_W 88
#define STACK_CELL_H 84
#define STACK_HEADER_H 34
#define STACK_PAD_X 14
#define STACK_PAD_Y 10
#define STACK_MAX_W (STACK_PAD_X * 2 + STACK_COLS * STACK_CELL_W)
#define STACK_MAX_H (STACK_HEADER_H + STACK_PAD_Y * 2 + 3 * STACK_CELL_H)

/* Unified tile representation for apps, recent apps, folders, files,
 * minimized windows, and Trash. No special-case enum values for Applications
 * or Downloads: both are standard DOCK_TILE_FOLDER entries. */
typedef struct dock_tile {
    int used;
    dock_tile_type_t type;
    dock_tile_section_t section;
    int is_pinned;
    int is_minimized;
    int is_running;
    uint32_t wid;
    uint32_t wids[DOCK_MAX_TILE_WIDS];
    int wid_count;
    pid_t pid;
    char name[64];
    char app_name[64];
    char win_title[CA_TITLE_MAX];
    char exec_name[64];
    char bundle_id[64];
    char app_path[256];
    char badge[DOCK_BADGE_MAX];
    int base_x;
    int local_x;
    int base_y;
    int local_y;
    int draw_size;
    float scale;
    int icon_src;
    uint8_t cr, cg, cb;
} dock_tile_t;

typedef struct dock_icon_entry {
    int used;
    char path[256];
    int source_kind;
    uint64_t last_use;
    uint32_t pixels[DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM]; /* premul BGRA */
} dock_icon_entry_t;

typedef struct dock_ctx_item {
    int action;
    int enabled;
    int is_sep;
    int checked;
    int has_submenu;
    char label[48];
    int y0, y1;
} dock_ctx_item_t;

enum {
    CTX_ACT_NONE = 0,
    CTX_ACT_OPEN_OR_SHOW = 1,
    CTX_ACT_KEEP_IN_DOCK = 2,
    CTX_ACT_REMOVE_FROM_DOCK = 3,
    CTX_ACT_QUIT = 4,
    CTX_ACT_OPEN_TRASH = 5,
    CTX_ACT_EMPTY_TRASH = 6,
    CTX_ACT_TOGGLE_AUTOHIDE = 7,
    CTX_ACT_TOGGLE_MAGNIFICATION = 8,
    CTX_ACT_POS_LEFT = 9,
    CTX_ACT_POS_BOTTOM = 10,
    CTX_ACT_POS_RIGHT = 11,
    CTX_ACT_TOGGLE_RECENTS = 12,
    CTX_ACT_SUBMENU_POSITION = 13
};

typedef struct dock_stack_item {
    char name[64];
    char bundle_id[64];
    char path[256];
    int is_dir;
    int is_app_bundle;
    int icon_src;
    uint8_t cr, cg, cb;
} dock_stack_item_t;

typedef struct dock_badge_entry {
    int used;
    char key[64];
    char badge[DOCK_BADGE_MAX];
} dock_badge_entry_t;

typedef struct dock_state {
    pthread_mutex_t lock;

    /* Display & geometry */
    int disp_w;
    int disp_h;
    double backing_scale;
    dock_orientation_t orientation;

    /* Preferences & persistent pins / recents */
    dock_prefs_t prefs;
    dock_autohide_state_t autohide;
    dock_divider_state_t divider;
    char pinned_paths[DOCK_MAX_PINNED][256];
    int pinned_count;
    char pinned_folders[DOCK_MAX_PINNED_OTHERS][256];
    char pinned_folder_labels[DOCK_MAX_PINNED_OTHERS][64];
    int pinned_folder_count;
    char recent_paths[DOCK_MAX_RECENTS][256];
    int recent_count;
    int prefs_loaded;

    /* Unified tile list */
    dock_tile_t tiles[DOCK_MAX_TILES];
    int tile_count;

    /* Axis-generic layout & applied window bounds */
    dock_layout_metrics_t metrics;
    dock_layout_rect_t pill_local;
    dock_layout_rect_t rest_pill_local;
    dock_layout_rect_t icon_input_rect_applied;
    int dock_bounds_dirty;
    int dock_rect_dirty;
    dock_layout_rect_t dock_rect_applied;
    dock_layout_rect_t desired_dock_rect;

    /* Single frame-time animation clock */
    dock_anim_state_t anim;

    /* Pointer & input state (SkyLightServer cursor is the sole coordinate source) */
    int cur_x, cur_y;
    int pointer_dirty;
    uint64_t next_frame_tick_ns;
    uint32_t prev_btn;
    uint64_t btn_senders[4];
    uint32_t btn_masks[4];
    int btn_sender_count;
    int ctrl_left, ctrl_right;
    int hover_active;
    int hover_local_axis;
    int hover_idx;
    int press_idx;
    dock_press_state_t press_state;

    /* Drag-and-drop (single owner, stepped by main 60 Hz frame clock) & Trash */
    dock_drag_state_t drag;
    HSUISurfaceWindow *drag_win;
    mach_port_t drag_port;
    char trash_dir[PATH_MAX];
    int trash_item_count;
    int trash_watch_fd;
    dispatch_source_t trash_watch_src;

    /* Empty Trash confirmation dialog */
    HSUISurfaceWindow *confirm_win;
    int confirm_open;
    int confirm_x, confirm_y, confirm_w, confirm_h;
    int confirm_hover_btn;

    /* Theme state */
    HSUITheme theme;
    HSUIThemeObserver *theme_observer;
    HSUITheme pending_observer_theme;
    int has_pending_observer_theme;
    uint32_t theme_gen;
    int dark_mode;
    char theme_id[CUI_HARMONY_THEME_ID_MAX];
    uint32_t harmony_accent;
    uint32_t harmony_blur;

    /* SkyLight / Mach connections */
    mach_port_t carender;
    CGSConnectionID cid;

    /* Surface windows & dirty-rect render tracking */
    HSUISurfaceWindow *pill_win;
    int pill_x, pill_y, pill_w, pill_h;
    double pill_scale_applied;
    uint32_t pill_theme_gen;
    dock_orientation_t pill_orient_applied;

    /* Cached per-icon reflection strips (rebuilt only when icon/size/theme changes). */
    struct {
        uint64_t key;
        int w_px;
        int h_px;
        uint32_t *pixels;
    } refl_cache[DOCK_MAX_TILES];

    HSUISurfaceWindow *icon_win;
    CGSWindowID wid;
    uint64_t last_icon_hash;
    int last_icon_tile_count;
    uint64_t last_tile_hashes[DOCK_MAX_TILES];
    dock_layout_rect_t last_tile_rects[DOCK_MAX_TILES];
    dock_layout_rect_t pending_flush_rect;
    int pending_flush_partial;

    /* Tooltip surface */
    HSUISurfaceWindow *tip_win;
    int tip_visible;
    int tip_x, tip_y, tip_w, tip_h;
    uint32_t tip_theme_gen;
    char tip_text_applied[128];
    int tip_render_w, tip_render_h;
    double tip_render_scale;

    /* Context menu surface */
    HSUISurfaceWindow *ctx_win;
    int ctx_open;
    int ctx_needs_order_out;
    uint64_t ctx_open_gen;
    int ctx_x, ctx_y, ctx_w, ctx_h;
    int ctx_tile_idx;
    dock_tile_t ctx_target;
    dock_ctx_item_t ctx_items[CTX_MAX_ITEMS];
    int ctx_item_count;
    int ctx_hover_row;
    HSUIPopoverItem ctx_hsui_items[CTX_MAX_ITEMS];
    HSUILayoutResult ctx_layout;
    HSUIControlsState ctx_state;

    /* Context submenu surface (e.g. "Position on Screen" -> Left/Bottom/Right) */
    HSUISurfaceWindow *sub_win;
    int sub_open;
    int sub_x, sub_y, sub_w, sub_h;
    dock_ctx_item_t sub_items[4];
    int sub_item_count;
    int sub_hover_row;
    HSUIPopoverItem sub_hsui_items[4];
    HSUILayoutResult sub_layout;
    HSUIControlsState sub_state;

    /* Generic folder stack popover surface */
    HSUISurfaceWindow *stack_win;
    int stack_open;
    uint64_t stack_open_gen;
    char stack_title[64];
    char stack_folder_path[256];
    int stack_x, stack_y, stack_w, stack_h;
    dock_stack_item_t stack_items[DOCK_MAX_STACK_ITEMS];
    int stack_item_count;
    int stack_hover_idx;

    /* Window & session tracking */
    int screen_locked;
    uint32_t last_focused_wid;
    ca_msg_win_list_rep_t last_win_list;
    int has_last_win_list;
    dock_min_cache_entry_t min_cache[DOCK_MAX_MINIMIZED_CACHE];
    int min_cache_count;

    /* Pending overlay dismissal from notify queue */
    uint64_t pending_dismiss_ctx_gen;
    uint64_t pending_dismiss_stack_gen;
    int pending_dismiss_tip;
    int pending_dismiss_confirm;
    int pending_dismiss_drag;

    /* Event loop, process watcher, overlay bridge, and IPC badges */
    dock_event_loop_t event_loop;
    dock_proc_watcher_t *proc_watcher;
    dock_overlay_bridge_t *overlay_bridge;
    dispatch_queue_t notify_q;
    CFRunLoopRef main_rl;
    CFRunLoopSourceRef wake_source;
    int sig_pipe[2];
    dock_badge_entry_t badges[DOCK_MAX_BADGES];

    /* Icon cache (protected by icon_cache_lock) */
    pthread_mutex_t icon_cache_lock;
    dock_icon_entry_t icon_cache[DOCK_ICON_CACHE_SZ];
    uint64_t icon_clock;

    /* Dynamic proc_pidpath symbol */
    int (*proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize);
} dock_state_t;

/* Async-signal-safe flags (only touched by POSIX signal handlers and main loop). */
extern volatile sig_atomic_t g_dock_stop;
extern volatile sig_atomic_t g_dock_child_exited;
extern volatile sig_atomic_t g_dock_child_reap_seq;

uint64_t dock_now_ms(void);
void dock_signal_event(dock_state_t *dock, uint32_t bits);
void dock_schedule_retry(dock_state_t *dock, uint32_t dirty_bit);
void dock_clear_retry(dock_state_t *dock, uint32_t dirty_bit);
void dock_sync_hover_watchdog(dock_state_t *dock, int hover_active, int ctx_open, int stack_open,
                              int screen_locked);
void dock_disarm_hover_watchdog(dock_state_t *dock);
int dock_apply_win_list_query(dock_state_t *dock, int query_ok,
                              const ca_msg_win_list_rep_t *fresh_wl,
                              int preserve_with_cache_on_fail, int is_startup, int *out_rebuilt);
void dock_notify_sigchld_from_signal(void);
void dock_watch_running_tiles(dock_state_t *dock);
void dock_overlay_open_async(dock_state_t *dock, dock_overlay_kind_t kind, CGRect screen_rect_pt,
                             uint32_t window_id, uint64_t tag);
void dock_overlay_close_async(dock_state_t *dock, dock_overlay_kind_t kind, uint64_t tag);
void dock_overlay_escape_async(dock_state_t *dock);

#include "DockLayout.h"
#include "DockRenderer.h"
#include "DockProcessTracker.h"
#include "DockWindowTracker.h"
#include "DockTooltip.h"
#include "DockContextMenu.h"
#include "DockStackPopover.h"
#include "DockDragDrop.h"
#include "DockIPCServer.h"
#include "DockInput.h"

#endif /* DOCK_INTERNAL_H */
