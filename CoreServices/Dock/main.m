/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * EdenOS Dock (Harmony Desktop Shell)
 *
 * Single owned state (dock_state_t), unified tile model (apps, recent apps,
 * folders, files, minimized windows, Trash), axis-generic layout math,
 * single monotonic frame-time animation clock, dirty-rect partial flushes,
 * and zero-idle event-driven wakeups.
 */

#include "DockInternal.h"

/* Async-signal-safe process flags (only touched by POSIX signal handlers). */
volatile sig_atomic_t g_dock_stop = 0;
volatile sig_atomic_t g_dock_child_exited = 0;
volatile sig_atomic_t g_dock_child_reap_seq = 0;

/* Write end of self-pipe for async-signal-safe wakeup from SIGCHLD/SIGTERM. */
static volatile int g_sig_pipe_wr = -1;
static dock_state_t *volatile g_sig_dock = NULL;

uint64_t dock_now_ms(void) {
    return dock_anim_now_ns() / 1000000ULL;
}

static void on_sig(int s) {
    (void)s;
    g_dock_stop = 1;
    int fd = g_sig_pipe_wr;
    if (fd >= 0) {
        char b = 1;
        ssize_t r = write(fd, &b, 1);
        (void)r;
    }
}

void dock_notify_sigchld_from_signal(void) {
    dock_state_t *dock = g_sig_dock;
    if (dock)
        (void)dock_event_loop_mark(&dock->event_loop, DOCK_DIRTY_SIGCHLD);
    int fd = g_sig_pipe_wr;
    if (fd >= 0) {
        char b = 2;
        ssize_t r = write(fd, &b, 1);
        (void)r;
    }
}

void dock_signal_event(dock_state_t *dock, uint32_t bits) {
    if (!dock)
        return;
    if (bits != 0u)
        (void)dock_event_loop_mark(&dock->event_loop, bits);
    CFRunLoopSourceRef src = dock->wake_source;
    CFRunLoopRef rl = dock->main_rl;
    if (src != NULL)
        CFRunLoopSourceSignal(src);
    if (rl != NULL)
        CFRunLoopWakeUp(rl);
}

void dock_schedule_retry(dock_state_t *dock, uint32_t dirty_bit) {
    if (!dock)
        return;
    dock_event_loop_schedule_retry(&dock->event_loop, dirty_bit, dock_now_ms());
    dock_signal_event(dock, 0u);
}

void dock_clear_retry(dock_state_t *dock, uint32_t dirty_bit) {
    if (!dock)
        return;
    dock_event_loop_clear_retry(&dock->event_loop, dirty_bit);
}

void dock_sync_hover_watchdog(dock_state_t *dock, int hover_active, int ctx_open, int stack_open,
                              int screen_locked) {
    if (!dock)
        return;
    if (hover_active && !ctx_open && !stack_open && !screen_locked)
        dock_event_loop_arm_hover_watchdog(&dock->event_loop, dock_now_ms());
    else
        dock_event_loop_disarm_hover_watchdog(&dock->event_loop);
}

void dock_disarm_hover_watchdog(dock_state_t *dock) {
    if (!dock)
        return;
    dock_event_loop_disarm_hover_watchdog(&dock->event_loop);
}

