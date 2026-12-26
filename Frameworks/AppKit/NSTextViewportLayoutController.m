/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextViewportLayoutController implementation. */
#import "NSTextViewportLayoutController.h"
#import "NSTextLayoutManager.h"
#import "NSTextLayoutFragment.h"

@interface NSTextLayoutManager (ViewportSupport)
- (NSArray *)_layoutFragmentsForViewportController:(NSTextViewportLayoutController *)controller;
@end

@implementation NSTextViewportLayoutController {
    id<NSTextViewportLayoutControllerDelegate> _delegate;
    NSTextLayoutManager *_textLayoutManager;
    CGRect _viewportBounds;
    NSTextRange *_viewportRange;
}

- (instancetype)initWithTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    self = [super init];
    if (self != nil) {
        _textLayoutManager = textLayoutManager;
        _viewportBounds = CGRectZero;
    }
    return self;
}

- (void)dealloc {
    [_viewportRange release];
    [super dealloc];
}

- (id<NSTextViewportLayoutControllerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSTextViewportLayoutControllerDelegate>)delegate {
    _delegate = delegate;
}

- (NSTextLayoutManager *)textLayoutManager {
    return _textLayoutManager;
}

- (CGRect)viewportBounds {
    return _viewportBounds;
}

- (NSTextRange *)viewportRange {
    return _viewportRange;
}

- (void)layoutViewport {
    if (_delegate == nil) {
        _viewportBounds = CGRectZero;
        [_viewportRange release];
        _viewportRange = nil;
        return;
    }
    if ([_delegate respondsToSelector:@selector(textViewportLayoutControllerWillLayout:)])
        [_delegate textViewportLayoutControllerWillLayout:self];
    _viewportBounds =
        [_delegate viewportBoundsForTextViewportLayoutController:self];
    NSArray *fragments =
        [_textLayoutManager _layoutFragmentsForViewportController:self];
    for (NSTextLayoutFragment *fragment in fragments) {
        [_delegate textViewportLayoutController:self
            configureRenderingSurfaceForTextLayoutFragment:fragment];
    }
    NSTextRange *documentRange = [_textLayoutManager documentRange];
    if (documentRange != nil) {
        NSTextRange *range =
            [[NSTextRange alloc] initWithLocation:documentRange.location
                                      endLocation:documentRange.endLocation];
        [_viewportRange release];
        _viewportRange = range;
    }
    if ([_delegate respondsToSelector:@selector(textViewportLayoutControllerDidLayout:)])
        [_delegate textViewportLayoutControllerDidLayout:self];
}

- (void)adjustViewportByVerticalOffset:(CGFloat)verticalOffset {
    _viewportBounds.origin.y += verticalOffset;
}

- (CGFloat)relocateViewportToTextLocation:(id<NSTextLocation>)textLocation {
    if (textLocation == nil || _textLayoutManager == nil)
        return 0.0;
    NSTextRange *documentRange = [_textLayoutManager documentRange];
    NSTextRange *range = nil;
    if (documentRange != nil)
        range = [[NSTextRange alloc] initWithLocation:textLocation
                                          endLocation:documentRange.endLocation];
    if (range == nil)
        range = [[NSTextRange alloc] initWithLocation:textLocation];
    [_viewportRange release];
    _viewportRange = range;
    _viewportBounds.origin = CGPointZero;
    return 0.0;
}

@end
