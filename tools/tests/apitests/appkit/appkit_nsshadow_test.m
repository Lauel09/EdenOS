/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSShadow value semantics. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_NS_SHADOW_H
@interface NSShadow (OraclePrivate)
- (instancetype)initWithShadow:(NSShadow *)shadow;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSShadow *shadow = [[NSShadow alloc] init];
        check(shadow != nil, "init_non_nil");
        check([shadow isKindOfClass:[NSShadow class]], "init_class");
        check(shadow.shadowOffset.width == 0 && shadow.shadowOffset.height == 0,
              "offset_zero_default");
        check(shadow.shadowBlurRadius == 0.0, "blur_zero_default");
        check(shadow.shadowColor != nil, "color_non_nil_default");
        CGFloat defaultRed = 0.0, defaultGreen = 0.0, defaultBlue = 0.0;
        CGFloat defaultAlpha = 0.0;
        [shadow.shadowColor getRed:&defaultRed
                             green:&defaultGreen
                              blue:&defaultBlue
                             alpha:&defaultAlpha];
        check(defaultRed == 0.0 && defaultGreen == 0.0 && defaultBlue == 0.0 &&
                  defaultAlpha > 0.3333 && defaultAlpha < 0.3334,
              "color_black_third_default");

        shadow.shadowOffset = CGSizeMake(3, -4);
        shadow.shadowBlurRadius = 5.0;
        NSColor *halfBlack = [NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:0.5];
        shadow.shadowColor = halfBlack;
        check(shadow.shadowOffset.width == 3 && shadow.shadowOffset.height == -4,
              "offset_roundtrip");
        check(shadow.shadowBlurRadius == 5.0, "blur_roundtrip");
        check([shadow.shadowColor isEqual:halfBlack], "color_roundtrip");

        NSShadow *copy = [shadow copy];
        check(copy != shadow, "copy_distinct_object");
        check([copy isEqual:shadow], "copy_equal");
        copy.shadowBlurRadius = 9.0;
        check(shadow.shadowBlurRadius == 5.0 && copy.shadowBlurRadius == 9.0, "copy_independent");

        NSShadow *same = [[NSShadow alloc] init];
        same.shadowOffset = CGSizeMake(3, -4);
        same.shadowBlurRadius = 5.0;
        same.shadowColor = halfBlack;
        check([same isEqual:shadow], "equal_values_equal");
        check(same.hash == shadow.hash, "equal_values_same_hash");

        NSShadow *differentOffset = [[NSShadow alloc] init];
        differentOffset.shadowOffset = CGSizeMake(0, 0);
        differentOffset.shadowBlurRadius = 5.0;
        differentOffset.shadowColor = halfBlack;
        check(![differentOffset isEqual:shadow], "different_offset_unequal");

        NSShadow *differentBlur = [[NSShadow alloc] init];
        differentBlur.shadowOffset = CGSizeMake(3, -4);
        differentBlur.shadowBlurRadius = 6.0;
        differentBlur.shadowColor = halfBlack;
        check(![differentBlur isEqual:shadow], "different_blur_unequal");

        NSShadow *differentColor = [[NSShadow alloc] init];
        differentColor.shadowOffset = CGSizeMake(3, -4);
        differentColor.shadowBlurRadius = 5.0;
        differentColor.shadowColor = [NSColor redColor];
        check(![differentColor isEqual:shadow], "different_color_unequal");
        check(![shadow isEqual:[NSObject new]], "non_shadow_unequal");

        NSShadow *copiedInit = [[NSShadow alloc] initWithShadow:shadow];
        check(copiedInit != nil && [copiedInit isEqual:shadow], "init_with_shadow_equal");
        copiedInit.shadowBlurRadius = 12.0;
        check(shadow.shadowBlurRadius == 5.0, "init_with_shadow_independent");
    }
    check(appkit_type_encoding_matches([NSShadow class], "NSShadow"), "type_encoding_matches_host");
    printf("SUMMARY appkit_nsshadow_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
