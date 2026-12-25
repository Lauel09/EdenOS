/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockLaunchGuard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

int main(void) {
    dock_launch_guard_t g;
    dock_launch_guard_init(&g, 300ULL);

    /* 1. Rapid double-click while first launch is still in-flight must block click 2 */
    uint64_t tok_b1 = 0, tok_b2 = 0;
    int first = dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1000ULL, &tok_b1);
    check("launch_first_allowed", first == 1 && tok_b1 != 0, "first click rejected");

    /* Unrelated App A exits (PID 4242) between the two rapid clicks on App B (P2-LIVE-76). */
    dock_launch_guard_note_pid_exit(&g, (pid_t)4242);
    int second_after_other_exit =
        dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1100ULL, &tok_b2);
    check("cross_app_exit_does_not_relaunch_inflight", second_after_other_exit == 0,
          "unrelated app exit invalidated AppB launch guard");

    /* 2. Even after launch finishes with child_pid=5555, unrelated app exit during cooldown
     * must NOT invalidate AppB's cooldown. */
    dock_launch_guard_finish(&g, "/Applications/AppB.app", tok_b1, 1, (pid_t)5555);
    dock_launch_guard_note_pid_exit(&g, (pid_t)4243);
    int third_during_cooldown =
        dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1150ULL, &tok_b2);
    check("cross_app_exit_does_not_break_cooldown", third_during_cooldown == 0,
          "unrelated app exit broke post-launch cooldown");

    /* 3. When AppB's own child_pid (5555) exits, immediate relaunch IS allowed. */
    dock_launch_guard_note_pid_exit(&g, (pid_t)5555);
    int relaunch_after_self_exit =
        dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1160ULL, &tok_b2);
    check("self_exit_allows_immediate_relaunch", relaunch_after_self_exit == 1 && tok_b2 != tok_b1,
          "own app exit did not clear guard");

    /* 4. Stale finish with old token must NOT clear the newer attempt (tok_b2). */
    dock_launch_guard_finish(&g, "/Applications/AppB.app", tok_b1, 0, 0);
    uint64_t tok_b3 = 0;
    int blocked_after_stale_finish =
        dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1170ULL, &tok_b3);
    check("stale_finish_ignored", blocked_after_stale_finish == 0,
          "stale attempt token cleared newer in-flight launch");

    /* 5. Failed launch clears immediately so user can retry. */
    dock_launch_guard_finish(&g, "/Applications/AppB.app", tok_b2, 0, 0);
    int retry_after_fail =
        dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1180ULL, &tok_b3);
    check("failed_launch_allows_retry", retry_after_fail == 1 && tok_b3 != 0,
          "failed launch remained blocked");

    /* 6. After cooldown expires (once finished), another click is permitted. */
    dock_launch_guard_finish(&g, "/Applications/AppB.app", tok_b3, 1, (pid_t)5556);
    uint64_t tok_b4 = 0;
    int after_window = dock_launch_guard_try_begin(&g, "/Applications/AppB.app", 1600ULL, &tok_b4);
    check("after_cooldown_allowed", after_window == 1 && tok_b4 != 0,
          "launch still blocked after cooldown");

    /* 7. Different apps are independent. */
    uint64_t tok_c = 0;
    int other_app = dock_launch_guard_try_begin(&g, "/Applications/AppC.app", 1610ULL, &tok_c);
    check("independent_app_allowed", other_app == 1 && tok_c != 0, "unrelated app blocked");

    printf("DOCK-LAUNCH-GUARD SUMMARY: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
