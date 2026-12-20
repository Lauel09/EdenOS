/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-HW-1-unit-test.c -- Host unit tests for edenboot_common.c:
 *   - EdenBoot.plist XML parse / serialize round-trip
 *   - Panic-safe A/B slot resolution, TriesRemaining decrement, exhaustion rollback
 *   - Rollback on missing/corrupt pending kernelcache
 *   - Interactive Boot Picker overrides
 *   - EDID 1.x preferred resolution parsing & checksum validation
 *   - GOP mode scoring & pixel format helpers
 *   - Boot-args token helpers
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "edenboot_common.h"

static void test_plist_roundtrip(void)
{
    edenboot_state_t s1, s2;
    char xml[EDENBOOT_PLIST_MAX_BYTES];
    eb_usize n;

    edenboot_state_init(&s1);
    strcpy(s1.active_slot, "B");
    strcpy(s1.pending_slot, "A");
    s1.tries_remaining = 3;
    strcpy(s1.slot_a_uuid, "11111111-2222-3333-4444-555555555555");
    strcpy(s1.slot_b_uuid, "AAAAAAAA-BBBB-CCCC-DDDD-EEEEEEEEEEEE");
    strcpy(s1.data_uuid, "99999999-8888-7777-6666-555555555555");
    strcpy(s1.default_boot_args, "-v keepsyms=1");
    s1.boot_menu_once = 1;
    strcpy(s1.last_failed_slot, "A");

    n = edenboot_plist_serialize(&s1, xml, sizeof(xml));
    assert(n > 100 && n < sizeof(xml));

    edenboot_state_init(&s2);
    assert(edenboot_plist_parse(xml, n, &s2) == 1);
    assert(s2.loaded_from_plist == 1);
    assert(strcmp(s2.active_slot, "B") == 0);
    assert(strcmp(s2.pending_slot, "A") == 0);
    assert(s2.tries_remaining == 3);
    assert(strcmp(s2.slot_a_uuid, s1.slot_a_uuid) == 0);
    assert(strcmp(s2.slot_b_uuid, s1.slot_b_uuid) == 0);
    assert(strcmp(s2.data_uuid, s1.data_uuid) == 0);
    assert(strcmp(s2.default_boot_args, s1.default_boot_args) == 0);
    assert(s2.boot_menu_once == 1);
    assert(strcmp(s2.last_failed_slot, "A") == 0);
}

static void test_ab_state_machine(void)
{
    edenboot_state_t st;
    edenboot_decision_t dec;

    /* 1. Steady state on Slot A */
    edenboot_state_init(&st);
    st.loaded_from_plist = 1;
    edenboot_resolve_boot(&st, &dec);
    assert(dec.use_slot_path == 1);
    assert(dec.selected_slot == 'A');
    assert(dec.is_pending == 0);
    assert(dec.dirty == 0);
    assert(strcmp(dec.kernel_path_ascii, "\\EFI\\EDEN\\slot-A\\kernelcache") == 0);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_slot=A") == 1);

    /* 2. Pending Slot B with 2 tries -> decrements to 1 and boots B */
    strcpy(st.pending_slot, "B");
    st.tries_remaining = 2;
    edenboot_resolve_boot(&st, &dec);
    assert(dec.selected_slot == 'B');
    assert(dec.is_pending == 1);
    assert(dec.dirty == 1);
    assert(st.tries_remaining == 1);
    assert(strcmp(dec.kernel_path_ascii, "\\EFI\\EDEN\\slot-B\\kernelcache") == 0);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_slot=B") == 1);

    /* 3. Second boot attempt: decrements 1 -> 0 and still boots B */
    edenboot_resolve_boot(&st, &dec);
    assert(dec.selected_slot == 'B');
    assert(dec.is_pending == 1);
    assert(st.tries_remaining == 0);

    /* 4. Third boot attempt (TriesRemaining == 0): panic-safe rollback to A */
    edenboot_resolve_boot(&st, &dec);
    assert(dec.selected_slot == 'A');
    assert(dec.is_pending == 0);
    assert(dec.rollback_from == 'B');
    assert(dec.dirty == 1);
    assert(st.pending_slot[0] == '\0');
    assert(strcmp(st.last_failed_slot, "B") == 0);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_slot=A") == 1);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_rollback_from=B") == 1);
}

