/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockEventLoop.h"

#include <stddef.h>
#include <string.h>

static int retry_slot_index(uint32_t dirty_bit) {
    if (dirty_bit == DOCK_DIRTY_WIN_LIST)
        return 0;
    if (dirty_bit == DOCK_DIRTY_DISPLAY)
        return 1;
    return -1;
}

void dock_event_loop_init(dock_event_loop_t *loop) {
    if (!loop)
        return;
    memset(loop, 0, sizeof(*loop));
    atomic_init(&loop->pending_bits, 0u);
    pthread_mutex_init(&loop->timer_lock, NULL);
    loop->timer_lock_inited = 1;
    loop->retries[0].dirty_bit = DOCK_DIRTY_WIN_LIST;
    loop->retries[1].dirty_bit = DOCK_DIRTY_DISPLAY;
}

void dock_event_loop_destroy(dock_event_loop_t *loop) {
    if (!loop)
        return;
    if (loop->timer_lock_inited) {
        pthread_mutex_destroy(&loop->timer_lock);
        loop->timer_lock_inited = 0;
    }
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

void dock_event_loop_schedule_retry(dock_event_loop_t *loop, uint32_t dirty_bit, uint64_t now_ms) {
    if (!loop || !loop->timer_lock_inited)
        return;
    int idx = retry_slot_index(dirty_bit);
    if (idx < 0)
        return;

    pthread_mutex_lock(&loop->timer_lock);
    dock_retry_slot_t *slot = &loop->retries[idx];
    if (slot->active) {
        /* Keep the earlier pending retry rather than pushing it out on duplicate failures. */
        uint64_t min_fire = now_ms + DOCK_RETRY_BASE_MS;
        if (min_fire < slot->next_fire_ms)
            slot->next_fire_ms = min_fire;
        pthread_mutex_unlock(&loop->timer_lock);
        return;
    }
    uint64_t next_backoff =
        (slot->backoff_ms == 0ULL) ? DOCK_RETRY_BASE_MS : (slot->backoff_ms * 2ULL);
    if (next_backoff > DOCK_RETRY_MAX_MS)
        next_backoff = DOCK_RETRY_MAX_MS;
    slot->backoff_ms = next_backoff;
    slot->next_fire_ms = now_ms + next_backoff;
    slot->active = 1;
    slot->attempts++;
    pthread_mutex_unlock(&loop->timer_lock);
}

void dock_event_loop_clear_retry(dock_event_loop_t *loop, uint32_t dirty_bit) {
    if (!loop || !loop->timer_lock_inited)
        return;
    int idx = retry_slot_index(dirty_bit);
    if (idx < 0)
        return;

    pthread_mutex_lock(&loop->timer_lock);
    dock_retry_slot_t *slot = &loop->retries[idx];
    slot->active = 0;
    slot->next_fire_ms = 0ULL;
    slot->backoff_ms = 0ULL;
    slot->attempts = 0u;
    pthread_mutex_unlock(&loop->timer_lock);
}

int dock_event_loop_has_pending_retry(dock_event_loop_t *loop, uint32_t dirty_bit) {
    if (!loop || !loop->timer_lock_inited)
        return 0;
    int idx = retry_slot_index(dirty_bit);
    if (idx < 0)
        return 0;

    pthread_mutex_lock(&loop->timer_lock);
    int active = loop->retries[idx].active;
    pthread_mutex_unlock(&loop->timer_lock);
    return active;
}

void dock_event_loop_arm_hover_watchdog(dock_event_loop_t *loop, uint64_t now_ms) {
    if (!loop || !loop->timer_lock_inited)
        return;
    pthread_mutex_lock(&loop->timer_lock);
    loop->hover_watchdog_active = 1;
    loop->hover_watchdog_deadline_ms = now_ms + DOCK_HOVER_STALE_MS;
    pthread_mutex_unlock(&loop->timer_lock);
}

void dock_event_loop_disarm_hover_watchdog(dock_event_loop_t *loop) {
    if (!loop || !loop->timer_lock_inited)
        return;
    pthread_mutex_lock(&loop->timer_lock);
    loop->hover_watchdog_active = 0;
    loop->hover_watchdog_deadline_ms = 0ULL;
    pthread_mutex_unlock(&loop->timer_lock);
}

int dock_event_loop_hover_watchdog_armed(dock_event_loop_t *loop) {
    if (!loop || !loop->timer_lock_inited)
        return 0;
    pthread_mutex_lock(&loop->timer_lock);
    int armed = loop->hover_watchdog_active;
    pthread_mutex_unlock(&loop->timer_lock);
    return armed;
}

uint32_t dock_event_loop_tick_timers(dock_event_loop_t *loop, uint64_t now_ms) {
    if (!loop || !loop->timer_lock_inited)
        return 0u;
    uint32_t fired = 0u;

    pthread_mutex_lock(&loop->timer_lock);
    for (int i = 0; i < DOCK_RETRY_SLOT_COUNT; i++) {
        dock_retry_slot_t *slot = &loop->retries[i];
        if (slot->active && now_ms >= slot->next_fire_ms) {
            slot->active = 0;
            fired |= slot->dirty_bit;
        }
    }
    if (loop->hover_watchdog_active && now_ms >= loop->hover_watchdog_deadline_ms) {
        loop->hover_watchdog_active = 0;
        loop->hover_watchdog_deadline_ms = 0ULL;
        fired |= DOCK_DIRTY_HOVER_CHECK;
    }
    pthread_mutex_unlock(&loop->timer_lock);

    if (fired != 0u)
        dock_event_loop_mark(loop, fired);
    return fired;
}

double dock_event_loop_timeout_sec(int bounce_active, int hover_pending) {
    if (bounce_active || hover_pending)
        return 0.016;
    return 60.0;
}

double dock_event_loop_next_timeout_sec(dock_event_loop_t *loop, int bounce_active,
                                        int hover_pending, uint64_t now_ms) {
    double timeout = dock_event_loop_timeout_sec(bounce_active, hover_pending);
    if (!loop || !loop->timer_lock_inited)
        return timeout;

    int have_deadline = 0;
    uint64_t earliest_ms = 0ULL;

    pthread_mutex_lock(&loop->timer_lock);
    for (int i = 0; i < DOCK_RETRY_SLOT_COUNT; i++) {
        if (loop->retries[i].active) {
            uint64_t d = loop->retries[i].next_fire_ms;
            if (!have_deadline || d < earliest_ms) {
                earliest_ms = d;
                have_deadline = 1;
            }
        }
    }
    if (loop->hover_watchdog_active) {
        uint64_t d = loop->hover_watchdog_deadline_ms;
        if (!have_deadline || d < earliest_ms) {
            earliest_ms = d;
            have_deadline = 1;
        }
    }
    pthread_mutex_unlock(&loop->timer_lock);

    if (!have_deadline)
        return timeout;

    if (earliest_ms <= now_ms)
        return 0.0;

    double rem_sec = (double)(earliest_ms - now_ms) / 1000.0;
    return (rem_sec < timeout) ? rem_sec : timeout;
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

    if ((bits & DOCK_DIRTY_HOVER_CHECK) != 0u && ops->on_hover_watchdog) {
        ops->on_hover_watchdog(ctx);
        did_render = 1;
    }

    if ((bits & DOCK_DIRTY_RENDER) != 0u && !did_render && ops->on_render) {
        ops->on_render(ctx);
    }

    return 1;
}
