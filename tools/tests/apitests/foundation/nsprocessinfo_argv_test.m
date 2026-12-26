/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsprocessinfo_argv_test.m — FND-NSPROCESSINFO-ARGV differential API test
 * Found by ticket APP-FIREFOX-11.
 *
 * Verifies macOS parity for NSProcessInfo -arguments / -processName and
 * NSUserDefaults +standardUserDefaults when a child is spawned with a custom
 * argv block containing trailing NULLs and when main() mutates argv pointers,
 * argv string contents, or _NSGetArgc()/_NSGetArgv() before Foundation's
 * NSProcessInfo is first queried.
 */

#import <Foundation/Foundation.h>
#include <crt_externs.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static void check_eq_long(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: %ld\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL got=%ld expected=%ld\n", name, got, expected);
    }
}

static void derive_expected_process_name(const char *argv0, char *buf, size_t buf_sz) {
    const char *base = strrchr(argv0, '/');
    base = base ? (base + 1) : argv0;
    size_t len = strlen(base);
    if (len >= buf_sz) {
        len = buf_sz - 1;
    }
    memcpy(buf, base, len);
    buf[len] = '\0';
    /* Match -[NSString stringByDeletingPathExtension] for a non-leading dot. */
    char *dot = strrchr(buf, '.');
    if (dot != NULL && dot != buf) {
        *dot = '\0';
    }
}

static int run_child_checks(const char *orig_argv0, const char *expected_pname, int expected_argc,
                            const char *const *expected_rest) {
    @autoreleasepool {
        NSProcessInfo *pi = [NSProcessInfo processInfo];
        NSArray *args = [pi arguments];
        NSString *pname = [pi processName];
        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];

        if (args == nil || (int)[args count] != expected_argc) {
            fprintf(stderr, "CHILD_FAIL count got=%lu expected=%d\n", (unsigned long)[args count],
                    expected_argc);
            return 2;
        }
        NSString *exp0 = [NSString stringWithUTF8String:orig_argv0];
        if (![[args objectAtIndex:0] isEqualToString:exp0]) {
            fprintf(stderr, "CHILD_FAIL arg0 got=%s expected=%s\n",
                    [[args objectAtIndex:0] UTF8String], orig_argv0);
            return 3;
        }
        for (int i = 1; i < expected_argc; i++) {
            NSString *exp = [NSString stringWithUTF8String:expected_rest[i - 1]];
            if (![[args objectAtIndex:(NSUInteger)i] isEqualToString:exp]) {
                fprintf(stderr, "CHILD_FAIL arg[%d] got=%s expected=%s\n", i,
                        [[args objectAtIndex:(NSUInteger)i] UTF8String], expected_rest[i - 1]);
                return 4;
            }
        }
        NSString *expPname = [NSString stringWithUTF8String:expected_pname];
        if (pname == nil || ![pname isEqualToString:expPname]) {
            fprintf(stderr, "CHILD_FAIL processName got=%s expected=%s\n",
                    pname ? [pname UTF8String] : "(nil)", expected_pname);
            return 5;
        }
        if (ud == nil) {
            fprintf(stderr, "CHILD_FAIL standardUserDefaults is nil\n");
            return 6;
        }
    }
    return 0;
}

static int spawn_and_wait(const char *self_path, char *const child_argv[], int *exit_code_out,
                          int *signal_out) {
    pid_t pid = -1;
    int rc = posix_spawn(&pid, self_path, NULL, NULL, child_argv, environ);
    if (rc != 0) {
        *exit_code_out = -1;
        *signal_out = -1;
        return rc;
    }
    int status = 0;
    pid_t w = waitpid(pid, &status, 0);
    if (w < 0) {
        *exit_code_out = -1;
        *signal_out = -1;
        return -1;
    }
    if (WIFEXITED(status)) {
        *exit_code_out = WEXITSTATUS(status);
        *signal_out = 0;
    } else if (WIFSIGNALED(status)) {
        *exit_code_out = -1;
        *signal_out = WTERMSIG(status);
    } else {
        *exit_code_out = -1;
        *signal_out = -1;
    }
    return 0;
}

