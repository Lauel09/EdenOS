/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C event tap registry and flow-control helpers (P1-LIVE-80 slice 3a). */
#ifndef SL_TAP_WIRE_H
#define SL_TAP_WIRE_H

#include <stdint.h>
#include <string.h>

#define SL_TAP_MAX 256
#define SL_TAP_INFLIGHT 16
#define SL_TAP_WINDOW 2
#define SL_TAP_STALE_MS 1500.0
#define SL_TAP_ENTRY_BYTES 0x34u
#define SL_TAP_HELD_BYTES 512u

#define SL_TAP_ERR_BAD_ARGS (-304)
#define SL_TAP_ERR_TYPE (-300)
#define SL_TAP_ERR_FULL 1000
#define SL_TAP_ERR_NOT_FOUND 1007
#define SL_TAP_ERR_INTERNAL 1003

typedef struct sl_tap_record {
    int used;
    uint32_t id;
    uint32_t owner;
    uint32_t placement;
    uint32_t options;
    uint32_t mask;
    uint64_t target;
    uint32_t port;
    int enabled;
    int pid;
    uint32_t infl[SL_TAP_INFLIGHT];
    double infl_ms[SL_TAP_INFLIGHT];
    int ninfl;
    int acked_any;
    uint8_t held[SL_TAP_HELD_BYTES];
    uint32_t held_n;
} sl_tap_record_t;

typedef struct sl_tap_registry {
    sl_tap_record_t records[SL_TAP_MAX];
    uint32_t next_id;
    float timeout;
} sl_tap_registry_t;

static inline uint32_t sl_tap_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void sl_tap_wr32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, sizeof(v));
}

static inline uint64_t sl_tap_rd64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void sl_tap_registry_init(sl_tap_registry_t *reg) {
    memset(reg, 0, sizeof(*reg));
    reg->next_id = 1;
    reg->timeout = 1.0f;
}

static inline sl_tap_record_t *sl_tap_find(sl_tap_registry_t *reg, uint32_t id) {
    for (int i = 0; i < SL_TAP_MAX; i++)
        if (reg->records[i].used && reg->records[i].id == id)
            return &reg->records[i];
    return NULL;
}

static inline void sl_tap_owner_cleanup(sl_tap_registry_t *reg, uint32_t owner) {
    for (int i = 0; i < SL_TAP_MAX; i++)
        if (reg->records[i].used && reg->records[i].owner == owner)
            memset(&reg->records[i], 0, sizeof(reg->records[i]));
}

/* PlaceTap (32028) / PlaceTapOnConnection (32029) shape validation. */
static inline int sl_tap_place_validate(const uint8_t *msg, uint32_t size, uint32_t bits) {
    if ((bits & 0x80000000u) == 0 || size != 0x44u || sl_tap_rd32(msg + 0x18) != 1u)
        return SL_TAP_ERR_BAD_ARGS;
    if (msg[0x26] != 0x11)
        return SL_TAP_ERR_TYPE;
    if (sl_tap_rd32(msg + 0x30) >= 3u)
        return SL_TAP_ERR_FULL;
    return 0;
}

/* Registers one tap from a validated PlaceTap request. */
static inline int sl_tap_place(sl_tap_registry_t *reg, const uint8_t *msg, uint32_t owner, int pid,
                               uint32_t *out_id, uint32_t *out_mask) {
    int slot = -1;
    for (int i = 0; i < SL_TAP_MAX; i++) {
        if (!reg->records[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return SL_TAP_ERR_FULL;
    sl_tap_record_t *t = &reg->records[slot];
    memset(t, 0, sizeof(*t));
    t->used = 1;
    t->id = reg->next_id++;
    t->owner = owner;
    t->pid = pid;
    t->placement = sl_tap_rd32(msg + 0x30);
    t->options = sl_tap_rd32(msg + 0x3c);
    t->mask = sl_tap_rd32(msg + 0x40);
    t->target = sl_tap_rd64(msg + 0x34);
    t->port = sl_tap_rd32(msg + 0x1c);
    t->enabled = 1;
    if (out_id != NULL)
        *out_id = t->id;
    if (out_mask != NULL)
        *out_mask = t->mask;
    return 0;
}

/* ReleaseEventTap (32030): drops every tap that shares the found tap's owner. */
static inline int sl_tap_release(sl_tap_registry_t *reg, uint32_t id) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL)
        return SL_TAP_ERR_NOT_FOUND;
    uint32_t owner = t->owner;
    for (int i = 0; i < SL_TAP_MAX; i++)
        if (reg->records[i].used && reg->records[i].owner == owner)
            memset(&reg->records[i], 0, sizeof(reg->records[i]));
    return 0;
}

/* EnableEventTap (32031): id 0 addresses every tap. */
static inline int sl_tap_enable(sl_tap_registry_t *reg, uint32_t id, int enabled) {
    if (id == 0) {
        for (int i = 0; i < SL_TAP_MAX; i++)
            if (reg->records[i].used)
                reg->records[i].enabled = enabled ? 1 : 0;
        return 0;
    }
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL)
        return SL_TAP_ERR_NOT_FOUND;
    t->enabled = enabled ? 1 : 0;
    return 0;
}

/* EventTapIsEnabled (32032). */
static inline int sl_tap_is_enabled(sl_tap_registry_t *reg, uint32_t id, uint32_t *enabled) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL)
        return SL_TAP_ERR_NOT_FOUND;
    if (enabled != NULL)
        *enabled = (uint32_t)t->enabled;
    return 0;
}

static inline uint32_t sl_tap_count(const sl_tap_registry_t *reg) {
    uint32_t n = 0;
    for (int i = 0; i < SL_TAP_MAX; i++)
        if (reg->records[i].used)
            n++;
    return n;
}

