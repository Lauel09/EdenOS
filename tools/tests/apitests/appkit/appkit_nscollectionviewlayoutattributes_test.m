/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionViewLayoutAttributes. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_LAYOUT_ATTRIBUTES_CENTER_API
@interface NSCollectionViewLayoutAttributes (HostExtended)
@property NSPoint center;
@property NSRect bounds;
@property (getter=isFloating) BOOL floating;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSIndexPath *path = [[NSIndexPath indexPathWithIndex:0] indexPathByAddingIndex:3];
        NSCollectionViewLayoutAttributes *attrs =
            [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:path];
        check(attrs != nil, "factory_non_nil");
        check(attrs.indexPath == path, "factory_index_path_identity");
        check(attrs.representedElementCategory == NSCollectionElementCategoryItem &&
                  attrs.representedElementKind == nil,
              "factory_item_category_kind");
        check(attrs.alpha == 1.0, "default_alpha_one");
        check(attrs.zIndex == 0, "default_z_index_zero");
        check(!attrs.isHidden, "default_hidden_no");
        check(!attrs.isFloating, "default_floating_no");
        check(NSIsEmptyRect(attrs.frame), "default_frame_zero");
        check(NSIsEmptyRect(attrs.bounds), "default_bounds_zero");
        check(attrs.size.width == 0 && attrs.size.height == 0, "default_size_zero");
        check(attrs.center.x == 0 && attrs.center.y == 0, "default_center_zero");

        attrs.frame = CGRectMake(10, 20, 100, 40);
        check(attrs.frame.origin.x == 10 && attrs.frame.origin.y == 20 && attrs.size.width == 100 &&
                  attrs.size.height == 40,
              "frame_set");
        check(attrs.center.x == 60 && attrs.center.y == 40, "center_derived_from_frame");
        check(CGRectEqualToRect(attrs.bounds, CGRectMake(0, 0, 100, 40)),
              "bounds_derived_from_frame");

        attrs.center = CGPointMake(200, 200);
        check(attrs.frame.origin.x == 150 && attrs.frame.origin.y == 180 &&
                  attrs.size.width == 100 && attrs.size.height == 40,
              "set_center_moves_frame_keeps_size");
        check(attrs.center.x == 200 && attrs.center.y == 200, "center_roundtrip");

        attrs.size = CGSizeMake(50, 60);
        check(attrs.center.x == 200 && attrs.center.y == 200 && attrs.frame.origin.x == 175 &&
                  attrs.frame.origin.y == 170 && attrs.size.width == 50 && attrs.size.height == 60,
              "set_size_keeps_center");

        attrs.bounds = CGRectMake(0, 0, 20, 30);
        check(attrs.center.x == 200 && attrs.center.y == 200 && attrs.frame.origin.x == 190 &&
                  attrs.frame.origin.y == 185 && attrs.size.width == 20 &&
                  attrs.size.height == 30 &&
                  CGRectEqualToRect(attrs.bounds, CGRectMake(0, 0, 20, 30)),
              "set_bounds_zero_origin_resizes_keeps_center");

        BOOL boundsOriginRaised = NO;
        @try {
            attrs.bounds = CGRectMake(1, 2, 20, 30);
        } @catch (NSException *exception) {
            boundsOriginRaised = [exception.name isEqualToString:NSInternalInconsistencyException];
        }
        check(boundsOriginRaised, "set_bounds_nonzero_origin_raises");

        attrs.alpha = 0.5;
        attrs.zIndex = 7;
        attrs.hidden = YES;
        attrs.floating = YES;
        check(attrs.alpha == 0.5 && attrs.zIndex == 7 && attrs.isHidden && attrs.isFloating,
              "scalar_and_flag_setters");

        NSCollectionViewLayoutAttributes *copy = [attrs copy];
        check(copy != nil && copy != attrs, "copy_distinct");
        check([copy isEqual:attrs], "copy_equal");
        check(copy.alpha == 0.5 && copy.zIndex == 7 && copy.isHidden && copy.isFloating &&
                  CGRectEqualToRect(copy.frame, attrs.frame) && copy.indexPath == attrs.indexPath,
              "copy_preserves_state_and_index_path_identity");
        copy.alpha = 0.1;
        check(attrs.alpha == 0.5, "copy_independent");

        NSCollectionViewLayoutAttributes *other = [attrs copy];
        other.alpha = 0.25;
        check(![other isEqual:attrs], "different_alpha_unequal");
        other.alpha = attrs.alpha;
        other.floating = NO;
        check(![other isEqual:attrs], "different_floating_unequal");
        other.floating = attrs.floating;
        other.hidden = NO;
        check(![other isEqual:attrs], "different_hidden_unequal");
        other.hidden = attrs.hidden;
        other.zIndex = 8;
        check(![other isEqual:attrs], "different_z_index_unequal");
        other.zIndex = attrs.zIndex;
        other.frame = CGRectMake(1, 1, 1, 1);
        check(![other isEqual:attrs], "different_frame_unequal");

        NSMutableString *kind = [NSMutableString stringWithString:@"header"];
        NSCollectionViewLayoutAttributes *supplementary =
            [NSCollectionViewLayoutAttributes layoutAttributesForSupplementaryViewOfKind:kind
                                                                           withIndexPath:path];
        [kind appendString:@"-changed"];
        check(supplementary.representedElementCategory ==
                      NSCollectionElementCategorySupplementaryView &&
                  [supplementary.representedElementKind isEqualToString:@"header"],
              "supplementary_kind_copied");
        NSCollectionViewLayoutAttributes *decoration =
            [NSCollectionViewLayoutAttributes layoutAttributesForDecorationViewOfKind:@"bg"
                                                                        withIndexPath:path];
        check(decoration.representedElementCategory == NSCollectionElementCategoryDecorationView &&
                  [decoration.representedElementKind isEqualToString:@"bg"],
              "decoration_kind");
    }
    check(appkit_type_encoding_matches([NSCollectionViewLayoutAttributes class],
                                       "NSCollectionViewLayoutAttributes"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionviewlayoutattributes_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
