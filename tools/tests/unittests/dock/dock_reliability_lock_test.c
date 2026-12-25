/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockEventLoop.h"
#include "DockProcessWatcher.h"
#include "DockSessionPolicy.h"

#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct fake_win_list {
    uint32_t count;
    uint32_t wids[8];
    int32_t pids[8];
} fake_win_list_t;

typedef struct retry_harness {
    dock_event_loop_t loop;
    uint64_t now_ms;
    int wl_fail_remaining;
    int disp_fail_remaining;
    int wl_calls;
    int wl_successes;
    int disp_calls;
    int disp_successes;
    int hover_checks;
    int hover_clears;
    dock_hover_state_t hover;
    int cursor_query_ok;
    int cursor_in_band;
    int ctx_open;
    int stack_open;
    int screen_locked;
} retry_harness_t;

static void on_wl_retry(void *ctx) {
    retry_harness_t *h = (retry_harness_t *)ctx;
    h->wl_calls++;
    if (h->wl_fail_remaining > 0) {
        h->wl_fail_remaining--;
        dock_event_loop_schedule_retry(&h->loop, DOCK_DIRTY_WIN_LIST, h->now_ms);
    } else {
        h->wl_successes++;
        dock_event_loop_clear_retry(&h->loop, DOCK_DIRTY_WIN_LIST);
    }
}

static void on_disp_retry(void *ctx) {
    retry_harness_t *h = (retry_harness_t *)ctx;
    h->disp_calls++;
    if (h->disp_fail_remaining > 0) {
        h->disp_fail_remaining--;
        dock_event_loop_schedule_retry(&h->loop, DOCK_DIRTY_DISPLAY, h->now_ms);
    } else {
        h->disp_successes++;
        dock_event_loop_clear_retry(&h->loop, DOCK_DIRTY_DISPLAY);
    }
}

static void on_hover_watchdog(void *ctx) {
    retry_harness_t *h = (retry_harness_t *)ctx;
    h->hover_checks++;
    if (dock_hover_watchdog_handle(&h->loop, &h->hover, h->ctx_open, h->stack_open,
                                   h->screen_locked, h->cursor_query_ok, h->cursor_in_band,
                                   h->now_ms)) {
        h->hover_clears++;
    }
}

/* 1. Failed window list + display queries retry with exponential backoff and
 *    return to zero timers (60.0s idle timeout) once recovered. */
static void test_failed_queries_retry_and_recovery(void) {
    retry_harness_t h;
    memset(&h, 0, sizeof(h));
    dock_event_loop_init(&h.loop);
    h.now_ms = 1000ULL;
    h.wl_fail_remaining = 3;
    h.disp_fail_remaining = 2;

    dock_event_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.on_window_list_changed = on_wl_retry;
    ops.on_display_changed = on_disp_retry;

    /* Idle before any failure -> 60s timeout, zero timers. */
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    /* Trigger initial window-list event that fails 3 times before recovering. */
    dock_event_loop_mark(&h.loop, DOCK_DIRTY_WIN_LIST);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.wl_calls == 1);
    assert(h.wl_successes == 0);
    assert(dock_event_loop_has_pending_retry(&h.loop, DOCK_DIRTY_WIN_LIST) == 1);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 0.100) < 0.001);

    /* Not due yet at +50ms. */
    h.now_ms = 1050ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == 0u);

    /* Attempt 2 at +100ms fails -> backoff doubles to 200ms. */
    h.now_ms = 1100ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_WIN_LIST);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.wl_calls == 2);
    assert(h.wl_successes == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 0.200) < 0.001);

    /* Attempt 3 at +200ms fails -> backoff doubles to 400ms. */
    h.now_ms = 1300ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_WIN_LIST);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.wl_calls == 3);
    assert(h.wl_successes == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 0.400) < 0.001);

    /* Attempt 4 at +400ms succeeds -> retry cleared, idle timeout returns to 60.0s. */
    h.now_ms = 1700ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_WIN_LIST);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.wl_calls == 4);
    assert(h.wl_successes == 1);
    assert(dock_event_loop_has_pending_retry(&h.loop, DOCK_DIRTY_WIN_LIST) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    /* Display geometry failure retries until success, then returns to 60.0s. */
    dock_event_loop_mark(&h.loop, DOCK_DIRTY_DISPLAY);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.disp_calls == 1 && h.disp_successes == 0);
    assert(dock_event_loop_has_pending_retry(&h.loop, DOCK_DIRTY_DISPLAY) == 1);

    h.now_ms += 100ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_DISPLAY);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.disp_calls == 2 && h.disp_successes == 0);

    h.now_ms += 200ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_DISPLAY);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.disp_calls == 3 && h.disp_successes == 1);
    assert(dock_event_loop_has_pending_retry(&h.loop, DOCK_DIRTY_DISPLAY) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    /* Verify backoff caps at DOCK_RETRY_MAX_MS (2000ms) across repeated failures. */
    h.wl_fail_remaining = 10;
    dock_event_loop_mark(&h.loop, DOCK_DIRTY_WIN_LIST);
    dock_event_loop_dispatch(&h.loop, &ops, &h);
    for (int step = 0; step < 8; step++) {
        h.now_ms += DOCK_RETRY_MAX_MS;
        dock_event_loop_tick_timers(&h.loop, h.now_ms);
        dock_event_loop_dispatch(&h.loop, &ops, &h);
    }
    double capped = dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms);
    assert(fabs(capped - ((double)DOCK_RETRY_MAX_MS / 1000.0)) < 0.001);

    dock_event_loop_destroy(&h.loop);
    printf("PASS: test_failed_queries_retry_and_recovery\n");
}

