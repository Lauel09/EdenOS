/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutFragment implementation. */
#import "NSTextLayoutFragment.h"
#import "NSTextElement.h"
#import "NSTextLineFragment.h"

@interface NSTextLayoutFragmentLocation : NSObject <NSTextLocation>
@end

@implementation NSTextLayoutFragmentLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    (void)location;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[NSTextLayoutFragmentLocation class]];
}
- (NSUInteger)hash {
    return 0;
}
@end

@implementation NSTextLayoutFragment {
    NSTextLayoutManager *_textLayoutManager;
    NSTextElement *_textElement;
    NSTextRange *_rangeInElement;
    NSArray *_textLineFragments;
    NSTextLayoutFragmentState _state;
    CGRect _layoutFragmentFrame;
    NSOperationQueue *_layoutQueue;
    NSArray *_textAttachmentViewProviders;
}

- (instancetype)initWithTextElement:(NSTextElement *)textElement
                              range:(NSTextRange *)rangeInElement {
    self = [super init];
    if (self != nil) {
        _textElement = textElement;
        NSTextRange *range = rangeInElement;
        if (range == nil)
            range = textElement.elementRange;
        if (range == nil) {
            NSTextLayoutFragmentLocation *location =
                [[NSTextLayoutFragmentLocation alloc] init];
            range = [[NSTextRange alloc] initWithLocation:location];
            [range autorelease];
            [location release];
        }
        _rangeInElement = [range retain];
    }
    return self;
}

- (void)dealloc {
    [_rangeInElement release];
    [_textLineFragments release];
    [_layoutQueue release];
    [_textAttachmentViewProviders release];
    [super dealloc];
}

- (NSTextLayoutManager *)textLayoutManager {
    return _textLayoutManager;
}

- (void)setTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    _textLayoutManager = textLayoutManager;
}

- (NSTextElement *)textElement {
    return _textElement;
}

- (NSTextRange *)rangeInElement {
    return _rangeInElement;
}

- (NSArray *)textLineFragments {
    return _textLineFragments;
}

- (void)setTextLineFragments:(NSArray *)lineFragments {
    NSArray *copy = [lineFragments copy];
    [_textLineFragments release];
    _textLineFragments = copy;
}

- (NSTextLayoutFragmentState)state {
    return _state;
}

- (void)setState:(NSTextLayoutFragmentState)state {
    _state = state;
}

- (CGRect)layoutFragmentFrame {
    return _layoutFragmentFrame;
}

- (void)setLayoutFragmentFrame:(CGRect)frame {
    _layoutFragmentFrame = frame;
}

- (CGRect)renderingSurfaceBounds {
    if (_textLineFragments.count == 0)
        return CGRectZero;
    CGRect result = CGRectZero;
    BOOL first = YES;
    for (NSTextLineFragment *line in _textLineFragments) {
        CGRect bounds = line.typographicBounds;
        if (first) {
            result = bounds;
            first = NO;
        } else {
            result = CGRectUnion(result, bounds);
        }
    }
    return result;
}

- (CGFloat)leadingPadding {
    return 0.0;
}

- (CGFloat)trailingPadding {
    return 0.0;
}

- (CGFloat)topMargin {
    return 0.0;
}

- (CGFloat)bottomMargin {
    return 0.0;
}

- (NSOperationQueue *)layoutQueue {
    return _layoutQueue;
}

- (void)setLayoutQueue:(NSOperationQueue *)queue {
    NSOperationQueue *retained = [queue retain];
    [_layoutQueue release];
    _layoutQueue = retained;
}

- (NSArray *)textAttachmentViewProviders {
    if (_textAttachmentViewProviders == nil)
        _textAttachmentViewProviders = [[NSArray alloc] init];
    return _textAttachmentViewProviders;
}

- (NSTextLineFragment *)textLineFragmentForVerticalOffset:(CGFloat)verticalOffset
                                        requiresExactMatch:(BOOL)requiresExactMatch {
    NSTextLineFragment *next = nil;
    for (NSTextLineFragment *line in _textLineFragments) {
        CGRect bounds = line.typographicBounds;
        CGFloat minY = bounds.origin.y;
        CGFloat maxY = bounds.origin.y + bounds.size.height;
        if (verticalOffset >= minY && verticalOffset < maxY)
            return line;
        if (minY > verticalOffset &&
            (next == nil || minY < next.typographicBounds.origin.y))
            next = line;
    }
    return requiresExactMatch ? nil : next;
}

- (NSTextLineFragment *)textLineFragmentForTextLocation:(id<NSTextLocation>)textLocation
                                     isUpstreamAffinity:(BOOL)isUpstreamAffinity {
    (void)textLocation;
    (void)isUpstreamAffinity;
    return nil;
}

- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context {
    (void)point;
    (void)context;
}

- (CGRect)frameForTextAttachmentAtLocation:(id<NSTextLocation>)location {
    (void)location;
    return CGRectZero;
}

- (void)invalidateLayout {
    _state = NSTextLayoutFragmentStateNone;
    NSArray *empty = [[NSArray alloc] init];
    [_textLineFragments release];
    _textLineFragments = empty;
}

@end
