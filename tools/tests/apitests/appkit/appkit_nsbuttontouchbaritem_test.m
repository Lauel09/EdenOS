/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSButtonTouchBarItem storage and factories. */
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
        id target = [NSObject new];
        NSButtonTouchBarItem *button =
            [NSButtonTouchBarItem buttonTouchBarItemWithIdentifier:@"id1"
                                                             title:@"Go"
                                                            target:target
                                                            action:@selector(copy)];
        check([button isKindOfClass:[NSTouchBarItem class]], "is_touch_bar_item");
        check([button.identifier isEqualToString:@"id1"], "identifier_stored");
        check([button.title isEqualToString:@"Go"], "factory_title");
        check(button.target == target && button.action == @selector(copy), "factory_target_action");
        check(button.isEnabled, "enabled_default_yes");
        check(button.image == nil && button.bezelColor == nil, "image_bezel_nil");

        NSButtonTouchBarItem *bare = [[NSButtonTouchBarItem alloc] initWithIdentifier:@"id2"];
        check([bare.title isEqualToString:@""], "bare_title_empty");
        check([bare.customizationLabel isEqualToString:@""], "bare_customization_label_empty");

        NSString *nilTitle = nil;
        bare.title = nilTitle;
        check([bare.title isEqualToString:@""], "nil_title_becomes_empty");
        bare.enabled = NO;
        check(!bare.isEnabled, "enabled_set_no");

        NSImage *image = [[NSImage alloc] init];
        bare.image = image;
        check(bare.image == image, "image_set");
        bare.customizationLabel = @"L";
        check([bare.customizationLabel isEqualToString:@"L"], "customization_label_set");

        NSColor *red = [NSColor redColor];
        bare.bezelColor = red;
        check(bare.bezelColor != nil && [bare.bezelColor isKindOfClass:[NSColor class]],
              "bezel_color_set");
        bare.bezelColor = nil;
        check(bare.bezelColor == nil, "bezel_color_cleared");

        NSButtonTouchBarItem *imageOnly =
            [NSButtonTouchBarItem buttonTouchBarItemWithIdentifier:@"id3"
                                                             image:image
                                                            target:nil
                                                            action:NULL];
        check([imageOnly.title isEqualToString:@""] && imageOnly.image == image,
              "image_factory_empty_title_and_image");

        NSButtonTouchBarItem *both = [NSButtonTouchBarItem buttonTouchBarItemWithIdentifier:@"id4"
                                                                                      title:@"T"
                                                                                      image:image
                                                                                     target:nil
                                                                                     action:NULL];
        check([both.title isEqualToString:@"T"] && both.image == image, "title_image_factory");
    }
    printf("SUMMARY appkit_nsbuttontouchbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
