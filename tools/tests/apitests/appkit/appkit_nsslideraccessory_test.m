/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSSliderAccessory image, enabled and behavior state. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSSliderAccessory (OraclePrivate)
@property (readonly) BOOL repeatsOnLongPress;
- (id)_image;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSImage *image = [[NSImage alloc] init];
        NSSliderAccessory *accessory = [NSSliderAccessory accessoryWithImage:image];
        check(accessory != nil, "accessory_created");
        check([[accessory _image] isKindOfClass:[NSImage class]], "image_stored");
        check(accessory.isEnabled, "enabled_default_yes");
        check(accessory.behavior != nil, "behavior_default_non_nil");
        check(!accessory.repeatsOnLongPress, "automatic_behavior_does_not_repeat");

        accessory.enabled = NO;
        check(!accessory.isEnabled, "enabled_setter");

        accessory.behavior = [NSSliderAccessoryBehavior valueStepBehavior];
        check(accessory.repeatsOnLongPress, "value_step_repeats_on_long_press");
        accessory.behavior = [NSSliderAccessoryBehavior valueResetBehavior];
        check(!accessory.repeatsOnLongPress, "value_reset_does_not_repeat");

        __block NSSliderAccessory *handled = nil;
        NSSliderAccessoryBehavior *handlerBehavior =
            [NSSliderAccessoryBehavior behaviorWithHandler:^(NSSliderAccessory *acc) {
                handled = acc;
            }];
        accessory.behavior = handlerBehavior;
        check(accessory.behavior != nil, "handler_behavior_set");
        [accessory.behavior handleAction:accessory];
        check(handled == accessory, "handler_behavior_fires_with_accessory");
        check(!accessory.repeatsOnLongPress, "handler_behavior_does_not_repeat");
        check([NSSliderAccessoryBehavior automaticBehavior] !=
                      [NSSliderAccessoryBehavior valueStepBehavior] &&
                  [NSSliderAccessoryBehavior valueStepBehavior] !=
                      [NSSliderAccessoryBehavior valueResetBehavior],
              "class_behaviors_distinct");
    }
    printf("SUMMARY appkit_nsslideraccessory_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
