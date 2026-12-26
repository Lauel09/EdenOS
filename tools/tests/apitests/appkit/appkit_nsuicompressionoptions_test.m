/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSUserInterfaceCompressionOptions set algebra. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSUserInterfaceCompressionOptions (OraclePrivate)
- (instancetype)initWithIdentifier:(NSString *)identifier;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSUserInterfaceCompressionOptions *empty = [[NSUserInterfaceCompressionOptions alloc] init];
        check(empty.isEmpty, "empty_options_is_empty");

        NSUserInterfaceCompressionOptions *hideText =
            NSUserInterfaceCompressionOptions.hideTextOption;
        NSUserInterfaceCompressionOptions *hideImages =
            NSUserInterfaceCompressionOptions.hideImagesOption;
        check(!hideText.isEmpty, "standard_option_not_empty");
        check(![hideText isEqual:hideImages], "distinct_standard_options_differ");
        check([hideText isEqual:NSUserInterfaceCompressionOptions.hideTextOption],
              "same_standard_option_equal");

        NSUserInterfaceCompressionOptions *both = [hideText optionsByAddingOptions:hideImages];
        check([both containsOptions:hideText], "union_contains_hide_text");
        check([both containsOptions:hideImages], "union_contains_hide_images");
        check([both intersectsOptions:hideText], "union_intersects_hide_text");
        check(![hideText containsOptions:both], "single_option_not_superset_of_union");

        NSUserInterfaceCompressionOptions *justImages = [both optionsByRemovingOptions:hideText];
        check([justImages containsOptions:hideImages], "minus_keeps_image_option");
        check(![justImages intersectsOptions:hideText], "minus_removes_text_option");

        NSUserInterfaceCompressionOptions *standard =
            NSUserInterfaceCompressionOptions.standardOptions;
        check([standard containsOptions:NSUserInterfaceCompressionOptions.breakEqualWidthsOption],
              "standard_has_break_equal_widths");
        check([standard containsOptions:NSUserInterfaceCompressionOptions.reduceMetricsOption],
              "standard_has_reduce_metrics");
        check([standard containsOptions:both], "standard_contains_union");

        check(![empty intersectsOptions:standard], "empty_intersects_nothing");
        check([both containsOptions:both], "options_contain_self");
        check([[both copy] isEqual:both], "copy_equals_original");

        NSUserInterfaceCompressionOptions *custom =
            [[NSUserInterfaceCompressionOptions alloc] initWithIdentifier:@"custom.key"];
        check(!custom.isEmpty && ![custom intersectsOptions:standard],
              "custom_identifier_isolated");
        check([custom containsOptions:custom], "custom_contains_self");
        NSUserInterfaceCompressionOptions *customUnion = [custom optionsByAddingOptions:standard];
        check([customUnion containsOptions:standard] && [customUnion containsOptions:custom],
              "custom_union_contains_both");
        NSUserInterfaceCompressionOptions *customWithout =
            [customUnion optionsByRemovingOptions:custom];
        check(![customWithout intersectsOptions:custom] && [customWithout isEqual:standard],
              "custom_removal_returns_standard");
    }
    printf("SUMMARY appkit_nsuicompressionoptions_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
