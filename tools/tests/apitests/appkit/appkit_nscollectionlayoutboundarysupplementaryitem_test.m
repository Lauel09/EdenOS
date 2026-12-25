/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutBoundarySupplementaryItem. */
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
            sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1]
                   heightDimension:[NSCollectionLayoutDimension absoluteDimension:30]];
        NSCollectionLayoutBoundarySupplementaryItem *item =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentTop];
        check([item isKindOfClass:[NSCollectionLayoutSupplementaryItem class]] &&
                  [item isKindOfClass:[NSCollectionLayoutItem class]],
              "inheritance");
        check([item.elementKind isEqualToString:@"header"], "element_kind");
        check(item.alignment == NSRectAlignmentTop, "alignment");
        check(item.offset.x == 0 && item.offset.y == 0, "offset_zero");
        check(item.extendsBoundary, "extends_boundary_default_yes");
        check(!item.pinToVisibleBounds, "pin_to_visible_default_no");
        check(item.zIndex == 1, "z_index_default_one");
        check(item.layoutSize != size && item.layoutSize.heightDimension.dimension == 30 &&
                  [item.layoutSize isEqual:size],
              "layout_size_copied");
        check(item.contentInsets.top == 0 && item.contentInsets.leading == 0 &&
                  item.contentInsets.bottom == 0 && item.contentInsets.trailing == 0,
              "content_insets_zero");
        check(item.edgeSpacing != nil && item.edgeSpacing.leading.isFixedSpacing &&
                  item.edgeSpacing.leading.spacing == 0,
              "default_zero_edge_spacing");
        check(item.supplementaryItems != nil && item.supplementaryItems.count == 0,
              "supplementary_items_empty");
        check(item.containerAnchor == nil && item.itemAnchor == nil, "anchors_nil_default");

        check(NSRectAlignmentLeading == 3 && NSRectAlignmentTrailing == 7 &&
                  NSRectAlignmentTopTrailing == 8,
              "ns_rect_alignment_enum");

        NSCollectionLayoutBoundarySupplementaryItem *offsetItem =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"footer"
                                              alignment:NSRectAlignmentBottom
                                         absoluteOffset:CGPointMake(0, -4)];
        check([offsetItem.elementKind isEqualToString:@"footer"] &&
                  offsetItem.alignment == NSRectAlignmentBottom && offsetItem.offset.x == 0 &&
                  offsetItem.offset.y == -4 && offsetItem.zIndex == 1 &&
                  offsetItem.extendsBoundary && !offsetItem.pinToVisibleBounds,
              "offset_variant_stored");

        item.pinToVisibleBounds = YES;
        item.extendsBoundary = NO;
        check(item.pinToVisibleBounds && !item.extendsBoundary, "setters");

        NSCollectionLayoutBoundarySupplementaryItem *copy = [item copy];
        check(copy != nil && copy != item &&
                  [copy isKindOfClass:[NSCollectionLayoutBoundarySupplementaryItem class]],
              "copy_distinct_class");
        check([copy.elementKind isEqualToString:@"header"] && copy.pinToVisibleBounds &&
                  !copy.extendsBoundary && copy.alignment == NSRectAlignmentTop && copy.zIndex == 1,
              "copy_preserves_state");
        check(copy.layoutSize != item.layoutSize && [copy.layoutSize isEqual:item.layoutSize] &&
                  copy.edgeSpacing != item.edgeSpacing &&
                  [copy.edgeSpacing isEqual:item.edgeSpacing],
              "copy_own_value_objects");
        check([copy isEqual:item], "copy_equal");

        NSCollectionLayoutBoundarySupplementaryItem *same =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentTop];
        check(![same isEqual:item], "different_flags_unequal");
        same.pinToVisibleBounds = YES;
        same.extendsBoundary = NO;
        check([same isEqual:item], "equal_values_equal");
        same.pinToVisibleBounds = NO;
        check(![same isEqual:item], "different_pin_unequal");
        same.pinToVisibleBounds = YES;
        same.extendsBoundary = YES;
        check(![same isEqual:item], "different_extends_unequal");
        same.extendsBoundary = NO;
        NSCollectionLayoutBoundarySupplementaryItem *differentAlign =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentBottom];
        differentAlign.pinToVisibleBounds = YES;
        differentAlign.extendsBoundary = NO;
        check(![differentAlign isEqual:item], "different_alignment_unequal");
        NSCollectionLayoutBoundarySupplementaryItem *differentOffset =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentTop
                                         absoluteOffset:CGPointMake(1, 0)];
        differentOffset.pinToVisibleBounds = YES;
        differentOffset.extendsBoundary = NO;
        check(![differentOffset isEqual:item], "different_offset_unequal");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutBoundarySupplementaryItem class],
                                       "NSCollectionLayoutBoundarySupplementaryItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutboundarysupplementaryitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
