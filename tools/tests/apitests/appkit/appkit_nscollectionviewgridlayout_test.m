/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionViewGridLayout configuration values. */
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int close_enough(CGFloat a, CGFloat b) {
    return fabs((double)a - (double)b) < 1e-9;
}

int main(void) {
    @autoreleasepool {
        NSCollectionViewGridLayout *grid = [[NSCollectionViewGridLayout alloc] init];
        check([grid isKindOfClass:[NSCollectionViewLayout class]], "is_collection_view_layout");
        check(grid.maximumNumberOfRows == 0 && grid.maximumNumberOfColumns == 0,
              "default_rows_and_columns_zero");
        check(NSEqualSizes(grid.minimumItemSize, NSZeroSize) &&
                  NSEqualSizes(grid.maximumItemSize, NSZeroSize),
              "default_item_sizes_zero");
        check(grid.margins.top == 0 && grid.margins.left == 0 && grid.margins.bottom == 0 &&
                  grid.margins.right == 0,
              "default_margins_zero");
        check(close_enough(grid.minimumInteritemSpacing, 0) &&
                  close_enough(grid.minimumLineSpacing, 0),
              "default_spacings_zero");
        check(grid.backgroundColors.count == 0, "default_background_colors_empty");

        grid.maximumNumberOfRows = 3;
        grid.maximumNumberOfColumns = 4;
        check(grid.maximumNumberOfRows == 3 && grid.maximumNumberOfColumns == 4,
              "rows_and_columns_set");
        grid.minimumItemSize = NSMakeSize(40, 50);
        check(close_enough(grid.minimumItemSize.width, 40) &&
                  close_enough(grid.minimumItemSize.height, 50),
              "minimum_item_size_set");
        grid.maximumItemSize = NSMakeSize(100, 110);
        check(close_enough(grid.maximumItemSize.width, 100) &&
                  close_enough(grid.maximumItemSize.height, 110),
              "maximum_item_size_set");

        NSEdgeInsets margins = {1, 2, 3, 4};
        grid.margins = margins;
        check(grid.margins.top == 1 && grid.margins.left == 2 && grid.margins.bottom == 3 &&
                  grid.margins.right == 4,
              "margins_set");
        grid.minimumInteritemSpacing = 5;
        grid.minimumLineSpacing = 6;
        check(close_enough(grid.minimumInteritemSpacing, 5) &&
                  close_enough(grid.minimumLineSpacing, 6),
              "spacings_set");

        NSMutableArray *colors = [@[ @"a", @"b" ] mutableCopy];
        grid.backgroundColors = colors;
        [colors addObject:@"c"];
        check(grid.backgroundColors.count == 2, "background_colors_is_snapshot_copy");
    }
    printf("SUMMARY appkit_nscollectionviewgridlayout_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
