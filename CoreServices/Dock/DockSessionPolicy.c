/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockSessionPolicy.h"

#include <string.h>

dock_wl_refresh_plan_t dock_plan_win_list_refresh(int query_ok, int has_cached_wl,
                                                  int preserve_with_cache_on_fail, int is_startup) {
    dock_wl_refresh_plan_t plan;
    memset(&plan, 0, sizeof(plan));

    if (query_ok) {
        plan.rebuild_mode = DOCK_WL_REBUILD_FRESH;
        plan.update_cache = 1;
        plan.clear_retry = 1;
        plan.schedule_retry = 0;
        return plan;
    }

    plan.schedule_retry = 1;
    if (preserve_with_cache_on_fail && has_cached_wl) {
        plan.rebuild_mode = DOCK_WL_REBUILD_CACHED;
    } else if (is_startup) {
        /* Initial startup builds pinned/stack tiles even if SkyLight is still starting,
         * and retries the window list until live windows populate. */
        plan.rebuild_mode = DOCK_WL_REBUILD_FRESH;
    } else {
        plan.rebuild_mode = DOCK_WL_REBUILD_NONE;
    }
    return plan;
}

dock_wl_refresh_plan_t dock_wl_cache_apply(dock_event_loop_t *loop, uint64_t now_ms, int query_ok,
                                           const void *fresh_wl, void *cache_buf, int *has_cache,
                                           size_t wl_size, int preserve_with_cache_on_fail,
                                           int is_startup, void *out_rebuild_buf) {
    int cached = (has_cache != NULL && *has_cache != 0);
    dock_wl_refresh_plan_t plan =
        dock_plan_win_list_refresh(query_ok, cached, preserve_with_cache_on_fail, is_startup);

    if (plan.update_cache && fresh_wl && cache_buf && wl_size > 0) {
        memcpy(cache_buf, fresh_wl, wl_size);
        if (has_cache)
            *has_cache = 1;
    }

    if (out_rebuild_buf && wl_size > 0) {
        if (plan.rebuild_mode == DOCK_WL_REBUILD_FRESH && fresh_wl) {
            memcpy(out_rebuild_buf, fresh_wl, wl_size);
        } else if (plan.rebuild_mode == DOCK_WL_REBUILD_CACHED && cache_buf) {
            memcpy(out_rebuild_buf, cache_buf, wl_size);
        }
    }

    if (loop) {
        if (plan.clear_retry)
            dock_event_loop_clear_retry(loop, DOCK_DIRTY_WIN_LIST);
        if (plan.schedule_retry)
            dock_event_loop_schedule_retry(loop, DOCK_DIRTY_WIN_LIST, now_ms);
    }

    return plan;
}

void dock_hover_sync_watchdog(dock_event_loop_t *loop, int hover_active, int ctx_open,
                              int stack_open, int screen_locked, uint64_t now_ms) {
    if (!loop)
        return;
    if (hover_active && !ctx_open && !stack_open && !screen_locked) {
        dock_event_loop_arm_hover_watchdog(loop, now_ms);
    } else {
        dock_event_loop_disarm_hover_watchdog(loop);
    }
}

static int clear_hover_and_press(dock_hover_state_t *st) {
    if (!st)
        return 0;
    int cleared = (st->hover_active != 0 || st->hover_local_x != -1 || st->hover_idx != -1 ||
                   st->press_idx != -1 || st->hover_render_pending != 0);
    st->hover_active = 0;
    st->hover_local_x = -1;
    st->hover_idx = -1;
    st->press_idx = -1;
    st->hover_render_pending = 0;
    st->hover_render_urgent = 0;
    return cleared;
}

int dock_hover_watchdog_handle(dock_event_loop_t *loop, dock_hover_state_t *st, int ctx_open,
                               int stack_open, int screen_locked, int cursor_query_ok,
                               int cursor_in_band, uint64_t now_ms) {
    if (!st)
        return 0;
    if (screen_locked) {
        dock_event_loop_disarm_hover_watchdog(loop);
        return clear_hover_and_press(st);
    }
    if (!st->hover_active || ctx_open || stack_open) {
        dock_event_loop_disarm_hover_watchdog(loop);
        return 0;
    }
    if (cursor_query_ok && cursor_in_band) {
        dock_event_loop_arm_hover_watchdog(loop, now_ms);
        return 0;
    }
    dock_event_loop_disarm_hover_watchdog(loop);
    return clear_hover_and_press(st);
}

int dock_lock_guard_pointer(dock_event_loop_t *loop, int screen_locked, dock_hover_state_t *st,
                            int *out_cleared) {
    if (out_cleared)
        *out_cleared = 0;
    if (!screen_locked)
        return 1;
    dock_event_loop_disarm_hover_watchdog(loop);
    int cleared = clear_hover_and_press(st);
    if (out_cleared)
        *out_cleared = cleared;
    return 0;
}

int dock_lock_guard_action(int screen_locked) {
    return screen_locked ? 0 : 1;
}
