/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutSection. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_COLLECTION_LAYOUT_SECTION_GROUP_API
@interface NSCollectionLayoutSection (HostExtended)
@property (readonly) NSCollectionLayoutGroup *group;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static NSCollectionLayoutGroup *makeGroup(void) {
    NSCollectionLayoutSize *size = [NSCollectionLayoutSize
        sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1]
               heightDimension:[NSCollectionLayoutDimension absoluteDimension:44]];
    NSCollectionLayoutItem *item = [NSCollectionLayoutItem itemWithLayoutSize:size];
    return [NSCollectionLayoutGroup verticalGroupWithLayoutSize:size subitems:@[ item ]];
}

int main(void) {
    @autoreleasepool {
        NSCollectionLayoutGroup *group = makeGroup();
        NSCollectionLayoutSection *section = [NSCollectionLayoutSection sectionWithGroup:group];
        check(section != nil, "factory_non_nil");
        check([section isKindOfClass:[NSCollectionLayoutSection class]], "factory_class");
        check(section.group != group && [section.group isEqual:group], "group_copied_value");
        check(section.interGroupSpacing == 0, "default_inter_group_spacing");
        check(section.orthogonalScrollingBehavior ==
                  NSCollectionLayoutSectionOrthogonalScrollingBehaviorNone,
              "default_orthogonal_none");
        check(section.supplementariesFollowContentInsets, "default_supplementaries_follow_yes");
        check(section.boundarySupplementaryItems != nil &&
                  section.boundarySupplementaryItems.count == 0,
              "default_boundary_items_empty");
        check(section.decorationItems != nil && section.decorationItems.count == 0,
              "default_decoration_items_empty");
        check(section.contentInsets.top == 0 && section.contentInsets.leading == 0 &&
                  section.contentInsets.bottom == 0 && section.contentInsets.trailing == 0,
              "default_content_insets_zero");
        check(NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous == 1 &&
                  NSCollectionLayoutSectionOrthogonalScrollingBehaviorPaging == 3 &&
                  NSCollectionLayoutSectionOrthogonalScrollingBehaviorGroupPagingCentered == 5,
              "orthogonal_enum");

        section.interGroupSpacing = 12;
        section.orthogonalScrollingBehavior =
            NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous;
        section.supplementariesFollowContentInsets = NO;
        section.contentInsets = NSDirectionalEdgeInsetsMake(5, 6, 7, 8);
        check(section.interGroupSpacing == 12 &&
                  section.orthogonalScrollingBehavior ==
                      NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous &&
                  !section.supplementariesFollowContentInsets && section.contentInsets.top == 5 &&
                  section.contentInsets.trailing == 8,
              "scalar_and_inset_setters");

        NSCollectionLayoutSize *size = [NSCollectionLayoutSize
            sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1]
                   heightDimension:[NSCollectionLayoutDimension absoluteDimension:30]];
        NSCollectionLayoutBoundarySupplementaryItem *boundary =
            [NSCollectionLayoutBoundarySupplementaryItem
                boundarySupplementaryItemWithLayoutSize:size
                                            elementKind:@"header"
                                              alignment:NSRectAlignmentTop];
        NSMutableArray *boundaryArray = [NSMutableArray arrayWithObject:boundary];
        section.boundarySupplementaryItems = boundaryArray;
        [boundaryArray addObject:boundary];
        check(section.boundarySupplementaryItems.count == 1 &&
                  section.boundarySupplementaryItems != boundaryArray &&
                  ![section.boundarySupplementaryItems isKindOfClass:[NSMutableArray class]],
              "boundary_items_snapshot_copy");
        check(section.boundarySupplementaryItems[0] == boundary, "boundary_item_identity");

        NSCollectionLayoutDecorationItem *decoration =
            [NSCollectionLayoutDecorationItem backgroundDecorationItemWithElementKind:@"bg"];
        NSMutableArray *decorationArray = [NSMutableArray arrayWithObject:decoration];
        section.decorationItems = decorationArray;
        [decorationArray addObject:decoration];
        check(section.decorationItems.count == 1 && section.decorationItems != decorationArray &&
                  ![section.decorationItems isKindOfClass:[NSMutableArray class]],
              "decoration_items_snapshot_copy");

        BOOL invalidDecorationRaised = NO;
        @try {
            section.decorationItems = @[ [NSObject new] ];
        } @catch (NSException *exception) {
            invalidDecorationRaised = [exception.name isEqualToString:NSInvalidArgumentException];
        }
        check(invalidDecorationRaised, "invalid_decoration_item_raises");

        section.boundarySupplementaryItems = @[ [NSObject new] ];
        check(section.boundarySupplementaryItems.count == 1, "boundary_items_plain_object_allowed");
        section.boundarySupplementaryItems = @[ boundary ];

        NSCollectionLayoutSection *copy = [section copy];
        check(copy != nil && copy != section, "copy_distinct");
        check(copy.interGroupSpacing == 12 &&
                  copy.orthogonalScrollingBehavior ==
                      NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous &&
                  !copy.supplementariesFollowContentInsets && copy.contentInsets.leading == 6 &&
                  copy.contentInsets.trailing == 8,
              "copy_preserves_scalars_and_insets");
        check(copy.group != section.group && [copy.group isEqual:section.group],
              "copy_group_distinct_equal");
        check(copy.boundarySupplementaryItems == section.boundarySupplementaryItems &&
                  copy.boundarySupplementaryItems[0] == boundary,
              "copy_shares_boundary_array");
        check(copy.decorationItems != section.decorationItems &&
                  copy.decorationItems[0] != section.decorationItems[0] &&
                  [copy.decorationItems[0] isEqual:section.decorationItems[0]],
              "copy_copies_decoration_items");
        check([copy isEqual:section], "copy_equal");
        copy.interGroupSpacing = 13;
        check(![copy isEqual:section], "different_spacing_unequal");
        copy.interGroupSpacing = 12;
        copy.supplementariesFollowContentInsets = YES;
        check(![copy isEqual:section], "different_follow_unequal");
        copy.supplementariesFollowContentInsets = NO;
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutSection class],
                                       "NSCollectionLayoutSection"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutsection_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
