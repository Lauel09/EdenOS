/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSDraggingImageComponent. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        check([NSDraggingImageComponentIconKey isEqualToString:@"icon"], "icon_key_constant");
        check([NSDraggingImageComponentLabelKey isEqualToString:@"label"], "label_key_constant");

        NSDraggingImageComponent *c = [NSDraggingImageComponent
            draggingImageComponentWithKey:NSDraggingImageComponentIconKey];
        check(c != nil && [c.key isEqualToString:@"icon"], "factory_key");
        check(NSEqualRects(c.frame, NSZeroRect), "default_frame_zero");
        check(c.contents == nil, "default_contents_nil");

        NSDraggingImageComponent *custom = [[NSDraggingImageComponent alloc] initWithKey:@"custom"];
        check([custom.key isEqualToString:@"custom"], "init_custom_key");
        check(custom.contents == nil && NSEqualRects(custom.frame, NSZeroRect),
              "init_custom_defaults");

        id image = [NSObject new];
        c.contents = image;
        c.frame = NSMakeRect(0, 0, 32, 32);
        c.key = NSDraggingImageComponentLabelKey;
        check(c.contents == image, "contents_identity");
        check(c.frame.origin.x == 0.0 && c.frame.origin.y == 0.0 && c.frame.size.width == 32.0 &&
                  c.frame.size.height == 32.0,
              "frame_stored");
        check([c.key isEqualToString:@"label"], "key_updated");

        NSDraggingImageComponent *other = [[NSDraggingImageComponent alloc] initWithKey:@"custom"];
        check(![custom isEqual:other], "different_instances_unequal");
        check([custom isEqual:custom], "same_instance_equal");
        check(![custom respondsToSelector:@selector(copyWithZone:)], "no_copy_with_zone");
    }
    check(
        appkit_type_encoding_matches([NSDraggingImageComponent class], "NSDraggingImageComponent"),
        "type_encoding_matches_host");
    printf("SUMMARY appkit_nsdraggingimagecomponent_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
