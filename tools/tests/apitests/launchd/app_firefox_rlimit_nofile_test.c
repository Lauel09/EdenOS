/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_firefox_rlimit_nofile_test.c -- Differential parity probe for
 * APP-FIREFOX-5: PID 1 launchd kern.maxfiles / kern.maxfilesperproc
 * and setrlimit(RLIMIT_NOFILE, ...) above OPEN_MAX (10240).
 */

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/types.h>

static int g_fails = 0;

static void check_int(const char *key, int got, int expected) {
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got %d expected %d\n", key, got, expected);
        g_fails++;
    }
}

static void check_u64(const char *key, uint64_t got, uint64_t expected) {
    printf("CHECK %s: %" PRIu64 "\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got %" PRIu64 " expected %" PRIu64 "\n", key, got, expected);
        g_fails++;
    }
}

static void test_raise_nofile(const char *tag, rlim_t target) {
    struct rlimit req;
    struct rlimit cur;
    char key[64];
    int rc;

    req.rlim_cur = target;
    req.rlim_max = RLIM_INFINITY;
    errno = 0;
    rc = setrlimit(RLIMIT_NOFILE, &req);
    snprintf(key, sizeof(key), "setrlimit_%s_rc", tag);
    check_int(key, rc, 0);

    cur.rlim_cur = 0;
    cur.rlim_max = 0;
    rc = getrlimit(RLIMIT_NOFILE, &cur);
    snprintf(key, sizeof(key), "getrlimit_%s_rc", tag);
    check_int(key, rc, 0);

    snprintf(key, sizeof(key), "getrlimit_%s_cur", tag);
    check_u64(key, (uint64_t)cur.rlim_cur, (uint64_t)target);
}

int main(void) {
    int maxfiles = 0;
    int maxfilesperproc = 0;
    size_t len;
    struct rlimit orig;
    struct rlimit bad;
    struct rlimit after;
    int rc;

    len = sizeof(maxfiles);
    rc = sysctlbyname("kern.maxfiles", &maxfiles, &len, NULL, 0);
    check_int("sysctl_maxfiles_rc", rc, 0);
    check_int("sysctl_maxfiles_ge_122880", maxfiles >= 122880 ? 1 : 0, 1);

    len = sizeof(maxfilesperproc);
    rc = sysctlbyname("kern.maxfilesperproc", &maxfilesperproc, &len, NULL, 0);
    check_int("sysctl_maxfilesperproc_rc", rc, 0);
    check_int("sysctl_maxfilesperproc_ge_61440", maxfilesperproc >= 61440 ? 1 : 0, 1);
    check_int("sysctl_maxfiles_ge_perproc", maxfiles >= maxfilesperproc ? 1 : 0, 1);

    orig.rlim_cur = 0;
    orig.rlim_max = 0;
    rc = getrlimit(RLIMIT_NOFILE, &orig);
    check_int("initial_getrlimit_rc", rc, 0);
    check_int("initial_rlim_cur_positive", orig.rlim_cur > 0 ? 1 : 0, 1);
    check_int("initial_rlim_cur_le_max", orig.rlim_cur <= orig.rlim_max ? 1 : 0, 1);

    printf("INFO kern.maxfiles=%d kern.maxfilesperproc=%d orig_cur=%" PRIu64 " orig_max=%" PRIu64
           "\n",
           maxfiles, maxfilesperproc, (uint64_t)orig.rlim_cur, (uint64_t)orig.rlim_max);

    /* Raise RLIMIT_NOFILE across OPEN_MAX (10240) and higher values. */
    test_raise_nofile("10240", 10240);
    test_raise_nofile("16384", 16384);
    test_raise_nofile("32768", 32768);

    /* Invalid case: rlim_cur > rlim_max with finite rlim_max must fail with EINVAL. */
    bad.rlim_cur = 4096;
    bad.rlim_max = 2048;
    errno = 0;
    rc = setrlimit(RLIMIT_NOFILE, &bad);
    check_int("invalid_cur_gt_max_rc", rc, -1);
    check_int("invalid_cur_gt_max_errno_einval", errno == EINVAL ? 1 : 0, 1);

    /* Restore original limit cleanly. */
    rc = setrlimit(RLIMIT_NOFILE, &orig);
    check_int("restore_setrlimit_rc", rc, 0);
    after.rlim_cur = 0;
    after.rlim_max = 0;
    rc = getrlimit(RLIMIT_NOFILE, &after);
    check_int("restore_getrlimit_rc", rc, 0);
    check_int("restore_cur_matches_orig", after.rlim_cur == orig.rlim_cur ? 1 : 0, 1);

    printf("FAILS=%d\n", g_fails);
    printf("APP-FIREFOX-5-RLIMIT-NOFILE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
