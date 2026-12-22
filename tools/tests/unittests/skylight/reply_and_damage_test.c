/* SPDX-License-Identifier: MPL-2.0 */
/*
 * reply_and_damage_test.c -- Host ASan/UBSan regression test for P2-LIVE-14
 * (QA-63 / QA-DESKTOP-21: dead/timed-out Mach reply handling) and P1-LIVE-33
 * (QA-66: TCG shadow/compositing responsiveness).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "CARenderServerCore.h"

static int g_fails = 0;

static void check_eq(const char *label, int got, int want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%d want=%d\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (%d)\n", label, got);
    }
}

static void test_reply_classification(void) {
    /* KERN_SUCCESS */
    check_eq("KERN_SUCCESS", (int)ca_classify_reply_kr(0), (int)CA_REPLY_OK);

    /* Exact kr=268435459 (0x10000003) from NEON-CA reply id=50224 storm */
    check_eq("MACH_SEND_INVALID_DEST_dec", (int)ca_classify_reply_kr(268435459),
             (int)CA_REPLY_DEAD_PORT);
    check_eq("MACH_SEND_INVALID_DEST_hex", (int)ca_classify_reply_kr(0x10000003),
             (int)CA_REPLY_DEAD_PORT);
    check_eq("MACH_SEND_INVALID_REPLY", (int)ca_classify_reply_kr(0x10000009),
             (int)CA_REPLY_DEAD_PORT);
    check_eq("MACH_SEND_INVALID_RIGHT", (int)ca_classify_reply_kr(0x1000000a),
             (int)CA_REPLY_DEAD_PORT);

    /* MACH_SEND_TIMED_OUT */
    check_eq("MACH_SEND_TIMED_OUT", (int)ca_classify_reply_kr(0x10000004), (int)CA_REPLY_TIMED_OUT);

    /* Genuine transport/header errors must remain visible */
    check_eq("MACH_SEND_INVALID_DATA", (int)ca_classify_reply_kr(0x10000002), (int)CA_REPLY_ERROR);
    check_eq("MACH_SEND_INVALID_HEADER", (int)ca_classify_reply_kr(0x10000010),
             (int)CA_REPLY_ERROR);
    check_eq("generic_negative_kr", (int)ca_classify_reply_kr(-1), (int)CA_REPLY_ERROR);
}

static void test_rate_limit_and_suppression_policy(void) {
    uint64_t dead_count = 0;
    uint64_t err_count = 0;
    uint64_t err_logged = 0;

    /* Simulate 100 client timeouts on CA_MSG_COMP_STATS (id=50224, kr=268435459). */
    for (int i = 0; i < 100; i++) {
        ca_reply_status_t st = ca_classify_reply_kr(268435459);
        if (st == CA_REPLY_DEAD_PORT || st == CA_REPLY_TIMED_OUT) {
            dead_count++;
        } else if (st == CA_REPLY_ERROR) {
            err_count++;
            if (err_count <= 5 || (err_count % 64u) == 0)
                err_logged++;
        }
    }
    check_eq("dead_port_counted_100", (int)dead_count, 100);
    check_eq("dead_port_logs_zero_errors", (int)err_logged, 0);

    /* Simulate 130 real Mach header errors: first 5 + 64th + 128th = 7 log lines. */
    for (int i = 0; i < 130; i++) {
        ca_reply_status_t st = ca_classify_reply_kr(0x10000010);
        if (st == CA_REPLY_ERROR) {
            err_count++;
            if (err_count <= 5 || (err_count % 64u) == 0)
                err_logged++;
        }
    }
    check_eq("real_error_rate_limited_7", (int)err_logged, 7);
}

static void test_adaptive_fast_sw_shadow(void) {
    /* Fast arm64 HVF frame (4ms last, 5ms avg): keep full two-layer SDF shadow. */
    check_eq("hvf_fast_rest_sdf", ca_should_use_fast_sw_shadow(0, 2.0f, 4000ULL, 5000ULL, 30ULL),
             0);

    /* Fast arm64 HVF 2x interactive drag: use O(border) 9-slice LUT shadow. */
    check_eq("hvf_2x_drag_fast", ca_should_use_fast_sw_shadow(1, 2.0f, 4000ULL, 5000ULL, 30ULL), 1);

    /* Slow amd64 TCG single frame (>50ms): activate O(border) 9-slice LUT shadow. */
    check_eq("tcg_slow_last_frame", ca_should_use_fast_sw_shadow(0, 1.0f, 85000ULL, 20000ULL, 1ULL),
             1);

    /* P1-LIVE-33 regression: small cursor/clock dirty rect dips last_us to 15ms on TCG,
     * but avg_us is still 65ms over 10 frames — must stay on fast shadow so Dock hover
     * + tooltip wid=259 does not revert to expensive per-pixel SDF shadows. */
    check_eq("tcg_small_rect_dip_stays_fast",
             ca_should_use_fast_sw_shadow(0, 1.0f, 15000ULL, 65000ULL, 10ULL), 1);

    /* Interactive 1x drag under slow average frame (>12ms): use fast shadow. */
    check_eq("tcg_1x_drag_slow_avg", ca_should_use_fast_sw_shadow(1, 1.0f, 8000ULL, 18000ULL, 5ULL),
             1);
}

int main(void) {
    test_reply_classification();
    test_rate_limit_and_suppression_policy();
    test_adaptive_fast_sw_shadow();
    if (g_fails != 0) {
        fprintf(stderr, "reply_and_damage_test: %d failures\n", g_fails);
        return 1;
    }
    printf("reply_and_damage_test: ALL PASS\n");
    return 0;
}
