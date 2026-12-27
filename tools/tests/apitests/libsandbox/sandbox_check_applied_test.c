/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Contributors
 * Contributor email: contributors@edenos.dev
 * Year: 2026
 */
/*
 * sandbox_check_applied_test.c -- Differential host-vs-EdenOS parity probe
 * for APP-VSCODIUM-5: sandbox_check(pid, NULL, 0) must report a process as
 * sandboxed after sandbox_compile_string()+sandbox_apply() accepted a profile.
 *
 * VSCodium Helper applies its compiled seatbelt profile in main() and then
 * Electron startup checks sandbox_check(getpid(), NULL, 0) != 0; an
 * unsandboxed process reports 0, a sandboxed one reports nonzero (macOS
 * ground truth verified by tools/tests/legacy/C88-probe.c and the host run).
 */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct sandbox_profile {
    char *builtin;
    uint8_t *data;
    size_t size;
} sandbox_profile_t;

extern int sandbox_check(pid_t pid, const char *operation, int type, ...);
extern sandbox_profile_t *sandbox_compile_string(const char *data, void *params, char **errorbuf);
extern int sandbox_apply(sandbox_profile_t *profile);
extern void sandbox_free_profile(sandbox_profile_t *profile);
extern int sandbox_init_with_parameters(const char *profile, uint64_t flags,
                                        const char *const parameters[], char **errorbuf);
extern int sandbox_init(const char *profile, uint64_t flags, char **errorbuf);
extern void sandbox_free_error(char *errorbuf);

static int g_checks = 0;
static int g_fails = 0;

static void parent_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s%s%s\n", name, ok ? "PASS" : "FAIL", detail && detail[0] ? " " : "",
           ok ? "" : (detail ? detail : ""));
}

static void child_check(FILE *out, const char *name, int ok, const char *detail) {
    fprintf(out, "CHECK %s: %s%s%s\n", name, ok ? "PASS" : "FAIL", detail && detail[0] ? " " : "",
            ok ? "" : (detail ? detail : ""));
    fflush(out);
}

/* Child 1: compile, apply an allow-default profile, verify is-sandboxed state. */
static int run_applied_child(FILE *out) {
    int fails = 0;
    int checks = 0;
    char *err = NULL;
    sandbox_profile_t *prof;

#define CCHECK(name, cond, detail)                                                                 \
    do {                                                                                           \
        int _ok = (cond);                                                                          \
        checks++;                                                                                  \
        if (!_ok) {                                                                                \
            fails++;                                                                               \
        }                                                                                          \
        child_check(out, name, _ok, detail);                                                       \
    } while (0)

    CCHECK("pre_apply_null_op_is_zero", sandbox_check(getpid(), NULL, 0) == 0,
           "expected unsandboxed=0");

    prof = sandbox_compile_string("(version 1) (allow default)", NULL, &err);
    CCHECK("compile_allow_default_ok", prof != NULL && err == NULL, "compile failed");
    if (err != NULL) {
        free(err);
    }

    if (prof == NULL) {
        CCHECK("apply_allow_default_ok", 0, "no profile");
        CCHECK("post_apply_null_op_is_nonzero", 0, "no profile");
        CCHECK("post_apply_operation_allowed", 0, "no profile");
        CCHECK("post_free_null_op_is_nonzero", 0, "no profile");
        CCHECK("post_apply_pid_zero_null_op_is_zero", 0, "no profile");
        CCHECK("post_apply_other_pid_null_op_is_zero", 0, "no profile");
    } else {
        errno = 0;
        int rc = sandbox_apply(prof);
        CCHECK("apply_allow_default_ok", rc == 0, "sandbox_apply returned nonzero");

        CCHECK("post_apply_null_op_is_nonzero", sandbox_check(getpid(), NULL, 0) != 0,
               "applied process reported unsandboxed");
        CCHECK("post_apply_operation_allowed",
               sandbox_check(getpid(), "file-read-data", 0, "/tmp") == 0,
               "allow-default operation denied");

        sandbox_free_profile(prof);
        CCHECK("post_free_null_op_is_nonzero", sandbox_check(getpid(), NULL, 0) != 0,
               "applied state lost after free_profile");
        CCHECK("post_apply_pid_zero_null_op_is_zero", sandbox_check(0, NULL, 0) == 0,
               "pid 0 must stay 0");
        CCHECK("post_apply_other_pid_null_op_is_zero", sandbox_check(getppid(), NULL, 0) == 0,
               "unsandboxed parent must report 0");
    }

    fprintf(out, "CHILD_STATS %d %d\n", checks, fails);
    fflush(out);
    return fails;
}

