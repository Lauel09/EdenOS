/* SPDX-License-Identifier: MPL-2.0
 *
 * libpmsample.c -- Clean-room /usr/lib/libpmsample.dylib for EdenOS.
 *
 * Samples per-task and system-wide resource usage via proc_pid_rusage(),
 * proc_name(), proc_listallpids(), pid_for_task(), and task_info().
 */

#include "pmsample.h"

#include <mach/mach.h>
#include <mach/mach_time.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

extern int proc_pid_rusage(int pid, int flavor, rusage_info_t *buffer);
extern int proc_name(int pid, void *buffer, uint32_t buffersize);
extern int proc_listallpids(void *buffer, int buffersize);

struct pm_samples_state {
    int version;
    size_t elem_size;
    size_t count;
    size_t capacity;
    uint8_t *entries;
};

static size_t pm_sample_struct_size(int version)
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

static void pm_put_u64(uint8_t *buf, size_t off, uint64_t val)
{
    memcpy(buf + off, &val, sizeof(val));
}

static pid_t pm_entry_pid(const uint8_t *entry)
{
    pid_t pid = 0;
    memcpy(&pid, entry + PM_OFF_PID, sizeof(pid));
    return pid;
}

static uint64_t pm_time_value_to_mach(const time_value_t *tv)
{
    mach_timebase_info_data_t tb;
    uint64_t ns;

    if (tv == NULL) {
        return 0;
    }
    ns = ((uint64_t)(uint32_t)tv->seconds * 1000000000ULL) +
         ((uint64_t)(uint32_t)tv->microseconds * 1000ULL);
    if (mach_timebase_info(&tb) == KERN_SUCCESS && tb.numer != 0) {
        return (ns * (uint64_t)tb.denom) / (uint64_t)tb.numer;
    }
    return ns;
}

int pm_sample_task_and_pid_version(mach_port_t task, pid_t pid, pm_task_energy_data_t *pm_energy,
                                   uint64_t mach_time, uint8_t flags, int version)
{
    uint8_t *raw;
    size_t sz;
    struct rusage_info_v4 ri;
    int got_rusage = 0;

    if (pm_energy == NULL) {
        return -1;
    }

    sz = pm_sample_struct_size(version);
    raw = (uint8_t *)pm_energy;
    memset(raw, 0, sz);

    if (pid <= 0 && task != MACH_PORT_NULL) {
        if (task == mach_task_self()) {
            pid = getpid();
        } else {
            int resolved = 0;
            if (pid_for_task(task, &resolved) == KERN_SUCCESS && resolved > 0) {
                pid = (pid_t)resolved;
            }
        }
    }

    if (pid <= 0 && task == MACH_PORT_NULL) {
        return -1;
    }

    memcpy(raw + PM_OFF_PID, &pid, sizeof(pid));

    if (pid > 0 && (flags & PM_SAMPLE_NAME) != 0) {
        char namebuf[PM_NAME_LEN];
        memset(namebuf, 0, sizeof(namebuf));
        if (proc_name(pid, namebuf, (uint32_t)sizeof(namebuf)) > 0) {
            namebuf[sizeof(namebuf) - 1] = '\0';
            memcpy(raw + PM_OFF_NAME, namebuf, sizeof(namebuf));
        }
    }

    if (pid > 0) {
        memset(&ri, 0, sizeof(ri));
        if (proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&ri) == 0) {
            got_rusage = 1;
        }
    }

    if (got_rusage) {
        if ((flags & PM_SAMPLE_CPU) != 0) {
            pm_put_u64(raw, PM_OFF_TOTAL_USER, ri.ri_user_time);
            pm_put_u64(raw, PM_OFF_TOTAL_SYSTEM, ri.ri_system_time);
            pm_put_u64(raw, PM_OFF_TASK_INTERRUPT_WAKEUPS, ri.ri_interrupt_wkups);
            pm_put_u64(raw, PM_OFF_TASK_PLATFORM_IDLE_WKUPS, ri.ri_pkg_idle_wkups);
        }
        if ((flags & PM_SAMPLE_DISK) != 0) {
            pm_put_u64(raw, PM_OFF_DISKIO_BYTESREAD, ri.ri_diskio_bytesread);
            pm_put_u64(raw, PM_OFF_DISKIO_BYTESWRITTEN, ri.ri_diskio_byteswritten);
        }
    } else if (task != MACH_PORT_NULL) {
        task_basic_info_64_data_t basic;
        mach_msg_type_number_t count = TASK_BASIC_INFO_64_COUNT;
        memset(&basic, 0, sizeof(basic));
        if (task_info(task, TASK_BASIC_INFO_64, (task_info_t)&basic, &count) != KERN_SUCCESS) {
            return -1;
        }
        if ((flags & PM_SAMPLE_CPU) != 0) {
            pm_put_u64(raw, PM_OFF_TOTAL_USER, pm_time_value_to_mach(&basic.user_time));
            pm_put_u64(raw, PM_OFF_TOTAL_SYSTEM, pm_time_value_to_mach(&basic.system_time));
        }
    } else {
        return -1;
    }

    pm_put_u64(raw, PM_OFF_TIMESTAMP, mach_time);
    pm_put_u64(raw, PM_OFF_FLAGS, (uint64_t)flags);
    pm_put_u64(raw, PM_OFF_SAMPLE_TIME, mach_time);
    return 0;
}

