/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPressGestureRecognizer defaults and setters. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSPressGestureRecognizer *recognizer =
            [[NSPressGestureRecognizer alloc] initWithTarget:nil action:NULL];
        check([recognizer isKindOfClass:[NSGestureRecognizer class]], "is_gesture_recognizer");
        check(recognizer.minimumPressDuration == 0.5, "default_minimum_press_duration");
        check(recognizer.allowableMovement == 5.0, "default_allowable_movement");
        check(recognizer.buttonMask == 0x1, "default_button_mask");
        check(recognizer.numberOfTouchesRequired == 1, "default_touches_required");
        check(recognizer.state == NSGestureRecognizerStatePossible, "inherits_possible_state");
        check(recognizer.isEnabled, "inherits_enabled_yes");

        recognizer.minimumPressDuration = 1.0;
        recognizer.allowableMovement = 25.0;
        recognizer.buttonMask = 0x2;
        recognizer.numberOfTouchesRequired = 3;
        check(recognizer.minimumPressDuration == 1.0, "minimum_press_duration_set");
        check(recognizer.allowableMovement == 25.0, "allowable_movement_set");
        check(recognizer.buttonMask == 0x2, "button_mask_set");
        check(recognizer.numberOfTouchesRequired == 3, "touches_required_set");

        NSPressGestureRecognizer *bare = [[NSPressGestureRecognizer alloc] init];
        check(bare.minimumPressDuration == 0.5 && bare.allowableMovement == 5.0 &&
                  bare.buttonMask == 0x1 && bare.numberOfTouchesRequired == 1,
              "bare_init_defaults");
    }
    printf("SUMMARY appkit_nspressgesturerecognizer_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
