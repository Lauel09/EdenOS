/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live43_hidd_coalesce_test.c -- Host ASan/UBSan regression test for
 * P2-LIVE-43 (eden-hidd pointer transition preservation & reliable button-up).
 *
 * Verifies:
 *   1. Button-down -> button-up -> same-drain move: preserves exact button-up
 *      (x, y) coordinates and flushes button-up reliably (nonblocking == 0),
 *      never overwriting release coordinates with the subsequent move.
 *   2. Button-up as the last event in a drain: forwarded reliably
 *      (nonblocking == 0), NOT treated as droppable pureMotion.
 *   3. Consecutive pure motion events (0 -> 0 -> 0): still coalesce to latest
 *      (x, y) for absolute tablet devices or summed (dx, dy) for relative mice,
 *      and allow nonblocking == 1.
 *   4. Cross-drain button state persistence: button-down in drain 1 followed by
 *      button-up as first event of drain 2 is still recognized as a transition.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "eden_hidd_coalesce.h"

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

static eden_hidd_ptr_sample_t make_sample(uint64_t sid, uint64_t ts, int32_t x, int32_t y,
                                          uint32_t btn, uint32_t opts) {
    eden_hidd_ptr_sample_t s;
    memset(&s, 0, sizeof(s));
    s.sender_id = sid;
    s.timestamp = ts;
    s.x = x;
    s.y = y;
    s.z = 0;
    s.btn = btn;
    s.opts = opts;
    s.off = 64u;
    return s;
}

static void test_down_up_then_same_drain_move_abs(void) {
    eden_hidd_coalescer_t st;
    eden_hidd_coalesce_init(&st, 0u, 1 /* is_tablet */);

    eden_hidd_ptr_sample_t flushed;
    int nb = -1;

    /* 1. Button-down at (550, 200) */
    eden_hidd_ptr_sample_t ev_down = make_sample(1u, 100u, 550, 200, 1u, 1u);
    check_eq_int("down_buffers", eden_hidd_coalesce_step(&st, &ev_down, &flushed, &nb),
                 EDEN_HIDD_ACT_BUFFER);

    /* 2. Button-up at (550, 200) -> flushes button-down reliably, buffers button-up */
    eden_hidd_ptr_sample_t ev_up = make_sample(1u, 110u, 550, 200, 0u, 1u);
    check_eq_int("up_flushes_down", eden_hidd_coalesce_step(&st, &ev_up, &flushed, &nb),
                 EDEN_HIDD_ACT_FLUSH_AND_BUFFER);
    check_eq_int("down_flush_reliable", nb, 0);
    check_eq_int("down_flush_x", flushed.x, 550);
    check_eq_int("down_flush_y", flushed.y, 200);
    check_eq_u32("down_flush_btn", flushed.btn, 1u);

    /* 3. Immediate same-drain move to (758, 385) with btn=0 -> MUST NOT coalesce
     * with button-up; must flush button-up reliably at exact (550, 200). */
    eden_hidd_ptr_sample_t ev_move = make_sample(1u, 115u, 758, 385, 0u, 1u);
    check_eq_int("move_flushes_up", eden_hidd_coalesce_step(&st, &ev_move, &flushed, &nb),
                 EDEN_HIDD_ACT_FLUSH_AND_BUFFER);
    check_eq_int("up_flush_reliable", nb, 0);
    check_eq_int("up_flush_exact_x", flushed.x, 550);
    check_eq_int("up_flush_exact_y", flushed.y, 200);
    check_eq_u32("up_flush_btn", flushed.btn, 0u);

    /* 4. Drain finishes -> final pure motion (758, 385) may use nonblocking=1 */
    check_eq_int("finish_move", eden_hidd_coalesce_finish(&st, &flushed, &nb), 1);
    check_eq_int("final_move_nonblocking", nb, 1);
    check_eq_int("final_move_x", flushed.x, 758);
    check_eq_int("final_move_y", flushed.y, 385);
}