/* Child 2: rejected empty profile must not mark the process sandboxed. */
static int run_failed_apply_child(FILE *out) {
    int fails = 0;
    int checks = 0;
    sandbox_profile_t empty_prof = {NULL, NULL, 0};

#define CCHECK(name, cond, detail)                                                                 \
    do {                                                                                           \
        int _ok = (cond);                                                                          \
        checks++;                                                                                  \
        if (!_ok) {                                                                                \
            fails++;                                                                               \
        }                                                                                          \
        child_check(out, name, _ok, detail);                                                       \
    } while (0)

    errno = 0;
    int rc = sandbox_apply(&empty_prof);
    CCHECK("failed_apply_empty_einval", rc == -1 && errno == EINVAL, "empty profile not rejected");
    CCHECK("failed_apply_stays_unsandboxed", sandbox_check(getpid(), NULL, 0) == 0,
           "failed apply marked process sandboxed");

    fprintf(out, "CHILD_STATS %d %d\n", checks, fails);
    fflush(out);
    return fails;
}

/* Child 3: compiling and freeing a profile without applying must not mark. */
static int run_compile_only_child(FILE *out) {
    int fails = 0;
    int checks = 0;
    char *err = NULL;

#define CCHECK(name, cond, detail)                                                                 \
    do {                                                                                           \
        int _ok = (cond);                                                                          \
        checks++;                                                                                  \
        if (!_ok) {                                                                                \
            fails++;                                                                               \
        }                                                                                          \
        child_check(out, name, _ok, detail);                                                       \
    } while (0)

    sandbox_profile_t *prof = sandbox_compile_string("(version 1) (allow default)", NULL, &err);
    CCHECK("compile_only_ok", prof != NULL, "compile failed");
    if (err != NULL) {
        free(err);
    }
    if (prof != NULL) {
        sandbox_free_profile(prof);
    }
    CCHECK("compile_only_stays_unsandboxed", sandbox_check(getpid(), NULL, 0) == 0,
           "compile alone marked process sandboxed");

    fprintf(out, "CHILD_STATS %d %d\n", checks, fails);
    fflush(out);
    return fails;
}

/* Child 4: source-mode profile applied via sandbox_init_with_parameters(). */
static int run_init_with_parameters_child(FILE *out) {
    int fails = 0;
    int checks = 0;
    char *err = NULL;

#define CCHECK(name, cond, detail)                                                                 \
    do {                                                                                           \
        int _ok = (cond);                                                                          \
        checks++;                                                                                  \
        if (!_ok) {                                                                                \
            fails++;                                                                               \
        }                                                                                          \
        child_check(out, name, _ok, detail);                                                       \
    } while (0)

    CCHECK("pre_init_with_parameters_unsandboxed", sandbox_check(getpid(), NULL, 0) == 0,
           "expected unsandboxed=0");
    int rc = sandbox_init_with_parameters("(version 1) (allow default)", 0, NULL, &err);
    CCHECK("init_with_parameters_allow_default_ok", rc == 0 && err == NULL,
           "sandbox_init_with_parameters failed");
    if (err != NULL) {
        sandbox_free_error(err);
    }
    CCHECK("post_init_with_parameters_null_op_is_nonzero", sandbox_check(getpid(), NULL, 0) != 0,
           "source-mode applied process reported unsandboxed");
    CCHECK("post_init_with_parameters_operation_allowed",
           sandbox_check(getpid(), "file-read-data", 0, "/tmp") == 0,
           "allow-default operation denied");

    fprintf(out, "CHILD_STATS %d %d\n", checks, fails);
    fflush(out);
    return fails;
}

