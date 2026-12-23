/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live39_42_43_skylight_test.c -- Host ASan/UBSan regression tests for:
 *   - P2-LIVE-39: Z-order raise, back-to-front win_list ordering, and Dock
 *                 activate candidate selection (MacVim behind Alacritty).
 *   - P2-LIVE-42: SSD Close button client notification / graceful termination
 *                 policy (Alacritty 0.17.0 last-window SSD close).
 *   - P2-LIVE-43: Pointer button-down/button-up transition queue preserving
 *                 exact release coordinates when a pointer move arrives
 *                 immediately after release.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "CARenderServerCore.h"

static int g_fails = 0;

static void check_eq_int(const char *label, int got, int want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%d want=%d\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (%d)\n", label, got);
    }
}

static void check_eq_u32(const char *label, uint32_t got, uint32_t want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%u want=%u\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (%u)\n", label, got);
    }
}

static void test_p2_live39_win_list_and_raise(void) {
    /* Slot 0: MacVim (raised behind Alacritty -> higher z_order, lower level drift).
     * Slot 1: Alacritty (higher slot index, higher initial level 3). */
    sls_zorder_item_t wins[2] = {
        {101u, 5001u, 0, 10u, 1, 0, 0, 0, 1}, /* MacVim */
        {102u, 5002u, 3, 20u, 1, 0, 0, 0, 1}, /* Alacritty */
    };
    uint64_t next_z = 25u;

    check_eq_int("p2_live39_raise_macvim", sls_raise_app_zorder(wins, 2, 101u, &next_z), 1);
    check_eq_int("p2_live39_macvim_level_norm", wins[0].level, 3);
    check_eq_int("p2_live39_macvim_topmost", sls_focused_is_topmost_normal(wins, 2, 101u), 1);

    /* Back-to-front ordering must place MacVim LAST (topmost), even though
     * MacVim occupied slot 0 and Alacritty occupied slot 1. */
    sls_sort_zorder_back_to_front(wins, 2);
    check_eq_u32("p2_live39_back_is_alacritty", wins[0].wid, 102u);
    check_eq_u32("p2_live39_top_is_macvim", wins[1].wid, 101u);
}

static void test_p2_live39_activate_candidate(void) {
    /* Slot 0: minimized/hidden MacVim helper window (must NOT win over onscreen).
     * Slot 1: Alacritty onscreen (not matched).
     * Slot 2: MacVim onscreen lower z_order.
     * Slot 3: MacVim onscreen higher z_order (must win). */
    sls_zorder_item_t wins[4] = {
        {201u, 6001u, 0, 5u, 0, 1, 0, 0, 1},  /* MacVim minimized */
        {202u, 6002u, 0, 30u, 1, 0, 0, 0, 1}, /* Alacritty */
        {203u, 6001u, 0, 12u, 1, 0, 0, 0, 1}, /* MacVim onscreen #1 */
        {204u, 6001u, 0, 18u, 1, 0, 0, 0, 1}, /* MacVim onscreen #2 */
    };
    int matched[4] = {1, 0, 1, 1};
    check_eq_int("p2_live39_select_onscreen_highest",
                 sls_select_activate_candidate(wins, matched, 4), 3);

    /* When all matching windows are minimized, select highest z_order non-closed. */
    sls_zorder_item_t min_wins[3] = {
        {301u, 6001u, 0, 5u, 0, 1, 0, 0, 1},
        {302u, 6001u, 0, 15u, 0, 1, 0, 0, 1},
        {303u, 6001u, 0, 25u, 0, 0, 1, 0, 1}, /* closed_by_wm -> excluded */
    };
    int min_matched[3] = {1, 1, 1};
    check_eq_int("p2_live39_select_minimized_highest",
                 sls_select_activate_candidate(min_wins, min_matched, 3), 1);

    int none_matched[3] = {0, 0, 0};
    check_eq_int("p2_live39_select_none", sls_select_activate_candidate(min_wins, none_matched, 3),
                 -1);
}

static void test_p2_live42_ssd_close_policy(void) {
    /* Last onscreen SSD window for a user app -> graceful SIGTERM. */
    check_eq_int("p2_live42_last_ssd_win_terminates",
                 sls_ssd_close_should_terminate(1, 4123, 100, 0), 1);

    /* Multi-window SSD app still has another onscreen window -> keep alive. */
    check_eq_int("p2_live42_multi_ssd_win_keeps_alive",
                 sls_ssd_close_should_terminate(1, 4123, 100, 1), 0);

    /* CSD window handles Close itself -> server must not SIGTERM. */
    check_eq_int("p2_live42_csd_win_no_sigterm", sls_ssd_close_should_terminate(0, 4123, 100, 0),
                 0);

    /* Never signal invalid PIDs, PID 1, or SkyLightServer itself. */
    check_eq_int("p2_live42_pid0_safe", sls_ssd_close_should_terminate(1, 0, 100, 0), 0);
    check_eq_int("p2_live42_pid1_safe", sls_ssd_close_should_terminate(1, 1, 100, 0), 0);
    check_eq_int("p2_live42_self_pid_safe", sls_ssd_close_should_terminate(1, 100, 100, 0), 0);
}