static void test_button_up_last_in_drain_is_reliable(void) {
    eden_hidd_coalescer_t st;
    /* Simulate cross-drain: button was already held (last_btn=1) from previous drain. */
    eden_hidd_coalesce_init(&st, 1u, 1);

    eden_hidd_ptr_sample_t flushed;
    int nb = -1;

    eden_hidd_ptr_sample_t ev_up = make_sample(1u, 200u, 550, 200, 0u, 1u);
    check_eq_int("last_up_buffers", eden_hidd_coalesce_step(&st, &ev_up, &flushed, &nb),
                 EDEN_HIDD_ACT_BUFFER);

    check_eq_int("last_up_finish", eden_hidd_coalesce_finish(&st, &flushed, &nb), 1);
    check_eq_int("last_up_not_pure_motion", nb, 0);
    check_eq_int("last_up_x", flushed.x, 550);
    check_eq_int("last_up_y", flushed.y, 200);
    check_eq_u32("last_up_btn", flushed.btn, 0u);
    check_eq_u32("last_btn_persisted_0", st.last_btn, 0u);
}

static void test_pure_motion_coalesces_abs_and_rel(void) {
    /* Absolute tablet: consecutive 0 -> 0 -> 0 moves coalesce to latest (x, y). */
    eden_hidd_coalescer_t abs_st;
    eden_hidd_coalesce_init(&abs_st, 0u, 1);
    eden_hidd_ptr_sample_t flushed;
    int nb = -1;

    eden_hidd_ptr_sample_t m1 = make_sample(1u, 300u, 100, 200, 0u, 1u);
    eden_hidd_ptr_sample_t m2 = make_sample(1u, 305u, 150, 250, 0u, 1u);
    eden_hidd_ptr_sample_t m3 = make_sample(1u, 310u, 400, 500, 0u, 1u);

    check_eq_int("abs_m1_buf", eden_hidd_coalesce_step(&abs_st, &m1, &flushed, &nb),
                 EDEN_HIDD_ACT_BUFFER);
    check_eq_int("abs_m2_coal", eden_hidd_coalesce_step(&abs_st, &m2, &flushed, &nb),
                 EDEN_HIDD_ACT_COALESCE);
    check_eq_int("abs_m3_coal", eden_hidd_coalesce_step(&abs_st, &m3, &flushed, &nb),
                 EDEN_HIDD_ACT_COALESCE);
    check_eq_int("abs_finish", eden_hidd_coalesce_finish(&abs_st, &flushed, &nb), 1);
    check_eq_int("abs_nonblocking", nb, 1);
    check_eq_int("abs_latest_x", flushed.x, 400);
    check_eq_int("abs_latest_y", flushed.y, 500);

    /* Relative mouse: consecutive 0 -> 0 -> 0 moves sum (dx, dy). */
    eden_hidd_coalescer_t rel_st;
    eden_hidd_coalesce_init(&rel_st, 0u, 0);

    eden_hidd_ptr_sample_t r1 = make_sample(2u, 400u, 10, -5, 0u, 0u);
    eden_hidd_ptr_sample_t r2 = make_sample(2u, 405u, 15, 20, 0u, 0u);
    eden_hidd_ptr_sample_t r3 = make_sample(2u, 410u, -3, 7, 0u, 0u);

    check_eq_int("rel_r1_buf", eden_hidd_coalesce_step(&rel_st, &r1, &flushed, &nb),
                 EDEN_HIDD_ACT_BUFFER);
    check_eq_int("rel_r2_coal", eden_hidd_coalesce_step(&rel_st, &r2, &flushed, &nb),
                 EDEN_HIDD_ACT_COALESCE);
    check_eq_int("rel_r3_coal", eden_hidd_coalesce_step(&rel_st, &r3, &flushed, &nb),
                 EDEN_HIDD_ACT_COALESCE);
    check_eq_int("rel_finish", eden_hidd_coalesce_finish(&rel_st, &flushed, &nb), 1);
    check_eq_int("rel_nonblocking", nb, 1);
    check_eq_int("rel_sum_dx", flushed.x, 22);
    check_eq_int("rel_sum_dy", flushed.y, 22);
}

