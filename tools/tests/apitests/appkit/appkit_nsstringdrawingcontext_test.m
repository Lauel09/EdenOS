/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSStringDrawingContext drawing inputs and outputs. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSStringDrawingContext (OraclePrivate)
@property NSUInteger maximumNumberOfLines;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSStringDrawingContext *context = [[NSStringDrawingContext alloc] init];
        check(context.actualScaleFactor == 0.0, "actual_scale_factor_default_zero");
        check(CGRectEqualToRect(context.totalBounds, CGRectZero), "total_bounds_default_zero");
        check(context.minimumScaleFactor == 0.0, "minimum_scale_factor_default_zero");
        check(context.maximumNumberOfLines == 0, "maximum_number_of_lines_default_zero");

        context.minimumScaleFactor = 0.5;
        context.maximumNumberOfLines = 3;
        check(context.minimumScaleFactor == 0.5, "minimum_scale_factor_set");
        check(context.maximumNumberOfLines == 3, "maximum_number_of_lines_set");
    }
    printf("SUMMARY appkit_nsstringdrawingcontext_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