static void test_p2_live43_release_preserved_across_move(void) {
    sls_ptr_transition_queue_t q;
    memset(&q, 0, sizeof(q));

    /* Button down at (550, 200) on wid 201. */
    check_eq_int("p2_live43_push_down", sls_ptr_queue_push_event(&q, 201u, 550, 200, 1u, 0u, 10u),
                 1);
    /* Drag motion while held -> must NOT be queued or overwrite button-down. */
    check_eq_int("p2_live43_ignore_drag_move",
                 sls_ptr_queue_push_event(&q, 201u, 552, 201, 1u, 1u, 11u), 0);
    /* Button release at (550, 200). */
    check_eq_int("p2_live43_push_up", sls_ptr_queue_push_event(&q, 201u, 550, 200, 0u, 1u, 12u), 1);
    /* Immediate fast flick move to (758, 385) while button up -> must NOT coalesce. */
    check_eq_int("p2_live43_ignore_post_up_move",
                 sls_ptr_queue_push_event(&q, 201u, 758, 385, 0u, 0u, 13u), 0);

    int32_t ox = 0, oy = 0;
    uint32_t obtn = 99u, oseq = 0u;

    /* Global wid=0 poll must NOT steal wid=201's pending transitions. */
    check_eq_int("p2_live43_global_poll_no_steal",
                 sls_ptr_queue_pop_or_live(&q, 0u, 758, 385, 0u, 13u, &ox, &oy, &obtn, &oseq), 0);
    check_eq_int("p2_live43_global_poll_live_x", ox, 758);
    check_eq_int("p2_live43_global_poll_live_y", oy, 385);

    /* First window poll gets exact button-down at (550, 200). */
    check_eq_int("p2_live43_pop_down",
                 sls_ptr_queue_pop_or_live(&q, 201u, 758, 385, 0u, 13u, &ox, &oy, &obtn, &oseq), 1);
    check_eq_int("p2_live43_down_x", ox, 550);
    check_eq_int("p2_live43_down_y", oy, 200);
    check_eq_u32("p2_live43_down_btn", obtn, 1u);
    check_eq_u32("p2_live43_down_seq", oseq, 10u);

    /* Second window poll gets exact button-up at (550, 200), NOT (758, 385). */
    check_eq_int("p2_live43_pop_up",
                 sls_ptr_queue_pop_or_live(&q, 201u, 758, 385, 0u, 13u, &ox, &oy, &obtn, &oseq), 1);
    check_eq_int("p2_live43_up_x", ox, 550);
    check_eq_int("p2_live43_up_y", oy, 200);
    check_eq_u32("p2_live43_up_btn", obtn, 0u);
    check_eq_u32("p2_live43_up_seq", oseq, 12u);

    /* Third window poll sees live move position (758, 385). */
    check_eq_int("p2_live43_pop_live_after_drain",
                 sls_ptr_queue_pop_or_live(&q, 201u, 758, 385, 0u, 13u, &ox, &oy, &obtn, &oseq), 0);
    check_eq_int("p2_live43_live_x", ox, 758);
    check_eq_int("p2_live43_live_y", oy, 385);
    check_eq_u32("p2_live43_live_btn", obtn, 0u);
    check_eq_u32("p2_live43_live_seq", oseq, 13u);
}

static void test_p2_live43_overflow_and_drop(void) {
    sls_ptr_transition_queue_t q;
    memset(&q, 0, sizeof(q));

    for (uint32_t i = 0; i < 40u; i++) {
        uint32_t btn = (i & 1u);
        uint32_t prev = btn ^ 1u;
        uint32_t wid = (i % 2u == 0u) ? 501u : 502u;
        (void)sls_ptr_queue_push_event(&q, wid, (int32_t)(100 + i), (int32_t)(200 + i), btn, prev,
                                       i + 1u);
    }
    check_eq_u32("p2_live43_cap_clamped", q.count, SLS_PTR_QUEUE_CAP);

    /* Drop wid 501; only wid 502 entries remain in FIFO order (seq 10, 12, ... 40). */
    sls_ptr_queue_drop_wid(&q, 501u);
    int32_t ox = 0, oy = 0;
    uint32_t obtn = 0u, oseq = 0u;
    check_eq_int("p2_live43_after_drop_501_empty",
                 sls_ptr_queue_pop_or_live(&q, 501u, 0, 0, 0u, 99u, &ox, &oy, &obtn, &oseq), 0);
    check_eq_int("p2_live43_after_drop_502_first",
                 sls_ptr_queue_pop_or_live(&q, 502u, 0, 0, 0u, 99u, &ox, &oy, &obtn, &oseq), 1);
    check_eq_u32("p2_live43_after_drop_502_seq", oseq, 10u);
}

int main(void) {
    test_p2_live39_win_list_and_raise();
    test_p2_live39_activate_candidate();
    test_p2_live42_ssd_close_policy();
    test_p2_live43_release_preserved_across_move();
    test_p2_live43_overflow_and_drop();

    if (g_fails != 0) {
        fprintf(stderr, "p2_live39_42_43_skylight_test: %d failures\n", g_fails);
        return 1;
    }
    printf("p2_live39_42_43_skylight_test: ALL PASS\n");
    return 0;
}
