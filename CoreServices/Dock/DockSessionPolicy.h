/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_SESSION_POLICY_H
#define DOCK_SESSION_POLICY_H

#include "DockEventLoop.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dock_wl_rebuild_mode {
    DOCK_WL_REBUILD_NONE = 0,
    DOCK_WL_REBUILD_FRESH = 1,
    DOCK_WL_REBUILD_CACHED = 2
} dock_wl_rebuild_mode_t;

typedef struct dock_wl_refresh_plan {
    dock_wl_rebuild_mode_t rebuild_mode;
    int update_cache;
    int clear_retry;
    int schedule_retry;
} dock_wl_refresh_plan_t;

/* Decides how to handle the result of a dock_sls_win_list() query:
 * - On success: rebuild from fresh list, update cached list, clear retry.
 * - On failure: never rebuild from a zeroed list when cached data exists;
 *   schedule backoff retry, and when preserve_with_cache_on_fail is set
 *   (Keep/Remove in Dock), rebuild from cached window data so pin changes
 *   apply immediately without wiping running/minimized windows. */
dock_wl_refresh_plan_t dock_plan_win_list_refresh(int query_ok, int has_cached_wl,
                                                  int preserve_with_cache_on_fail, int is_startup);

/* Applies a window-list query result to cache_buf + retry state and writes
 * the buffer to rebuild from into out_rebuild_buf when rebuild_mode != NONE.
 * Returns the resulting refresh plan. */
dock_wl_refresh_plan_t dock_wl_cache_apply(dock_event_loop_t *loop, uint64_t now_ms, int query_ok,
                                           const void *fresh_wl, void *cache_buf, int *has_cache,
                                           size_t wl_size, int preserve_with_cache_on_fail,
                                           int is_startup, void *out_rebuild_buf);

typedef struct dock_hover_state {
    int hover_active;
    int hover_local_x;
    int hover_idx;
    int press_idx;
    int hover_render_pending;
    int hover_render_urgent;
} dock_hover_state_t;

/* Arms the one-shot 1.5s hover watchdog ONLY while hover is active and
 * unlocked with no context menu or stack popover open; disarms otherwise. */
void dock_hover_sync_watchdog(dock_event_loop_t *loop, int hover_active, int ctx_open,
                              int stack_open, int screen_locked, uint64_t now_ms);

/* Handles expiration of the one-shot 1.5s hover watchdog.
 * Returns 1 if stale hover/press state was cleared and Dock must re-render.
 * Re-arms the one-shot watchdog ONLY if cursor is confirmed still inside band. */
int dock_hover_watchdog_handle(dock_event_loop_t *loop, dock_hover_state_t *st, int ctx_open,
                               int stack_open, int screen_locked, int cursor_query_ok,
                               int cursor_in_band, uint64_t now_ms);

/* Lock-screen guard for pointer input and clicks.
 * Returns 1 if input may proceed (unlocked), 0 if screen is locked.
 * When locked, clears hover/press state, disarms hover watchdog, and sets
 * *out_cleared = 1 if any hover or press state was active. */
int dock_lock_guard_pointer(dock_event_loop_t *loop, int screen_locked, dock_hover_state_t *st,
                            int *out_cleared);

/* Lock-screen guard for pending launches and context menu actions.
 * Returns 1 if action may proceed, 0 if refused because screen is locked. */
int dock_lock_guard_action(int screen_locked);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_SESSION_POLICY_H */
