/* SPDX-License-Identifier: MPL-2.0
 * p2_live_76_batch_test.m -- Host macOS oracle + arm64 apitest for
 * P2-LIVE-76 (NSRunningApplication/NSWorkspace basics) and P2-LIVE-62
 * (SIGCHLD + SA_NOCLDWAIT child reaping on normal exit and crash).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_fails = 0;
static volatile sig_atomic_t g_sigchld_count = 0;

static void check(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

static void test_on_sigchld(int sig) {
    int saved_errno = errno;
    (void)sig;
    int st = 0;
    while (waitpid(-1, &st, WNOHANG) > 0) {
    }
    g_sigchld_count++;
    errno = saved_errno;
}

static int reap_children_check(int crash_mode) {
    pid_t pids[5];
    for (int i = 0; i < 5; i++) {
        pid_t p = fork();
        if (p < 0)
            return 0;
        if (p == 0) {
            if (crash_mode) {
                raise(SIGABRT);
                _exit(134);
            }
            _exit(0);
        }
        pids[i] = p;
    }

    /* Wait up to 2s for all children to be reaped without busy polling. */
    for (int step = 0; step < 40; step++) {
        int alive = 0;
        for (int i = 0; i < 5; i++) {
            if (kill(pids[i], 0) == 0 || errno != ESRCH)
                alive++;
        }
        if (alive == 0)
            break;
        usleep(50000);
    }

    int st = 0;
    pid_t leftover = waitpid(-1, &st, WNOHANG);
    if (leftover > 0)
        return 0;

    for (int i = 0; i < 5; i++) {
        if (kill(pids[i], 0) == 0 || errno != ESRCH)
            return 0;
    }
    return 1;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSRunningApplication *cur = [NSRunningApplication currentApplication];
        check("p2_76_running_app_current", cur != nil && cur.processIdentifier == getpid(),
              "currentApplication pid mismatch");

        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check("p2_76_workspace_shared", ws != nil, "sharedWorkspace nil");

        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = test_on_sigchld;
        sa.sa_flags = SA_RESTART | SA_NOCLDSTOP | SA_NOCLDWAIT;
        sigemptyset(&sa.sa_mask);
        int sig_ok = (sigaction(SIGCHLD, &sa, NULL) == 0);
        check("p2_62_sigchld_install", sig_ok, "sigaction(SIGCHLD) failed");

        check("p2_62_sigchld_reap_5_exit", reap_children_check(0),
              "zombie or un-reaped child remained after 5 exits");
        check("p2_62_sigchld_reap_5_crash", reap_children_check(1),
              "zombie or un-reaped child remained after 5 crashes");

        printf("SUMMARY: FAILS=%d\n", g_fails);
    }
    return g_fails ? 1 : 0;
}
