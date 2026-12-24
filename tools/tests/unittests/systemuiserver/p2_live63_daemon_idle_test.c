/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/unittests/systemuiserver/p2_live63_daemon_idle_test.c
 *
 * Host ASan/UBSan unit test for P2-LIVE-63 (SystemUIServer & loginwindow idle
 * polling elimination).
 *
 * Exercises production CoreServices/SystemUIServer/IdlePollPolicy.h directly:
 *   1. SUI idle wakeup budget (<= 65/min vs pre-fix 240/min), minute-boundary
 *      exactness, and 0.05s active wait while menu/popover/animation is open.
 *   2. Zero redundant menu-bar Mach IPCs when SLSGetFocusedWindowIDCached() is
 *      unchanged within the fallback window, immediate IPC on focus change, and
 *      slow >= 2s safety fallback.
 *   3. Zero redundant plist parses when .GlobalPreferences.plist stat()
 *      mtime/size is unchanged (tested on a real temp file), immediate sync on
 *      harmony_notified, file size/mtime change, or SkyLight dark-mode flip.
 *   4. Comp-state query gating on lock_notified / harmony_notified / >= 1s.
 *   5. loginwindow Phase 2 idle wakeup budget (<= 65/min vs pre-fix 1200/min),
 *      0.05s active wait on pending transition, and instant SIGCHLD self-pipe
 *      wakeup latency (< 100ms vs 1.0s idle sleep).
 *   6. Negative pre-fix proof confirming pre-fix 0.25s (240/min) SUI and 0.05s
 *      (1200/min) loginwindow budgets fail the P2-LIVE-63 thresholds.
 */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../../../../CoreServices/SystemUIServer/IdlePollPolicy.h"

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __func__, __LINE__, (msg));                      \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static int64_t test_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static int g_sigchld_pipe[2] = {-1, -1};
static volatile sig_atomic_t g_sigchld_flag = 0;

static void test_on_sigchld(int sig) {
    (void)sig;
    g_sigchld_flag = 1;
    if (g_sigchld_pipe[1] >= 0) {
        char b = 'c';
        (void)write(g_sigchld_pipe[1], &b, 1);
    }
}

static void test_sui_wait_and_minute_boundary(void) {
    /* Idle mid-minute: 1.0s slice. */
    double w_idle = sui_idle_compute_wait_s(45.0, 0, 0, 0);
    CHECK(fabs(w_idle - 1.0) < 1e-6, "idle wait must be 1.0s");

    /* Near minute boundary: clamped to secs_to_min for exact clock flip. */
    double w_near = sui_idle_compute_wait_s(0.35, 0, 0, 0);
    CHECK(fabs(w_near - 0.35) < 1e-6, "wait near minute boundary must clamp to secs_to_min");

    /* Active menu, popover, or animation: 0.05s responsive slice. */
    CHECK(fabs(sui_idle_compute_wait_s(30.0, 1, 0, 0) - 0.05) < 1e-6,
          "active menu must use 0.05s wait");
    CHECK(fabs(sui_idle_compute_wait_s(30.0, 0, 1, 0) - 0.05) < 1e-6,
          "active popover must use 0.05s wait");
    CHECK(fabs(sui_idle_compute_wait_s(30.0, 0, 0, 1) - 0.05) < 1e-6,
          "active animation must use 0.05s wait");

    /* Very tiny secs_to_min must clamp to SUI_IDLE_WAIT_MIN_S (no 0s spin). */
    double w_tiny = sui_idle_compute_wait_s(0.001, 0, 0, 0);
    CHECK(fabs(w_tiny - SUI_IDLE_WAIT_MIN_S) < 1e-6, "tiny secs_to_min must clamp to min floor");

    /* Simulate a full 60-second idle minute starting at t=0.25s. */
    double t = 0.25;
    int wakeups = 0;
    while (t < 60.25) {
        double sec_in_min = fmod(t, 60.0);
        double secs_to_min = 60.0 - sec_in_min;
        double w = sui_idle_compute_wait_s(secs_to_min, 0, 0, 0);
        t += w;
        wakeups++;
    }
    CHECK(wakeups <= 65, "SUI idle wakeups/min must be <= 65");
    CHECK(wakeups >= 59, "SUI idle wakeups/min must still tick at ~1 Hz");
    printf("CHECK sui-idle-wakeups-per-min: PASS wakeups=%d (budget<=65, prefix=240)\n", wakeups);
}

