/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for host-visible NSWindowTabGroup contract. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_WINDOW_TAB_GROUP_H
@interface NSWindowTabGroup (OracleHostAdditions)
- (instancetype)initWithTabbingIdentifier:(NSString *)identifier;
@property (getter=isTabBarEnabled) BOOL tabBarEnabled;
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
        NSWindowTabGroup *group = [[NSWindowTabGroup alloc] initWithTabbingIdentifier:@"tabid"];
        check(group != nil, "init_with_identifier_non_nil");
        check([group.identifier isEqualToString:@"tabid"], "identifier_stored");
        [group setValue:@"renamed" forKey:@"identifier"];
        check([group.identifier isEqualToString:@"renamed"], "identifier_settable");
        check(group.isTabBarEnabled, "tab_bar_enabled_default_yes");
        check([group respondsToSelector:@selector(addWindow:)], "responds_add_window");
        check([group respondsToSelector:@selector(insertWindow:atIndex:)],
              "responds_insert_window");
        check([group respondsToSelector:@selector(removeWindow:)], "responds_remove_window");

        NSException *initException = nil;
        @try {
            __unused id bad = [[NSWindowTabGroup alloc] init];
        } @catch (NSException *exception) {
            initException = exception;
        }
        check([initException.name isEqualToString:@"NSObjectNotAvailableException"],
              "plain_init_raises_not_available");
        check([initException.reason rangeOfString:@"NSWindow's -tabGroup"].location != NSNotFound,
              "plain_init_reason");
    }
    printf("SUMMARY appkit_nswindowtabgroup_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
