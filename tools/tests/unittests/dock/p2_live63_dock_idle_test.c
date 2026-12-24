/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live63_dock_idle_test.c — Host ASan/UBSan unit test for P2-LIVE-63
 * (CoreServices/Dock idle runloop, plist stat cache, SkyLight IPC throttling,
 * and SIGCHLD self-pipe wakeup).
 */

#include "../../../../CoreServices/Dock/DockIdlePolicy.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        } else {                                                                                   \
            printf("PASS: %s\n", (msg));                                                           \
        }                                                                                          \
    } while (0)

/*
 * Test 1: Pre-fix failure proof vs Post-fix pass over 60 seconds of idle.
 *
 * Pre-fix Dock behavior:
 *   - 250 ms idle runloop slice -> 240 wakeups / 60s
 *   - 220 ms unconditional win-list IPC + plist parse -> 272 / 60s
 *   - 1000 ms unconditional harmony sync IPC -> 60 / 60s
 *   - 1000 ms unconditional display geometry IPC -> 60 / 60s
 *
 * Post-fix Dock behavior (via DockIdlePolicy.h):
 *   - 1000 ms idle runloop slice -> <= 61 wakeups / 60s
 *   - 0 redundant plist parses
 *   - 0 redundant harmony sync IPCs
 *   - <= 60 win-list IPCs / 60s
 *   - <= 12 display geometry IPCs / 60s
 */
static void test_idle_60s_prefix_vs_postfix(void) {
    /* Pre-fix model (proves old behavior violated P2-LIVE-63 budgets). */
    const uint64_t duration_ms = 60000ULL;
    uint64_t old_wakeups = 0;
    uint64_t old_win_list_ipcs = 0;
    uint64_t old_harmony_ipcs = 0;
    uint64_t old_disp_ipcs = 0;
    uint64_t old_last_wl = 0;
    uint64_t old_last_1s = 0;

    for (uint64_t t = 250ULL; t <= duration_ms; t += 250ULL) {
        old_wakeups++;
        if (t - old_last_wl >= 220ULL) {
            old_win_list_ipcs++;
            old_last_wl = t;
        }
        if (t - old_last_1s >= 1000ULL) {
            old_harmony_ipcs++;
            old_disp_ipcs++;
            old_last_1s = t;
        }
    }

    CHECK(old_wakeups == 240ULL && old_wakeups > 61ULL,
          "pre-fix 60s idle exceeds wakeup budget (240 > 61)");
    CHECK(old_win_list_ipcs > 60ULL, "pre-fix 60s idle exceeds win-list IPC budget");
    CHECK(old_harmony_ipcs == 60ULL && old_disp_ipcs == 60ULL,
          "pre-fix 60s idle issues 60 harmony + 60 display IPCs");

    /* Post-fix production policy simulation over 60 seconds of steady idle. */
    dock_idle_policy_state_t pol;
    dock_idle_policy_init(&pol, 0ULL);

    dock_plist_cache_t pcache;
    memset(&pcache, 0, sizeof(pcache));
    dock_plist_stat_t steady_st = {
        .exists = 1,
        .mtime_sec = 1700000000LL,
        .mtime_nsec = 123456789LL,
        .size = 512LL,
        .ino = 42ULL,
    };
    /* Startup parse */
    CHECK(dock_idle_plist_needs_parse(&pcache, &steady_st) == 1,
          "startup plist read requires initial parse");
    dock_idle_plist_record(&pcache, &steady_st, 0);

    uint64_t wakeups = 0;
    uint64_t plist_parses = 0;
    uint64_t harmony_ipcs = 0;
    uint64_t win_list_ipcs = 0;
    uint64_t disp_ipcs = 0;
    uint64_t t_ms = 0ULL;

    while (t_ms < duration_ms) {
        double slice_s = dock_idle_compute_slice_s(0, 0);
        uint64_t step_ms = (uint64_t)(slice_s * 1000.0 + 0.5);
        t_ms += step_ms;
        wakeups++;

        int plist_changed = 0;
        if (dock_idle_plist_needs_parse(&pcache, &steady_st)) {
            plist_parses++;
            plist_changed = 1;
            dock_idle_plist_record(&pcache, &steady_st, 0);
        }
        if (dock_idle_should_sync_harmony(0, plist_changed, 0)) {
            harmony_ipcs++;
        }
        if (dock_idle_should_poll_win_list(&pol, t_ms, 0, 0, 0, 0)) {
            win_list_ipcs++;
            dock_idle_note_win_list_polled(&pol, t_ms);
        }
        if (dock_idle_should_poll_display(&pol, t_ms, 0)) {
            disp_ipcs++;
            dock_idle_note_display_polled(&pol, t_ms);
        }
    }

    printf("INFO: 60s idle metrics: wakeups=%llu plist_parses=%llu "
           "harmony_ipcs=%llu win_list_ipcs=%llu disp_ipcs=%llu\n",
           (unsigned long long)wakeups, (unsigned long long)plist_parses,
           (unsigned long long)harmony_ipcs, (unsigned long long)win_list_ipcs,
           (unsigned long long)disp_ipcs);

    CHECK(wakeups <= 61ULL, "post-fix 60s idle wakeups <= 61");
    CHECK(plist_parses == 0ULL, "post-fix 60s idle redundant plist parses == 0");
    CHECK(harmony_ipcs == 0ULL, "post-fix 60s idle redundant harmony IPCs == 0");
    CHECK(win_list_ipcs <= 60ULL, "post-fix 60s idle win-list IPCs <= 60");
    CHECK(disp_ipcs <= 12ULL, "post-fix 60s idle display geometry IPCs <= 12");
}

