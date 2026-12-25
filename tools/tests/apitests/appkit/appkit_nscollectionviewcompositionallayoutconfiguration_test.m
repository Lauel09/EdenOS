/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionViewCompositionalLayoutConfiguration. */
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
        NSCollectionViewCompositionalLayoutConfiguration *config =
            [[NSCollectionViewCompositionalLayoutConfiguration alloc] init];
        check(config != nil, "init_non_nil");
        check(config.scrollDirection == NSCollectionViewScrollDirectionVertical,
              "default_scroll_direction_vertical");
        check(config.interSectionSpacing == 0.0, "default_inter_section_spacing");
        check(config.boundarySupplementaryItems == nil, "default_boundary_items_nil");

        config.scrollDirection = NSCollectionViewScrollDirectionHorizontal;
        config.interSectionSpacing = 20.0;
        NSCollectionLayoutSize *size = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1]
                   heightDimension:[NSCollectionLayoutDimension absoluteDimension:30]];
        NSCollectionLayoutBoundarySupplementaryItem *boundary =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentTop];
        NSMutableArray *array = [NSMutableArray arrayWithObject:boundary];
        config.boundarySupplementaryItems = array;
        [array addObject:boundary];
        check(config.boundarySupplementaryItems.count == 1 &&
                  config.boundarySupplementaryItems != array &&
                  ![config.boundarySupplementaryItems isKindOfClass:[NSMutableArray class]],
              "boundary_items_snapshot_copy");
        check(config.boundarySupplementaryItems[0] == boundary, "boundary_item_identity");

        NSCollectionViewCompositionalLayoutConfiguration *copy = [config copy];
        check(copy != nil && copy != config, "copy_distinct");
        check(copy.scrollDirection == NSCollectionViewScrollDirectionHorizontal &&
                  copy.interSectionSpacing == 20.0,
              "copy_preserves_scalars");
        check(copy.boundarySupplementaryItems == config.boundarySupplementaryItems &&
                  copy.boundarySupplementaryItems[0] == boundary,
              "copy_shares_immutable_boundary_array");
        check(![copy isEqual:config], "copy_identity_inequality");

        config.boundarySupplementaryItems = nil;
        check(config.boundarySupplementaryItems == nil, "nil_boundary_items_allowed");
        NSCollectionViewCompositionalLayoutConfiguration *nilCopy = [config copy];
        check(nilCopy.boundarySupplementaryItems != nil &&
                  nilCopy.boundarySupplementaryItems.count == 0 &&
                  nilCopy.interSectionSpacing == 20.0,
              "copy_of_nil_boundary_items_becomes_empty");
    }
    check(appkit_type_encoding_matches([NSCollectionViewCompositionalLayoutConfiguration class],
                                       "NSCollectionViewCompositionalLayoutConfiguration"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionviewcompositionallayoutconfiguration_test fails=%d\n",
           g_fails);
    return g_fails == 0 ? 0 : 1;
}
