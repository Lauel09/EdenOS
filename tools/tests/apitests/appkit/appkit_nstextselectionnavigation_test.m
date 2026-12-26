/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextSelectionNavigation state. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTextSelectionNavigation *navigation =
            [[NSTextSelectionNavigation alloc] initWithDataSource:nil];
        check(navigation != nil, "init_non_nil");
        check([navigation isKindOfClass:[NSTextSelectionNavigation class]], "init_class");
        check(navigation.textSelectionDataSource == nil, "data_source_default_nil");
        check(navigation.allowsNonContiguousRanges, "noncontiguous_default_yes");
        check(!navigation.rotatesCoordinateSystemForLayoutOrientation, "rotates_default_no");
        check(NSTextSelectionNavigationDirectionForward == 0 &&
                  NSTextSelectionNavigationDirectionDown == 5,
              "direction_enum_values");
        check(NSTextSelectionNavigationDestinationCharacter == 0 &&
                  NSTextSelectionNavigationDestinationDocument == 6,
              "destination_enum_values");

        [navigation flushLayoutCache];
        check(YES, "flush_layout_cache_no_crash");

        NSTextSelection *result = [navigation
            destinationSelectionForTextSelection:nil
                                       direction:NSTextSelectionNavigationDirectionForward
                                     destination:NSTextSelectionNavigationDestinationWord
                                       extending:NO
                                        confined:NO];
        check(result == nil, "nil_selection_returns_nil");

        NSObject *source = [[NSObject alloc] init];
        [navigation setValue:source forKey:@"textSelectionDataSource"];
        check((id)navigation.textSelectionDataSource == source, "data_source_settable");

        navigation.allowsNonContiguousRanges = NO;
        navigation.rotatesCoordinateSystemForLayoutOrientation = YES;
        check(!navigation.allowsNonContiguousRanges &&
                  navigation.rotatesCoordinateSystemForLayoutOrientation,
              "flags_settable");

        NSTextSelectionNavigation *withSource =
            [[NSTextSelectionNavigation alloc] initWithDataSource:(id)source];
        check((id)withSource.textSelectionDataSource == source, "init_with_data_source_stores");
    }
    printf("SUMMARY appkit_nstextselectionnavigation_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
