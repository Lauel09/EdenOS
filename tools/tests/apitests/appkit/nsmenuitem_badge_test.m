// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// nsmenuitem_badge_test.m
// Differential test for NSMenuItem's badge and userKeyEquivalent properties,
// which Firefox uses while building and validating its native menus.

#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSMenuItem (EdenMenuItemBadgeTest)
- (NSMenuItemBadge *)badge;
- (void)setBadge:(NSMenuItemBadge *)badge;
- (NSString *)userKeyEquivalent;
@end

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Item"
                                                      action:NULL
                                               keyEquivalent:@"q"];
        check("item_created", item != nil);
        check("badge_default_nil", [item badge] == nil);
        check("user_key_equivalent_empty_by_default", [[item userKeyEquivalent] length] == 0);

        [item setKeyEquivalent:@"k"];
        check("user_key_equivalent_stays_empty_with_shortcut",
              [[item userKeyEquivalent] length] == 0);

        NSMenuItemBadge *badge = [[NSMenuItemBadge alloc] initWithString:@"New"];
        [item setBadge:badge];
        [badge release];
        check("badge_set_non_nil", [item badge] != nil);
        check("badge_retained_after_release", [[[item badge] stringValue] isEqualToString:@"New"]);

        [item setBadge:[NSMenuItemBadge updatesWithCount:3]];
        check("badge_updates_count", [[item badge] itemCount] == 3);
        check("badge_updates_type", [[item badge] type] == NSMenuItemBadgeTypeUpdates);

        [item setBadge:nil];
        check("badge_cleared_to_nil", [item badge] == nil);
        [item release];
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSMENUITEM-BADGE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
