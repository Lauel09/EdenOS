/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionLayoutSize storage and copying. */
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
        NSCollectionLayoutDimension *width =
            [NSCollectionLayoutDimension fractionalWidthDimension:1.0];
        NSCollectionLayoutDimension *height = [NSCollectionLayoutDimension absoluteDimension:44.0];
        NSCollectionLayoutSize *size = [NSCollectionLayoutSize sizeWithWidthDimension:width
                                                                      heightDimension:height];
        check(size.widthDimension == width, "width_same_object");
        check(size.heightDimension == height, "height_same_object");
        check(size.widthDimension.isFractionalWidth && size.heightDimension.isAbsolute,
              "dimensions_kind_exposed");
        check(size.heightDimension.dimension == 44.0, "height_value");

        NSCollectionLayoutSize *copy = [size copy];
        check([copy isKindOfClass:[NSCollectionLayoutSize class]] && copy != size,
              "copy_new_instance");
        check(copy.widthDimension == width && copy.heightDimension == height,
              "copy_shares_immutable_dimensions");
        check(copy.widthDimension.dimension == 1.0 && copy.heightDimension.dimension == 44.0,
              "copy_preserves_dimensions");

        NSCollectionLayoutSize *other = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension estimatedDimension:12.0]
                   heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:0.5]];
        check(other.widthDimension.isEstimated && other.widthDimension.dimension == 12.0 &&
                  other.heightDimension.isFractionalHeight &&
                  other.heightDimension.dimension == 0.5,
              "estimated_fractional_height_size");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutSize class], "NSCollectionLayoutSize"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutsize_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
