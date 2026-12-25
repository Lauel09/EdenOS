/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* macOS-SDK-built readback test for NSShadow and NSTextTab values on EdenOS. */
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
        NSShadow *shadow = [[NSShadow alloc] init];
        check(shadow != nil, "shadow_init_non_nil");
        shadow.shadowOffset = CGSizeMake(12.5, -7.25);
        check(shadow.shadowOffset.width == 12.5 && shadow.shadowOffset.height == -7.25,
              "shadow_offset_roundtrip");
        const CGFloat blur = 5.1234567890123;
        shadow.shadowBlurRadius = blur;
        check(shadow.shadowBlurRadius == blur, "shadow_blur_roundtrip_exact");
        check(fabs(shadow.shadowBlurRadius - blur) < 1e-12, "shadow_blur_roundtrip_epsilon");
        NSColor *shadowColor = [NSColor colorWithSRGBRed:0.25 green:0.5 blue:0.75 alpha:0.5];
        shadow.shadowColor = shadowColor;
        check([shadow.shadowColor isEqual:shadowColor], "shadow_color_roundtrip");

        const CGFloat tabLocation = 72.1234567890123;
        NSDictionary *options = @{@"probe" : @"value"};
        NSTextTab *modern = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentCenter
                                                            location:tabLocation
                                                             options:options];
        check(modern != nil, "tab_modern_non_nil");
        check(modern.alignment == NSTextAlignmentCenter, "tab_modern_alignment");
        check(modern.location == tabLocation, "tab_modern_location_exact");
        check(modern.options.count == 1, "tab_modern_options_count");
        check([modern.options[@"probe"] isEqualToString:@"value"], "tab_modern_option_value");

        NSTextTab *right = [[NSTextTab alloc] initWithType:NSRightTabStopType location:tabLocation];
        check(right.tabStopType == NSRightTabStopType, "tab_right_type_roundtrip");
        check(right.location == tabLocation, "tab_right_location_exact");
        check(right.options.count == 0, "tab_right_options_empty");
        check(right.alignment == NSTextAlignmentRight, "tab_right_alignment");

        NSTextTab *decimal = [[NSTextTab alloc] initWithType:NSDecimalTabStopType location:40.25];
        check(decimal.tabStopType == NSDecimalTabStopType, "tab_decimal_type_roundtrip");
        check(decimal.location == 40.25, "tab_decimal_location_roundtrip");
        check(decimal.options.count == 1 &&
                  decimal.options[NSTabColumnTerminatorsAttributeName] != nil,
              "tab_decimal_terminators_option");

        NSTextTab *defaultTab = [[NSTextTab alloc] init];
        check(defaultTab.alignment == NSTextAlignmentLeft, "tab_default_alignment");
        check(defaultTab.location == 0.0, "tab_default_location");
        check(defaultTab.options.count == 0, "tab_default_options_empty");
    }
    printf("SUMMARY appkit_nsshadow_nstexttab_sdk_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
