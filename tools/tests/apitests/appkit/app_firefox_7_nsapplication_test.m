/* SPDX-License-Identifier: MPL-2.0 */
/* app_firefox_7_nsapplication_test.m
 *
 * Differential parity probe for APP-FIREFOX-7:
 * Verifies NSApplication keyboard-access and UI-configuration APIs queried by
 * Firefox 162.0.1 / Gecko startup:
 *   - isFullKeyboardAccessEnabled (direct, KVC, and under KVO-notifying subclass)
 *   - occlusionState & NSApplicationDidChangeOcclusionStateNotification
 *   - userInterfaceLayoutDirection
 *   - presentationOptions / setPresentationOptions: / currentSystemPresentationOptions
 *   - activationPolicy / setActivationPolicy:
 *   - effectiveAppearance, isRunning, isHidden, isActive
 *   - isRegisteredForRemoteNotifications / registerForRemoteNotifications / unregisterForRemoteNotifications
 *
 * Compiles cleanly against stock MacOSX.sdk (host oracle) and runs on EdenOS arm64.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gChecks = 0;
static int gFails = 0;

static void check_bool(const char *name, BOOL got, BOOL expected) {
    gChecks++;
    int g = got ? 1 : 0;
    int e = expected ? 1 : 0;
    printf("CHECK %s: %d\n", name, g);
    if (g != e) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", name, g, e);
        gFails++;
    }
}

static void check_long(const char *name, long got, long expected) {
    gChecks++;
    printf("CHECK %s: %ld\n", name, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", name, got, expected);
        gFails++;
    }
}

static void check_ulong(const char *name, unsigned long got, unsigned long expected) {
    gChecks++;
    printf("CHECK %s: %lu\n", name, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%lu expected=%lu\n", name, got, expected);
        gFails++;
    }
}

@interface AppFirefox7KVOObserver : NSObject
@end

@implementation AppFirefox7KVOObserver
- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context {
    (void)keyPath;
    (void)object;
    (void)change;
    (void)context;
}
@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        check_bool("shared_app_nonnil", app != nil, YES);

        /* 1. Selector availability on class and instance */
        check_bool(
            "cls_resp_full_kbd",
            [NSApplication instancesRespondToSelector:@selector(isFullKeyboardAccessEnabled)], YES);
        check_bool("inst_resp_full_kbd",
                   [app respondsToSelector:@selector(isFullKeyboardAccessEnabled)], YES);
        check_bool("inst_resp_occlusion", [app respondsToSelector:@selector(occlusionState)], YES);
        check_bool("inst_resp_layout_dir",
                   [app respondsToSelector:@selector(userInterfaceLayoutDirection)], YES);
        check_bool("inst_resp_pres_opts", [app respondsToSelector:@selector(presentationOptions)],
                   YES);
        check_bool("inst_resp_set_pres_opts",
                   [app respondsToSelector:@selector(setPresentationOptions:)], YES);
        check_bool("inst_resp_cur_sys_pres_opts",
                   [app respondsToSelector:@selector(currentSystemPresentationOptions)], YES);
        check_bool("inst_resp_act_policy", [app respondsToSelector:@selector(activationPolicy)],
                   YES);
        check_bool("inst_resp_set_act_policy",
                   [app respondsToSelector:@selector(setActivationPolicy:)], YES);
        check_bool("inst_resp_eff_appearance",
                   [app respondsToSelector:@selector(effectiveAppearance)], YES);
        check_bool("inst_resp_remote_notif_get",
                   [app respondsToSelector:@selector(isRegisteredForRemoteNotifications)], YES);
        check_bool("inst_resp_remote_notif_reg",
                   [app respondsToSelector:@selector(registerForRemoteNotifications)], YES);
        check_bool("inst_resp_remote_notif_unreg",
                   [app respondsToSelector:@selector(unregisterForRemoteNotifications)], YES);

        /* 2. isFullKeyboardAccessEnabled default, KVC, and KVO-subclassed dispatch */
        BOOL fka = NO;
        BOOL fkaThrew = NO;
        @try {
            fka = [app isFullKeyboardAccessEnabled];
        } @catch (NSException *ex) {
            (void)ex;
            fkaThrew = YES;
        }
        check_bool("full_kbd_no_throw", !fkaThrew, YES);
        check_bool("full_kbd_default_false", fka, NO);

        id kvcVal = nil;
        BOOL kvcThrew = NO;
        @try {
            kvcVal = [app valueForKey:@"fullKeyboardAccessEnabled"];
        } @catch (NSException *ex) {
            (void)ex;
            kvcThrew = YES;
        }
        check_bool("full_kbd_kvc_no_throw", !kvcThrew, YES);
        check_bool("full_kbd_kvc_is_number", [kvcVal isKindOfClass:[NSNumber class]], YES);
        check_bool("full_kbd_kvc_matches", [kvcVal boolValue] == fka, YES);

        /* Mirror Firefox's KVONotifying_GeckoNSApplication dynamic KVO subclass */
        AppFirefox7KVOObserver *obs = [[AppFirefox7KVOObserver alloc] init];
        BOOL kvoFka = NO;
        BOOL kvoThrew = NO;
        @try {
            [app addObserver:obs forKeyPath:@"effectiveAppearance" options:0 context:NULL];
            kvoFka = [app isFullKeyboardAccessEnabled];
            [app removeObserver:obs forKeyPath:@"effectiveAppearance"];
        } @catch (NSException *ex) {
            (void)ex;
            kvoThrew = YES;
        }
        check_bool("full_kbd_kvo_no_throw", !kvoThrew, YES);
        check_bool("full_kbd_kvo_matches", kvoFka == fka, YES);

        /* 3. Occlusion state & notification constant */
        check_bool("occlusion_notif_nonnil",
                   NSApplicationDidChangeOcclusionStateNotification != nil, YES);
        check_bool("occlusion_notif_value",
                   [NSApplicationDidChangeOcclusionStateNotification
                       isEqualToString:@"NSApplicationDidChangeOcclusionStateNotification"],
                   YES);
        check_ulong("occlusion_visible_const", (unsigned long)NSApplicationOcclusionStateVisible,
                    2UL);
        NSApplicationOcclusionState occ = [app occlusionState];
        check_ulong("occlusion_initial_visible_bit",
                    (unsigned long)(occ & NSApplicationOcclusionStateVisible), 0UL);

        /* 4. Layout direction & lifecycle booleans */
        check_long("layout_dir_ltr", (long)[app userInterfaceLayoutDirection],
                   (long)NSUserInterfaceLayoutDirectionLeftToRight);
        check_bool("is_running_initial", [app isRunning], NO);
        check_bool("is_hidden_initial", [app isHidden], NO);

        /* 5. Presentation options default & round-trip */
        check_ulong("pres_opts_initial", (unsigned long)[app presentationOptions],
                    (unsigned long)NSApplicationPresentationDefault);
        check_ulong("cur_sys_pres_opts_initial",
                    (unsigned long)[app currentSystemPresentationOptions],
                    (unsigned long)NSApplicationPresentationDefault);
        NSApplicationPresentationOptions customOpts =
            NSApplicationPresentationAutoHideDock | NSApplicationPresentationAutoHideMenuBar;
        [app setPresentationOptions:customOpts];
        check_ulong("pres_opts_after_set", (unsigned long)[app presentationOptions],
                    (unsigned long)customOpts);
        [app setPresentationOptions:NSApplicationPresentationDefault];
        check_ulong("pres_opts_restored", (unsigned long)[app presentationOptions],
                    (unsigned long)NSApplicationPresentationDefault);

        /* 6. Activation policy round-trip */
        check_bool("set_act_policy_regular",
                   [app setActivationPolicy:NSApplicationActivationPolicyRegular], YES);
        check_long("act_policy_regular", (long)[app activationPolicy],
                   (long)NSApplicationActivationPolicyRegular);
        check_bool("set_act_policy_accessory",
                   [app setActivationPolicy:NSApplicationActivationPolicyAccessory], YES);
        check_long("act_policy_accessory", (long)[app activationPolicy],
                   (long)NSApplicationActivationPolicyAccessory);
        check_bool("set_act_policy_restore",
                   [app setActivationPolicy:NSApplicationActivationPolicyRegular], YES);

        /* 7. Effective appearance & remote notification state */
        NSAppearance *eff = [app effectiveAppearance];
        check_bool("eff_appearance_nonnil", eff != nil, YES);
        check_bool("eff_appearance_name_nonempty", [[eff name] length] > 0, YES);

        check_bool("remote_notif_default", [app isRegisteredForRemoteNotifications], NO);
        BOOL unregThrew = NO;
        @try {
            [app unregisterForRemoteNotifications];
        } @catch (NSException *ex) {
            (void)ex;
            unregThrew = YES;
        }
        check_bool("remote_notif_unreg_no_throw", !unregThrew, YES);

        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("APP-FIREFOX-7-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
