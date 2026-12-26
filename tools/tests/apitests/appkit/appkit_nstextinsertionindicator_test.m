/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextInsertionIndicator properties. */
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
        NSTextInsertionIndicator *indicator =
            [[NSTextInsertionIndicator alloc] initWithFrame:NSMakeRect(0, 0, 2, 16)];
        check(indicator != nil, "init_non_nil");
        check([indicator isKindOfClass:[NSView class]], "is_nsview");
        check(indicator.frame.size.width == 2 && indicator.frame.size.height == 16,
              "frame_preserved");
        check((NSInteger)indicator.displayMode == 100, "display_mode_standalone_state_100");
        check(indicator.automaticModeOptions ==
                  NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView,
              "automatic_options_default_show_effects");
        check(NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView == 1 &&
                  NSTextInsertionIndicatorAutomaticModeOptionsShowWhileTracking == 2,
              "automatic_option_values");
        check(NSTextInsertionIndicatorDisplayModeAutomatic == 0 &&
                  NSTextInsertionIndicatorDisplayModeHidden == 1 &&
                  NSTextInsertionIndicatorDisplayModeVisible == 2,
              "display_mode_values");
        check(indicator.color != nil && [indicator.color isEqual:[NSColor textInsertionPointColor]],
              "color_default_insertion_point");
        indicator.displayMode = NSTextInsertionIndicatorDisplayModeVisible;
        check((NSInteger)indicator.displayMode == 100, "display_mode_set_standalone_state_100");
        indicator.automaticModeOptions =
            NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView |
            NSTextInsertionIndicatorAutomaticModeOptionsShowWhileTracking;
        check(indicator.automaticModeOptions == 3, "automatic_options_set_three");
        indicator.automaticModeOptions = 0;
        check(indicator.automaticModeOptions == 0, "automatic_options_set_zero");
        indicator.color = [NSColor redColor];
        check(indicator.color != nil && [indicator.color isEqual:[NSColor redColor]],
              "color_set_red");
        indicator.color = nil;
        check(indicator.color != nil && [indicator.color isEqual:[NSColor textInsertionPointColor]],
              "color_nil_resets_default");
        check(indicator.effectsViewInserter == nil, "inserter_default_nil");
        __block int calls = 0;
        NSView *target = [[NSView alloc] init];
        indicator.effectsViewInserter = ^(NSView *view) {
            calls++;
            check(view == target, "inserter_receives_view");
        };
        check(indicator.effectsViewInserter != nil, "inserter_stored");
        if (indicator.effectsViewInserter != nil)
            indicator.effectsViewInserter(target);
        check(calls == 1, "inserter_invoked");
        indicator.effectsViewInserter = nil;
        check(indicator.effectsViewInserter == nil, "inserter_cleared");
    }
    printf("SUMMARY appkit_nstextinsertionindicator_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
