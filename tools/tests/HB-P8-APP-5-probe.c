/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-APP-5-probe.c -- Guest verification probe for P8-APP-5:
 *   1. __isPlatformVersionAtLeast, __isOSVersionAtLeast, _availability_version_check
 *   2. LC_DYLD_CHAINED_FIXUPS + flat-lookup .node bundle + weak-import NULL + FREEDOM codesign
 *   3. dyld_shared_cache active mapping + 6x helper spawn latency (< 300ms median on arm64 HVF)
 */

#include <dlfcn.h>
#include <errno.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

extern int32_t __isPlatformVersionAtLeast(uint32_t platform,
                                          uint32_t major,
                                          uint32_t minor,
                                          uint32_t subminor);
extern int32_t __isOSVersionAtLeast(int32_t major,
                                    int32_t minor,
                                    int32_t subminor);

typedef uint32_t dyld_platform_t;
typedef struct {
    dyld_platform_t platform;
    uint32_t version;
} dyld_build_version_t;

extern bool _availability_version_check(uint32_t count,
                                        const dyld_build_version_t versions[]);

extern const void *_dyld_get_shared_cache_range(size_t *length);

/* Host symbol exported for flat dynamic_lookup from HB-P8-APP-5-addon.node */
__attribute__((visibility("default")))
int napi_eden_host_add(int a, int b)
{
    return a + b;
}

static int g_fails = 0;

static void check(const char *name, int cond, const char *detail)
{
    if (cond) {
        printf("PASS: %s (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static int cmp_double(const void *a, const void *b)
{
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void test_availability(void)
{
    int32_t r1015 = __isPlatformVersionAtLeast(1, 10, 15, 0);
    int32_t r1400 = __isPlatformVersionAtLeast(1, 14, 0, 0);
    int32_t r9900 = __isPlatformVersionAtLeast(1, 99, 0, 0);
    int32_t os14  = __isOSVersionAtLeast(14, 0, 0);
    int32_t os99  = __isOSVersionAtLeast(99, 0, 0);

    char buf[128];
    snprintf(buf, sizeof(buf), "10.15=%d 14.0=%d 99.0=%d", r1015, r1400, r9900);
    check("avail.isPlatformVersionAtLeast", r1015 == 1 && r1400 == 1 && r9900 == 0, buf);

    snprintf(buf, sizeof(buf), "14.0=%d 99.0=%d", os14, os99);
    check("avail.isOSVersionAtLeast", os14 == 1 && os99 == 0, buf);

    dyld_build_version_t v14 = { 1 /* PLATFORM_MACOS */, (14u << 16) };
    dyld_build_version_t v99 = { 1 /* PLATFORM_MACOS */, (99u << 16) };
    bool av14 = _availability_version_check(1, &v14);
    bool av99 = _availability_version_check(1, &v99);
    snprintf(buf, sizeof(buf), "v14=%d v99=%d", av14 ? 1 : 0, av99 ? 1 : 0);
    check("avail.availability_version_check", av14 && !av99, buf);
}

static void test_chained_node_addon(void)
{
    const char *addon_path = "/usr/local/lib/HB-P8-APP-5-addon.node";
    void *h = dlopen(addon_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        check("dyld.chained_node_dlopen", 0, dlerror());
        return;
    }
    check("dyld.chained_node_dlopen", 1, addon_path);

    typedef int (*addon_entry_fn)(int *, int *, int *);
    addon_entry_fn entry = (addon_entry_fn)dlsym(h, "addon_entry");
    if (!entry) {
        check("dyld.chained_node_dlsym", 0, dlerror());
        dlclose(h);
        return;
    }

    int sum = 0, weak_null = 0, rebase_ok = 0;
    int rc = entry(&sum, &weak_null, &rebase_ok);
    char buf[128];
    snprintf(buf, sizeof(buf), "rc=%d sum=%d weak_null=%d rebase_ok=%d",
             rc, sum, weak_null, rebase_ok);
    check("dyld.chained_node_fixups_and_flat_lookup",
          rc == 0 && sum == 42 && weak_null == 1 && rebase_ok == 1, buf);

    int crc = dlclose(h);
    check("dyld.chained_node_dlclose", crc == 0, crc == 0 ? "closed" : "dlclose_err");
}

static void test_shared_cache_and_spawns(void)
{
    size_t cache_len = 0;
    const void *cache_base = _dyld_get_shared_cache_range(&cache_len);
    char buf[160];
    snprintf(buf, sizeof(buf), "base=%p len=%zu (%.1f MB)",
             cache_base, cache_len, (double)cache_len / (1024.0 * 1024.0));
    check("dyld.shared_cache_mapped", cache_base != NULL && cache_len > 0, buf);

    /* Verify libSystem (printf) resides inside mapped shared cache */
    uintptr_t paddr = (uintptr_t)&printf;
    uintptr_t cbase = (uintptr_t)cache_base;
    int in_cache = (cache_base != NULL && paddr >= cbase && paddr < cbase + cache_len);
    snprintf(buf, sizeof(buf), "printf=%p in_cache=%d", (void *)paddr, in_cache);
    check("dyld.libsystem_in_shared_cache", in_cache, buf);

    /* Spawn helper 6 times and measure median latency */
    const char *helper = "/usr/local/bin/HB-P8-APP-5-helper";
    char *argv[] = { (char *)helper, NULL };
    double samples[6];
    int ok_spawns = 0;

    for (int i = 0; i < 6; i++) {
        double t0 = now_ms();
        pid_t pid = -1;
        int rc = posix_spawn(&pid, helper, NULL, NULL, argv, environ);
        if (rc != 0) {
            samples[i] = 99999.0;
            continue;
        }
        int status = 0;
        pid_t w = waitpid(pid, &status, 0);
        double t1 = now_ms();
        samples[i] = t1 - t0;
        if (w == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            ok_spawns++;
        }
    }

    double sorted[6];
    memcpy(sorted, samples, sizeof(samples));
    qsort(sorted, 6, sizeof(double), cmp_double);
    double median_ms = (sorted[2] + sorted[3]) * 0.5;

    snprintf(buf, sizeof(buf),
             "ok=%d/6 times=[%.1f,%.1f,%.1f,%.1f,%.1f,%.1f]ms median=%.1fms",
             ok_spawns, samples[0], samples[1], samples[2],
             samples[3], samples[4], samples[5], median_ms);
    check("dyld.helper_6x_spawns_ok", ok_spawns == 6, buf);

#if defined(__aarch64__)
    snprintf(buf, sizeof(buf), "median=%.1fms (threshold < 300ms HVF)", median_ms);
    check("dyld.helper_spawn_latency_hvf", median_ms < 300.0, buf);
#else
    snprintf(buf, sizeof(buf), "median=%.1fms (TCG informational)", median_ms);
    check("dyld.helper_spawn_latency_tcg", ok_spawns == 6, buf);
#endif
}

int main(void)
{
    printf("=== HB-P8-APP-5-probe starting ===\n");
    fflush(stdout);

    test_availability();
    test_chained_node_addon();
    test_shared_cache_and_spawns();

    printf("=== HB-P8-APP-5-probe done (fails=%d) ===\n", g_fails);
    fflush(stdout);
    return g_fails ? 1 : 0;
}
