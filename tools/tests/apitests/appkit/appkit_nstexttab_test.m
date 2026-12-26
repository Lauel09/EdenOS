/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextTab alignment, options and equality. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTextTab *modern = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentCenter
                                                            location:72.0
                                                             options:@{}];
        check(modern != nil, "modern_init_non_nil");
        check([modern isKindOfClass:[NSTextTab class]], "modern_class");
        check(modern.alignment == NSTextAlignmentCenter, "modern_alignment_center");
        check(modern.location == 72.0, "modern_location");
        check(modern.options != nil && modern.options.count == 0, "modern_options_empty");
        check(modern.tabStopType == NSCenterTabStopType, "modern_tab_stop_type_center");

        NSTextTab *left = [[NSTextTab alloc] initWithType:NSLeftTabStopType location:10];
        check(left.alignment == NSTextAlignmentLeft, "legacy_left_alignment");
        check(left.location == 10.0, "legacy_left_location");
        check(left.options != nil && left.options.count == 0, "legacy_left_options_empty");
        check(left.tabStopType == NSLeftTabStopType, "legacy_left_type");

        NSTextTab *right = [[NSTextTab alloc] initWithType:NSRightTabStopType location:20];
        check(right.alignment == NSTextAlignmentRight, "legacy_right_alignment");
        check(right.tabStopType == NSRightTabStopType, "legacy_right_type");

        NSTextTab *center = [[NSTextTab alloc] initWithType:NSCenterTabStopType location:30];
        check(center.alignment == NSTextAlignmentCenter, "legacy_center_alignment");
        check(center.tabStopType == NSCenterTabStopType, "legacy_center_type");

        NSTextTab *decimal = [[NSTextTab alloc] initWithType:NSDecimalTabStopType location:40];
        check(decimal.alignment == NSTextAlignmentNatural, "legacy_decimal_alignment_natural");
        check(decimal.tabStopType == NSDecimalTabStopType, "legacy_decimal_type");
        check(decimal.options.count == 1 &&
                  decimal.options[NSTabColumnTerminatorsAttributeName] != nil,
              "legacy_decimal_terminators_option");

        NSTextTab *defaultTab = [[NSTextTab alloc] init];
        check(defaultTab.alignment == NSTextAlignmentLeft && defaultTab.location == 0.0 &&
                  defaultTab.options.count == 0,
              "default_init_left_zero_empty");
        check(defaultTab.tabStopType == NSLeftTabStopType, "default_tab_stop_type_left");

        NSDictionary *custom = @{@"k" : @"v"};
        NSTextTab *customTab = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                               location:12.0
                                                                options:custom];
        check([customTab.options isEqualToDictionary:custom], "modern_custom_options_stored");
        check([customTab.options[@"k"] isEqualToString:@"v"], "modern_custom_option_value");

        NSTextTab *copy = [modern copy];
        check(copy == modern, "copy_returns_same_identity");
        check([copy isEqual:modern], "copy_equal");
        check(![left isEqual:right], "different_tabs_unequal");
        check([left isEqual:[[NSTextTab alloc] initWithType:NSLeftTabStopType location:10]],
              "same_type_location_equal");
    }
    check(appkit_type_encoding_matches([NSTextTab class], "NSTextTab"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nstexttab_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