int main(int argc, char *argv[]) {
    /* Child modes mutate raw argv BEFORE any Foundation/ObjC call runs. */
    if (argc >= 2 && strcmp(argv[1], "--child-trailing-nulls") == 0) {
        char orig0[512];
        char exp_pname[256];
        snprintf(orig0, sizeof(orig0), "%s", argv[0]);
        derive_expected_process_name(orig0, exp_pname, sizeof(exp_pname));
        const char *rest[] = {"--child-trailing-nulls", "alpha", "beta-2", "gamma_3"};
        return run_child_checks(orig0, exp_pname, 5, rest);
    }

    if (argc >= 2 && strcmp(argv[1], "--child-null-mid") == 0) {
        char orig0[512];
        char exp_pname[256];
        snprintf(orig0, sizeof(orig0), "%s", argv[0]);
        derive_expected_process_name(orig0, exp_pname, sizeof(exp_pname));
        /* Simulate Firefox GPU Helper / getopt nulling mid-argv entries before Foundation runs. */
        if (argc >= 5) {
            argv[2] = NULL;
            argv[3] = NULL;
        }
        const char *rest[] = {"--child-null-mid", "argA", "argB", "argC"};
        return run_child_checks(orig0, exp_pname, 5, rest);
    }

    if (argc >= 2 && strcmp(argv[1], "--child-mutate-str") == 0) {
        char orig0[512];
        char exp_pname[256];
        snprintf(orig0, sizeof(orig0), "%s", argv[0]);
        derive_expected_process_name(orig0, exp_pname, sizeof(exp_pname));
        if (argc >= 4) {
            argv[2][0] = 'X';
            argv[2][1] = 'Y';
            argv[3][0] = '\0';
        }
        const char *rest[] = {"--child-mutate-str", "origA", "origB"};
        return run_child_checks(orig0, exp_pname, 4, rest);
    }

    if (argc >= 2 && strcmp(argv[1], "--child-null-argv0") == 0) {
        char orig0[512];
        char exp_pname[256];
        snprintf(orig0, sizeof(orig0), "%s", argv[0]);
        derive_expected_process_name(orig0, exp_pname, sizeof(exp_pname));
        argv[0] = NULL;
        argv[1] = NULL;
        *(_NSGetArgc()) = 1;
        const char *rest[] = {"--child-null-argv0", "tail1"};
        return run_child_checks(orig0, exp_pname, 3, rest);
    }

    if (argc >= 2 && strcmp(argv[1], "--child-null-nsgetargv") == 0) {
        char orig0[512];
        char exp_pname[256];
        snprintf(orig0, sizeof(orig0), "%s", argv[0]);
        derive_expected_process_name(orig0, exp_pname, sizeof(exp_pname));
        *(_NSGetArgv()) = NULL;
        const char *rest[] = {"--child-null-nsgetargv", "keep"};
        return run_child_checks(orig0, exp_pname, 3, rest);
    }

    /* Parent orchestrator */
    @autoreleasepool {
        char self_path_resolved[PATH_MAX];
        const char *self_path = argv[0];
        if (self_path[0] != '/' && realpath(argv[0], self_path_resolved) != NULL) {
            self_path = self_path_resolved;
        }

        /* 0. Self sanity check */
        NSArray *selfArgs = [[NSProcessInfo processInfo] arguments];
        check_bool("parent_args_non_empty", selfArgs != nil && [selfArgs count] >= 1);
        check_bool("parent_process_name_non_empty",
                   [[[NSProcessInfo processInfo] processName] length] > 0);
        check_bool("parent_user_defaults_non_nil", [NSUserDefaults standardUserDefaults] != nil);

        /* 1. Child with custom argv block containing real entries + trailing NULLs */
        {
            char *child_argv[10] = {
                (char *)self_path,
                (char *)"--child-trailing-nulls",
                (char *)"alpha",
                (char *)"beta-2",
                (char *)"gamma_3",
                NULL,
                NULL,
                NULL,
                NULL,
                NULL,
            };
            int ec = -1, sig = -1;
            int sp = spawn_and_wait(self_path, child_argv, &ec, &sig);
            check_eq_long("child_trailing_nulls_spawn", sp, 0);
            check_eq_long("child_trailing_nulls_sig", sig, 0);
            check_eq_long("child_trailing_nulls_rc", ec, 0);
        }

        /* 2. Child that nulls mid-argv entries before querying NSProcessInfo/NSUserDefaults */
        {
            char *child_argv[8] = {
                (char *)self_path,
                (char *)"--child-null-mid",
                (char *)"argA",
                (char *)"argB",
                (char *)"argC",
                NULL,
                NULL,
                NULL,
            };
            int ec = -1, sig = -1;
            int sp = spawn_and_wait(self_path, child_argv, &ec, &sig);
            check_eq_long("child_null_mid_spawn", sp, 0);
            check_eq_long("child_null_mid_sig", sig, 0);
            check_eq_long("child_null_mid_rc", ec, 0);
        }

        /* 3. Child that mutates argv string bytes in place before querying NSProcessInfo */
        {
            char *child_argv[6] = {
                (char *)self_path,
                (char *)"--child-mutate-str",
                (char *)"origA",
                (char *)"origB",
                NULL,
                NULL,
            };
            int ec = -1, sig = -1;
            int sp = spawn_and_wait(self_path, child_argv, &ec, &sig);
            check_eq_long("child_mutate_str_spawn", sp, 0);
            check_eq_long("child_mutate_str_sig", sig, 0);
            check_eq_long("child_mutate_str_rc", ec, 0);
        }

        /* 4. Child that sets argv[0]=NULL and decrements *_NSGetArgc() before querying */
        {
            char *child_argv[5] = {
                (char *)self_path, (char *)"--child-null-argv0", (char *)"tail1", NULL, NULL,
            };
            int ec = -1, sig = -1;
            int sp = spawn_and_wait(self_path, child_argv, &ec, &sig);
            check_eq_long("child_null_argv0_spawn", sp, 0);
            check_eq_long("child_null_argv0_sig", sig, 0);
            check_eq_long("child_null_argv0_rc", ec, 0);
        }

        /* 5. Child that sets *_NSGetArgv() = NULL before querying */
        {
            char *child_argv[5] = {
                (char *)self_path, (char *)"--child-null-nsgetargv", (char *)"keep", NULL, NULL,
            };
            int ec = -1, sig = -1;
            int sp = spawn_and_wait(self_path, child_argv, &ec, &sig);
            check_eq_long("child_null_nsgetargv_spawn", sp, 0);
            check_eq_long("child_null_nsgetargv_sig", sig, 0);
            check_eq_long("child_null_nsgetargv_rc", ec, 0);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("FND-NSPROCESSINFO-ARGV-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
