/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Host oracle for SkyLightServer focus decisions in SLFocusPolicy.h.
 * Covers helper close across apps, shield/key precedence, helper ordering,
 * and post-unlock focus validity.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "SLFocusPolicy.h"

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int plan_focus_after(const sl_focus_plan_t *p, uint32_t old_focus, uint32_t *out) {
    if (p->action == SL_FOCUS_SET) {
        *out = p->focus_wid;
        return 1;
    }
    if (p->action == SL_FOCUS_KEEP) {
        *out = old_focus;
        return 1;
    }
    return 0;
}

int main(void) {
    const sl_focus_owner_t appA = (sl_focus_owner_t)0x1001u;
    const sl_focus_owner_t appB = (sl_focus_owner_t)0x2002u;
    const sl_focus_owner_t lockOwner = (sl_focus_owner_t)0x3003u;

    {
        sl_focus_plan_t p = sl_focus_plan_set_key(21u, 0u, 42u, 1);
        uint32_t focus = 0;
        check("set_key_normal_moves_focus", p.record_key && p.key_wid == 42u &&
                                                p.action == SL_FOCUS_SET && p.focus_wid == 42u &&
                                                plan_focus_after(&p, 21u, &focus) && focus == 42u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_set_key(99u, 99u, 42u, 1);
        uint32_t focus = 0;
        check("set_key_shield_records_key_keeps_focus",
              p.record_key && p.key_wid == 42u && p.action == SL_FOCUS_KEEP && p.focus_wid == 99u &&
                  plan_focus_after(&p, 99u, &focus) && focus == 99u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_set_key(99u, 99u, 42u, 0);
        uint32_t focus = 0;
        check("set_key_unusable_keeps_key_and_focus", !p.record_key && p.action == SL_FOCUS_KEEP &&
                                                          plan_focus_after(&p, 99u, &focus) &&
                                                          focus == 99u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_helper_close(200u, 10u, appA, appB, 0u, 11u, appA, 1);
        uint32_t focus = 0;
        check("helper_close_switched_app_keeps_app_b_focus",
              (p.action == SL_FOCUS_KEEP || p.action == SL_FOCUS_SET) &&
                  plan_focus_after(&p, 200u, &focus) && focus == 200u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_helper_close(12u, 10u, appA, appA, 0u, 11u, appA, 1);
        uint32_t focus = 0;
        check("helper_close_own_app_restores_key", p.action == SL_FOCUS_SET && p.focus_wid == 11u &&
                                                       plan_focus_after(&p, 12u, &focus) &&
                                                       focus == 11u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_helper_close(10u, 10u, appA, appA, 0u, 11u, appA, 1);
        uint32_t focus = 0;
        check("helper_close_focused_helper_restores_key",
              p.action == SL_FOCUS_SET && p.focus_wid == 11u && plan_focus_after(&p, 10u, &focus) &&
                  focus == 11u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_helper_close(10u, 10u, appA, appA, 0u, 11u, appA, 0);
        check("helper_close_unusable_key_recomputes", p.action == SL_FOCUS_RECOMPUTE);
    }
    {
        sl_focus_plan_t keep = sl_focus_plan_helper_close(99u, 10u, appA, appA, 99u, 11u, appA, 1);
        sl_focus_plan_t set = sl_focus_plan_helper_close(10u, 10u, appA, appA, 99u, 11u, appA, 1);
        uint32_t focusKeep = 0;
        uint32_t focusSet = 0;
        check("helper_close_shield_keeps_focus",
              keep.action == SL_FOCUS_KEEP && plan_focus_after(&keep, 99u, &focusKeep) &&
                  focusKeep == 99u && set.action == SL_FOCUS_SET && set.focus_wid == 99u &&
                  plan_focus_after(&set, 10u, &focusSet) && focusSet == 99u);
    }
    {
        int isHelper = sl_focus_order_is_helper(50u, 21u, 1, 20);
        sl_focus_plan_t p = sl_focus_plan_order(22u, 0u, isHelper, 21u, 1);
        uint32_t focus = 0;
        check("order_level20_helper_keeps_key_focus",
              isHelper && p.action == SL_FOCUS_SET && p.focus_wid == 21u &&
                  plan_focus_after(&p, 22u, &focus) && focus == 21u);
    }
    {
        int isHelper = sl_focus_order_is_helper(50u, 21u, 0, 11);
        sl_focus_plan_t p = sl_focus_plan_order(22u, 0u, isHelper, 21u, 1);
        uint32_t focus = 0;
        check("order_level11_untitled_helper_keeps_key_focus",
              isHelper && p.action == SL_FOCUS_SET && p.focus_wid == 21u &&
                  plan_focus_after(&p, 22u, &focus) && focus == 21u);
    }
    {
        sl_focus_plan_t p = sl_focus_plan_order(21u, 99u, 0, 21u, 1);
        uint32_t focus = 0;
        check("order_shield_takes_focus_over_key", p.action == SL_FOCUS_SET && p.focus_wid == 99u &&
                                                       plan_focus_after(&p, 21u, &focus) &&
                                                       focus == 99u);
    }
    {
        int helperA = sl_focus_order_is_helper(51u, 21u, 1, 4);
        int helperKey = sl_focus_order_is_helper(21u, 21u, 1, 4);
        int normalUntitled = sl_focus_order_is_helper(53u, 21u, 0, 0);
        int popup = sl_focus_order_is_helper(54u, 21u, 0, 11);
        sl_focus_plan_t p = sl_focus_plan_order(21u, 0u, helperA, 21u, 1);
        check("order_normal_window_recomputes",
              !helperA && !helperKey && !normalUntitled && popup && p.action == SL_FOCUS_RECOMPUTE);
    }
    {
        sl_focus_plan_t p =
            sl_focus_plan_helper_close(99u, 99u, lockOwner, lockOwner, 0u, 11u, appA, 0);
        check("unlock_shield_close_recomputes", p.action == SL_FOCUS_RECOMPUTE);
    }
    {
        uint32_t mb = 24;
        sl_focus_rank_t ranks[4];
        memset(ranks, 0, sizeof(ranks));
        ranks[0].wid = 101u;
        ranks[0].level = 4;
        ranks[0].z_order = 10u;
        ranks[0].eligible =
            (unsigned char)sl_focus_win_recompute_ok(1, 1, 1, 0, 4, 1, 100, 200, (int32_t)mb);
        ranks[1].wid = 102u;
        ranks[1].level = 4;
        ranks[1].z_order = 20u;
        ranks[1].eligible =
            (unsigned char)sl_focus_win_recompute_ok(1, 1, 1, 0, 4, 1, 120, 200, (int32_t)mb);
        ranks[2].wid = 103u;
        ranks[2].level = 25;
        ranks[2].z_order = 30u;
        ranks[2].eligible =
            (unsigned char)sl_focus_win_recompute_ok(1, 1, 1, 0, 25, 1, 140, 200, (int32_t)mb);
        ranks[3].wid = 104u;
        ranks[3].level = 20;
        ranks[3].z_order = 40u;
        ranks[3].eligible =
            (unsigned char)sl_focus_win_recompute_ok(1, 1, 1, 0, 20, 0, 160, 200, (int32_t)mb);
        uint32_t picked = sl_focus_pick_normal(ranks, 4);
        check("unlock_recompute_picks_valid_normal_focus",
              picked == 102u && ranks[2].eligible == 0 && ranks[3].eligible == 0);
    }
    {
        int usable = sl_focus_win_key_usable(1, 1, 1, 0, 4, 0, 0);
        int minimized = sl_focus_win_key_usable(1, 1, 1, 0, 4, 0, 1);
        int closed = sl_focus_win_key_usable(1, 1, 1, 0, 4, 1, 0);
        int high = sl_focus_win_key_usable(1, 1, 1, 0, 20, 0, 0);
        check("key_usable_filters_invalid_windows", usable && !minimized && !closed && !high);
    }

    printf("SUMMARY sl_focus_policy_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
