/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSRotationGestureRecognizer radians state. */
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSRotationGestureRecognizer *recognizer =
            [[NSRotationGestureRecognizer alloc] initWithTarget:nil action:NULL];
        check([recognizer isKindOfClass:[NSGestureRecognizer class]], "is_gesture_recognizer");
        check(recognizer.rotation == 0.0, "default_rotation_zero");
        check(recognizer.state == NSGestureRecognizerStatePossible, "inherits_possible_state");
        check(recognizer.isEnabled, "inherits_enabled_yes");

        recognizer.rotation = M_PI_2;
        check(recognizer.rotation == M_PI_2, "rotation_radians_set");
        recognizer.rotation = -M_PI;
        check(recognizer.rotation == -M_PI, "negative_rotation_set");

        NSRotationGestureRecognizer *bare = [[NSRotationGestureRecognizer alloc] init];
        check(bare.rotation == 0.0, "bare_init_rotation_zero");
        check(bare.target == nil && bare.action == NULL, "bare_init_inherits_nil_target_action");
    }
    printf("SUMMARY appkit_nsrotationgesturerecognizer_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
