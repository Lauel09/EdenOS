/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionViewTransitionLayout behavior. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_COLLECTION_VIEW_TRANSITION_LAYOUT_H
@interface NSCollectionViewTransitionLayout (OracleInterpolation)
- (NSCollectionViewLayoutAttributes *)
    interpolatedLayoutAttributesFromLayoutAttributes:
        (nullable NSCollectionViewLayoutAttributes *)fromAttributes
                                  toLayoutAttributes:
                                      (nullable NSCollectionViewLayoutAttributes *)toAttributes
                                            progress:(CGFloat)progress;
@end
#endif

@interface TestTransitionLayout : NSCollectionViewLayout
@property NSSize contentSizeValue;
@end

@implementation TestTransitionLayout
- (NSSize)collectionViewContentSize {
    return _contentSizeValue;
}
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        TestTransitionLayout *from = [[TestTransitionLayout alloc] init];
        from.contentSizeValue = NSMakeSize(100, 50);
        TestTransitionLayout *to = [[TestTransitionLayout alloc] init];
        to.contentSizeValue = NSMakeSize(200, 150);
        NSCollectionViewTransitionLayout *layout =
            [[NSCollectionViewTransitionLayout alloc] initWithCurrentLayout:from nextLayout:to];
        check(layout.currentLayout == from, "current_layout_identity");
        check(layout.nextLayout == to, "next_layout_identity");
        check(layout.transitionProgress == 0.0, "progress_default_zero");

        layout.transitionProgress = 1.25;
        check(layout.transitionProgress == 1.25, "progress_unclamped_high");
        layout.transitionProgress = -0.5;
        check(layout.transitionProgress == -0.5, "progress_unclamped_low");

        [layout updateValue:3.5 forAnimatedKey:@"customKey"];
        check([layout valueForAnimatedKey:@"customKey"] == 0.0, "animated_key_reads_zero");
        [layout updateValue:2.0 forAnimatedKey:@"frame"];
        check([layout valueForAnimatedKey:@"frame"] == 0.0, "animated_frame_reads_zero");
        check([layout valueForAnimatedKey:@"missing"] == 0.0, "animated_missing_zero");

        NSSize standalone = layout.collectionViewContentSize;
        check(standalone.width == 0 && standalone.height == 0, "standalone_content_size_zero");

        NSCollectionViewLayoutAttributes *fromAttrs = [NSCollectionViewLayoutAttributes
            layoutAttributesForItemWithIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]];
        fromAttrs.frame = NSMakeRect(0, 0, 10, 20);
        fromAttrs.alpha = 0.0;
        NSCollectionViewLayoutAttributes *toAttrs = [NSCollectionViewLayoutAttributes
            layoutAttributesForItemWithIndexPath:[NSIndexPath indexPathForItem:1 inSection:0]];
        toAttrs.frame = NSMakeRect(20, 40, 30, 40);
        toAttrs.alpha = 1.0;
        NSCollectionViewLayoutAttributes *mid =
            [layout interpolatedLayoutAttributesFromLayoutAttributes:fromAttrs
                                                  toLayoutAttributes:toAttrs
                                                            progress:0.5];
        check(mid != nil, "interpolated_non_nil");
        check(mid.frame.origin.x == 10 && mid.frame.origin.y == 20 && mid.frame.size.width == 20 &&
                  mid.frame.size.height == 30,
              "interpolated_frame_midpoint");
        check(mid.alpha == 0.5, "interpolated_alpha_midpoint");

        NSCollectionViewTransitionLayout *nilLayouts =
            [[NSCollectionViewTransitionLayout alloc] initWithCurrentLayout:nil nextLayout:nil];
        check(nilLayouts != nil && nilLayouts.currentLayout == nil && nilLayouts.nextLayout == nil,
              "nil_layouts_stored");

        NSException *raised = nil;
        @try {
            __unused id bad = [[NSCollectionViewTransitionLayout alloc] init];
        } @catch (NSException *exception) {
            raised = exception;
        }
        check([raised.name isEqualToString:NSInternalInconsistencyException], "plain_init_raises");
        check([raised.reason rangeOfString:@"not a valid initializer"].location != NSNotFound,
              "plain_init_reason");
    }
    printf("SUMMARY appkit_nscollectionviewtransitionlayout_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
