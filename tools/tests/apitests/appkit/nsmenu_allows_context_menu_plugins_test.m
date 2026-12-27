// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// nsmenu_allows_context_menu_plugins_test.m
// Differential test for NSMenu's allowsContextMenuPlugIns property, which
// Firefox's GeckoNSMenu sets while building its application menu.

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
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Test"];
        check("menu_created", menu != nil);
        check("default_allows_plugins", [menu allowsContextMenuPlugIns] == YES);

        [menu setAllowsContextMenuPlugIns:NO];
        check("set_no_roundtrip", [menu allowsContextMenuPlugIns] == NO);

        [menu setAllowsContextMenuPlugIns:YES];
        check("set_yes_roundtrip", [menu allowsContextMenuPlugIns] == YES);

        [menu release];

        NSMenu *empty = [[NSMenu alloc] init];
        check("empty_init_default_yes", [empty allowsContextMenuPlugIns] == YES);
        [empty release];
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSMENU-CONTEXT-MENU-PLUGINS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
