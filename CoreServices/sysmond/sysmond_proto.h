/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef EDEN_SYSMOND_PROTO_H
#define EDEN_SYSMOND_PROTO_H

#include <stdint.h>

#define SYSMOND_SOCK_PATH "/var/run/eden-sysmond.sock"
#define SYSMOND_MAGIC     0x45535953u /* "ESYS" */
#define SYSMOND_VERSION   1u

enum {
    SYSMOND_OP_SNAPSHOT   = 1u,
    SYSMOND_OP_OPEN_FILES = 2u,
};

enum {
    SYSMOND_VALID_TASKINFO      = (1u << 0),
    SYSMOND_VALID_RUSAGE        = (1u << 1),
    SYSMOND_VALID_MEMORY_DETAIL = (1u << 2),
    SYSMOND_VALID_DISK_IO       = (1u << 3),
    SYSMOND_VALID_PORTS         = (1u << 4),
    SYSMOND_VALID_PATH          = (1u << 5),
};

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t op;
    int32_t  pid;
} sysmond_req_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t status; /* 0 = OK */
    uint32_t count;  /* record count for SNAPSHOT, byte length for OPEN_FILES */
} sysmond_resp_hdr_t;

typedef struct __attribute__((packed)) {
    int32_t  pid;
    int32_t  ppid;
    int32_t  pgid;
    uint32_t uid;
    uint32_t p_flag;
    uint32_t valid_mask;
    int64_t  start_sec;
    int32_t  start_usec;
    uint32_t thread_count;
    uint32_t port_count;
    uint64_t cpu_user_ns;
    uint64_t cpu_sys_ns;
    uint64_t idle_wakeups;
    uint64_t interrupt_wakeups;
    uint64_t rss_bytes;
    uint64_t virtual_bytes;
    uint64_t phys_footprint_bytes;
    uint64_t private_bytes;
    uint64_t shared_bytes;
    uint64_t compressed_bytes;
    uint64_t purgeable_bytes;
    uint64_t disk_read_bytes;
    uint64_t disk_write_bytes;
    uint64_t csw;
    uint64_t faults;
    uint64_t pageins;
    uint64_t syscalls_mach;
    uint64_t syscalls_unix;
    char     name[64];
    char     exec_path[256];
} sysmond_proc_t;

#endif /* EDEN_SYSMOND_PROTO_H */
