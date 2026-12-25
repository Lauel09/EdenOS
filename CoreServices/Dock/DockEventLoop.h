/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_EVENT_LOOP_H
#define DOCK_EVENT_LOOP_H

#include <stdatomic.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Coalesced event-driven dirty flags for the Dock main loop.
 * Idle wakes see bits == 0 and perform zero SkyLight calls and zero disk reads. */
enum {
    DOCK_DIRTY_WIN_LIST = 1u << 0,
    DOCK_DIRTY_MENUBAR = 1u << 1,
    DOCK_DIRTY_DISPLAY = 1u << 2,
    DOCK_DIRTY_THEME = 1u << 3,
    DOCK_DIRTY_PROC_EXIT = 1u << 4,
    DOCK_DIRTY_RESTART = 1u << 5,
    DOCK_DIRTY_HOVER = 1u << 6,
    DOCK_DIRTY_RENDER = 1u << 7,
    DOCK_DIRTY_IPC_BADGE = 1u << 8,
    DOCK_DIRTY_SIGCHLD = 1u << 9,
    DOCK_DIRTY_OVERLAY_DISMISS = 1u << 10
};

typedef struct dock_event_loop {
    _Atomic uint32_t pending_bits;
} dock_event_loop_t;

typedef struct dock_event_ops {
    void (*on_server_restart)(void *ctx);
    int (*on_sigchld)(void *ctx); /* returns count of reaped children */
    void (*on_proc_exit)(void *ctx);
    void (*on_display_changed)(void *ctx);
    void (*on_theme_changed)(void *ctx);
    void (*on_window_list_changed)(void *ctx);
    void (*on_hover_flush)(void *ctx);
    void (*on_overlay_dismiss)(void *ctx);
    void (*on_render)(void *ctx);
} dock_event_ops_t;

void dock_event_loop_init(dock_event_loop_t *loop);

/* Thread-safe / async-signal-safe dirty flag raise. Returns previous pending mask. */
uint32_t dock_event_loop_mark(dock_event_loop_t *loop, uint32_t bits);

/* Atomically drains and returns all pending dirty flags. */
uint32_t dock_event_loop_take(dock_event_loop_t *loop);

/* Non-destructive snapshot of pending dirty flags. */
uint32_t dock_event_loop_peek(const dock_event_loop_t *loop);

/* Returns the CFRunLoop timeout in seconds: 0.016s while animating/hovering,
 * 60.0s when idle so Dock sleeps without polling timers. */
double dock_event_loop_timeout_sec(int bounce_active, int hover_pending);

/* Dispatches all currently pending dirty flags through ops.
 * Returns 0 when idle (no ops invoked), 1 when work ran, -1 on server restart. */
int dock_event_loop_dispatch(dock_event_loop_t *loop, const dock_event_ops_t *ops, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_EVENT_LOOP_H */
