/* SPDX-License-Identifier: MPL-2.0 */
/*
 * vscodium_sandbox_freedom_test.c -- EdenOS-only FREEDOM policy unit test
 * for /usr/lib/libsandbox.1.dylib (APP-VSCODIUM-SANDBOX-1).
 *
 * Verifies:
 *  - sandbox_apply(NULL) returns -1 with errno == EINVAL (no crash).
 *  - sandbox_set_param(NULL, ...) returns -1 with errno == EINVAL (no crash).
 *  - sandbox_compile_string(..., NULL) with NULL errorbuf does not crash.
 *  - sandbox_apply() succeeds (returns 0) on a strict "(deny default)"
 *    profile and NEVER locks down owner file I/O or process operations.
 */

#include "libsandbox.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("FREEDOM-CHECK %s=%s\n", name, ok ? "PASS" : "FAIL");
}

int main(void) {
    sandbox_params_t *params;
    sandbox_profile_t *prof;
    char *err = NULL;
    int rc;

    /* 1. NULL and empty profiles rejected cleanly */
    {
        sandbox_profile_t empty_prof = {NULL, NULL, 0};

        errno = 0;
        rc = sandbox_apply(NULL);
        record_check("apply_null_einval", rc == -1 && errno == EINVAL);

        errno = 0;
        rc = sandbox_apply_container(NULL, NULL);
        record_check("apply_container_null_einval", rc == -1 && errno == EINVAL);

        errno = 0;
        rc = sandbox_apply_container(NULL, "/tmp/eden-sandbox-container");
        record_check("apply_container_null_path_einval", rc == -1 && errno == EINVAL);

        errno = 0;
        rc = sandbox_apply_container(&empty_prof, NULL);
        record_check("apply_container_empty_einval", rc == -1 && errno == EINVAL);
    }

    /* 2. NULL params rejected cleanly */
    errno = 0;
    rc = sandbox_set_param(NULL, "K", "V");
    record_check("set_param_null_params", rc == -1 && errno == EINVAL);

    /* 3. Compile error with NULL errorbuf does not crash */
    prof = sandbox_compile_string("(broken-sbpl", NULL, NULL);
    record_check("compile_bad_null_errorbuf", prof == NULL);

    /* 4. Apply a strict deny-default profile (VSCodium Electron pattern) */
    params = sandbox_create_params();
    record_check("create_params", params != NULL);
    if (params != NULL) {
        rc = sandbox_set_param(params, "BUNDLE_PATH", "/Applications/VSCodium.app");
        record_check("set_param_bundle", rc == 0);
    }

    prof = sandbox_compile_string("(version 1) (deny default) (deny file-read*) (deny file-write*) "
                                  "(deny process-fork)",
                                  params, &err);
    record_check("compile_deny_default", prof != NULL && err == NULL);
    if (err != NULL) {
        free(err);
    }

    if (prof != NULL) {
        rc = sandbox_apply(prof);
        record_check("apply_deny_default_succeeds", rc == 0);
        rc = sandbox_apply_container(prof, NULL);
        record_check("apply_container_null_deny_default_succeeds", rc == 0);
        rc = sandbox_apply_container(prof, "/tmp/eden-sandbox-container");
        record_check("apply_container_path_deny_default_succeeds", rc == 0);
    } else {
        record_check("apply_deny_default_succeeds", 0);
        record_check("apply_container_null_deny_default_succeeds", 0);
        record_check("apply_container_path_deny_default_succeeds", 0);
    }

    /* 5. FREEDOM check: owner file create/write/read/unlink still works */
    {
        const char *path = "/tmp/eden-vscodium-sandbox-freedom.tmp";
        const char *payload = "eden-freedom-ok";
        char rbuf[32];
        int fd;
        ssize_t nw;
        ssize_t nr;
        int io_ok = 0;

        fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0600);
        if (fd >= 0) {
            nw = write(fd, payload, strlen(payload));
            if (nw == (ssize_t)strlen(payload) && lseek(fd, 0, SEEK_SET) == 0) {
                memset(rbuf, 0, sizeof(rbuf));
                nr = read(fd, rbuf, sizeof(rbuf) - 1);
                if (nr == (ssize_t)strlen(payload) && strcmp(rbuf, payload) == 0) {
                    io_ok = 1;
                }
            }
            close(fd);
            unlink(path);
        }
        record_check("freedom_file_rw_after_apply", io_ok);
    }

    /* 6. FREEDOM check: stat() on system path still works */
    {
        struct stat st;
        record_check("freedom_stat_usr_lib", stat("/usr/lib/libsandbox.1.dylib", &st) == 0);
    }

    /* 7. FREEDOM check: fork() + waitpid() still works after deny process-fork */
    {
        pid_t child = fork();
        int fork_ok = 0;
        if (child == 0) {
            _exit(42);
        } else if (child > 0) {
            int status = 0;
            if (waitpid(child, &status, 0) == child && WIFEXITED(status) &&
                WEXITSTATUS(status) == 42) {
                fork_ok = 1;
            }
        }
        record_check("freedom_fork_after_apply", fork_ok);
    }

    sandbox_free_profile(prof);
    sandbox_free_params(params);

    printf("FREEDOM-CHECKS=%d\n", g_checks);
    printf("FREEDOM-FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-SANDBOX-FREEDOM-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
