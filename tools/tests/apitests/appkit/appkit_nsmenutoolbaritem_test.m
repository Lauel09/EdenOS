/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSMenuToolbarItem state and inherited item fields. */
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
        NSMenuToolbarItem *item = [[NSMenuToolbarItem alloc] initWithItemIdentifier:@"actions"];
        check([item isKindOfClass:[NSToolbarItem class]], "is_toolbar_item");
        check([item.itemIdentifier isEqualToString:@"actions"], "identifier_inherited");
        check(item.showsIndicator, "shows_indicator_default");
        check(item.menu != nil && [item.menu.title isEqualToString:@""] &&
                  item.menu.numberOfItems == 0,
              "default_menu_empty");

        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Actions"];
        item.menu = menu;
        check(item.menu == menu && [item.menu.title isEqualToString:@"Actions"], "menu_stored");
        item.menu = nil;
        check(item.menu == nil, "menu_cleared");

        item.showsIndicator = NO;
        check(!item.showsIndicator, "shows_indicator_cleared");

        id target = [NSObject new];
        item.target = target;
        item.action = @selector(copy:);
        check(item.target == target && item.action == @selector(copy:), "target_action_inherited");
    }
    printf("SUMMARY appkit_nsmenutoolbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