static void test_rollback_on_load_failure(void)
{
    edenboot_state_t st;
    edenboot_decision_t dec;

    edenboot_state_init(&st);
    st.loaded_from_plist = 1;
    strcpy(st.active_slot, "A");
    strcpy(st.pending_slot, "B");
    st.tries_remaining = 1;

    edenboot_resolve_boot(&st, &dec);
    assert(dec.selected_slot == 'B');
    assert(dec.is_pending == 1);

    /* Simulate missing or corrupt Slot B kernelcache */
    assert(edenboot_rollback_on_load_failure(&st, &dec) == 1);
    assert(dec.selected_slot == 'A');
    assert(dec.rollback_from == 'B');
    assert(st.pending_slot[0] == '\0');
    assert(st.tries_remaining == 0);
    assert(strcmp(st.last_failed_slot, "B") == 0);
    assert(strcmp(dec.kernel_path_ascii, "\\EFI\\EDEN\\slot-A\\kernelcache") == 0);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_slot=A") == 1);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_rollback_from=B") == 1);

    /* Second rollback attempt when no longer pending returns 0 */
    assert(edenboot_rollback_on_load_failure(&st, &dec) == 0);
}

static void test_picker_override(void)
{
    edenboot_state_t st;
    edenboot_decision_t dec;

    edenboot_state_init(&st);
    st.loaded_from_plist = 1;
    edenboot_apply_picker_choice(&st, 'B', 1, &dec);
    assert(dec.selected_slot == 'B');
    assert(dec.single_user == 1);
    assert(strcmp(dec.kernel_path_ascii, "\\EFI\\EDEN\\slot-B\\kernelcache") == 0);
    assert(edenboot_args_has_token(dec.extra_boot_args, "eden_slot=B") == 1);
    assert(edenboot_args_has_token(dec.extra_boot_args, "-s") == 1);
}

static void test_edid_and_gop_scoring(void)
{
    eb_u8 edid[128];
    eb_u32 w = 0, h = 0;
    unsigned int sum = 0, i;

    memset(edid, 0, sizeof(edid));
    /* Standard EDID 1.3 header */
    edid[0] = 0x00; edid[1] = 0xFF; edid[2] = 0xFF; edid[3] = 0xFF;
    edid[4] = 0xFF; edid[5] = 0xFF; edid[6] = 0xFF; edid[7] = 0x00;
    edid[18] = 1; edid[19] = 3; /* EDID v1.3 */
    /* DTD #1 at offset 54: 2560x1440, pixel clock non-zero */
    edid[54] = 0x56; edid[55] = 0x5E;
    edid[56] = (eb_u8)(2560 & 0xFF);        /* H active low 8 bits */
    edid[58] = (eb_u8)(((2560 >> 8) & 0x0F) << 4); /* H active high 4 bits */
    edid[59] = (eb_u8)(1440 & 0xFF);        /* V active low 8 bits */
    edid[61] = (eb_u8)(((1440 >> 8) & 0x0F) << 4); /* V active high 4 bits */
    for (i = 0; i < 127; i++) sum += edid[i];
    edid[127] = (eb_u8)((256 - (sum & 0xFF)) & 0xFF);

    assert(edenboot_parse_edid_preferred(edid, sizeof(edid), &w, &h) == 1);
    assert(w == 2560 && h == 1440);

    /* Corrupt checksum must fail */
    edid[127] ^= 0x55;
    assert(edenboot_parse_edid_preferred(edid, sizeof(edid), &w, &h) == 0);

    /* GOP scoring */
    assert(edenboot_score_gop_mode(1920, 1080, EDENBOOT_PIXEL_BLTONLY, 0, 0, 0, 2560, 1440, 0) == 0);
    eb_u64 sc_edid = edenboot_score_gop_mode(2560, 1440, EDENBOOT_PIXEL_BGRX, 0, 0, 0, 2560, 1440, 0);
    eb_u64 sc_other = edenboot_score_gop_mode(3840, 2160, EDENBOOT_PIXEL_BGRX, 0, 0, 0, 2560, 1440, 0);
    assert(sc_edid > sc_other);
}

int main(void)
{
    test_plist_roundtrip();
    test_ab_state_machine();
    test_rollback_on_load_failure();
    test_picker_override();
    test_edid_and_gop_scoring();
    printf("HB-P8-HW-1-unit-test: ALL PASSED\n");
    return 0;
}
