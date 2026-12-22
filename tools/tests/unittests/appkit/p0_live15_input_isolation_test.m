/* SPDX-License-Identifier: MPL-2.0
 * Regression test for P0-LIVE-15 (QA-37), P1-LIVE-14 (QA-25 AppKit half),
 * and P0-LIVE-6 (AppKit input-shielding half):
 * - SkyLight Z-order occlusion, titlebar & menu-bar pointer gating
 * - Drag capture & Lock Screen shielding gating
 * - Keyboard focus & Cmd+Tab switcher gating (zero background Cmd+C bleed)
 * - NSPasteboard copy/write/read hardening & nil-argument safety
 */

#import <AppKit/NSEvent.h>
#import <AppKit/NSPasteboard.h>
#import <Foundation/Foundation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct AppKitSkyLightWinInfo {
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int32_t level;
    uint32_t onscreen;
    uint32_t minimized;
    uint32_t titled;
    uint64_t z_order;
} AppKitSkyLightWinInfo;

extern uint32_t _appkit_topmost_wid_at_point(double x, double y, double backingScale,
                                             const AppKitSkyLightWinInfo *wins, uint32_t count);
extern BOOL _appkit_should_deliver_pointer(double x, double y, double backingScale,
                                           BOOL shieldActive, BOOL processOwnsShield,
                                           uint32_t capturedWid, const AppKitSkyLightWinInfo *wins,
                                           uint32_t count, BOOL (^ownsWid)(uint32_t wid),
                                           uint32_t *outTargetWid);
extern BOOL _appkit_should_deliver_keyboard(BOOL shieldActive, BOOL processOwnsShield,
                                            BOOL switcherActive, uint32_t focusedWid,
                                            BOOL (^ownsWid)(uint32_t wid));
extern BOOL _appkit_hid_update_modifiers(uint8_t *modKeysDown, uint32_t usage, BOOL down,
                                         NSUInteger *outModFlags, unsigned short *outKeyCode);
extern void _appkit_hid_translate_key(uint32_t usage, NSUInteger modFlags,
                                      unsigned short *outKeyCode, uint8_t *outChar,
                                      uint8_t *outCharIg, BOOL *outHasChar, BOOL *outHasCharIg);
extern void _appkit_hid_translate_key_u16(uint32_t usage, NSUInteger modFlags,
                                          unsigned short *outKeyCode, unichar *outChar,
                                          unichar *outCharIg, BOOL *outHasChar, BOOL *outHasCharIg,
                                          NSUInteger *outEventModFlags);
extern BOOL _appkit_should_create_menubar_window(BOOL skyLightAvailable, BOOL hasMainMenu);

static int g_fails = 0;

