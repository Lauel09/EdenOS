// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// nsmenu_user_interface_layout_direction_test.m
// Differential test for NSMenu's userInterfaceLayoutDirection property,
// which Firefox sets while rebuilding its native menus for the element's
// computed text direction.

#import <AppKit/AppKit.h>
#include <stdio.h>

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
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Layout"];
        check("menu_created", menu != nil);
        check("default_is_ltr",
              [menu userInterfaceLayoutDirection] == NSUserInterfaceLayoutDirectionLeftToRight);

        [menu setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionRightToLeft];
        check("set_rtl_roundtrip",
              [menu userInterfaceLayoutDirection] == NSUserInterfaceLayoutDirectionRightToLeft);

        [menu setUserInterfaceLayoutDirection:NSUserInterfaceLayoutDirectionLeftToRight];
        check("set_ltr_roundtrip",
              [menu userInterfaceLayoutDirection] == NSUserInterfaceLayoutDirectionLeftToRight);

        NSMenu *empty = [[NSMenu alloc] init];
        check("empty_init_default_ltr",
              [empty userInterfaceLayoutDirection] == NSUserInterfaceLayoutDirectionLeftToRight);
        [empty release];
        [menu release];
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSMENU-LAYOUT-DIRECTION-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
