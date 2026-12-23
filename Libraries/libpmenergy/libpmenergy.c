/* SPDX-License-Identifier: MPL-2.0
 *
 * libpmenergy.c -- Clean-room /usr/lib/libpmenergy.dylib for EdenOS.
 *
 * Computes per-task Energy Impact scores and task energy delta/sum
 * arithmetic matching host macOS ABI and timebase scaling.
 */

#include "pmenergy.h"

#include <mach/mach_time.h>
#include <pthread.h>
#include <string.h>

static mach_timebase_info_data_t g_pm_timebase;
static pthread_once_t g_pm_timebase_once = PTHREAD_ONCE_INIT;

static void pm_init_timebase(void)
{
    mach_timebase_info_data_t tb;
    if (mach_timebase_info(&tb) == KERN_SUCCESS && tb.denom != 0) {
        g_pm_timebase = tb;
    } else {
        g_pm_timebase.numer = 1;
        g_pm_timebase.denom = 1;
    }
}

static uint64_t pm_read_u64(const uint8_t *buf, size_t off)
{
    uint64_t v = 0;
    memcpy(&v, buf + off, sizeof(v));
    return v;
}

static void pm_write_u64(uint8_t *buf, size_t off, uint64_t v)
{
    memcpy(buf + off, &v, sizeof(v));
}

static size_t pm_struct_size_for_version(int version)
{
    switch (version) {
    case PM_TASK_ENERGY_VERSION_1:
        return PM_TASK_ENERGY_DATA_V1_SIZE;
    case PM_TASK_ENERGY_VERSION_2:
        return PM_TASK_ENERGY_DATA_V2_SIZE;
    case 0:
    case PM_TASK_ENERGY_VERSION_3:
        return PM_TASK_ENERGY_DATA_V3_SIZE;
    default:
        return PM_TASK_ENERGY_DATA_V1_SIZE;
    }
}

double pm_mach_time_to_ns(uint64_t mach_time)
{
    pthread_once(&g_pm_timebase_once, pm_init_timebase);
    if (g_pm_timebase.denom == 0) {
        return 0.0;
    }
    return ((double)mach_time * (double)g_pm_timebase.numer) / (double)g_pm_timebase.denom;
}

double pm_energy_impact_internal(const pm_task_energy_data_t *pm_energy, int version)
{
    const uint8_t *raw;
    double impact = 0.0;

    (void)version;
    if (pm_energy == NULL) {
        return 0.0;
    }

    raw = (const uint8_t *)pm_energy;

    /* CPU user + system time: 10 ms (1e7 ns) == 1.0 Energy Impact unit. */
    impact += pm_mach_time_to_ns(pm_read_u64(raw, PM_OFF_TOTAL_USER)) * 1e-7;
    impact += pm_mach_time_to_ns(pm_read_u64(raw, PM_OFF_TOTAL_SYSTEM)) * 1e-7;

    /* Platform idle wakeups: 0.02 EI per wakeup. */
    impact += (double)pm_read_u64(raw, PM_OFF_TASK_PLATFORM_IDLE_WKUPS) * 0.02;

    /* Network packets: 0.0004 EI per packet. */
    impact += (double)pm_read_u64(raw, PM_OFF_NETWORK_RECV_PACKETS) * 0.0004;
    impact += (double)pm_read_u64(raw, PM_OFF_NETWORK_SENT_PACKETS) * 0.0004;

    /* Disk I/O bytes. */
    impact += (double)pm_read_u64(raw, PM_OFF_DISKIO_BYTESREAD) * 4.5e-8;
    impact += (double)pm_read_u64(raw, PM_OFF_DISKIO_BYTESWRITTEN) * 2.4e-8;

    /* GPU time. */
    impact += (double)pm_read_u64(raw, PM_OFF_GPU_TIME) * 7.3728e-4;

    /* Direct energy counter (nanojoules -> millijoules / EI). */
    impact += (double)pm_read_u64(raw, PM_OFF_TASK_ENERGY) * 1e-6;

    return impact;
}

double pm_energy_impact(const pm_task_energy_data_t *pm_energy)
{
    return pm_energy_impact_internal(pm_energy, PM_TASK_ENERGY_VERSION_DEFAULT);
}

static const size_t k_pm_counter_offsets_v1[] = {
    PM_OFF_TOTAL_USER,
    PM_OFF_TOTAL_SYSTEM,
    PM_OFF_TASK_INTERRUPT_WAKEUPS,
    PM_OFF_TASK_PLATFORM_IDLE_WKUPS,
    PM_OFF_TIMER_WAKEUPS_BIN_1,
    PM_OFF_TIMER_WAKEUPS_BIN_2,
    PM_OFF_NETWORK_RECV_PACKETS,
    PM_OFF_NETWORK_SENT_PACKETS,
    PM_OFF_DISKIO_BYTESREAD,
    PM_OFF_DISKIO_BYTESWRITTEN,
    PM_OFF_GPU_TIME,
    PM_OFF_TASK_ENERGY,
    PM_OFF_TIMESTAMP,
    PM_OFF_SAMPLE_TIME,
};

static void pm_task_arith_version(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                                  pm_task_energy_data_t *result, bool subtract, bool *underflow,
                                  int version)
{
    const uint8_t *ra;
    const uint8_t *rb;
    uint8_t *ro;
    size_t sz;
    bool had_underflow = false;
    size_t i;

    if (underflow != NULL) {
        *underflow = false;
    }
    if (a == NULL || b == NULL || result == NULL) {
        return;
    }

    sz = pm_struct_size_for_version(version);
    ra = (const uint8_t *)a;
    rb = (const uint8_t *)b;
    ro = (uint8_t *)result;

    if (ro != ra) {
        memcpy(ro, ra, sz);
    }

    for (i = 0; i < sizeof(k_pm_counter_offsets_v1) / sizeof(k_pm_counter_offsets_v1[0]); i++) {
        size_t off = k_pm_counter_offsets_v1[i];
        uint64_t va;
        uint64_t vb;
        uint64_t vr;

        if (off + sizeof(uint64_t) > sz) {
            continue;
        }
        va = pm_read_u64(ra, off);
        vb = pm_read_u64(rb, off);
        if (subtract) {
            if (va < vb) {
                had_underflow = true;
            }
            vr = va - vb;
        } else {
            vr = va + vb;
        }
        pm_write_u64(ro, off, vr);
    }

    if (underflow != NULL) {
        *underflow = had_underflow;
    }
}

void pm_task_add_version(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                         pm_task_energy_data_t *result, int version)
{
    pm_task_arith_version(a, b, result, false, NULL, version);
}

void pm_task_add(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                 pm_task_energy_data_t *result)
{
    pm_task_add_version(a, b, result, PM_TASK_ENERGY_VERSION_DEFAULT);
}

void pm_task_subtract_version(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                              pm_task_energy_data_t *result, bool *underflow, int version)
{
    pm_task_arith_version(a, b, result, true, underflow, version);
}

void pm_task_subtract(const pm_task_energy_data_t *a, const pm_task_energy_data_t *b,
                      pm_task_energy_data_t *result)
{
    bool ignored = false;
    pm_task_subtract_version(a, b, result, &ignored, PM_TASK_ENERGY_VERSION_DEFAULT);
}
