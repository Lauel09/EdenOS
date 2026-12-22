/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "CARenderServerCore.h"

static void test_cmd_space_trigger_and_consume(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Plain Space without Cmd passes through untouched. */
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);

    /* Left Cmd down -> Space down triggers Beacon and consumes; Space up swallowed. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_TOGGLE_BEACON);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0xE3u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);

    /* Cmd released BEFORE Space up: Space up must still be swallowed. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_TOGGLE_BEACON);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0xE3u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);

    /* Right Cmd + Space also triggers and swallows Space up. */
    assert(sls_switcher_handle_key(&st, 0xE7u, 1, 0, 0, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 0, &consumed) == SLS_SW_ACT_TOGGLE_BEACON);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 0, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0xE7u, 0, 0, 0, &consumed) == SLS_SW_ACT_NONE);

    /* Subsequent plain Space after Cmd+Space still passes through normally. */
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
}

static void test_shield_blocking(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Under lock shield, Cmd+Space is blocked and never toggles Beacon. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 1, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 1, 2, &consumed) == SLS_SW_ACT_SHIELD_BLOCKED);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0xE3u, 0, 1, 2, &consumed) == SLS_SW_ACT_NONE);

    /* If shield activates between Cmd+Space down and Space up, Space up is still swallowed. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_TOGGLE_BEACON);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 1, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
}

static void test_cmd_tab_non_interference(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Open Cmd+Tab switcher HUD. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 0, 3, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Bu, 1, 0, 3, &consumed) == SLS_SW_ACT_OPEN_OR_STEP);
    assert(consumed == 1);
    assert(st.active == 1);

    /* Pressing Space while Cmd+Tab HUD is open must swallow Space and NOT launch Beacon. */
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 3, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(st.active == 1);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 3, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(st.active == 1);

    /* Releasing Cmd still commits the switcher cleanly. */
    assert(sls_switcher_handle_key(&st, 0xE3u, 0, 0, 3, &consumed) == SLS_SW_ACT_COMMIT);
    assert(consumed == 1);
    assert(st.active == 0);
}

static void test_ctrl_and_alt_modifiers_do_not_trigger(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Ctrl+Cmd+Space must NOT trigger Beacon. */
    assert(sls_switcher_handle_key(&st, 0xE0u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0xE3u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0xE0u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);

    /* Alt/Option+Cmd+Space must NOT trigger Beacon. */
    assert(sls_switcher_handle_key(&st, 0xE2u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0xE2u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);

    /* Right Alt+Cmd+Space must NOT trigger Beacon. */
    assert(sls_switcher_handle_key(&st, 0xE6u, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
    assert(consumed == 0);
    assert(sls_switcher_handle_key(&st, 0xE6u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);

    /* With only Cmd still held, Cmd+Space now triggers cleanly. */
    assert(sls_switcher_handle_key(&st, 0x2Cu, 1, 0, 2, &consumed) == SLS_SW_ACT_TOGGLE_BEACON);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0x2Cu, 0, 0, 2, &consumed) == SLS_SW_ACT_SWALLOW);
    assert(consumed == 1);
    assert(sls_switcher_handle_key(&st, 0xE3u, 0, 0, 2, &consumed) == SLS_SW_ACT_NONE);
}

int main(void) {
    test_cmd_space_trigger_and_consume();
    test_shield_blocking();
    test_cmd_tab_non_interference();
    test_ctrl_and_alt_modifiers_do_not_trigger();
    printf("PASS beacon_hotkey_test\n");
    return 0;
}
