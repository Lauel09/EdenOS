/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSMagnificationGestureRecognizer state. */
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
        NSMagnificationGestureRecognizer *recognizer =
            [[NSMagnificationGestureRecognizer alloc] initWithTarget:nil action:NULL];
        check([recognizer isKindOfClass:[NSGestureRecognizer class]], "is_gesture_recognizer");
        check(recognizer.magnification == 0.0, "default_magnification_zero");
        check(recognizer.state == NSGestureRecognizerStatePossible, "inherits_possible_state");
        check(recognizer.isEnabled, "inherits_enabled_yes");

        recognizer.magnification = 1.5;
        check(recognizer.magnification == 1.5, "magnification_set");
        recognizer.magnification = -0.25;
        check(recognizer.magnification == -0.25, "negative_magnification_set");

        NSMagnificationGestureRecognizer *bare = [[NSMagnificationGestureRecognizer alloc] init];
        check(bare.magnification == 0.0, "bare_init_magnification_zero");
        check(bare.target == nil && bare.action == NULL, "bare_init_inherits_nil_target_action");
    }
    printf("SUMMARY appkit_nsmagnificationgesturerecognizer_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
