/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C notification interest lists and display-change notification plan
 * (P1-LIVE-80 slice 3b). */
#ifndef SL_NOTIFY_WIRE_H
#define SL_NOTIFY_WIRE_H

#include <stdint.h>
#include <string.h>

#define SL_NOTIFY_MAX 128
#define SL_NOTIFY_DISPLAY_WILL 100u
#define SL_NOTIFY_DISPLAY_ADDED 112u
#define SL_NOTIFY_DISPLAY_REMOVED 113u
#define SL_NOTIFY_DISPLAY_CHANGED 114u
#define SL_NOTIFY_DISPLAY_FINAL 115u
#define SL_NOTIFY_DISPLAY_ACCEL 121u
#define SL_NOTIFY_DISPLAY_SEED 124u

typedef struct sl_notify_interests {
    uint32_t ids[SL_NOTIFY_MAX];
    int count;
    uint32_t mode;
} sl_notify_interests_t;

static inline uint32_t sl_notify_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

/* SetConnectionNotifyInterests (30379): count@0x20, ids from 0x24. */
static inline int sl_notify_parse_conn(const uint8_t *msg, uint32_t size, uint32_t bits,
                                       sl_notify_interests_t *out) {
    if ((bits & 0x80000000u) != 0 || size < 0x24u || size > 0x400u)
        return -304;
    uint32_t n = sl_notify_rd32(msg + 0x20);
    if (n > SL_NOTIFY_MAX || size != 0x24u + 4u * n)
        return -304;
    memset(out, 0, sizeof(*out));
    out->count = (int)n;
    for (uint32_t i = 0; i < n; i++)
        out->ids[i] = sl_notify_rd32(msg + 0x24u + 4u * i);
    return 0;
}

/* SetProcessNotifyInterests (30378): mode@0x20, count@0x24, ids from 0x28. */
static inline int sl_notify_parse_proc(const uint8_t *msg, uint32_t size, uint32_t bits,
                                       sl_notify_interests_t *out) {
    if ((bits & 0x80000000u) != 0 || size < 0x28u || size > 0x400u)
        return -304;
    uint32_t n = sl_notify_rd32(msg + 0x24);
    if (n > SL_NOTIFY_MAX || size != 0x28u + 4u * n)
        return -304;
    memset(out, 0, sizeof(*out));
    out->mode = sl_notify_rd32(msg + 0x20);
    out->count = (int)n;
    for (uint32_t i = 0; i < n; i++)
        out->ids[i] = sl_notify_rd32(msg + 0x28u + 4u * i);
    return 0;
}

static inline int sl_notify_wants(const sl_notify_interests_t *list, uint32_t id) {
    for (int i = 0; i < list->count; i++)
        if (list->ids[i] == id)
            return 1;
    return 0;
}

typedef struct sl_notify_event {
    uint32_t id;
    uint32_t len;
    uint8_t payload[8];
} sl_notify_event_t;

/* Payload rules for display notifications. The finalized event (115/0x73)
 * must always carry its 4-byte summary flags: a zero-length or truncated
 * payload is the shape that crashed HIToolbox's callback. */
static inline int sl_notify_payload_ok(uint32_t id, uint32_t len) {
    if (id == SL_NOTIFY_DISPLAY_FINAL)
        return len == 4u;
    if (id == SL_NOTIFY_DISPLAY_SEED)
        return len == 8u;
    if (id == SL_NOTIFY_DISPLAY_WILL || id == SL_NOTIFY_DISPLAY_ADDED ||
        id == SL_NOTIFY_DISPLAY_REMOVED || id == SL_NOTIFY_DISPLAY_CHANGED)
        return len == 0u;
    return len <= 8u;
}

/* Builds the ordered notification plan for a display change. Kind is 0 for
 * reconfigure, 1 for display added, 2 for removed, 3 for accelerator change. */
static inline int sl_notify_display_plan(uint64_t seed, uint32_t flags, int kind,
                                         sl_notify_event_t *out, int cap) {
    sl_notify_event_t plan[6];
    int n = 0;
    memset(plan, 0, sizeof(plan));
    if (kind == 3) {
        plan[n].id = SL_NOTIFY_DISPLAY_ACCEL;
        plan[n].len = 0;
        n++;
    } else {
        plan[n].id = SL_NOTIFY_DISPLAY_SEED;
        plan[n].len = 8;
        memcpy(plan[n].payload, &seed, 8);
        n++;
        if (kind == 1) {
            plan[n].id = SL_NOTIFY_DISPLAY_ADDED;
            n++;
        } else if (kind == 2) {
            plan[n].id = SL_NOTIFY_DISPLAY_REMOVED;
            n++;
        }
        plan[n].id = SL_NOTIFY_DISPLAY_WILL;
        n++;
        plan[n].id = SL_NOTIFY_DISPLAY_CHANGED;
        n++;
        plan[n].id = SL_NOTIFY_DISPLAY_FINAL;
        plan[n].len = 4;
        memcpy(plan[n].payload, &flags, 4);
        n++;
    }
    for (int i = 0; i < n; i++) {
        if (!sl_notify_payload_ok(plan[i].id, plan[i].len))
            return -1;
        if (i < cap)
            out[i] = plan[i];
    }
    return n;
}

static inline uint64_t sl_notify_seed_next(uint64_t seed) {
    seed++;
    return seed == 0 ? 1 : seed;
}

#endif /* SL_NOTIFY_WIRE_H */