int dock_apply_win_list_query(dock_state_t *dock, int query_ok,
                              const ca_msg_win_list_rep_t *fresh_wl,
                              int preserve_with_cache_on_fail, int is_startup, int *out_rebuilt) {
    if (out_rebuilt)
        *out_rebuilt = 0;
    if (!dock)
        return -1;

    ca_msg_win_list_rep_t rebuild_wl;
    memset(&rebuild_wl, 0, sizeof(rebuild_wl));
    dock_wl_refresh_plan_t plan;

    pthread_mutex_lock(&dock->lock);
    plan = dock_wl_cache_apply(NULL, 0ULL, query_ok, fresh_wl, &dock->last_win_list,
                               &dock->has_last_win_list, sizeof(dock->last_win_list),
                               preserve_with_cache_on_fail, is_startup, &rebuild_wl);
    if (plan.rebuild_mode != DOCK_WL_REBUILD_NONE) {
        dock_rebuild_tiles_locked(dock, &rebuild_wl);
    } else if (is_startup && !query_ok) {
        dock_rebuild_tiles_locked(dock, NULL);
    }
    pthread_mutex_unlock(&dock->lock);

    if (plan.clear_retry)
        dock_clear_retry(dock, DOCK_DIRTY_WIN_LIST);
    else if (plan.schedule_retry)
        dock_schedule_retry(dock, DOCK_DIRTY_WIN_LIST);

    if (out_rebuilt)
        *out_rebuilt =
            (plan.rebuild_mode != DOCK_WL_REBUILD_NONE || (is_startup && !query_ok)) ? 1 : 0;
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

void dock_watch_running_tiles(dock_state_t *dock) {
    if (!dock || !dock->proc_watcher)
        return;
    pid_t pids[DOCK_MAX_TILES];
    int n = 0;
    pthread_mutex_lock(&dock->lock);
    for (int i = 0; i < dock->tile_count && n < DOCK_MAX_TILES; i++) {
        if (dock->tiles[i].is_running && dock->tiles[i].pid > 1)
            pids[n++] = dock->tiles[i].pid;
    }
    pthread_mutex_unlock(&dock->lock);
    dock_proc_watcher_sync_pids(dock->proc_watcher, pids, n);
}

static void dock_on_proc_exit(pid_t pid, void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    dock_note_app_pid_exit(pid);
    if (dock)
        dock_signal_event(dock, DOCK_DIRTY_PROC_EXIT);
}

static void dock_on_overlay_dismiss(dock_overlay_kind_t kind, HSUIOverlayDismissReason reason,
                                    uint64_t tag, void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    if (!dock || reason == HSUI_OVERLAY_DISMISS_MANUAL || reason == HSUI_OVERLAY_DISMISS_SHUTDOWN)
        return;
    pthread_mutex_lock(&dock->lock);
    if (kind == DOCK_OVERLAY_CTX)
        dock->pending_dismiss_ctx_gen = (tag != 0u) ? tag : dock->ctx_open_gen;
    else if (kind == DOCK_OVERLAY_STACK)
        dock->pending_dismiss_stack_gen = (tag != 0u) ? tag : dock->stack_open_gen;
    pthread_mutex_unlock(&dock->lock);
    dock_signal_event(dock, DOCK_DIRTY_OVERLAY_DISMISS);
}

static void dock_on_lock_state_changed(bool locked, void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    if (!dock)
        return;
    int need_signal = 0;
    pthread_mutex_lock(&dock->lock);
    dock->screen_locked = locked ? 1 : 0;
    if (locked) {
        if (dock->ctx_open) {
            dock->pending_dismiss_ctx_gen = dock->ctx_open_gen;
            need_signal = 1;
        }
        if (dock->stack_open) {
            dock->pending_dismiss_stack_gen = dock->stack_open_gen;
            need_signal = 1;
        }
        if (dock->tip_visible) {
            dock->pending_dismiss_tip = 1;
            need_signal = 1;
        }
        if (dock->confirm_open) {
            dock->confirm_open = 0;
            dock->confirm_hover_btn = 0;
            dock->pending_dismiss_confirm = 1;
            need_signal = 1;
        }
        if (dock->drag_win != NULL || dock->drag.mode != DOCK_DRAG_NONE) {
            dock_drag_cancel(&dock->drag);
            dock->pending_dismiss_drag = 1;
            need_signal = 1;
        }
        if (dock_divider_cancel_drag(&dock->divider, false, NULL)) {
            need_signal = 1;
        }
        if (dock->hover_active || dock->hover_idx != -1 || dock->press_idx != -1 ||
            dock->press_state.active) {
            dock->hover_active = 0;
            dock->hover_local_axis = -1;
            dock->hover_idx = -1;
            dock->press_idx = -1;
            dock_press_reset(&dock->press_state);
            dock->pointer_dirty = 0;
            dock_anim_cancel_hover(&dock->anim);
            need_signal = 1;
        }
        if (dock_anim_has_active_bounce(&dock->anim)) {
            dock_anim_stop_bounce(&dock->anim, true);
            need_signal = 1;
        }
        dock->prev_btn = 0;
        dock->btn_sender_count = 0;
        dock->ctrl_left = 0;
        dock->ctrl_right = 0;
    }
    pthread_mutex_unlock(&dock->lock);
    if (locked) {
        dock_disarm_hover_watchdog(dock);
        if (need_signal)
            dock_signal_event(dock, DOCK_DIRTY_OVERLAY_DISMISS | DOCK_DIRTY_RENDER);
    }
}

void dock_overlay_open_async(dock_state_t *dock, dock_overlay_kind_t kind, CGRect screen_rect_pt,
                             uint32_t window_id, uint64_t tag) {
    if (!dock || !dock->notify_q)
        return;
    dispatch_async(dock->notify_q, ^{
        if (!dock->overlay_bridge)
            return;
        if (!dock_overlay_bridge_open(dock->overlay_bridge, kind, screen_rect_pt, window_id, tag)) {
            dock_on_overlay_dismiss(kind, HSUI_OVERLAY_DISMISS_LOCKED, tag, dock);
        }
    });
}

void dock_overlay_close_async(dock_state_t *dock, dock_overlay_kind_t kind, uint64_t tag) {
    if (!dock || !dock->notify_q)
        return;
    dispatch_async(dock->notify_q, ^{
        if (!dock->overlay_bridge)
            return;
        (void)dock_overlay_bridge_close(dock->overlay_bridge, kind, tag);
    });
}

void dock_overlay_escape_async(dock_state_t *dock) {
    if (!dock)
        return;
    if (!dock->notify_q) {
        dock_close_ctx(dock);
        dock_close_stack(dock);
        return;
    }
    dispatch_async(dock->notify_q, ^{
        if (!dock->overlay_bridge)
            return;
        (void)dock_overlay_bridge_escape(dock->overlay_bridge);
    });
}

static int dock_acquire_single_instance_lock(int *out_fd) {
    int fd = open("/tmp/dock.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (fd >= 0) {
        (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            if (out_fd)
                *out_fd = fd;
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "%d\n", (int)getpid());
            (void)ftruncate(fd, 0);
            (void)lseek(fd, 0, SEEK_SET);
            if (n > 0)
                (void)write(fd, buf, (size_t)n);
            return 1;
        }
        close(fd);
        return 0;
    }
    return 1;
}

static void dock_relookup_carender(dock_state_t *dock) {
    if (!dock)
        return;
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) == KERN_SUCCESS &&
        fresh != MACH_PORT_NULL) {
        if (dock->carender != MACH_PORT_NULL && dock->carender != fresh)
            mach_port_deallocate(mach_task_self(), dock->carender);
        dock->carender = fresh;
    }
}

static int dock_query_display_geometry(dock_state_t *dock, int *out_w, int *out_h,
                                       double *out_scale, mach_msg_timeout_t timeout_ms) {
    if (!dock)
        return -1;
    if (dock->carender == MACH_PORT_NULL)
        dock_relookup_carender(dock);
    if (dock->carender == MACH_PORT_NULL)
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
    u.req.header.msgh_remote_port = dock->carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;

    kern_return_t kr =
        mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, timeout_ms, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || u.rep.status != 0 || u.rep.disp_width == 0 ||
        u.rep.disp_height == 0) {
        if (kr != MACH_RCV_TIMED_OUT && kr != MACH_SEND_TIMED_OUT)
            dock_relookup_carender(dock);
        return -1;
    }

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

/* Wait for SkyLightServer display geometry using CFRunLoopRunInMode / mach_msg
 * timeouts only — zero fixed usleep() calls. */
