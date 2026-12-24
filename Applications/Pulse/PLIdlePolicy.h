/* SPDX-License-Identifier: MPL-2.0 */
#ifndef PL_IDLE_POLICY_H
#define PL_IDLE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct pl_idle_state {
    bool deferred_refresh;
    uint64_t skipped_redraws;
    uint64_t performed_redraws;
} pl_idle_state_t;

static inline void pl_idle_state_init(pl_idle_state_t *st) {
    if (!st)
        return;
    st->deferred_refresh = false;
    st->skipped_redraws = 0;
    st->performed_redraws = 0;
}

static inline bool pl_idle_window_is_drawable(bool has_window, bool is_visible,
                                              bool is_miniaturized) {
    return has_window && is_visible && !is_miniaturized;
}

/* Decide whether _sampleAndUpdateUI should sample and redraw UI now.
 * Periodic timer ticks skip work and mark deferred_refresh when the window is
 * hidden or miniaturized; explicit user actions or launch pass force_redraw. */
static inline bool pl_idle_should_redraw_on_sample(pl_idle_state_t *st, bool has_window,
                                                   bool is_visible, bool is_miniaturized,
                                                   bool force_redraw) {
    if (force_redraw || pl_idle_window_is_drawable(has_window, is_visible, is_miniaturized)) {
        if (st) {
            st->deferred_refresh = false;
            st->performed_redraws++;
        }
        return true;
    }
    if (st) {
        st->deferred_refresh = true;
        st->skipped_redraws++;
    }
    return false;
}

/* Consume a pending deferred refresh when the window becomes visible again. */
static inline bool pl_idle_consume_deferred_on_reveal(pl_idle_state_t *st, bool has_window,
                                                      bool is_visible, bool is_miniaturized) {
    if (!st || !st->deferred_refresh)
        return false;
    if (!pl_idle_window_is_drawable(has_window, is_visible, is_miniaturized))
        return false;
    st->deferred_refresh = false;
    return true;
}

#endif /* PL_IDLE_POLICY_H */
