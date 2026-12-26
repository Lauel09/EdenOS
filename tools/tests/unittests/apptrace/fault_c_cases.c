/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * fault_c_cases.c -- Synthetic C fault test programs for apptrace.
 * Compile with -DCASE_<NAME> to build each standalone test executable.
 */
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(CASE_NORMAL_EXIT)
int main(void) {
    printf("normal stdout line 1\n");
    printf("normal stdout line 2\n");
    fflush(stdout);
    fprintf(stderr, "normal stderr line 1\n");
    fflush(stderr);
    return 0;
}

#elif defined(CASE_ERROR_EXIT)
int main(void) {
    fprintf(stderr, "exiting with error status 42\n");
    return 42;
}

#elif defined(CASE_ABORT)
int main(void) {
    fprintf(stderr, "about to call abort()\n");
    fflush(stderr);
    abort();
    return 0;
}

#elif defined(CASE_SEGFAULT)
int main(void) {
    fprintf(stderr, "about to trigger bad memory access\n");
    fflush(stderr);
    volatile int *bad = (volatile int *)(uintptr_t)0x10;
    *bad = 0xdead;
    return 0;
}

#elif defined(CASE_MISSING_SYMBOL)
extern int apptrace_missing_test_symbol(void);
int main(void) {
    return apptrace_missing_test_symbol();
}

#elif defined(CASE_MISSING_LIBRARY)
extern int apptrace_missing_lib_fn(void);
int main(void) {
    return apptrace_missing_lib_fn();
}

#elif defined(CASE_UNIMPL)
#include "eden_unimpl.h"
static void trigger_unimpl_a(void) {
    EDEN_UNIMPL_LOG("libApptraceTest", fake_unimplemented_alpha);
}
static void trigger_unimpl_b(void) {
    EDEN_UNIMPL_LOG("libApptraceTest", fake_unimplemented_beta);
}
int main(void) {
    for (int i = 0; i < 3; i++) {
        trigger_unimpl_a();
    }
    trigger_unimpl_b();
    return 0;
}

#elif defined(CASE_HANG)
int main(void) {
    printf("HANG_READY pid=%d\n", (int)getpid());
    fflush(stdout);
    for (int i = 0; i < 60; i++) {
        sleep(1);
    }
    return 0;
}

#elif defined(CASE_CHILD_CRASH)
int main(void) {
    printf("parent pid=%d spawning crashing child\n", (int)getpid());
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0)
        return 1;
    if (pid == 0) {
        /* Give apptrace a moment to register this child in kqueue */
        usleep(250000);
        fprintf(stderr, "child pid=%d crashing now\n", (int)getpid());
        fflush(stderr);
        volatile int *bad = (volatile int *)(uintptr_t)0x10;
        *bad = 1;
        _exit(0);
    }
    int status = 0;
    (void)waitpid(pid, &status, 0);
    printf("parent observed child exit status=0x%x\n", status);
    fflush(stdout);
    return 0;
}

#elif defined(CASE_OUTPUT_50MB)
int main(void) {
    /* 50 MiB = 52,428,800 bytes. Emit 524,288 lines of 100 bytes each
     * ("LINE 0000001 " = 13 bytes + 86 'X' + '\n' = 100 bytes). */
    char pad[87];
    memset(pad, 'X', sizeof(pad) - 1);
    pad[sizeof(pad) - 1] = '\0';
    for (int i = 1; i <= 524288; i++) {
        printf("LINE %07d %s\n", i, pad);
    }
    fflush(stdout);
    return 0;
}

#elif defined(CASE_GENERIC_ERROR_EXIT0)
int main(void) {
    printf("starting synthetic tool\n");
    printf("worker error: failed to open configuration stream\n");
    fflush(stdout);
    fprintf(stderr, "startup info: checking assets\n");
    fprintf(stderr, "Could not find asset 'alpha'\n");
    fprintf(stderr, "Could not find asset 'beta'\n");
    fprintf(stderr, "ui error: loading graphical frontend failed.\n");
    fflush(stderr);
    return 0;
}

#else
/* Default stub so standalone static analyzers (no -DCASE_*) parse cleanly. */
int main(void) {
    return 0;
}
#endif
