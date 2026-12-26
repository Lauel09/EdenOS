/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSSliderAccessoryBehavior dispatch and copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSSliderAccessoryBehavior (OraclePrivate)
- (BOOL)repeatsOnLongPressForAccessory:(NSSliderAccessory *)accessory;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSSliderAccessoryBehavior *automatic = [NSSliderAccessoryBehavior automaticBehavior];
        NSSliderAccessoryBehavior *reset = [NSSliderAccessoryBehavior valueResetBehavior];
        NSSliderAccessoryBehavior *step = [NSSliderAccessoryBehavior valueStepBehavior];
        check(automatic != nil, "automatic_behavior_builds");
        check(reset != nil, "value_reset_behavior_builds");
        check(step != nil, "value_step_behavior_builds");
        check(automatic != reset && automatic != step && reset != step,
              "built_in_behaviors_distinct");

        NSSliderAccessory *accessory =
            [NSSliderAccessory accessoryWithImage:[[NSImage alloc] init]];
        check(![automatic repeatsOnLongPressForAccessory:accessory], "automatic_does_not_repeat");
        check([step repeatsOnLongPressForAccessory:accessory], "value_step_repeats");
        check(![reset repeatsOnLongPressForAccessory:accessory], "value_reset_does_not_repeat");

        [automatic handleAction:accessory];
        [reset handleAction:accessory];
        [step handleAction:accessory];
        check(1, "built_in_handle_action_does_not_crash");

        __block int runs = 0;
        __block NSSliderAccessory *seen = nil;
        id sender = [NSObject new];
        NSSliderAccessoryBehavior *handler =
            [NSSliderAccessoryBehavior behaviorWithHandler:^(NSSliderAccessory *accessoryArg) {
                runs++;
                seen = accessoryArg;
            }];
        check(handler != nil, "handler_behavior_builds");
        [handler handleAction:(NSSliderAccessory *)sender];
        check(runs == 1 && seen == (NSSliderAccessory *)sender, "handler_runs_with_sender");
        check(![handler repeatsOnLongPressForAccessory:accessory], "handler_does_not_repeat");

        NSSliderAccessoryBehavior *handlerCopy = [handler copy];
        check(handlerCopy != nil, "handler_copy_non_nil");
        [handlerCopy handleAction:(NSSliderAccessory *)sender];
        check(runs == 2, "handler_copy_still_dispatches");

        id target = [NSObject new];
        NSSliderAccessoryBehavior *targetAction =
            [NSSliderAccessoryBehavior behaviorWithTarget:target action:@selector(self)];
        check(targetAction != nil, "target_action_behavior_builds");
    }
    printf("SUMMARY appkit_nsslideraccessorybehavior_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
