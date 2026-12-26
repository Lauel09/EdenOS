/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/Dock/main.m -- macOS-Grade EdenOS /System/Library/CoreServices/Dock.app
 *
 * Built directly on Foundation + CoreFoundation + CoreGraphics + CoreText +
 * CoreUI + SkyLight (P7-VF1 backdrop materials & specular rims) + IOSurface +
 * LaunchServices (LSCopyIconForBundleURLWithInfo) + IOKit HID.
 *
 * Features (P7-T8, P7-T19, P7-VF6b):
 *  - Real SkyLight frosted glass backdrop materials (SLBackdropMaterialDock,
 *    SLBackdropMaterialMenu, SLBackdropMaterialPopover) with AA SDF rounded
 *    corners, 1px specular rims, and two-layer compositor shadows, synced live
 *    with SkyLight Harmony preferences + org.edenos.harmony.themeChanged.
 *  - High-resolution bundle icons (Assets.car / .icns) + macOS rounded-squircle
 *    icons with vertical lighting gradients, inner top specular highlight,
 *    soft drop shadows, and CoreUI vector system symbols (P7-VF3).
 *  - Crisp Retina CoreText typography (Inter) with ellipsis truncation in
 *    floating frosted tooltips, right-click context menus, and stack popovers.
 *  - Smooth parabolic hover magnification, translucent 1px vertical separators,
 *    4px glowing running-app indicator dots, launch bounce, and pin persistence.
 *  - Preserves /Applications/Alacritty.app first-tile pin, /tmp/dock.ready
 *    telemetry contract, and com.apple.dock.server Mach IPC (DockIPC.h).
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>

#include "DockInternal.h"

double g_backing_scale = 1.0;

pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
dock_tile_t g_tiles[DOCK_MAX_TILES];
int g_tile_count = 0;
volatile sig_atomic_t g_stop = 0;
volatile sig_atomic_t g_child_exited = 0;

/* Pinned app paths (loaded from / persisted to ~/Library/Preferences/com.apple.dock.plist) */
char g_pinned_paths[DOCK_MAX_PINNED][256];
int g_pinned_count = 0;
int g_prefs_loaded = 0;

/* Rasterized LaunchServices icon cache */
dock_icon_entry_t g_icon_cache[DOCK_ICON_CACHE_SZ];
uint64_t g_icon_clock = 0;

mach_port_t g_carender = MACH_PORT_NULL;
CGSConnectionID g_cid = 0;

/* Live HarmonyShellUI theme state */
HSUITheme g_theme;
HSUIThemeObserver *g_theme_observer = NULL;
HSUITheme g_pending_observer_theme;
int g_has_pending_observer_theme = 0;
uint32_t g_theme_gen = 0;

/* Frosted Dock Pill backdrop window (HM_WIN_LEVEL_DOCK, HarmonyShellUI chrome) */
HSUISurfaceWindow *g_pill_win = NULL;
int g_pill_x = -1, g_pill_y = -1, g_pill_w = -1, g_pill_h = -1;
double g_pill_scale_applied = 0.0;
uint32_t g_pill_theme_gen = 0;

/* Dock Icon/Separator/Dot transparent overlay window (HM_WIN_LEVEL_DOCK + 1) */
HSUISurfaceWindow *g_icon_win = NULL;
CGSWindowID g_wid = 0;
dock_layout_metrics_t g_layout_metrics;
dock_layout_rect_t g_pill_local_rect = {0, 0, 0, 0};
dock_layout_rect_t g_rest_pill_local_rect = {0, 0, 0, 0};
dock_layout_rect_t g_icon_input_rect_applied = {-1, -1, -1, -1};

/* Dynamic logical-pt -> pixel Dock geometry (HarmonyMetrics.h, P1-LIVE-4) */
int g_tile_base_px = DOCK_TILE_BASE;
int g_tile_gap_px = DOCK_TILE_GAP;
int g_sep_gap_px = 14;
int g_pad_x_px = DOCK_PAD_X;
int g_pill_h_px = DOCK_PILL_H;
int g_pill_y_local = DOCK_PILL_Y;
float g_mag_radius_px = DOCK_MAG_RADIUS;
int g_dock_rect_x = -1, g_dock_rect_y = -1, g_dock_rect_w = -1, g_dock_rect_h = -1;

/* Floating Tooltip window (HM_WIN_LEVEL_DOCK + 2, HarmonyShellUI chrome) */
HSUISurfaceWindow *g_tip_win = NULL;
int g_tip_visible = 0;
int g_tip_x = -1, g_tip_y = -1, g_tip_w = -1, g_tip_h = -1;
uint32_t g_tip_theme_gen = 0;
char g_tip_text_applied[128] = "";
int g_tip_render_w = -1, g_tip_render_h = -1;
double g_tip_render_scale = 0.0;
int g_hover_render_pending = 0;
int g_hover_render_urgent = 0;
uint64_t g_last_hover_render_ms = 0;
uint64_t g_last_rendered_layout_hash = 0;

/* Floating Context Menu window (HM_WIN_LEVEL_POPUP_MENU, HarmonyShellUI chrome) */
HSUISurfaceWindow *g_ctx_win = NULL;
int g_ctx_open = 0;
uint64_t g_ctx_open_gen = 0;
int g_ctx_x = 0, g_ctx_y = 0, g_ctx_w = CTX_MENU_W, g_ctx_h = 128;
int g_ctx_tile_idx = -1;
dock_tile_t g_ctx_target;
dock_ctx_item_t g_ctx_items[CTX_MAX_ITEMS];
int g_ctx_item_count = 0;
int g_ctx_hover_row = -1;
HSUIPopoverItem g_ctx_hsui_items[CTX_MAX_ITEMS];
HSUILayoutResult g_ctx_layout;
HSUIControlsState g_ctx_state;

/* Floating Stack Popup window (HM_WIN_LEVEL_POPUP_MENU, HarmonyShellUI chrome) */
HSUISurfaceWindow *g_stack_win = NULL;
int g_stack_open = 0;
uint64_t g_stack_open_gen = 0;
dock_tile_kind_t g_stack_kind = DOCK_TILE_STACK_APPS;
int g_stack_x = 0, g_stack_y = 0, g_stack_w = STACK_MAX_W, g_stack_h = STACK_MAX_H;
dock_stack_app_t g_stack_apps[DOCK_MAX_STACK_APPS];
int g_stack_app_count = 0;
int g_stack_hover_idx = -1;