static void test_cross_service_batch_sort(void) {
    /* 1. Tablet in slot 0 has later ABS motion (T=110), Mouse in slot 1 has
     * earlier button-up (T=105) -> Mouse MUST sort ahead of Tablet. */
    eden_hidd_batch_meta_t m1[2] = {
        {.timestamp = 110u, .service_idx = 0u, .seq = 0u, .is_tablet_motion = 1},
        {.timestamp = 105u, .service_idx = 1u, .seq = 1u, .is_tablet_motion = 0},
    };
    uint32_t idx1[2] = {0u, 1u};
    eden_hidd_sort_batch_indices(m1, idx1, 2u);
    check_eq_u32("xsvc_mouse_before_tablet_0", idx1[0], 1u);
    check_eq_u32("xsvc_mouse_before_tablet_1", idx1[1], 0u);

    /* 2. Reverse order (simulates EDEN_GUI_BREAK=flick): Tablet moves first
     * (T=100), Mouse releases 20ms later (T=120) -> Tablet MUST stay first so
     * fault injection still catches real move-before-release bugs. */
    eden_hidd_batch_meta_t m2[2] = {
        {.timestamp = 100u, .service_idx = 0u, .seq = 0u, .is_tablet_motion = 1},
        {.timestamp = 120u, .service_idx = 1u, .seq = 1u, .is_tablet_motion = 0},
    };
    uint32_t idx2[2] = {0u, 1u};
    eden_hidd_sort_batch_indices(m2, idx2, 2u);
    check_eq_u32("xsvc_break_flick_tablet_first_0", idx2[0], 0u);
    check_eq_u32("xsvc_break_flick_tablet_first_1", idx2[1], 1u);

    /* 3. Equal timestamps across services: discrete Mouse button-up
     * (is_tablet_motion=0) sorts ahead of pure Tablet motion (1), while
     * same-service equal timestamps preserve FIFO seq. */
    eden_hidd_batch_meta_t m3[4] = {
        {.timestamp = 500u, .service_idx = 0u, .seq = 0u, .is_tablet_motion = 1},
        {.timestamp = 500u, .service_idx = 0u, .seq = 1u, .is_tablet_motion = 1},
        {.timestamp = 500u, .service_idx = 1u, .seq = 2u, .is_tablet_motion = 0},
        {.timestamp = 500u, .service_idx = 1u, .seq = 3u, .is_tablet_motion = 0},
    };
    uint32_t idx3[4] = {0u, 1u, 2u, 3u};
    eden_hidd_sort_batch_indices(m3, idx3, 4u);
    check_eq_u32("xsvc_tie_mouse_0", idx3[0], 2u);
    check_eq_u32("xsvc_tie_mouse_1", idx3[1], 3u);
    check_eq_u32("xsvc_tie_tablet_0", idx3[2], 0u);
    check_eq_u32("xsvc_tie_tablet_1", idx3[3], 1u);
}

typedef struct mock_client_port {
    uint32_t capacity;
    uint32_t in_flight;
    int dead;
    uint32_t delivered[64];
    uint32_t delivered_count;
} mock_client_port_t;

static int mock_client_send(void *ctx, const uint8_t *bytes, uint32_t len) {
    mock_client_port_t *p = (mock_client_port_t *)ctx;
    if (p->dead)
        return EDEN_HIDD_SEND_DEAD;
    if (p->in_flight >= p->capacity)
        return EDEN_HIDD_SEND_FULL;
    uint32_t tag = 0u;
    if (len >= 4u)
        memcpy(&tag, bytes, 4u);
    if (p->delivered_count < 64u)
        p->delivered[p->delivered_count++] = tag;
    p->in_flight++;
    return EDEN_HIDD_SEND_OK;
}