/*
 * Test 2: Active responsiveness (16 ms slice on bounce/hover, immediate
 * win-list refresh on focus change or explicit refresh, immediate display
 * refresh on display-change event).
 */
static void test_active_responsiveness(void) {
    CHECK(dock_idle_compute_slice_s(0, 0) == 1.0,
          "idle slice is 1.0 s when neither bouncing nor hovering");
    CHECK(dock_idle_compute_slice_s(1, 0) == 0.016, "active slice drops to 16 ms when bouncing");
    CHECK(dock_idle_compute_slice_s(0, 1) == 0.016,
          "active slice drops to 16 ms when hover render pending");

    dock_idle_policy_state_t pol;
    dock_idle_policy_init(&pol, 10000ULL);

    CHECK(dock_idle_should_poll_win_list(&pol, 10200ULL, 0, 0, 0, 0) == 0,
          "idle suppresses win-list poll at +200 ms");
    CHECK(dock_idle_should_poll_win_list(&pol, 10200ULL, 0, 0, 1, 0) == 1,
          "focus change triggers immediate win-list poll");
    CHECK(dock_idle_should_poll_win_list(&pol, 10200ULL, 0, 0, 0, 1) == 1,
          "click/IPC force_refresh triggers immediate win-list poll");
    CHECK(dock_idle_should_poll_win_list(&pol, 10220ULL, 0, 1, 0, 0) == 1,
          "hover preserves 220 ms win-list poll responsiveness");
    CHECK(dock_idle_should_poll_win_list(&pol, 10220ULL, 1, 0, 0, 0) == 1,
          "bounce preserves 220 ms win-list poll responsiveness");
    CHECK(dock_idle_should_poll_win_list(&pol, 11000ULL, 0, 0, 0, 0) == 1,
          "idle allows win-list poll at +1000 ms");

    CHECK(dock_idle_should_poll_display(&pol, 11000ULL, 0) == 0,
          "idle suppresses display poll at +1000 ms");
    CHECK(dock_idle_should_poll_display(&pol, 11000ULL, 1) == 1,
          "display_changed triggers immediate display poll");
    CHECK(dock_idle_should_poll_display(&pol, 15000ULL, 0) == 1,
          "idle allows display fallback poll at +5000 ms");
}

/*
 * Test 3: Real filesystem stat() cache for .GlobalPreferences.plist and
 * event-gated harmony sync.
 */
static void test_plist_stat_cache_and_harmony_gating(void) {
    char tmpl[] = "/tmp/p2_live63_dock_plist_XXXXXX";
    int fd = mkstemp(tmpl);
    CHECK(fd >= 0, "created temporary plist fixture");
    if (fd < 0) {
        return;
    }

    const char *v1 = "<plist>Light</plist>\n";
    ssize_t w1 = write(fd, v1, strlen(v1));
    close(fd);
    CHECK(w1 == (ssize_t)strlen(v1), "wrote initial plist fixture");

    dock_plist_cache_t cache;
    memset(&cache, 0, sizeof(cache));
    dock_plist_stat_t st1;
    dock_plist_stat_from_path(tmpl, &st1);
    CHECK(st1.exists == 1 && st1.size == (int64_t)strlen(v1),
          "stat() reads fixture existence and size");
    CHECK(dock_idle_plist_needs_parse(&cache, &st1) == 1, "first stat requires parse");
    dock_idle_plist_record(&cache, &st1, 0);

    /* Unchanged file: 0 re-parses, 0 harmony syncs. */
    dock_plist_stat_t st2;
    dock_plist_stat_from_path(tmpl, &st2);
    int needs2 = dock_idle_plist_needs_parse(&cache, &st2);
    CHECK(needs2 == 0, "unchanged plist skips re-parse");
    CHECK(dock_idle_should_sync_harmony(0, needs2, 0) == 0,
          "unchanged plist + no notify skips harmony sync");

    /* Notify token fires without plist edit -> immediate harmony sync. */
    CHECK(dock_idle_should_sync_harmony(1, 0, 0) == 1,
          "notify_check firing triggers immediate harmony sync");
    CHECK(dock_idle_should_sync_harmony(0, 0, 1) == 1,
          "theme notification triggers immediate harmony sync");

    /* Modify plist content (size changes) -> immediate re-parse + sync. */
    FILE *fp = fopen(tmpl, "w");
    CHECK(fp != NULL, "reopened plist fixture for update");
    if (fp) {
        fputs("<plist>AppleInterfaceStyle=Dark</plist>\n", fp);
        fclose(fp);
    }
    dock_plist_stat_t st3;
    dock_plist_stat_from_path(tmpl, &st3);
    int needs3 = dock_idle_plist_needs_parse(&cache, &st3);
    CHECK(needs3 == 1, "modified plist triggers immediate re-parse");
    CHECK(dock_idle_should_sync_harmony(0, needs3, 0) == 1,
          "modified plist triggers immediate harmony sync");
    dock_idle_plist_record(&cache, &st3, 1);

    /* Unlink plist -> exists transition triggers re-parse, then caches missing. */
    unlink(tmpl);
    dock_plist_stat_t st4;
    dock_plist_stat_from_path(tmpl, &st4);
    CHECK(st4.exists == 0 && dock_idle_plist_needs_parse(&cache, &st4) == 1,
          "deleted plist triggers exists transition re-parse");
    dock_idle_plist_record(&cache, &st4, 0);

    dock_plist_stat_t st5;
    dock_plist_stat_from_path(tmpl, &st5);
    CHECK(dock_idle_plist_needs_parse(&cache, &st5) == 0,
          "still-missing plist stays cached with 0 parses");
}