int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
int g_dock_x = 0, g_dock_y = 0, g_dock_w = 0, g_dock_h = DOCK_HEIGHT;
int g_cur_x = 0, g_cur_y = 0;
uint64_t g_last_hid_move_ms = 0;
uint64_t g_last_abs_hid_ms = 0;
uint32_t g_prev_btn = 0;
uint64_t g_btn_senders[4];
uint32_t g_btn_masks[4];
int g_btn_sender_count = 0;
int g_ctrl_left = 0, g_ctrl_right = 0;

int g_hover_idx = -1;
int g_hover_active = 0;
int g_hover_local_x = -1;
int g_press_idx = -1;
int g_dark_mode = 0;
uint32_t g_harmony_family = CUIHarmonyThemeFamilyModern;
uint32_t g_harmony_accent = CUIHarmonyAccentTeal;
uint32_t g_harmony_blur = 0;

int g_screen_locked = 0;
ca_msg_win_list_rep_t g_last_win_list;
int g_has_last_win_list = 0;
int g_ctx_needs_order_out = 0;
int g_dock_bounds_dirty = 0;
int g_dock_rect_dirty = 0;
int g_desired_dock_rect_x = 0, g_desired_dock_rect_y = 0, g_desired_dock_rect_w = 0,
    g_desired_dock_rect_h = 0;

/* Event-driven main loop + kqueue process watcher state */
static dock_event_loop_t g_event_loop;
static dock_proc_watcher_t *g_proc_watcher = NULL;
static CFRunLoopRef g_main_rl = NULL;
static CFRunLoopSourceRef g_wake_source = NULL;
static int g_sig_pipe[2] = {-1, -1};
static CFFileDescriptorRef g_sig_cfd = NULL;
static dispatch_queue_t g_notify_q = NULL;
static int g_tok_winlist = NOTIFY_TOKEN_INVALID;
static int g_tok_menubar = NOTIFY_TOKEN_INVALID;
static int g_tok_display = NOTIFY_TOKEN_INVALID;
static int g_tok_theme = NOTIFY_TOKEN_INVALID;
static int g_tok_restart = NOTIFY_TOKEN_INVALID;
static dock_overlay_bridge_t *g_overlay_bridge = NULL;
static uint64_t g_pending_dismiss_ctx_gen = 0;
static uint64_t g_pending_dismiss_stack_gen = 0;
static int g_pending_dismiss_tip = 0;

/* Launch bounce animation state */
int g_bounce_active = 0;
char g_bounce_name[64];
char g_bounce_path[256];
uint64_t g_bounce_start_ms = 0;
int g_bounce_offset_y = 0;

/* Persistent badge table keyed by bundle_id / app_name */
dock_badge_entry_t g_badges[16];

int (*g_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize) = NULL;
volatile sig_atomic_t g_child_reap_seq = 0;

static void on_sig(int sig) {
    int saved_errno = errno;
    (void)sig;
    g_stop = 1;
    if (g_sig_pipe[1] >= 0) {
        char b = 'S';
        ssize_t unused = write(g_sig_pipe[1], &b, 1);
        (void)unused;
    }
    errno = saved_errno;
}

void dock_notify_sigchld_from_signal(void) {
    dock_event_loop_mark(&g_event_loop, DOCK_DIRTY_SIGCHLD);
    if (g_sig_pipe[1] >= 0) {
        char b = 'C';
        ssize_t unused = write(g_sig_pipe[1], &b, 1);
        (void)unused;
    }
}

void dock_signal_event(uint32_t bits) {
    if (bits != 0)
        dock_event_loop_mark(&g_event_loop, bits);
    CFRunLoopSourceRef src = g_wake_source;
    CFRunLoopRef rl = g_main_rl;
    if (src != NULL)
        CFRunLoopSourceSignal(src);
    if (rl != NULL)
        CFRunLoopWakeUp(rl);
}

void dock_schedule_retry(uint32_t dirty_bit) {
    dock_event_loop_schedule_retry(&g_event_loop, dirty_bit, dock_now_ms());
    dock_signal_event(0u);
}

void dock_clear_retry(uint32_t dirty_bit) {
    dock_event_loop_clear_retry(&g_event_loop, dirty_bit);
}

void dock_sync_hover_watchdog(int hover_active, int ctx_open, int stack_open, int screen_locked) {
    int was_armed = dock_event_loop_hover_watchdog_armed(&g_event_loop);
    dock_hover_sync_watchdog(&g_event_loop, hover_active, ctx_open, stack_open, screen_locked,
                             dock_now_ms());
    if (!was_armed && dock_event_loop_hover_watchdog_armed(&g_event_loop))
        dock_signal_event(0u);
}

void dock_disarm_hover_watchdog(void) {
    dock_event_loop_disarm_hover_watchdog(&g_event_loop);
}

int dock_apply_win_list_query(int query_ok, const ca_msg_win_list_rep_t *fresh_wl,
                              int preserve_with_cache_on_fail, int is_startup, int *out_rebuilt) {
    ca_msg_win_list_rep_t rebuild_wl;
    memset(&rebuild_wl, 0, sizeof(rebuild_wl));
    dock_wl_refresh_plan_t plan;

    pthread_mutex_lock(&g_lock);
    plan = dock_wl_cache_apply(NULL, 0ULL, query_ok, fresh_wl, &g_last_win_list,
                               &g_has_last_win_list, sizeof(g_last_win_list),
                               preserve_with_cache_on_fail, is_startup, &rebuild_wl);
    if (plan.rebuild_mode != DOCK_WL_REBUILD_NONE)
        dock_rebuild_tiles_locked(&rebuild_wl);
    pthread_mutex_unlock(&g_lock);

    if (plan.clear_retry)
        dock_clear_retry(DOCK_DIRTY_WIN_LIST);
    if (plan.schedule_retry)
        dock_schedule_retry(DOCK_DIRTY_WIN_LIST);
    if (out_rebuilt)
        *out_rebuilt = (plan.rebuild_mode != DOCK_WL_REBUILD_NONE) ? 1 : 0;
    return query_ok ? 0 : -1;
}

static void dock_wake_source_perform(void *info) {
    (void)info;
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void dock_sig_pipe_cb(CFFileDescriptorRef f, CFOptionFlags callBackTypes, void *info) {
    (void)callBackTypes;
    (void)info;
    int fd = CFFileDescriptorGetNativeDescriptor(f);
    char buf[64];
    while (fd >= 0 && read(fd, buf, sizeof(buf)) > 0) {
    }
    CFFileDescriptorEnableCallBacks(f, kCFFileDescriptorReadCallBack);
    CFRunLoopStop(CFRunLoopGetCurrent());
}

void dock_watch_running_tiles(void) {
    if (!g_proc_watcher)
        return;
    pid_t pids[DOCK_MAX_TILES];
    int n = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_tile_count && n < DOCK_MAX_TILES; i++) {
        if (g_tiles[i].is_running && g_tiles[i].pid > 1)
            pids[n++] = g_tiles[i].pid;
    }
    pthread_mutex_unlock(&g_lock);
    dock_proc_watcher_sync_pids(g_proc_watcher, pids, n);
}

