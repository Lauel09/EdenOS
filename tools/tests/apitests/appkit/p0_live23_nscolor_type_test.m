/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p0_live23_nscolor_type_test.m
 *
 * Differential parity probe for P0-LIVE-23 (Hex Fiend 2.18.1 finishLaunching):
 *   - -[NSColor colorUsingType:(NSColorType)type]
 *   - Component-based colors (sRGB, gamma22 gray, device RGB/Gray/CMYK, calibrated RGB/Gray, CGColor)
 *   - Catalog / dynamic system colors (labelColor, textColor, textBackgroundColor,
 *     windowBackgroundColor, controlTextColor, systemBlueColor, colorWithCatalogName:colorName:)
 *   - Pattern colors (colorWithPatternImage:)
 *   - Identity return (returns self when already matching requested type)
 *   - Catalog -> NSColorTypeComponentBased resolution in Light (Aqua) and Dark (DarkAqua)
 *   - Impossible conversions return nil (component -> catalog/pattern, pattern -> component/catalog,
 *     catalog -> pattern, out-of-range NSColorType)
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

static int g_fails = 0;

static void check_int(const char *name, long got, long want) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != want) {
        printf("FAIL: %s got=%ld want=%ld\n", name, got, want);
        g_fails++;
    }
}

static void check_component_color(const char *prefix, NSColor *c) {
    char buf[128];

    snprintf(buf, sizeof(buf), "%s_responds", prefix);
    check_int(buf, [c respondsToSelector:@selector(colorUsingType:)] ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_type", prefix);
    check_int(buf, (long)[c type], (long)NSColorTypeComponentBased);

    NSColor *asComp = [c colorUsingType:NSColorTypeComponentBased];
    snprintf(buf, sizeof(buf), "%s_to_comp_nonnil", prefix);
    check_int(buf, asComp != nil ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_to_comp_is_self", prefix);
    check_int(buf, asComp == c ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_to_comp_type", prefix);
    check_int(buf, asComp != nil ? (long)[asComp type] : -1, (long)NSColorTypeComponentBased);

    NSColor *asCat = [c colorUsingType:NSColorTypeCatalog];
    snprintf(buf, sizeof(buf), "%s_to_cat_nil", prefix);
    check_int(buf, asCat == nil ? 1 : 0, 1);

    NSColor *asPat = [c colorUsingType:NSColorTypePattern];
    snprintf(buf, sizeof(buf), "%s_to_pat_nil", prefix);
    check_int(buf, asPat == nil ? 1 : 0, 1);

    NSColor *asInvalid = [c colorUsingType:(NSColorType)99];
    snprintf(buf, sizeof(buf), "%s_to_invalid_nil", prefix);
    check_int(buf, asInvalid == nil ? 1 : 0, 1);
}

static void check_catalog_color(const char *prefix, NSColor *c) {
    char buf[128];

    snprintf(buf, sizeof(buf), "%s_responds", prefix);
    check_int(buf, [c respondsToSelector:@selector(colorUsingType:)] ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_type", prefix);
    check_int(buf, (long)[c type], (long)NSColorTypeCatalog);

    NSColor *asCat = [c colorUsingType:NSColorTypeCatalog];
    snprintf(buf, sizeof(buf), "%s_to_cat_is_self", prefix);
    check_int(buf, asCat == c ? 1 : 0, 1);

    NSColor *asComp = [c colorUsingType:NSColorTypeComponentBased];
    snprintf(buf, sizeof(buf), "%s_to_comp_nonnil", prefix);
    check_int(buf, asComp != nil ? 1 : 0, 1);

    snprintf(buf, sizeof(buf), "%s_to_comp_type", prefix);
    check_int(buf, asComp != nil ? (long)[asComp type] : -1, (long)NSColorTypeComponentBased);

    snprintf(buf, sizeof(buf), "%s_to_comp_has_components", prefix);
    check_int(buf, (asComp != nil && [asComp numberOfComponents] >= 2) ? 1 : 0, 1);

    NSColor *asCompAgain = [asComp colorUsingType:NSColorTypeComponentBased];
    snprintf(buf, sizeof(buf), "%s_to_comp_idempotent", prefix);
    check_int(buf, asCompAgain == asComp ? 1 : 0, 1);

    NSColor *asPat = [c colorUsingType:NSColorTypePattern];
    snprintf(buf, sizeof(buf), "%s_to_pat_nil", prefix);
    check_int(buf, asPat == nil ? 1 : 0, 1);

    NSColor *asInvalid = [c colorUsingType:(NSColorType)99];
    snprintf(buf, sizeof(buf), "%s_to_invalid_nil", prefix);
    check_int(buf, asInvalid == nil ? 1 : 0, 1);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Selector availability on NSColor */
        check_int("nscolor_instances_respond_colorUsingType",
                  [NSColor instancesRespondToSelector:@selector(colorUsingType:)] ? 1 : 0, 1);

        /* 2. Component-based colors (all constructors + CGColor) */
        check_component_color("red", [NSColor redColor]);
        check_component_color("white", [NSColor whiteColor]);
        check_component_color("clear", [NSColor clearColor]);
        check_component_color("srgb", [NSColor colorWithSRGBRed:0.2 green:0.4 blue:0.6 alpha:0.8]);
        check_component_color("gamma22", [NSColor colorWithGenericGamma22White:0.35 alpha:0.9]);
        check_component_color("dev_rgb", [NSColor colorWithDeviceRed:0.1
                                                               green:0.5
                                                                blue:0.9
                                                               alpha:1.0]);
        check_component_color("dev_gray", [NSColor colorWithDeviceWhite:0.5 alpha:1.0]);
        check_component_color("dev_cmyk", [NSColor colorWithDeviceCyan:0.1
                                                               magenta:0.2
                                                                yellow:0.3
                                                                 black:0.4
                                                                 alpha:1.0]);
        check_component_color("cal_rgb", [NSColor colorWithCalibratedRed:0.3
                                                                   green:0.6
                                                                    blue:0.9
                                                                   alpha:0.75]);
        check_component_color("cal_gray", [NSColor colorWithCalibratedWhite:0.7 alpha:0.5]);

        CGColorRef cg = CGColorCreateGenericRGB(0.25, 0.5, 0.75, 1.0);
        NSColor *fromCG = [NSColor colorWithCGColor:cg];
        CGColorRelease(cg);
        check_component_color("cgcolor", fromCG);

        /* 3. Catalog / dynamic system colors */
        check_catalog_color("label", [NSColor labelColor]);
        check_catalog_color("text", [NSColor textColor]);
        check_catalog_color("text_bg", [NSColor textBackgroundColor]);
        check_catalog_color("window_bg", [NSColor windowBackgroundColor]);
        check_catalog_color("control_text", [NSColor controlTextColor]);
        check_catalog_color("system_blue", [NSColor systemBlueColor]);

        NSColor *namedSys = [NSColor colorWithCatalogName:@"System" colorName:@"controlTextColor"];
        check_int("named_sys_nonnil", namedSys != nil ? 1 : 0, 1);
        if (namedSys != nil) {
            check_catalog_color("named_sys", namedSys);
        }

        /* 4. Catalog -> ComponentBased respects Light (Aqua) vs Dark (DarkAqua) */
        NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        NSAppearance *darkAqua = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        __block CGFloat lightLum = -1.0;
        __block CGFloat darkLum = -1.0;
        __block int lightResolvedComp = 0;
        __block int darkResolvedComp = 0;

        if (aqua != nil) {
            [aqua performAsCurrentDrawingAppearance:^{
                NSColor *c =
                    [[NSColor textBackgroundColor] colorUsingType:NSColorTypeComponentBased];
                if (c != nil && [c type] == NSColorTypeComponentBased) {
                    lightResolvedComp = 1;
                    NSColor *rgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                    if (rgb != nil) {
                        CGFloat r = 0, g = 0, b = 0, a = 0;
                        [rgb getRed:&r green:&g blue:&b alpha:&a];
                        lightLum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    }
                }
            }];
        }
        if (darkAqua != nil) {
            [darkAqua performAsCurrentDrawingAppearance:^{
                NSColor *c =
                    [[NSColor textBackgroundColor] colorUsingType:NSColorTypeComponentBased];
                if (c != nil && [c type] == NSColorTypeComponentBased) {
                    darkResolvedComp = 1;
                    NSColor *rgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                    if (rgb != nil) {
                        CGFloat r = 0, g = 0, b = 0, a = 0;
                        [rgb getRed:&r green:&g blue:&b alpha:&a];
                        darkLum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    }
                }
            }];
        }
        check_int("appearance_light_resolved_comp", lightResolvedComp, 1);
        check_int("appearance_dark_resolved_comp", darkResolvedComp, 1);
        check_int("appearance_light_brighter_than_dark",
                  (lightLum > 0.5 && darkLum >= 0.0 && darkLum < 0.5) ? 1 : 0, 1);

        /* 5. Pattern color */
        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:4
                                                    pixelsHigh:4
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                   bytesPerRow:16
                                                  bitsPerPixel:32];
        NSImage *patImg = [[NSImage alloc] initWithSize:NSMakeSize(4, 4)];
        if (rep != nil) {
            [patImg addRepresentation:rep];
            [rep release];
        }
        NSColor *pat = [NSColor colorWithPatternImage:patImg];
        [patImg release];

        check_int("pattern_nonnil", pat != nil ? 1 : 0, 1);
        if (pat != nil) {
            check_int("pattern_responds",
                      [pat respondsToSelector:@selector(colorUsingType:)] ? 1 : 0, 1);
            check_int("pattern_type", (long)[pat type], (long)NSColorTypePattern);
            NSColor *patSelf = [pat colorUsingType:NSColorTypePattern];
            check_int("pattern_to_pat_is_self", patSelf == pat ? 1 : 0, 1);
            check_int("pattern_to_comp_nil",
                      [pat colorUsingType:NSColorTypeComponentBased] == nil ? 1 : 0, 1);
            check_int("pattern_to_cat_nil", [pat colorUsingType:NSColorTypeCatalog] == nil ? 1 : 0,
                      1);
            check_int("pattern_to_invalid_nil", [pat colorUsingType:(NSColorType)99] == nil ? 1 : 0,
                      1);
        }

        /* 6. Alpha-derived component color */
        NSColor *semiRed = [[NSColor redColor] colorWithAlphaComponent:0.4];
        check_component_color("semi_red", semiRed);

        printf("FAILS=%d\n", g_fails);
        printf("P0-LIVE-23-NSCOLOR-TYPE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
