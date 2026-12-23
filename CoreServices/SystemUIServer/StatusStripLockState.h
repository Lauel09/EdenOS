/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/SystemUIServer/StatusStripLockState.h
 *
 * Pure-C lock/unlock transition state machine for SystemUIServer's top-right
 * status strip (P2-LIVE-29).
 *
 * Invariants:
 *  1. On lock (0 -> 1): dismiss popovers/menus/hover highlights while the
 *     strip surface is still drawable, suppress input (locked = 1), and
 *     NEVER order out the status strip window (g_wid). SkyLightServer
 *     (CARenderServerCore.c) already hides menubar & menubar_extra windows
 *     beneath CA_SHIELDING_WINDOW_LEVEL while shielded, so keeping g_wid
 *     ordered-in preserves desk->has_status_bar on the first unlocked frame
 *     and eliminates SkyLightServer's bare fallback clock flash.
 *  2. On unlock (1 -> 0): clear locked, refresh appearance/backdrop materials,
 *     and render + flush the full status strip (Sound + Wi-Fi + Appearance +
 *     Clock) BEFORE asserting SLSOrderWindow(..., kCGSOrderAbove, 0).
 *  3. While locked != 0: all pointer, click, menu, submenu, popover, and
 *     interactive IPC actions are suppressed.
 */
#ifndef EDEN_SYSTEMUISERVER_STATUS_STRIP_LOCK_STATE_H
#define EDEN_SYSTEMUISERVER_STATUS_STRIP_LOCK_STATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sui_lock_state {
    int locked;
    int strip_ordered_in;
    uint32_t lock_count;
    uint32_t unlock_count;
    uint32_t theme_dirty_while_locked;
} sui_lock_state_t;

typedef struct sui_lock_ops {
    void (*dismiss_overlays)(void *ctx);
    void (*refresh_materials)(void *ctx);
    void (*render_strip)(void *ctx);
    void (*order_strip_above)(void *ctx);
    void (*order_strip_out)(void *ctx);
    void (*write_ready)(void *ctx);
} sui_lock_ops_t;

static inline void sui_lock_state_init(sui_lock_state_t *st, int initially_ordered_in) {
    if (!st)
        return;
    st->locked = 0;
    st->strip_ordered_in = initially_ordered_in ? 1 : 0;
    st->lock_count = 0;
    st->unlock_count = 0;
    st->theme_dirty_while_locked = 0;
}

static inline int sui_lock_input_allowed(const sui_lock_state_t *st) {
    return (st != NULL && st->locked == 0) ? 1 : 0;
}

static inline void sui_lock_note_theme_change(sui_lock_state_t *st) {
    if (st && st->locked)
        st->theme_dirty_while_locked = 1;
}

/* Returns 1 if a state transition occurred, 0 if no-op or invalid. */
static inline int sui_lock_transition(sui_lock_state_t *st, int want_locked,
                                      const sui_lock_ops_t *ops, void *ctx) {
    if (!st)
        return 0;
    int want = want_locked ? 1 : 0;
    if (st->locked == want)
        return 0;

    if (want) {
        /* Dismiss popovers/menus/hover pills while still unlocked so the kept
         * status strip surface under the lock shield has no stale highlight. */
        if (ops && ops->dismiss_overlays)
            ops->dismiss_overlays(ctx);
        st->locked = 1;
        st->lock_count++;
        /* Intentionally do NOT call ops->order_strip_out: keep g_wid alive
         * under SkyLightServer's lock shield so unlock never flashes bare clock. */
        if (ops && ops->write_ready)
            ops->write_ready(ctx);
    } else {
        st->locked = 0;
        st->unlock_count++;
        st->theme_dirty_while_locked = 0;
        /* Refresh materials and render the full status strip BEFORE ordering
         * g_wid above so the very first post-unlock frame is fresh and complete. */
        if (ops && ops->refresh_materials)
            ops->refresh_materials(ctx);
        if (ops && ops->render_strip)
            ops->render_strip(ctx);
        if (ops && ops->order_strip_above)
            ops->order_strip_above(ctx);
        st->strip_ordered_in = 1;
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_SYSTEMUISERVER_STATUS_STRIP_LOCK_STATE_H */
