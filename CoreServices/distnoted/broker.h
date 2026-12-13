/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room distributed notification broker (subscription matching, suspension
 * queuing: Drop / Coalesce / Hold / DeliverImmediately) for EdenOS distnoted.
 */

#ifndef EDEN_DISTNOTED_BROKER_H
#define EDEN_DISTNOTED_BROKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DN_OK = 0,
    DN_ERR_INVALID_ARG = -1,
    DN_ERR_NOT_FOUND = -2,
    DN_ERR_LIMIT_EXCEEDED = -3,
    DN_ERR_NO_MEM = -4
} dn_status_t;

/* Matches Apple CFNotificationSuspensionBehavior */
typedef enum {
    DN_SUSPEND_DROP = 1,
    DN_SUSPEND_COALESCE = 2,
    DN_SUSPEND_HOLD = 3,
    DN_SUSPEND_DELIVER_IMMEDIATELY = 4
} dn_suspension_t;

/* Matches Apple CFNotificationCenterPostNotificationWithOptions flags */
enum {
    DN_POST_DELIVER_IMMEDIATELY = (1u << 0),
    DN_POST_TO_ALL_SESSIONS = (1u << 1)
};

typedef struct {
    uint64_t peer_id;
    uint64_t token;
    const char *name;
    const char *object;          /* may be NULL */
    const uint8_t *userinfo;     /* serialized bplist00 / XPC payload, may be NULL */
    size_t userinfo_len;
    uint32_t post_options;
} dn_delivery_t;

/*
 * Delivery callback invoked OUTSIDE the broker mutex for each delivered
 * notification. The `delivery` pointers are valid only for the duration of
 * the callback.
 */
typedef void (*dn_deliver_fn)(const dn_delivery_t *delivery, void *ctx);

typedef struct dn_broker dn_broker_t;

typedef struct {
    size_t max_queue_per_peer; /* 0 = default (1024) */
    size_t max_userinfo_bytes; /* 0 = default (1 MiB) */
    dn_deliver_fn deliver_cb;
    void *deliver_ctx;
} dn_broker_config_t;

dn_broker_t *dn_broker_create(const dn_broker_config_t *cfg);
void dn_broker_destroy(dn_broker_t *broker);

/*
 * Register an observer for `peer_id`.
 * `name` == NULL matches all names; `object` == NULL matches all objects.
 * Writes the assigned registration token into `*out_token`.
 */
dn_status_t dn_broker_add_observer(dn_broker_t *broker, uint64_t peer_id,
                                   const char *name, const char *object,
                                   dn_suspension_t behavior,
                                   uint64_t *out_token);

/* Remove a specific observer registration by token (must belong to `peer_id`). */
dn_status_t dn_broker_remove_observer(dn_broker_t *broker, uint64_t peer_id,
                                      uint64_t token);

/* Remove all observers for `peer_id` matching `(name, object)` (NULL = wildcard). */
uint32_t dn_broker_remove_matching(dn_broker_t *broker, uint64_t peer_id,
                                   const char *name, const char *object);

/*
 * Set or clear the suspended state for `peer_id`.
 * Transitioning from suspended -> active flushes all queued Hold/Coalesce
 * notifications in FIFO order via `deliver_cb`.
 */
dn_status_t dn_broker_set_suspended(dn_broker_t *broker, uint64_t peer_id,
                                    bool suspended);

/*
 * Post a distributed notification to all matching observers.
 * `name` must be non-NULL and non-empty.
 * Returns the number of immediate deliveries in `*out_delivered` (optional)
 * and queued notifications in `*out_queued` (optional).
 */
dn_status_t dn_broker_post(dn_broker_t *broker, const char *name,
                           const char *object, const uint8_t *userinfo,
                           size_t userinfo_len, uint32_t options,
                           uint32_t *out_delivered, uint32_t *out_queued);

/* Clean up all observers and queued notifications for a disconnected peer. */
void dn_broker_peer_disconnected(dn_broker_t *broker, uint64_t peer_id);

/* Diagnostic counters */
uint32_t dn_broker_observer_count(dn_broker_t *broker);
uint32_t dn_broker_queued_count(dn_broker_t *broker, uint64_t peer_id);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_DISTNOTED_BROKER_H */