static void dock_on_proc_exit(pid_t pid, void *ctx) {
    (void)ctx;
    dock_note_app_pid_exit(pid);
    dock_signal_event(DOCK_DIRTY_PROC_EXIT);
}

static void dock_on_overlay_dismiss(dock_overlay_kind_t kind, HSUIOverlayDismissReason reason,
                                    uint64_t tag, void *ctx) {
    (void)ctx;
    if (reason == HSUI_OVERLAY_DISMISS_MANUAL || reason == HSUI_OVERLAY_DISMISS_SHUTDOWN)
        return;
    pthread_mutex_lock(&g_lock);
    if (kind == DOCK_OVERLAY_CTX)
        g_pending_dismiss_ctx_gen = (tag != 0u) ? tag : g_ctx_open_gen;
    else if (kind == DOCK_OVERLAY_STACK)
        g_pending_dismiss_stack_gen = (tag != 0u) ? tag : g_stack_open_gen;
    pthread_mutex_unlock(&g_lock);
    dock_signal_event(DOCK_DIRTY_OVERLAY_DISMISS);
}

static void dock_on_lock_state_changed(bool locked, void *ctx) {
    (void)ctx;
    int need_signal = 0;
    pthread_mutex_lock(&g_lock);
    g_screen_locked = locked ? 1 : 0;
    if (locked) {
        if (g_ctx_open) {
            g_pending_dismiss_ctx_gen = g_ctx_open_gen;
            need_signal = 1;
        }
        if (g_stack_open) {
            g_pending_dismiss_stack_gen = g_stack_open_gen;
            need_signal = 1;
        }
        if (g_tip_visible) {
            g_pending_dismiss_tip = 1;
            need_signal = 1;
        }
        dock_hover_state_t hst = {
            .hover_active = g_hover_active,
            .hover_local_x = g_hover_local_x,
            .hover_idx = g_hover_idx,
            .press_idx = g_press_idx,
            .hover_render_pending = g_hover_render_pending,
            .hover_render_urgent = g_hover_render_urgent,
        };
        int cleared = 0;
        (void)dock_lock_guard_pointer(NULL, 1, &hst, &cleared);
        g_hover_active = hst.hover_active;
        g_hover_local_x = hst.hover_local_x;
        g_hover_idx = hst.hover_idx;
        g_press_idx = hst.press_idx;
        g_hover_render_pending = hst.hover_render_pending;
        g_hover_render_urgent = hst.hover_render_urgent;
        if (cleared)
            need_signal = 1;
        if (g_bounce_active) {
            g_bounce_active = 0;
            g_bounce_offset_y = 0;
            need_signal = 1;
        }
        g_prev_btn = 0;
        g_btn_sender_count = 0;
        g_ctrl_left = 0;
        g_ctrl_right = 0;
    }
    pthread_mutex_unlock(&g_lock);
    if (locked) {
        dock_disarm_hover_watchdog();
        if (need_signal)
            dock_signal_event(DOCK_DIRTY_OVERLAY_DISMISS | DOCK_DIRTY_RENDER);
    }
}

void dock_overlay_open_async(dock_overlay_kind_t kind, CGRect screen_rect_pt, uint32_t window_id,
                             uint64_t tag) {
    if (!g_notify_q)
        return;
    dispatch_async(g_notify_q, ^{
        if (!g_overlay_bridge)
            return;
        if (!dock_overlay_bridge_open(g_overlay_bridge, kind, screen_rect_pt, window_id, tag)) {
            dock_on_overlay_dismiss(kind, HSUI_OVERLAY_DISMISS_LOCKED, tag, NULL);
        }
    });
}

void dock_overlay_close_async(dock_overlay_kind_t kind, uint64_t tag) {
    if (!g_notify_q)
        return;
    dispatch_async(g_notify_q, ^{
        if (!g_overlay_bridge)
            return;
        (void)dock_overlay_bridge_close(g_overlay_bridge, kind, tag);
    });
}

void dock_overlay_escape_async(void) {
    if (!g_notify_q) {
        dock_close_ctx();
        dock_close_stack();
        return;
    }
    dispatch_async(g_notify_q, ^{
        if (!g_overlay_bridge)
            return;
        (void)dock_overlay_bridge_escape(g_overlay_bridge);
    });
}

uint64_t dock_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000LL);
}

static int g_lock_fd = -1;

/* Prevent duplicate Dock instances (e.g., if loginwindow spawns Dock while
 * another Dock instance is already running) from overlapping windows or
 * clobbering /tmp/dock.ready. */
static int dock_acquire_single_instance_lock(void) {
    /* O_CLOEXEC + FD_CLOEXEC ensure apps spawned by Dock never inherit the
     * lock fd and block Dock from respawning after a SkyLightServer restart. */
    int fd = open("/tmp/dock.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (fd >= 0) {
        (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            g_lock_fd = fd;
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "%d\n", (int)getpid());
            (void)ftruncate(fd, 0);
            (void)lseek(fd, 0, SEEK_SET);
            if (n > 0)
                (void)write(fd, buf, (size_t)n);
            return 1;
        }
        int err = errno;
        close(fd);
        if (err == EWOULDBLOCK || err == EAGAIN)
            return 0;
    }

    /* Fallback if flock() is unsupported: check sysctl for an already-running Dock */
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) == 0 && sz > 0) {
        sz += sizeof(struct kinfo_proc) * 4;
        struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
        if (procs) {
            if (sysctl(mib, 3, procs, &sz, NULL, 0) == 0) {
                int count = (int)(sz / sizeof(struct kinfo_proc));
                pid_t my_pid = getpid();
                for (int i = 0; i < count; i++) {
                    pid_t p = procs[i].kp_proc.p_pid;
                    if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
                        continue;
                    if (strcmp(procs[i].kp_proc.p_comm, "Dock") == 0) {
                        free(procs);
                        return 0;
                    }
                }
            }
            free(procs);
        }
    }
    return 1;
}

static void dock_relookup_carender(void) {
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) == KERN_SUCCESS &&
        fresh != MACH_PORT_NULL) {
        if (g_carender != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), g_carender);
        g_carender = fresh;
    }
}

