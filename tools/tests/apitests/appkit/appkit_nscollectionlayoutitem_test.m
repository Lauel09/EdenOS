/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutItem and value equality. */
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
        NSCollectionLayoutSize *size = makeSize(1.0, 44.0);
        NSCollectionLayoutItem *item = [NSCollectionLayoutItem itemWithLayoutSize:size];
        check(item.layoutSize != nil && item.layoutSize != size &&
                  item.layoutSize.widthDimension.isFractionalWidth &&
                  item.layoutSize.heightDimension.dimension == 44,
              "layout_size_copied_value");
        check(item.contentInsets.top == 0 && item.contentInsets.leading == 0 &&
                  item.contentInsets.bottom == 0 && item.contentInsets.trailing == 0,
              "content_insets_zero_default");
        check(item.supplementaryItems != nil && item.supplementaryItems.count == 0,
              "supplementary_items_empty_default");
        check(item.edgeSpacing != nil && item.edgeSpacing.leading.isFixedSpacing &&
                  item.edgeSpacing.leading.spacing == 0 &&
                  item.edgeSpacing.leading == item.edgeSpacing.top &&
                  item.edgeSpacing.top == item.edgeSpacing.trailing &&
                  item.edgeSpacing.trailing == item.edgeSpacing.bottom,
              "default_zero_edge_spacing");

        item.contentInsets = NSDirectionalEdgeInsetsMake(1, 2, 3, 4);
        NSCollectionLayoutEdgeSpacing *spacing = [NSCollectionLayoutEdgeSpacing
            spacingForLeading:[NSCollectionLayoutSpacing fixedSpacing:2]
                          top:nil
                     trailing:nil
                       bottom:nil];
        item.edgeSpacing = spacing;
        check(item.contentInsets.top == 1 && item.contentInsets.leading == 2 &&
                  item.contentInsets.bottom == 3 && item.contentInsets.trailing == 4,
              "content_insets_set");
        check(item.edgeSpacing != spacing && [item.edgeSpacing isEqual:spacing] &&
                  item.edgeSpacing.leading.spacing == 2,
              "edge_spacing_copied_value");

        NSCollectionLayoutSupplementaryItem *supplementary =
            [NSCollectionLayoutSupplementaryItem supplementaryItemWithLayoutSize:size
                                                                     elementKind:@"badge"
                                                                 containerAnchor:nil];
        NSCollectionLayoutItem *withSupplementary =
            [NSCollectionLayoutItem itemWithLayoutSize:size supplementaryItems:@[ supplementary ]];
        check(withSupplementary.supplementaryItems.count == 1 &&
                  withSupplementary.supplementaryItems[0] == supplementary,
              "supplementary_items_factory");
        check([NSCollectionLayoutItem itemWithLayoutSize:size supplementaryItems:(NSArray *)nil]
                      .supplementaryItems == nil,
              "nil_supplementary_items_stays_nil");

        NSCollectionLayoutItem *copy = [item copy];
        check(copy != nil && copy != item, "copy_distinct");
        check(copy.contentInsets.leading == 2 && copy.contentInsets.bottom == 3 &&
                  [copy.edgeSpacing isEqual:item.edgeSpacing] &&
                  copy.edgeSpacing != item.edgeSpacing &&
                  [copy.layoutSize isEqual:item.layoutSize] && copy.layoutSize != item.layoutSize,
              "copy_preserves_state_with_own_values");
        check([copy isEqual:item], "copy_equal");

        NSCollectionLayoutItem *same =
            [NSCollectionLayoutItem itemWithLayoutSize:makeSize(1.0, 44.0)];
        same.contentInsets = NSDirectionalEdgeInsetsMake(1, 2, 3, 4);
        same.edgeSpacing = spacing;
        check([same isEqual:item], "equal_separate_items_equal");
        check([[NSCollectionLayoutItem itemWithLayoutSize:size]
                  isEqual:[NSCollectionLayoutItem itemWithLayoutSize:makeSize(1.0, 44.0)]],
              "default_items_equal");
        check(![[NSCollectionLayoutItem itemWithLayoutSize:size]
                  isEqual:[NSCollectionLayoutItem itemWithLayoutSize:makeSize(1.0, 45.0)]],
              "different_size_unequal");
        same.contentInsets = NSDirectionalEdgeInsetsMake(9, 2, 3, 4);
        check(![same isEqual:item], "different_insets_unequal");
        same.contentInsets = NSDirectionalEdgeInsetsMake(1, 2, 3, 4);
        same.edgeSpacing = nil;
        check(![same isEqual:item], "different_edge_spacing_unequal");
        same.edgeSpacing = spacing;
        NSCollectionLayoutItem *withSuppMatchingFields =
            [NSCollectionLayoutItem itemWithLayoutSize:size supplementaryItems:@[ supplementary ]];
        withSuppMatchingFields.contentInsets = NSDirectionalEdgeInsetsMake(1, 2, 3, 4);
        withSuppMatchingFields.edgeSpacing = spacing;
        check(![withSuppMatchingFields isEqual:item], "different_supplementary_items_unequal");

        NSCollectionLayoutDimension *d1 = [NSCollectionLayoutDimension absoluteDimension:20];
        NSCollectionLayoutDimension *d2 = [NSCollectionLayoutDimension absoluteDimension:20];
        NSCollectionLayoutDimension *d3 = [NSCollectionLayoutDimension estimatedDimension:20];
        check([d1 isEqual:d2] && ![d1 isEqual:d3], "dimension_equality");

        NSCollectionLayoutSize *s1 = makeSize(0.5, 30);
        NSCollectionLayoutSize *s2 = makeSize(0.5, 30);
        NSCollectionLayoutSize *s3 = makeSize(0.75, 30);
        check([s1 isEqual:s2] && ![s1 isEqual:s3], "size_equality");

        NSCollectionLayoutSpacing *f1 = [NSCollectionLayoutSpacing fixedSpacing:4];
        NSCollectionLayoutSpacing *f2 = [NSCollectionLayoutSpacing fixedSpacing:4];
        NSCollectionLayoutSpacing *fl = [NSCollectionLayoutSpacing flexibleSpacing:4];
        check([f1 isEqual:f2] && ![f1 isEqual:fl], "spacing_equality");

        NSCollectionLayoutEdgeSpacing *e1 = [NSCollectionLayoutEdgeSpacing
            spacingForLeading:[NSCollectionLayoutSpacing fixedSpacing:2]
                          top:nil
                     trailing:nil
                       bottom:nil];
        NSCollectionLayoutEdgeSpacing *e2 = [NSCollectionLayoutEdgeSpacing
            spacingForLeading:[NSCollectionLayoutSpacing fixedSpacing:2]
                          top:nil
                     trailing:nil
                       bottom:nil];
        NSCollectionLayoutEdgeSpacing *e3 = [NSCollectionLayoutEdgeSpacing
            spacingForLeading:[NSCollectionLayoutSpacing fixedSpacing:3]
                          top:nil
                     trailing:nil
                       bottom:nil];
        check([e1 isEqual:e2] && ![e1 isEqual:e3], "edge_spacing_equality");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutItem class], "NSCollectionLayoutItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
