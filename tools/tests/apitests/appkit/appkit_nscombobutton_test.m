/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSComboButton defaults, factories and setters. */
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
        NSComboButton *bare = [[NSComboButton alloc] initWithFrame:NSMakeRect(0, 0, 80, 24)];
        check([bare isKindOfClass:[NSControl class]], "is_control");
        check([bare.title isEqualToString:@""], "bare_title_empty");
        check(bare.style == NSComboButtonStyleSplit, "style_default_split");
        check(bare.imageScaling == NSImageScaleProportionallyDown, "image_scaling_default");
        check(bare.image == nil, "bare_image_nil");
        check([bare.menu isKindOfClass:[NSMenu class]] && bare.menu.numberOfItems == 0,
              "bare_menu_empty");
        check(bare.isEnabled, "bare_enabled_default_yes");
        check(NSComboButtonStyleSplit == 0 && NSComboButtonStyleUnified == 1, "style_enum");

        bare.title = @"Export";
        check([bare.title isEqualToString:@"Export"], "title_set");
        NSString *nilTitle = nil;
        bare.title = nilTitle;
        check(bare.title == nil, "nil_title_stays_nil");

        id target = [NSObject new];
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Actions"];
        NSComboButton *button = [NSComboButton comboButtonWithTitle:@"Save"
                                                               menu:menu
                                                             target:target
                                                             action:@selector(copy)];
        check([button.title isEqualToString:@"Save"], "factory_title");
        check(button.menu == menu, "factory_menu");
        check(button.target == target && button.action == @selector(copy), "factory_target_action");
        check(button.image == nil, "factory_title_only_no_image");

        NSImage *image = [[NSImage alloc] init];
        NSComboButton *titleImage = [NSComboButton comboButtonWithTitle:@"T"
                                                                  image:image
                                                                   menu:menu
                                                                 target:nil
                                                                 action:NULL];
        check([titleImage.title isEqualToString:@"T"] && titleImage.image == image,
              "title_image_factory");

        NSComboButton *imageOnly = [NSComboButton comboButtonWithImage:image
                                                                  menu:menu
                                                                target:nil
                                                                action:NULL];
        check([imageOnly.title isEqualToString:@""] && imageOnly.image == image,
              "image_factory_empty_title");

        button.style = NSComboButtonStyleUnified;
        button.imageScaling = NSImageScaleNone;
        check(button.style == NSComboButtonStyleUnified && button.imageScaling == NSImageScaleNone,
              "style_scaling_set");

        NSMenu *otherMenu = [[NSMenu alloc] initWithTitle:@"Other"];
        button.menu = otherMenu;
        check(button.menu == otherMenu, "menu_replaced");
        button.menu = nil;
        check(button.menu == nil, "menu_cleared");

        button.image = image;
        check(button.image == image, "image_set");
        button.image = nil;
        check(button.image == nil, "image_cleared");
    }
    printf("SUMMARY appkit_nscombobutton_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
