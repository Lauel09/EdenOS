/* SPDX-License-Identifier: MPL-2.0 */
/* Zstd-blocked persistent segment store, SQLite WAL Bloom index, and policy page publisher. */

#ifndef EDEN_ELOG_STORE_H
#define EDEN_ELOG_STORE_H

#include "elog_wire.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct elog_store elog_store_t;

elog_store_t *elog_store_open(const char *diag_dir, uint64_t boot_id, const char *policy_path, const char *conf_path);
void elog_store_close(elog_store_t *st);

/* Append an encoded ELOG v2 frame to the appropriate tier (Persist or Special). */
void elog_store_append(elog_store_t *st, const uint8_t *frame, size_t len);

/* Flush any buffered blocks to disk and index them in SQLite WAL. */
void elog_store_flush(elog_store_t *st, bool force);

/* Flush if oldest buffered record is older than max_age_ns. */
void elog_store_tick(elog_store_t *st, uint64_t now_mono_ns);

/* Mirror Default+ syslog/kernel lines to size-capped /var/log/system.log. */
void elog_store_mirror_syslog(elog_store_t *st, const elog_parsed_t *rec);

/* Handle a CONF IPC command (status / reset / set <sub|*> <mode-spec>). Writes reply into out. */
size_t elog_store_handle_config(elog_store_t *st, const char *cmd, char *out, size_t out_cap);

/* Get segment totals for logd stats reporting. */
void elog_store_get_totals(elog_store_t *st, uint64_t *seg_count, uint64_t *seg_bytes);

#endif /* EDEN_ELOG_STORE_H */
