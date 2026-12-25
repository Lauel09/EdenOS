/* SPDX-License-Identifier: MPL-2.0 */
/* Per-class oracle test for NSTextList marker rendering and storage. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int equalString(NSString *value, NSString *expected) {
    return value != nil && [value isEqualToString:expected];
}

int main(void) {
    @autoreleasepool {
        NSTextList *decimal = [[NSTextList alloc] initWithMarkerFormat:@"{decimal}." options:0];
        check(decimal != nil, "init_non_nil");
        check(equalString(decimal.markerFormat, @"{decimal}."), "marker_format_stored");
        check(decimal.listOptions == 0, "options_default_zero");
        check(decimal.isOrdered, "decimal_is_ordered");
        check(decimal.startingItemNumber == 1, "starting_item_default_one");
        check(equalString([decimal markerForItemNumber:1], @"1."), "decimal_one");
        check(equalString([decimal markerForItemNumber:42], @"42."), "decimal_42");
        check(equalString([decimal markerForItemNumber:0], @"0."), "decimal_zero");

        decimal.startingItemNumber = 5;
        check(decimal.startingItemNumber == 5, "starting_item_set");
        check(equalString([decimal markerForItemNumber:1], @"1.") &&
                  equalString([decimal markerForItemNumber:5], @"5."),
              "markers_use_item_number_directly");

        NSTextList *roman = [[NSTextList alloc] initWithMarkerFormat:@"{lower-roman}." options:0];
        check(roman.isOrdered, "lower_roman_ordered");
        check(equalString([roman markerForItemNumber:1], @"i.") &&
                  equalString([roman markerForItemNumber:4], @"iv.") &&
                  equalString([roman markerForItemNumber:9], @"ix."),
              "lower_roman_small_values");
        check(equalString([roman markerForItemNumber:40], @"xl.") &&
                  equalString([roman markerForItemNumber:2024], @"mmxxiv."),
              "lower_roman_large_values");
        check(equalString([roman markerForItemNumber:0], @"0."), "roman_zero_falls_back_decimal");

        NSTextList *upperRoman = [[NSTextList alloc] initWithMarkerFormat:@"{upper-roman}"
                                                                  options:0];
        check(equalString([upperRoman markerForItemNumber:14], @"XIV"), "upper_roman_14");

        NSTextList *lowerAlpha = [[NSTextList alloc] initWithMarkerFormat:@"{lower-alpha}."
                                                                  options:0];
        check(lowerAlpha.isOrdered, "lower_alpha_ordered");
        check(equalString([lowerAlpha markerForItemNumber:1], @"a.") &&
                  equalString([lowerAlpha markerForItemNumber:26], @"z."),
              "lower_alpha_first_cycle");
        check(equalString([lowerAlpha markerForItemNumber:27], @"a.") &&
                  equalString([lowerAlpha markerForItemNumber:28], @"b.") &&
                  equalString([lowerAlpha markerForItemNumber:52], @"z.") &&
                  equalString([lowerAlpha markerForItemNumber:53], @"a."),
              "lower_alpha_wraps_at_26");

        NSTextList *upperAlpha = [[NSTextList alloc] initWithMarkerFormat:@"{upper-alpha}."
                                                                  options:0];
        check(equalString([upperAlpha markerForItemNumber:1], @"A.") &&
                  equalString([upperAlpha markerForItemNumber:2], @"B.") &&
                  equalString([upperAlpha markerForItemNumber:26], @"Z.") &&
                  equalString([upperAlpha markerForItemNumber:27], @"A."),
              "upper_alpha_wraps_at_26");

        NSTextList *disc = [[NSTextList alloc] initWithMarkerFormat:@"{disc}" options:0];
        check(!disc.isOrdered, "disc_unordered");
        check(equalString([disc markerForItemNumber:5], @"\u2022"), "disc_bullet");

        NSTextList *hyphen = [[NSTextList alloc] initWithMarkerFormat:@"{hyphen}" options:0];
        check(!hyphen.isOrdered && equalString([hyphen markerForItemNumber:1], @"\u2043"),
              "hyphen_bullet");

        NSTextList *unknown = [[NSTextList alloc] initWithMarkerFormat:@"({foo})" options:0];
        check(equalString([unknown markerForItemNumber:3], @"(3)"), "unknown_token_uses_decimal");

        NSTextList *empty = [[NSTextList alloc] initWithMarkerFormat:@"" options:0];
        check(equalString([empty markerForItemNumber:1], @""), "empty_format_empty_marker");

        NSTextList *prepend =
            [[NSTextList alloc] initWithMarkerFormat:@"{decimal}"
                                             options:NSTextListPrependEnclosingMarker];
        check(prepend.listOptions == NSTextListPrependEnclosingMarker &&
                  equalString([prepend markerForItemNumber:1], @"1"),
              "options_stored_and_marker");

        NSTextList *started = [[NSTextList alloc] initWithMarkerFormat:@"{decimal}"
                                                               options:0
                                                    startingItemNumber:7];
        check(started.startingItemNumber == 7 && equalString([started markerForItemNumber:7], @"7"),
              "starting_item_initializer");

        NSTextList *copy = [decimal copy];
        check(copy != decimal, "copy_distinct");
        check(equalString(copy.markerFormat, decimal.markerFormat) &&
                  copy.listOptions == decimal.listOptions &&
                  copy.startingItemNumber == decimal.startingItemNumber,
              "copy_preserves_fields");
        check(![copy isEqual:decimal], "copy_identity_unequal");

        NSData *archive = [NSKeyedArchiver archivedDataWithRootObject:decimal
                                                requiringSecureCoding:NO
                                                                error:NULL];
        NSTextList *decoded = [NSKeyedUnarchiver unarchiveObjectWithData:archive];
        check(decoded != nil && equalString(decoded.markerFormat, @"{decimal}.") &&
                  decoded.listOptions == 0 && decoded.startingItemNumber == 5,
              "coding_roundtrip");
    }
    printf("SUMMARY appkit_nstextlist_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
