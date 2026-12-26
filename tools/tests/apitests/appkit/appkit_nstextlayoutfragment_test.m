/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextLayoutFragment state and lookup. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_TEXT_LINE_FRAGMENT_H
@interface NSTextLineFragment (OraclePrivate)
- (void)setGlyphOrigin:(CGPoint)glyphOrigin;
- (void)setTypographicBounds:(CGRect)typographicBounds;
@end
#endif

#ifndef EDEN_NS_TEXT_LAYOUT_FRAGMENT_H
@interface NSTextLayoutFragment (OraclePrivate)
- (void)setTextLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager;
- (void)setTextLineFragments:(nullable NSArray *)textLineFragments;
- (void)setLayoutFragmentFrame:(CGRect)layoutFragmentFrame;
- (void)setState:(NSTextLayoutFragmentState)state;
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
        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        storage.attributedString = [[NSAttributedString alloc] initWithString:@"hello"];
        NSTextRange *range = storage.documentRange;
        NSTextElement *element = [[NSTextElement alloc] initWithTextContentManager:storage];
        element.elementRange = range;

        NSTextLayoutFragment *fragment = [[NSTextLayoutFragment alloc] initWithTextElement:element
                                                                                     range:range];
        check(fragment != nil, "init_non_nil");
        check([fragment isKindOfClass:[NSTextLayoutFragment class]], "init_class");
        check(fragment.textElement == element, "text_element_identity");
        check(fragment.rangeInElement == range, "range_in_element_identity");
        check(fragment.textLineFragments == nil, "line_fragments_nil_default");
        check(fragment.state == NSTextLayoutFragmentStateNone, "state_none_default");
        check(CGRectEqualToRect(fragment.layoutFragmentFrame, CGRectZero),
              "layout_frame_zero_default");
        check(CGRectEqualToRect(fragment.renderingSurfaceBounds, CGRectZero),
              "surface_bounds_zero_default");
        check(fragment.textLayoutManager == nil, "layout_manager_nil_default");
        check(fragment.leadingPadding == 0.0 && fragment.trailingPadding == 0.0 &&
                  fragment.topMargin == 0.0 && fragment.bottomMargin == 0.0,
              "padding_defaults_zero");
        check(fragment.layoutQueue == nil, "layout_queue_nil_default");
        check(fragment.textAttachmentViewProviders != nil &&
                  fragment.textAttachmentViewProviders.count == 0,
              "attachment_providers_empty");

        NSTextLayoutFragment *nilRange = [[NSTextLayoutFragment alloc] initWithTextElement:element
                                                                                     range:nil];
        check(nilRange != nil && nilRange.rangeInElement == range, "nil_range_uses_element_range");
        NSTextLayoutFragment *nilElement = [[NSTextLayoutFragment alloc] initWithTextElement:nil
                                                                                       range:range];
        check(nilElement != nil && nilElement.textElement == nil &&
                  nilElement.rangeInElement == range,
              "nil_element_accepted");

        NSTextLineFragment *line = [[NSTextLineFragment alloc]
            initWithAttributedString:[[NSAttributedString alloc] initWithString:@"hello"]
                               range:NSMakeRange(0, 5)];
        [line setTypographicBounds:CGRectMake(0, 0, 50, 16)];
        [line setGlyphOrigin:CGPointMake(1, 2)];

        NSMutableArray *mutableLines = [NSMutableArray arrayWithObject:line];
        [fragment setTextLineFragments:mutableLines];
        [mutableLines removeAllObjects];
        check(fragment.textLineFragments.count == 1 &&
                  fragment.textLineFragments.firstObject == line,
              "line_fragments_copied");

        [fragment setLayoutFragmentFrame:CGRectMake(0, 0, 50, 16)];
        check(fragment.layoutFragmentFrame.size.width == 50 &&
                  fragment.layoutFragmentFrame.size.height == 16,
              "layout_frame_set");
        [fragment setState:NSTextLayoutFragmentStateLayoutAvailable];
        check(fragment.state == NSTextLayoutFragmentStateLayoutAvailable, "state_set");
        check(CGRectEqualToRect(fragment.renderingSurfaceBounds, CGRectMake(0, 0, 50, 16)),
              "surface_bounds_from_lines");
        check(CGRectEqualToRect([fragment frameForTextAttachmentAtLocation:range.location],
                                CGRectZero),
              "attachment_frame_zero");

        check([fragment textLineFragmentForVerticalOffset:8 requiresExactMatch:YES] == line,
              "vertical_exact_inside");
        check([fragment textLineFragmentForVerticalOffset:0 requiresExactMatch:YES] == line,
              "vertical_exact_top");
        check([fragment textLineFragmentForVerticalOffset:-2 requiresExactMatch:YES] == nil,
              "vertical_exact_before_nil");
        check([fragment textLineFragmentForVerticalOffset:16 requiresExactMatch:YES] == nil,
              "vertical_exact_end_nil");
        check([fragment textLineFragmentForVerticalOffset:-2 requiresExactMatch:NO] == line,
              "vertical_next_before");
        check([fragment textLineFragmentForVerticalOffset:16 requiresExactMatch:NO] == nil,
              "vertical_next_end_nil");

        [fragment invalidateLayout];
        check(fragment.state == NSTextLayoutFragmentStateNone, "invalidate_clears_state");
        check(fragment.textLineFragments != nil && fragment.textLineFragments.count == 0,
              "invalidate_clears_lines_to_empty");
        check(fragment.layoutFragmentFrame.size.width == 50 &&
                  fragment.layoutFragmentFrame.size.height == 16,
              "invalidate_keeps_frame");

        NSTextLayoutManager *layoutManager = [[NSTextLayoutManager alloc] init];
        [fragment setTextLayoutManager:layoutManager];
        check(fragment.textLayoutManager == layoutManager, "layout_manager_set");

        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        fragment.layoutQueue = queue;
        check(fragment.layoutQueue == queue, "layout_queue_set");
    }
    printf("SUMMARY appkit_nstextlayoutfragment_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
