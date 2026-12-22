/* SPDX-License-Identifier: MPL-2.0
 * Host ASan/UBSan unit test for SkyLightServer Cmd+Tab Application Switcher
 * state machine, keystroke suppression, Lock-Screen shield rejection, and
 * 1x/2x HiDPI Harmony HUD layout & dirty-rect invariants (P1-LIVE-3).
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../include/eden/HarmonyMetrics.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

#define USAGE_CMD_L 0xE3u
#define USAGE_CMD_R 0xE7u
#define USAGE_SHIFT_L 0xE1u
#define USAGE_SHIFT_R 0xE5u
#define USAGE_CTRL_L 0xE0u
#define USAGE_CTRL_R 0xE4u
#define USAGE_TAB 0x2Bu
#define USAGE_ESC 0x29u
#define USAGE_A 0x04u
#define USAGE_Q 0x14u

static int g_pass = 0;

static void test_cmd_tab_forward_and_commit(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Press Left Cmd */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 0, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(st.cmd_left == 1 && st.active == 0);

    /* Press Tab -> opens switcher at index 1 (previous MRU app), consumes Tab */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 3, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1);
    assert(st.active == 1 && st.count == 3 && st.selected == 1);

    /* Release Tab while Cmd still held -> swallowed (never leaks Tab up to app) */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 0, 0, 3, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(st.active == 1 && st.selected == 1);

    /* Second Tab -> advances to index 2 */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 3, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1);
    assert(st.selected == 2);

    /* Third Tab -> wraps around to index 0 */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 3, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1);
    assert(st.selected == 0);

    /* Stray key while HUD is open -> swallowed (never leaks to Alacritty) */
    assert(sls_switcher_handle_key(&st, USAGE_A, 1, 0, 3, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(st.active == 1);

    /* Release Left Cmd -> commits selection */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 0, 3, &consumed) == SLS_SW_ACT_COMMIT);
    assert(consumed == 1);
    assert(st.active == 0 && st.selected == 0);

    /* Late Tab release after Cmd release -> still swallowed via suppress_tab_up */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 0, 0, 3, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(st.suppress_tab_up == 0);

    /* Subsequent normal Tab without Cmd -> passed through to focused app */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    g_pass++;
}

static void test_cmd_shift_tab_reverse_wrap(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    assert(sls_switcher_handle_key(&st, USAGE_CMD_R, 1, 0, 4, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_SHIFT_L, 1, 0, 4, &consumed) == SLS_SW_ACT_NONE);

    /* Cmd+Shift+Tab on first press opens at last app (count - 1 = 3) */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 4, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1);
    assert(st.active == 1 && st.selected == 3);

    /* Next Shift+Tab steps backward to 2 */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 4, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(st.selected == 2);

    /* Release Shift, press Tab -> steps forward to 3 */
    assert(sls_switcher_handle_key(&st, USAGE_SHIFT_L, 0, 0, 4, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 4, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(st.selected == 3);

    /* Release Right Cmd -> commits index 3 */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_R, 0, 0, 4, &consumed) == SLS_SW_ACT_COMMIT);
    assert(consumed == 1 && st.active == 0 && st.selected == 3);
    g_pass++;
}

static void test_esc_cancel_and_no_commit(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 2, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(st.active == 1 && st.selected == 1);

    /* Esc cancels cleanly without committing */
    assert(sls_switcher_handle_key(&st, USAGE_ESC, 1, 0, 2, &consumed) == SLS_SW_ACT_CANCEL);
    assert(consumed == 1 && st.active == 0);

    /* Esc key-up is suppressed */
    assert(sls_switcher_handle_key(&st, USAGE_ESC, 0, 0, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1 && st.suppress_esc_up == 0);

    /* Releasing Cmd after Esc cancel does NOT commit */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0 && st.active == 0);
    g_pass++;
}

static void test_lock_screen_shield_rejection(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Hold Cmd and press Tab while Lock-Screen shield is active */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 1, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 1, 3, &consumed) ==
           SLS_SW_ACT_SHIELD_BLOCKED);
    assert(consumed == 1);
    assert(st.active == 0);

    /* Normal typing on Lock Screen still passes through */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 1, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_A, 1, 1, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    g_pass++;
}

static void test_single_and_zero_apps(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* 0 apps -> does not open */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 0, 0, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 0, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0 && st.active == 0);

    /* 1 app -> opens at index 0 and stays at 0 */
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 1, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1 && st.active == 1 && st.selected == 0);
    assert(sls_switcher_handle_key(&st, USAGE_TAB, 1, 0, 1, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(st.selected == 0);
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 0, 1, &consumed) == SLS_SW_ACT_COMMIT);
    assert(st.active == 0);
    g_pass++;
}