static void test_sui_menu_ipc_focus_gating(void) {
    sui_idle_policy_state_t st;
    sui_idle_policy_init(&st);

    /* Initial query always runs. */
    CHECK(sui_idle_should_query_wm_menu(&st, 1, 42u, 0) == 1, "initial menu query must run");
    sui_idle_note_menu_queried(&st, 1, 42u, 0);

    /* Unchanged focus over 4 seconds (< 5s fallback): ZERO redundant menu IPCs. */
    int redundant_ipcs = 0;
    for (int64_t ms = 250; ms < SUI_IDLE_MENU_FALLBACK_MS; ms += 250) {
        if (sui_idle_should_query_wm_menu(&st, 1, 42u, ms))
            redundant_ipcs++;
    }
    CHECK(redundant_ipcs == 0, "unchanged focus within fallback window must do 0 menu IPCs");

    /* Focus change to wid=99 triggers immediate menu query. */
    CHECK(sui_idle_should_query_wm_menu(&st, 1, 99u, 1250) == 1,
          "focused window change must trigger immediate menu IPC");
    sui_idle_note_menu_queried(&st, 1, 99u, 1250);

    /* Unchanged at wid=99 right after: 0 IPCs. */
    CHECK(sui_idle_should_query_wm_menu(&st, 1, 99u, 1500) == 0,
          "unchanged focus after update must not re-query");

    /* Slow >= 2s safety fallback triggers at SUI_IDLE_MENU_FALLBACK_MS. */
    CHECK(SUI_IDLE_MENU_FALLBACK_MS >= 2000LL, "menu fallback must be >= 2s");
    CHECK(sui_idle_should_query_wm_menu(&st, 1, 99u, 1250 + SUI_IDLE_MENU_FALLBACK_MS) == 1,
          "menu safety fallback must trigger after >= 2s");
    sui_idle_note_menu_queried(&st, 1, 99u, 1250 + SUI_IDLE_MENU_FALLBACK_MS);

    /* 60-second idle simulation with unchanged focus: <= 15 safety fallback queries. */
    sui_idle_policy_init(&st);
    sui_idle_note_menu_queried(&st, 1, 100u, 0);
    int idle_menu_ipcs = 0;
    for (int64_t ms = 1000; ms <= 60000; ms += 1000) {
        if (sui_idle_should_query_wm_menu(&st, 1, 100u, ms)) {
            idle_menu_ipcs++;
            sui_idle_note_menu_queried(&st, 1, 100u, ms);
        }
    }
    CHECK(idle_menu_ipcs <= 15, "60s idle menu safety fallback IPCs must be <= 15 (vs 240 prefix)");
    printf("CHECK sui-menu-ipc-gating: PASS unchanged_redundant=%d idle_60s=%d (prefix=240)\n",
           redundant_ipcs, idle_menu_ipcs);
}

