/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * nswindow_usertabbingpref_test.m — APPKIT-NSWINDOW-USERTABBING differential unit test
 * Found by ticket APP-COTEDITOR-3.
 *
 * Verifies macOS parity for:
 *   1. +[NSWindow userTabbingPreference] (and subclass inheritance)
 *   2. +[NSWindow setUserTabbingPreference:] round-trips
 *   3. +[NSWindow allowsAutomaticWindowTabbing] / setAllowsAutomaticWindowTabbing:
 *   4. AppleWindowTabbingMode NSUserDefaults initialization (--mode-only)
 *   5. -[NSDocumentController autosavingDelay] / setAutosavingDelay:
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

@interface NSWindow (EdenUserTabbingSetter)
+ (void)setUserTabbingPreference:(NSWindowUserTabbingPreference)pref;
@end

@interface EdenTestDocumentWindow : NSWindow
@end

@implementation EdenTestDocumentWindow
@end

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: %ld\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: %ld (expected %ld) FAIL\n", name, got, expected);
    }
}

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(int argc, const char **argv) {
    @autoreleasepool {
        /* Mode-only sub-invocation for testing -AppleWindowTabbingMode arg parsing. */
        const char *mode_label = NULL;
        for (int i = 1; i + 1 < argc; i++) {
            if (strcmp(argv[i], "--mode-label") == 0) {
                mode_label = argv[i + 1];
                break;
            }
        }
        if (mode_label != NULL) {
            if (![NSWindow respondsToSelector:@selector(userTabbingPreference)]) {
                printf("CHECK mode_%s: MISSING_SELECTOR FAIL\n", mode_label);
                return 1;
            }
            NSInteger pref = (NSInteger)[NSWindow userTabbingPreference];
            printf("CHECK mode_%s: %ld\n", mode_label, (long)pref);
            return 0;
        }

        /* 1. Enum constant values match macOS AppKit SDK. */
        check_eq_int("enum_manual", (long)NSWindowUserTabbingPreferenceManual, 0);
        check_eq_int("enum_always", (long)NSWindowUserTabbingPreferenceAlways, 1);
        check_eq_int("enum_in_fullscreen", (long)NSWindowUserTabbingPreferenceInFullScreen, 2);

        /* 2. Selector presence on NSWindow and subclass (CotEditor.DocumentWindow pattern). */
        BOOL hasGetter = [NSWindow respondsToSelector:@selector(userTabbingPreference)];
        BOOL hasSetter = [NSWindow respondsToSelector:@selector(setUserTabbingPreference:)];
        BOOL subHasGetter =
            [EdenTestDocumentWindow respondsToSelector:@selector(userTabbingPreference)];
        BOOL hasAllowsAuto = [NSWindow respondsToSelector:@selector(allowsAutomaticWindowTabbing)];
        BOOL hasSetAllowsAuto =
            [NSWindow respondsToSelector:@selector(setAllowsAutomaticWindowTabbing:)];

        check_bool("responds_userTabbingPreference", hasGetter);
        check_bool("responds_setUserTabbingPreference", hasSetter);
        check_bool("subclass_responds_userTabbingPreference", subHasGetter);
        check_bool("responds_allowsAutomaticWindowTabbing", hasAllowsAuto);
        check_bool("responds_setAllowsAutomaticWindowTabbing", hasSetAllowsAuto);

        /* 3. Default value & subclass dispatch. */
        if (hasGetter) {
            NSInteger defPref = (NSInteger)[NSWindow userTabbingPreference];
            check_eq_int("default_userTabbingPreference", (long)defPref, 2);

            NSInteger subPref = -1;
            BOOL subThrew = NO;
            @try {
                subPref = (NSInteger)[EdenTestDocumentWindow userTabbingPreference];
            } @catch (NSException *ex) {
                (void)ex;
                subThrew = YES;
            }
            check_bool("subclass_call_no_exception", !subThrew);
            check_eq_int("subclass_userTabbingPreference", (long)subPref, 2);
        } else {
            check_bool("default_userTabbingPreference", 0);
            check_bool("subclass_call_no_exception", 0);
            check_bool("subclass_userTabbingPreference", 0);
        }

        /* 4. Setter round-trips for all three enum values. */
        if (hasGetter && hasSetter) {
            NSWindowUserTabbingPreference orig = [NSWindow userTabbingPreference];
            [NSWindow setUserTabbingPreference:NSWindowUserTabbingPreferenceManual];
            check_eq_int("set_manual_roundtrip", (long)[NSWindow userTabbingPreference], 0);
            [NSWindow setUserTabbingPreference:NSWindowUserTabbingPreferenceAlways];
            check_eq_int("set_always_roundtrip", (long)[NSWindow userTabbingPreference], 1);
            [NSWindow setUserTabbingPreference:NSWindowUserTabbingPreferenceInFullScreen];
            check_eq_int("set_fullscreen_roundtrip", (long)[NSWindow userTabbingPreference], 2);
            [NSWindow setUserTabbingPreference:orig];
        } else {
            check_bool("set_manual_roundtrip", 0);
            check_bool("set_always_roundtrip", 0);
            check_bool("set_fullscreen_roundtrip", 0);
        }

        /* 5. allowsAutomaticWindowTabbing default YES and toggle. */
        if (hasAllowsAuto && hasSetAllowsAuto) {
            BOOL origAuto = [NSWindow allowsAutomaticWindowTabbing];
            check_eq_int("default_allowsAutomaticWindowTabbing", origAuto ? 1 : 0, 1);
            [NSWindow setAllowsAutomaticWindowTabbing:NO];
            check_eq_int("set_allowsAuto_NO", [NSWindow allowsAutomaticWindowTabbing] ? 1 : 0, 0);
            [NSWindow setAllowsAutomaticWindowTabbing:YES];
            check_eq_int("set_allowsAuto_YES", [NSWindow allowsAutomaticWindowTabbing] ? 1 : 0, 1);
            [NSWindow setAllowsAutomaticWindowTabbing:origAuto];
        } else {
            check_bool("default_allowsAutomaticWindowTabbing", 0);
            check_bool("set_allowsAuto_NO", 0);
            check_bool("set_allowsAuto_YES", 0);
        }

        /* 6. NSDocumentController autosavingDelay getter/setter parity. */
        NSDocumentController *dc = [[NSDocumentController alloc] init];
        check_bool("dc_alloc_ok", dc != nil);
        if (dc != nil) {
            check_bool("dc_default_autosavingDelay_zero", fabs([dc autosavingDelay] - 0.0) < 1e-6);
            [dc setAutosavingDelay:30.0];
            check_bool("dc_set_autosavingDelay_30", fabs([dc autosavingDelay] - 30.0) < 1e-6);
            [dc setAutosavingDelay:0.0];
            check_bool("dc_set_autosavingDelay_0", fabs([dc autosavingDelay] - 0.0) < 1e-6);
            [dc setAutosavingDelay:-5.0];
            check_bool("dc_set_autosavingDelay_neg5", fabs([dc autosavingDelay] - (-5.0)) < 1e-6);
            [dc setAutosavingDelay:0.0];
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSWINDOW-USERTABBING-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
