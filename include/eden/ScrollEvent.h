/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * ScrollEvent.h -- Map an IOHID scroll event's fields/options to AppKit
 * NSEvent scroll fields (deltas, precise flag, gesture phases).
 */
#ifndef EDEN_SCROLL_EVENT_H
#define EDEN_SCROLL_EVENT_H

#include <stdint.h>

/* Values match AppKit NSEventPhase (NS_OPTIONS). */
#define EDEN_SCROLL_PHASE_NONE 0u
#define EDEN_SCROLL_PHASE_BEGAN (1u << 0)
#define EDEN_SCROLL_PHASE_STATIONARY (1u << 1)
#define EDEN_SCROLL_PHASE_CHANGED (1u << 2)
#define EDEN_SCROLL_PHASE_ENDED (1u << 3)
#define EDEN_SCROLL_PHASE_CANCELLED (1u << 4)
#define EDEN_SCROLL_PHASE_MAY_BEGIN (1u << 5)

/* IOHIDEvent options bits used for scroll phase/momentum. */
#define EDEN_SCROLL_IOHID_PHASE_SHIFT 24u
#define EDEN_SCROLL_IOHID_PHASE_MASK 0xFFu
#define EDEN_SCROLL_IOHID_MOMENTUM_SHIFT 28u
#define EDEN_SCROLL_IOHID_MOMENTUM_MASK 0x7u

#define EDEN_SCROLL_IOHID_PHASE_BEGAN (1u << 0)
#define EDEN_SCROLL_IOHID_PHASE_CHANGED (1u << 1)
#define EDEN_SCROLL_IOHID_PHASE_ENDED (1u << 2)
#define EDEN_SCROLL_IOHID_PHASE_CANCELLED (1u << 3)
#define EDEN_SCROLL_IOHID_PHASE_MAY_BEGIN (1u << 7)
#define EDEN_SCROLL_IOHID_MOMENTUM_CONTINUE (1u << 0)
#define EDEN_SCROLL_IOHID_MOMENTUM_START (1u << 1)
#define EDEN_SCROLL_IOHID_MOMENTUM_END (1u << 2)

typedef struct eden_scroll_event_fields {
    double scrolling_delta_x;
    double scrolling_delta_y;
    float delta_x;
    float delta_y;
    uint32_t phase;
    uint32_t momentum_phase;
    int has_precise_deltas;
    int deliver;
} eden_scroll_event_fields_t;

static inline uint32_t eden_scroll_map_phase(uint32_t io_phase) {
    uint32_t nsevent_phase = EDEN_SCROLL_PHASE_NONE;
    if (io_phase & EDEN_SCROLL_IOHID_PHASE_BEGAN)
        nsevent_phase |= EDEN_SCROLL_PHASE_BEGAN;
    if (io_phase & EDEN_SCROLL_IOHID_PHASE_CHANGED)
        nsevent_phase |= EDEN_SCROLL_PHASE_CHANGED;
    if (io_phase & EDEN_SCROLL_IOHID_PHASE_ENDED)
        nsevent_phase |= EDEN_SCROLL_PHASE_ENDED;
    if (io_phase & EDEN_SCROLL_IOHID_PHASE_CANCELLED)
        nsevent_phase |= EDEN_SCROLL_PHASE_CANCELLED;
    if (io_phase & EDEN_SCROLL_IOHID_PHASE_MAY_BEGIN)
        nsevent_phase |= EDEN_SCROLL_PHASE_MAY_BEGIN;
    return nsevent_phase;
}

static inline uint32_t eden_scroll_map_momentum(uint32_t io_momentum) {
    if (io_momentum & EDEN_SCROLL_IOHID_MOMENTUM_START)
        return EDEN_SCROLL_PHASE_BEGAN;
    if (io_momentum & EDEN_SCROLL_IOHID_MOMENTUM_CONTINUE)
        return EDEN_SCROLL_PHASE_CHANGED;
    if (io_momentum & EDEN_SCROLL_IOHID_MOMENTUM_END)
        return EDEN_SCROLL_PHASE_ENDED;
    return EDEN_SCROLL_PHASE_NONE;
}

static inline void eden_scroll_decode(double io_x, double io_y, int is_pixels, uint32_t io_options,
                                      eden_scroll_event_fields_t *out) {
    if (out == NULL)
        return;
    uint32_t io_phase =
        (io_options >> EDEN_SCROLL_IOHID_PHASE_SHIFT) & EDEN_SCROLL_IOHID_PHASE_MASK;
    uint32_t io_momentum =
        (io_options >> EDEN_SCROLL_IOHID_MOMENTUM_SHIFT) & EDEN_SCROLL_IOHID_MOMENTUM_MASK;
    out->scrolling_delta_x = io_x;
    out->scrolling_delta_y = io_y;
    out->has_precise_deltas = is_pixels ? 1 : 0;
    if (is_pixels) {
        /* macOS reports precise pixel deltas in scrollingDelta and a small
         * line-equivalent delta (point delta / 10). */
        out->delta_x = (float)(io_x * 0.1);
        out->delta_y = (float)(io_y * 0.1);
    } else {
        out->delta_x = (float)io_x;
        out->delta_y = (float)io_y;
    }
    out->phase = eden_scroll_map_phase(io_phase);
    out->momentum_phase = eden_scroll_map_momentum(io_momentum);
    out->deliver = (io_x != 0.0 || io_y != 0.0 || out->phase != EDEN_SCROLL_PHASE_NONE ||
                    out->momentum_phase != EDEN_SCROLL_PHASE_NONE)
                       ? 1
                       : 0;
}

#endif /* EDEN_SCROLL_EVENT_H */
