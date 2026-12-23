/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * store.h -- SQLite3 WAL persistence layer for EdenOS usernoted.
 */

#ifndef EDEN_USERNOTED_STORE_H
#define EDEN_USERNOTED_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct un_store un_store_t;

typedef struct {
    char *id;
    char *bundle_id;
    char *thread_id;
    char *category_id;
    char *title;
    char *subtitle;
    char *body;
    char *sound;
    uint8_t *user_info;
    size_t user_info_len;
    int64_t badge;
    double delivered_at;
    int32_t read_flag;
    int32_t dismissed_flag;
    int32_t dnd_suppressed;
} un_delivered_rec_t;

typedef struct {
    char *id;
    char *bundle_id;
    char *thread_id;
    char *category_id;
    char *title;
    char *subtitle;
    char *body;
    char *sound;
    uint8_t *user_info;
    size_t user_info_len;
    int64_t badge;
    int32_t trigger_type;
    double fire_at;
    double interval_sec;
    int32_t repeats;
} un_pending_rec_t;

un_store_t *un_store_open(const char *db_path);
void un_store_close(un_store_t *st);
const char *un_store_path(const un_store_t *st);

bool un_store_insert_delivered(un_store_t *st, const un_delivered_rec_t *rec);
bool un_store_insert_pending(un_store_t *st, const un_pending_rec_t *rec);

bool un_store_get_delivered(un_store_t *st, const char *bundle_id, un_delivered_rec_t **out_recs,
                            size_t *out_count);
bool un_store_find_delivered(un_store_t *st, const char *bundle_id, const char *id,
                             un_delivered_rec_t *out_rec);
void un_delivered_free(un_delivered_rec_t *rec);
void un_delivered_list_free(un_delivered_rec_t *recs, size_t count);

bool un_store_get_pending(un_store_t *st, const char *bundle_id, un_pending_rec_t **out_recs,
                          size_t *out_count);
void un_pending_list_free(un_pending_rec_t *recs, size_t count);

bool un_store_remove_delivered(un_store_t *st, const char *bundle_id, const char *const *ids,
                               size_t id_count);
bool un_store_remove_pending(un_store_t *st, const char *bundle_id, const char *const *ids,
                             size_t id_count);

/* Promote all pending rows with fire_at <= now into delivered.
 * Returns number of promoted notifications. */
size_t un_store_promote_due(un_store_t *st, double now, bool dnd_active);

/* Return true and set *out_fire_at to the earliest pending fire_at
 * (using idx_pending_fire), or return false when pending is empty. */
bool un_store_next_fire_at(un_store_t *st, double *out_fire_at);

/* Demand-driven one-shot timer scheduling helpers (P2-LIVE-63). */
#define UN_TIMER_DISARMED UINT64_MAX
#define UN_TIMER_MAX_SLEEP_NS (86400ULL * 1000000000ULL)

/* Compute one-shot delay in nanoseconds from earliest pending fire_at and now.
 * Returns UN_TIMER_DISARMED when no pending row exists (or inputs are non-finite),
 * 0 when past-due (fire_at <= now), and clamps to UN_TIMER_MAX_SLEEP_NS. */
uint64_t un_timer_compute_delay_ns(bool has_next, double next_fire_at, double now);

/* Do-Not-Disturb / Focus state */
bool un_store_get_dnd(un_store_t *st);
bool un_store_set_dnd(un_store_t *st, bool enabled);

#endif /* EDEN_USERNOTED_STORE_H */
