// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nsfont_nscolor_missing_methods_test.m
// Host-first parity test for common missing NSFont/NSColor audit methods.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <stdio.h>

@interface NSColor (EdenColorAuditAPI)
+ (NSColor *)colorWithWhite:(CGFloat)white alpha:(CGFloat)alpha;
+ (NSColor *)colorWithHue:(CGFloat)hue
               saturation:(CGFloat)saturation
               brightness:(CGFloat)brightness
                    alpha:(CGFloat)alpha;
+ (NSColor *)colorWithColorSpace:(NSColorSpace *)space
                             hue:(CGFloat)hue
                      saturation:(CGFloat)saturation
                      brightness:(CGFloat)brightness
                           alpha:(CGFloat)alpha;
+ (NSColor *)colorWithName:(NSString *)colorName
           dynamicProvider:(NSColor * (^)(NSAppearance *))dynamicProvider;
+ (NSColor *)quaternarySystemFillColor;
+ (NSColor *)secondarySystemFillColor;
@end

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static BOOL near(CGFloat a, CGFloat b) {
    return fabs((double)(a - b)) < 0.002;
}

static BOOL rgb(NSColor *color, CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    NSColor *c = [color colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (c == nil)
        return NO;
    return near([c redComponent], r) && near([c greenComponent], g) && near([c blueComponent], b) &&
           near([c alphaComponent], a);
}

int main(void) {
    @autoreleasepool {
        NSFont *regular = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
        check("monospaced_digit_regular_non_nil", regular != nil);
        check("monospaced_digit_regular_size", near([regular pointSize], 13.0));
        check("monospaced_digit_regular_name", [[regular fontName] length] > 0);
        NSFont *zeroSize = [NSFont monospacedDigitSystemFontOfSize:0 weight:NSFontWeightMedium];
        check("monospaced_digit_zero_size_clamps", near([zeroSize pointSize], 13.0));
        NSFont *bold = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightBold];
        check("monospaced_digit_bold_non_nil", bold != nil);
        check("monospaced_digit_bold_size", near([bold pointSize], 11.0));

        NSFont *base = [NSFont systemFontOfSize:17 weight:NSFontWeightSemibold];
        NSFont *small = [base fontWithSize:11];
        check("font_with_size_non_nil", small != nil);
        check("font_with_size_point_size", near([small pointSize], 11.0));
        check("font_with_size_preserves_name", [[small fontName] isEqualToString:[base fontName]]);
        check("font_with_size_zero_clamps", near([[base fontWithSize:0] pointSize], 12.0));

        NSGlyph glyph = [base glyphWithName:@"A"];
        NSSize legacy = [base advancementForGlyph:glyph];
        NSSize cg = [base advancementForCGGlyph:(CGGlyph)glyph];
        check("advancement_cg_matches_legacy",
              near(cg.width, legacy.width) && near(cg.height, legacy.height));

        NSFontDescriptor *descriptor = [base fontDescriptor];
        NSFont *untouched = [NSFont fontWithDescriptor:descriptor textTransform:nil];
        check("descriptor_transform_nil_non_nil", untouched != nil);
        check("descriptor_transform_nil_size", near([untouched pointSize], 17.0));
        NSAffineTransform *twice = [NSAffineTransform transform];
        [twice scaleXBy:2.0 yBy:2.0];
        NSFont *scaled = [NSFont fontWithDescriptor:descriptor textTransform:twice];
        check("descriptor_transform_scale_non_nil", scaled != nil);
        check("descriptor_transform_scale_size", near([scaled pointSize], 34.0));
        NSAffineTransform *stretch = [NSAffineTransform transform];
        [stretch scaleXBy:2.0 yBy:3.0];
        NSFont *transformed = [NSFont fontWithDescriptor:descriptor textTransform:stretch];
        const CGFloat *tm = [transformed matrix];
        check("descriptor_transform_full_matrix",
              transformed != nil && near(tm[0], 2.0) && near(tm[1], 0.0) && near(tm[2], 0.0) &&
                  near(tm[3], 3.0) && near(tm[4], 0.0) && near(tm[5], 0.0));
        check("descriptor_transform_vertical_scale", near([transformed pointSize], 51.0));
        NSAffineTransform *rotated = [NSAffineTransform transform];
        [rotated rotateByDegrees:30.0];
        NSFont *rotFont = [NSFont fontWithDescriptor:descriptor textTransform:rotated];
        const CGFloat *rm = [rotFont matrix];
        check("descriptor_transform_rotation_matrix", rotFont != nil && near(rm[0], 0.8660254) &&
                                                          near(rm[1], 0.5) && near(rm[2], -0.5) &&
                                                          near(rm[3], 0.8660254));

        NSColor *white = [NSColor colorWithWhite:0.25 alpha:0.5];
        check("color_with_white", white != nil && rgb(white, 0.25, 0.25, 0.25, 0.5));
        check("color_with_white_space",
              [[white colorSpaceName] isEqualToString:NSCustomColorSpace]);

        NSColor *hue = [NSColor colorWithHue:0.5 saturation:0.5 brightness:0.5 alpha:0.25];
        check("color_with_hue", hue != nil && rgb(hue, 0.25, 0.5, 0.5, 0.25));

        NSColor *spaceHue = [NSColor colorWithColorSpace:[NSColorSpace deviceRGBColorSpace]
                                                     hue:0.5
                                              saturation:0.5
                                              brightness:0.5
                                                   alpha:0.25];
        check("color_with_space_hue", spaceHue != nil && rgb(spaceHue, 0.25, 0.5, 0.5, 0.25));

        BOOL raised = NO;
        @try {
            (void)[NSColor colorWithColorSpace:[NSColorSpace genericGamma22GrayColorSpace]
                                           hue:0.5
                                    saturation:0.5
                                    brightness:0.5
                                         alpha:0.25];
        } @catch (NSException *e) {
            raised = [[e name] isEqualToString:NSInvalidArgumentException];
        }
        check("color_with_space_hue_rejects_gray", raised);

        __block int providerCalls = 0;
        NSColor *dynamic = [NSColor colorWithName:@"AuditDynamic"
                                  dynamicProvider:^NSColor *(NSAppearance *appearance) {
                                      providerCalls++;
                                      return [NSColor colorWithWhite:0.5 alpha:1.0];
                                  }];
        check("dynamic_color_non_nil", dynamic != nil);
        check("dynamic_color_is_lazy", providerCalls == 0);
        check("dynamic_color_resolves", rgb(dynamic, 0.5, 0.5, 0.5, 1.0));
        check("dynamic_color_called_provider", providerCalls == 1);
        check("dynamic_color_description_contains_name",
              [[dynamic description] rangeOfString:@"AuditDynamic"].location != NSNotFound);

        NSAppearance *originalAppearance = [NSAppearance currentAppearance];
        [NSAppearance setCurrentAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
        NSColor *quarter = [NSColor quaternarySystemFillColor];
        NSColor *secondary = [NSColor secondarySystemFillColor];
        check("quaternary_fill_color_light", quarter != nil && rgb(quarter, 0.0, 0.0, 0.0, 0.0275));
        check("secondary_fill_color_light",
              secondary != nil && rgb(secondary, 0.0, 0.0, 0.0, 0.0784));
        [NSAppearance setCurrentAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
        check("quaternary_fill_color_dark", rgb(quarter, 1.0, 1.0, 1.0, 0.0275));
        check("secondary_fill_color_dark", rgb(secondary, 1.0, 1.0, 1.0, 0.0784));
        [NSAppearance setCurrentAppearance:originalAppearance];

        printf("CHECKS=%d\nFAILS=%d\nNSFONT-NSCOLOR-MISSING-METHODS-DONE\n", g_checks, g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