static void check_cond(int cond, const char *name) {
    if (cond) {
        printf("PASS: %s\n", name);
    } else {
        fprintf(stderr, "FAIL: %s\n", name);
        g_fails++;
    }
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* Setup two overlapping windows:
     * Atlas (wid=10, lower z=5) at (100, 100, 600, 400), titled
     * System Settings (wid=20, higher z=12) at (200, 150, 500, 400), titled
     * Minimized window (wid=30, z=99) at (200, 150, 500, 400) -> must be ignored
     */
    AppKitSkyLightWinInfo wins[3] = {{.wid = 10,
                                      .x = 100,
                                      .y = 100,
                                      .w = 600,
                                      .h = 400,
                                      .level = 0,
                                      .onscreen = 1,
                                      .minimized = 0,
                                      .titled = 1,
                                      .z_order = 5},
                                     {.wid = 20,
                                      .x = 200,
                                      .y = 150,
                                      .w = 500,
                                      .h = 400,
                                      .level = 0,
                                      .onscreen = 1,
                                      .minimized = 0,
                                      .titled = 1,
                                      .z_order = 12},
                                     {.wid = 30,
                                      .x = 200,
                                      .y = 150,
                                      .w = 500,
                                      .h = 400,
                                      .level = 0,
                                      .onscreen = 1,
                                      .minimized = 1,
                                      .titled = 1,
                                      .z_order = 99}};

    BOOL (^atlasOwns)(uint32_t) = ^BOOL(uint32_t wid) {
        return wid == 10;
    };
    BOOL (^settingsOwns)(uint32_t) = ^BOOL(uint32_t wid) {
        return wid == 20;
    };
    BOOL (^lockOwns)(uint32_t) = ^BOOL(uint32_t wid) {
        return wid == 99;
    };

    /* 1. Z-order hit-testing & overlap isolation (P1-LIVE-14) */
    uint32_t top = _appkit_topmost_wid_at_point(300.0, 250.0, 1.0, wins, 3);
    check_cond(top == 20, "topmost_wid_at_overlap_is_higher_z_ignoring_minimized");

    uint32_t target = 0;
    BOOL atlasGetsOverlap =
        _appkit_should_deliver_pointer(300.0, 250.0, 1.0, NO, NO, 0, wins, 3, atlasOwns, &target);
    check_cond(!atlasGetsOverlap && target == 0, "atlas_underneath_does_not_receive_click_through");

    BOOL settingsGetsOverlap = _appkit_should_deliver_pointer(300.0, 250.0, 1.0, NO, NO, 0, wins, 3,
                                                              settingsOwns, &target);
    check_cond(settingsGetsOverlap && target == 20, "system_settings_topmost_receives_click");

    /* Exposed portion of Atlas (x=120, y=120) */
    BOOL atlasGetsExposed =
        _appkit_should_deliver_pointer(120.0, 120.0, 1.0, NO, NO, 0, wins, 3, atlasOwns, &target);
    check_cond(atlasGetsExposed && target == 10, "atlas_exposed_region_receives_click");

    /* Titlebar hit-test at 2x Retina (wid=20 content y=150, titlebar [98, 150)) */
    uint32_t topTitle2x = _appkit_topmost_wid_at_point(300.0, 110.0, 2.0, wins, 3);
    check_cond(topTitle2x == 20, "titled_window_titlebar_hit_at_2x_retina");

    /* 2. Menu bar exclusion (1x: y < 26, 2x: y < 52) */
    AppKitSkyLightWinInfo nearTop[1] = {{.wid = 10,
                                         .x = 0,
                                         .y = 0,
                                         .w = 800,
                                         .h = 600,
                                         .level = 0,
                                         .onscreen = 1,
                                         .minimized = 0,
                                         .titled = 0,
                                         .z_order = 1}};
    BOOL mb1x =
        _appkit_should_deliver_pointer(100.0, 20.0, 1.0, NO, NO, 0, nearTop, 1, atlasOwns, &target);
    check_cond(!mb1x, "menubar_click_1x_blocked_from_appkit_app");
    BOOL mb2x =
        _appkit_should_deliver_pointer(100.0, 48.0, 2.0, NO, NO, 0, nearTop, 1, atlasOwns, &target);
    check_cond(!mb2x, "menubar_click_2x_blocked_from_appkit_app");

    /* 3. Drag capture continues across bounds, but stops on Lock Screen */
    BOOL dragCont =
        _appkit_should_deliver_pointer(900.0, 700.0, 1.0, NO, NO, 10, wins, 3, atlasOwns, &target);
    check_cond(dragCont && target == 10, "drag_capture_continues_for_owner_window");
    BOOL dragShield =
        _appkit_should_deliver_pointer(900.0, 700.0, 1.0, YES, NO, 10, wins, 3, atlasOwns, &target);
    check_cond(!dragShield && target == 0, "lock_screen_shield_aborts_drag_capture");

    /* 4. Lock Screen shielding (P0-LIVE-6) */
    BOOL atlasDuringLock =
        _appkit_should_deliver_pointer(120.0, 120.0, 1.0, YES, NO, 0, wins, 3, atlasOwns, &target);
    check_cond(!atlasDuringLock, "lock_screen_blocks_pointer_to_background_app");

    AppKitSkyLightWinInfo lockWin[1] = {{.wid = 99,
                                         .x = 0,
                                         .y = 0,
                                         .w = 1280,
                                         .h = 800,
                                         .level = 2147483629,
                                         .onscreen = 1,
                                         .minimized = 0,
                                         .titled = 0,
                                         .z_order = 500}};
    BOOL lockOwnerClick = _appkit_should_deliver_pointer(400.0, 400.0, 1.0, YES, YES, 0, lockWin, 1,
                                                         lockOwns, &target);
    check_cond(lockOwnerClick && target == 99, "lock_screen_owner_receives_pointer");

    /* 5. Keyboard focus gating (P0-LIVE-15 background Cmd+C bleed & P0-LIVE-6) */
    BOOL atlasKeyWhenAlacrittyFocused = _appkit_should_deliver_keyboard(NO, NO, NO, 50, atlasOwns);
    check_cond(!atlasKeyWhenAlacrittyFocused, "background_app_drops_keys_when_alacritty_focused");

    BOOL atlasKeyWhenFocused = _appkit_should_deliver_keyboard(NO, NO, NO, 10, atlasOwns);
    check_cond(atlasKeyWhenFocused, "focused_app_receives_keys");

    BOOL atlasKeyWhenSwitcher = _appkit_should_deliver_keyboard(NO, NO, YES, 10, atlasOwns);
    check_cond(!atlasKeyWhenSwitcher, "cmd_tab_switcher_blocks_app_keys");

    BOOL atlasKeyDuringLock = _appkit_should_deliver_keyboard(YES, NO, NO, 10, atlasOwns);
    check_cond(!atlasKeyDuringLock, "lock_screen_blocks_keyboard_to_background_app");

    BOOL lockOwnerKey = _appkit_should_deliver_keyboard(YES, YES, NO, 99, lockOwns);
    check_cond(lockOwnerKey, "lock_screen_owner_receives_keyboard");

    /* 6. NSPasteboard hardening (Cmd+C copy/read/write & nil safety) */
    NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName];
    check_cond(pb != nil, "pasteboard_unique_created");
    [pb clearContents];
    check_cond(![pb setString:nil forType:NSPasteboardTypeString], "pasteboard_nil_string_guarded");
    check_cond(![pb setString:@"hello" forType:nil], "pasteboard_nil_type_guarded");
    BOOL wrote = [pb writeObjects:[NSArray arrayWithObject:@"P0-LIVE-15 clipboard test"]];
    check_cond(wrote, "pasteboard_write_objects_string");
    NSString *readBack = [pb stringForType:NSPasteboardTypeString];
    check_cond([readBack isEqualToString:@"P0-LIVE-15 clipboard test"],
               "pasteboard_read_back_matches");
    NSArray *types = [pb types];
    check_cond(types != nil && [types count] > 0, "pasteboard_types_non_empty");
    [pb releaseGlobally];

    /* 7. P1-LIVE-25 (QA-48): Ctrl modifier tracking & control-char translation */
    uint8_t modDown = 0;
    NSUInteger mods = 0;
    unsigned short modKC = 0;
    check_cond(_appkit_hid_update_modifiers(&modDown, 0xE0, YES, &mods, &modKC) &&
                   (mods & NSControlKeyMask) != 0 && modKC == 0x3B,
               "left_ctrl_sets_control_mask_and_kc_0x3b");
    check_cond(_appkit_hid_update_modifiers(&modDown, 0xE4, YES, &mods, &modKC) &&
                   (mods & NSControlKeyMask) != 0 && modKC == 0x3E,
               "right_ctrl_sets_control_mask_and_kc_0x3e");
    check_cond(_appkit_hid_update_modifiers(&modDown, 0xE0, NO, &mods, &modKC) &&
                   (mods & NSControlKeyMask) != 0,
               "releasing_left_ctrl_keeps_mask_while_right_ctrl_held");
    check_cond(_appkit_hid_update_modifiers(&modDown, 0xE4, NO, &mods, &modKC) &&
                   (mods & NSControlKeyMask) == 0,
               "releasing_both_ctrls_clears_control_mask");

    unsigned short kc = 0;
    uint8_t ch = 0, chIg = 0;
    BOOL hasCh = NO, hasChIg = NO;

    /* Ctrl+C (HID 0x06) -> 0x03, charactersIgnoringModifiers='c' */
    _appkit_hid_translate_key(0x06, NSControlKeyMask, &kc, &ch, &chIg, &hasCh, &hasChIg);
    check_cond(hasCh && ch == 0x03 && hasChIg && chIg == 'c' && kc == 0x08,
               "ctrl_c_translates_to_0x03_preserving_c");

    /* Ctrl+L (HID 0x0F) -> 0x0C, charactersIgnoringModifiers='l' */
    _appkit_hid_translate_key(0x0F, NSControlKeyMask, &kc, &ch, &chIg, &hasCh, &hasChIg);
    check_cond(hasCh && ch == 0x0C && hasChIg && chIg == 'l' && kc == 0x25,
               "ctrl_l_translates_to_0x0c_preserving_l");

    /* Ctrl+D (HID 0x07) -> 0x04, charactersIgnoringModifiers='d' */
    _appkit_hid_translate_key(0x07, NSControlKeyMask, &kc, &ch, &chIg, &hasCh, &hasChIg);
    check_cond(hasCh && ch == 0x04 && hasChIg && chIg == 'd' && kc == 0x02,
               "ctrl_d_translates_to_0x04_preserving_d");

    /* Ctrl+Z (HID 0x1D) -> 0x1A, charactersIgnoringModifiers='z' */
    _appkit_hid_translate_key(0x1D, NSControlKeyMask, &kc, &ch, &chIg, &hasCh, &hasChIg);
    check_cond(hasCh && ch == 0x1A && hasChIg && chIg == 'z' && kc == 0x06,
               "ctrl_z_translates_to_0x1a_preserving_z");

    /* Ctrl+[ (HID 0x2F) -> 0x1B, charactersIgnoringModifiers='[' */
    _appkit_hid_translate_key(0x2F, NSControlKeyMask, &kc, &ch, &chIg, &hasCh, &hasChIg);
    check_cond(hasCh && ch == 0x1B && hasChIg && chIg == '[', "ctrl_lbracket_translates_to_0x1b");

    /* Ctrl+Shift+2 (@, HID 0x1F) -> 0x00, hasCh=YES */
    _appkit_hid_translate_key(0x1F, NSControlKeyMask | NSShiftKeyMask, &kc, &ch, &chIg, &hasCh,
                              &hasChIg);
    check_cond(hasCh && ch == 0x00 && hasChIg && chIg == '2', "ctrl_at_translates_to_nul_0x00");

    /* Cmd+C (NSCommandKeyMask) must NOT be control-translated */
    _appkit_hid_translate_key(0x06, NSCommandKeyMask | NSControlKeyMask, &kc, &ch, &chIg, &hasCh,
                              &hasChIg);
    check_cond(hasCh && ch == 'c' && hasChIg && chIg == 'c',
               "cmd_ctrl_c_does_not_control_translate");

    /* NSEvent roundtrip with Ctrl+C (0x03) and NSControlKeyMask */
    uint8_t ctrlC = 0x03;
    NSString *ctrlCStr = [[[NSString alloc] initWithBytes:&ctrlC
                                                   length:1
                                                 encoding:NSUTF8StringEncoding] autorelease];
    NSEvent *ctrlCEv = [NSEvent keyEventWithType:NSKeyDown
                                        location:NSZeroPoint
                                   modifierFlags:NSControlKeyMask
                                          window:nil
                                      characters:ctrlCStr
                     charactersIgnoringModifiers:@"c"
                                       isARepeat:NO
                                         keyCode:0x08];
    check_cond(ctrlCEv != nil && ([ctrlCEv modifierFlags] & NSControlKeyMask) != 0 &&
                   [[ctrlCEv characters] length] == 1 &&
                   [[ctrlCEv characters] characterAtIndex:0] == 0x03 &&
                   [[ctrlCEv charactersIgnoringModifiers] isEqualToString:@"c"],
               "nsevent_ctrl_c_roundtrip_preserves_flag_and_chars");

    /* 8. APP-ALACRITTY-1: Nav, arrow & F1-F12 UTF-16 HID translation */
    struct {
        const char *name;
        uint32_t usage;
        NSUInteger inMods;
        unsigned short wantKC;
        unichar wantCh;
        NSUInteger wantMods;
    } navCases[] = {
        {"pageup", 0x4B, 0, 0x74, NSPageUpFunctionKey, NSFunctionKeyMask},
        {"shift_pageup", 0x4B, NSShiftKeyMask, 0x74, NSPageUpFunctionKey,
         NSShiftKeyMask | NSFunctionKeyMask},
        {"pagedown", 0x4E, 0, 0x79, NSPageDownFunctionKey, NSFunctionKeyMask},
        {"shift_pagedown", 0x4E, NSShiftKeyMask, 0x79, NSPageDownFunctionKey,
         NSShiftKeyMask | NSFunctionKeyMask},
        {"home", 0x4A, 0, 0x73, NSHomeFunctionKey, NSFunctionKeyMask},
        {"end", 0x4D, 0, 0x77, NSEndFunctionKey, NSFunctionKeyMask},
        {"forward_delete", 0x4C, 0, 0x75, NSDeleteFunctionKey, NSFunctionKeyMask},
        {"help_insert", 0x49, 0, 0x72, NSHelpFunctionKey, NSFunctionKeyMask},
        {"right_arrow", 0x4F, 0, 0x7C, NSRightArrowFunctionKey,
         NSFunctionKeyMask | NSNumericPadKeyMask},
        {"left_arrow", 0x50, 0, 0x7B, NSLeftArrowFunctionKey,
         NSFunctionKeyMask | NSNumericPadKeyMask},
        {"down_arrow", 0x51, 0, 0x7D, NSDownArrowFunctionKey,
         NSFunctionKeyMask | NSNumericPadKeyMask},
        {"up_arrow", 0x52, 0, 0x7E, NSUpArrowFunctionKey, NSFunctionKeyMask | NSNumericPadKeyMask},
        {"f1", 0x3A, 0, 0x7A, NSF1FunctionKey, NSFunctionKeyMask},
        {"f2", 0x3B, 0, 0x78, NSF2FunctionKey, NSFunctionKeyMask},
        {"f3", 0x3C, 0, 0x63, NSF3FunctionKey, NSFunctionKeyMask},
        {"f4", 0x3D, 0, 0x76, NSF4FunctionKey, NSFunctionKeyMask},
        {"f5", 0x3E, 0, 0x60, NSF5FunctionKey, NSFunctionKeyMask},
        {"f6", 0x3F, 0, 0x61, NSF6FunctionKey, NSFunctionKeyMask},
        {"f7", 0x40, 0, 0x62, NSF7FunctionKey, NSFunctionKeyMask},
        {"f8", 0x41, 0, 0x64, NSF8FunctionKey, NSFunctionKeyMask},
        {"f9", 0x42, 0, 0x65, NSF9FunctionKey, NSFunctionKeyMask},
        {"f10", 0x43, 0, 0x6D, NSF10FunctionKey, NSFunctionKeyMask},
        {"f11", 0x44, 0, 0x67, NSF11FunctionKey, NSFunctionKeyMask},
        {"f12", 0x45, 0, 0x6F, NSF12FunctionKey, NSFunctionKeyMask},
    };
    for (size_t i = 0; i < sizeof(navCases) / sizeof(navCases[0]); i++) {
        unsigned short uKC = 0;
        unichar uCh = 0, uChIg = 0;
        BOOL uHas = NO, uHasIg = NO;
        NSUInteger uMods = 0;
        _appkit_hid_translate_key_u16(navCases[i].usage, navCases[i].inMods, &uKC, &uCh, &uChIg,
                                      &uHas, &uHasIg, &uMods);
        char label[96];
        snprintf(label, sizeof(label), "hid_u16_%s", navCases[i].name);
        check_cond(uKC == navCases[i].wantKC && uHas && uHasIg && uCh == navCases[i].wantCh &&
                       uChIg == navCases[i].wantCh && uMods == navCases[i].wantMods,
                   label);
    }

    /* NSEvent UTF-16 roundtrip for Shift+PageUp */
    unichar pgUpCh = NSPageUpFunctionKey;
    NSString *pgUpStr = [NSString stringWithCharacters:&pgUpCh length:1];
    NSEvent *pgUpEv = [NSEvent keyEventWithType:NSKeyDown
                                       location:NSZeroPoint
                                  modifierFlags:(NSShiftKeyMask | NSFunctionKeyMask)
                                         window:nil
                                     characters:pgUpStr
                    charactersIgnoringModifiers:pgUpStr
                                      isARepeat:NO
                                        keyCode:0x74];
    check_cond(pgUpEv != nil && [pgUpEv keyCode] == 0x74 &&
                   ([pgUpEv modifierFlags] & (NSShiftKeyMask | NSFunctionKeyMask)) ==
                       (NSShiftKeyMask | NSFunctionKeyMask) &&
                   [[pgUpEv characters] length] == 1 &&
                   [[pgUpEv characters] characterAtIndex:0] == NSPageUpFunctionKey &&
                   [[pgUpEv charactersIgnoringModifiers] length] == 1 &&
                   [[pgUpEv charactersIgnoringModifiers] characterAtIndex:0] == NSPageUpFunctionKey,
               "nsevent_shift_pageup_u16_roundtrip");

    /* 9. P1-LIVE-7 (QA-17 AppKit half): suppress duplicate AppKit menu bar under SkyLight */
    check_cond(!_appkit_should_create_menubar_window(YES, YES),
               "menubar_window_suppressed_when_skylight_active");
    check_cond(_appkit_should_create_menubar_window(NO, YES),
               "menubar_window_allowed_without_skylight");
    check_cond(!_appkit_should_create_menubar_window(NO, NO),
               "menubar_window_skipped_without_main_menu");

    [pool release];
    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
