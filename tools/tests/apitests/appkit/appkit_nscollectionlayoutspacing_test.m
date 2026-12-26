/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionLayoutSpacing kinds and copying. */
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
        NSCollectionLayoutSpacing *fixed = [NSCollectionLayoutSpacing fixedSpacing:10.0];
        check(fixed.spacing == 10.0, "fixed_value");
        check(fixed.isFixedSpacing && !fixed.isFlexibleSpacing, "fixed_kind_exclusive");

        NSCollectionLayoutSpacing *flexible = [NSCollectionLayoutSpacing flexibleSpacing:-5.0];
        check(flexible.spacing == -5.0, "flexible_negative_value");
        check(flexible.isFlexibleSpacing && !flexible.isFixedSpacing, "flexible_kind_exclusive");

        NSCollectionLayoutSpacing *fixedCopy = [fixed copy];
        check([fixedCopy isKindOfClass:[NSCollectionLayoutSpacing class]] && fixedCopy != fixed,
              "fixed_copy_new_instance");
        check(fixedCopy.isFixedSpacing && fixedCopy.spacing == 10.0,
              "fixed_copy_preserves_kind_value");

        NSCollectionLayoutSpacing *flexibleCopy = [flexible copy];
        check(flexibleCopy.isFlexibleSpacing && flexibleCopy.spacing == -5.0,
              "flexible_copy_preserves_kind_value");

        NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0.0];
        check(zero.isFixedSpacing && zero.spacing == 0.0, "zero_spacing");
    }
    check(appkit_type_encoding_matches([NSCollectionLayoutSpacing class],
                                       "NSCollectionLayoutSpacing"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscollectionlayoutspacing_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
