/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSImageSymbolConfiguration. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"
#include <float.h>

#ifndef EDEN_IMAGE_SYMBOL_CONFIG_API
@interface NSImageSymbolConfiguration (HostExtended)
- (CGFloat)pointSize;
- (NSFontWeight)weight;
- (NSImageSymbolScale)scale;
- (BOOL)prefersMulticolor;
- (NSArray *)colors;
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
        NSImageSymbolConfiguration *full =
            [NSImageSymbolConfiguration configurationWithPointSize:18
                                                            weight:0.4
                                                             scale:NSImageSymbolScaleLarge];
        check([full pointSize] == 18.0, "full_point_size");
        check([full weight] == 0.4, "full_weight");
        check([full scale] == NSImageSymbolScaleLarge, "full_scale");
        check(![full prefersMulticolor], "full_not_multicolor");
        check([full colors] == nil, "full_colors_nil");

        NSImageSymbolConfiguration *pointWeight =
            [NSImageSymbolConfiguration configurationWithPointSize:18 weight:0.4];
        check([pointWeight pointSize] == 18.0 && [pointWeight weight] == 0.4 &&
                  [pointWeight scale] == (NSImageSymbolScale)-1 && ![pointWeight prefersMulticolor],
              "point_weight_default_scale_sentinel");

        NSImageSymbolConfiguration *scaleOnly =
            [NSImageSymbolConfiguration configurationWithScale:NSImageSymbolScaleSmall];
        check([scaleOnly pointSize] == 0.0 && [scaleOnly weight] == DBL_MAX &&
                  [scaleOnly scale] == NSImageSymbolScaleSmall && ![scaleOnly prefersMulticolor] &&
                  [scaleOnly colors] == nil,
              "scale_only_defaults");

        NSImageSymbolConfiguration *multicolor =
            [NSImageSymbolConfiguration configurationPreferringMulticolor];
        check([multicolor pointSize] == 0.0 && [multicolor weight] == DBL_MAX &&
                  [multicolor scale] == (NSImageSymbolScale)-1 && [multicolor prefersMulticolor] &&
                  [multicolor colors] == nil,
              "multicolor_defaults");

        NSImageSymbolConfiguration *bare = [[NSImageSymbolConfiguration alloc] init];
        check([bare pointSize] == 0.0 && [bare weight] == DBL_MAX &&
                  [bare scale] == (NSImageSymbolScale)-1 && ![bare prefersMulticolor] &&
                  [bare colors] == nil,
              "bare_init_defaults");

        NSColor *red = [NSColor redColor];
        NSColor *green = [NSColor greenColor];
        NSImageSymbolConfiguration *hierarchical =
            [NSImageSymbolConfiguration configurationWithHierarchicalColor:red];
        NSArray *hierarchicalColors = [hierarchical colors];
        check(hierarchicalColors.count == 1 && hierarchicalColors[0] == red,
              "hierarchical_color_colors_identity");

        NSImageSymbolConfiguration *palette = [NSImageSymbolConfiguration
            configurationWithPaletteColors:@[ red, [NSColor blueColor] ]];
        NSArray *paletteColors = [palette colors];
        check(paletteColors.count == 2 && [paletteColors[0] isEqual:red] &&
                  [paletteColors[1] isEqual:[NSColor blueColor]],
              "palette_colors_stored");

        NSImageSymbolConfiguration *merged = [full configurationByApplyingConfiguration:scaleOnly];
        check([merged pointSize] == 18.0 && [merged weight] == 0.4 &&
                  [merged scale] == NSImageSymbolScaleSmall && ![merged prefersMulticolor],
              "apply_scale_keeps_point_weight");
        check([full scale] == NSImageSymbolScaleLarge, "apply_does_not_mutate_original");

        NSImageSymbolConfiguration *mergedMulticolor =
            [full configurationByApplyingConfiguration:multicolor];
        check([mergedMulticolor prefersMulticolor] && [mergedMulticolor pointSize] == 18.0 &&
                  [mergedMulticolor weight] == 0.4 &&
                  [mergedMulticolor scale] == NSImageSymbolScaleLarge,
              "apply_multicolor_keeps_point_weight_scale");

        NSImageSymbolConfiguration *greenPalette =
            [NSImageSymbolConfiguration configurationWithPaletteColors:@[ green ]];
        NSImageSymbolConfiguration *hierThenPalette =
            [hierarchical configurationByApplyingConfiguration:greenPalette];
        check([hierThenPalette colors].count == 1 && [[hierThenPalette colors][0] isEqual:green],
              "apply_palette_replaces_colors");
        NSImageSymbolConfiguration *paletteThenHier =
            [greenPalette configurationByApplyingConfiguration:hierarchical];
        check([paletteThenHier colors].count == 1 && [[paletteThenHier colors][0] isEqual:red],
              "apply_hierarchical_replaces_colors");

        NSImageSymbolConfiguration *same =
            [NSImageSymbolConfiguration configurationWithPointSize:18
                                                            weight:0.4
                                                             scale:NSImageSymbolScaleLarge];
        NSImageSymbolConfiguration *copy = [full copy];
        check(copy != full && [copy isEqual:full], "copy_distinct_equal");
        check([full isEqual:same] && [full isEqual:copy], "equal_values_equal");
        check(![full isEqual:[NSImageSymbolConfiguration
                                 configurationWithPointSize:19
                                                     weight:0.4
                                                      scale:NSImageSymbolScaleLarge]],
              "different_point_unequal");
        check(![full isEqual:[NSImageSymbolConfiguration
                                 configurationWithPointSize:18
                                                     weight:0.5
                                                      scale:NSImageSymbolScaleLarge]],
              "different_weight_unequal");
        check(![full isEqual:[NSImageSymbolConfiguration
                                 configurationWithPointSize:18
                                                     weight:0.4
                                                      scale:NSImageSymbolScaleMedium]],
              "different_scale_unequal");
        check(![full isEqual:[full configurationByApplyingConfiguration:multicolor]],
              "different_multicolor_unequal");
        check(![hierarchical isEqual:[NSImageSymbolConfiguration
                                         configurationWithHierarchicalColor:[NSColor blueColor]]],
              "different_hierarchical_color_unequal");
        check(![hierarchical
                  isEqual:[NSImageSymbolConfiguration configurationWithPaletteColors:@[ red ]]],
              "hierarchical_and_palette_unequal");
        check(![hierarchical isEqual:palette], "hierarchical_and_different_palette_unequal");
    }
    check(appkit_type_encoding_matches([NSImageSymbolConfiguration class],
                                       "NSImageSymbolConfiguration"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsimagesymbolconfiguration_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
