/* SPDX-License-Identifier: MPL-2.0
 *
 * app_vscodium_libpm_test.c -- macOS-clean differential parity probe for
 * /usr/lib/libpmenergy.dylib and /usr/lib/libpmsample.dylib (APP-VSCODIUM-LIBPM-1).
 */

#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PM_V1_SIZE 408U
#define PM_V2_SIZE 440U
#define PM_V3_SIZE 456U

#define PM_OFF_PID 0x000U
#define PM_OFF_TOTAL_USER 0x084U
#define PM_OFF_TOTAL_SYSTEM 0x08cU
#define PM_OFF_TASK_PLATFORM_IDLE_WKUPS 0x09cU
#define PM_OFF_NETWORK_RECV_PACKETS 0x0c0U
#define PM_OFF_NETWORK_SENT_PACKETS 0x0c8U
#define PM_OFF_DISKIO_BYTESREAD 0x138U
#define PM_OFF_DISKIO_BYTESWRITTEN 0x140U
#define PM_OFF_TASK_ENERGY 0x170U

/* Safe sample flags (exclude 0x08 network sampling which can block on macOS). */
#define PM_SAFE_SAMPLE_FLAGS ((uint8_t)(0xffU & ~0x08U))

typedef struct {
    uint8_t raw[PM_V1_SIZE];
} pm_energy_v1_t;

typedef struct pm_samples_opaque *pm_samples_t;

/* Direct linked prototypes (from -lpmenergy and -lpmsample) */
extern double pm_mach_time_to_ns(uint64_t mach_time);
extern double pm_energy_impact(const void *pm_energy);
extern double pm_energy_impact_internal(const void *pm_energy, int version);
extern void pm_task_add(const void *a, const void *b, void *result);
extern void pm_task_add_version(const void *a, const void *b, void *result, int version);
extern void pm_task_subtract(const void *a, const void *b, void *result);
extern void pm_task_subtract_version(const void *a, const void *b, void *result, bool *underflow,
                                     int version);

extern int pm_sample_task(mach_port_t task, void *pm_energy, uint64_t mach_time, uint8_t flags);
extern int pm_sample_task_version(mach_port_t task, void *pm_energy, uint64_t mach_time,
                                  uint8_t flags, int version);
extern int pm_sample_task_and_pid(mach_port_t task, pid_t pid, void *pm_energy, uint64_t mach_time,
                                  uint8_t flags);
extern pm_samples_t pm_samples_init(void);
extern void pm_samples_destroy(pm_samples_t samples);
extern int pm_samples_sample(pm_samples_t samples, uint64_t mach_time, uint8_t flags);
extern int pm_samples_num_tasks(pm_samples_t samples);
extern void *pm_samples_get(pm_samples_t samples, pid_t pid);
extern pm_samples_t pm_samples_copy(pm_samples_t samples);
extern pm_samples_t pm_samples_delta(pm_samples_t current, pm_samples_t previous,
                                     pm_samples_t result);
extern int pm_samples_to_array(pm_samples_t samples, void *array, size_t count);

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    int ok = cond ? 1 : 0;
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, ok);
}

static void put_u64(uint8_t *buf, size_t off, uint64_t val) {
    memcpy(buf + off, &val, sizeof(val));
}

static uint64_t get_u64(const uint8_t *buf, size_t off) {
    uint64_t val = 0;
    memcpy(&val, buf + off, sizeof(val));
    return val;
}

static int near_double(double a, double b, double eps) {
    return isfinite(a) && isfinite(b) && fabs(a - b) <= eps;
}

