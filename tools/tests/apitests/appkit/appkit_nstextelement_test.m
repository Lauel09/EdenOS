/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextElement base storage. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_TEXT_ELEMENT_H
@interface NSTextElement (OraclePrivate)
@property unsigned char coalescingType;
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
        NSTextElement *element = [[NSTextElement alloc] init];
        check(element != nil, "init_non_nil");
        check([element isKindOfClass:[NSTextElement class]], "init_class");
        check(element.textContentManager == nil, "content_manager_default_nil");
        check(element.elementRange == nil, "element_range_default_nil");
        check(element.childElements.count == 0, "children_default_empty");
        check(element.parentElement == nil, "parent_default_nil");
        check(element.isRepresentedElement, "represented_default_yes");
        check(element.coalescingType == 0, "coalescing_default_zero");

        NSTextContentManager *manager = [[NSTextContentManager alloc] init];
        NSTextElement *owned = [[NSTextElement alloc] initWithTextContentManager:manager];
        check(owned.textContentManager == manager, "designated_init_stores_manager");
        check(owned.childElements.count == 0, "designated_init_children_empty");
        check(owned.isRepresentedElement, "designated_init_represented");

        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        storage.attributedString = [[NSAttributedString alloc] initWithString:@"abcde"];
        NSTextRange *range = storage.documentRange;
        owned.elementRange = range;
        check(owned.elementRange == range, "element_range_identity");
        owned.textContentManager = nil;
        check(owned.textContentManager == nil, "content_manager_clear");
    }
    printf("SUMMARY appkit_nstextelement_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
