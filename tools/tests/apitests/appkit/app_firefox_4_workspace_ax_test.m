/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_firefox_4_workspace_ax_test.m
 *
 * Host macOS + EdenOS differential parity test for APP-FIREFOX-4:
 *   Verifies NSWorkspace accessibility display preference properties,
 *   VoiceOver / Switch Control getters, KVC access, and
 *   NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification.
 */

#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS (%ld)\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check_eq_int("t1_sharedWorkspace_nonnil", ws != nil ? 1 : 0, 1);

        /* 1. Notification constant */
        NSString *notifName = NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification;
        check_eq_int("t1_notif_nonnil", notifName != nil ? 1 : 0, 1);
        check_eq_int(
            "t1_notif_value",
            [notifName
                isEqualToString:@"NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification"]
                ? 1
                : 0,
            1);

        /* 2. Selector presence on NSWorkspace */
        check_eq_int(
            "t2_sel_diffWithoutColor",
            [ws respondsToSelector:@selector(accessibilityDisplayShouldDifferentiateWithoutColor)]
                ? 1
                : 0,
            1);
        check_eq_int(
            "t2_sel_increaseContrast",
            [ws respondsToSelector:@selector(accessibilityDisplayShouldIncreaseContrast)] ? 1 : 0,
            1);
        check_eq_int(
            "t2_sel_reduceTransparency",
            [ws respondsToSelector:@selector(accessibilityDisplayShouldReduceTransparency)] ? 1 : 0,
            1);
        check_eq_int(
            "t2_sel_invertColors",
            [ws respondsToSelector:@selector(accessibilityDisplayShouldInvertColors)] ? 1 : 0, 1);
        check_eq_int(
            "t2_sel_reduceMotion",
            [ws respondsToSelector:@selector(accessibilityDisplayShouldReduceMotion)] ? 1 : 0, 1);
        check_eq_int("t2_sel_voiceOverEnabled",
                     [ws respondsToSelector:@selector(isVoiceOverEnabled)] ? 1 : 0, 1);
        check_eq_int("t2_sel_switchControlEnabled",
                     [ws respondsToSelector:@selector(isSwitchControlEnabled)] ? 1 : 0, 1);

        /* 3. Direct property invocation (must not throw and returns valid BOOL) */
        BOOL bDiff = ws.accessibilityDisplayShouldDifferentiateWithoutColor;
        BOOL bContrast = ws.accessibilityDisplayShouldIncreaseContrast;
        BOOL bTrans = ws.accessibilityDisplayShouldReduceTransparency;
        BOOL bInvert = ws.accessibilityDisplayShouldInvertColors;
        BOOL bMotion = ws.accessibilityDisplayShouldReduceMotion;
        BOOL bVO = ws.voiceOverEnabled;
        BOOL bSC = ws.switchControlEnabled;

        check_eq_int("t3_val_diffWithoutColor_bool", (bDiff == NO || bDiff == YES) ? 1 : 0, 1);
        check_eq_int("t3_val_increaseContrast_bool", (bContrast == NO || bContrast == YES) ? 1 : 0,
                     1);
        check_eq_int("t3_val_reduceTransparency_bool", (bTrans == NO || bTrans == YES) ? 1 : 0, 1);
        check_eq_int("t3_val_invertColors_bool", (bInvert == NO || bInvert == YES) ? 1 : 0, 1);
        check_eq_int("t3_val_reduceMotion_bool", (bMotion == NO || bMotion == YES) ? 1 : 0, 1);
        check_eq_int("t3_val_voiceOver_bool", (bVO == NO || bVO == YES) ? 1 : 0, 1);
        check_eq_int("t3_val_switchControl_bool", (bSC == NO || bSC == YES) ? 1 : 0, 1);

        /* 4. KVC valueForKey: matches direct property getters */
        id kDiff = [ws valueForKey:@"accessibilityDisplayShouldDifferentiateWithoutColor"];
        id kContrast = [ws valueForKey:@"accessibilityDisplayShouldIncreaseContrast"];
        id kTrans = [ws valueForKey:@"accessibilityDisplayShouldReduceTransparency"];
        id kInvert = [ws valueForKey:@"accessibilityDisplayShouldInvertColors"];
        id kMotion = [ws valueForKey:@"accessibilityDisplayShouldReduceMotion"];
        id kVO = [ws valueForKey:@"voiceOverEnabled"];
        id kSC = [ws valueForKey:@"switchControlEnabled"];

        check_eq_int("t4_kvc_diffWithoutColor",
                     ([kDiff isKindOfClass:[NSNumber class]] && [kDiff boolValue] == bDiff) ? 1 : 0,
                     1);
        check_eq_int(
            "t4_kvc_increaseContrast",
            ([kContrast isKindOfClass:[NSNumber class]] && [kContrast boolValue] == bContrast) ? 1
                                                                                               : 0,
            1);
        check_eq_int(
            "t4_kvc_reduceTransparency",
            ([kTrans isKindOfClass:[NSNumber class]] && [kTrans boolValue] == bTrans) ? 1 : 0, 1);
        check_eq_int(
            "t4_kvc_invertColors",
            ([kInvert isKindOfClass:[NSNumber class]] && [kInvert boolValue] == bInvert) ? 1 : 0,
            1);
        check_eq_int(
            "t4_kvc_reduceMotion",
            ([kMotion isKindOfClass:[NSNumber class]] && [kMotion boolValue] == bMotion) ? 1 : 0,
            1);
        check_eq_int("t4_kvc_voiceOverEnabled",
                     ([kVO isKindOfClass:[NSNumber class]] && [kVO boolValue] == bVO) ? 1 : 0, 1);
        check_eq_int("t4_kvc_switchControlEnabled",
                     ([kSC isKindOfClass:[NSNumber class]] && [kSC boolValue] == bSC) ? 1 : 0, 1);

        /* 5. NotificationCenter registration & delivery */
        __block int received = 0;
        NSNotificationCenter *wnc = [ws notificationCenter];
        check_eq_int("t5_workspace_nc_nonnil", wnc != nil ? 1 : 0, 1);
        id token =
            [wnc addObserverForName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                             object:ws
                              queue:nil
                         usingBlock:^(NSNotification *note) {
                             (void)note;
                             received++;
                         }];
        [wnc postNotificationName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                           object:ws];
        [wnc removeObserver:token];
        check_eq_int("t5_notif_delivered", received, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-FIREFOX-4-PROBE-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
