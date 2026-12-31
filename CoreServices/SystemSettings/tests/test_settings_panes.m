/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit tests for System Settings pane helpers (Issue #508).
 */

#import <Foundation/Foundation.h>
#import <stdio.h>
#import <string.h>

#import "../SSBackend.h"

static int g_checks = 0;
static int g_failures = 0;

static void check_bool(const char *name, BOOL cond) {
    g_checks++;
    if (!cond) {
        g_failures++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static void check_eq_str(const char *name, NSString *got, NSString *want) {
    g_checks++;
    if (!got || ![got isEqualToString:want]) {
        g_failures++;
        fprintf(stderr, "FAIL: %s (got='%s', want='%s')\n", name, got ? [got UTF8String] : "(null)",
                want ? [want UTF8String] : "(null)");
    }
}

static void check_eq_int(const char *name, NSInteger got, NSInteger want) {
    g_checks++;
    if (got != want) {
        g_failures++;
        fprintf(stderr, "FAIL: %s (got=%ld, want=%ld)\n", name, (long)got, (long)want);
    }
}

int main(void) {
    @autoreleasepool {
        /* Dock tile size clamping */
        check_eq_int("dock clamp low", [SSBackend clampDockTileSize:12], 32);
        check_eq_int("dock clamp min", [SSBackend clampDockTileSize:32], 32);
        check_eq_int("dock clamp mid", [SSBackend clampDockTileSize:48], 48);
        check_eq_int("dock clamp max", [SSBackend clampDockTileSize:72], 72);
        check_eq_int("dock clamp high", [SSBackend clampDockTileSize:128], 72);

        /* Dock orientation normalization */
        check_eq_str("orient nil", [SSBackend normalizeDockOrientation:nil], @"bottom");
        check_eq_str("orient empty", [SSBackend normalizeDockOrientation:@""], @"bottom");
        check_eq_str("orient left", [SSBackend normalizeDockOrientation:@"LEFT"], @"left");
        check_eq_str("orient right", [SSBackend normalizeDockOrientation:@"Right"], @"right");
        check_eq_str("orient bottom", [SSBackend normalizeDockOrientation:@"bottom"], @"bottom");
        check_eq_str("orient unknown", [SSBackend normalizeDockOrientation:@"top"], @"bottom");

        /* Dock plist persistence round-trip (preserving unrelated keys) */
        const char *tmpDock = "/tmp/test_ss_dock.plist";
        unlink(tmpDock);
        setenv("EDEN_DOCK_PLIST", tmpDock, 1);
        NSDictionary *seed = @{@"persistent-apps" : @[ @"/Applications/Atlas.app" ]};
        [seed writeToFile:[NSString stringWithUTF8String:tmpDock] atomically:YES];
        SSBackend *be = [SSBackend sharedBackend];
        check_bool("dock setTileSize", [be setDockTileSize:64]);
        check_eq_int("dock readTileSize", [be dockTileSize], 64);
        check_bool("dock setOrientation left", [be setDockOrientation:@"left"]);
        check_eq_str("dock readOrientation left", [be dockOrientation], @"left");
        check_bool("dock setAutoHide", [be setDockAutoHideEnabled:YES]);
        check_bool("dock readAutoHide", [be isDockAutoHideEnabled]);
        check_bool("dock setMag false", [be setDockMagnificationEnabled:NO]);
        check_bool("dock readMag false", ![be isDockMagnificationEnabled]);
        NSDictionary *reloaded =
            [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:tmpDock]];
        check_bool("dock preserves persistent-apps",
                   [reloaded[@"persistent-apps"] isEqualToArray:@[ @"/Applications/Atlas.app" ]]);
        unlink(tmpDock);
        unsetenv("EDEN_DOCK_PLIST");

        /* Clock sample formatting (2026-01-03 14:05:09 UTC -> Sat) */
        NSDate *fixed = [NSDate dateWithTimeIntervalSince1970:1767449109];
        NSTimeZone *utc = [NSTimeZone timeZoneWithName:@"UTC"];
        check_eq_str("clock 12h day",
                     [SSBackend formatClockSampleFor24Hour:NO
                                               showSeconds:NO
                                             showDayOfWeek:YES
                                                      date:fixed
                                                  timeZone:utc],
                     @"Sat 2:05 PM");
        check_eq_str("clock 24h sec day",
                     [SSBackend formatClockSampleFor24Hour:YES
                                               showSeconds:YES
                                             showDayOfWeek:YES
                                                      date:fixed
                                                  timeZone:utc],
                     @"Sat 14:05:09");
        check_eq_str("clock 24h no day",
                     [SSBackend formatClockSampleFor24Hour:YES
                                               showSeconds:NO
                                             showDayOfWeek:NO
                                                      date:fixed
                                                  timeZone:utc],
                     @"14:05");
        check_eq_str("clock 12h sec no day",
                     [SSBackend formatClockSampleFor24Hour:NO
                                               showSeconds:YES
                                             showDayOfWeek:NO
                                                      date:fixed
                                                  timeZone:utc],
                     @"2:05:09 PM");

        printf("test_settings_panes: %d checks, %d failures\n", g_checks, g_failures);
    }
    return g_failures == 0 ? 0 : 1;
}
