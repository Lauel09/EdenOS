/* SPDX-License-Identifier: MPL-2.0 */
/*
 * vscodium_sandbox_test.c -- macOS-clean differential parity test for
 * /usr/lib/libsandbox.1.dylib (APP-VSCODIUM-SANDBOX-1).
 *
 * Compiles and runs identically on host macOS (linked against -lsandbox)
 * and on EdenOS arm64. Verifies params lifecycle, NULL-argument EINVAL
 * handling, valid/invalid SBPL compilation, errorbuf ownership, and
 * sandbox_profile_t structure invariants.
 */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sandbox_params sandbox_params_t;

typedef struct sandbox_profile {
    char *builtin;
    uint8_t *data;
    size_t size;
} sandbox_profile_t;

extern sandbox_params_t *sandbox_create_params(void);
extern int sandbox_set_param(sandbox_params_t *params, const char *key, const char *value);
extern void sandbox_free_params(sandbox_params_t *params);
extern sandbox_profile_t *sandbox_compile_string(const char *data, sandbox_params_t *params,
                                                 char **errorbuf);
extern int sandbox_apply(sandbox_profile_t *profile);
extern int sandbox_apply_container(sandbox_profile_t *profile, const char *container);
extern void sandbox_free_profile(sandbox_profile_t *profile);

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

int main(void) {
    sandbox_params_t *params;
    sandbox_profile_t *prof;
    char *sentinel = (char *)(uintptr_t)0x1;
    char *err;
    int rc;

    /* 1. NULL frees are safe no-ops */
    sandbox_free_params(NULL);
    sandbox_free_profile(NULL);
    record_check("free_null", 1);

    /* 2. Parameter creation */
    params = sandbox_create_params();
    record_check("create_params", params != NULL);
    if (params == NULL) {
        goto done;
    }

    /* 3. Set, overwrite, and empty key/value handling */
    rc = sandbox_set_param(params, "HOME_DIR", "/tmp");
    record_check("set_param_valid", rc == 0);

    rc = sandbox_set_param(params, "HOME_DIR", "/var/tmp");
    record_check("set_param_update", rc == 0);

    rc = sandbox_set_param(params, "", "nonempty");
    record_check("set_param_empty_key", rc == 0);

    rc = sandbox_set_param(params, "EMPTY_VAL", "");
    record_check("set_param_empty_val", rc == 0);

    /* 4. Many parameters (exercises dynamic growth) */
    {
        int growth_ok = 1;
        for (int i = 0; i < 24; i++) {
            char kbuf[32];
            char vbuf[32];
            snprintf(kbuf, sizeof(kbuf), "PARAM_%d", i);
            snprintf(vbuf, sizeof(vbuf), "/path/%d", i);
            if (sandbox_set_param(params, kbuf, vbuf) != 0) {
                growth_ok = 0;
                break;
            }
        }
        record_check("set_param_growth", growth_ok);
    }

    /* 5. NULL key / NULL value return -1 with errno == EINVAL */
    errno = 0;
    rc = sandbox_set_param(params, NULL, "val");
    record_check("set_param_null_key", rc == -1 && errno == EINVAL);

    errno = 0;
    rc = sandbox_set_param(params, "KEY", NULL);
    record_check("set_param_null_val", rc == -1 && errno == EINVAL);

    /* 6. Compile valid SBPL with params */
    err = sentinel;
    prof = sandbox_compile_string("(version 1) (allow default)", params, &err);
    record_check("compile_valid_with_params", prof != NULL && err == sentinel &&
                                                  prof->builtin == NULL && prof->data != NULL &&
                                                  prof->size > 0);
    sandbox_free_profile(prof);

    /* 7. Compile valid SBPL with NULL params */
    err = sentinel;
    prof = sandbox_compile_string("(version 1) (allow default)", NULL, &err);
    record_check("compile_valid_null_params",
                 prof != NULL && err == sentinel && prof->data != NULL && prof->size > 0);
    sandbox_free_profile(prof);

    /* 8. Compile SBPL referencing a parameter */
    err = sentinel;
    prof = sandbox_compile_string("(version 1) (allow default) "
                                  "(allow file-read* (subpath (param \"HOME_DIR\")))",
                                  params, &err);
    record_check("compile_param_ref",
                 prof != NULL && err == sentinel && prof->data != NULL && prof->size > 0);
    sandbox_free_profile(prof);

    /* 9. Compile minimal version-only SBPL */
    err = sentinel;
    prof = sandbox_compile_string("(version 1)", NULL, &err);
    record_check("compile_version_only", prof != NULL && err == sentinel);
    sandbox_free_profile(prof);

    /* 10. Empty string fails and populates errorbuf */
    err = sentinel;
    prof = sandbox_compile_string("", params, &err);
    record_check("compile_empty", prof == NULL && err != NULL && err != sentinel && err[0] != '\0');
    if (err != NULL && err != sentinel) {
        free(err);
    }

    /* 11. Whitespace-only string fails and populates errorbuf */
    err = sentinel;
    prof = sandbox_compile_string("   \t\n  ", params, &err);
    record_check("compile_whitespace",
                 prof == NULL && err != NULL && err != sentinel && err[0] != '\0');
    if (err != NULL && err != sentinel) {
        free(err);
    }

    /* 12. NULL data fails and populates errorbuf */
    err = sentinel;
    prof = sandbox_compile_string(NULL, params, &err);
    record_check("compile_null_data",
                 prof == NULL && err != NULL && err != sentinel && err[0] != '\0');
    if (err != NULL && err != sentinel) {
        free(err);
    }

    /* 13. Missing (version N) fails and populates errorbuf */
    err = sentinel;
    prof = sandbox_compile_string("(allow default)", params, &err);
    record_check("compile_no_version",
                 prof == NULL && err != NULL && err != sentinel && err[0] != '\0');
    if (err != NULL && err != sentinel) {
        free(err);
    }

    /* 14. Unbalanced parentheses fail and populate errorbuf */
    err = sentinel;
    prof = sandbox_compile_string("(version 1) (allow default", params, &err);
    record_check("compile_syntax_error",
                 prof == NULL && err != NULL && err != sentinel && err[0] != '\0');
    if (err != NULL && err != sentinel) {
        free(err);
    }

    /* 15. Verify sandbox_apply and sandbox_apply_container symbols & empty-profile EINVAL */
    {
        int (*apply_fn)(sandbox_profile_t *) = &sandbox_apply;
        int (*apply_container_fn)(sandbox_profile_t *, const char *) = &sandbox_apply_container;
        sandbox_profile_t empty_prof = {NULL, NULL, 0};

        record_check("apply_symbol_nonnull", apply_fn != NULL);
        record_check("apply_container_symbol_nonnull", apply_container_fn != NULL);

        errno = 0;
        rc = sandbox_apply(&empty_prof);
        record_check("apply_empty_profile_einval", rc == -1 && errno == EINVAL);

        errno = 0;
        rc = sandbox_apply_container(&empty_prof, NULL);
        record_check("apply_container_empty_null_einval", rc == -1 && errno == EINVAL);

        errno = 0;
        rc = sandbox_apply_container(&empty_prof, "/tmp/container");
        record_check("apply_container_empty_path_einval", rc == -1 && errno == EINVAL);
    }

    sandbox_free_params(params);

done:
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-SANDBOX-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
