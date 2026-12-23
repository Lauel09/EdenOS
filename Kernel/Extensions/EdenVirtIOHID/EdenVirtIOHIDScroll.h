/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenVirtIOHIDScroll.h -- Pure C/C++ saturating scroll-wheel accumulator for
 * EdenVirtIOHID (P1-LIVE-62 / P2-LIVE-27).
 *
 * Shared between Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp and host
 * ASan/UBSan unit tests in tools/tests/unittests/hid/.
 */

#ifndef EDEN_VIRTIO_HID_SCROLL_H
#define EDEN_VIRTIO_HID_SCROLL_H

#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif

#ifndef EV_SYN
#define EV_SYN 0
#endif
#ifndef EV_REL
#define EV_REL 2
#endif
#ifndef REL_X
#define REL_X 0
#endif
#ifndef REL_Y
#define REL_Y 1
#endif
#ifndef REL_HWHEEL
#define REL_HWHEEL 6
#endif
#ifndef REL_WHEEL
#define REL_WHEEL 8
#endif

#ifndef INT32_MAX
#define INT32_MAX 2147483647
#endif
#ifndef INT32_MIN
#define INT32_MIN (-INT32_MAX - 1)
#endif
#ifndef INT16_MAX
#define INT16_MAX 32767
#endif
#ifndef INT16_MIN
#define INT16_MIN (-32768)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eden_virtio_scroll_state {
    int32_t pending_dy; /* vertical wheel (REL_WHEEL -> deltaAxis1) */
    int32_t pending_dx; /* horizontal wheel (REL_HWHEEL -> deltaAxis2) */
    bool dirty;
} eden_virtio_scroll_state_t;

static inline void
eden_virtio_scroll_init(eden_virtio_scroll_state_t *st)
{
    if (!st)
        return;
    st->pending_dy = 0;
    st->pending_dx = 0;
    st->dirty = false;
}

static inline int32_t
eden_virtio_scroll_sat_add(int32_t a, int32_t b)
{
    int64_t sum = (int64_t)a + (int64_t)b;

    if (sum > (int64_t)INT32_MAX)
        return INT32_MAX;
    if (sum < (int64_t)INT32_MIN)
        return INT32_MIN;
    return (int32_t)sum;
}

static inline int16_t
eden_virtio_scroll_clamp_s16(int32_t v)
{
    if (v > (int32_t)INT16_MAX)
        return (int16_t)INT16_MAX;
    if (v < (int32_t)INT16_MIN)
        return (int16_t)INT16_MIN;
    return (int16_t)v;
}

/*
 * Convert Linux evdev REL_HWHEEL delta (+1 = right, -1 = left) to Apple
 * IOHIDEvent / NSEvent horizontal deltaAxis2 (-1 = right, +1 = left),
 * matching IOHIDEventDriver::handleScrollReport (kHIDUsage_Csmr_ACPan
 * negation). Negates in int64_t so INT32_MIN saturates cleanly to +32767
 * without signed-overflow UB.
 */
static inline int16_t
eden_virtio_scroll_hwheel_delta(int32_t dx)
{
    int64_t neg = -(int64_t)dx;

    if (neg > (int64_t)INT16_MAX)
        return (int16_t)INT16_MAX;
    if (neg < (int64_t)INT16_MIN)
        return (int16_t)INT16_MIN;
    return (int16_t)neg;
}

/*
 * Accumulate one virtio-input evdev event into the pending scroll state.
 * Accepts EV_REL REL_WHEEL (8) and REL_HWHEEL (6) for any pointer device
 * (both virtio-tablet and virtio-mouse). Returns true if the event was a
 * scroll event and consumed, false otherwise.
 */
static inline bool
eden_virtio_scroll_accum(eden_virtio_scroll_state_t *st, bool is_pointer, uint16_t type,
                         uint16_t code, int32_t value)
{
    if (!st || !is_pointer || type != EV_REL)
        return false;

    if (code == REL_WHEEL) {
        st->pending_dy = eden_virtio_scroll_sat_add(st->pending_dy, value);
        st->dirty = true;
        return true;
    }
    if (code == REL_HWHEEL) {
        st->pending_dx = eden_virtio_scroll_sat_add(st->pending_dx, value);
        st->dirty = true;
        return true;
    }
    return false;
}

/*
 * Flush pending scroll deltas on EV_SYN. Resets the accumulator regardless of
 * whether the net delta is non-zero; returns true iff a non-zero scroll event
 * should be dispatched.
 */
static inline bool
eden_virtio_scroll_take(eden_virtio_scroll_state_t *st, int32_t *out_dy, int32_t *out_dx)
{
    int32_t dy;
    int32_t dx;

    if (!st || !st->dirty)
        return false;

    dy = st->pending_dy;
    dx = st->pending_dx;
    st->pending_dy = 0;
    st->pending_dx = 0;
    st->dirty = false;

    if (dy == 0 && dx == 0)
        return false;

    if (out_dy)
        *out_dy = dy;
    if (out_dx)
        *out_dx = dx;
    return true;
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIRTIO_HID_SCROLL_H */
