/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_uckeytranslate_test.c -- Strictly macOS-clean Carbon TIS &
 * CoreServices UCKeyTranslate differential parity test for
 * APP-SHARED-UCKEYTRANSLATE-1 (firefox, vscodium, iterm2, coteditor).
 */

#include <Carbon/Carbon.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long got, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, got);
    if (got != expected) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, got, expected);
    }
}

static void check_u16_seq(const char *key, OSStatus st, UniCharCount len, const UniChar *buf,
                          int dead_active, OSStatus exp_st, UniCharCount exp_len, UniChar exp0,
                          UniChar exp1, int exp_dead_active) {
    char got_str[64];
    char exp_str[64];
    if (len == 0) {
        snprintf(got_str, sizeof(got_str), "st=%d,len=0,dead=%d", (int)st, dead_active);
    } else if (len == 1) {
        snprintf(got_str, sizeof(got_str), "st=%d,len=1,U+%04X,dead=%d", (int)st, (unsigned)buf[0],
                 dead_active);
    } else {
        snprintf(got_str, sizeof(got_str), "st=%d,len=%lu,U+%04X,U+%04X,dead=%d", (int)st,
                 (unsigned long)len, (unsigned)buf[0], (unsigned)buf[1], dead_active);
    }

    if (exp_len == 0) {
        snprintf(exp_str, sizeof(exp_str), "st=%d,len=0,dead=%d", (int)exp_st, exp_dead_active);
    } else if (exp_len == 1) {
        snprintf(exp_str, sizeof(exp_str), "st=%d,len=1,U+%04X,dead=%d", (int)exp_st,
                 (unsigned)exp0, exp_dead_active);
    } else {
        snprintf(exp_str, sizeof(exp_str), "st=%d,len=%lu,U+%04X,U+%04X,dead=%d", (int)exp_st,
                 (unsigned long)exp_len, (unsigned)exp0, (unsigned)exp1, exp_dead_active);
    }

    g_checks++;
    printf("CHECK %s: %s\n", key, got_str);
    if (strcmp(got_str, exp_str) != 0) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%s expected=%s\n", key, got_str, exp_str);
    }
}

static void check_single(const UCKeyboardLayout *layout, UInt32 kbd_type, const char *key,
                         UInt16 vk, UInt16 action, UInt32 mods, OptionBits opts, UniChar exp_ch) {
    UInt32 dead = 0;
    UniChar buf[8] = {0};
    UniCharCount len = 0;
    OSStatus st = UCKeyTranslate(layout, vk, action, mods, kbd_type, opts, &dead, 8, &len, buf);
    int dead_active = ((dead & 0xFFFFU) != 0U) ? 1 : 0;
    check_u16_seq(key, st, len, buf, dead_active, noErr, 1, exp_ch, 0, 0);
}

static void check_dead_pair(const UCKeyboardLayout *layout, UInt32 kbd_type, const char *key,
                            UInt16 dk_vk, UInt16 next_vk, UInt32 next_mods, UniCharCount exp_len,
                            UniChar exp0, UniChar exp1) {
    UInt32 dead = 0;
    UniChar buf[8] = {0};
    UniCharCount len = 0;
    OSStatus st1 =
        UCKeyTranslate(layout, dk_vk, kUCKeyActionDown, 0x08U, kbd_type, 0, &dead, 8, &len, buf);
    int dead1 = ((dead & 0xFFFFU) != 0U) ? 1 : 0;
    if (st1 != noErr || len != 0 || dead1 != 1) {
        check_u16_seq(key, st1, len, buf, dead1, noErr, exp_len, exp0, exp1, 0);
        return;
    }
    memset(buf, 0, sizeof(buf));
    len = 0;
    OSStatus st2 = UCKeyTranslate(layout, next_vk, kUCKeyActionDown, next_mods, kbd_type, 0, &dead,
                                  8, &len, buf);
    int dead2 = ((dead & 0xFFFFU) != 0U) ? 1 : 0;
    check_u16_seq(key, st2, len, buf, dead2, noErr, exp_len, exp0, exp1, 0);
}