static void test_discrete_queue_preserves_rapid_keypresses_under_stall(void) {
    eden_hidd_dqueue_t q;
    eden_hidd_dqueue_init(&q);

    /* Simulate a 5-slot Mach port (MACH_PORT_QLIMIT_DEFAULT) that stalls
     * completely while 5 rapid Cmd+= presses (11 discrete events: Cmd down +
     * 5x (= down, = up)) arrive interleaved with pure pointer motion. */
    mock_client_port_t port;
    memset(&port, 0, sizeof(port));
    port.capacity = 5u;

    const uint32_t keys[11] = {100u, 101u, 102u, 103u, 104u, 105u,
                               106u, 107u, 108u, 109u, 110u};
    const uint32_t motion_tag = 999u;

    for (uint32_t i = 0u; i < 11u; i++) {
        int rc = eden_hidd_dqueue_deliver(&q, (const uint8_t *)&keys[i], 4u, 0, mock_client_send,
                                          &port);
        if (i < 5u)
            check_eq_int("dqueue_initial_5_ok", rc, EDEN_HIDD_SEND_OK);
        else
            check_eq_int("dqueue_stalled_buffers", rc, EDEN_HIDD_SEND_FULL);

        /* Interleaved pure pointer motion while full MUST be dropped without
         * entering the discrete queue or displacing keystrokes. */
        if (i >= 4u) {
            int mrc = eden_hidd_dqueue_deliver(&q, (const uint8_t *)&motion_tag, 4u, 1,
                                               mock_client_send, &port);
            check_eq_int("dqueue_motion_dropped_when_full", mrc, EDEN_HIDD_SEND_FULL);
        }
    }
    check_eq_u32("dqueue_buffered_remaining_6", q.count, 6u);
    check_eq_u32("dqueue_overflow_drops_0", (uint32_t)q.overflow_drops, 0u);

    /* Client resumes draining its port in two 4-message bursts. */
    port.in_flight = 0u;
    int frc1 = eden_hidd_dqueue_flush(&q, mock_client_send, &port);
    check_eq_int("dqueue_partial_flush_hits_full", frc1, EDEN_HIDD_SEND_FULL);
    check_eq_u32("dqueue_remaining_1", q.count, 1u);

    port.in_flight = 0u;
    int frc2 = eden_hidd_dqueue_flush(&q, mock_client_send, &port);
    check_eq_int("dqueue_final_flush_ok", frc2, EDEN_HIDD_SEND_OK);
    check_eq_u32("dqueue_empty_after_drain", q.count, 0u);
    check_eq_u32("dqueue_all_11_keys_delivered", port.delivered_count, 11u);

    int order_ok = 1;
    for (uint32_t i = 0u; i < 11u; i++) {
        if (port.delivered[i] != keys[i])
            order_ok = 0;
    }
    check_eq_int("dqueue_exact_fifo_order", order_ok, 1);

    /* Dead client clears pending discrete queue cleanly. */
    port.in_flight = port.capacity;
    (void)eden_hidd_dqueue_deliver(&q, (const uint8_t *)&keys[0], 4u, 0, mock_client_send, &port);
    check_eq_u32("dqueue_queued_before_death", q.count, 1u);
    port.dead = 1;
    check_eq_int("dqueue_dead_client_returns_dead",
                 eden_hidd_dqueue_flush(&q, mock_client_send, &port), EDEN_HIDD_SEND_DEAD);
    check_eq_u32("dqueue_cleared_on_death", q.count, 0u);
}

int main(void) {
    test_down_up_then_same_drain_move_abs();
    test_button_up_last_in_drain_is_reliable();
    test_pure_motion_coalesces_abs_and_rel();
    test_cross_service_batch_sort();
    test_discrete_queue_preserves_rapid_keypresses_under_stall();

    if (g_fails != 0) {
        fprintf(stderr, "p2_live43_hidd_coalesce_test: %d failures\n", g_fails);
        return 1;
    }
    printf("p2_live43_hidd_coalesce_test: ALL PASS\n");
    return 0;
}
