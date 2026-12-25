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

/* Rasterized LaunchServices icon cache + CoreUI symbol cache */
dock_icon_entry_t g_icon_cache[DOCK_ICON_CACHE_SZ];
uint64_t g_icon_clock = 0;
dock_sym_entry_t g_sym_cache[DOCK_SYM_CACHE_SZ];

mach_port_t g_carender = MACH_PORT_NULL;
CGSConnectionID g_cid = 0;

/* Frosted Dock Pill backdrop window (level 20, tight pill bounds, SLBackdropMaterialDock) */
CGSWindowID g_pill_wid = 0;
IOSurfaceRef g_pill_surf = NULL;
int g_pill_surf_w = 0, g_pill_surf_h = 0;
int g_pill_x = -1, g_pill_y = -1, g_pill_w = -1, g_pill_h = -1;
int g_pill_dark_applied = -1;
int g_pill_family_applied = -1;
int g_pill_blur_applied = -1;

/* Dock Icon/Separator/Dot transparent overlay window (level 21, NO backdrop material) */
CGSWindowID g_wid = 0;
IOSurfaceRef g_surf = NULL;
int g_surf_w = 0, g_surf_h = 0;

/* Dynamic logical-pt -> pixel Dock geometry (HarmonyMetrics.h, P1-LIVE-4) */
int g_tile_base_px = DOCK_TILE_BASE;
int g_tile_gap_px = DOCK_TILE_GAP;
int g_sep_gap_px = 14;
int g_pad_x_px = DOCK_PAD_X;
int g_pill_h_px = DOCK_PILL_H;
int g_pill_y_local = DOCK_PILL_Y;
float g_mag_radius_px = DOCK_MAG_RADIUS;
int g_dock_rect_x = -1, g_dock_rect_y = -1, g_dock_rect_w = -1, g_dock_rect_h = -1;

/* Floating Frosted Tooltip window (level 22, SLBackdropMaterialPopover) */
CGSWindowID g_tip_wid = 0;
IOSurfaceRef g_tip_surf = NULL;
int g_tip_surf_w = TIP_MAX_W, g_tip_surf_h = TIP_MAX_H;
int g_tip_visible = 0;
int g_tip_x = -1, g_tip_y = -1, g_tip_w = -1, g_tip_h = -1;
int g_tip_dark_applied = -1;
int g_tip_family_applied = -1;
int g_tip_blur_applied = -1;
char g_tip_text_applied[128] = "";
int g_tip_render_w = -1, g_tip_render_h = -1;
int g_tip_render_dark = -1;
double g_tip_render_scale = 0.0;
int g_hover_render_pending = 0;
int g_hover_render_urgent = 0;
uint64_t g_last_hover_render_ms = 0;
uint64_t g_last_rendered_layout_hash = 0;

/* Floating Frosted Context Menu window (level 24, SLBackdropMaterialMenu) */
CGSWindowID g_ctx_wid = 0;
IOSurfaceRef g_ctx_surf = NULL;
int g_ctx_surf_w = CTX_MENU_W, g_ctx_surf_h = CTX_MAX_H;
int g_ctx_open = 0;
int g_ctx_x = 0, g_ctx_y = 0, g_ctx_w = CTX_MENU_W, g_ctx_h = 128;
int g_ctx_tile_idx = -1;
dock_tile_t g_ctx_target;
dock_ctx_item_t g_ctx_items[CTX_MAX_ITEMS];
int g_ctx_item_count = 0;
int g_ctx_hover_row = -1;

/* Floating Frosted Stack Popup window (level 23, SLBackdropMaterialPopover) */
CGSWindowID g_stack_wid = 0;
IOSurfaceRef g_stack_surf = NULL;
int g_stack_surf_w = STACK_MAX_W, g_stack_surf_h = STACK_MAX_H;
int g_stack_open = 0;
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
eden_back_buffer_t g_back; /* guarded by g_lock */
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
int g_last_sls_dark = -1;
uint32_t g_harmony_family = CUIHarmonyThemeFamilyModern;
uint32_t g_harmony_accent = CUIHarmonyAccentTeal;
uint32_t g_harmony_blur = 0;
int g_harmony_notify_tok = -1;
int g_server_restart_notify_tok = -1;

