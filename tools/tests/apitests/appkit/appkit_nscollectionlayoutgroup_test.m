/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutGroup. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static NSCollectionLayoutSize *makeSize(CGFloat w, CGFloat h) {
    return [NSCollectionLayoutSize
        sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:w]
               heightDimension:[NSCollectionLayoutDimension absoluteDimension:h]];
}

int main(void) {
    @autoreleasepool {
        NSCollectionLayoutItem *item =
            [NSCollectionLayoutItem itemWithLayoutSize:makeSize(0.5, 44)];
        NSCollectionLayoutSize *groupSize = makeSize(1.0, 100);

        NSCollectionLayoutGroup *horizontal =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:groupSize subitems:@[ item ]];
        check([horizontal isKindOfClass:[NSCollectionLayoutItem class]], "group_is_item");
        check(horizontal.subitems.count == 1 && horizontal.subitems[0] != item &&
                  [horizontal.subitems[0] isEqual:item],
              "horizontal_subitems_copied_value");
        check(horizontal.layoutSize != groupSize &&
                  horizontal.layoutSize.heightDimension.dimension == 100 &&
                  [horizontal.layoutSize isEqual:groupSize],
              "layout_size_carried");
        check(horizontal.edgeSpacing != nil && horizontal.edgeSpacing.leading.spacing == 0 &&
                  horizontal.supplementaryItems != nil &&
                  horizontal.supplementaryItems.count == 0 && horizontal.contentInsets.top == 0 &&
                  horizontal.interItemSpacing != nil &&
                  horizontal.interItemSpacing.isFixedSpacing &&
                  horizontal.interItemSpacing.spacing == 0,
              "default_item_fields");

        NSCollectionLayoutGroup *vertical =
            [NSCollectionLayoutGroup verticalGroupWithLayoutSize:groupSize
                                                        subitems:@[ item, item ]];
        check(vertical.subitems.count == 2 && vertical.subitems[0] != item &&
                  vertical.subitems[1] != item && vertical.subitems[0] != vertical.subitems[1] &&
                  [vertical.subitems[0] isEqual:item],
              "vertical_subitems_copied_distinct");

        NSCollectionLayoutGroup *explicitHorizontal =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:groupSize subitem:item count:2];
        NSCollectionLayoutGroup *explicitVertical =
            [NSCollectionLayoutGroup verticalGroupWithLayoutSize:groupSize subitem:item count:2];
        NSCollectionLayoutItem *explicitHItem =
            (NSCollectionLayoutItem *)explicitHorizontal.subitems[0];
        NSCollectionLayoutItem *explicitVItem =
            (NSCollectionLayoutItem *)explicitVertical.subitems[0];
        check(explicitHorizontal.subitems.count == 1 && explicitHItem != item &&
                  explicitHItem.layoutSize.widthDimension.isFractionalWidth &&
                  explicitHItem.layoutSize.widthDimension.dimension == 0.5 &&
                  explicitHItem.layoutSize.heightDimension.dimension == 44 &&
                  explicitVertical.subitems.count == 1 && explicitVItem != item &&
                  explicitVItem.layoutSize.widthDimension.isFractionalWidth &&
                  explicitVItem.layoutSize.widthDimension.dimension == 0.5 &&
                  explicitVItem.layoutSize.heightDimension.isFractionalHeight &&
                  explicitVItem.layoutSize.heightDimension.dimension == 0.5 &&
                  ![explicitVItem isEqual:item],
              "explicit_count_groups_subitems_copied_and_normalized");

        horizontal.interItemSpacing = [NSCollectionLayoutSpacing fixedSpacing:8];
        check(horizontal.interItemSpacing.spacing == 8 &&
                  horizontal.interItemSpacing.isFixedSpacing,
              "inter_item_spacing_set");
        horizontal.contentInsets = NSDirectionalEdgeInsetsMake(0, 4, 0, 4);
        check(horizontal.contentInsets.leading == 4, "inherited_content_insets");

        NSCollectionLayoutGroup *copy = [horizontal copy];
        check(copy != nil && copy != horizontal &&
                  [copy isKindOfClass:[NSCollectionLayoutGroup class]],
              "copy_distinct_class");
        check(copy.subitems.count == 1 && copy.subitems != horizontal.subitems &&
                  copy.subitems[0] != horizontal.subitems[0] &&
                  [copy.subitems[0] isEqual:horizontal.subitems[0]] &&
                  copy.interItemSpacing.spacing == 8 && copy.contentInsets.leading == 4 &&
                  copy.layoutSize != horizontal.layoutSize &&
                  [copy.layoutSize isEqual:horizontal.layoutSize] &&
                  [copy.edgeSpacing isEqual:horizontal.edgeSpacing],
              "copy_preserves_state_with_copied_subitems");
        check([copy isEqual:horizontal], "copy_equal");

        NSCollectionLayoutGroup *same =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:makeSize(1.0, 100)
                                                          subitems:@[ [item copy] ]];
        same.interItemSpacing = [NSCollectionLayoutSpacing fixedSpacing:8];
        same.contentInsets = NSDirectionalEdgeInsetsMake(0, 4, 0, 4);
        check([same isEqual:horizontal], "equal_separate_groups_equal");

        NSCollectionLayoutGroup *differentCount =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:groupSize subitem:item count:2];
        NSCollectionLayoutGroup *differentCount2 =
            [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:groupSize subitem:item count:3];
        check(![differentCount isEqual:differentCount2], "different_count_unequal");

        same.interItemSpacing = [NSCollectionLayoutSpacing fixedSpacing:9];
        check(![same isEqual:horizontal], "different_spacing_unequal");
        same.interItemSpacing = [NSCollectionLayoutSpacing fixedSpacing:8];
        same.contentInsets = NSDirectionalEdgeInsetsMake(0, 5, 0, 4);
        check(![same isEqual:horizontal], "different_insets_unequal");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutGroup class], "NSCollectionLayoutGroup"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutgroup_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
