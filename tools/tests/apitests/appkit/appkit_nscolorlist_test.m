/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSColorList ordered color storage. */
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
        NSColorList *list = [[NSColorList alloc] initWithName:@"Brand"];
        check(list != nil, "init_non_nil");
        check([list isKindOfClass:[NSColorList class]], "init_class");
        check([list.name isEqualToString:@"Brand"], "name_stored");
        check(list.isEditable, "in_memory_list_editable");
        check(list.allKeys != nil && list.allKeys.count == 0, "keys_empty_initially");

        NSColorList *raw = [[NSColorList alloc] init];
        check(raw != nil && raw.name == nil && raw.isEditable && raw.allKeys != nil &&
                  raw.allKeys.count == 0,
              "raw_init_defaults");

        NSColorList *fromNil = [[NSColorList alloc] initWithName:@"Empty" fromFile:nil];
        check(fromNil != nil && [fromNil.name isEqualToString:@"Empty"] && fromNil.isEditable &&
                  fromNil.allKeys.count == 0,
              "init_from_nil_file");

        NSColor *red = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
        NSColor *green = [NSColor colorWithSRGBRed:0 green:1 blue:0 alpha:1];
        NSColor *blue = [NSColor colorWithSRGBRed:0 green:0 blue:1 alpha:1];

        [list setColor:red forKey:@"Red"];
        [list setColor:green forKey:@"Green"];
        check(list.allKeys.count == 2, "two_colors_added");
        check([list.allKeys[0] isEqualToString:@"Red"] &&
                  [list.allKeys[1] isEqualToString:@"Green"],
              "insertion_order_preserved");
        check([list colorWithKey:@"Red"] == red, "lookup_red_identity");
        check([list colorWithKey:@"Green"] == green, "lookup_green_identity");
        check([list colorWithKey:@"Missing"] == nil, "missing_key_nil");

        [list setColor:blue forKey:@"Red"];
        check([list colorWithKey:@"Red"] == blue, "replace_updates_color");
        check(list.allKeys.count == 2 && [list.allKeys[0] isEqualToString:@"Red"],
              "replace_keeps_order_and_count");

        [list insertColor:red key:@"Accent" atIndex:0];
        check(list.allKeys.count == 3 && [list.allKeys[0] isEqualToString:@"Accent"] &&
                  [list.allKeys[1] isEqualToString:@"Red"] &&
                  [list.allKeys[2] isEqualToString:@"Green"],
              "insert_at_index_zero");
        check([list colorWithKey:@"Accent"] == red && [list colorWithKey:@"Green"] == green,
              "insert_preserves_lookups");

        [list removeColorWithKey:@"Red"];
        check([list colorWithKey:@"Red"] == nil, "remove_clears_key");
        check(list.allKeys.count == 2 && [list.allKeys[0] isEqualToString:@"Accent"] &&
                  [list.allKeys[1] isEqualToString:@"Green"],
              "remove_shrinks_and_keeps_order");
        check([list colorWithKey:@"Green"] == green && [list colorWithKey:@"Accent"] == red,
              "remove_preserves_remaining");

        BOOL nilKeyRaised = NO;
        @try {
            [list setColor:red forKey:nil];
        } @catch (NSException *exception) {
            nilKeyRaised = [exception.name isEqualToString:NSInvalidArgumentException];
        }
        check(nilKeyRaised, "nil_key_raises_invalid_argument");
    }
    check(appkit_type_encoding_matches([NSColorList class], "NSColorList"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscolorlist_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
