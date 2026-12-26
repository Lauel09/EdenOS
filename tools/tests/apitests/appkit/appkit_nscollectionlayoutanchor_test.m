/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCollectionLayoutAnchor. */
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
        check(NSDirectionalRectEdgeTop == 1 && NSDirectionalRectEdgeLeading == 2 &&
                  NSDirectionalRectEdgeBottom == 4 && NSDirectionalRectEdgeTrailing == 8,
              "edge_option_bits");

        NSCollectionLayoutAnchor *edges = [NSCollectionLayoutAnchor
            layoutAnchorWithEdges:NSDirectionalRectEdgeTop | NSDirectionalRectEdgeLeading];
        check(edges.edges == 3, "combined_edges_stored");
        check(edges.offset.x == 0 && edges.offset.y == 0, "offset_zero_default");
        check(edges.isAbsoluteOffset && !edges.isFractionalOffset,
              "edges_only_is_absolute_default");

        NSCollectionLayoutAnchor *absolute =
            [NSCollectionLayoutAnchor layoutAnchorWithEdges:NSDirectionalRectEdgeBottom
                                             absoluteOffset:CGPointMake(5, 10)];
        check(absolute.edges == 4 && absolute.offset.x == 5 && absolute.offset.y == 10 &&
                  absolute.isAbsoluteOffset && !absolute.isFractionalOffset,
              "absolute_offset_stored");

        NSCollectionLayoutAnchor *fractional =
            [NSCollectionLayoutAnchor layoutAnchorWithEdges:NSDirectionalRectEdgeTrailing
                                           fractionalOffset:CGPointMake(0.5, 0.25)];
        check(fractional.edges == 8 && fractional.offset.x == 0.5 && fractional.offset.y == 0.25 &&
                  fractional.isFractionalOffset && !fractional.isAbsoluteOffset,
              "fractional_offset_stored");

        NSCollectionLayoutAnchor *copy = [fractional copy];
        check(copy != fractional && copy.edges == 8 && copy.offset.x == 0.5 &&
                  copy.offset.y == 0.25 && copy.isFractionalOffset && !copy.isAbsoluteOffset,
              "copy_preserves_state");
        check([copy isEqual:fractional], "copy_equal");
        check([fractional isEqual:[NSCollectionLayoutAnchor
                                      layoutAnchorWithEdges:NSDirectionalRectEdgeTrailing
                                           fractionalOffset:CGPointMake(0.5, 0.25)]],
              "equal_values_equal");
        check(![fractional
                  isEqual:[NSCollectionLayoutAnchor layoutAnchorWithEdges:NSDirectionalRectEdgeTop
                                                         fractionalOffset:CGPointMake(0.5, 0.25)]],
              "different_edges_unequal");
        check(![fractional isEqual:[NSCollectionLayoutAnchor
                                       layoutAnchorWithEdges:NSDirectionalRectEdgeTrailing
                                            fractionalOffset:CGPointMake(0.5, 0.5)]],
              "different_offset_unequal");
        check([edges isEqual:[NSCollectionLayoutAnchor
                                 layoutAnchorWithEdges:NSDirectionalRectEdgeTop |
                                                       NSDirectionalRectEdgeLeading
                                        absoluteOffset:CGPointZero]],
              "edges_only_equals_absolute_zero");
        check(![edges isEqual:[NSCollectionLayoutAnchor
                                  layoutAnchorWithEdges:NSDirectionalRectEdgeTop |
                                                        NSDirectionalRectEdgeLeading
                                       fractionalOffset:CGPointZero]],
              "edges_only_not_equal_fractional_zero");
    }
    check(
        appkit_type_encoding_matches([NSCollectionLayoutAnchor class], "NSCollectionLayoutAnchor"),
        "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutanchor_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
