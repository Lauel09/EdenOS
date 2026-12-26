/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextParagraph storage. */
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
        NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:@"hello"];
        NSTextParagraph *paragraph = [[NSTextParagraph alloc] initWithAttributedString:attributed];
        check(paragraph != nil, "init_non_nil");
        check([paragraph isKindOfClass:[NSTextParagraph class]], "init_class");
        check(paragraph.attributedString == attributed, "attributed_string_identity");
        check([paragraph.attributedString.string isEqualToString:@"hello"],
              "attributed_string_content");
        check(paragraph.paragraphContentRange == nil, "content_range_default_nil");
        check(paragraph.paragraphSeparatorRange == nil, "separator_range_default_nil");
        check(paragraph.elementRange == nil, "element_range_default_nil");
        check(paragraph.childElements.count == 0, "children_default_empty");
        check(paragraph.isRepresentedElement, "represented_default_yes");

        NSTextParagraph *nilParagraph = [[NSTextParagraph alloc] initWithAttributedString:nil];
        check(nilParagraph != nil, "nil_init_non_nil");
        check(nilParagraph.attributedString == nil, "nil_attributed_string");
        check(nilParagraph.paragraphContentRange == nil &&
                  nilParagraph.paragraphSeparatorRange == nil,
              "nil_ranges");
    }
    printf("SUMMARY appkit_nstextparagraph_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