/* Launch bounce animation state */
int g_bounce_active = 0;
char g_bounce_name[64];
char g_bounce_path[256];
uint64_t g_bounce_start_ms = 0;
int g_bounce_offset_y = 0;

/* Persistent badge table keyed by bundle_id / app_name */

/* Persistent badge table keyed by bundle_id / app_name */
dock_badge_entry_t g_badges[16];

int (*g_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize) = NULL;
volatile sig_atomic_t g_child_reap_seq = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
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

static void dock_handle_display_change_locked(int new_w, int new_h, double new_scale) {
    if (new_w <= 0 || new_h <= 0)
        return;
    new_scale = hm_clamp_scale(new_scale);
    int scale_changed = (fabs(new_scale - g_backing_scale) > 0.01);
    g_disp_w = new_w;
    g_disp_h = new_h;
    g_backing_scale = new_scale;

    if (scale_changed) {
        dock_reload_coretext_fonts();
        g_pill_dark_applied = -1;
        g_tip_dark_applied = -1;
    }

    /* Dismiss any open tooltip, context menu, or stack popover so stale coordinates never linger */
    if (g_tip_visible && g_tip_wid != 0) {
        g_tip_visible = 0;
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
    }
    g_tip_x = g_tip_y = g_tip_w = g_tip_h = -1;
    g_tip_text_applied[0] = '\0';
    g_tip_render_w = g_tip_render_h = -1;
    if (g_ctx_open) {
        g_ctx_open = 0;
        g_ctx_tile_idx = -1;
        g_ctx_hover_row = -1;
        if (g_ctx_wid != 0)
            SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    }
    if (g_stack_open) {
        g_stack_open = 0;
        g_stack_hover_idx = -1;
        if (g_stack_wid != 0)
            SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    }
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    g_press_idx = -1;

    dock_update_metrics_locked();
    dock_render_locked();
    fprintf(stderr, "DOCK: display geometry updated %dx%d scale=%.1f rect=(%d,%d %dx%d)\n",
            g_disp_w, g_disp_h, g_backing_scale, g_dock_x, g_dock_y, g_dock_w, g_dock_h);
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
    if (disp_ready != 0) {
        int pw = 0, ph = 0;
        double psc = 1.0;
        if (dock_query_display_geometry(&pw, &ph, &psc, 2000) == 0) {
            g_disp_w = pw;
            g_disp_h = ph;
            g_backing_scale = psc;
            fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (post-connect)\n", g_disp_w,
                    g_disp_h, g_backing_scale);
        }
    } else {
        double live_sc = 1.0;
        if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &live_sc) == kSLSErrorSuccess &&
            live_sc >= 1.0) {
            g_backing_scale = hm_clamp_scale(live_sc);
        }
    }

    /* CoreText fonts initialize lazily on first tooltip/context-menu/stack/badge render
     * to keep Dock startup latency minimal on both HVF and TCG. */

    /* Compute initial dynamic Dock geometry from logical display size & backing scale */
    pthread_mutex_lock(&g_lock);
    dock_update_metrics_locked();
    pthread_mutex_unlock(&g_lock);

    /* 1. Frosted Dock Pill Backdrop Window (level 20, tight pill bounds; >=20 excludes from CA_MSG_WIN_LIST) */
    {
        CGRect pr = CGRectMake(0, 0, (CGFloat)g_dock_w, (CGFloat)g_pill_h_px);
        CGSRegionRef prgn = NULL;
        if (SLSNewRegionWithRect(&pr, &prgn) == kSLSErrorSuccess && prgn) {
            if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)(g_dock_y + g_pill_y_local), prgn,
                             &g_pill_wid) == kSLSErrorSuccess &&
                g_pill_wid != 0) {
                g_pill_surf = dock_create_surface(g_dock_w, g_pill_h_px);
                if (g_pill_surf) {
                    g_pill_surf_w = g_dock_w;
                    g_pill_surf_h = g_pill_h_px;
                    dock_clear_surface(g_pill_surf);
                    if (dock_sls_set_surface(g_pill_wid, g_pill_surf) == 0) {
                        dock_sls_set_attrs(g_pill_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 20,
                                           0);
                        SLSOrderWindow(g_cid, g_pill_wid, kCGSOrderAbove, 0);
                    }
                }
            }
            SLSReleaseRegion(prgn);
        }
    }

    /* 2. Transparent Icon/Separator Overlay Window (level 21, NO backdrop) */
    {
        CGRect localR = CGRectMake(0, 0, (CGFloat)g_dock_w, (CGFloat)g_dock_h);
        CGSRegionRef rgn = NULL;
        if (SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn)
            return 1;
        if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)g_dock_y, rgn, &g_wid) !=
                kSLSErrorSuccess ||
            g_wid == 0) {
            SLSReleaseRegion(rgn);
            return 1;
        }
        SLSReleaseRegion(rgn);
    }

    g_surf = dock_create_surface(g_dock_w, g_dock_h);
    if (!g_surf || dock_sls_set_surface(g_wid, g_surf) != 0)
        return 1;
    g_surf_w = g_dock_w;
    g_surf_h = g_dock_h;
    dock_sls_set_attrs(g_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 21, 0);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    /* 3-5. Tooltip (level 22), Stack Popover (level 23), and Context Menu (level 24)
     * windows are lazily created on first display via dock_ensure_popup_window() to
     * keep Dock startup latency minimal on both HVF and TCG. */

    /* Observe live Harmony theme changes and SkyLightServer restarts via notify */
    (void)notify_register_check("org.edenos.harmony.themeChanged", &g_harmony_notify_tok);
    if (notify_register_check("org.edenos.skylight.serverRestarted",
                              &g_server_restart_notify_tok) == NOTIFY_STATUS_OK) {
        int chk = 0;
        (void)notify_check(g_server_restart_notify_tok, &chk);
    } else {
        g_server_restart_notify_tok = -1;
    }
    (void)dock_sync_harmony_state(&g_dark_mode, &g_harmony_family, &g_harmony_accent,
                                  &g_harmony_blur);
    g_last_sls_dark = g_dark_mode;

    pthread_mutex_lock(&g_lock);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    dock_sls_win_list(&wl);
    dock_rebuild_tiles_locked(&wl);
    dock_render_locked();
    pthread_mutex_unlock(&g_lock);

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

    uint32_t last_wl_hash = hash_win_list(&wl);
    uint64_t last_poll_ms = dock_now_ms();
    uint64_t last_disp_poll_ms = last_poll_ms;
    uint64_t last_harmony_poll_ms = last_poll_ms;
    while (!g_stop) {
        double slice = (g_bounce_active || g_hover_render_pending) ? 0.016 : 0.25;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, slice, false);
        if (g_stop)
            break;
        if (g_server_restart_notify_tok >= 0) {
            int srv_chk = 0;
            if (notify_check(g_server_restart_notify_tok, &srv_chk) == NOTIFY_STATUS_OK &&
                srv_chk) {
                fprintf(stderr, "DOCK: SkyLightServer restarted; exiting for clean reconnect\n");
                g_stop = 1;
                break;
            }
        }

        (void)dock_reap_children();

        uint64_t now_ms = dock_now_ms();

        /* Flush any coalesced hover-magnification render after draining pending pointer moves */
        if (g_hover_render_pending) {
            uint64_t min_interval = g_hover_render_urgent ? 16 : 33;
            if (g_last_hover_render_ms == 0 || (now_ms - g_last_hover_render_ms) >= min_interval) {
                pthread_mutex_lock(&g_lock);
                if (g_hover_render_pending) {
                    g_hover_render_pending = 0;
                    g_hover_render_urgent = 0;
                    dock_compute_layout_locked();
                    uint64_t h = dock_layout_hash_locked();
                    if (h != g_last_rendered_layout_hash) {
                        g_last_hover_render_ms = now_ms;
                        dock_render_locked();
                    }
                }
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Poll live display geometry & backing scale at ~1 Hz (P0-LIVE-11) */
        if (now_ms - last_disp_poll_ms >= 1000) {
            last_disp_poll_ms = now_ms;
            int live_w = 0, live_h = 0;
            double live_sc = g_backing_scale;
            if (dock_query_display_geometry(&live_w, &live_h, &live_sc, 2000) == 0 &&
                (live_w != g_disp_w || live_h != g_disp_h ||
                 fabs(live_sc - g_backing_scale) > 0.01)) {
                pthread_mutex_lock(&g_lock);
                dock_handle_display_change_locked(live_w, live_h, live_sc);
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Animate launch bounce at ~30fps */
        if (g_bounce_active) {
            uint64_t elapsed = now_ms - g_bounce_start_ms;
            if (elapsed >= 3500) {
                pthread_mutex_lock(&g_lock);
                g_bounce_active = 0;
                g_bounce_offset_y = 0;
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
                fprintf(stderr, "DOCK: launch bounce timeout app=%s\n", g_bounce_name);
            } else {
                double phase = fmod(((double)elapsed / 1000.0) * 2.2, 1.0);
                int off = -(int)llround(18.0 * sin(M_PI * phase));
                pthread_mutex_lock(&g_lock);
                g_bounce_offset_y = off;
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Poll SkyLight window list, cursor-hover sanity & Harmony notifications every ~220ms */
        if (now_ms - last_poll_ms >= 220) {
            last_poll_ms = now_ms;
            int harmony_notified = 0;
            if (g_harmony_notify_tok >= 0) {
                int chk = 0;
                if (notify_check(g_harmony_notify_tok, &chk) == NOTIFY_STATUS_OK && chk)
                    harmony_notified = 1;
            }
            int cur_dark = g_dark_mode;
            uint32_t cur_fam = g_harmony_family, cur_acc = g_harmony_accent,
                     cur_blur = g_harmony_blur;
            int plist_dark = dock_read_global_plist_dark_mode();
            int theme_changed = harmony_notified;
            if (harmony_notified || (plist_dark >= 0 && plist_dark != g_dark_mode) ||
                (now_ms - last_harmony_poll_ms >= 1000)) {
                last_harmony_poll_ms = now_ms;
                if (dock_sync_harmony_state(&cur_dark, &cur_fam, &cur_acc, &cur_blur))
                    theme_changed = 1;
            }

            /* Guard against stuck magnification or stale tooltip after rapid pointer sweeps */
            int hover_cleared = 0;
            if (g_hover_active && !g_ctx_open && !g_stack_open &&
                (now_ms - g_last_hid_move_ms >= 1500)) {
                int qx = g_cur_x, qy = g_cur_y;
                if (dock_query_cursor(&qx, &qy) == 0) {
                    pthread_mutex_lock(&g_lock);
                    if (!dock_in_band_locked(qx, qy)) {
                        g_hover_active = 0;
                        g_hover_local_x = -1;
                        g_hover_idx = -1;
                        hover_cleared = 1;
                    }
                    pthread_mutex_unlock(&g_lock);
                }
            }

            ca_msg_win_list_rep_t cur;
            memset(&cur, 0, sizeof(cur));
            int wl_ok = (dock_sls_win_list(&cur) == 0);
            uint32_t cur_hash = wl_ok ? hash_win_list(&cur) : last_wl_hash;

            if (theme_changed || hover_cleared || (wl_ok && cur_hash != last_wl_hash)) {
                last_wl_hash = cur_hash;
                pthread_mutex_lock(&g_lock);
                g_dark_mode = cur_dark;
                g_last_sls_dark = cur_dark;
                g_harmony_family = cur_fam;
                g_harmony_accent = cur_acc;
                g_harmony_blur = cur_blur;
                if (wl_ok)
                    dock_rebuild_tiles_locked(&cur);
                dock_render_locked();
                if (g_ctx_open)
                    dock_render_ctx_locked();
                if (g_stack_open)
                    dock_render_stack_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }
    }

    if (hid != NULL)
        CFRelease(hid);
    if (g_tip_wid != 0)
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
    if (g_tip_surf)
        CFRelease(g_tip_surf);
    if (g_ctx_wid != 0)
        SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    if (g_ctx_surf)
        CFRelease(g_ctx_surf);
    if (g_stack_wid != 0)
        SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    if (g_stack_surf)
        CFRelease(g_stack_surf);
    if (g_pill_wid != 0)
        SLSOrderWindow(g_cid, g_pill_wid, kCGSOrderOut, 0);
    if (g_pill_surf)
        CFRelease(g_pill_surf);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_server_restart_notify_tok >= 0)
        (void)notify_cancel(g_server_restart_notify_tok);
    if (g_surf)
        CFRelease(g_surf);
    return 0;
}
