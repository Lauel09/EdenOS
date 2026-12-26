/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextAttachmentViewProvider implementation. */
#import "NSTextAttachmentViewProvider.h"

@implementation NSTextAttachmentViewProvider {
    NSView *_view;
    BOOL _tracksTextAttachmentViewBounds;
    NSTextAttachment *_textAttachment;
    NSTextLayoutManager *_textLayoutManager;
    id<NSTextLocation> _location;
    NSView *_parentView;
}

- (instancetype)initWithTextAttachment:(NSTextAttachment *)textAttachment
                            parentView:(NSView *)parentView
                     textLayoutManager:(NSTextLayoutManager *)textLayoutManager
                              location:(id<NSTextLocation>)location {
    self = [super init];
    if (self != nil) {
        _textAttachment = textAttachment;
        _parentView = parentView;
        _textLayoutManager = textLayoutManager;
        _location = [location retain];
    }
    return self;
}

- (void)dealloc {
    [_view release];
    [_location release];
    [super dealloc];
}

- (NSTextAttachment *)textAttachment {
    return _textAttachment;
}

- (NSTextLayoutManager *)textLayoutManager {
    return _textLayoutManager;
}

- (id<NSTextLocation>)location {
    return _location;
}

- (void)setLocation:(id<NSTextLocation>)location {
    if (_location != location) {
        [_location release];
        _location = [location retain];
    }
}

- (NSView *)view {
    if (_view == nil)
        [self loadView];
    return _view;
}

- (void)setView:(NSView *)view {
    if (_view != view) {
        [_view release];
        _view = [view retain];
    }
}

- (BOOL)tracksTextAttachmentViewBounds {
    return _tracksTextAttachmentViewBounds;
}

- (void)setTracksTextAttachmentViewBounds:(BOOL)tracksTextAttachmentViewBounds {
    _tracksTextAttachmentViewBounds = tracksTextAttachmentViewBounds ? YES : NO;
}

- (void)loadView {
}

- (CGRect)attachmentBoundsForAttributes:(NSDictionary *)attributes
                               location:(id<NSTextLocation>)location
                          textContainer:(NSTextContainer *)textContainer
                   proposedLineFragment:(CGRect)proposedLineFragment
                               position:(CGPoint)position {
    (void)attributes;
    (void)location;
    (void)textContainer;
    (void)proposedLineFragment;
    (void)position;
    return CGRectZero;
}

@end