/* 2. Failed window list during startup, Keep in Dock, Remove from Dock, and Quit
 *    never rebuilds from a zeroed list once valid cache exists, preserves cached
 *    windows, and schedules backoff retry. */
static void test_failed_list_during_keep_remove_quit(void) {
    dock_event_loop_t loop;
    dock_event_loop_init(&loop);

    fake_win_list_t cache;
    fake_win_list_t out;
    fake_win_list_t zeroed;
    fake_win_list_t fresh;
    memset(&cache, 0, sizeof(cache));
    memset(&out, 0, sizeof(out));
    memset(&zeroed, 0, sizeof(zeroed));
    memset(&fresh, 0, sizeof(fresh));

    int has_cache = 0;

    /* Startup failure with no cache: build pinned tiles once, arm retry, do not cache zeroed list. */
    dock_wl_refresh_plan_t p_start = dock_wl_cache_apply(&loop, 1000ULL, 0, &zeroed, &cache,
                                                         &has_cache, sizeof(cache), 0, 1, &out);
    assert(p_start.rebuild_mode == DOCK_WL_REBUILD_FRESH);
    assert(p_start.update_cache == 0);
    assert(p_start.schedule_retry == 1);
    assert(has_cache == 0);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 1);

    /* Recovery succeeds with 2 live windows -> cache populated, retry cleared. */
    fresh.count = 2;
    fresh.wids[0] = 101;
    fresh.pids[0] = 4100;
    fresh.wids[1] = 202;
    fresh.pids[1] = 4200;
    dock_wl_refresh_plan_t p_ok = dock_wl_cache_apply(&loop, 1100ULL, 1, &fresh, &cache, &has_cache,
                                                      sizeof(cache), 0, 0, &out);
    assert(p_ok.rebuild_mode == DOCK_WL_REBUILD_FRESH);
    assert(p_ok.update_cache == 1);
    assert(p_ok.clear_retry == 1);
    assert(has_cache == 1);
    assert(cache.count == 2 && cache.wids[0] == 101 && cache.wids[1] == 202);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 0);

    /* Keep in Dock with failed dock_sls_win_list (zeroed reply):
     * must preserve cached window data (NOT zeroed) and arm retry. */
    memset(&out, 0xAA, sizeof(out));
    dock_wl_refresh_plan_t p_keep = dock_wl_cache_apply(&loop, 2000ULL, 0, &zeroed, &cache,
                                                        &has_cache, sizeof(cache), 1, 0, &out);
    assert(p_keep.rebuild_mode == DOCK_WL_REBUILD_CACHED);
    assert(p_keep.update_cache == 0);
    assert(p_keep.schedule_retry == 1);
    assert(out.count == 2 && out.wids[0] == 101 && out.wids[1] == 202);
    assert(cache.count == 2);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 1);

    /* Remove from Dock with failed dock_sls_win_list: same guarantee. */
    dock_event_loop_clear_retry(&loop, DOCK_DIRTY_WIN_LIST);
    memset(&out, 0x55, sizeof(out));
    dock_wl_refresh_plan_t p_remove = dock_wl_cache_apply(&loop, 2500ULL, 0, &zeroed, &cache,
                                                          &has_cache, sizeof(cache), 1, 0, &out);
    assert(p_remove.rebuild_mode == DOCK_WL_REBUILD_CACHED);
    assert(p_remove.schedule_retry == 1);
    assert(out.count == 2 && out.pids[0] == 4100 && out.pids[1] == 4200);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 1);

    /* Quit (preserve_with_cache_on_fail=0) with failed query:
     * must NOT rebuild from zeroed list, must keep cache, must schedule retry. */
    dock_event_loop_clear_retry(&loop, DOCK_DIRTY_WIN_LIST);
    dock_wl_refresh_plan_t p_quit = dock_wl_cache_apply(&loop, 3000ULL, 0, &zeroed, &cache,
                                                        &has_cache, sizeof(cache), 0, 0, &out);
    assert(p_quit.rebuild_mode == DOCK_WL_REBUILD_NONE);
    assert(p_quit.update_cache == 0);
    assert(p_quit.schedule_retry == 1);
    assert(cache.count == 2);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 1);

    /* Subsequent recovery updates cache and clears retry to idle. */
    fake_win_list_t fresh2;
    memset(&fresh2, 0, sizeof(fresh2));
    fresh2.count = 1;
    fresh2.wids[0] = 202;
    fresh2.pids[0] = 4200;
    dock_wl_refresh_plan_t p_rec = dock_wl_cache_apply(&loop, 3100ULL, 1, &fresh2, &cache,
                                                       &has_cache, sizeof(cache), 0, 0, &out);
    assert(p_rec.rebuild_mode == DOCK_WL_REBUILD_FRESH);
    assert(p_rec.clear_retry == 1);
    assert(out.count == 1 && out.wids[0] == 202);
    assert(cache.count == 1 && cache.wids[0] == 202);
    assert(dock_event_loop_has_pending_retry(&loop, DOCK_DIRTY_WIN_LIST) == 0);

    dock_event_loop_destroy(&loop);
    printf("PASS: test_failed_list_during_keep_remove_quit\n");
}