int main(void) {
    static const char *const k_energy_syms[] = {
        "pm_energy_impact",         "pm_energy_impact_internal",
        "pm_mach_time_to_ns",       "pm_task_add",
        "pm_task_add_version",      "pm_task_subtract",
        "pm_task_subtract_version",
    };
    static const char *const k_sample_syms[] = {
        "pm_sample_pid",
        "pm_sample_pid_version",
        "pm_sample_task",
        "pm_sample_task_and_pid",
        "pm_sample_task_and_pid_version",
        "pm_sample_task_version",
        "pm_samples_copy",
        "pm_samples_copy_version",
        "pm_samples_delta",
        "pm_samples_delta_version",
        "pm_samples_destroy",
        "pm_samples_destroy_version",
        "pm_samples_get",
        "pm_samples_get_version",
        "pm_samples_init",
        "pm_samples_init_version",
        "pm_samples_num_tasks",
        "pm_samples_num_tasks_version",
        "pm_samples_sample",
        "pm_samples_sample_version",
        "pm_samples_to_array",
        "pm_samples_to_array_version",
    };

    void *h_energy = dlopen("/usr/lib/libpmenergy.dylib", RTLD_NOW);
    void *h_sample = dlopen("/usr/lib/libpmsample.dylib", RTLD_NOW);
    int energy_ok = (h_energy != NULL);
    int sample_ok = (h_sample != NULL);
    size_t i;

    for (i = 0; i < sizeof(k_energy_syms) / sizeof(k_energy_syms[0]); i++) {
        if (h_energy == NULL || dlsym(h_energy, k_energy_syms[i]) == NULL) {
            energy_ok = 0;
        }
    }
    for (i = 0; i < sizeof(k_sample_syms) / sizeof(k_sample_syms[0]); i++) {
        if (h_sample == NULL || dlsym(h_sample, k_sample_syms[i]) == NULL) {
            sample_ok = 0;
        }
    }
    check("dlopen_dlsym_libpmenergy_7", energy_ok);
    check("dlopen_dlsym_libpmsample_22", sample_ok);

    /* Timebase conversion */
    mach_timebase_info_data_t tb;
    memset(&tb, 0, sizeof(tb));
    check("mach_timebase_info_ok", mach_timebase_info(&tb) == KERN_SUCCESS && tb.denom != 0);
    check("pm_mach_time_to_ns_zero", near_double(pm_mach_time_to_ns(0), 0.0, 1e-9));
    {
        double expected_1000 = (1000.0 * (double)tb.numer) / (double)tb.denom;
        double expected_24m = (24000000.0 * (double)tb.numer) / (double)tb.denom;
        check("pm_mach_time_to_ns_1000",
              near_double(pm_mach_time_to_ns(1000), expected_1000, 1e-3));
        check("pm_mach_time_to_ns_24m",
              near_double(pm_mach_time_to_ns(24000000ULL), expected_24m, 1.0));
    }

    /* Synthetic energy impact formula parity */
    {
        uint8_t z[PM_V1_SIZE];
        memset(z, 0, sizeof(z));
        check("pm_energy_impact_zero", near_double(pm_energy_impact(z), 0.0, 1e-12));

        put_u64(z, PM_OFF_TASK_ENERGY, 1000000ULL);
        check("pm_energy_impact_task_energy", near_double(pm_energy_impact(z), 1.0, 1e-9));
        check("pm_energy_impact_internal_v1",
              near_double(pm_energy_impact_internal(z, 1), 1.0, 1e-9));
        check("pm_energy_impact_internal_v2",
              near_double(pm_energy_impact_internal(z, 2), 1.0, 1e-9));
        check("pm_energy_impact_internal_v3",
              near_double(pm_energy_impact_internal(z, 3), 1.0, 1e-9));

        memset(z, 0, sizeof(z));
        put_u64(z, PM_OFF_TASK_PLATFORM_IDLE_WKUPS, 1000ULL);
        check("pm_energy_impact_idle_wakeups", near_double(pm_energy_impact(z), 20.0, 1e-9));

        memset(z, 0, sizeof(z));
        put_u64(z, PM_OFF_NETWORK_RECV_PACKETS, 2500ULL);
        put_u64(z, PM_OFF_NETWORK_SENT_PACKETS, 2500ULL);
        check("pm_energy_impact_network_pkts", near_double(pm_energy_impact(z), 2.0, 1e-9));

        memset(z, 0, sizeof(z));
        put_u64(z, PM_OFF_DISKIO_BYTESREAD, 1000000ULL);
        put_u64(z, PM_OFF_DISKIO_BYTESWRITTEN, 1000000ULL);
        check("pm_energy_impact_disk_io", near_double(pm_energy_impact(z), 0.069, 1e-9));

        memset(z, 0, sizeof(z));
        put_u64(z, PM_OFF_TOTAL_USER, 1000000ULL);
        put_u64(z, PM_OFF_TOTAL_SYSTEM, 1000000ULL);
        check("pm_energy_impact_cpu_time",
              near_double(pm_energy_impact(z), pm_mach_time_to_ns(2000000ULL) * 1e-7, 1e-6));
    }

    /* Arithmetic: add / subtract / underflow */
    {
        uint8_t a[PM_V1_SIZE];
        uint8_t b[PM_V1_SIZE];
        uint8_t sum[PM_V1_SIZE];
        uint8_t diff[PM_V1_SIZE];
        bool underflow = true;

        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        memset(sum, 0, sizeof(sum));
        memset(diff, 0, sizeof(diff));

        put_u64(a, PM_OFF_TOTAL_USER, 500000ULL);
        put_u64(a, PM_OFF_TASK_ENERGY, 1000000ULL);
        put_u64(b, PM_OFF_TOTAL_USER, 750000ULL);
        put_u64(b, PM_OFF_TASK_ENERGY, 2500000ULL);

        pm_task_add(a, b, sum);
        check("pm_task_add_values", get_u64(sum, PM_OFF_TOTAL_USER) == 1250000ULL &&
                                        get_u64(sum, PM_OFF_TASK_ENERGY) == 3500000ULL);

        pm_task_subtract(sum, a, diff);
        check("pm_task_subtract_values", get_u64(diff, PM_OFF_TOTAL_USER) == 750000ULL &&
                                             get_u64(diff, PM_OFF_TASK_ENERGY) == 2500000ULL);

        pm_task_add_version(a, b, sum, 1);
        check("pm_task_add_version_1", get_u64(sum, PM_OFF_TASK_ENERGY) == 3500000ULL);

        underflow = true;
        pm_task_subtract_version(sum, a, diff, &underflow, 1);
        check("pm_task_subtract_version_no_underflow",
              !underflow && get_u64(diff, PM_OFF_TASK_ENERGY) == 2500000ULL);

        underflow = false;
        pm_task_subtract_version(a, b, diff, &underflow, 1);
        check("pm_task_subtract_version_underflow", underflow);
    }

    /* Live sampling of current task + struct boundary canaries */
    {
        uint8_t buf[512];
        pid_t self_pid = getpid();
        pid_t sampled_pid = 0;
        uint64_t now = mach_absolute_time();
        int rc;
        double ei;

        memset(buf, 0xA5, sizeof(buf));
        rc = pm_sample_task(mach_task_self(), buf, now, PM_SAFE_SAMPLE_FLAGS);
        memcpy(&sampled_pid, buf + PM_OFF_PID, sizeof(sampled_pid));
        ei = pm_energy_impact(buf);
        check("pm_sample_task_self_rc", rc == 0);
        check("pm_sample_task_self_pid", sampled_pid == self_pid);
        check("pm_sample_task_self_ei_valid", isfinite(ei) && ei >= 0.0);
        check("pm_sample_task_v1_bounds", buf[PM_V1_SIZE] == 0xA5);

        memset(buf, 0xA5, sizeof(buf));
        rc = pm_sample_task_and_pid(mach_task_self(), self_pid, buf, now, PM_SAFE_SAMPLE_FLAGS);
        memcpy(&sampled_pid, buf + PM_OFF_PID, sizeof(sampled_pid));
        ei = pm_energy_impact(buf);
        check("pm_sample_task_and_pid_rc", rc == 0 && sampled_pid == self_pid);
        check("pm_sample_task_and_pid_ei_valid", isfinite(ei) && ei >= 0.0);

        memset(buf, 0xA5, sizeof(buf));
        rc = pm_sample_task_version(mach_task_self(), buf, now, PM_SAFE_SAMPLE_FLAGS, 2);
        check("pm_sample_task_v2_bounds", rc == 0 && buf[PM_V2_SIZE] == 0xA5);

        memset(buf, 0xA5, sizeof(buf));
        rc = pm_sample_task_version(mach_task_self(), buf, now, PM_SAFE_SAMPLE_FLAGS, 3);
        check("pm_sample_task_v3_bounds", rc == 0 && buf[PM_V3_SIZE] == 0xA5);

        rc = pm_sample_task(MACH_PORT_NULL, buf, now, PM_SAFE_SAMPLE_FLAGS);
        check("pm_sample_task_null_port_fails", rc != 0);
    }

    /* pm_samples_* lifecycle (root on EdenOS guest; non-root returns NULL on macOS) */
    {
        pm_samples_t s = pm_samples_init();
        int lifecycle_ok = 0;
        if (geteuid() != 0) {
            lifecycle_ok = (s == NULL);
        } else if (s != NULL) {
            int sr = pm_samples_sample(s, mach_absolute_time(), PM_SAFE_SAMPLE_FLAGS);
            int nt = pm_samples_num_tasks(s);
            void *me = pm_samples_get(s, getpid());
            pm_samples_t c = pm_samples_copy(s);
            pm_samples_t d = pm_samples_init();
            pm_samples_t dr = (c != NULL && d != NULL) ? pm_samples_delta(s, c, d) : NULL;
            uint8_t arr[PM_V1_SIZE * 2];
            int copied = pm_samples_to_array(s, arr, 2);

            lifecycle_ok =
                (sr == 0 && nt >= 1 && me != NULL && c != NULL && dr != NULL &&
                 pm_samples_num_tasks(c) == nt && pm_samples_num_tasks(d) == nt && copied >= 1);
            if (d != NULL) {
                pm_samples_destroy(d);
            }
            if (c != NULL) {
                pm_samples_destroy(c);
            }
            pm_samples_destroy(s);
        }
        check("pm_samples_lifecycle_ok", lifecycle_ok);
    }

    if (h_sample != NULL) {
        dlclose(h_sample);
    }
    if (h_energy != NULL) {
        dlclose(h_energy);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-LIBPM-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