static int dock_wait_for_display_ready(dock_state_t *dock, int max_wait_ms, int slice_ms) {
    uint64_t start_ms = dock_now_ms();
    int attempts = 0;

    while (!g_dock_stop) {
        if ((int)(dock_now_ms() - start_ms) >= max_wait_ms)
            break;

        if (dock->carender == MACH_PORT_NULL)
            dock_relookup_carender(dock);
        if (dock->carender == MACH_PORT_NULL) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)slice_ms / 1000.0, true);
            continue;
        }

        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)slice_ms / 1000.0, true);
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
        u.req.header.msgh_remote_port = dock->carender;
        u.req.header.msgh_local_port = reply;
        u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
        u.req.action = CA_DESKTOP_ACT_QUERY;

        attempts++;
        kern_return_t skr = mach_msg(&u.req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                     sizeof(u.req), 0, MACH_PORT_NULL, 500, MACH_PORT_NULL);
        if (skr != KERN_SUCCESS) {
            mach_port_destroy(mach_task_self(), reply);
            if (skr != MACH_SEND_TIMED_OUT)
                dock_relookup_carender(dock);
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)slice_ms / 1000.0, true);
            continue;
        }

        int got_reply = 0;
        while (!g_dock_stop) {
            if ((int)(dock_now_ms() - start_ms) >= max_wait_ms)
                break;
            mach_port_type_t ptype = 0;
            if (mach_port_type(mach_task_self(), dock->carender, &ptype) != KERN_SUCCESS ||
                (ptype & MACH_PORT_TYPE_DEAD_NAME) != 0) {
                dock_relookup_carender(dock);
                break;
            }
            memset(&u, 0, sizeof(u));
            kern_return_t rkr =
                mach_msg(&u.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(u), reply,
                         (mach_msg_timeout_t)slice_ms, MACH_PORT_NULL);
            if (rkr == MACH_RCV_TIMED_OUT)
                continue;
            if (rkr == KERN_SUCCESS)
                got_reply = 1;
            break;
        }
        mach_port_destroy(mach_task_self(), reply);

        if (got_reply && u.rep.status == 0 && u.rep.disp_width > 0 && u.rep.disp_height > 0) {
            dock->disp_w = (int)u.rep.disp_width;
            dock->disp_h = (int)u.rep.disp_height;
            double sc = 1.0;
            if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &sc) == kSLSErrorSuccess &&
                sc >= 1.0)
                dock->backing_scale = hm_clamp_scale(sc);
            else
                dock->backing_scale = hm_default_scale_for_pixels(dock->disp_w, dock->disp_h);
            uint64_t waited = dock_now_ms() - start_ms;
            if (attempts > 1 || waited >= (uint64_t)slice_ms) {
                fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (waited %llums)\n",
                        dock->disp_w, dock->disp_h, dock->backing_scale,
                        (unsigned long long)waited);
            }
            return 0;
        }

        if (!got_reply)
            dock_relookup_carender(dock);
        if ((int)(dock_now_ms() - start_ms) < max_wait_ms)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)slice_ms / 1000.0, true);
    }

    dock->backing_scale = hm_default_scale_for_pixels(dock->disp_w, dock->disp_h);
    fprintf(stderr,
            "DOCK: display geometry wait timed out after %llums; using fallback %dx%d scale=%.1f\n",
            (unsigned long long)(dock_now_ms() - start_ms), dock->disp_w, dock->disp_h,
            dock->backing_scale);
    return -1;
}

