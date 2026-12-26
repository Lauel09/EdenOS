/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionLayoutEdgeSpacing edges and copying. */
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
        NSCollectionLayoutSpacing *leading = [NSCollectionLayoutSpacing fixedSpacing:2.0];
        NSCollectionLayoutSpacing *trailing = [NSCollectionLayoutSpacing flexibleSpacing:3.0];
        NSCollectionLayoutEdgeSpacing *edges =
            [NSCollectionLayoutEdgeSpacing spacingForLeading:leading
                                                         top:nil
                                                    trailing:trailing
                                                      bottom:nil];
        check(edges.leading == leading, "leading_stored");
        check(edges.top == nil, "top_nil");
        check(edges.trailing == trailing, "trailing_stored");
        check(edges.bottom == nil, "bottom_nil");
        check(edges.leading.isFixedSpacing && edges.leading.spacing == 2.0, "leading_kind_value");
        check(edges.trailing.isFlexibleSpacing && edges.trailing.spacing == 3.0,
              "trailing_kind_value");

        NSCollectionLayoutEdgeSpacing *copy = [edges copy];
        check([copy isKindOfClass:[NSCollectionLayoutEdgeSpacing class]] && copy != edges,
              "copy_new_instance");
        check(copy.leading == leading && copy.trailing == trailing && copy.top == nil &&
                  copy.bottom == nil,
              "copy_preserves_edges");

        NSCollectionLayoutEdgeSpacing *allNil =
            [NSCollectionLayoutEdgeSpacing spacingForLeading:nil top:nil trailing:nil bottom:nil];
        check(allNil != nil && allNil.leading == nil && allNil.top == nil &&
                  allNil.trailing == nil && allNil.bottom == nil,
              "all_edges_nil");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutEdgeSpacing class],
                                       "NSCollectionLayoutEdgeSpacing"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutedgespacing_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
