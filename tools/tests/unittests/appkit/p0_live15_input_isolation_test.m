/* SPDX-License-Identifier: MPL-2.0
 * Regression test for P0-LIVE-15 (QA-37), P1-LIVE-14 (QA-25 AppKit half),
 * and P0-LIVE-6 (AppKit input-shielding half):
 * - SkyLight Z-order occlusion, titlebar & menu-bar pointer gating
 * - Drag capture & Lock Screen shielding gating
 * - Keyboard focus & Cmd+Tab switcher gating (zero background Cmd+C bleed)
 * - NSPasteboard copy/write/read hardening & nil-argument safety
 */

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

    [pool release];
    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
