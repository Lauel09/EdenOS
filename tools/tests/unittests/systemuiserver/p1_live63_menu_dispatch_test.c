/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SystemUIServer/MenuActionDispatch.h"

typedef struct {
    uint32_t page;
    uint32_t usage;
    int down;
} recorded_ev_t;

typedef struct {
    recorded_ev_t evs[16];
    int count;
    int fail_at_index; /* -1 = never fail */
} recorder_t;

static int record_emit(uint32_t page, uint32_t usage, int down, void *ctx) {
    recorder_t *r = (recorder_t *)ctx;
    if (r->fail_at_index >= 0 && r->count == r->fail_at_index) {
        r->fail_at_index = -1;
        return 0;
    }
    assert(r->count < 16);
    r->evs[r->count].page = page;
    r->evs[r->count].usage = usage;
    r->evs[r->count].down = down;
    r->count++;
    return 1;
}

static void assert_balanced_modifiers(const recorder_t *r) {
    int cmd_bal = 0;
    int shift_bal = 0;
    int i;
    for (i = 0; i < r->count; i++) {
        assert(r->evs[i].page == SUI_HID_PAGE_KEYBOARD);
        if (r->evs[i].usage == SUI_HID_USAGE_LEFT_GUI) {
            cmd_bal += r->evs[i].down ? 1 : -1;
        } else if (r->evs[i].usage == SUI_HID_USAGE_LEFT_SHIFT) {
            shift_bal += r->evs[i].down ? 1 : -1;
        }
        assert(cmd_bal >= 0 && shift_bal >= 0);
    }
    assert(cmd_bal == 0);
    assert(shift_bal == 0);
}

int main(void) {
    sui_menu_hid_action_t act;
    recorder_t rec;

    /* 1. Shortcut parsing for standard File/Edit/View/Window/App items */
    assert(sui_menu_lookup_hid_action(2, "Open...", "\xE2\x8C\x98O", 0, &act) == 1);
    assert(act.usage == 0x12u && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(2, "Close Window", "\xE2\x8C\x98W", 0, &act) == 1);
    assert(act.usage == 0x1Au && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(3, "Copy",
                                      "\xE2\x8C\x98"
                                      "C",
                                      0, &act) == 1);
    assert(act.usage == 0x06u && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(3, "Redo", "\xE2\x87\xA7\xE2\x8C\x98Z", 0, &act) == 1);
    assert(act.usage == 0x1Du && act.mods == (SUI_MOD_CMD | SUI_MOD_SHIFT));

    assert(sui_menu_lookup_hid_action(1, "Settings...", "\xE2\x8C\x98,", 0, &act) == 1);
    assert(act.usage == 0x36u && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(4, "as Icons",
                                      "\xE2\x8C\x98"
                                      "1",
                                      0, &act) == 1);
    assert(act.usage == 0x1Eu && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(4, "as List",
                                      "\xE2\x8C\x98"
                                      "2",
                                      0, &act) == 1);
    assert(act.usage == 0x1Fu && act.mods == SUI_MOD_CMD);

    /* 2. Label fallbacks when shortcut string is empty or NULL */
    assert(sui_menu_lookup_hid_action(2, "Open...", "", 0, &act) == 1);
    assert(act.usage == 0x12u && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(1, "Hide Hex Fiend", NULL, 0, &act) == 1);
    assert(act.usage == 0x0Bu && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(1, "Quit Hex Fiend", "", 0, &act) == 1);
    assert(act.usage == 0x14u && act.mods == SUI_MOD_CMD);

    assert(sui_menu_lookup_hid_action(3, "Find...", NULL, 1, &act) == 1);
    assert(act.usage == 0x09u && act.mods == SUI_MOD_CMD);

    /* 3. Eden menu (idx == 0) and unknown items must NOT dispatch */
    assert(sui_menu_lookup_hid_action(0, "About This Eden", "", 0, &act) == 0);
    assert(sui_menu_lookup_hid_action(0, "Lock Screen", "\xE2\x8C\x98L", 0, &act) == 0);
    assert(sui_menu_lookup_hid_action(5, "Bring All to Front", "", 0, &act) == 0);
    assert(sui_menu_lookup_hid_action(2, "", "", 0, &act) == 0);

    /* 4. Exact event ordering for Cmd+O: Cmd down -> O down -> O up -> Cmd up */
    memset(&rec, 0, sizeof(rec));
    rec.fail_at_index = -1;
    act.usage = 0x12u;
    act.mods = SUI_MOD_CMD;
    assert(sui_menu_dispatch_hid_sequence(&act, record_emit, &rec) == 1);
    assert(rec.count == 4);
    assert(rec.evs[0].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[0].down == 1);
    assert(rec.evs[1].usage == 0x12u && rec.evs[1].down == 1);
    assert(rec.evs[2].usage == 0x12u && rec.evs[2].down == 0);
    assert(rec.evs[3].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[3].down == 0);
    assert_balanced_modifiers(&rec);

    /* 5. Exact event ordering for Shift+Cmd+Z */
    memset(&rec, 0, sizeof(rec));
    rec.fail_at_index = -1;
    act.usage = 0x1Du;
    act.mods = SUI_MOD_CMD | SUI_MOD_SHIFT;
    assert(sui_menu_dispatch_hid_sequence(&act, record_emit, &rec) == 1);
    assert(rec.count == 6);
    assert(rec.evs[0].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[0].down == 1);
    assert(rec.evs[1].usage == SUI_HID_USAGE_LEFT_SHIFT && rec.evs[1].down == 1);
    assert(rec.evs[2].usage == 0x1Du && rec.evs[2].down == 1);
    assert(rec.evs[3].usage == 0x1Du && rec.evs[3].down == 0);
    assert(rec.evs[4].usage == SUI_HID_USAGE_LEFT_SHIFT && rec.evs[4].down == 0);
    assert(rec.evs[5].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[5].down == 0);
    assert_balanced_modifiers(&rec);

    /* 6. Mid-sequence failure on key-down MUST still unwind Shift + Cmd */
    memset(&rec, 0, sizeof(rec));
    rec.fail_at_index = 2; /* fail when emitting Z down */
    assert(sui_menu_dispatch_hid_sequence(&act, record_emit, &rec) == 0);
    assert(rec.count == 4);
    assert(rec.evs[0].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[0].down == 1);
    assert(rec.evs[1].usage == SUI_HID_USAGE_LEFT_SHIFT && rec.evs[1].down == 1);
    assert(rec.evs[2].usage == SUI_HID_USAGE_LEFT_SHIFT && rec.evs[2].down == 0);
    assert(rec.evs[3].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[3].down == 0);
    assert_balanced_modifiers(&rec);

    /* 7. Mid-sequence failure on Shift-down MUST still unwind Cmd */
    memset(&rec, 0, sizeof(rec));
    rec.fail_at_index = 1; /* fail when emitting Shift down */
    assert(sui_menu_dispatch_hid_sequence(&act, record_emit, &rec) == 0);
    assert(rec.count == 2);
    assert(rec.evs[0].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[0].down == 1);
    assert(rec.evs[1].usage == SUI_HID_USAGE_LEFT_GUI && rec.evs[1].down == 0);
    assert_balanced_modifiers(&rec);

    printf("PASS: p1_live63_menu_dispatch_test (7/7 checks)\n");
    return 0;
}