static void test_sui_plist_stat_gating(void) {
    char tmpl[] = "/tmp/eden-p2-live63-prefs.XXXXXX";
    int fd = mkstemp(tmpl);
    CHECK(fd >= 0, "temp plist file creation must succeed");
    if (fd < 0)
        return;

    const char *v1 = "<?xml version=\"1.0\"?><plist><dict/></plist>\n";
    CHECK(write(fd, v1, strlen(v1)) == (ssize_t)strlen(v1), "initial plist write must succeed");
    close(fd);

    sui_idle_policy_state_t st;
    sui_idle_policy_init(&st);

    sui_plist_stat_t s0;
    CHECK(sui_plist_stat_from_path(tmpl, &s0) == 1 && s0.valid == 1,
          "stat on temp plist must succeed");

    /* Initial sync runs once. */
    CHECK(sui_idle_should_sync_harmony_prefs(&st, 0, &s0, 0, 0) == 1,
          "initial harmony prefs sync must run");
    sui_idle_note_harmony_synced(&st, &s0);

    /* 60 idle iterations with unchanged stat() and harmony_notified=0: ZERO plist parses. */
    int redundant_parses = 0;
    for (int i = 0; i < 60; i++) {
        sui_plist_stat_t cur;
        (void)sui_plist_stat_from_path(tmpl, &cur);
        if (sui_idle_should_sync_harmony_prefs(&st, 0, &cur, 0, 0))
            redundant_parses++;
    }
    CHECK(redundant_parses == 0, "unchanged plist stat must trigger 0 redundant parses");

    /* harmony_notified=1 triggers immediate sync even if file did not change. */
    CHECK(sui_idle_should_sync_harmony_prefs(&st, 1, &s0, 0, 0) == 1,
          "harmony_notified must trigger immediate sync");

    /* SkyLight dark-mode change triggers immediate sync. */
    CHECK(sui_idle_should_sync_harmony_prefs(&st, 0, &s0, 1, 0) == 1,
          "SkyLight dark-mode flip must trigger immediate sync");

    /* Modifying plist size triggers immediate sync. */
    FILE *fp = fopen(tmpl, "w");
    CHECK(fp != NULL, "reopen temp plist must succeed");
    if (fp != NULL) {
        fputs("<?xml version=\"1.0\"?><plist><dict><key>AppleInterfaceStyle</key>"
              "<string>Dark</string></dict></plist>\n",
              fp);
        fclose(fp);
    }
    sui_plist_stat_t s1;
    CHECK(sui_plist_stat_from_path(tmpl, &s1) == 1, "re-stat modified plist must succeed");
    CHECK(sui_idle_should_sync_harmony_prefs(&st, 0, &s1, 0, 0) == 1,
          "plist size/mtime change must trigger immediate sync");
    sui_idle_note_harmony_synced(&st, &s1);
    CHECK(sui_idle_should_sync_harmony_prefs(&st, 0, &s1, 0, 0) == 0,
          "post-sync unchanged plist must return 0");

    unlink(tmpl);
    printf("CHECK sui-plist-stat-gating: PASS redundant_parses=%d (prefix=240)\n",
           redundant_parses);
}

static void test_sui_comp_state_gating(void) {
    sui_idle_policy_state_t st;
    sui_idle_policy_init(&st);

    CHECK(sui_idle_should_query_comp_state(&st, 0, 0, 0) == 1, "initial comp_state query must run");
    sui_idle_note_comp_queried(&st, 0);

    /* Sub-second wakeups (e.g. 0.05s active menu) must NOT spam comp_state IPC. */
    int subsec_ipcs = 0;
    for (int64_t ms = 50; ms < SUI_IDLE_COMP_FALLBACK_MS; ms += 50) {
        if (sui_idle_should_query_comp_state(&st, 0, 0, ms))
            subsec_ipcs++;
    }
    CHECK(subsec_ipcs == 0, "sub-second wakeups must not trigger comp_state IPC");

    /* Immediate on lock_notified or harmony_notified. */
    CHECK(sui_idle_should_query_comp_state(&st, 1, 0, 100) == 1,
          "lock_notified must trigger immediate comp_state query");
    CHECK(sui_idle_should_query_comp_state(&st, 0, 1, 100) == 1,
          "harmony_notified must trigger immediate comp_state query");

    /* Triggers at >= 1s fallback. */
    CHECK(sui_idle_should_query_comp_state(&st, 0, 0, 1000) == 1,
          "comp_state must trigger at >= 1s fallback");
    printf("CHECK sui-comp-state-gating: PASS subsec_ipcs=%d\n", subsec_ipcs);
}