int pm_sample_task_and_pid(mach_port_t task, pid_t pid, pm_task_energy_data_t *pm_energy,
                           uint64_t mach_time, uint8_t flags)
{
    return pm_sample_task_and_pid_version(task, pid, pm_energy, mach_time, flags,
                                          PM_TASK_ENERGY_VERSION_DEFAULT);
}

int pm_sample_task_version(mach_port_t task, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                           uint8_t flags, int version)
{
    pid_t pid = 0;
    if (task == MACH_PORT_NULL) {
        return -1;
    }
    if (task == mach_task_self()) {
        pid = getpid();
    } else {
        int resolved = 0;
        if (pid_for_task(task, &resolved) == KERN_SUCCESS && resolved > 0) {
            pid = (pid_t)resolved;
        }
    }
    return pm_sample_task_and_pid_version(task, pid, pm_energy, mach_time, flags, version);
}

int pm_sample_task(mach_port_t task, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                   uint8_t flags)
{
    return pm_sample_task_version(task, pm_energy, mach_time, flags,
                                  PM_TASK_ENERGY_VERSION_DEFAULT);
}

int pm_sample_pid_version(pid_t pid, pm_task_energy_data_t *pm_energy, uint64_t mach_time,
                          uint8_t flags, int version)
{
    mach_port_t task = MACH_PORT_NULL;
    if (pid <= 0) {
        return -1;
    }
    if (pid == getpid()) {
        task = mach_task_self();
    }
    return pm_sample_task_and_pid_version(task, pid, pm_energy, mach_time, flags, version);
}

int pm_sample_pid(pid_t pid, pm_task_energy_data_t *pm_energy, uint64_t mach_time, uint8_t flags)
{
    return pm_sample_pid_version(pid, pm_energy, mach_time, flags, PM_TASK_ENERGY_VERSION_DEFAULT);
}

static int pm_samples_reserve(struct pm_samples_state *st, size_t cap)
{
    uint8_t *buf;
    if (cap <= st->capacity) {
        return 0;
    }
    buf = (uint8_t *)realloc(st->entries, cap * st->elem_size);
    if (buf == NULL) {
        return -1;
    }
    st->entries = buf;
    st->capacity = cap;
    return 0;
}

pm_samples_t pm_samples_init_version(int version)
{
    struct pm_samples_state *st;

    if (geteuid() != 0) {
        return NULL;
    }

    st = (struct pm_samples_state *)calloc(1, sizeof(*st));
    if (st == NULL) {
        return NULL;
    }
    st->version = (version == 0) ? PM_TASK_ENERGY_VERSION_3 : version;
    st->elem_size = pm_sample_struct_size(st->version);
    return st;
}

pm_samples_t pm_samples_init(void)
{
    return pm_samples_init_version(PM_TASK_ENERGY_VERSION_DEFAULT);
}

void pm_samples_destroy_version(pm_samples_t samples, int version)
{
    (void)version;
    if (samples == NULL) {
        return;
    }
    free(samples->entries);
    free(samples);
}

void pm_samples_destroy(pm_samples_t samples)
{
    pm_samples_destroy_version(samples, PM_TASK_ENERGY_VERSION_DEFAULT);
}

int pm_samples_sample_version(pm_samples_t samples, uint64_t mach_time, uint8_t flags, int version)
{
    int bytes;
    int max_pids;
    pid_t *pids;
    int n;
    int i;
    int eff_ver;

    if (samples == NULL) {
        return -1;
    }

    eff_ver = (version > 0) ? version : samples->version;
    samples->count = 0;

    bytes = proc_listallpids(NULL, 0);
    if (bytes <= 0) {
        /* Fallback to sampling self if proc_listallpids is unavailable. */
        if (pm_samples_reserve(samples, 1) != 0) {
            return -1;
        }
        if (pm_sample_pid_version(getpid(), (pm_task_energy_data_t *)samples->entries, mach_time,
                                  flags, eff_ver) == 0) {
            samples->count = 1;
            return 0;
        }
        return -1;
    }

    max_pids = (bytes / (int)sizeof(pid_t)) + 32;
    pids = (pid_t *)calloc((size_t)max_pids, sizeof(pid_t));
    if (pids == NULL) {
        return -1;
    }

    n = proc_listallpids(pids, max_pids * (int)sizeof(pid_t));
    if (n <= 0) {
        free(pids);
        return -1;
    }
    if (n > max_pids) {
        n = max_pids;
    }

    if (pm_samples_reserve(samples, (size_t)n) != 0) {
        free(pids);
        return -1;
    }

    for (i = 0; i < n; i++) {
        uint8_t *slot;
        if (pids[i] <= 0) {
            continue;
        }
        slot = samples->entries + (samples->count * samples->elem_size);
        if (pm_sample_pid_version(pids[i], (pm_task_energy_data_t *)slot, mach_time, flags,
                                  eff_ver) == 0) {
            samples->count++;
        }
    }

    free(pids);
    return 0;
}