typedef struct dead_loop_ctx {
    _Atomic int cb_count;
    _Atomic pid_t last_pid;
} dead_loop_ctx_t;

static void on_dead_exit(pid_t pid, void *ctx) {
    dead_loop_ctx_t *dc = (dead_loop_ctx_t *)ctx;
    atomic_store(&dc->last_pid, pid);
    atomic_fetch_add(&dc->cb_count, 1);
}

typedef struct mock_probe_state {
    pid_t target_pid;
    _Atomic int alive;
    _Atomic int64_t start_sec;
    _Atomic int32_t start_usec;
} mock_probe_state_t;

static int mock_probe_fn(pid_t pid, dock_proc_identity_t *out, void *ctx) {
    mock_probe_state_t *st = (mock_probe_state_t *)ctx;
    memset(out, 0, sizeof(*out));
    if (pid == st->target_pid) {
        out->alive = atomic_load(&st->alive);
        out->has_start_time = out->alive ? 1 : 0;
        out->start_sec = atomic_load(&st->start_sec);
        out->start_usec = atomic_load(&st->start_usec);
        return 0;
    }
    return -1;
}

/* 3. A dead PID still present in SkyLight's window list triggers ONE refresh,
 *    not a busy loop; pruning removes it once unlisted; PID reuse re-arms NOTE_EXIT. */
