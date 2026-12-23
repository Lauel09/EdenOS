// SPDX-License-Identifier: MPL-2.0
/*
 * EdenOS-only FREEDOM & safety unit test for APP-VSCODIUM-SECURITY-1
 * (Security.framework _SecTaskGetCodeSignStatus).
 *
 * Covers intentional host-vs-Eden differences:
 *   1. NULL and wrong-CFType SecTaskRef return 0 safely (host macOS crashes).
 *   2. Live child processes report CS_VALID under EdenOS FREEDOM policy
 *      (no Apple code-signing lockdown), and return 0 once exited/reaped.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct __SecTask *SecTaskRef;

extern SecTaskRef SecTaskCreateWithAuditToken(CFAllocatorRef allocator, audit_token_t token);
extern uint32_t SecTaskGetCodeSignStatus(SecTaskRef task);

#define TEST_CS_VALID 0x00000001u

static int g_checks = 0;
static int g_fails = 0;

static void fcheck(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("FREEDOM-CHECK %s=%d\n", name, cond ? 1 : 0);
}

int main(void) {
    /* 1. NULL and wrong-CFType safety (no SIGSEGV/SIGBUS). */
    fcheck("null_task_returns_zero", SecTaskGetCodeSignStatus(NULL) == 0);
    fcheck("wrong_cftype_returns_zero",
           SecTaskGetCodeSignStatus((SecTaskRef)CFSTR("not-a-sectask")) == 0);

    /* 2. Live child process reports CS_VALID; reaped child returns 0. */
    int pfd[2];
    int pipe_ok = (pipe(pfd) == 0);
    fcheck("pipe_ok", pipe_ok);
    if (pipe_ok) {
        pid_t child = fork();
        if (child == 0) {
            close(pfd[1]);
            char ch = 0;
            (void)read(pfd[0], &ch, 1);
            close(pfd[0]);
            _exit(0);
        }
        close(pfd[0]);
        fcheck("fork_ok", child > 0);
        if (child > 0) {
            audit_token_t ctok;
            memset(&ctok, 0, sizeof(ctok));
            ctok.val[5] = (uint32_t)child;
            SecTaskRef t_child = SecTaskCreateWithAuditToken(kCFAllocatorDefault, ctok);
            fcheck("child_task_nonnull", t_child != NULL);
            if (t_child != NULL) {
                uint32_t live_st = SecTaskGetCodeSignStatus(t_child);
                fcheck("child_live_cs_valid", (live_st & TEST_CS_VALID) != 0);

                close(pfd[1]);
                int wstatus = 0;
                (void)waitpid(child, &wstatus, 0);

                uint32_t dead_st = SecTaskGetCodeSignStatus(t_child);
                fcheck("child_dead_status_zero", dead_st == 0);
                CFRelease(t_child);
            } else {
                close(pfd[1]);
                (void)waitpid(child, NULL, 0);
            }
        } else {
            close(pfd[1]);
        }
    }

    printf("FREEDOM-CHECKS=%d\n", g_checks);
    printf("FREEDOM-FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-SECURITY-FREEDOM-DONE\n");
    return g_fails ? 1 : 0;
}
