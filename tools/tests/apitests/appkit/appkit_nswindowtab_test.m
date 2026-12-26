/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSWindowTab value state and tooltip fallback. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSWindowTab (OraclePrivate)
@property BOOL showIcon;
@property (nullable, strong) id image;
@property (nullable, weak) id window;
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSWindowTab *tab = [[NSWindowTab alloc] init];
        check(tab.title == nil, "default_title_nil");
        check(tab.toolTip == nil, "default_tooltip_nil");
        check(!tab.showIcon && tab.attributedTitle == nil && tab.accessoryView == nil &&
                  tab.window == nil,
              "default_state_nil");

        tab.title = @"Document 1";
        check([tab.title isEqualToString:@"Document 1"], "title_stored");
        check([tab.toolTip isEqualToString:@"Document 1"], "tooltip_follows_title");

        tab.toolTip = @"Edited";
        check([tab.toolTip isEqualToString:@"Edited"], "custom_tooltip_stored");
        tab.toolTip = nil;
        check([tab.toolTip isEqualToString:@"Document 1"], "tooltip_reset_follows_title");

        tab.title = nil;
        check(tab.title == nil && tab.toolTip == nil, "nil_title_resets_following_tooltip");

        tab.attributedTitle = [[NSAttributedString alloc] initWithString:@"Bold"];
        check([tab.attributedTitle.string isEqualToString:@"Bold"], "attributed_title_stored");

        tab.showIcon = YES;
        check(tab.showIcon, "show_icon_set");

        id image = [NSObject new];
        tab.image = image;
        check(tab.image == image, "image_stored");

        id accessory = [NSObject new];
        tab.accessoryView = accessory;
        check(tab.accessoryView == accessory, "accessory_view_stored");

        id window = [NSObject new];
        tab.window = window;
        check(tab.window == window, "window_stored");
    }
    printf("SUMMARY appkit_nswindowtab_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