static void test_dead_pid_no_busy_loop_and_pid_reuse(void) {
    dead_loop_ctx_t dc;
    atomic_store(&dc.cb_count, 0);
    atomic_store(&dc.last_pid, 0);

    dock_proc_watcher_t *w = dock_proc_watcher_create(on_dead_exit, &dc);
    assert(w != NULL);

    /* Part A: Real dead (reaped) PID listed across 5 consecutive refreshes -> 1 callback. */
    pid_t dead_pid = fork();
    assert(dead_pid >= 0);
    if (dead_pid == 0)
        _exit(0);
    int status = 0;
    assert(waitpid(dead_pid, &status, 0) == dead_pid);

    for (int i = 0; i < 5; i++) {
        dock_proc_watcher_sync_pids(w, &dead_pid, 1);
    }
    assert(atomic_load(&dc.cb_count) == 1);
    assert(atomic_load(&dc.last_pid) == dead_pid);
    assert(dock_proc_watcher_is_dead_suppressed(w, dead_pid) == 1);

    /* Once SkyLight drops the window, sync_pids prunes the dead suppression entry. */
    dock_proc_watcher_sync_pids(w, NULL, 0);
    assert(dock_proc_watcher_is_dead_suppressed(w, dead_pid) == 0);

    /* Part B: PID reuse while still in the dead-suppression table.
     * Spawn a real live helper process so EVFILT_PROC | NOTE_EXIT can truly arm on it. */
    int pipefd[2];
    assert(pipe(pipefd) == 0);
    pid_t reuse_pid = fork();
    assert(reuse_pid >= 0);
    if (reuse_pid == 0) {
        close(pipefd[1]);
        char b = 0;
        (void)read(pipefd[0], &b, 1);
        close(pipefd[0]);
        _exit(0);
    }
    close(pipefd[0]);

    mock_probe_state_t mp;
    mp.target_pid = reuse_pid;
    atomic_store(&mp.alive, 0);
    atomic_store(&mp.start_sec, 1000);
    atomic_store(&mp.start_usec, 10);
    dock_proc_watcher_set_probe(w, mock_probe_fn, &mp);

    /* Pretend the old holder of reuse_pid just died while still in the window list. */
    atomic_store(&dc.cb_count, 0);
    dock_proc_watcher_sync_pids(w, &reuse_pid, 1);
    dock_proc_watcher_sync_pids(w, &reuse_pid, 1);
    dock_proc_watcher_sync_pids(w, &reuse_pid, 1);
    assert(atomic_load(&dc.cb_count) == 1);
    assert(dock_proc_watcher_is_dead_suppressed(w, reuse_pid) == 1);

    /* Now OS reuses reuse_pid for a new live process with a new start time. */
    atomic_store(&mp.alive, 1);
    atomic_store(&mp.start_sec, 2000);
    atomic_store(&mp.start_usec, 77);
    dock_proc_watcher_sync_pids(w, &reuse_pid, 1);
    assert(dock_proc_watcher_is_dead_suppressed(w, reuse_pid) == 0);
    assert(dock_proc_watcher_is_watching(w, reuse_pid) == 1);
    assert(atomic_load(&dc.cb_count) == 1);

    /* Let the reused process exit and verify kqueue NOTE_EXIT fires for it. */
    close(pipefd[1]);
    int waited_ms = 0;
    while (atomic_load(&dc.cb_count) < 2 && waited_ms < 2000) {
        usleep(10000);
        waited_ms += 10;
    }
    assert(waitpid(reuse_pid, &status, 0) == reuse_pid);
    assert(atomic_load(&dc.cb_count) == 2);
    assert(atomic_load(&dc.last_pid) == reuse_pid);

    dock_proc_watcher_set_probe(w, NULL, NULL);
    dock_proc_watcher_destroy(w);
    printf("PASS: test_dead_pid_no_busy_loop_and_pid_reuse\n");
}

/* 4. Lost final pointer event clears stale hover via one-shot 1.5s watchdog,
 *    with zero idle timer when unhovered or when a menu/stack is open. */
static void test_lost_pointer_event_clears_hover(void) {
    retry_harness_t h;
    memset(&h, 0, sizeof(h));
    dock_event_loop_init(&h.loop);
    h.now_ms = 5000ULL;
    h.hover.hover_idx = -1;
    h.hover.press_idx = -1;
    h.hover.hover_local_x = -1;

    dock_event_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.on_hover_watchdog = on_hover_watchdog;

    /* Idle: watchdog disarmed, 60s timeout. */
    dock_hover_sync_watchdog(&h.loop, 0, 0, 0, 0, h.now_ms);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    /* Pointer enters Dock: hover active, watchdog armed for 1.5s. */
    h.hover.hover_active = 1;
    h.hover.hover_idx = 2;
    h.hover.hover_local_x = 180;
    h.hover.press_idx = -1;
    dock_hover_sync_watchdog(&h.loop, h.hover.hover_active, 0, 0, 0, h.now_ms);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 1);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 1.500) < 0.001);

    /* Opening context menu or stack disarms watchdog -> 60s timeout. */
    dock_hover_sync_watchdog(&h.loop, h.hover.hover_active, 1, 0, 0, h.now_ms);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    dock_hover_sync_watchdog(&h.loop, h.hover.hover_active, 0, 1, 0, h.now_ms);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 0);

    /* Re-arm watchdog with menu/stack closed. */
    dock_hover_sync_watchdog(&h.loop, h.hover.hover_active, 0, 0, 0, h.now_ms);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 1);

    /* Before 1.5s expires, watchdog does not fire. */
    h.now_ms = 6499ULL;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == 0u);

    /* At 1.5s with cursor STILL inside band: hover stays active and re-arms once. */
    h.now_ms = 6500ULL;
    h.cursor_query_ok = 1;
    h.cursor_in_band = 1;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_HOVER_CHECK);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.hover_checks == 1 && h.hover_clears == 0);
    assert(h.hover.hover_active == 1 && h.hover.hover_idx == 2);
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 1);

    /* Now simulate lost final pointer-leave event (cursor moved out of band). */
    h.now_ms = 8000ULL;
    h.cursor_query_ok = 1;
    h.cursor_in_band = 0;
    assert(dock_event_loop_tick_timers(&h.loop, h.now_ms) == DOCK_DIRTY_HOVER_CHECK);
    assert(dock_event_loop_dispatch(&h.loop, &ops, &h) == 1);
    assert(h.hover_checks == 2 && h.hover_clears == 1);
    assert(h.hover.hover_active == 0);
    assert(h.hover.hover_idx == -1);
    assert(h.hover.hover_local_x == -1);
    assert(h.hover.press_idx == -1);
    /* Watchdog stays disarmed when idle -> 60s timeout. */
    assert(dock_event_loop_hover_watchdog_armed(&h.loop) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&h.loop, 0, 0, h.now_ms) - 60.0) < 0.001);

    dock_event_loop_destroy(&h.loop);
    printf("PASS: test_lost_pointer_event_clears_hover\n");
}

