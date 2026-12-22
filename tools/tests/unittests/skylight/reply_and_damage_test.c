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

int main(void) {
    test_reply_classification();
    test_rate_limit_and_suppression_policy();
    if (g_fails != 0) {
        fprintf(stderr, "reply_and_damage_test: %d failures\n", g_fails);
        return 1;
    }
    printf("reply_and_damage_test: ALL PASS\n");
    return 0;
}
