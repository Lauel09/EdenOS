/* SPDX-License-Identifier: MPL-2.0 */
/*
 * eden_hidd_coalesce.h -- Pure pointer-event coalescing and flush state machine
 * shared between Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c and host
 * ASan/UBSan unit tests (P2-LIVE-43).
 */

#ifndef _EDEN_HIDD_COALESCE_H_
#define _EDEN_HIDD_COALESCE_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef enum eden_hidd_action {
    EDEN_HIDD_ACT_COALESCE = 0,
    EDEN_HIDD_ACT_BUFFER = 1,
    EDEN_HIDD_ACT_FLUSH_AND_BUFFER = 2
} eden_hidd_action_t;

typedef struct eden_hidd_ptr_sample {
    uint64_t sender_id;
    uint64_t timestamp;
    int32_t x;
    int32_t y;
    int32_t z;
    uint32_t btn;
    uint32_t opts;
    uint32_t off;
} eden_hidd_ptr_sample_t;

typedef struct eden_hidd_coalescer {
    uint32_t last_btn;
    int has_pending;
    int pending_is_transition;
    int is_tablet;
    eden_hidd_ptr_sample_t pending;
} eden_hidd_coalescer_t;

static inline void eden_hidd_coalesce_init(eden_hidd_coalescer_t *st, uint32_t initial_last_btn,
                                           int is_tablet) {
    if (st == NULL)
        return;
    memset(st, 0, sizeof(*st));
    st->last_btn = initial_last_btn;
    st->is_tablet = is_tablet ? 1 : 0;
}

/* Process one pointer sample inside __drainService.
 * - Never coalesces a button transition (btn != last_btn) with a subsequent
 *   same-btn motion event, and never coalesces onto a pending button transition.
 * - Returns EDEN_HIDD_ACT_FLUSH_AND_BUFFER when the existing pending sample
 *   must be forwarded before buffering the incoming sample.
 * - Sets *out_flush_nonblocking = 1 ONLY for non-transition zero-button motion;
 *   all button transitions (including button-up btn == 0) flush reliably (0). */
static inline eden_hidd_action_t eden_hidd_coalesce_step(eden_hidd_coalescer_t *st,
                                                         const eden_hidd_ptr_sample_t *in,
                                                         eden_hidd_ptr_sample_t *out_flush,
                                                         int *out_flush_nonblocking) {
    if (st == NULL || in == NULL)
        return EDEN_HIDD_ACT_BUFFER;

    int is_transition = (in->btn != st->last_btn) ? 1 : 0;
    st->last_btn = in->btn;

    if (st->has_pending && !st->pending_is_transition && !is_transition &&
        in->sender_id == st->pending.sender_id && in->btn == st->pending.btn &&
        in->opts == st->pending.opts && in->off == st->pending.off) {
        st->pending.timestamp = in->timestamp;
        if (st->is_tablet || (in->opts & 1u)) {
            st->pending.x = in->x;
            st->pending.y = in->y;
            st->pending.z = in->z;
        } else {
            st->pending.x += in->x;
            st->pending.y += in->y;
            st->pending.z += in->z;
        }
        return EDEN_HIDD_ACT_COALESCE;
    }

    if (st->has_pending) {
        if (out_flush != NULL)
            *out_flush = st->pending;
        if (out_flush_nonblocking != NULL) {
            *out_flush_nonblocking =
                (st->pending.btn == 0u && !st->pending_is_transition) ? 1 : 0;
        }
        st->pending = *in;
        st->pending_is_transition = is_transition;
        st->has_pending = 1;
        return EDEN_HIDD_ACT_FLUSH_AND_BUFFER;
    }

    st->pending = *in;
    st->pending_is_transition = is_transition;
    st->has_pending = 1;
    return EDEN_HIDD_ACT_BUFFER;
}

/* Flush any remaining pending pointer sample at the end of a drain (or before a
 * non-pointer event). Preserves st->last_btn for subsequent drains.
 * Returns 1 if a sample must be forwarded, 0 if nothing was pending. */
static inline int eden_hidd_coalesce_finish(eden_hidd_coalescer_t *st,
                                            eden_hidd_ptr_sample_t *out_flush,
                                            int *out_flush_nonblocking) {
    if (st == NULL || !st->has_pending)
        return 0;
    if (out_flush != NULL)
        *out_flush = st->pending;
    if (out_flush_nonblocking != NULL) {
        *out_flush_nonblocking = (st->pending.btn == 0u && !st->pending_is_transition) ? 1 : 0;
    }
    st->has_pending = 0;
    st->pending_is_transition = 0;
    return 1;
}