/* 5. Clicks, hover, pending launches, and menu actions are blocked while screen
 *    is locked; hover/press state and watchdog are cleared on lock. */
static void test_lock_screen_blocks_input_and_actions(void) {
    dock_event_loop_t loop;
    dock_event_loop_init(&loop);

    dock_hover_state_t st;
    st.hover_active = 1;
    st.hover_local_x = 140;
    st.hover_idx = 3;
    st.press_idx = 3;
    st.hover_render_pending = 1;
    st.hover_render_urgent = 1;

    dock_hover_sync_watchdog(&loop, st.hover_active, 0, 0, 0, 1000ULL);
    assert(dock_event_loop_hover_watchdog_armed(&loop) == 1);

    /* Unlocked: pointer and actions allowed. */
    int cleared = 0;
    assert(dock_lock_guard_pointer(&loop, 0, &st, &cleared) == 1);
    assert(cleared == 0);
    assert(st.hover_active == 1 && st.press_idx == 3);
    assert(dock_lock_guard_action(0) == 1);

    /* Screen locks: pointer/click refused, hover & press cleared, watchdog disarmed. */
    int launch_count = 0;
    int menu_action_count = 0;
    if (dock_lock_guard_pointer(&loop, 1, &st, &cleared)) {
        launch_count++;
    }
    assert(launch_count == 0);
    assert(cleared == 1);
    assert(st.hover_active == 0);
    assert(st.hover_idx == -1);
    assert(st.hover_local_x == -1);
    assert(st.press_idx == -1);
    assert(st.hover_render_pending == 0);
    assert(st.hover_render_urgent == 0);
    assert(dock_event_loop_hover_watchdog_armed(&loop) == 0);
    assert(fabs(dock_event_loop_next_timeout_sec(&loop, 0, 0, 1000ULL) - 60.0) < 0.001);

    /* Second click while already locked still launches nothing and reports cleared=0. */
    if (dock_lock_guard_pointer(&loop, 1, &st, &cleared)) {
        launch_count++;
    }
    assert(launch_count == 0);
    assert(cleared == 0);

    /* Pending async launch or context menu action queued before lock is refused. */
    if (dock_lock_guard_action(1)) {
        launch_count++;
        menu_action_count++;
    }
    assert(launch_count == 0);
    assert(menu_action_count == 0);

    /* Hover sync while locked refuses to arm watchdog. */
    dock_hover_sync_watchdog(&loop, 1, 0, 0, 1, 2000ULL);
    assert(dock_event_loop_hover_watchdog_armed(&loop) == 0);

    dock_event_loop_destroy(&loop);
    printf("PASS: test_lock_screen_blocks_input_and_actions\n");
}

int main(void) {
    test_failed_queries_retry_and_recovery();
    test_failed_list_during_keep_remove_quit();
    test_dead_pid_no_busy_loop_and_pid_reuse();
    test_lost_pointer_event_clears_hover();
    test_lock_screen_blocks_input_and_actions();
    printf("PASS: dock_reliability_lock_test (5/5)\n");
    return 0;
}
