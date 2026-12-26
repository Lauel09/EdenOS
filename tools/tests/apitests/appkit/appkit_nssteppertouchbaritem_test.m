/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSStepperTouchBarItem value clamping and factories. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSStepperTouchBarItem (OraclePrivate)
@property (nullable, readonly, strong) NSFormatter *formatter;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSFormatter *formatter = [[NSNumberFormatter alloc] init];
        NSStepperTouchBarItem *stepper =
            [NSStepperTouchBarItem stepperTouchBarItemWithIdentifier:@"id" formatter:formatter];
        check([stepper isKindOfClass:[NSTouchBarItem class]], "is_touch_bar_item");
        check([stepper.identifier isEqualToString:@"id"], "identifier_stored");
        check(stepper.formatter == formatter, "formatter_stored");
        check(stepper.minValue == 0.0 && stepper.maxValue == 59.0 && stepper.increment == 1.0 &&
                  stepper.value == 0.0,
              "numeric_defaults");

        stepper.value = 100.0;
        check(stepper.value == 59.0, "value_clamps_to_max");
        stepper.value = -5.0;
        check(stepper.value == 0.0, "value_clamps_to_min");
        stepper.value = 30.0;
        check(stepper.value == 30.0, "value_in_range");
        stepper.maxValue = 20.0;
        check(stepper.value == 20.0, "lowering_max_clamps_value");
        stepper.minValue = 25.0;
        check(stepper.value == 25.0, "raising_min_clamps_value");

        stepper.increment = 5.0;
        id target = [NSObject new];
        stepper.target = target;
        stepper.action = @selector(copy);
        stepper.customizationLabel = @"Step";
        check(stepper.increment == 5.0, "increment_set");
        check(stepper.target == target && stepper.action == @selector(copy), "target_action_set");
        check([stepper.customizationLabel isEqualToString:@"Step"], "customization_label_set");

        NSStepperTouchBarItem *drawing =
            [NSStepperTouchBarItem stepperTouchBarItemWithIdentifier:@"id2"
                                                      drawingHandler:^(NSRect rect, double value) {
                                                          (void)rect;
                                                          (void)value;
                                                      }];
        check(drawing != nil && drawing.minValue == 0.0 && drawing.maxValue == 59.0 &&
                  drawing.increment == 1.0 && drawing.value == 0.0,
              "drawing_factory_defaults");
        check([drawing.formatter isKindOfClass:[NSNumberFormatter class]],
              "drawing_factory_default_formatter");

        NSStepperTouchBarItem *bare = [[NSStepperTouchBarItem alloc] initWithIdentifier:@"id3"];
        check(bare.minValue == 0.0 && bare.maxValue == 59.0 && bare.increment == 1.0 &&
                  bare.value == 0.0,
              "bare_init_defaults");
        check([bare.formatter isKindOfClass:[NSNumberFormatter class]],
              "bare_init_default_formatter");
    }
    printf("SUMMARY appkit_nssteppertouchbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
