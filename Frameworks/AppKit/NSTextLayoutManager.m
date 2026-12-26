/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutManager implementation. */
#import "NSTextLayoutManager.h"
#import "NSTextContentManager.h"
#import "NSTextElement.h"
#import "NSTextLayoutFragment.h"
#import "NSTextViewportLayoutController.h"
#import <AppKit/NSTextContainer.h>

@interface NSTextLayoutManagerLocation : NSObject <NSTextLocation>
@end

@implementation NSTextLayoutManagerLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    (void)location;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[NSTextLayoutManagerLocation class]];
}
- (NSUInteger)hash {
    return 0;
}
@end

@implementation NSTextLayoutManager {
    id<NSTextLayoutManagerDelegate> _delegate;
    NSTextContentManager *_textContentManager;
    NSTextContainer *_textContainer;
    BOOL _usesFontLeading;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _usesHyphenation;
    NSArray *_textSelections;
    NSTextSelectionNavigation *_textSelectionNavigation;
    NSTextViewportLayoutController *_textViewportLayoutController;
    NSTextContainer *_viewportTextContainer;
    NSOperationQueue *_layoutQueue;
    NSTextRange *_fallbackDocumentRange;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _usesFontLeading = YES;
        _limitsLayoutForSuspiciousContents = NO;
        _usesHyphenation = NO;
    }
    return self;
}

- (void)dealloc {
    [_textContainer release];
    [_textSelections release];
    [_textSelectionNavigation release];
    [_textViewportLayoutController release];
    [_viewportTextContainer release];
    [_layoutQueue release];
    [_fallbackDocumentRange release];
    [super dealloc];
}

- (id<NSTextLayoutManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSTextLayoutManagerDelegate>)delegate {
    _delegate = delegate;
}

- (NSTextContentManager *)textContentManager {
    return _textContentManager;
}

- (void)setTextContentManager:(NSTextContentManager *)textContentManager {
    _textContentManager = textContentManager;
}

- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager {
    if (textContentManager == _textContentManager)
        return;
    NSTextContentManager *old = _textContentManager;
    if (old != nil)
        [old removeTextLayoutManager:self];
    if (textContentManager != nil)
        [textContentManager addTextLayoutManager:self];
}

- (NSTextContainer *)textContainer {
    return _textContainer;
}

- (void)setTextContainer:(NSTextContainer *)textContainer {
    NSTextContainer *retained = [textContainer retain];
    [_textContainer release];
    _textContainer = retained;
}

- (CGRect)usageBoundsForTextContainer {
    return CGRectZero;
}

- (NSOperationQueue *)layoutQueue {
    return _layoutQueue;
}

- (void)setLayoutQueue:(NSOperationQueue *)layoutQueue {
    NSOperationQueue *retained = [layoutQueue retain];
    [_layoutQueue release];
    _layoutQueue = retained;
}

- (BOOL)usesFontLeading {
    return _usesFontLeading;
}

- (void)setUsesFontLeading:(BOOL)flag {
    _usesFontLeading = flag;
}

- (BOOL)limitsLayoutForSuspiciousContents {
    return _limitsLayoutForSuspiciousContents;
}

- (void)setLimitsLayoutForSuspiciousContents:(BOOL)flag {
    _limitsLayoutForSuspiciousContents = flag;
}

- (BOOL)usesHyphenation {
    return _usesHyphenation;
}

- (void)setUsesHyphenation:(BOOL)flag {
    _usesHyphenation = flag;
}

- (NSArray *)textSelections {
    return _textSelections;
}

- (void)setTextSelections:(NSArray *)selections {
    NSArray *copy = [selections copy];
    [_textSelections release];
    _textSelections = copy;
}

- (NSTextRange *)documentRange {
    if (_textContentManager != nil)
        return [_textContentManager documentRange];
    if (_fallbackDocumentRange == nil) {
        NSTextLayoutManagerLocation *location =
            [[NSTextLayoutManagerLocation alloc] init];
        _fallbackDocumentRange =
            [[NSTextRange alloc] initWithLocation:location];
        [location release];
    }
    return _fallbackDocumentRange;
}

