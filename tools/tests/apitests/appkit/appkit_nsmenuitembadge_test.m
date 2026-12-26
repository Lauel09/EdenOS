/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSMenuItemBadge counts, custom strings and copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSMenuItemBadge (OraclePrivate)
- (BOOL)isEmpty;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSMenuItemBadge *count = [[NSMenuItemBadge alloc] initWithCount:5];
        check(count.itemCount == 5, "item_count_stored");
        check(count.type == NSMenuItemBadgeTypeNone, "plain_count_type_none");
        check([count.stringValue isEqualToString:@"5"], "plain_count_string_value");
        check(![count isEmpty], "nonzero_count_not_empty");

        NSMenuItemBadge *zero = [[NSMenuItemBadge alloc] initWithCount:0];
        check([zero isEmpty], "zero_count_empty");
        check(zero.stringValue == nil, "zero_count_string_nil");

        NSMenuItemBadge *custom = [[NSMenuItemBadge alloc] initWithString:@"NEW"];
        check([custom.stringValue isEqualToString:@"NEW"], "custom_string_stored");
        check(![custom isEmpty], "custom_string_not_empty");

        NSMenuItemBadge *updates = [NSMenuItemBadge updatesWithCount:3];
        check(updates.type == NSMenuItemBadgeTypeUpdates && updates.itemCount == 3,
              "updates_factory");
        check([updates.stringValue isEqualToString:@"3 updates"], "updates_string_value");
        NSMenuItemBadge *singleUpdate = [NSMenuItemBadge updatesWithCount:1];
        check([singleUpdate.stringValue isEqualToString:@"1 update"],
              "updates_singular_string_value");

        NSMenuItemBadge *newItems = [NSMenuItemBadge newItemsWithCount:2];
        check(newItems.type == NSMenuItemBadgeTypeNewItems && newItems.itemCount == 2,
              "new_items_factory");
        check([newItems.stringValue isEqualToString:@"2 new"], "new_items_string_value");

        NSMenuItemBadge *alerts = [NSMenuItemBadge alertsWithCount:1];
        check(alerts.type == NSMenuItemBadgeTypeAlerts &&
                  [alerts.stringValue isEqualToString:@"1 alert"],
              "alerts_factory");
        NSMenuItemBadge *multipleAlerts = [NSMenuItemBadge alertsWithCount:2];
        check([multipleAlerts.stringValue isEqualToString:@"2 alerts"],
              "alerts_plural_string_value");

        NSMenuItemBadge *copied = [updates copy];
        check(copied.type == NSMenuItemBadgeTypeUpdates && copied.itemCount == 3,
              "copy_carries_type_and_count");
        check([copied.stringValue isEqualToString:@"3 updates"], "copy_carries_string_value");
    }
    printf("SUMMARY appkit_nsmenuitembadge_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