static void dock_handle_display_change(dock_state_t *dock, int new_w, int new_h, double new_scale) {
    if (!dock || new_w <= 0 || new_h <= 0)
        return;
    double sc = hm_clamp_scale(new_scale);
    HSUISurfaceWindow *tip_out = NULL;
    HSUISurfaceWindow *ctx_out = NULL;
    HSUISurfaceWindow *stack_out = NULL;
    uint64_t close_ctx_gen = 0;
    uint64_t close_stack_gen = 0;
    int changed = 0;

    pthread_mutex_lock(&dock->lock);
    if (new_w != dock->disp_w || new_h != dock->disp_h || fabs(sc - dock->backing_scale) > 0.01) {
        dock->disp_w = new_w;
        dock->disp_h = new_h;
        dock->backing_scale = sc;
        changed = 1;
        if (dock->cur_x >= dock->disp_w)
            dock->cur_x = dock->disp_w - 1;
        if (dock->cur_y >= dock->disp_h)
            dock->cur_y = dock->disp_h - 1;
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock->press_idx = -1;
        dock_press_reset(&dock->press_state);
        dock->pointer_dirty = 0;
        dock_anim_cancel_hover(&dock->anim);
        dock->last_icon_hash = 0;
        if (dock->tip_visible && dock->tip_win != NULL) {
            dock->tip_visible = 0;
            tip_out = dock->tip_win;
        }
        if (dock->ctx_open) {
            dock->ctx_open = 0;
            close_ctx_gen = dock->ctx_open_gen;
            dock->ctx_needs_order_out = 0;
            dock->ctx_tile_idx = -1;
            dock->ctx_hover_row = -1;
            ctx_out = dock->ctx_win;
        }
        if (dock->stack_open) {
            dock->stack_open = 0;
            close_stack_gen = dock->stack_open_gen;
            dock->stack_hover_idx = -1;
            stack_out = dock->stack_win;
        }
        dock_update_metrics_locked(dock);
        dock->dock_bounds_dirty = 1;
        dock->dock_rect_dirty = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (!changed)
        return;

    dock_disarm_hover_watchdog(dock);
    if (tip_out != NULL)
        (void)HSUISurfaceWindowHide(tip_out);
    if (ctx_out != NULL) {
        (void)HSUISurfaceWindowHide(ctx_out);
        dock_overlay_close_async(dock, DOCK_OVERLAY_CTX, close_ctx_gen);
    }
    if (stack_out != NULL) {
        (void)HSUISurfaceWindowHide(stack_out);
        dock_overlay_close_async(dock, DOCK_OVERLAY_STACK, close_stack_gen);
    }
    dock_render(dock);
    fprintf(stderr, "DOCK: display changed %dx%d scale=%.1f rect=(%d,%d %dx%d)\n", dock->disp_w,
            dock->disp_h, dock->backing_scale, dock->metrics.dock_x, dock->metrics.dock_y,
            dock->metrics.dock_w, dock->metrics.dock_h);
}

typedef struct dock_ev_ctx {
    dock_state_t *dock;
    uint32_t last_wl_hash;
    int have_wl_hash;
} dock_ev_ctx_t;

static void dock_ev_on_restart(void *vctx) {
    (void)vctx;
    fprintf(stderr, "DOCK: SkyLightServer restarted; exiting for clean launchd respawn\n");
    g_dock_stop = 1;
}

static int dock_ev_on_sigchld(void *vctx) {
    (void)vctx;
    return dock_reap_children();
}

static void dock_ev_on_proc_exit(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    int wl_ok = (dock_sls_win_list(dock, &wl) == 0);
    int rebuilt = 0;
    (void)dock_apply_win_list_query(dock, wl_ok, &wl, 0, 0, &rebuilt);
    if (wl_ok) {
        ctx->last_wl_hash = hash_win_list(&wl);
        ctx->have_wl_hash = 1;
        dock_watch_running_tiles(dock);
    }
    if (rebuilt)
        dock_render(dock);
}

static void dock_ev_on_win_list(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    if (dock_sls_win_list(dock, &wl) != 0) {
        dock_schedule_retry(dock, DOCK_DIRTY_WIN_LIST);
        return;
    }
    dock_clear_retry(dock, DOCK_DIRTY_WIN_LIST);
    uint32_t h = hash_win_list(&wl);
    if (!ctx->have_wl_hash || h != ctx->last_wl_hash) {
        ctx->last_wl_hash = h;
        ctx->have_wl_hash = 1;
        int rebuilt = 0;
        (void)dock_apply_win_list_query(dock, 1, &wl, 0, 0, &rebuilt);
        dock_watch_running_tiles(dock);
        if (rebuilt)
            dock_render(dock);
    }
}

static void dock_ev_on_display(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    int nw = 0, nh = 0;
    double nsc = 1.0;
    if (dock_query_display_geometry(dock, &nw, &nh, &nsc, 500) == 0) {
        dock_clear_retry(dock, DOCK_DIRTY_DISPLAY);
        dock_handle_display_change(dock, nw, nh, nsc);
    } else {
        dock_schedule_retry(dock, DOCK_DIRTY_DISPLAY);
    }
}

static void dock_ev_on_hover_watchdog(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    int hover_active = 0, ctx_open = 0, stack_open = 0, screen_locked = 0;
    pthread_mutex_lock(&dock->lock);
    hover_active = dock->hover_active;
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    screen_locked = dock->screen_locked;
    pthread_mutex_unlock(&dock->lock);
    if (!hover_active || ctx_open || stack_open || screen_locked)
        return;

    int qx = 0, qy = 0;
    if (dock_query_cursor(dock, &qx, &qy) != 0)
        return;

    int cleared = 0;
    int still_hover = 0;
    pthread_mutex_lock(&dock->lock);
    dock->cur_x = qx;
    dock->cur_y = qy;
    if (dock->hover_active && !dock_in_band_locked(dock, qx, qy)) {
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
        cleared = 1;
    }
    still_hover = dock->hover_active;
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    screen_locked = dock->screen_locked;
    pthread_mutex_unlock(&dock->lock);

    dock_sync_hover_watchdog(dock, still_hover, ctx_open, stack_open, screen_locked);
    if (cleared)
        dock_render(dock);
}

static void dock_ev_on_theme(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    HSUITheme next_theme;
    memset(&next_theme, 0, sizeof(next_theme));
    int have_pending = 0;

    pthread_mutex_lock(&dock->lock);
    if (dock->has_pending_observer_theme && dock->pending_observer_theme.valid) {
        next_theme = dock->pending_observer_theme;
        dock->has_pending_observer_theme = 0;
        have_pending = 1;
    }
    pthread_mutex_unlock(&dock->lock);

    if (!have_pending)
        dock_load_live_theme(&next_theme);

    int changed = 0, ctx_open = 0, stack_open = 0;
    int cur_dark = 0;
    char cur_theme_id[CUI_HARMONY_THEME_ID_MAX] = {0};
    uint32_t cur_acc = 0, cur_blur = 0;

    pthread_mutex_lock(&dock->lock);
    if (memcmp(&dock->theme, &next_theme, sizeof(next_theme)) != 0 || dock->theme_gen == 0) {
        dock_apply_theme_to_state_locked(dock, &next_theme);
        dock->last_icon_hash = 0;
        changed = 1;
    }
    cur_dark = dock->dark_mode;
    snprintf(cur_theme_id, sizeof(cur_theme_id), "%s", dock->theme_id);
    cur_acc = dock->harmony_accent;
    cur_blur = dock->harmony_blur;
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    pthread_mutex_unlock(&dock->lock);

    if (!changed)
        return;

    dock_render(dock);
    if (ctx_open)
        dock_render_ctx(dock);
    if (stack_open)
        dock_render_stack(dock);
    fprintf(stderr, "DOCK: Harmony theme updated dark=%d theme=%s accent=%u blur=%u\n", cur_dark,
            cur_theme_id, cur_acc, cur_blur);
}

static void dock_ev_on_hover_flush(void *vctx) {
    /* Pointer events only wake the runloop; the single 60 Hz frame clock in
     * main() decides when to query the cursor, step animations, and redraw. */
    (void)vctx;
}

static void dock_ev_on_overlay_dismiss(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    HSUISurfaceWindow *ctx_out = NULL;
    HSUISurfaceWindow *stack_out = NULL;
    HSUISurfaceWindow *tip_out = NULL;
    HSUISurfaceWindow *confirm_out = NULL;
    HSUISurfaceWindow *drag_out = NULL;
    int need_render = 0;

    pthread_mutex_lock(&dock->lock);
    uint64_t dismiss_ctx = dock->pending_dismiss_ctx_gen;
    uint64_t dismiss_stack = dock->pending_dismiss_stack_gen;
    int dismiss_tip = dock->pending_dismiss_tip;
    int dismiss_confirm = dock->pending_dismiss_confirm;
    int dismiss_drag = dock->pending_dismiss_drag;
    dock->pending_dismiss_ctx_gen = 0;
    dock->pending_dismiss_stack_gen = 0;
    dock->pending_dismiss_tip = 0;
    dock->pending_dismiss_confirm = 0;
    dock->pending_dismiss_drag = 0;

    if (dismiss_ctx != 0u && dock->ctx_open && dock->ctx_open_gen == dismiss_ctx) {
        dock->ctx_open = 0;
        dock->ctx_needs_order_out = 0;
        dock->ctx_tile_idx = -1;
        dock->ctx_hover_row = -1;
        dock->ctx_state.hoveredIndex = -1;
        dock->sub_open = 0;
        dock->sub_hover_row = -1;
        dock->sub_state.hoveredIndex = -1;
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
        ctx_out = dock->ctx_win;
        need_render = 1;
    }
    if (dismiss_stack != 0u && dock->stack_open && dock->stack_open_gen == dismiss_stack) {
        dock->stack_open = 0;
        dock->stack_hover_idx = -1;
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
        stack_out = dock->stack_win;
        need_render = 1;
    }
    if (dismiss_tip && dock->tip_visible && dock->tip_win != NULL) {
        dock->tip_visible = 0;
        dock->hover_active = 0;
        dock->hover_local_axis = -1;
        dock->hover_idx = -1;
        dock_anim_cancel_hover(&dock->anim);
        tip_out = dock->tip_win;
        need_render = 1;
    }
    if (dismiss_confirm && dock->confirm_win != NULL) {
        dock->confirm_open = 0;
        dock->confirm_hover_btn = 0;
        confirm_out = dock->confirm_win;
    }
    if (dismiss_drag && dock->drag_win != NULL) {
        drag_out = dock->drag_win;
    }
    pthread_mutex_unlock(&dock->lock);

    if (ctx_out != NULL) {
        if (dock->sub_win != NULL)
            (void)HSUISurfaceWindowHide(dock->sub_win);
        (void)HSUISurfaceWindowHide(ctx_out);
    }
    if (stack_out != NULL)
        (void)HSUISurfaceWindowHide(stack_out);
    if (tip_out != NULL)
        (void)HSUISurfaceWindowHide(tip_out);
    if (confirm_out != NULL)
        (void)HSUISurfaceWindowHide(confirm_out);
    if (drag_out != NULL)
        (void)HSUISurfaceWindowHide(drag_out);
    if (need_render) {
        dock_disarm_hover_watchdog(dock);
        dock_render(dock);
    }
}

static void dock_ev_on_render(void *vctx) {
    dock_ev_ctx_t *ctx = (dock_ev_ctx_t *)vctx;
    dock_state_t *dock = ctx->dock;
    int ctx_open = 0, stack_open = 0;
    pthread_mutex_lock(&dock->lock);
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    pthread_mutex_unlock(&dock->lock);
    dock_render(dock);
    if (ctx_open)
        dock_render_ctx(dock);
    if (stack_open)
        dock_render_stack(dock);
}

static void dock_hsui_theme_cb(const HSUITheme *updatedTheme, void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    if (!dock || !updatedTheme || !updatedTheme->valid)
        return;
    pthread_mutex_lock(&dock->lock);
    dock->pending_observer_theme = *updatedTheme;
    dock->has_pending_observer_theme = 1;
    pthread_mutex_unlock(&dock->lock);
    dock_signal_event(dock, DOCK_DIRTY_THEME);
}

static void dock_state_init_instance(dock_state_t *dock) {
    memset(dock, 0, sizeof(*dock));
    pthread_mutex_init(&dock->lock, NULL);
    pthread_mutex_init(&dock->icon_cache_lock, NULL);
    dock->disp_w = 1280;
    dock->disp_h = 800;
    dock->backing_scale = 1.0;
    dock->orientation = DOCK_ORIENT_BOTTOM;
    dock->hover_local_axis = -1;
    dock->hover_idx = -1;
    dock->press_idx = -1;
    dock_press_reset(&dock->press_state);
    dock_drag_init(&dock->drag);
    dock_prefs_init_defaults(&dock->prefs);
    dock_autohide_init(&dock->autohide, 0);
    dock->trash_watch_fd = -1;
    (void)dock_trash_dir_path(dock->trash_dir, sizeof(dock->trash_dir));
    dock->trash_item_count = dock_trash_count_items(dock->trash_dir);
    dock->ctx_tile_idx = -1;
    dock->ctx_hover_row = -1;
    dock->stack_hover_idx = -1;
    dock->sig_pipe[0] = -1;
    dock->sig_pipe[1] = -1;
    dock_anim_init(&dock->anim);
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

    int lock_fd = -1;
    if (!dock_acquire_single_instance_lock(&lock_fd)) {
        fprintf(stderr, "DOCK: another instance is already running; exiting (pid=%d)\n",
                (int)getpid());
        return 0;
    }

    dock_state_t *dock = (dock_state_t *)calloc(1, sizeof(dock_state_t));
    if (!dock)
        return 1;
    dock_state_init_instance(dock);
    g_sig_dock = dock;

    dock->proc_pidpath_fn = (int (*)(int, void *, uint32_t))dlsym(RTLD_DEFAULT, "proc_pidpath");
    dock_init_coreui_once();

    /* Load persisted minimized window metadata so Dock restarts preserve minimized tiles. */
    {
        char cpath[256];
        snprintf(cpath, sizeof(cpath), "/tmp/dock-minimized-%u.tsv", (unsigned)getuid());
        dock->min_cache_count =
            dock_minimized_cache_load(cpath, dock->min_cache, DOCK_MAX_MINIMIZED_CACHE);
    }

    /* Wait for CARenderServer bootstrap without fixed usleep(). */
    for (int i = 0; i < 40 && !g_dock_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &dock->carender) ==
                KERN_SUCCESS &&
            dock->carender != MACH_PORT_NULL)
            break;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
    }
    if (dock->carender == MACH_PORT_NULL) {
        fprintf(stderr, "DOCK: CARenderServer unavailable; exiting\n");
        free(dock);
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

    int disp_ready = dock_wait_for_display_ready(dock, 30000, 150);

    dock->cid = SLSMainConnectionID();
    if (dock->cid == 0) {
        free(dock);
        return 1;
    }

    int need_display_retry = 0;
    if (disp_ready != 0) {
        int pw = 0, ph = 0;
        double psc = 1.0;
        if (dock_query_display_geometry(dock, &pw, &ph, &psc, 2000) == 0) {
            dock->disp_w = pw;
            dock->disp_h = ph;
            dock->backing_scale = psc;
        } else {
            need_display_retry = 1;
        }
    } else {
        double live_sc = 1.0;
        if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &live_sc) == kSLSErrorSuccess &&
            live_sc >= 1.0) {
            dock->backing_scale = hm_clamp_scale(live_sc);
        }
    }

    HSUITheme init_theme;
    dock_load_live_theme(&init_theme);
    pthread_mutex_lock(&dock->lock);
    dock_apply_theme_to_state_locked(dock, &init_theme);
    dock_update_metrics_locked(dock);
    int init_x = dock->metrics.dock_x;
    int init_y = dock->metrics.dock_y;
    int init_w = dock->metrics.dock_w;
    int init_h = dock->metrics.dock_h;
    int init_pill_y = init_y + dock->metrics.pill_y_local;
    int init_pill_h = dock->metrics.pill_h_px;
    double init_sc = hm_clamp_scale(dock->backing_scale);
    pthread_mutex_unlock(&dock->lock);

    dock->pill_win =
        dock_create_surface_window(dock, HM_SHELL_SURFACE_DOCK, HM_WIN_LEVEL_DOCK, init_x,
                                   init_pill_y, init_w, init_pill_h, init_sc, false, &init_theme);
    if (dock->pill_win != NULL) {
        dock->pill_x = init_x;
        dock->pill_y = init_pill_y;
        dock->pill_w = init_w;
        dock->pill_h = init_pill_h;
        dock->pill_scale_applied = init_sc;
    }

    dock->icon_win =
        dock_create_surface_window(dock, HM_SHELL_SURFACE_DOCK, HM_WIN_LEVEL_DOCK + 1, init_x,
                                   init_y, init_w, init_h, init_sc, true, &init_theme);
    if (dock->icon_win == NULL) {
        free(dock);
        return 1;
    }
    dock->wid = (CGSWindowID)HSUISurfaceWindowGetWindowID(dock->icon_win);
    if (dock->wid == 0) {
        free(dock);
        return 1;
    }

    dock_event_loop_init(&dock->event_loop);
    dock->main_rl = CFRunLoopGetCurrent();
    {
        CFRunLoopSourceContext sctx;
        memset(&sctx, 0, sizeof(sctx));
        sctx.perform = dock_wake_source_perform;
        dock->wake_source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &sctx);
        if (dock->wake_source != NULL)
            CFRunLoopAddSource(dock->main_rl, dock->wake_source, kCFRunLoopDefaultMode);
    }
    CFFileDescriptorRef sig_cfd = NULL;
    if (pipe(dock->sig_pipe) == 0) {
        (void)fcntl(dock->sig_pipe[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(dock->sig_pipe[1], F_SETFD, FD_CLOEXEC);
        (void)fcntl(dock->sig_pipe[0], F_SETFL, O_NONBLOCK);
        (void)fcntl(dock->sig_pipe[1], F_SETFL, O_NONBLOCK);
        g_sig_pipe_wr = dock->sig_pipe[1];
        CFFileDescriptorContext fdctx;
        memset(&fdctx, 0, sizeof(fdctx));
        sig_cfd = CFFileDescriptorCreate(kCFAllocatorDefault, dock->sig_pipe[0], false,
                                         dock_sig_pipe_cb, &fdctx);
        if (sig_cfd) {
            CFFileDescriptorEnableCallBacks(sig_cfd, kCFFileDescriptorReadCallBack);
            CFRunLoopSourceRef fdsrc =
                CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, sig_cfd, 0);
            if (fdsrc) {
                CFRunLoopAddSource(dock->main_rl, fdsrc, kCFRunLoopDefaultMode);
                CFRelease(fdsrc);
            }
        }
    }

    dock->proc_watcher = dock_proc_watcher_create(dock_on_proc_exit, dock);
    dock->notify_q = dispatch_queue_create("org.edenos.dock.notify", DISPATCH_QUEUE_SERIAL);
    int tok_winlist = NOTIFY_TOKEN_INVALID;
    int tok_menubar = NOTIFY_TOKEN_INVALID;
    int tok_display = NOTIFY_TOKEN_INVALID;
    int tok_theme = NOTIFY_TOKEN_INVALID;
    int tok_restart = NOTIFY_TOKEN_INVALID;
    int tok_prefs = NOTIFY_TOKEN_INVALID;

    if (dock->notify_q != NULL) {
        (void)notify_register_dispatch(CA_WINDOW_LIST_NOTIFY_NAME, &tok_winlist, dock->notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(dock, DOCK_DIRTY_WIN_LIST);
                                       });
        (void)notify_register_dispatch(CA_MENUBAR_STATE_NOTIFY_NAME, &tok_menubar, dock->notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(dock, DOCK_DIRTY_MENUBAR);
                                       });
        (void)notify_register_dispatch(CA_DISPLAY_GEOMETRY_NOTIFY_NAME, &tok_display,
                                       dock->notify_q, ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(dock, DOCK_DIRTY_DISPLAY);
                                       });
        dock->theme_observer = HSUIThemeObserverCreate(dock->notify_q, dock_hsui_theme_cb, dock);
        if (dock->theme_observer == NULL) {
            (void)notify_register_dispatch(HSUI_THEME_CHANGED_NOTIFICATION, &tok_theme,
                                           dock->notify_q, ^(int tok) {
                                               (void)tok;
                                               dock_signal_event(dock, DOCK_DIRTY_THEME);
                                           });
        }
        (void)notify_register_dispatch("org.edenos.skylight.serverRestarted", &tok_restart,
                                       dock->notify_q, ^(int tok) {
                                           (void)tok;
                                           dock_signal_event(dock, DOCK_DIRTY_RESTART);
                                       });
        (void)notify_register_dispatch(DOCK_PREFS_CHANGED_NOTIFY, &tok_prefs, dock->notify_q,
                                       ^(int tok) {
                                           (void)tok;
                                           pthread_mutex_lock(&dock->lock);
                                           dock_reload_prefs_locked(dock);
                                           dock_rebuild_tiles_locked(
                                               dock, dock->has_last_win_list ? &dock->last_win_list
                                                                             : NULL);
                                           pthread_mutex_unlock(&dock->lock);
                                           dock_signal_event(dock, DOCK_DIRTY_RENDER);
                                       });
        dispatch_sync(dock->notify_q, ^{
            dock->overlay_bridge = dock_overlay_bridge_create(
                dock->notify_q, NULL, HSUI_OVERLAY_OPENED_TOPIC, CA_SHIELD_STATE_NOTIFY_NAME,
                HSUI_INPUT_GRAB_DISMISSED_TOPIC, dock_on_overlay_dismiss,
                dock_on_lock_state_changed, dock);
            if (dock->overlay_bridge && dock_overlay_bridge_is_locked(dock->overlay_bridge)) {
                pthread_mutex_lock(&dock->lock);
                dock->screen_locked = 1;
                pthread_mutex_unlock(&dock->lock);
            }
        });
    }

    if (need_display_retry)
        dock_schedule_retry(dock, DOCK_DIRTY_DISPLAY);

    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    int init_wl_ok = (dock_sls_win_list(dock, &wl) == 0);
    (void)dock_apply_win_list_query(dock, init_wl_ok, &wl, 0, 1, NULL);
    pthread_mutex_lock(&dock->lock);
    dock_autohide_init(&dock->autohide, dock->prefs.autohide);
    pthread_mutex_unlock(&dock->lock);
    if (init_wl_ok)
        dock_watch_running_tiles(dock);
    dock_render(dock);

    fprintf(stderr,
            "DOCK: ready pid=%d rect=(%d,%d %dx%d) disp=%dx%d tiles=%d dark=%d scale=%.1f\n",
            (int)getpid(), dock->metrics.dock_x, dock->metrics.dock_y, dock->metrics.dock_w,
            dock->metrics.dock_h, dock->disp_w, dock->disp_h, dock->tile_count, dock->dark_mode,
            dock->backing_scale);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(dist, dock, dock_theme_changed_cb,
                                        CFSTR("AppleInterfaceThemeChangedNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    dock_ipc_thread_arg_t ipc_arg = {.dock = dock, .svc = svc};
    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, dock_ipc_thread, &ipc_arg);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, dock_hid_cb, dock, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                  kCFRunLoopDefaultMode);
    }
    dock_ext_drag_start(dock);
    dock_trash_watch_start(dock);

    dock_ev_ctx_t ev_ctx;
    memset(&ev_ctx, 0, sizeof(ev_ctx));
    ev_ctx.dock = dock;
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

    /* Single 60 Hz frame-time driven main loop: zero fixed sleeps, zero idle wakeups.
     * Pointer events only set pointer_dirty; this single frame clock decides when
     * to read SkyLightServer's cursor (at most once per frame), step animations, and draw. */
    while (!g_dock_stop) {
        uint64_t now_ns = dock_anim_now_ns();
        uint64_t now_ms = now_ns / 1000000ULL;

        (void)dock_event_loop_tick_timers(&dock->event_loop, now_ms);
        if (dock_event_loop_peek(&dock->event_loop) == 0) {
            double frame_timeout = DOCK_ANIM_IDLE_SEC;
            pthread_mutex_lock(&dock->lock);
            double anim_t = dock_anim_next_timeout_sec(&dock->anim, now_ns);
            frame_timeout = anim_t;
            if (dock->pointer_dirty || dock_drag_is_active(&dock->drag) ||
                dock_autohide_is_active(&dock->autohide)) {
                double ptr_t = 0.0;
                if (dock->next_frame_tick_ns != 0 && now_ns < dock->next_frame_tick_ns) {
                    ptr_t = (double)(dock->next_frame_tick_ns - now_ns) / 1e9;
                    if (ptr_t > DOCK_ANIM_FRAME_SEC)
                        ptr_t = DOCK_ANIM_FRAME_SEC;
                }
                if (ptr_t < frame_timeout)
                    frame_timeout = ptr_t;
            }
            pthread_mutex_unlock(&dock->lock);

            double loop_timeout = dock_event_loop_next_timeout_sec(&dock->event_loop, 0, 0, now_ms);
            double slice = (frame_timeout < loop_timeout) ? frame_timeout : loop_timeout;
            if (slice > 0.0)
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, slice, true);
        }
        if (g_dock_stop)
            break;

        now_ns = dock_anim_now_ns();
        now_ms = now_ns / 1000000ULL;
        (void)dock_event_loop_tick_timers(&dock->event_loop, now_ms);
        if (dock_event_loop_dispatch(&dock->event_loop, &ev_ops, &ev_ctx) < 0)
            break;
        if (g_dock_stop)
            break;

        /* Single 60 Hz frame clock: sample cursor (at most once per frame), step
         * animations, and redraw only if visual state changed. */
        int do_pointer = 0;
        pthread_mutex_lock(&dock->lock);
        if (dock->pointer_dirty &&
            (dock->next_frame_tick_ns == 0 || now_ns >= dock->next_frame_tick_ns)) {
            dock->pointer_dirty = 0;
            do_pointer = 1;
        }
        pthread_mutex_unlock(&dock->lock);

        bool ptr_changed = false;
        if (do_pointer) {
            int qx = 0, qy = 0;
            if (dock_query_cursor(dock, &qx, &qy) == 0) {
                ptr_changed = dock_process_pointer_frame(dock, qx, qy, now_ns);
            } else {
                /* Cursor query failed transiently: keep pointer_dirty set and retry next frame. */
                pthread_mutex_lock(&dock->lock);
                dock->pointer_dirty = 1;
                pthread_mutex_unlock(&dock->lock);
            }
        }

        bool anim_changed = false;
        bool drag_changed = false;
        bool autohide_changed = false;
        bool bounce_done = false;
        int spring_tile_idx = -1;
        bool stepped_or_sampled = (do_pointer != 0);
        pthread_mutex_lock(&dock->lock);
        if (dock_anim_is_active(&dock->anim) &&
            (dock->anim.next_frame_ns == 0 || now_ns >= dock->anim.next_frame_ns)) {
            anim_changed = dock_anim_step(&dock->anim, now_ns, &bounce_done);
            stepped_or_sampled = true;
        }
        if (dock_drag_is_active(&dock->drag) &&
            (dock->next_frame_tick_ns == 0 || now_ns >= dock->next_frame_tick_ns)) {
            drag_changed = dock_drag_step(&dock->drag, DOCK_ANIM_FRAME_SEC, now_ns,
                                          &spring_tile_idx);
            stepped_or_sampled = true;
        }
        if (dock_autohide_is_active(&dock->autohide) &&
            (dock->next_frame_tick_ns == 0 || now_ns >= dock->next_frame_tick_ns)) {
            autohide_changed = dock_autohide_step(&dock->autohide, DOCK_ANIM_FRAME_SEC, now_ns);
            if (autohide_changed)
                dock->dock_bounds_dirty = 1;
            stepped_or_sampled = true;
        }
        if (stepped_or_sampled) {
            dock->next_frame_tick_ns = now_ns + DOCK_ANIM_FRAME_NS;
        } else if (!dock->pointer_dirty && !dock_anim_is_active(&dock->anim) &&
                   !dock_drag_is_active(&dock->drag) && !dock_autohide_is_active(&dock->autohide)) {
            dock->next_frame_tick_ns = 0;
        }
        pthread_mutex_unlock(&dock->lock);

        if (spring_tile_idx >= 0)
            dock_open_stack_for_tile(dock, spring_tile_idx);
        if (ptr_changed || anim_changed || drag_changed || autohide_changed || bounce_done)
            dock_render(dock);
        if (bounce_done)
            fprintf(stderr, "DOCK: launch bounce finished\n");
    }

    if (dock->theme_observer != NULL) {
        HSUIThemeObserverDestroy(dock->theme_observer);
        dock->theme_observer = NULL;
    }
    if (tok_winlist != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_winlist);
    if (tok_menubar != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_menubar);
    if (tok_display != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_display);
    if (tok_theme != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_theme);
    if (tok_restart != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_restart);
    if (tok_prefs != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(tok_prefs);
    if (dock->notify_q != NULL) {
        dispatch_sync(dock->notify_q, ^{
            if (dock->overlay_bridge != NULL) {
                dock_overlay_bridge_destroy(dock->overlay_bridge);
                dock->overlay_bridge = NULL;
            }
        });
    }
    if (dock->proc_watcher) {
        dock_proc_watcher_destroy(dock->proc_watcher);
        dock->proc_watcher = NULL;
    }
    if (dock->wake_source != NULL) {
        CFRunLoopSourceInvalidate(dock->wake_source);
        CFRelease(dock->wake_source);
        dock->wake_source = NULL;
    }
    if (sig_cfd != NULL) {
        CFFileDescriptorInvalidate(sig_cfd);
        CFRelease(sig_cfd);
    }
    g_sig_pipe_wr = -1;
    g_sig_dock = NULL;
    if (dock->sig_pipe[0] >= 0)
        close(dock->sig_pipe[0]);
    if (dock->sig_pipe[1] >= 0)
        close(dock->sig_pipe[1]);
    dock_event_loop_destroy(&dock->event_loop);

    dock_trash_watch_stop(dock);
    dock_ext_drag_stop(dock);
    if (dock->drag_win != NULL)
        HSUISurfaceWindowDestroy(dock->drag_win);
    if (dock->confirm_win != NULL)
        HSUISurfaceWindowDestroy(dock->confirm_win);
    if (dock->tip_win != NULL)
        HSUISurfaceWindowDestroy(dock->tip_win);
    if (dock->sub_win != NULL)
        HSUISurfaceWindowDestroy(dock->sub_win);
    if (dock->ctx_win != NULL)
        HSUISurfaceWindowDestroy(dock->ctx_win);
    if (dock->stack_win != NULL)
        HSUISurfaceWindowDestroy(dock->stack_win);
    if (dock->pill_win != NULL)
        HSUISurfaceWindowDestroy(dock->pill_win);
    if (dock->icon_win != NULL)
        HSUISurfaceWindowDestroy(dock->icon_win);
    for (int i = 0; i < DOCK_MAX_TILES; i++) {
        free(dock->refl_cache[i].pixels);
        dock->refl_cache[i].pixels = NULL;
    }

    pthread_mutex_destroy(&dock->lock);
    pthread_mutex_destroy(&dock->icon_cache_lock);
    free(dock);
    if (lock_fd >= 0)
        close(lock_fd);
    return 0;
}