- (NSTextSelectionNavigation *)textSelectionNavigation {
    if (_textSelectionNavigation == nil)
        _textSelectionNavigation =
            [[NSTextSelectionNavigation alloc] initWithDataSource:self];
    return _textSelectionNavigation;
}

- (void)setTextSelectionNavigation:(NSTextSelectionNavigation *)navigation {
    NSTextSelectionNavigation *retained = [navigation retain];
    [_textSelectionNavigation release];
    _textSelectionNavigation = retained;
}

- (NSTextViewportLayoutController *)textViewportLayoutController {
    if (_viewportTextContainer != _textContainer) {
        [_textViewportLayoutController release];
        _textViewportLayoutController = nil;
        [_viewportTextContainer release];
        _viewportTextContainer = [_textContainer retain];
        if (_textContainer != nil)
            _textViewportLayoutController =
                [[NSTextViewportLayoutController alloc] initWithTextLayoutManager:self];
    }
    return _textViewportLayoutController;
}

/* NSTextSelectionDataSource */

- (void)enumerateSubstringsFromLocation:(id<NSTextLocation>)location
                               options:(NSUInteger)options
                            usingBlock:(void (^)(NSString * _Nullable substring,
                                                 NSTextRange *substringRange,
                                                 NSTextRange * _Nullable enclosingRange,
                                                 BOOL *stop))block {
    (void)location;
    (void)options;
    (void)block;
}

- (NSTextRange *)textRangeForSelectionGranularity:(NSTextSelectionGranularity)granularity
                                enclosingLocation:(id<NSTextLocation>)location {
    (void)granularity;
    (void)location;
    return nil;
}

- (id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location
                                withOffset:(NSInteger)offset {
    if (_textContentManager != nil &&
        [_textContentManager respondsToSelector:@selector(locationFromLocation:withOffset:)])
        return [(id<NSTextSelectionDataSource>)_textContentManager
            locationFromLocation:location withOffset:offset];
    return nil;
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from
                     toLocation:(id<NSTextLocation>)to {
    if (_textContentManager != nil &&
        [_textContentManager respondsToSelector:@selector(offsetFromLocation:toLocation:)])
        return [(id<NSTextSelectionDataSource>)_textContentManager
            offsetFromLocation:from toLocation:to];
    return 0;
}

- (NSTextSelectionNavigationWritingDirection)baseWritingDirectionAtLocation:(id<NSTextLocation>)location {
    (void)location;
    return NSTextSelectionNavigationWritingDirectionLeftToRight;
}

- (void)enumerateCaretOffsetsInLineFragmentAtLocation:(id<NSTextLocation>)location
                                          usingBlock:(void (^)(CGFloat caretOffset,
                                                               id<NSTextLocation> location,
                                                               BOOL leadingEdge,
                                                               BOOL *stop))block {
    (void)location;
    (void)block;
}

- (NSTextRange *)lineFragmentRangeForPoint:(CGPoint)point
                     inContainerAtLocation:(id<NSTextLocation>)location {
    (void)point;
    (void)location;
    return nil;
}

- (NSArray *)_layoutFragmentsForViewportController:(NSTextViewportLayoutController *)controller {
    (void)controller;
    NSMutableArray *result = [[NSMutableArray alloc] init];
    if (_textContentManager != nil) {
        NSArray *elements =
            [_textContentManager textElementsForRange:[_textContentManager documentRange]];
        for (NSTextElement *element in elements) {
            NSTextLayoutFragment *fragment =
                [[NSTextLayoutFragment alloc] initWithTextElement:element
                                                           range:element.elementRange];
            [fragment setTextLayoutManager:self];
            [result addObject:fragment];
            [fragment release];
        }
    }
    NSArray *copy = [[result copy] autorelease];
    [result release];
    return copy;
}

@end
