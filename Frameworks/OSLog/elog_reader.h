/* SPDX-License-Identifier: MPL-2.0 */
/* Shared ELOG v1/v2 query, IPC, and .logarchive reader/collector for
 * OSLog.framework and /usr/bin/log.
 */

#ifndef EDEN_ELOG_READER_H
#define EDEN_ELOG_READER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../../CoreServices/logd/c/elog_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t  version;
    uint8_t  flags;
    uint8_t  source;
    uint8_t  level;
    uint64_t boot_id;
    uint64_t seq;
    uint64_t mono_ns;
    uint64_t wall_ns;
    uint32_t pid;
    uint64_t tid;
    uint32_t uid;
    uint64_t activity_id;
    uint64_t parent_activity_id;
    uint64_t signpost_id;
    uint8_t  signpost_type;
    uint8_t  signpost_scope;
    uint16_t dropped_before;
    char    *subsystem;
    char    *category;
    char    *process;
    char    *message;
    char    *signpost_name;
} elog_owned_record_t;

typedef struct {
    elog_owned_record_t *items;
    size_t count;
    size_t cap;
} elog_record_list_t;

typedef struct {
    uint64_t start_wall_ns;       /* 0 = no lower bound */
    uint64_t end_wall_ns;         /* 0 = no upper bound */
    uint32_t level_mask;          /* 0 = all levels; bit (1u << level) */
    uint32_t source_mask;         /* 0 = all sources; bit (1u << source) */
    bool     has_pid;
    uint32_t pid;
    const char *subsystem;        /* NULL or "" = any */
    const char *category;         /* NULL or "" = any */
    const char *process;          /* NULL or "" = any */
    const char *message_contains; /* NULL or "" = any */
    const char *signpost_name;    /* NULL or "" = any */
    bool     reverse;
} elog_query_filter_t;

typedef struct {
    uint64_t boot_id;
    uint64_t total_ingested;
    uint64_t ring_count;
    uint64_t ring_dropped;
    uint64_t bad_frames;
    uint64_t src_kernel;
    uint64_t src_os_log;
    uint64_t src_signpost;
    uint64_t src_syslog;
    uint64_t src_activity;
    uint64_t lvl_debug;
    uint64_t lvl_info;
    uint64_t lvl_default;
    uint64_t lvl_error;
    uint64_t lvl_fault;
    uint64_t persist_written;
    uint64_t persist_bytes;
    uint64_t client_dropped;
    uint32_t stream_clients;
    uint32_t ring_capacity;
} elog_stats_v2_t;

void elog_record_list_init(elog_record_list_t *list);
void elog_record_list_free(elog_record_list_t *list);

bool elog_ctl_flush(void);
bool elog_ctl_read_stats(elog_stats_v2_t *out);
bool elog_ctl_read_ring(const elog_query_filter_t *filter, elog_record_list_t *out);
bool elog_ctl_config(const char *cmd, char *resp, size_t resp_cap);
int  elog_ctl_open_stream(void);

/* Query live store (store_dir == NULL -> default /var/db/diagnostics, live_store=true)
 * or a collected .logarchive directory (live_store=false). */
bool elog_query_store(const char *store_dir, bool live_store,
                      const elog_query_filter_t *filter,
                      elog_record_list_t *out,
                      char *errbuf, size_t errsz);

/* Collect a portable .logarchive directory from store_dir (NULL -> default). */
bool elog_collect_archive(const char *store_dir, const char *output_path,
                          uint64_t since_wall_ns,
                          char *errbuf, size_t errsz);

/* Read one length-prefixed frame (u32_le len + frame bytes) from stream fd.
 * Returns 1 on frame read, 0 on EOF, -1 on error. */
int elog_read_stream_frame(int fd, uint8_t **buf_io, size_t *cap_io, uint32_t *len_out);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_ELOG_READER_H */
