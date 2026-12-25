/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutSupplementaryItem. */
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
        NSCollectionLayoutSize *size = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension absoluteDimension:20]
                   heightDimension:[NSCollectionLayoutDimension absoluteDimension:20]];
        NSCollectionLayoutAnchor *container = [NSCollectionLayoutAnchor
            layoutAnchorWithEdges:NSDirectionalRectEdgeTop | NSDirectionalRectEdgeTrailing];

        NSCollectionLayoutSupplementaryItem *item =
            [NSCollectionLayoutSupplementaryItem supplementaryItemWithLayoutSize:size
                                                                     elementKind:@"badge"
                                                                 containerAnchor:container];
        check([item isKindOfClass:[NSCollectionLayoutItem class]], "is_collection_layout_item");
        check([item.elementKind isEqualToString:@"badge"], "element_kind");
        check(item.containerAnchor == container, "container_anchor_identity");
        check(item.itemAnchor == nil, "item_anchor_nil");
        check(item.zIndex == 1, "z_index_default_one");
        check(item.layoutSize != nil && item.layoutSize != size &&
                  item.layoutSize.widthDimension.dimension == 20 && [item.layoutSize isEqual:size],
              "layout_size_copied_value");
        check(item.contentInsets.top == 0 && item.contentInsets.leading == 0 &&
                      item.contentInsets.bottom == 0 && item.contentInsets.trailing == 0 ||
                  (item.contentInsets.top == 0 && item.contentInsets.leading == 0),
              "content_insets_zero");
        check(item.edgeSpacing != nil && item.edgeSpacing.leading.isFixedSpacing &&
                  item.edgeSpacing.leading.spacing == 0 &&
                  item.edgeSpacing.leading == item.edgeSpacing.top &&
                  item.edgeSpacing.top == item.edgeSpacing.trailing &&
                  item.edgeSpacing.trailing == item.edgeSpacing.bottom,
              "default_zero_edge_spacing");
        check(item.supplementaryItems != nil && item.supplementaryItems.count == 0,
              "default_supplementary_items_empty");

        item.zIndex = 5;
        check(item.zIndex == 5, "z_index_set");

        NSCollectionLayoutAnchor *itemAnchor =
            [NSCollectionLayoutAnchor layoutAnchorWithEdges:NSDirectionalRectEdgeBottom];
        NSCollectionLayoutSupplementaryItem *withItemAnchor =
            [NSCollectionLayoutSupplementaryItem supplementaryItemWithLayoutSize:size
                                                                     elementKind:@"footer"
                                                                 containerAnchor:container
                                                                      itemAnchor:itemAnchor];
        check(withItemAnchor.itemAnchor == itemAnchor &&
                  withItemAnchor.containerAnchor == container,
              "item_anchor_identity_stored");

        NSCollectionLayoutAnchor *nilAnchor = nil;
        NSCollectionLayoutSupplementaryItem *nilAnchorItem =
            [NSCollectionLayoutSupplementaryItem supplementaryItemWithLayoutSize:size
                                                                     elementKind:@"none"
                                                                 containerAnchor:nilAnchor];
        check(nilAnchorItem != nil && nilAnchorItem.containerAnchor == nil,
              "nil_container_anchor_allowed");

        NSCollectionLayoutSupplementaryItem *copy = [item copy];
        check(copy != nil && copy != item, "copy_distinct");
        check([copy.elementKind isEqualToString:@"badge"] && copy.zIndex == 5 &&
                  copy.containerAnchor == container && copy.itemAnchor == nil,
              "copy_preserves_state_and_anchor_identity");
        check(copy.layoutSize != item.layoutSize && [copy.layoutSize isEqual:item.layoutSize],
              "copy_layout_size_distinct_equal");
        check(copy.edgeSpacing != item.edgeSpacing && [copy.edgeSpacing isEqual:item.edgeSpacing],
              "copy_edge_spacing_distinct_equal");

        NSCollectionLayoutSupplementaryItem *same =
            [NSCollectionLayoutSupplementaryItem supplementaryItemWithLayoutSize:size
                                                                     elementKind:@"badge"
                                                                 containerAnchor:container];
        same.zIndex = 5;
        check([same isEqual:item], "equal_values_equal");
        check([copy isEqual:item], "copy_equal");
        check(![withItemAnchor isEqual:item], "different_kind_unequal");
        same.zIndex = 6;
        check(![same isEqual:item], "different_z_index_unequal");
        same.zIndex = 5;
        same.zIndex = 5;
        NSCollectionLayoutSupplementaryItem *otherSize = [NSCollectionLayoutSupplementaryItem
            supplementaryItemWithLayoutSize:[NSCollectionLayoutSize
                                                sizeWithWidthDimension:[NSCollectionLayoutDimension
                                                                           absoluteDimension:30]
                                                       heightDimension:[NSCollectionLayoutDimension
                                                                           absoluteDimension:20]]
                                elementKind:@"badge"
                            containerAnchor:container];
        otherSize.zIndex = 5;
        check(![otherSize isEqual:item], "different_size_unequal");
        NSCollectionLayoutSupplementaryItem *otherAnchor = [NSCollectionLayoutSupplementaryItem
            supplementaryItemWithLayoutSize:size
                                elementKind:@"badge"
                            containerAnchor:[NSCollectionLayoutAnchor
                                                layoutAnchorWithEdges:NSDirectionalRectEdgeBottom]];
        otherAnchor.zIndex = 5;
        check(![otherAnchor isEqual:item], "different_container_anchor_unequal");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutSupplementaryItem class],
                                       "NSCollectionLayoutSupplementaryItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutsupplementaryitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
