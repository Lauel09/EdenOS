/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionLayoutDecorationItem. */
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
        NSCollectionLayoutDecorationItem *item =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"bg"];
        check([item isKindOfClass:[NSCollectionLayoutItem class]], "is_collection_layout_item");
        check([item.elementKind isEqualToString:@"bg"], "element_kind");
        check(item.zIndex == 0, "z_index_default_zero");
        check(item.layoutSize != nil && item.layoutSize.widthDimension.isFractionalWidth &&
                  item.layoutSize.widthDimension.dimension == 1.0 &&
                  item.layoutSize.heightDimension.isFractionalHeight &&
                  item.layoutSize.heightDimension.dimension == 1.0,
              "default_fractional_unit_layout_size");
        check(item.contentInsets.top == 0 && item.contentInsets.leading == 0 &&
                  item.contentInsets.bottom == 0 && item.contentInsets.trailing == 0,
              "default_content_insets_zero");
        check(item.edgeSpacing == nil, "default_edge_spacing_nil");
        check(item.supplementaryItems != nil && item.supplementaryItems.count == 0,
              "default_supplementary_items_empty");

        item.zIndex = -1;
        item.contentInsets = NSDirectionalEdgeInsetsMake(2, 3, 4, 5);
        check(item.zIndex == -1, "z_index_set");
        check(item.contentInsets.top == 2 && item.contentInsets.leading == 3 &&
                  item.contentInsets.bottom == 4 && item.contentInsets.trailing == 5,
              "content_insets_set");

        NSCollectionLayoutDecorationItem *copy = [item copy];
        check(copy != nil && copy != item, "copy_distinct");
        check([copy.elementKind isEqualToString:@"bg"] && copy.zIndex == -1 &&
                  copy.contentInsets.leading == 3,
              "copy_preserves_state");
        check(copy.layoutSize != item.layoutSize && [copy.layoutSize isEqual:item.layoutSize],
              "copy_layout_size_distinct_equal");
        check(copy.edgeSpacing == nil && copy.supplementaryItems.count == 0,
              "copy_preserves_empty_defaults");

        NSCollectionLayoutDecorationItem *same =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"bg"];
        NSCollectionLayoutDecorationItem *differentKind =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"other"];
        check(![item isEqual:same], "different_state_unequal");
        check([copy isEqual:item], "copy_equal");
        check(![same isEqual:differentKind], "different_kind_unequal");
        same.zIndex = 3;
        check(![same isEqual:[NSCollectionLayoutDecorationItem
                                 backgroundDecorationItemWithElementKind:@"bg"]],
              "different_z_index_unequal");
        same.zIndex = 0;
        same.contentInsets = NSDirectionalEdgeInsetsMake(1, 1, 1, 1);
        check(![same isEqual:[NSCollectionLayoutDecorationItem
                                 backgroundDecorationItemWithElementKind:@"bg"]],
              "different_insets_unequal");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutDecorationItem class],
                                       "NSCollectionLayoutDecorationItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutdecorationitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
