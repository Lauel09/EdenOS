/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAccessibilityCustomChooserSearchPredicate. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_ITEM_RESULT_H
/* The host SDK omits these declarations, but the framework classes exist. */
@interface NSAccessibilityCustomChooserItemResult : NSObject
@end
#endif
#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_SEARCH_PREDICATE_H
@interface NSAccessibilityCustomChooserSearchPredicate : NSObject
@property (nullable, strong) NSAccessibilityCustomChooserItemResult *currentItem;
@property NSInteger searchDirection;
@property (copy) NSString *filterText;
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
        NSAccessibilityCustomChooserSearchPredicate *predicate =
            [[NSAccessibilityCustomChooserSearchPredicate alloc] init];
        check(predicate != nil, "created");
        check(predicate.currentItem == nil, "current_item_default_nil");
        check(predicate.searchDirection == 0, "direction_default_previous");
        check(predicate.filterText == nil, "filter_text_default_nil");

        predicate.searchDirection = 1;
        check(predicate.searchDirection == 1, "direction_set");

        NSMutableString *filter = [NSMutableString stringWithString:@"ab"];
        predicate.filterText = filter;
        [filter appendString:@"cd"];
        check([predicate.filterText isEqualToString:@"ab"], "filter_text_snapshot_copied");

        NSAccessibilityCustomChooserItemResult *item =
            [[NSAccessibilityCustomChooserItemResult alloc] init];
        predicate.currentItem = item;
        check(predicate.currentItem == item, "current_item_stored");

        predicate.filterText = nil;
        check(predicate.filterText == nil, "filter_text_cleared");
    }
    printf("SUMMARY appkit_nsaccessibilitycustomchoosersearchpredicate_test "
           "fails=%d\n",
           g_fails);
    return g_fails == 0 ? 0 : 1;
}