/* GetEventTapList (32035): fills count * 0x34 bytes in registry order. */
static inline uint32_t sl_tap_list_fill(const sl_tap_registry_t *reg, uint8_t *out) {
    uint32_t k = 0;
    for (int i = 0; i < SL_TAP_MAX; i++) {
        const sl_tap_record_t *t = &reg->records[i];
        if (!t->used)
            continue;
        uint8_t *e = out + (size_t)k * SL_TAP_ENTRY_BYTES;
        sl_tap_wr32(e + 0x00, t->id);
        sl_tap_wr32(e + 0x04, t->placement);
        sl_tap_wr32(e + 0x08, t->options);
        sl_tap_wr32(e + 0x0c, 0);
        sl_tap_wr32(e + 0x10, t->mask);
        sl_tap_wr32(e + 0x18, (uint32_t)t->pid);
        sl_tap_wr32(e + 0x1c, (uint32_t)t->enabled);
        memcpy(e + 0x20, &t->target, 8);
        k++;
    }
    return k;
}

static inline void sl_tap_set_timeout(sl_tap_registry_t *reg, float seconds) {
    if (seconds != seconds)
        seconds = 0.0f;
    if (seconds > 10.0f)
        seconds = 10.0f;
    if (seconds < 0.0f)
        seconds = 0.0f;
    reg->timeout = seconds;
}

/* Acknowledges a processed sequence number and removes stale in-flight ids.
 * Returns non-zero when held pointer motion can now be flushed. */
static inline int sl_tap_ack(sl_tap_registry_t *reg, uint32_t id, uint32_t seq, double now_ms) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL)
        return 0;
    t->acked_any = 1;
    int k = 0;
    for (int i = 0; i < t->ninfl; i++) {
        if (t->infl_ms[i] >= now_ms - SL_TAP_STALE_MS && (int32_t)(t->infl[i] - seq) > 0) {
            t->infl[k] = t->infl[i];
            t->infl_ms[k++] = t->infl_ms[i];
        }
    }
    t->ninfl = k;
    return t->held_n != 0 && t->ninfl < SL_TAP_WINDOW;
}

/* Stores pointer motion to hold while a tap's in-flight window is full. */
static inline int sl_tap_hold_motion(sl_tap_registry_t *reg, uint32_t id, const uint8_t *rec,
                                     uint32_t len, double now_ms) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL || len > SL_TAP_HELD_BYTES)
        return 0;
    int k = 0;
    for (int i = 0; i < t->ninfl; i++) {
        if (t->infl_ms[i] >= now_ms - SL_TAP_STALE_MS) {
            t->infl[k] = t->infl[i];
            t->infl_ms[k++] = t->infl_ms[i];
        }
    }
    t->ninfl = k;
    if (t->ninfl < SL_TAP_WINDOW)
        return 0;
    memcpy(t->held, rec, len);
    t->held_n = len;
    return 1;
}

/* Takes the held motion buffer, clearing the stored copy. */
static inline int sl_tap_take_held(sl_tap_registry_t *reg, uint32_t id, const uint8_t **rec,
                                   uint32_t *len) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL || t->held_n == 0)
        return 0;
    *rec = t->held;
    *len = t->held_n;
    t->held_n = 0;
    return 1;
}

/* Records a newly sent sequence number in the in-flight table. */
static inline void sl_tap_note_sent(sl_tap_registry_t *reg, uint32_t id, uint32_t seq,
                                    double now_ms) {
    sl_tap_record_t *t = sl_tap_find(reg, id);
    if (t == NULL)
        return;
    if (t->ninfl == SL_TAP_INFLIGHT) {
        memmove(t->infl, t->infl + 1, (SL_TAP_INFLIGHT - 1) * sizeof(t->infl[0]));
        memmove(t->infl_ms, t->infl_ms + 1, (SL_TAP_INFLIGHT - 1) * sizeof(t->infl_ms[0]));
        t->ninfl--;
    }
    t->infl[t->ninfl] = seq;
    t->infl_ms[t->ninfl++] = now_ms;
}

/* Returns the delay in milliseconds until held motion or a held key times out,
 * or -1 when nothing is pending. Expired entries are removed. */
static inline int sl_tap_poll(sl_tap_registry_t *reg, double now_ms, uint64_t *expired_mask) {
    if (expired_mask != NULL)
        *expired_mask = 0;
    int wait = -1;
    for (int i = 0; i < SL_TAP_MAX; i++) {
        sl_tap_record_t *t = &reg->records[i];
        if (!t->used || t->held_n == 0)
            continue;
        int k = 0;
        for (int j = 0; j < t->ninfl; j++) {
            if (t->infl_ms[j] >= now_ms - SL_TAP_STALE_MS) {
                t->infl[k] = t->infl[j];
                t->infl_ms[k++] = t->infl_ms[j];
            }
        }
        t->ninfl = k;
        if (t->ninfl < SL_TAP_WINDOW) {
            if (expired_mask != NULL)
                *expired_mask |= (uint64_t)1 << (i & 63);
            if (wait < 0 || wait > 0)
                wait = 0;
            continue;
        }
        double due = t->infl_ms[0] + SL_TAP_STALE_MS - now_ms;
        if (due <= 0.0) {
            if (expired_mask != NULL)
                *expired_mask |= (uint64_t)1 << (i & 63);
            if (wait < 0 || wait > 0)
                wait = 0;
        } else {
            int ms = (int)due;
            if (ms < 1)
                ms = 1;
            if (wait < 0 || ms < wait)
                wait = ms;
        }
    }
    return wait;
}

#endif /* SL_TAP_WIRE_H */
