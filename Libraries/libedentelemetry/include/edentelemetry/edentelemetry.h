// SPDX-License-Identifier: MPL-2.0
// Libraries/libedentelemetry/include/edentelemetry/edentelemetry.h
// Shared system & per-process telemetry library for powermetrics and Pulse.app.

#ifndef _EDENTELEMETRY_H_
#define _EDENTELEMETRY_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDEN_TELEMETRY_CPU      (1U << 0)
#define EDEN_TELEMETRY_VM       (1U << 1)
#define EDEN_TELEMETRY_PROCS    (1U << 2)
#define EDEN_TELEMETRY_DISK     (1U << 3)
#define EDEN_TELEMETRY_NET      (1U << 4)
#define EDEN_TELEMETRY_THERMAL  (1U << 5)
#define EDEN_TELEMETRY_GPU      (1U << 6)
#define EDEN_TELEMETRY_ALL      0x7FU

typedef struct {
    pid_t pid;
    pid_t ppid;
    uid_t uid;
    char name[64];
    uint64_t cpu_user_ns;
    uint64_t cpu_system_ns;
    uint64_t idle_wakeups;
    uint64_t interrupt_wakeups;
    uint64_t phys_footprint_bytes;
    uint64_t resident_bytes;
    uint64_t virtual_bytes;
    uint64_t disk_read_bytes;
    uint64_t disk_write_bytes;
    uint64_t billed_system_ns;
    uint64_t energy_nj;
    uint32_t thread_count;
} eden_telemetry_proc_t;

typedef struct {
    uint64_t user_ticks;
    uint64_t system_ticks;
    uint64_t idle_ticks;
    uint64_t nice_ticks;
} eden_telemetry_cpu_core_t;

typedef struct {
    uint64_t page_size;
    uint64_t memsize_bytes;
    uint64_t free_pages;
    uint64_t active_pages;
    uint64_t inactive_pages;
    uint64_t wire_pages;
    uint64_t compressor_pages;
    uint64_t pageins;
    uint64_t pageouts;
    uint64_t faults;
} eden_telemetry_vm_t;

typedef struct {
    char name[64];
    uint64_t bytes_read;
    uint64_t bytes_written;
    uint64_t ops_read;
    uint64_t ops_written;
} eden_telemetry_disk_t;

typedef struct {
    char name[32];
    uint64_t ibytes;
    uint64_t obytes;
    uint64_t ipackets;
    uint64_t opackets;
    uint64_t ierrors;
    uint64_t oerrors;
} eden_telemetry_net_t;

typedef struct {
    bool available;
    double cpu_temp_c;
    int32_t pressure_level;
    char source[64];
} eden_telemetry_thermal_t;

typedef struct {
    bool available;
    double utilization_pct;
    uint64_t memory_used_bytes;
    char name[64];
} eden_telemetry_gpu_t;

typedef struct {
    uint64_t timestamp_ns;
    int64_t walltime_sec;
    int32_t walltime_usec;

    size_t cpu_count;
    eden_telemetry_cpu_core_t *cpu_cores;

    eden_telemetry_vm_t vm;

    size_t proc_count;
    eden_telemetry_proc_t *procs;

    size_t disk_count;
    eden_telemetry_disk_t *disks;

    size_t net_count;
    eden_telemetry_net_t *nets;

    eden_telemetry_thermal_t thermal;
    eden_telemetry_gpu_t gpu;
} eden_telemetry_snapshot_t;

int eden_telemetry_sample(eden_telemetry_snapshot_t *out, uint32_t flags);
void eden_telemetry_free(eden_telemetry_snapshot_t *snap);

#ifdef __cplusplus
}
#endif

#endif /* _EDENTELEMETRY_H_ */
