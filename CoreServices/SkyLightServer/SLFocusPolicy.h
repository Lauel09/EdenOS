/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C focus decisions for SkyLightServer, shared with host tests.
 * Normal windows are levels < 20; shielding windows live at
 * CA_SHIELDING_WINDOW_LEVEL (LoginWindow lock screen).
 */
#ifndef SL_FOCUS_POLICY_H
#define SL_FOCUS_POLICY_H

#include <stdint.h>

typedef uintptr_t sl_focus_owner_t;

typedef enum { SL_FOCUS_KEEP = 0, SL_FOCUS_SET, SL_FOCUS_RECOMPUTE } sl_focus_action_t;

typedef struct {
    sl_focus_action_t action;
    uint32_t focus_wid;
    int record_key;
    uint32_t key_wid;
} sl_focus_plan_t;

typedef struct {
    uint32_t wid;
    int32_t level;
    uint64_t z_order;
    unsigned char eligible;
} sl_focus_rank_t;

static inline sl_focus_plan_t sl_focus_plan_keep(uint32_t wid) {
    sl_focus_plan_t p;
    p.action = SL_FOCUS_KEEP;
    p.focus_wid = wid;
    p.record_key = 0;
    p.key_wid = 0;
    return p;
}

/* Explicit key window action (CA_WM_ACT_SET_KEY): always records the app key
 * window when the target is usable; focus never leaves an active shield. */
static inline sl_focus_plan_t sl_focus_plan_set_key(uint32_t old_focus, uint32_t shield_wid,
                                                    uint32_t target_wid, int target_usable) {
    sl_focus_plan_t p = sl_focus_plan_keep(old_focus);
    if (!target_usable || target_wid == 0)
        return p;
    p.record_key = 1;
    p.key_wid = target_wid;
    if (shield_wid != 0) {
        p.focus_wid = shield_wid;
        p.action = (old_focus == shield_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
        return p;
    }
    p.focus_wid = target_wid;
    p.action = (old_focus == target_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
    return p;
}

/* Helper/popup close: restore the app's key window only when focus belonged to
 * the helper's own connection (or the helper itself); an active shield always
 * retains focus. */
static inline sl_focus_plan_t
sl_focus_plan_helper_close(uint32_t old_focus, uint32_t helper_wid, sl_focus_owner_t helper_owner,
                           sl_focus_owner_t old_focus_owner, uint32_t shield_wid, uint32_t key_wid,
                           sl_focus_owner_t key_owner, int key_usable) {
    sl_focus_plan_t p = sl_focus_plan_keep(old_focus);
    if (shield_wid != 0) {
        p.focus_wid = shield_wid;
        p.action = (old_focus == shield_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
        return p;
    }
    int own_focus = old_focus != 0 && (old_focus == helper_wid ||
                                       (helper_owner != 0 && old_focus_owner == helper_owner));
    if (!own_focus)
        return p;
    if (key_usable && key_wid != 0 && key_owner == helper_owner) {
        p.focus_wid = key_wid;
        p.action = (old_focus == key_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
        return p;
    }
    p.action = SL_FOCUS_RECOMPUTE;
    p.focus_wid = 0;
    return p;
}

/* Order-front/order-back: helper/popover/high-level ordering keeps the key
 * window focused without recomputing topmost-normal; shields still take
 * focus and normal windows keep the recompute path. */
static inline sl_focus_plan_t sl_focus_plan_order(uint32_t old_focus, uint32_t shield_wid,
                                                  int helper_order, uint32_t key_wid,
                                                  int key_usable) {
    sl_focus_plan_t p = sl_focus_plan_keep(old_focus);
    if (shield_wid != 0) {
        p.focus_wid = shield_wid;
        p.action = (old_focus == shield_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
        return p;
    }
    if (helper_order) {
        if (key_usable && key_wid != 0) {
            p.focus_wid = key_wid;
            p.action = (old_focus == key_wid) ? SL_FOCUS_KEEP : SL_FOCUS_SET;
        }
        return p;
    }
    p.action = SL_FOCUS_RECOMPUTE;
    p.focus_wid = 0;
    return p;
}

/* Helpers for order-front/order-back focus classification. AppKit now sends
 * real CGWindowLevel values: popups/menus are 101 (>= 20), floating panels 3,
 * modal alerts 8, and normal windows 0. Untitled high-level helpers are popups;
 * normal untitled windows stay normal. */
static inline int sl_focus_order_is_helper(uint32_t wid, uint32_t key_wid, int titled,
                                           int32_t level) {
    if (wid == key_wid)
        return 0;
    return level >= 20 || (!titled && level >= 11);
}

/* Order-out helper-close path: untitled helpers plus high-level/shield
 * windows use the close restore plan. */
static inline int sl_focus_close_is_helper(uint32_t wid, uint32_t key_wid, int titled,
                                           int32_t level) {
    if (wid == key_wid)
        return 0;
    return !titled || level >= 20;
}

static inline int sl_focus_win_key_usable(int used, int onscreen, int has_surface,
                                          int menubar_extra, int32_t level, int closed_by_wm,
                                          int minimized) {
    return used && onscreen && has_surface && !menubar_extra && level < 20 && !closed_by_wm &&
           !minimized;
}

static inline int sl_focus_win_recompute_ok(int used, int onscreen, int has_surface,
                                            int menubar_extra, int32_t level, int titled, int32_t y,
                                            int32_t h, int32_t menubar_h) {
    if (!used || !onscreen || !has_surface || menubar_extra || level >= 20)
        return 0;
    if (!titled && y <= 0 && h > 0 && h <= menubar_h + 4)
        return 0;
    return 1;
}

static inline int sl_focus_rank_better(int have_best, int32_t level, uint64_t z_order,
                                       int32_t best_level, uint64_t best_z_order) {
    return !have_best || level > best_level || (level == best_level && z_order > best_z_order);
}

static inline uint32_t sl_focus_pick_normal(const sl_focus_rank_t *wins, int count) {
    int have_best = 0;
    int32_t best_level = 0;
    uint64_t best_z_order = 0;
    uint32_t best_wid = 0;
    for (int i = 0; i < count; i++) {
        if (!wins[i].eligible)
            continue;
        if (sl_focus_rank_better(have_best, wins[i].level, wins[i].z_order, best_level,
                                 best_z_order)) {
            have_best = 1;
            best_level = wins[i].level;
            best_z_order = wins[i].z_order;
            best_wid = wins[i].wid;
        }
    }
    return best_wid;
}

#endif /* SL_FOCUS_POLICY_H */