int main(void) {
    /* 1. TIS input source & uchr binary layout validation */
    TISInputSourceRef src = TISCopyCurrentKeyboardLayoutInputSource();
    check_int("tis_current_nonnull", src != NULL ? 1 : 0, 1);
    if (src == NULL) {
        printf("CHECKS=%d\nFAILS=%d\nAPP-SHARED-UCKEYTRANSLATE-1-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    void *ascii_prop = TISGetInputSourceProperty(src, kTISPropertyInputSourceIsASCIICapable);
    int is_ascii = (ascii_prop != NULL && CFGetTypeID(ascii_prop) == CFBooleanGetTypeID() &&
                    CFBooleanGetValue((CFBooleanRef)ascii_prop))
                       ? 1
                       : 0;
    check_int("tis_is_ascii_capable", is_ascii, 1);

    UInt8 kbd_type_u8 = LMGetKbdType();
    check_int("lm_kbd_type_nonzero", kbd_type_u8 > 0 ? 1 : 0, 1);
    UInt32 kbd_type = (UInt32)kbd_type_u8;

    void *uchr_prop = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData);
    int uchr_is_data = (uchr_prop != NULL && CFGetTypeID(uchr_prop) == CFDataGetTypeID()) ? 1 : 0;
    check_int("uchr_is_cfdata", uchr_is_data, 1);
    if (!uchr_is_data) {
        CFRelease(src);
        printf("CHECKS=%d\nFAILS=%d\nAPP-SHARED-UCKEYTRANSLATE-1-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    CFDataRef uchr_data = (CFDataRef)uchr_prop;
    CFIndex uchr_len = CFDataGetLength(uchr_data);
    check_int("uchr_len_ge_header", uchr_len >= (CFIndex)sizeof(UCKeyboardLayout) ? 1 : 0, 1);

    const UCKeyboardLayout *layout = (const UCKeyboardLayout *)CFDataGetBytePtr(uchr_data);
    check_int("uchr_header_format", (long)layout->keyLayoutHeaderFormat,
              (long)kUCKeyLayoutHeaderFormat);
    check_int("uchr_kbd_type_count_ge1", layout->keyboardTypeCount >= 1U ? 1 : 0, 1);

    const UCKeyboardTypeHeader *th0 = &layout->keyboardTypeList[0];
    int offsets_valid =
        (th0->keyModifiersToTableNumOffset > 0U &&
         (CFIndex)th0->keyModifiersToTableNumOffset < uchr_len &&
         th0->keyToCharTableIndexOffset > 0U &&
         (CFIndex)th0->keyToCharTableIndexOffset < uchr_len &&
         th0->keyStateRecordsIndexOffset > 0U &&
         (CFIndex)th0->keyStateRecordsIndexOffset < uchr_len &&
         th0->keyStateTerminatorsOffset > 0U && (CFIndex)th0->keyStateTerminatorsOffset < uchr_len)
            ? 1
            : 0;
    check_int("uchr_type0_offsets_valid", offsets_valid, 1);

    /* 2. paramErr (-50) & boundary validation */
    UInt32 dead = 0;
    UniChar buf[8] = {0};
    UniCharCount len = 0;
    check_int(
        "err_null_layout",
        (long)UCKeyTranslate(NULL, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 8, &len, buf),
        (long)paramErr);
    check_int(
        "err_null_actual_len",
        (long)UCKeyTranslate(layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 8, NULL, buf),
        (long)paramErr);
    check_int(
        "err_null_dead_state",
        (long)UCKeyTranslate(layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, NULL, 8, &len, buf),
        (long)paramErr);
    check_int(
        "err_null_buf_max0",
        (long)UCKeyTranslate(layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 0, &len, NULL),
        (long)paramErr);
    check_int(
        "err_null_buf_max4",
        (long)UCKeyTranslate(layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 4, &len, NULL),
        (long)paramErr);
    check_int("err_bad_action",
              (long)UCKeyTranslate(layout, 0x00, 99, 0, kbd_type, 0, &dead, 8, &len, buf),
              (long)paramErr);

    UCKeyboardLayout bad_layout;
    memset(&bad_layout, 0, sizeof(bad_layout));
    bad_layout.keyLayoutHeaderFormat = 0x9999U;
    check_int("err_bad_header_format",
              (long)UCKeyTranslate(&bad_layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 8,
                                   &len, buf),
              (long)paramErr);

    dead = 0;
    len = 99;
    OSStatus st_oob =
        UCKeyTranslate(layout, 128, kUCKeyActionDown, 0, kbd_type, 0, &dead, 8, &len, buf);
    check_u16_seq("vk_128_oob", st_oob, len, buf, (dead & 0xFFFFU) != 0U ? 1 : 0, noErr, 0, 0, 0,
                  0);

    dead = 0;
    len = 99;
    OSStatus st_max0 =
        UCKeyTranslate(layout, 0x00, kUCKeyActionDown, 0, kbd_type, 0, &dead, 0, &len, buf);
    check_u16_seq("trunc_maxlen0", st_max0, len, buf, (dead & 0xFFFFU) != 0U ? 1 : 0,
                  kUCOutputBufferTooSmall, 0, 0, 0, 0);

    /* 3. Key actions (Down, Up, AutoKey, Display) */
    check_single(layout, kbd_type, "act_down_a", 0x00, kUCKeyActionDown, 0x00U, 0, 'a');
    check_single(layout, kbd_type, "act_up_a", 0x00, kUCKeyActionUp, 0x00U, 0, 'a');
    check_single(layout, kbd_type, "act_autokey_a", 0x00, kUCKeyActionAutoKey, 0x00U, 0, 'a');
    check_single(layout, kbd_type, "act_display_a", 0x00, kUCKeyActionDisplay, 0x00U, 0, 'a');

    /* 4. Plain, Shift, CapsLock, CapsLock+Shift, Cmd */
    check_single(layout, kbd_type, "plain_z", 0x06, kUCKeyActionDown, 0x00U, 0, 'z');
    check_single(layout, kbd_type, "plain_1", 0x12, kUCKeyActionDown, 0x00U, 0, '1');
    check_single(layout, kbd_type, "plain_bs", 0x33, kUCKeyActionDown, 0x00U, 0, 0x0008);
    check_single(layout, kbd_type, "plain_ret", 0x24, kUCKeyActionDown, 0x00U, 0, 0x000D);
    check_single(layout, kbd_type, "plain_esc", 0x35, kUCKeyActionDown, 0x00U, 0, 0x001B);
    check_single(layout, kbd_type, "plain_tab", 0x30, kUCKeyActionDown, 0x00U, 0, 0x0009);
    check_single(layout, kbd_type, "shift_a", 0x00, kUCKeyActionDown, 0x02U, 0, 'A');
    check_single(layout, kbd_type, "shift_1", 0x12, kUCKeyActionDown, 0x02U, 0, '!');
    check_single(layout, kbd_type, "shift_tab", 0x30, kUCKeyActionDown, 0x02U, 0, 0x0009);
    check_single(layout, kbd_type, "caps_a", 0x00, kUCKeyActionDown, 0x04U, 0, 'A');
    check_single(layout, kbd_type, "caps_1", 0x12, kUCKeyActionDown, 0x04U, 0, '1');
    check_single(layout, kbd_type, "caps_shift_a", 0x00, kUCKeyActionDown, 0x06U, 0, 'A');
    check_single(layout, kbd_type, "caps_shift_1", 0x12, kUCKeyActionDown, 0x06U, 0, '!');
    check_single(layout, kbd_type, "cmd_a", 0x00, kUCKeyActionDown, 0x01U, 0, 'a');
    check_single(layout, kbd_type, "cmd_shift_a", 0x00, kUCKeyActionDown, 0x03U, 0, 'a');
    check_single(layout, kbd_type, "cmd_opt_e", 0x0E, kUCKeyActionDown, 0x09U, 0, 0x00B4);

    /* 5. Control letters & punctuation */
    check_single(layout, kbd_type, "ctrl_a", 0x00, kUCKeyActionDown, 0x10U, 0, 0x0001);
    check_single(layout, kbd_type, "ctrl_c", 0x08, kUCKeyActionDown, 0x10U, 0, 0x0003);
    check_single(layout, kbd_type, "ctrl_z", 0x06, kUCKeyActionDown, 0x10U, 0, 0x001A);
    check_single(layout, kbd_type, "ctrl_lbrack", 0x21, kUCKeyActionDown, 0x10U, 0, 0x001B);
    check_single(layout, kbd_type, "ctrl_bslash", 0x2A, kUCKeyActionDown, 0x10U, 0, 0x001C);
    check_single(layout, kbd_type, "ctrl_rbrack", 0x1E, kUCKeyActionDown, 0x10U, 0, 0x001D);
    check_single(layout, kbd_type, "ctrl_shift_6", 0x16, kUCKeyActionDown, 0x12U, 0, 0x0036);
    check_single(layout, kbd_type, "ctrl_shift_minus", 0x1B, kUCKeyActionDown, 0x12U, 0, 0x001F);
    check_single(layout, kbd_type, "ctrl_space", 0x31, kUCKeyActionDown, 0x10U, 0, 0x0020);

    /* 6. Option & Option+Shift Unicode characters */
    check_single(layout, kbd_type, "opt_a", 0x00, kUCKeyActionDown, 0x08U, 0, 0x00E5);
    check_single(layout, kbd_type, "opt_s", 0x01, kUCKeyActionDown, 0x08U, 0, 0x00DF);
    check_single(layout, kbd_type, "opt_c", 0x08, kUCKeyActionDown, 0x08U, 0, 0x00E7);
    check_single(layout, kbd_type, "opt_p", 0x23, kUCKeyActionDown, 0x08U, 0, 0x03C0);
    check_single(layout, kbd_type, "opt_2", 0x13, kUCKeyActionDown, 0x08U, 0, 0x2122);
    check_single(layout, kbd_type, "opt_3", 0x14, kUCKeyActionDown, 0x08U, 0, 0x00A3);
    check_single(layout, kbd_type, "opt_minus", 0x1B, kUCKeyActionDown, 0x08U, 0, 0x2013);
    check_single(layout, kbd_type, "opt_space", 0x31, kUCKeyActionDown, 0x08U, 0, 0x00A0);
    check_single(layout, kbd_type, "opt_shift_a", 0x00, kUCKeyActionDown, 0x0AU, 0, 0x00C5);
    check_single(layout, kbd_type, "opt_shift_2", 0x13, kUCKeyActionDown, 0x0AU, 0, 0x20AC);
    check_single(layout, kbd_type, "opt_shift_minus", 0x1B, kUCKeyActionDown, 0x0AU, 0, 0x2014);
    check_single(layout, kbd_type, "opt_shift_e", 0x0E, kUCKeyActionDown, 0x0AU, 0, 0x00B4);
    check_single(layout, kbd_type, "opt_shift_k", 0x28, kUCKeyActionDown, 0x0AU, 0, 0xF8FF);

    /* 7. Dead-key composition, space, non-combining, NoDeadKeys, Display, truncation */
    check_dead_pair(layout, kbd_type, "dk_acute_e", 0x0E, 0x0E, 0x00U, 1, 0x00E9, 0);
    check_dead_pair(layout, kbd_type, "dk_acute_E", 0x0E, 0x0E, 0x02U, 1, 0x00C9, 0);
    check_dead_pair(layout, kbd_type, "dk_acute_a", 0x0E, 0x00, 0x00U, 1, 0x00E1, 0);
    check_dead_pair(layout, kbd_type, "dk_acute_space", 0x0E, 0x31, 0x00U, 1, 0x00B4, 0);
    check_dead_pair(layout, kbd_type, "dk_acute_s_noncomb", 0x0E, 0x01, 0x00U, 2, 0x00B4, 's');
    check_dead_pair(layout, kbd_type, "dk_tilde_n", 0x2D, 0x2D, 0x00U, 1, 0x00F1, 0);
    check_dead_pair(layout, kbd_type, "dk_tilde_N", 0x2D, 0x2D, 0x02U, 1, 0x00D1, 0);
    check_dead_pair(layout, kbd_type, "dk_tilde_space", 0x2D, 0x31, 0x00U, 1, 0x02DC, 0);
    check_dead_pair(layout, kbd_type, "dk_umlaut_u", 0x20, 0x20, 0x00U, 1, 0x00FC, 0);
    check_dead_pair(layout, kbd_type, "dk_umlaut_Y", 0x20, 0x10, 0x02U, 1, 0x0178, 0);
    check_dead_pair(layout, kbd_type, "dk_umlaut_space", 0x20, 0x31, 0x00U, 1, 0x00A8, 0);
    check_dead_pair(layout, kbd_type, "dk_grave_a", 0x32, 0x00, 0x00U, 1, 0x00E0, 0);
    check_dead_pair(layout, kbd_type, "dk_grave_space", 0x32, 0x31, 0x00U, 1, 0x0060, 0);
    check_dead_pair(layout, kbd_type, "dk_circ_e", 0x22, 0x0E, 0x00U, 1, 0x00EA, 0);
    check_dead_pair(layout, kbd_type, "dk_circ_space", 0x22, 0x31, 0x00U, 1, 0x02C6, 0);

    check_single(layout, kbd_type, "dk_nodead_acute", 0x0E, kUCKeyActionDown, 0x08U,
                 kUCKeyTranslateNoDeadKeysMask, 0x00B4);
    check_single(layout, kbd_type, "dk_nodead_tilde", 0x2D, kUCKeyActionDown, 0x08U,
                 kUCKeyTranslateNoDeadKeysMask, 0x02DC);
    check_single(layout, kbd_type, "dk_nodead_umlaut", 0x20, kUCKeyActionDown, 0x08U,
                 kUCKeyTranslateNoDeadKeysMask, 0x00A8);
    check_single(layout, kbd_type, "dk_nodead_circ", 0x22, kUCKeyActionDown, 0x08U,
                 kUCKeyTranslateNoDeadKeysMask, 0x02C6);
    check_single(layout, kbd_type, "dk_nodead_grave", 0x32, kUCKeyActionDown, 0x08U,
                 kUCKeyTranslateNoDeadKeysMask, 0x0060);

    dead = 0;
    len = 0;
    OSStatus st_disp =
        UCKeyTranslate(layout, 0x0E, kUCKeyActionDisplay, 0x08U, kbd_type, 0, &dead, 8, &len, buf);
    check_u16_seq("dk_display_acute", st_disp, len, buf, (dead & 0xFFFFU) != 0U ? 1 : 0, noErr, 1,
                  0x00B4, 0, 1);

    dead = 0;
    len = 0;
    (void)UCKeyTranslate(layout, 0x0E, kUCKeyActionDown, 0x08U, kbd_type, 0, &dead, 8, &len, buf);
    len = 0;
    OSStatus st_trunc =
        UCKeyTranslate(layout, 0x01, kUCKeyActionDown, 0x00U, kbd_type, 0, &dead, 1, &len, buf);
    check_u16_seq("trunc_1_of_2", st_trunc, len, buf, (dead & 0xFFFFU) != 0U ? 1 : 0,
                  kUCOutputBufferTooSmall, 1, 0x00B4, 0, 0);

    /* 8. Numpad (0x41..0x5C) */
    check_single(layout, kbd_type, "np_dot", 0x41, kUCKeyActionDown, 0x00U, 0, '.');
    check_single(layout, kbd_type, "np_mul", 0x43, kUCKeyActionDown, 0x00U, 0, '*');
    check_single(layout, kbd_type, "np_add", 0x45, kUCKeyActionDown, 0x00U, 0, '+');
    check_single(layout, kbd_type, "np_clear", 0x47, kUCKeyActionDown, 0x00U, 0, 0x001B);
    check_single(layout, kbd_type, "np_div", 0x4B, kUCKeyActionDown, 0x00U, 0, '/');
    check_single(layout, kbd_type, "np_enter", 0x4C, kUCKeyActionDown, 0x00U, 0, 0x0003);
    check_single(layout, kbd_type, "np_sub", 0x4E, kUCKeyActionDown, 0x00U, 0, '-');
    check_single(layout, kbd_type, "np_eq", 0x51, kUCKeyActionDown, 0x00U, 0, '=');
    check_single(layout, kbd_type, "np_0", 0x52, kUCKeyActionDown, 0x00U, 0, '0');
    check_single(layout, kbd_type, "np_9", 0x5C, kUCKeyActionDown, 0x00U, 0, '9');

    /* 9. Navigation, arrows, function keys (0x73..0x7E) */
    check_single(layout, kbd_type, "nav_home", 0x73, kUCKeyActionDown, 0x00U, 0, 0x0001);
    check_single(layout, kbd_type, "nav_pgup", 0x74, kUCKeyActionDown, 0x00U, 0, 0x000B);
    check_single(layout, kbd_type, "nav_fwddel", 0x75, kUCKeyActionDown, 0x00U, 0, 0x007F);
    check_single(layout, kbd_type, "nav_end", 0x77, kUCKeyActionDown, 0x00U, 0, 0x0004);
    check_single(layout, kbd_type, "nav_pgdn", 0x79, kUCKeyActionDown, 0x00U, 0, 0x000C);
    check_single(layout, kbd_type, "fn_f1", 0x7A, kUCKeyActionDown, 0x00U, 0, 0x0010);
    check_single(layout, kbd_type, "nav_left", 0x7B, kUCKeyActionDown, 0x00U, 0, 0x001C);
    check_single(layout, kbd_type, "nav_right", 0x7C, kUCKeyActionDown, 0x00U, 0, 0x001D);
    check_single(layout, kbd_type, "nav_down", 0x7D, kUCKeyActionDown, 0x00U, 0, 0x001F);
    check_single(layout, kbd_type, "nav_up", 0x7E, kUCKeyActionDown, 0x00U, 0, 0x001E);

    CFRelease(src);
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-UCKEYTRANSLATE-1-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
