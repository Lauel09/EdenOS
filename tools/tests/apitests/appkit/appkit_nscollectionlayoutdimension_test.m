/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionLayoutDimension kinds and copying. */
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
        NSCollectionLayoutDimension *fractionalWidth =
            [NSCollectionLayoutDimension fractionalWidthDimension:0.5];
        check(fractionalWidth.isFractionalWidth && !fractionalWidth.isFractionalHeight &&
                  !fractionalWidth.isAbsolute && !fractionalWidth.isEstimated,
              "fractional_width_exclusive");
        check(fractionalWidth.dimension == 0.5, "fractional_width_value");

        NSCollectionLayoutDimension *fractionalHeight =
            [NSCollectionLayoutDimension fractionalHeightDimension:0.25];
        check(fractionalHeight.isFractionalHeight && !fractionalHeight.isFractionalWidth,
              "fractional_height_kind");
        check(fractionalHeight.dimension == 0.25, "fractional_height_value");

        NSCollectionLayoutDimension *absolute =
            [NSCollectionLayoutDimension absoluteDimension:-3.0];
        check(absolute.isAbsolute && !absolute.isEstimated, "absolute_kind");
        check(absolute.dimension == -3.0, "absolute_negative_value");

        NSCollectionLayoutDimension *estimated =
            [NSCollectionLayoutDimension estimatedDimension:0.0];
        check(estimated.isEstimated && !estimated.isAbsolute, "estimated_kind");
        check(estimated.dimension == 0.0, "estimated_zero_value");

        NSCollectionLayoutDimension *absoluteCopy = [absolute copy];
        check([absoluteCopy isKindOfClass:[NSCollectionLayoutDimension class]] &&
                  absoluteCopy != absolute,
              "copy_new_instance");
        check(absoluteCopy.isAbsolute && absoluteCopy.dimension == -3.0,
              "copy_preserves_kind_value");

        NSCollectionLayoutDimension *widthCopy = [fractionalWidth copy];
        check(widthCopy.isFractionalWidth && widthCopy.dimension == 0.5, "copy_fractional_width");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutDimension class],
                                       "NSCollectionLayoutDimension"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutdimension_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