static int dock_query_display_geometry(int *out_w, int *out_h, double *out_scale, int timeout_ms) {
    if (g_carender == MACH_PORT_NULL)
        dock_relookup_carender();
    if (g_carender == MACH_PORT_NULL)
        return -1;

    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;

    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;

    kern_return_t kr =
        mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, (mach_msg_timeout_t)timeout_ms, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);

    if (kr != KERN_SUCCESS) {
        if (kr != MACH_RCV_TIMED_OUT && kr != MACH_SEND_TIMED_OUT)
            dock_relookup_carender();
        return -1;
    }
    if (u.rep.status != 0 || u.rep.disp_width == 0 || u.rep.disp_height == 0)
        return -1;

    int w = (int)u.rep.disp_width;
    int h = (int)u.rep.disp_height;
    double sc = 1.0;
    if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &sc) == kSLSErrorSuccess && sc >= 1.0)
        sc = hm_clamp_scale(sc);
    else
        sc = hm_default_scale_for_pixels(w, h);

    if (out_w)
        *out_w = w;
    if (out_h)
        *out_h = h;
    if (out_scale)
        *out_scale = sc;
    return 0;
}

static int dock_wait_for_display_ready(int max_wait_ms, int poll_ms) {
    uint64_t start_ms = dock_now_ms();
    int attempts = 0;

    while (!g_stop) {
        if ((int)(dock_now_ms() - start_ms) >= max_wait_ms)
            break;

        if (g_carender == MACH_PORT_NULL)
            dock_relookup_carender();
        if (g_carender == MACH_PORT_NULL) {
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        union {
            ca_msg_desktop_ctrl_req_t req;
            ca_msg_desktop_ctrl_rep_t rep;
            uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
        } u;
        memset(&u, 0, sizeof(u));
        u.req.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        u.req.header.msgh_size = sizeof(u.req);
        u.req.header.msgh_remote_port = g_carender;
        u.req.header.msgh_local_port = reply;
        u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
        u.req.action = CA_DESKTOP_ACT_QUERY;

        attempts++;
        kern_return_t skr = mach_msg(&u.req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                     sizeof(u.req), 0, MACH_PORT_NULL, 500, MACH_PORT_NULL);
        if (skr != KERN_SUCCESS) {
            mach_port_destroy(mach_task_self(), reply);
            if (skr != MACH_SEND_TIMED_OUT)
                dock_relookup_carender();
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        /* Keep this single reply port alive across poll_ms slices while SkyLightServer
         * initializes or renders a slow TCG frame, avoiding queued stale requests and
         * MACH_SEND_INVALID_DEST bounces. Re-lookup only if g_carender becomes a dead name. */
        int got_reply = 0;
        while (!g_stop) {
            uint64_t now = dock_now_ms();
            if ((int)(now - start_ms) >= max_wait_ms)
                break;
            mach_port_type_t ptype = 0;
            if (mach_port_type(mach_task_self(), g_carender, &ptype) != KERN_SUCCESS ||
                (ptype & MACH_PORT_TYPE_DEAD_NAME) != 0) {
                dock_relookup_carender();
                break;
            }

            memset(&u, 0, sizeof(u));
            kern_return_t rkr =
                mach_msg(&u.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(u), reply,
                         (mach_msg_timeout_t)poll_ms, MACH_PORT_NULL);
            if (rkr == MACH_RCV_TIMED_OUT)
                continue;
            if (rkr == KERN_SUCCESS)
                got_reply = 1;
            break;
        }
        mach_port_destroy(mach_task_self(), reply);

        if (got_reply && u.rep.status == 0 && u.rep.disp_width > 0 && u.rep.disp_height > 0) {
            g_disp_w = (int)u.rep.disp_width;
            g_disp_h = (int)u.rep.disp_height;
            double sc = 1.0;
            if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &sc) == kSLSErrorSuccess &&
                sc >= 1.0)
                g_backing_scale = hm_clamp_scale(sc);
            else
                g_backing_scale = hm_default_scale_for_pixels(g_disp_w, g_disp_h);
            uint64_t waited = dock_now_ms() - start_ms;
            if (attempts > 1 || waited >= (uint64_t)poll_ms) {
                fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (waited %llums)\n", g_disp_w,
                        g_disp_h, g_backing_scale, (unsigned long long)waited);
            }
            return 0;
        }

        if (!got_reply)
            dock_relookup_carender();
        if ((int)(dock_now_ms() - start_ms) < max_wait_ms)
            usleep((useconds_t)poll_ms * 1000u);
    }

    g_backing_scale = hm_default_scale_for_pixels(g_disp_w, g_disp_h);
    fprintf(stderr,
            "DOCK: display geometry wait timed out after %llums; using fallback %dx%d scale=%.1f\n",
            (unsigned long long)(dock_now_ms() - start_ms), g_disp_w, g_disp_h, g_backing_scale);
    return -1;
}

static void dock_handle_display_change(int new_w, int new_h, double new_scale) {
    if (new_w <= 0 || new_h <= 0)
        return;
    new_scale = hm_clamp_scale(new_scale);
    int scale_changed = 0;
    HSUISurfaceWindow *tip_out = NULL;
    HSUISurfaceWindow *ctx_out = NULL;
    HSUISurfaceWindow *stack_out = NULL;
    uint64_t ctx_gen = 0, stack_gen = 0;

    pthread_mutex_lock(&g_lock);
    scale_changed = (fabs(new_scale - g_backing_scale) > 0.01);
    g_disp_w = new_w;
    g_disp_h = new_h;
    g_backing_scale = new_scale;

    if (scale_changed) {
        g_pill_scale_applied = 0.0;
        g_pill_theme_gen = 0;
        g_tip_theme_gen = 0;
    }
    g_icon_input_rect_applied.w = -1;

    /* Dismiss any open tooltip, context menu, or stack popover so stale coordinates never linger */
    if (g_tip_visible && g_tip_win != NULL) {
        g_tip_visible = 0;
        tip_out = g_tip_win;
    }
    g_tip_x = g_tip_y = g_tip_w = g_tip_h = -1;
    g_tip_text_applied[0] = '\0';
    g_tip_render_w = g_tip_render_h = -1;
    if (g_ctx_open) {
        g_ctx_open = 0;
        ctx_gen = g_ctx_open_gen;
        g_ctx_tile_idx = -1;
        g_ctx_hover_row = -1;
        ctx_out = g_ctx_win;
    }
    if (g_stack_open) {
        g_stack_open = 0;
        stack_gen = g_stack_open_gen;
        g_stack_hover_idx = -1;
        stack_out = g_stack_win;
    }
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    g_press_idx = -1;

    dock_update_metrics_locked();
    int dx = g_dock_x, dy = g_dock_y, dw = g_dock_w, dh = g_dock_h;
    pthread_mutex_unlock(&g_lock);
    dock_disarm_hover_watchdog();

    if (tip_out != NULL)
        (void)HSUISurfaceWindowHide(tip_out);
    if (ctx_out != NULL) {
        (void)HSUISurfaceWindowHide(ctx_out);
        dock_overlay_close_async(DOCK_OVERLAY_CTX, ctx_gen);
    }
    if (stack_out != NULL) {
        (void)HSUISurfaceWindowHide(stack_out);
        dock_overlay_close_async(DOCK_OVERLAY_STACK, stack_gen);
    }

    dock_render();
    fprintf(stderr, "DOCK: display geometry updated %dx%d scale=%.1f rect=(%d,%d %dx%d)\n", new_w,
            new_h, new_scale, dx, dy, dw, dh);
}