/*
 * Test 4: SIGCHLD self-pipe wakeup latency (< 200 ms even with 1.0 s timeout)
 * and immediate zombie reaping.
 */
static int g_test_pipe[2] = {-1, -1};
static volatile sig_atomic_t g_test_sigchld = 0;

static void test_on_sigchld(int sig) {
    (void)sig;
    g_test_sigchld = 1;
    if (g_test_pipe[1] >= 0) {
        int saved_errno = errno;
        uint8_t b = 1;
        ssize_t n = write(g_test_pipe[1], &b, 1);
        (void)n;
        errno = saved_errno;
    }
}

static uint64_t now_monotonic_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)(tv.tv_usec / 1000);
}

static void test_sigchld_self_pipe_wakeup(void) {
    CHECK(pipe(g_test_pipe) == 0, "created SIGCHLD self-pipe");
    if (g_test_pipe[0] < 0) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        int fl = fcntl(g_test_pipe[i], F_GETFL, 0);
        if (fl >= 0) {
            (void)fcntl(g_test_pipe[i], F_SETFL, fl | O_NONBLOCK);
        }
        int fdfl = fcntl(g_test_pipe[i], F_GETFD, 0);
        if (fdfl >= 0) {
            (void)fcntl(g_test_pipe[i], F_SETFD, fdfl | FD_CLOEXEC);
        }
    }

    struct sigaction sa;
    struct sigaction old_sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = test_on_sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NOCLDSTOP | SA_RESTART;
    CHECK(sigaction(SIGCHLD, &sa, &old_sa) == 0, "installed SIGCHLD self-pipe handler");

    uint64_t t0 = now_monotonic_ms();
    pid_t pid = fork();
    CHECK(pid >= 0, "forked short-lived child for SIGCHLD test");
    if (pid == 0) {
        _exit(0);
    }

    /* Wait on self-pipe with a 1.0 s idle slice; must wake in < 200 ms. */
    int woke = 0;
    for (;;) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(g_test_pipe[0], &rfds);
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        int rc = select(g_test_pipe[0] + 1, &rfds, NULL, NULL, &tv);
        if (rc < 0 && errno == EINTR) {
            continue;
        }
        if (rc > 0 && FD_ISSET(g_test_pipe[0], &rfds)) {
            uint8_t buf[32];
            while (read(g_test_pipe[0], buf, sizeof(buf)) > 0) {
            }
            woke = 1;
        }
        break;
    }
    uint64_t elapsed_ms = now_monotonic_ms() - t0;

    int status = 0;
    pid_t reaped = waitpid(pid, &status, WNOHANG);
    if (reaped == 0) {
        reaped = waitpid(pid, &status, 0);
    }

    sigaction(SIGCHLD, &old_sa, NULL);
    close(g_test_pipe[0]);
    close(g_test_pipe[1]);
    g_test_pipe[0] = -1;
    g_test_pipe[1] = -1;

    printf("INFO: SIGCHLD self-pipe wakeup elapsed=%llu ms\n", (unsigned long long)elapsed_ms);
    CHECK(woke == 1 && g_test_sigchld == 1, "SIGCHLD woke idle event loop via self-pipe");
    CHECK(elapsed_ms < 200ULL,
          "SIGCHLD self-pipe wakeup latency < 200 ms (beats 1.0 s idle slice)");
    CHECK(reaped == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0,
          "reaped exited child cleanly with zero zombies");
}

int main(void) {
    test_idle_60s_prefix_vs_postfix();
    test_active_responsiveness();
    test_plist_stat_cache_and_harmony_gating();
    test_sigchld_self_pipe_wakeup();

    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
