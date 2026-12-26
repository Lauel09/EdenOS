/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTintConfiguration factories and copy. */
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
        NSTintConfiguration *defaultConfig = NSTintConfiguration.defaultTintConfiguration;
        check(defaultConfig.baseTintColor == nil, "default_base_tint_nil");
        check(!defaultConfig.adaptsToUserAccentColor, "default_does_not_adapt");
        check(defaultConfig.equivalentContentTintColor == nil, "default_equivalent_tint_nil");

        NSTintConfiguration *monochrome = NSTintConfiguration.monochromeTintConfiguration;
        check(monochrome.baseTintColor == nil, "monochrome_base_tint_nil");
        check(!monochrome.adaptsToUserAccentColor, "monochrome_does_not_adapt");
        check(monochrome.equivalentContentTintColor == nil, "monochrome_equivalent_tint_nil");

        NSColor *red = [NSColor redColor];
        NSTintConfiguration *fixed = [NSTintConfiguration tintConfigurationWithFixedColor:red];
        check(fixed.baseTintColor == red, "fixed_color_stored");
        check(!fixed.adaptsToUserAccentColor, "fixed_does_not_adapt");
        check(fixed.equivalentContentTintColor != nil &&
                  [fixed.equivalentContentTintColor isKindOfClass:[NSColor class]],
              "fixed_equivalent_is_color");

        NSColor *blue = [NSColor blueColor];
        NSTintConfiguration *preferred =
            [NSTintConfiguration tintConfigurationWithPreferredColor:blue];
        check(preferred.baseTintColor == blue, "preferred_color_stored");
        check(preferred.adaptsToUserAccentColor, "preferred_adapts");
        check(preferred.equivalentContentTintColor != nil &&
                  [preferred.equivalentContentTintColor isKindOfClass:[NSColor class]],
              "preferred_equivalent_is_color");

        NSTintConfiguration *copy = [preferred copy];
        check(copy.baseTintColor == blue && copy.adaptsToUserAccentColor, "copy_carries_fields");
        check(copy.equivalentContentTintColor != nil, "copy_equivalent_tint_non_nil");
    }
    printf("SUMMARY appkit_nstintconfiguration_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
