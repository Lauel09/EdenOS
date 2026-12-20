/* SPDX-License-Identifier: MPL-2.0 */
/*
 * journal.h - Per-volume WAL SQLite event journal for fseventsd.
 */
#ifndef _FSEVENTSD_JOURNAL_H_
#define _FSEVENTSD_JOURNAL_H_

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

typedef struct fsed_journal fsed_journal_t;

typedef struct {
    uint64_t event_id;
    double   unix_ts;
    dev_t    dev;
    uint64_t ino;
    uint32_t flags;
    int32_t  pid;
    char     path[1024];
} fsed_journal_event_t;

typedef int (*fsed_replay_cb)(const fsed_journal_event_t *ev, void *ctx);

/* Open/initialize the journal manager rooted at db_dir (e.g. /var/db/fseventsd).
 * Out parameter max_event_id receives the highest persisted event_id across
 * all volume journals so monotonic IDs survive daemon restarts. */
fsed_journal_t *fsed_journal_open(const char *db_dir, uint64_t *max_event_id);

void fsed_journal_close(fsed_journal_t *j);

/* Return (or lazily create + persist) the 16-byte volume UUID for dev. */
int fsed_journal_get_uuid(fsed_journal_t *j, dev_t dev, uint8_t uuid_out[16]);

/* Persist a batch of events in per-volume WAL SQLite transactions. */
int fsed_journal_append_batch(fsed_journal_t *j,
                              const fsed_journal_event_t *events,
                              size_t count);

/* Replay events with event_id > since_id (if dev != 0, restricted to that
 * volume; otherwise across all tracked volumes in ascending event_id order). */
int fsed_journal_replay(fsed_journal_t *j,
                        dev_t dev,
                        uint64_t since_id,
                        fsed_replay_cb cb,
                        void *ctx);

/* Return the highest event_id for dev with unix_ts <= target_unix_ts, or 0. */
uint64_t fsed_journal_last_id_before_time(fsed_journal_t *j,
                                          dev_t dev,
                                          double target_unix_ts);

/* Purge persisted events for dev with event_id <= up_to_event_id. */
int fsed_journal_purge(fsed_journal_t *j, dev_t dev, uint64_t up_to_event_id);

#endif /* _FSEVENTSD_JOURNAL_H_ */
