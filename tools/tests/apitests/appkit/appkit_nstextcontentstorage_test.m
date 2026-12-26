/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextContentStorage content and offsets. */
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
        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        check(storage != nil, "init_non_nil");
        check([storage isKindOfClass:[NSTextContentStorage class]], "init_class");
        check([storage isKindOfClass:[NSTextContentManager class]], "init_superclass");
        check(storage.attributedString != nil && storage.attributedString.length == 0,
              "default_attributed_string_empty");
        NSTextRange *emptyRange = storage.documentRange;
        check(emptyRange != nil && emptyRange.isEmpty, "default_document_range_empty");
        check([storage offsetFromLocation:emptyRange.location
                               toLocation:emptyRange.endLocation] == 0,
              "default_document_range_zero_offset");

        storage.attributedString = [[NSAttributedString alloc] initWithString:@"ab\ncd"];
        check([storage.attributedString.string isEqualToString:@"ab\ncd"],
              "attributed_string_content");
        NSTextRange *range = storage.documentRange;
        check(!range.isEmpty, "document_range_non_empty");
        check([storage offsetFromLocation:range.location toLocation:range.endLocation] == 5,
              "document_range_length_five");
        id<NSTextLocation> offset2 = [storage locationFromLocation:range.location withOffset:2];
        check(offset2 != nil, "location_offset_two_non_nil");
        check([storage offsetFromLocation:range.location toLocation:offset2] == 2,
              "location_offset_two_value");
        check([storage offsetFromLocation:offset2 toLocation:range.endLocation] == 3,
              "offset_two_to_end_three");
        check([storage locationFromLocation:range.location withOffset:5] != nil,
              "location_offset_five_valid");
        check([storage locationFromLocation:range.location withOffset:6] == nil,
              "location_offset_six_nil");
        check([storage locationFromLocation:range.location withOffset:-1] == nil,
              "location_offset_negative_nil");

        NSArray *elements = [storage textElementsForRange:range];
        check(elements.count == 2, "two_paragraph_elements");
        check([elements[0] isKindOfClass:[NSTextParagraph class]], "first_element_paragraph");
        check([[storage attributedStringForTextElement:elements[0]].string isEqualToString:@"ab\n"],
              "first_paragraph_includes_newline");
        check([[storage attributedStringForTextElement:elements[1]].string isEqualToString:@"cd"],
              "second_paragraph_text");
        NSTextRange *firstRange = [elements[0] elementRange];
        NSTextRange *secondRange = [elements[1] elementRange];
        check([storage offsetFromLocation:range.location toLocation:firstRange.location] == 0 &&
                  [storage offsetFromLocation:range.location
                                   toLocation:firstRange.endLocation] == 3,
              "first_paragraph_range_0_3");
        check([storage offsetFromLocation:range.location toLocation:secondRange.location] == 3 &&
                  [storage offsetFromLocation:range.location
                                   toLocation:secondRange.endLocation] == 5,
              "second_paragraph_range_3_5");

        storage.attributedString = [[NSAttributedString alloc] initWithString:@"one line"];
        NSArray *single = [storage textElementsForRange:storage.documentRange];
        check(single.count == 1, "single_paragraph_count");
        check(
            [[storage attributedStringForTextElement:single[0]].string isEqualToString:@"one line"],
            "single_paragraph_text");
        NSTextElement *baseElement = [[NSTextElement alloc] init];
        check([storage attributedStringForTextElement:baseElement] == nil,
              "non_paragraph_attributed_string_nil");
    }
    printf("SUMMARY appkit_nstextcontentstorage_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
