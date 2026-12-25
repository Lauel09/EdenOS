/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_EVENT_LOOP_H
#define DOCK_EVENT_LOOP_H

#include <pthread.h>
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
    DOCK_DIRTY_OVERLAY_DISMISS = 1u << 10,
    DOCK_DIRTY_HOVER_CHECK = 1u << 11
};

#define DOCK_RETRY_BASE_MS 100ULL
#define DOCK_RETRY_MAX_MS 2000ULL
#define DOCK_HOVER_STALE_MS 1500ULL
#define DOCK_RETRY_SLOT_COUNT 2

typedef struct dock_retry_slot {
    int active;
    uint32_t dirty_bit;
    uint64_t next_fire_ms;
    uint64_t backoff_ms;
    uint32_t attempts;
} dock_retry_slot_t;

typedef struct dock_event_loop {
    _Atomic uint32_t pending_bits;
    pthread_mutex_t timer_lock;
    int timer_lock_inited;
    dock_retry_slot_t retries[DOCK_RETRY_SLOT_COUNT];
    int hover_watchdog_active;
    uint64_t hover_watchdog_deadline_ms;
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
    void (*on_hover_watchdog)(void *ctx);
} dock_event_ops_t;

void dock_event_loop_init(dock_event_loop_t *loop);
void dock_event_loop_destroy(dock_event_loop_t *loop);

/* Thread-safe / async-signal-safe dirty flag raise. Returns previous pending mask. */
uint32_t dock_event_loop_mark(dock_event_loop_t *loop, uint32_t bits);

/* Atomically drains and returns all pending dirty flags. */
uint32_t dock_event_loop_take(dock_event_loop_t *loop);

/* Non-destructive snapshot of pending dirty flags. */
uint32_t dock_event_loop_peek(const dock_event_loop_t *loop);

/* One-shot exponential-backoff retry timers for failed SkyLight queries
 * (DOCK_DIRTY_WIN_LIST and DOCK_DIRTY_DISPLAY). Zero timers when idle. */
void dock_event_loop_schedule_retry(dock_event_loop_t *loop, uint32_t dirty_bit, uint64_t now_ms);
void dock_event_loop_clear_retry(dock_event_loop_t *loop, uint32_t dirty_bit);
int dock_event_loop_has_pending_retry(dock_event_loop_t *loop, uint32_t dirty_bit);

/* One-shot 1.5s hover watchdog timer (armed only while hover is active and
 * no context menu or stack popover is open). Zero idle cost. */
void dock_event_loop_arm_hover_watchdog(dock_event_loop_t *loop, uint64_t now_ms);
void dock_event_loop_disarm_hover_watchdog(dock_event_loop_t *loop);
int dock_event_loop_hover_watchdog_armed(dock_event_loop_t *loop);

/* Fires any due one-shot retry or hover-watchdog timers at now_ms, raising
 * their dirty bits in pending_bits. Returns bitmask of fired bits. */
uint32_t dock_event_loop_tick_timers(dock_event_loop_t *loop, uint64_t now_ms);

/* Legacy helper: 0.016s while animating/hovering, 60.0s when idle. */
double dock_event_loop_timeout_sec(int bounce_active, int hover_pending);

/* Returns the exact CFRunLoop wait timeout in seconds, accounting for any
 * armed one-shot retry or hover-watchdog timer. Returns 60.0s when idle. */
double dock_event_loop_next_timeout_sec(dock_event_loop_t *loop, int bounce_active,
                                        int hover_pending, uint64_t now_ms);

/* Dispatches all currently pending dirty flags through ops.
 * Returns 0 when idle (no ops invoked), 1 when work ran, -1 on server restart. */
int dock_event_loop_dispatch(dock_event_loop_t *loop, const dock_event_ops_t *ops, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_EVENT_LOOP_H */
