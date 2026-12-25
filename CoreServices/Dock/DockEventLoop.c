/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockEventLoop.h"

#include <stddef.h>

void dock_event_loop_init(dock_event_loop_t *loop) {
    if (!loop)
        return;
    atomic_init(&loop->pending_bits, 0u);
}

uint32_t dock_event_loop_mark(dock_event_loop_t *loop, uint32_t bits) {
    if (!loop || bits == 0u)
        return 0u;
    return atomic_fetch_or_explicit(&loop->pending_bits, bits, memory_order_release);
}

uint32_t dock_event_loop_take(dock_event_loop_t *loop) {
    if (!loop)
        return 0u;
    return atomic_exchange_explicit(&loop->pending_bits, 0u, memory_order_acq_rel);
}

uint32_t dock_event_loop_peek(const dock_event_loop_t *loop) {
    if (!loop)
        return 0u;
    return atomic_load_explicit(&loop->pending_bits, memory_order_acquire);
}

double dock_event_loop_timeout_sec(int bounce_active, int hover_pending) {
    if (bounce_active || hover_pending)
        return 0.016;
    return 60.0;
}

int dock_event_loop_dispatch(dock_event_loop_t *loop, const dock_event_ops_t *ops, void *ctx) {
    uint32_t bits = dock_event_loop_take(loop);
    if (bits == 0u || !ops)
        return 0;

    if ((bits & DOCK_DIRTY_RESTART) != 0u) {
        if (ops->on_server_restart)
            ops->on_server_restart(ctx);
        return -1;
    }

    int need_wl =
        ((bits & (DOCK_DIRTY_WIN_LIST | DOCK_DIRTY_MENUBAR | DOCK_DIRTY_IPC_BADGE)) != 0u);
    int did_render = 0;

    if ((bits & DOCK_DIRTY_SIGCHLD) != 0u && ops->on_sigchld) {
        if (ops->on_sigchld(ctx) > 0)
            need_wl = 1;
    }

    if ((bits & DOCK_DIRTY_PROC_EXIT) != 0u) {
        if (ops->on_proc_exit)
            ops->on_proc_exit(ctx);
        need_wl = 1;
    }

    if ((bits & DOCK_DIRTY_OVERLAY_DISMISS) != 0u && ops->on_overlay_dismiss) {
        ops->on_overlay_dismiss(ctx);
        did_render = 1;
    }

    if ((bits & DOCK_DIRTY_DISPLAY) != 0u && ops->on_display_changed) {
        ops->on_display_changed(ctx);
        did_render = 1;
    }

    if ((bits & DOCK_DIRTY_THEME) != 0u && ops->on_theme_changed) {
        ops->on_theme_changed(ctx);
        did_render = 1;
    }

    if (need_wl && ops->on_window_list_changed) {
        ops->on_window_list_changed(ctx);
        did_render = 1;
    }

    if ((bits & DOCK_DIRTY_HOVER) != 0u && ops->on_hover_flush) {
        ops->on_hover_flush(ctx);
        did_render = 1;
    }

    if ((bits & DOCK_DIRTY_RENDER) != 0u && !did_render && ops->on_render) {
        ops->on_render(ctx);
    }

    return 1;
}
