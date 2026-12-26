/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextListElement formatting and grouping. */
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
        NSTextList *list = [[NSTextList alloc] initWithMarkerFormat:@"{disc}" options:0];
        NSAttributedString *contents = [[NSAttributedString alloc] initWithString:@"item"];
        NSMutableDictionary *attributes = [NSMutableDictionary dictionaryWithObject:@"v"
                                                                             forKey:@"k"];
        NSTextListElement *leaf = [NSTextListElement textListElementWithContents:contents
                                                                markerAttributes:attributes
                                                                        textList:list
                                                                   childElements:nil];
        check(leaf != nil, "leaf_factory_non_nil");
        check([leaf isKindOfClass:[NSTextListElement class]], "leaf_class");
        check([leaf isKindOfClass:[NSTextParagraph class]], "leaf_is_paragraph");
        check(leaf.contents == contents, "leaf_contents_identity");
        check(leaf.textList == list, "leaf_text_list_identity");
        check(leaf.markerAttributes.count == 1, "leaf_marker_attrs_count");
        [attributes setObject:@"w" forKey:@"k"];
        check([leaf.markerAttributes[@"k"] isEqualToString:@"v"],
              "leaf_marker_attrs_snapshot_copy");
        check(leaf.childElements == nil, "leaf_children_nil");
        check(leaf.parentElement == nil, "leaf_parent_nil");
        check(leaf.isRepresentedElement, "leaf_represented_yes");
        check([leaf.attributedString.string isEqualToString:@"\t\u2022\titem\n"],
              "leaf_attributed_string_marker_format");
        check(leaf.attributedString != contents, "leaf_attributed_string_not_contents");

        NSTextListElement *nilChildren = [NSTextListElement textListElementWithChildElements:@[]
                                                                                    textList:list
                                                                                nestingLevel:0];
        check(nilChildren == nil, "empty_children_factory_nil");
        NSException *negative = nil;
        @try {
            __unused NSTextListElement *bad =
                [NSTextListElement textListElementWithChildElements:@[ leaf ]
                                                           textList:list
                                                       nestingLevel:-1];
        } @catch (NSException *exception) {
            negative = exception;
        }
        check([negative.name isEqualToString:NSInvalidArgumentException],
              "negative_nesting_raises");
        check([negative.reason rangeOfString:@"negative nesting level"].location != NSNotFound,
              "negative_nesting_reason");

        NSTextListElement *child = [NSTextListElement textListElementWithContents:contents
                                                                 markerAttributes:nil
                                                                         textList:list
                                                                    childElements:nil];
        NSTextListElement *group = [NSTextListElement textListElementWithChildElements:@[ child ]
                                                                              textList:list
                                                                          nestingLevel:0];
        check(group != nil, "group_factory_non_nil");
        check(group.childElements.count == 1, "group_child_count");
        check(group.childElements.firstObject == child, "group_child_identity_nesting_zero");
        check(group.contents == nil, "group_contents_nil");
        check(!group.isRepresentedElement, "group_represented_no");
        check(group.attributedString == nil, "group_attributed_string_nil");

        NSTextListElement *nested = [NSTextListElement textListElementWithChildElements:@[ child ]
                                                                               textList:list
                                                                           nestingLevel:1];
        check(nested != nil && nested.childElements.count == 1, "nested_group_created");

        [child setValue:group forKey:@"parentElement"];
        check(child.parentElement == group, "parent_settable");

        NSTextListElement *designated = [[NSTextListElement alloc] initWithParentElement:group
                                                                                textList:list
                                                                                contents:contents
                                                                        markerAttributes:nil
                                                                           childElements:nil];
        check(designated.parentElement == group && designated.contents == contents,
              "designated_init_stores_parent_contents");
    }
    printf("SUMMARY appkit_nstextlistelement_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
