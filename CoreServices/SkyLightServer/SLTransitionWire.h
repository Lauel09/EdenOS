/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C window transition records (P1-LIVE-80 slice 2e). */
#ifndef SL_TRANSITION_WIRE_H
#define SL_TRANSITION_WIRE_H

#include <stdint.h>
#include <string.h>

#define SL_TRANSITION_MAX 64

typedef struct sl_transition_record {
    int used;
    uint32_t id;
    uint32_t owner;
    uint32_t style;
    uint32_t flags;
    uint32_t window;
    float options[3];
    double deadline;
} sl_transition_record_t;

typedef struct sl_transition_registry {
    sl_transition_record_t records[SL_TRANSITION_MAX];
    uint32_t next_id;
} sl_transition_registry_t;

static inline void sl_transition_registry_init(sl_transition_registry_t *reg) {
    memset(reg, 0, sizeof(*reg));
    reg->next_id = 1;
}

/* Returns the normalised style or -1 for an unsupported value. */
static inline int sl_transition_style_normalize(uint32_t style) {
    if (style <= 9u)
        return (int)style;
    if (style == 0x10000000u || style == 0x10000002u)
        return 1;
    if (style == 0x10000001u)
        return 0;
    if (style == 0x10000003u)
        return 9;
    return -1;
}

static inline int sl_transition_find(const sl_transition_registry_t *reg, uint32_t id) {
    for (int i = 0; i < SL_TRANSITION_MAX; i++)
        if (reg->records[i].used && reg->records[i].id == id)
            return i;
    return -1;
}

/* NewTransition: returns 0, 1001 (bad style) or 1004 (table full). */
static inline int sl_transition_new(sl_transition_registry_t *reg, uint32_t owner, uint32_t style,
                                    uint32_t flags, uint32_t window, const float options[3],
                                    double now, uint32_t *out_id) {
    int norm = sl_transition_style_normalize(style);
    if (norm < 0)
        return 1001;
    *out_id = 0;
    if (norm == 0)
        return 0;
    int slot = -1;
    for (int i = 0; i < SL_TRANSITION_MAX; i++) {
        if (!reg->records[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return 1004;
    sl_transition_record_t *r = &reg->records[slot];
    memset(r, 0, sizeof(*r));
    r->used = 1;
    r->id = reg->next_id++;
    r->owner = owner;
    r->style = (uint32_t)norm;
    r->flags = flags;
    r->window = window;
    if (options != NULL)
        memcpy(r->options, options, sizeof(r->options));
    r->deadline = now + 2.0;
    *out_id = r->id;
    return 0;
}

/* InvokeTransition: returns 0 or 1003 for an unknown id. */
static inline int sl_transition_invoke(sl_transition_registry_t *reg, uint32_t id, float duration,
                                       double now) {
    int i = sl_transition_find(reg, id);
    if (i < 0)
        return 1003;
    double d = (double)duration;
    if (!(d > 0.0))
        d = 0.0;
    if (d == 0.0) {
        memset(&reg->records[i], 0, sizeof(reg->records[i]));
    } else {
        reg->records[i].deadline = now + d;
    }
    return 0;
}

/* ReleaseTransition: returns 0 or 1003 for an unknown id. */
static inline int sl_transition_release(sl_transition_registry_t *reg, uint32_t id) {
    int i = sl_transition_find(reg, id);
    if (i < 0)
        return 1003;
    memset(&reg->records[i], 0, sizeof(reg->records[i]));
    return 0;
}

/* Ends due transitions and reports newly finished ids; returns milliseconds
 * until the next deadline (<= 1000) or -1 when none remain. */
static inline int sl_transition_poll(sl_transition_registry_t *reg, double now, uint32_t *done_ids,
                                     int done_cap, int *done_count) {
    if (done_count != NULL)
        *done_count = 0;
    double next = -1.0;
    for (int i = 0; i < SL_TRANSITION_MAX; i++) {
        sl_transition_record_t *r = &reg->records[i];
        if (!r->used)
            continue;
        if (r->deadline <= now) {
            if (done_count != NULL && done_ids != NULL && *done_count < done_cap)
                done_ids[(*done_count)++] = r->id;
            memset(r, 0, sizeof(*r));
            continue;
        }
        if (next < 0.0 || r->deadline < next)
            next = r->deadline;
    }
    if (next < 0.0)
        return -1;
    double ms = (next - now) * 1000.0 + 1.0;
    if (ms > 1000.0)
        return 1000;
    return ms < 1.0 ? 1 : (int)ms;
}

static inline void sl_transition_owner_cleanup(sl_transition_registry_t *reg, uint32_t owner) {
    for (int i = 0; i < SL_TRANSITION_MAX; i++)
        if (reg->records[i].used && reg->records[i].owner == owner)
            memset(&reg->records[i], 0, sizeof(reg->records[i]));
}

#endif /* SL_TRANSITION_WIRE_H */