/* Child 5: legacy sandbox_init() source-mode profile applies as well. */
static int run_init_child(FILE *out) {
    int fails = 0;
    int checks = 0;
    char *err = NULL;

#define CCHECK(name, cond, detail)                                                                 \
    do {                                                                                           \
        int _ok = (cond);                                                                          \
        checks++;                                                                                  \
        if (!_ok) {                                                                                \
            fails++;                                                                               \
        }                                                                                          \
        child_check(out, name, _ok, detail);                                                       \
    } while (0)

    int rc = sandbox_init("(version 1) (allow default)", 0, &err);
    CCHECK("init_allow_default_ok", rc == 0 && err == NULL, "sandbox_init failed");
    if (err != NULL) {
        sandbox_free_error(err);
    }
    CCHECK("post_init_null_op_is_nonzero", sandbox_check(getpid(), NULL, 0) != 0,
           "sandbox_init applied process reported unsandboxed");

    fprintf(out, "CHILD_STATS %d %d\n", checks, fails);
    fflush(out);
    return fails;
}

static void run_child_case(const char *tag, int (*fn)(FILE *)) {
    int pfd[2];
    if (pipe(pfd) != 0) {
        parent_check(tag, 0, "pipe failed");
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        FILE *out = fdopen(pfd[1], "w");
        int fails = out ? fn(out) : 1;
        if (out) {
            fclose(out);
        }
        _exit(fails == 0 ? 0 : 1);
    }
    close(pfd[1]);
    if (pid < 0) {
        close(pfd[0]);
        parent_check(tag, 0, "fork failed");
        return;
    }

    char buf[4096];
    size_t used = 0;
    ssize_t n;
    while ((n = read(pfd[0], buf + used, sizeof(buf) - 1 - used)) > 0) {
        used += (size_t)n;
        if (used >= sizeof(buf) - 1) {
            break;
        }
    }
    close(pfd[0]);
    buf[used] = '\0';

    int status = 0;
    waitpid(pid, &status, 0);

    char *save = NULL;
    int reported_fails = 0;
    int check_lines = 0;
    for (char *line = strtok_r(buf, "\n", &save); line != NULL;
         line = strtok_r(NULL, "\n", &save)) {
        int c = 0, f = 0;
        if (sscanf(line, "CHILD_STATS %d %d", &c, &f) == 2) {
            reported_fails += f;
            continue;
        }
        printf("%s\n", line);
        if (strncmp(line, "CHECK ", 6) == 0) {
            g_checks++;
            check_lines++;
        }
    }
    g_fails += reported_fails;
    if ((!WIFEXITED(status) || WEXITSTATUS(status) != 0) && reported_fails == 0 &&
        check_lines > 0) {
        g_fails++;
    } else if (check_lines == 0) {
        parent_check(tag, 0, "child produced no checks");
    }
}

int main(void) {
    parent_check("parent_unsandboxed_null_op_is_zero", sandbox_check(getpid(), NULL, 0) == 0,
                 "fresh process reported sandboxed");
    parent_check("parent_unsandboxed_pid_zero_is_zero", sandbox_check(0, NULL, 0) == 0,
                 "pid 0 must report 0");

    run_child_case("applied_child", run_applied_child);
    run_child_case("failed_apply_child", run_failed_apply_child);
    run_child_case("compile_only_child", run_compile_only_child);
    run_child_case("init_with_parameters_child", run_init_with_parameters_child);
    run_child_case("init_child", run_init_child);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-VSCODIUM-5-SANDBOX-CHECK-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