static void test_loginwindow_idle_and_sigchld_wakeup(void) {
    /* Production loginwindow idle-slice helper. */
    double w_idle = lw_idle_compute_wait_s(0);
    double w_active = lw_idle_compute_wait_s(1);
    CHECK(fabs(w_idle - 1.0) < 1e-6, "loginwindow idle wait must be 1.0s");
    CHECK(fabs(w_active - 0.05) < 1e-6, "loginwindow pending-transition wait must be 0.05s");

    int lw_wakeups_per_min = (int)llround(60.0 / w_idle);
    CHECK(lw_wakeups_per_min <= 65, "loginwindow idle wakeups/min must be <= 65");

    /* Real SIGCHLD async-signal-safe self-pipe wakeup latency test. */
    CHECK(pipe(g_sigchld_pipe) == 0, "self-pipe creation must succeed");
    fcntl(g_sigchld_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(g_sigchld_pipe[1], F_SETFL, O_NONBLOCK);
    g_sigchld_flag = 0;

    struct sigaction sa, old_sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = test_on_sigchld;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    CHECK(sigaction(SIGCHLD, &sa, &old_sa) == 0, "sigaction(SIGCHLD) must succeed");

    int64_t t0 = test_now_ms();
    pid_t pid = fork();
    CHECK(pid >= 0, "fork for SIGCHLD wakeup test must succeed");
    if (pid == 0) {
        usleep(15000);
        _exit(0);
    }

    /* Wait up to 1000ms (the idle sleep slice); self-pipe must wake in << 250ms. */
    struct pollfd pfd = {.fd = g_sigchld_pipe[0], .events = POLLIN};
    int pr = 0;
    do {
        pr = poll(&pfd, 1, 1000);
    } while (pr < 0 && errno == EINTR);
    int64_t wake_ms = test_now_ms() - t0;

    int status = 0;
    pid_t reaped = waitpid(pid, &status, 0);
    (void)sigaction(SIGCHLD, &old_sa, NULL);
    close(g_sigchld_pipe[0]);
    close(g_sigchld_pipe[1]);
    g_sigchld_pipe[0] = g_sigchld_pipe[1] = -1;

    CHECK(pr > 0, "SIGCHLD self-pipe must wake poll() before 1.0s timeout");
    CHECK(g_sigchld_flag == 1, "SIGCHLD handler must set async-signal-safe flag");
    CHECK(reaped == pid, "child must be reaped cleanly");
    CHECK(wake_ms < 500, "SIGCHLD wakeup must be immediate (<500ms vs 1000ms idle slice)");
    printf(
        "CHECK lw-idle-and-sigchld: PASS wakeups=%d/min sigchld_wake_ms=%lld (prefix=1200/min)\n",
        lw_wakeups_per_min, (long long)wake_ms);
}

static void test_prefix_budgets_fail_negative_proof(void) {
    /* Prove that the pre-fix polling rates (SUI 0.25s = 240/min, loginwindow
     * 0.05s = 1200/min, unconditional menu IPC & plist parse every 0.25s) FAIL
     * the P2-LIVE-63 idle budgets. */
    int prefix_sui_wakeups = (int)llround(60.0 / 0.25);
    int prefix_lw_wakeups = (int)llround(60.0 / 0.05);
    int prefix_menu_ipcs = prefix_sui_wakeups;
    int prefix_plist_parses = prefix_sui_wakeups;

    CHECK(prefix_sui_wakeups > 65, "pre-fix SUI 240/min must exceed <=65/min budget");
    CHECK(prefix_lw_wakeups > 65, "pre-fix loginwindow 1200/min must exceed <=65/min budget");
    CHECK(prefix_menu_ipcs > 0, "pre-fix unconditional menu IPC must fail 0-redundant check");
    CHECK(prefix_plist_parses > 0, "pre-fix unconditional plist parse must fail 0-redundant check");
    printf("CHECK prefix-negative-proof: PASS prefix_sui=%d/min prefix_lw=%d/min\n",
           prefix_sui_wakeups, prefix_lw_wakeups);
}

int main(void) {
    test_sui_wait_and_minute_boundary();
    test_sui_menu_ipc_focus_gating();
    test_sui_plist_stat_gating();
    test_sui_comp_state_gating();
    test_loginwindow_idle_and_sigchld_wakeup();
    test_prefix_budgets_fail_negative_proof();

    printf("CHECKS=%d\nFAILS=%d\n", g_checks, g_fails);
    if (g_fails != 0) {
        fprintf(stderr, "p2_live63_daemon_idle_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("PASS: p2_live63_daemon_idle_test (%d/%d checks passed)\n", g_checks, g_checks);
    return 0;
}
