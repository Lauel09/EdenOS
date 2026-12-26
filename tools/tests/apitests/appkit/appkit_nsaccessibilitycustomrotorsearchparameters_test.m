/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAccessibilityCustomRotorSearchParameters. */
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
        NSAccessibilityCustomRotorSearchParameters *parameters =
            [[NSAccessibilityCustomRotorSearchParameters alloc] init];
        check(parameters.currentItem == nil, "current_item_default_nil");
        check(parameters.searchDirection == NSAccessibilityCustomRotorSearchDirectionPrevious,
              "search_direction_default_previous");
        check(parameters.filterString == nil, "filter_string_default_nil");
        check(NSAccessibilityCustomRotorSearchDirectionPrevious == 0 &&
                  NSAccessibilityCustomRotorSearchDirectionNext == 1,
              "search_direction_enum");

        parameters.searchDirection = NSAccessibilityCustomRotorSearchDirectionNext;
        check(parameters.searchDirection == NSAccessibilityCustomRotorSearchDirectionNext,
              "search_direction_set");

        NSMutableString *filter = [NSMutableString stringWithString:@"foo"];
        parameters.filterString = filter;
        [filter appendString:@"bar"];
        check([parameters.filterString isEqualToString:@"foo"], "filter_string_snapshot_copied");

        id item = [NSObject new];
        parameters.currentItem = (id)item;
        check(parameters.currentItem == item, "current_item_stored");

        parameters.filterString = nil;
        check(parameters.filterString == nil, "filter_string_cleared");
    }
    printf("SUMMARY appkit_nsaccessibilitycustomrotorsearchparameters_test "
           "fails=%d\n",
           g_fails);
    return g_fails == 0 ? 0 : 1;
}
