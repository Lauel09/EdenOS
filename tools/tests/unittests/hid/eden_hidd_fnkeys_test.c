/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host ASan/UBSan unit test for eden_hidd_fnkeys.h:
 *   - Standard USB HID Consumer Page (0x0C) brightness, volume, mute, media keys.
 *   - Apple MacBook Vendor TopCase (0x00FF) & VendorKeyboard (0xFF01) usages.
 *   - Apple Fn modifier tracking, fn_standard_fkeys toggle, Apple vs external keyboards.
 *   - Key-up mode consistency when Fn is released before an F-key.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "eden_hidd_fnkeys.h"

static int g_checks = 0;
static int g_fails = 0;

static void check(bool ok, const char *name) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

int main(void) {
    eden_hidd_fn_state_t st;
    uint16_t page = 0, usage = 0;
    eden_hidd_media_action_t act;

    /* 1. Standard USB HID Consumer Page (0x0C) */
    check(eden_hidd_map_special_usage(0x0C, 0x70) == EDEN_MEDIA_BRIGHTNESS_DOWN,
          "csmr_brightness_down");
    check(eden_hidd_map_special_usage(0x0C, 0x6F) == EDEN_MEDIA_BRIGHTNESS_UP,
          "csmr_brightness_up");
    check(eden_hidd_map_special_usage(0x0C, 0xE9) == EDEN_MEDIA_VOLUME_UP, "csmr_volume_up");
    check(eden_hidd_map_special_usage(0x0C, 0xEA) == EDEN_MEDIA_VOLUME_DOWN, "csmr_volume_down");
    check(eden_hidd_map_special_usage(0x0C, 0xE2) == EDEN_MEDIA_MUTE, "csmr_mute");
    check(eden_hidd_map_special_usage(0x0C, 0xCD) == EDEN_MEDIA_PLAY_PAUSE, "csmr_play_pause");
    check(eden_hidd_map_special_usage(0x0C, 0xB5) == EDEN_MEDIA_NEXT_TRACK, "csmr_next_track");
    check(eden_hidd_map_special_usage(0x0C, 0xB6) == EDEN_MEDIA_PREV_TRACK, "csmr_prev_track");
    check(eden_hidd_map_special_usage(0x0C, 0x0221) == EDEN_MEDIA_SPOTLIGHT, "csmr_spotlight");
    check(eden_hidd_map_special_usage(0x0C, 0x029F) == EDEN_MEDIA_MISSION_CONTROL,
          "csmr_mission_control");

    /* 2. Apple Vendor TopCase (0x00FF) canonicalization */
    eden_hidd_fn_state_init(&st, false);
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0004, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_BRIGHTNESS_UP && page == 0x0C && usage == 0x6F,
          "topcase_brightness_up_canonical");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0005, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_BRIGHTNESS_DOWN && page == 0x0C && usage == 0x70,
          "topcase_brightness_down_canonical");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0008, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_KBD_BRIGHTNESS_UP && page == 0x0C && usage == 0x79,
          "topcase_illum_up_canonical");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0009, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_KBD_BRIGHTNESS_DOWN && page == 0x0C && usage == 0x7A,
          "topcase_illum_down_canonical");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0007, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE && page == 0x00FF && usage == 0x0007,
          "topcase_illum_toggle");

    /* 3. Apple Vendor Keyboard Page (0xFF01) */
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0001, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_SPOTLIGHT && page == 0x0C && usage == 0x0221,
          "vendor_kbd_spotlight");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0010, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_MISSION_CONTROL && page == 0x0C && usage == 0x029F,
          "vendor_kbd_mission_control");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0004, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_LAUNCHPAD && page == 0x0C && usage == 0x02A2,
          "vendor_kbd_launchpad");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0020, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_BRIGHTNESS_UP && page == 0x0C && usage == 0x6F,
          "vendor_kbd_bright_up");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0021, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_BRIGHTNESS_DOWN && page == 0x0C && usage == 0x70,
          "vendor_kbd_bright_down");

    /* 4. Apple MacBook F1..F12 media-primary default */
    eden_hidd_fn_state_init(&st, false);
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F1, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_BRIGHTNESS_DOWN && page == 0x0C && usage == 0x70, "apple_f1_bright_dn");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F12, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_VOLUME_UP && page == 0x0C && usage == 0xE9, "apple_f12_vol_up");
    /* Holding Fn produces literal F1 */
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0003, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_FN_MODIFIER && st.fn_held, "apple_fn_down");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F1, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_NONE && page == 0x07 && usage == EDEN_HID_KEY_F1,
          "apple_fn_f1_literal");
    /* Releasing Fn before releasing F1 still emits literal F1 key-up */
    (void)eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x00FF, 0x0003, false, &page,
                                   &usage);
    check(!st.fn_held, "apple_fn_up");
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F1, false, &page,
                                   &usage);
    check(act == EDEN_MEDIA_NONE && page == 0x07 && usage == EDEN_HID_KEY_F1,
          "apple_fn_release_before_f1_up_keeps_literal");

    /* 5. Standard F-keys mode (fn_standard_fkeys = true) + early Fn release */
    eden_hidd_fn_state_init(&st, true);
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F10, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_NONE && page == 0x07 && usage == EDEN_HID_KEY_F10,
          "std_mode_f10_literal");
    (void)eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0003, true, &page,
                                   &usage);
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F10, true, &page,
                                   &usage);
    check(act == EDEN_MEDIA_MUTE && page == 0x0C && usage == 0xE2, "std_mode_fn_f10_mute");
    (void)eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0xFF01, 0x0003, false, &page,
                                   &usage);
    act = eden_hidd_fn_process_key(&st, EDEN_HID_VENDOR_APPLE, 0x07, EDEN_HID_KEY_F10, false, &page,
                                   &usage);
    check(act == EDEN_MEDIA_MUTE && page == 0x0C && usage == 0xE2,
          "std_mode_early_fn_release_keeps_mute_up");

    /* 6. Non-Apple external keyboard defaults to literal F-keys unless Fn held */
    eden_hidd_fn_state_init(&st, false);
    act = eden_hidd_fn_process_key(&st, 0x046D, 0x07, EDEN_HID_KEY_F8, true, &page, &usage);
    check(act == EDEN_MEDIA_NONE && page == 0x07 && usage == EDEN_HID_KEY_F8,
          "non_apple_f8_literal");
    (void)eden_hidd_fn_process_key(&st, 0x046D, 0x00FF, 0x0003, true, &page, &usage);
    act = eden_hidd_fn_process_key(&st, 0x046D, 0x07, EDEN_HID_KEY_F8, true, &page, &usage);
    check(act == EDEN_MEDIA_PLAY_PAUSE && page == 0x0C && usage == 0xCD,
          "non_apple_fn_f8_play_pause");

    /* 7. NX_KEYTYPE parity */
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_VOLUME_UP) == EDEN_NX_KEYTYPE_SOUND_UP,
          "nx_sound_up");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_VOLUME_DOWN) == EDEN_NX_KEYTYPE_SOUND_DOWN,
          "nx_sound_down");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_BRIGHTNESS_UP) == EDEN_NX_KEYTYPE_BRIGHTNESS_UP,
          "nx_bright_up");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_BRIGHTNESS_DOWN) ==
              EDEN_NX_KEYTYPE_BRIGHTNESS_DOWN,
          "nx_bright_down");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_MUTE) == EDEN_NX_KEYTYPE_MUTE, "nx_mute");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_PLAY_PAUSE) == EDEN_NX_KEYTYPE_PLAY, "nx_play");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_NEXT_TRACK) == EDEN_NX_KEYTYPE_NEXT, "nx_next");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_PREV_TRACK) == EDEN_NX_KEYTYPE_PREVIOUS,
          "nx_prev");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_KBD_BRIGHTNESS_UP) ==
              EDEN_NX_KEYTYPE_ILLUMINATION_UP,
          "nx_illum_up");
    check(eden_hidd_media_to_nx_keytype(EDEN_MEDIA_SPOTLIGHT) == EDEN_NX_KEYTYPE_NONE,
          "nx_spotlight_none");

    printf("SUMMARY checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