/* -------------------------------------------------------------------------
 * P1-LIVE-62 / P2-LIVE-27: Scroll-wheel event settings helper.
 * Preserves signed 32-bit x/y/z scroll deltas (with INT32_MIN-safe negation)
 * when applying com.apple.swipescrolldirection (natural scrolling).
 * Returns the number of scroll sub-events processed.
 * ------------------------------------------------------------------------- */
#define EDEN_HIDD_EVENT_TYPE_SCROLL 6u

static inline int32_t eden_hidd_negate_i32_safe(int32_t v) {
    if (v == (-2147483647 - 1))
        return 2147483647;
    return -v;
}

static inline uint32_t eden_hidd_apply_scroll_settings(uint8_t *buf, uint32_t len,
                                                       uint32_t first_event_off,
                                                       uint32_t event_count, int natural_scroll) {
    if (buf == NULL || first_event_off >= len)
        return 0u;
    uint32_t off = first_event_off;
    uint32_t handled = 0u;
    for (uint32_t idx = 0; idx < event_count && off + 16u <= len; idx++) {
        uint32_t ev_size = 0u;
        uint32_t ev_type = 0u;
        memcpy(&ev_size, buf + off + 0u, 4u);
        memcpy(&ev_type, buf + off + 4u, 4u);
        if (ev_size < 16u || off + ev_size > len)
            break;
        if (ev_type == EDEN_HIDD_EVENT_TYPE_SCROLL && ev_size >= 28u) {
            if (natural_scroll != 0) {
                int32_t x = 0, y = 0, z = 0;
                memcpy(&x, buf + off + 16u, 4u);
                memcpy(&y, buf + off + 20u, 4u);
                memcpy(&z, buf + off + 24u, 4u);
                x = eden_hidd_negate_i32_safe(x);
                y = eden_hidd_negate_i32_safe(y);
                z = eden_hidd_negate_i32_safe(z);
                memcpy(buf + off + 16u, &x, 4u);
                memcpy(buf + off + 20u, &y, 4u);
                memcpy(buf + off + 24u, &z, 4u);
            }
            handled++;
        }
        off += ev_size;
    }
    return handled;
}

/* -------------------------------------------------------------------------
 * Cross-service timestamp ordering for __drainAllServices.
 * When multiple pointing services (e.g. virtio-tablet-pci and
 * virtio-mouse-pci) have queued events in the same wake, sort by kernel
 * event timestamp ascending so a button release from one device is never
 * overtaken by a later absolute pointer move from a lower-indexed device.
 * Within a single service, preserve exact FIFO dequeue sequence (seq).
 * For equal timestamps across distinct services, order discrete events
 * (buttons, keys, non-tablet) ahead of pure tablet motion.
 * ------------------------------------------------------------------------- */
typedef struct eden_hidd_batch_meta {
    uint64_t timestamp;
    uint32_t service_idx;
    uint32_t seq;
    int is_tablet_motion;
} eden_hidd_batch_meta_t;

static inline int eden_hidd_batch_meta_before(const eden_hidd_batch_meta_t *a,
                                              const eden_hidd_batch_meta_t *b) {
    if (a->service_idx == b->service_idx)
        return a->seq < b->seq;
    if (a->timestamp != b->timestamp)
        return a->timestamp < b->timestamp;
    if (a->is_tablet_motion != b->is_tablet_motion)
        return a->is_tablet_motion < b->is_tablet_motion;
    return a->seq < b->seq;
}

static inline void eden_hidd_sort_batch_indices(const eden_hidd_batch_meta_t *meta,
                                                uint32_t *indices, uint32_t count) {
    if (meta == NULL || indices == NULL || count < 2u)
        return;
    for (uint32_t i = 1u; i < count; i++) {
        uint32_t key = indices[i];
        uint32_t j = i;
        while (j > 0u && eden_hidd_batch_meta_before(&meta[key], &meta[indices[j - 1u]])) {
            indices[j] = indices[j - 1u];
            j--;
        }
        indices[j] = key;
    }
}

#endif /* _EDEN_HIDD_COALESCE_H_ */