typedef struct dock_ev_ctx {
    uint32_t last_wl_hash;
    int have_wl_hash;
    int force_next_render;
} dock_ev_ctx_t;

static void dock_ev_on_restart(void *vctx) {
    (void)vctx;
    fprintf(stderr, "DOCK: SkyLightServer restarted; exiting for clean reconnect\n");
    g_stop = 1;
}

static int dock_ev_on_sigchld(void *vctx) {
    (void)vctx;
    return dock_reap_children();
}

static void dock_refresh_windows_and_tiles(dock_ev_ctx_t *ectx, int force_render) {
    ca_msg_win_list_rep_t cur;
    memset(&cur, 0, sizeof(cur));
    int wl_ok = (dock_sls_win_list(&cur) == 0);
    if (!wl_ok) {
        if (force_render)
            ectx->force_next_render = 1;
        dock_schedule_retry(DOCK_DIRTY_WIN_LIST);
        return;
    }

    int effective_force = force_render || ectx->force_next_render;
    ectx->force_next_render = 0;
    dock_clear_retry(DOCK_DIRTY_WIN_LIST);

    uint32_t cur_hash = hash_win_list(&cur);
    int need_render = 0;
    int ctx_open = 0, stack_open = 0;
    pthread_mutex_lock(&g_lock);
    g_last_win_list = cur;
    g_has_last_win_list = 1;
    dock_rebuild_tiles_locked(&cur);
    dock_compute_layout_locked();
    uint64_t lh = dock_layout_hash_locked();
    if (effective_force || !ectx->have_wl_hash || cur_hash != ectx->last_wl_hash ||
        lh != g_last_rendered_layout_hash) {
        need_render = 1;
    }
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    pthread_mutex_unlock(&g_lock);

    ectx->last_wl_hash = cur_hash;
    ectx->have_wl_hash = 1;
    dock_watch_running_tiles();

    if (need_render) {
        dock_render();
        if (ctx_open)
            dock_render_ctx();
        if (stack_open)
            dock_render_stack();
    }
}

static void dock_ev_on_proc_exit(void *vctx) {
    /* dock_event_loop_dispatch runs on_window_list_changed right after on_proc_exit,
     * so request one forced render there instead of querying SkyLight twice. */
    dock_ev_ctx_t *ectx = (dock_ev_ctx_t *)vctx;
    if (ectx)
        ectx->force_next_render = 1;
}

static void dock_ev_on_win_list(void *vctx) {
    dock_refresh_windows_and_tiles((dock_ev_ctx_t *)vctx, 0);
}

static void dock_ev_on_display(void *vctx) {
    (void)vctx;
    int live_w = 0, live_h = 0;
    double live_sc = g_backing_scale;
    if (dock_query_display_geometry(&live_w, &live_h, &live_sc, 2000) != 0) {
        dock_schedule_retry(DOCK_DIRTY_DISPLAY);
        return;
    }
    dock_clear_retry(DOCK_DIRTY_DISPLAY);
    if (live_w != g_disp_w || live_h != g_disp_h || fabs(live_sc - g_backing_scale) > 0.01) {
        dock_handle_display_change(live_w, live_h, live_sc);
    }
}