static void test_hud_layout_1x_and_2x_scaling(void) {
    sls_switcher_hud_layout_t l1, l2;
    sls_switcher_compute_layout(1280, 800, 26, 3, 1.0f, &l1);
    sls_switcher_compute_layout(2560, 1600, 52, 3, 2.0f, &l2);

    /* 2x Retina layout must scale every physical dimension exactly 2x */
    assert(l1.tile_w == 118 && l2.tile_w == 236);
    assert(l1.panel_h == 118 && l2.panel_h == 236);
    assert(l1.icon_sz == 56 && l2.icon_sz == 112);
    assert(l1.label_h == 20 && l2.label_h == 40); /* 40px triggers native_2x Retina CoreText */
    assert(l2.panel_w == l1.panel_w * 2);
    assert(l2.px == l1.px * 2 && l2.py == l1.py * 2);

    /* Dirty rect must cover full panel + shadow margins and stay within display bounds */
    assert(l1.dirty_y0 >= 26 && l1.dirty_y0 <= l1.py - l1.margin_t);
    assert(l1.dirty_y1 <= 800 && l1.dirty_y1 >= l1.py + l1.panel_h + l1.margin_b);
    assert(l2.dirty_y0 >= 52 && l2.dirty_y0 <= l2.py - l2.margin_t);
    assert(l2.dirty_y1 <= 1600 && l2.dirty_y1 >= l2.py + l2.panel_h + l2.margin_b);

    /* Clamp wide panel safely inside narrow display */
    sls_switcher_hud_layout_t wide;
    sls_switcher_compute_layout(640, 480, 26, 8, 1.0f, &wide);
    assert(wide.panel_w <= 640 - 40);
    assert(wide.px >= 20);
    g_pass++;
}

static void test_ctrl_cmd_q_lock_suppression_and_passthrough(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Plain 'q' passes through */
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);

    /* Cmd+Q (without Ctrl) passes through */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);

    /* Ctrl+Q (without Cmd) passes through */
    assert(sls_switcher_handle_key(&st, USAGE_CTRL_L, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, USAGE_CTRL_L, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);

    /* Ctrl+Cmd+Q triggers LOCK_SCREEN and suppresses both key-down and key-up
     * (even if the Lock-Screen shield activates before key-up). */
    assert(sls_switcher_handle_key(&st, USAGE_CTRL_L, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 0, 2, &consumed) == SLS_SW_ACT_LOCK_SCREEN);
    assert(consumed == 1 && st.suppress_lock_q_up == 1);

    /* Matching 'q' key-up arrives after shield_active=1 -> still swallowed */
    assert(sls_switcher_handle_key(&st, USAGE_Q, 0, 1, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1 && st.suppress_lock_q_up == 0);

    /* Releasing modifiers and typing 'q' on Lock Screen passes through */
    assert(sls_switcher_handle_key(&st, USAGE_CMD_L, 0, 1, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_CTRL_L, 0, 1, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 1, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);

    /* Right-side Ctrl+Cmd+Q while unlocked also triggers LOCK_SCREEN */
    assert(sls_switcher_handle_key(&st, USAGE_CTRL_R, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_CMD_R, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 0, 2, &consumed) == SLS_SW_ACT_LOCK_SCREEN);
    assert(consumed == 1 && st.suppress_lock_q_up == 1);
    assert(sls_switcher_handle_key(&st, USAGE_Q, 0, 0, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1 && st.suppress_lock_q_up == 0);

    /* Ctrl+Cmd+Q while shield is already active -> SHIELD_BLOCKED */
    assert(sls_switcher_handle_key(&st, USAGE_Q, 1, 1, 2, &consumed) == SLS_SW_ACT_SHIELD_BLOCKED);
    assert(consumed == 1);
    g_pass++;
}

int main(void) {
    test_cmd_tab_forward_and_commit();
    test_cmd_shift_tab_reverse_wrap();
    test_esc_cancel_and_no_commit();
    test_lock_screen_shield_rejection();
    test_single_and_zero_apps();
    test_hud_layout_1x_and_2x_scaling();
    test_ctrl_cmd_q_lock_suppression_and_passthrough();
    printf("switcher_state_test: %d/7 PASS\n", g_pass);
    return 0;
}
