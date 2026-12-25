/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSScrubberLayoutAttributes. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_SCRUBBER_LAYOUT_ATTRIBUTES_ESCAPES_API
@interface NSScrubberLayoutAttributes (HostEscapes)
- (BOOL)escapesFromScrollView;
- (void)setEscapesFromScrollView:(BOOL)flag;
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
        NSScrubberLayoutAttributes *a = [[NSScrubberLayoutAttributes alloc] init];
        check(a != nil, "init_non_nil");
        check(a.itemIndex == -1, "default_item_index_minus_one");
        check(a.alpha == 1.0, "default_alpha_one");
        check(NSEqualRects(a.frame, NSZeroRect), "default_frame_zero");
        check(!a.escapesFromScrollView, "default_escapes_no");

        NSScrubberLayoutAttributes *b =
            [NSScrubberLayoutAttributes layoutAttributesForItemAtIndex:5];
        check(b.itemIndex == 5 && b.alpha == 1.0 && NSEqualRects(b.frame, NSZeroRect) &&
                  !b.escapesFromScrollView,
              "factory_sets_index_only");
        check([[NSScrubberLayoutAttributes layoutAttributesForItemAtIndex:-7] itemIndex] == -7,
              "factory_negative_index");

        b.frame = NSMakeRect(10, 0, 40, 30);
        b.alpha = 0.5;
        b.escapesFromScrollView = YES;
        check(b.frame.origin.x == 10.0 && b.frame.size.width == 40.0 &&
                  b.frame.size.height == 30.0 && b.alpha == 0.5 && b.escapesFromScrollView,
              "setters_store_values");

        NSScrubberLayoutAttributes *c =
            [NSScrubberLayoutAttributes layoutAttributesForItemAtIndex:5];
        c.frame = NSMakeRect(10, 0, 40, 30);
        c.alpha = 0.5;
        c.escapesFromScrollView = YES;
        check([b isEqual:c], "equal_fields_equal");
        check([b hash] == [c hash], "equal_hash");
        c.alpha = 0.9;
        check(![b isEqual:c], "different_alpha_unequal");
        c.alpha = 0.5;
        c.itemIndex = 6;
        check(![b isEqual:c], "different_index_unequal");
        c.itemIndex = 5;
        c.frame = NSMakeRect(11, 0, 40, 30);
        check(![b isEqual:c], "different_frame_unequal");
        c.frame = NSMakeRect(10, 0, 40, 30);
        c.escapesFromScrollView = NO;
        check(![b isEqual:c], "different_escapes_unequal");
        check(![b isEqual:nil] && ![b isEqual:@"other"], "non_attributes_unequal");

        NSScrubberLayoutAttributes *copy = [b copy];
        check(copy != b, "copy_distinct");
        check([copy isEqual:b], "copy_equal");
        check(copy.itemIndex == 5 && copy.alpha == 0.5 &&
                  NSEqualRects(copy.frame, NSMakeRect(10, 0, 40, 30)) && copy.escapesFromScrollView,
              "copy_preserves_fields");
        copy.itemIndex = -3;
        copy.alpha = 2.0;
        copy.frame = NSMakeRect(-1, -2, -3, -4);
        copy.escapesFromScrollView = NO;
        check(b.itemIndex == 5 && b.alpha == 0.5 &&
                  NSEqualRects(b.frame, NSMakeRect(10, 0, 40, 30)) && b.escapesFromScrollView,
              "copy_independent");

        NSScrubberLayoutAttributes *negative = [[NSScrubberLayoutAttributes alloc] init];
        negative.itemIndex = -9;
        negative.alpha = -2.5;
        negative.frame = NSMakeRect(-1, -2, -3, -4);
        check(negative.itemIndex == -9 && negative.alpha == -2.5 &&
                  NSEqualRects(negative.frame, NSMakeRect(-1, -2, -3, -4)),
              "negative_and_zero_values_stored");
    }
    check(appkit_type_encoding_matches([NSScrubberLayoutAttributes class],
                                       "NSScrubberLayoutAttributes"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsscrubberlayoutattributes_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
