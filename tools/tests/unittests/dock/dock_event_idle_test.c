/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockEventLoop.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct mock_dock {
    int restarts;
    int sigchlds;
    int reaped_on_sigchld;
    int proc_exits;
    int displays;
    int themes;
    int sls_window_list_calls;
    int disk_reads;
    int hover_flushes;
    int overlay_dismisses;
    int renders;
} mock_dock_t;

static void op_restart(void *ctx) {
    ((mock_dock_t *)ctx)->restarts++;
}
static int op_sigchld(void *ctx) {
    mock_dock_t *m = (mock_dock_t *)ctx;
    m->sigchlds++;
    return m->reaped_on_sigchld;
}
static void op_proc_exit(void *ctx) {
    ((mock_dock_t *)ctx)->proc_exits++;
}
static void op_display(void *ctx) {
    mock_dock_t *m = (mock_dock_t *)ctx;
    m->displays++;
    m->sls_window_list_calls++;
}
static void op_theme(void *ctx) {
    mock_dock_t *m = (mock_dock_t *)ctx;
    m->themes++;
    m->disk_reads++;
}
static void op_wl(void *ctx) {
    mock_dock_t *m = (mock_dock_t *)ctx;
    m->sls_window_list_calls++;
}
static void op_hover(void *ctx) {
    ((mock_dock_t *)ctx)->hover_flushes++;
}
static void op_overlay_dismiss(void *ctx) {
    ((mock_dock_t *)ctx)->overlay_dismisses++;
}
static void op_render(void *ctx) {
    ((mock_dock_t *)ctx)->renders++;
}

static const dock_event_ops_t kOps = {
    .on_server_restart = op_restart,
    .on_sigchld = op_sigchld,
    .on_proc_exit = op_proc_exit,
    .on_display_changed = op_display,
    .on_theme_changed = op_theme,
    .on_window_list_changed = op_wl,
    .on_hover_flush = op_hover,
    .on_overlay_dismiss = op_overlay_dismiss,
    .on_render = op_render,
};

static void test_idle_zero_skylight_and_disk_calls(void) {
    dock_event_loop_t loop;
    mock_dock_t m;
    dock_event_loop_init(&loop);
    memset(&m, 0, sizeof(m));

    /* Idle timeout must be 60s (no polling timers); animating/hovering 16ms. */
    assert(fabs(dock_event_loop_timeout_sec(0, 0) - 60.0) < 1e-6);
    assert(fabs(dock_event_loop_timeout_sec(1, 0) - 0.016) < 1e-6);
    assert(fabs(dock_event_loop_timeout_sec(0, 1) - 0.016) < 1e-6);

    /* 1000 idle wakes perform zero SkyLight calls and zero disk reads. */
    for (int i = 0; i < 1000; i++) {
        assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 0);
    }
    assert(m.sls_window_list_calls == 0);
    assert(m.disk_reads == 0);
    assert(m.renders == 0);
    assert(m.themes == 0);
    assert(m.displays == 0);
    printf("PASS test_idle_zero_skylight_and_disk_calls\n");
}

static void test_coalesce_win_list_and_menubar(void) {
    dock_event_loop_t loop;
    mock_dock_t m;
    dock_event_loop_init(&loop);
    memset(&m, 0, sizeof(m));

    /* Burst of windowListChanged + menuBarStateChanged + IPC badge coalesces
     * into a single SkyLight refresh and zero disk reads. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_WIN_LIST);
    dock_event_loop_mark(&loop, DOCK_DIRTY_MENUBAR);
    dock_event_loop_mark(&loop, DOCK_DIRTY_IPC_BADGE);
    dock_event_loop_mark(&loop, DOCK_DIRTY_RENDER);
    assert(dock_event_loop_peek(&loop) != 0u);

    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(dock_event_loop_peek(&loop) == 0u);
    assert(m.sls_window_list_calls == 1);
    assert(m.disk_reads == 0);
    assert(m.renders == 0); /* window list refresh already rendered */
    printf("PASS test_coalesce_win_list_and_menubar\n");
}

static void test_topics_and_restart_priority(void) {
    dock_event_loop_t loop;
    mock_dock_t m;
    dock_event_loop_init(&loop);
    memset(&m, 0, sizeof(m));

    /* Theme change only reads theme once; no spurious window list call. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_THEME);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.themes == 1);
    assert(m.disk_reads == 1);
    assert(m.sls_window_list_calls == 0);

    /* Display geometry change updates display without theme disk read. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_DISPLAY);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.displays == 1);
    assert(m.disk_reads == 1);

    /* NOTE_EXIT for surviving non-child app triggers proc_exit + window refresh. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_PROC_EXIT);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.proc_exits == 1);
    assert(m.sls_window_list_calls == 2);

    /* SIGCHLD with 0 reaped children does not trigger unnecessary refresh. */
    m.reaped_on_sigchld = 0;
    dock_event_loop_mark(&loop, DOCK_DIRTY_SIGCHLD);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.sigchlds == 1);
    assert(m.sls_window_list_calls == 2);

    /* SIGCHLD with 1 reaped child refreshes window list. */
    m.reaped_on_sigchld = 1;
    dock_event_loop_mark(&loop, DOCK_DIRTY_SIGCHLD);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.sigchlds == 2);
    assert(m.sls_window_list_calls == 3);

    /* Hover-only dirty flag flushes hover without SkyLight window list query. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_HOVER);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.hover_flushes == 1);
    assert(m.sls_window_list_calls == 3);

    /* Overlay dismiss dirty flag closes overlays without SkyLight window list query. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_OVERLAY_DISMISS);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == 1);
    assert(m.overlay_dismisses == 1);
    assert(m.sls_window_list_calls == 3);
    assert(m.disk_reads == 1);

    /* Server restart preempts other dirty flags and returns -1. */
    dock_event_loop_mark(&loop, DOCK_DIRTY_RESTART | DOCK_DIRTY_WIN_LIST | DOCK_DIRTY_THEME);
    assert(dock_event_loop_dispatch(&loop, &kOps, &m) == -1);
    assert(m.restarts == 1);
    assert(m.themes == 1);
    printf("PASS test_topics_and_restart_priority\n");
}

int main(void) {
    test_idle_zero_skylight_and_disk_calls();
    test_coalesce_win_list_and_menubar();
    test_topics_and_restart_priority();
    printf("ALL dock_event_idle_test PASSED\n");
    return 0;
}