int pm_samples_sample(pm_samples_t samples, uint64_t mach_time, uint8_t flags)
{
    return pm_samples_sample_version(samples, mach_time, flags, PM_TASK_ENERGY_VERSION_DEFAULT);
}

int pm_samples_num_tasks_version(pm_samples_t samples, int version)
{
    (void)version;
    if (samples == NULL) {
        return 0;
    }
    return (int)samples->count;
}

int pm_samples_num_tasks(pm_samples_t samples)
{
    return pm_samples_num_tasks_version(samples, PM_TASK_ENERGY_VERSION_DEFAULT);
}

pm_task_energy_data_t *pm_samples_get_version(pm_samples_t samples, pid_t pid, int version)
{
    size_t i;
    (void)version;
    if (samples == NULL || pid <= 0) {
        return NULL;
    }
    for (i = 0; i < samples->count; i++) {
        uint8_t *entry = samples->entries + (i * samples->elem_size);
        if (pm_entry_pid(entry) == pid) {
            return (pm_task_energy_data_t *)entry;
        }
    }
    return NULL;
}

pm_task_energy_data_t *pm_samples_get(pm_samples_t samples, pid_t pid)
{
    return pm_samples_get_version(samples, pid, PM_TASK_ENERGY_VERSION_DEFAULT);
}

pm_samples_t pm_samples_copy_version(pm_samples_t samples, int version)
{
    struct pm_samples_state *dup;
    int eff_ver;

    if (samples == NULL) {
        return NULL;
    }
    eff_ver = (version > 0) ? version : samples->version;
    dup = (struct pm_samples_state *)calloc(1, sizeof(*dup));
    if (dup == NULL) {
        return NULL;
    }
    dup->version = eff_ver;
    dup->elem_size = samples->elem_size;
    if (samples->count > 0) {
        if (pm_samples_reserve(dup, samples->count) != 0) {
            free(dup);
            return NULL;
        }
        memcpy(dup->entries, samples->entries, samples->count * samples->elem_size);
        dup->count = samples->count;
    }
    return dup;
}

pm_samples_t pm_samples_copy(pm_samples_t samples)
{
    return pm_samples_copy_version(samples, PM_TASK_ENERGY_VERSION_DEFAULT);
}

pm_samples_t pm_samples_delta_version(pm_samples_t current, pm_samples_t previous,
                                      pm_samples_t result, int version)
{
    struct pm_samples_state *out = result;
    int eff_ver;
    size_t i;

    if (current == NULL || previous == NULL) {
        return NULL;
    }
    eff_ver = (version > 0) ? version : current->version;

    if (out == NULL) {
        out = (struct pm_samples_state *)calloc(1, sizeof(*out));
        if (out == NULL) {
            return NULL;
        }
        out->version = eff_ver;
        out->elem_size = current->elem_size;
    }

    out->count = 0;
    if (current->count > 0 && pm_samples_reserve(out, current->count) != 0) {
        if (result == NULL) {
            pm_samples_destroy_version(out, eff_ver);
        }
        return NULL;
    }

    for (i = 0; i < current->count; i++) {
        const uint8_t *cur = current->entries + (i * current->elem_size);
        pid_t pid = pm_entry_pid(cur);
        pm_task_energy_data_t *prev = pm_samples_get_version(previous, pid, eff_ver);
        uint8_t *dst = out->entries + (out->count * out->elem_size);

        if (prev != NULL) {
            bool underflow = false;
            pm_task_subtract_version((const pm_task_energy_data_t *)cur, prev,
                                     (pm_task_energy_data_t *)dst, &underflow, eff_ver);
        } else {
            memcpy(dst, cur, out->elem_size);
        }
        out->count++;
    }

    return out;
}

pm_samples_t pm_samples_delta(pm_samples_t current, pm_samples_t previous, pm_samples_t result)
{
    return pm_samples_delta_version(current, previous, result, PM_TASK_ENERGY_VERSION_DEFAULT);
}

int pm_samples_to_array_version(pm_samples_t samples, pm_task_energy_data_t *array, size_t count,
                                int version)
{
    size_t n;
    (void)version;
    if (samples == NULL || array == NULL || count == 0) {
        return 0;
    }
    n = samples->count < count ? samples->count : count;
    memcpy(array, samples->entries, n * samples->elem_size);
    return (int)n;
}

int pm_samples_to_array(pm_samples_t samples, pm_task_energy_data_t *array, size_t count)
{
    return pm_samples_to_array_version(samples, array, count, PM_TASK_ENERGY_VERSION_DEFAULT);
}