static void dock_ev_on_hover_watchdog(void *vctx) {
    (void)vctx;
    int should_check = 0;
    pthread_mutex_lock(&g_lock);
    should_check = (g_hover_active && !g_ctx_open && !g_stack_open && !g_screen_locked);
    pthread_mutex_unlock(&g_lock);
    if (!should_check) {
        dock_disarm_hover_watchdog();
        return;
    }

    int qx = 0, qy = 0;
    int q_ok = (dock_query_cursor(&qx, &qy) == 0);

    int cleared = 0;
    int rearm = 0;
    pthread_mutex_lock(&g_lock);
    int in_band = q_ok ? dock_in_band_locked(qx, qy) : 0;
    dock_hover_state_t hst = {
        .hover_active = g_hover_active,
        .hover_local_x = g_hover_local_x,
        .hover_idx = g_hover_idx,
        .press_idx = g_press_idx,
        .hover_render_pending = g_hover_render_pending,
        .hover_render_urgent = g_hover_render_urgent,
    };
    cleared = dock_hover_watchdog_handle(NULL, &hst, g_ctx_open, g_stack_open, g_screen_locked,
                                         q_ok, in_band, 0ULL);
    g_hover_active = hst.hover_active;
    g_hover_local_x = hst.hover_local_x;
    g_hover_idx = hst.hover_idx;
    g_press_idx = hst.press_idx;
    g_hover_render_pending = hst.hover_render_pending;
    g_hover_render_urgent = hst.hover_render_urgent;
    if (!cleared && g_hover_active && !g_ctx_open && !g_stack_open && !g_screen_locked && q_ok &&
        in_band) {
        g_cur_x = qx;
        g_cur_y = qy;
        rearm = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (rearm) {
        dock_sync_hover_watchdog(1, 0, 0, 0);
    } else {
        dock_disarm_hover_watchdog();
    }
    if (cleared)
        dock_render();
}

static void dock_hsui_theme_cb(const HSUITheme *theme, void *ctx) {
    (void)ctx;
    if (!theme)
        return;
    pthread_mutex_lock(&g_lock);
    g_pending_observer_theme = *theme;
    g_has_pending_observer_theme = 1;
    pthread_mutex_unlock(&g_lock);
    dock_signal_event(DOCK_DIRTY_THEME);
}

static void dock_ev_on_theme(void *vctx) {
    (void)vctx;
    HSUITheme next_theme;
    int from_observer = 0;

    pthread_mutex_lock(&g_lock);
    if (g_has_pending_observer_theme) {
        next_theme = g_pending_observer_theme;
        g_has_pending_observer_theme = 0;
        from_observer = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (!from_observer)
        dock_load_live_theme(&next_theme);

    int ctx_open = 0, stack_open = 0;
    int changed = 0;
    int cur_dark = 0;
    uint32_t cur_fam = 0, cur_acc = 0, cur_blur = 0;

    pthread_mutex_lock(&g_lock);
    if (memcmp(&g_theme, &next_theme, sizeof(next_theme)) != 0 || g_theme_gen == 0) {
        dock_apply_theme_to_state_locked(&next_theme);
        changed = 1;
    }
    cur_dark = g_dark_mode;
    cur_fam = g_harmony_family;
    cur_acc = g_harmony_accent;
    cur_blur = g_harmony_blur;
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    pthread_mutex_unlock(&g_lock);

    if (!changed)
        return;

    dock_render();
    if (ctx_open)
        dock_render_ctx();
    if (stack_open)
        dock_render_stack();
    fprintf(stderr, "DOCK: Harmony theme updated dark=%d family=%u accent=%u blur=%u\n", cur_dark,
            cur_fam, cur_acc, cur_blur);
}

static void dock_ev_on_hover_flush(void *vctx) {
    (void)vctx;
    uint64_t now_ms = dock_now_ms();
    int should_render = 0;
    pthread_mutex_lock(&g_lock);
    if (g_hover_render_pending) {
        uint64_t min_interval = g_hover_render_urgent ? 16 : 33;
        if (g_last_hover_render_ms == 0 || (now_ms - g_last_hover_render_ms) >= min_interval) {
            g_hover_render_pending = 0;
            g_hover_render_urgent = 0;
            dock_compute_layout_locked();
            uint64_t h = dock_layout_hash_locked();
            if (h != g_last_rendered_layout_hash) {
                g_last_hover_render_ms = now_ms;
                should_render = 1;
            }
        }
    }
    pthread_mutex_unlock(&g_lock);
    if (should_render)
        dock_render();
}

static void dock_ev_on_overlay_dismiss(void *vctx) {
    (void)vctx;
    HSUISurfaceWindow *ctx_out = NULL;
    HSUISurfaceWindow *stack_out = NULL;
    HSUISurfaceWindow *tip_out = NULL;
    int need_render = 0;

    pthread_mutex_lock(&g_lock);
    uint64_t dismiss_ctx = g_pending_dismiss_ctx_gen;
    uint64_t dismiss_stack = g_pending_dismiss_stack_gen;
    int dismiss_tip = g_pending_dismiss_tip;
    g_pending_dismiss_ctx_gen = 0;
    g_pending_dismiss_stack_gen = 0;
    g_pending_dismiss_tip = 0;

    if (dismiss_ctx != 0u && g_ctx_open && g_ctx_open_gen == dismiss_ctx) {
        g_ctx_open = 0;
        g_ctx_needs_order_out = 0;
        g_ctx_tile_idx = -1;
        g_ctx_hover_row = -1;
        g_ctx_state.hoveredIndex = -1;
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        ctx_out = g_ctx_win;
        need_render = 1;
    }
    if (dismiss_stack != 0u && g_stack_open && g_stack_open_gen == dismiss_stack) {
        g_stack_open = 0;
        g_stack_hover_idx = -1;
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        stack_out = g_stack_win;
        need_render = 1;
    }
    if (dismiss_tip && g_tip_visible && g_tip_win != NULL) {
        g_tip_visible = 0;
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        tip_out = g_tip_win;
        need_render = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (ctx_out != NULL)
        (void)HSUISurfaceWindowHide(ctx_out);
    if (stack_out != NULL)
        (void)HSUISurfaceWindowHide(stack_out);
    if (tip_out != NULL)
        (void)HSUISurfaceWindowHide(tip_out);
    if (need_render) {
        dock_disarm_hover_watchdog();
        dock_render();
    }
}

static void dock_ev_on_render(void *vctx) {
    (void)vctx;
    int ctx_open = 0, stack_open = 0;
    pthread_mutex_lock(&g_lock);
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    pthread_mutex_unlock(&g_lock);
    dock_render();
    if (ctx_open)
        dock_render_ctx();
    if (stack_open)
        dock_render_stack();
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = on_sigchld;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
        sigaction(SIGCHLD, &sa, NULL);
    }

    if (!dock_acquire_single_instance_lock()) {
        fprintf(stderr, "DOCK: another instance is already running; exiting (pid=%d)\n",
                (int)getpid());
        return 0;
    }

    g_proc_pidpath_fn = (int (*)(int, void *, uint32_t))dlsym(RTLD_DEFAULT, "proc_pidpath");
    dock_init_coreui_once();

    for (int i = 0; i < 40 && !g_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_carender) ==
                KERN_SUCCESS &&
            g_carender != MACH_PORT_NULL)
            break;
        usleep(200000);
    }
    if (g_carender == MACH_PORT_NULL) {
        fprintf(stderr, "DOCK: CARenderServer unavailable; exiting\n");
        return 1;
    }

    /* Register com.apple.dock.server */
    mach_port_t svc = MACH_PORT_NULL;
    if (bootstrap_check_in(bootstrap_port, EDEN_DOCK_SERVICE_NAME, &svc) != KERN_SUCCESS) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &svc) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), svc, svc, MACH_MSG_TYPE_MAKE_SEND);
            kern_return_t kr = bootstrap_register(bootstrap_port, EDEN_DOCK_SERVICE_NAME, svc);
            fprintf(stderr, "DOCK: registered %s kr=%d port=%u\n", EDEN_DOCK_SERVICE_NAME, (int)kr,
                    svc);
        }
    } else {
        fprintf(stderr, "DOCK: checked in %s port=%u\n", EDEN_DOCK_SERVICE_NAME, svc);
    }

    /* Wait for SkyLightServer display geometry & backing scale (P1-LIVE-24 / QA-44).
     * 30s ceiling covers slow amd64 TCG framebuffer bring-up while returning immediately on HVF. */
    int disp_ready = dock_wait_for_display_ready(30000, 150);

    g_cid = SLSMainConnectionID();
    if (g_cid == 0)
        return 1;

    /* If SkyLightServer took longer than 15s (e.g. heavily loaded amd64 TCG),
     * re-query now that SLSMainConnectionID() has connected to the live server.
     * Also refresh backing scale once g_cid is live so explicit HiDPI overrides take effect. */
    int need_display_retry = 0;
    if (disp_ready != 0) {
        int pw = 0, ph = 0;
        double psc = 1.0;
        if (dock_query_display_geometry(&pw, &ph, &psc, 2000) == 0) {
            g_disp_w = pw;
            g_disp_h = ph;
            g_backing_scale = psc;
            fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (post-connect)\n", g_disp_w,
                    g_disp_h, g_backing_scale);
        } else {
            need_display_retry = 1;
        }
    } else {
        double live_sc = 1.0;
        if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &live_sc) == kSLSErrorSuccess &&
            live_sc >= 1.0) {
            g_backing_scale = hm_clamp_scale(live_sc);
        }
    }

    /* Load initial HarmonyShellUI theme before creating Dock surface windows */
    HSUITheme init_theme;
    dock_load_live_theme(&init_theme);
    pthread_mutex_lock(&g_lock);
    dock_apply_theme_to_state_locked(&init_theme);
    dock_update_metrics_locked();
    int init_x = g_dock_x, init_y = g_dock_y, init_w = g_dock_w, init_h = g_dock_h;
    int init_pill_y = g_dock_y + g_pill_y_local, init_pill_h = g_pill_h_px;
    double init_sc = hm_clamp_scale(g_backing_scale);
    pthread_mutex_unlock(&g_lock);

    /* 1. Dock Pill chrome window (HM_WIN_LEVEL_DOCK) — kept hidden until dock_render()
     * sizes it strictly from real tile content. */
    g_pill_win =
        dock_create_surface_window(HM_SHELL_SURFACE_DOCK, HM_WIN_LEVEL_DOCK, init_x, init_pill_y,
                                   init_w, init_pill_h, init_sc, false, &init_theme);
    if (g_pill_win != NULL) {
        g_pill_x = init_x;
        g_pill_y = init_pill_y;
        g_pill_w = init_w;
        g_pill_h = init_pill_h;
        g_pill_scale_applied = init_sc;
    }

    /* 2. Transparent Icon/Separator Overlay Window (HM_WIN_LEVEL_DOCK + 1, no backdrop) */
    g_icon_win = dock_create_surface_window(HM_SHELL_SURFACE_DOCK, HM_WIN_LEVEL_DOCK + 1, init_x,
                                            init_y, init_w, init_h, init_sc, true, &init_theme);
    if (g_icon_win == NULL)
        return 1;
    g_wid = (CGSWindowID)HSUISurfaceWindowGetWindowID(g_icon_win);
    if (g_wid == 0)
        return 1;

    /* 3-5. Tooltip, Stack Popover, and Context Menu windows are lazily created
     * on first display via HarmonyShellUI HSUISurfaceWindow. */

    /* Event-driven main loop wakeup infrastructure (self-pipe + CFRunLoopSource) */
    dock_event_loop_init(&g_event_loop);
    g_main_rl = CFRunLoopGetCurrent();
    if (pipe(g_sig_pipe) == 0) {
        (void)fcntl(g_sig_pipe[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(g_sig_pipe[1], F_SETFD, FD_CLOEXEC);
        (void)fcntl(g_sig_pipe[0], F_SETFL, O_NONBLOCK);
        (void)fcntl(g_sig_pipe[1], F_SETFL, O_NONBLOCK);
        CFFileDescriptorContext fdctx;
        memset(&fdctx, 0, sizeof(fdctx));
        g_sig_cfd = CFFileDescriptorCreate(kCFAllocatorDefault, g_sig_pipe[0], false,
                                           dock_sig_pipe_cb, &fdctx);
        if (g_sig_cfd) {
            CFFileDescriptorEnableCallBacks(g_sig_cfd, kCFFileDescriptorReadCallBack);
            CFRunLoopSourceRef fdsrc =
                CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, g_sig_cfd, 0);
            if (fdsrc) {
                CFRunLoopAddSource(g_main_rl, fdsrc, kCFRunLoopDefaultMode);
                CFRelease(fdsrc);
            }
        }
    }
    {
        CFRunLoopSourceContext sctx;
        memset(&sctx, 0, sizeof(sctx));
        sctx.perform = dock_wake_source_perform;
        g_wake_source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &sctx);
        if (g_wake_source)
            CFRunLoopAddSource(g_main_rl, g_wake_source, kCFRunLoopDefaultMode);
    }

    g_proc_watcher = dock_proc_watcher_create(dock_on_proc_exit, NULL);

    /* Register event-driven Darwin notifications (no polling timers) */
    g_notify_q = dispatch_queue_create("org.edenos.dock.notify", DISPATCH_QUEUE_SERIAL);
    if (g_notify_q) {
        (void)notify_register_dispatch(CA_WINDOW_LIST_NOTIFY_NAME, &g_tok_winlist, g_notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(DOCK_DIRTY_WIN_LIST);
                                       });
        (void)notify_register_dispatch(CA_MENUBAR_STATE_NOTIFY_NAME, &g_tok_menubar, g_notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(DOCK_DIRTY_MENUBAR);
                                       });
        (void)notify_register_dispatch(CA_DISPLAY_GEOMETRY_NOTIFY_NAME, &g_tok_display, g_notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(DOCK_DIRTY_DISPLAY);
                                       });
        g_theme_observer = HSUIThemeObserverCreate(g_notify_q, dock_hsui_theme_cb, NULL);
        if (g_theme_observer == NULL) {
            (void)notify_register_dispatch(HSUI_THEME_CHANGED_NOTIFICATION, &g_tok_theme,
                                           g_notify_q, ^(int tok) {
                                               (void)tok;
                                               dock_signal_event(DOCK_DIRTY_THEME);
                                           });
        }
        (void)notify_register_dispatch("org.edenos.skylight.serverRestarted", &g_tok_restart,
                                       g_notify_q, ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(DOCK_DIRTY_RESTART);
                                       });
        dispatch_sync(g_notify_q, ^{
            g_overlay_bridge = dock_overlay_bridge_create(
                g_notify_q, NULL, HSUI_OVERLAY_OPENED_TOPIC, CA_SHIELD_STATE_NOTIFY_NAME,
                HSUI_INPUT_GRAB_DISMISSED_TOPIC, dock_on_overlay_dismiss,
                dock_on_lock_state_changed, NULL);
            if (g_overlay_bridge && dock_overlay_bridge_is_locked(g_overlay_bridge)) {
                pthread_mutex_lock(&g_lock);
                g_screen_locked = 1;
                pthread_mutex_unlock(&g_lock);
            }
        });
    }

    if (need_display_retry)
        dock_schedule_retry(DOCK_DIRTY_DISPLAY);

    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    int init_wl_ok = (dock_sls_win_list(&wl) == 0);
    (void)dock_apply_win_list_query(init_wl_ok, &wl, 0, 1, NULL);
    if (init_wl_ok)
        dock_watch_running_tiles();
    dock_render();

    fprintf(stderr,
            "DOCK: ready pid=%d rect=(%d,%d %dx%d) disp=%dx%d tiles=%d dark=%d scale=%.1f\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_disp_w, g_disp_h, g_tile_count,
            g_dark_mode, g_backing_scale);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(dist, NULL, dock_theme_changed_cb,
                                        CFSTR("AppleInterfaceThemeChangedNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, dock_ipc_thread, &svc);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, dock_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                  kCFRunLoopDefaultMode);
    }

    dock_ev_ctx_t ev_ctx;
    memset(&ev_ctx, 0, sizeof(ev_ctx));
    ev_ctx.last_wl_hash = init_wl_ok ? hash_win_list(&wl) : 0u;
    ev_ctx.have_wl_hash = init_wl_ok;
    const dock_event_ops_t ev_ops = {
        .on_server_restart = dock_ev_on_restart,
        .on_sigchld = dock_ev_on_sigchld,
        .on_proc_exit = dock_ev_on_proc_exit,
        .on_display_changed = dock_ev_on_display,
        .on_theme_changed = dock_ev_on_theme,
        .on_window_list_changed = dock_ev_on_win_list,
        .on_hover_flush = dock_ev_on_hover_flush,
        .on_overlay_dismiss = dock_ev_on_overlay_dismiss,
        .on_render = dock_ev_on_render,
        .on_hover_watchdog = dock_ev_on_hover_watchdog,
    };

    while (!g_stop) {
        int bounce = 0, hover_pending = 0;
        pthread_mutex_lock(&g_lock);
        bounce = g_bounce_active;
        hover_pending = g_hover_render_pending;
        pthread_mutex_unlock(&g_lock);

        (void)dock_event_loop_tick_timers(&g_event_loop, dock_now_ms());
        if (dock_event_loop_peek(&g_event_loop) == 0) {
            double slice = dock_event_loop_next_timeout_sec(&g_event_loop, bounce, hover_pending,
                                                            dock_now_ms());
            if (slice > 0.0)
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, slice, true);
        }
        if (g_stop)
            break;

        (void)dock_event_loop_tick_timers(&g_event_loop, dock_now_ms());
        if (dock_event_loop_dispatch(&g_event_loop, &ev_ops, &ev_ctx) < 0)
            break;
        if (g_stop)
            break;

        /* Re-check throttled hover flush after 16ms wakeup */
        int still_hover_pending = 0;
        int still_bouncing = 0;
        pthread_mutex_lock(&g_lock);
        still_hover_pending = g_hover_render_pending;
        still_bouncing = g_bounce_active;
        pthread_mutex_unlock(&g_lock);

        if (still_hover_pending)
            dock_ev_on_hover_flush(&ev_ctx);

        /* Animate launch bounce only while active */
        if (still_bouncing) {
            uint64_t now_ms = dock_now_ms();
            int bounce_done = 0;
            char bname[64] = "";
            pthread_mutex_lock(&g_lock);
            if (g_bounce_active) {
                uint64_t elapsed = now_ms - g_bounce_start_ms;
                if (elapsed >= 3500) {
                    g_bounce_active = 0;
                    g_bounce_offset_y = 0;
                    strncpy(bname, g_bounce_name, sizeof(bname) - 1);
                    bounce_done = 1;
                } else {
                    double phase = fmod(((double)elapsed / 1000.0) * 2.2, 1.0);
                    g_bounce_offset_y = -(int)llround(18.0 * sin(M_PI * phase));
                }
            }
            pthread_mutex_unlock(&g_lock);
            dock_render();
            if (bounce_done)
                fprintf(stderr, "DOCK: launch bounce timeout app=%s\n", bname);
        }
    }

    if (g_theme_observer != NULL) {
        HSUIThemeObserverDestroy(g_theme_observer);
        g_theme_observer = NULL;
    }
    if (g_tok_winlist != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(g_tok_winlist);
    if (g_tok_menubar != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(g_tok_menubar);
    if (g_tok_display != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(g_tok_display);
    if (g_tok_theme != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(g_tok_theme);
    if (g_tok_restart != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(g_tok_restart);
    if (g_notify_q != NULL) {
        dispatch_sync(g_notify_q, ^{
            if (g_overlay_bridge != NULL) {
                dock_overlay_bridge_destroy(g_overlay_bridge);
                g_overlay_bridge = NULL;
            }
        });
    }
    if (g_proc_watcher) {
        dock_proc_watcher_destroy(g_proc_watcher);
        g_proc_watcher = NULL;
    }
    dock_event_loop_destroy(&g_event_loop);
    if (svc != MACH_PORT_NULL)
        mach_port_destroy(mach_task_self(), svc);
    if (g_sig_cfd) {
        CFFileDescriptorInvalidate(g_sig_cfd);
        CFRelease(g_sig_cfd);
        g_sig_cfd = NULL;
    }
    if (g_sig_pipe[0] >= 0) {
        close(g_sig_pipe[0]);
        g_sig_pipe[0] = -1;
    }
    if (g_sig_pipe[1] >= 0) {
        close(g_sig_pipe[1]);
        g_sig_pipe[1] = -1;
    }
    if (g_wake_source) {
        CFRunLoopSourceInvalidate(g_wake_source);
        CFRelease(g_wake_source);
        g_wake_source = NULL;
    }
    if (hid != NULL)
        CFRelease(hid);
    if (g_tip_win != NULL) {
        HSUISurfaceWindowDestroy(g_tip_win);
        g_tip_win = NULL;
    }
    if (g_ctx_win != NULL) {
        HSUISurfaceWindowDestroy(g_ctx_win);
        g_ctx_win = NULL;
    }
    if (g_stack_win != NULL) {
        HSUISurfaceWindowDestroy(g_stack_win);
        g_stack_win = NULL;
    }
    if (g_pill_win != NULL) {
        HSUISurfaceWindowDestroy(g_pill_win);
        g_pill_win = NULL;
    }
    if (g_icon_win != NULL) {
        HSUISurfaceWindowDestroy(g_icon_win);
        g_icon_win = NULL;
    }
    g_wid = 0;
    return 0;
}
