/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextSelectionNavigation implementation. */
#import "NSTextSelectionNavigation.h"

@implementation NSTextSelectionNavigation {
    id<NSTextSelectionDataSource> _dataSource;
    BOOL _allowsNonContiguousRanges;
    BOOL _rotatesCoordinateSystemForLayoutOrientation;
}

- (instancetype)init {
    return [self initWithDataSource:nil];
}

- (instancetype)initWithDataSource:(id<NSTextSelectionDataSource>)dataSource {
    self = [super init];
    if (self != nil) {
        _dataSource = dataSource;
        _allowsNonContiguousRanges = YES;
        _rotatesCoordinateSystemForLayoutOrientation = NO;
    }
    return self;
}

- (id<NSTextSelectionDataSource>)textSelectionDataSource {
    return _dataSource;
}

- (void)setTextSelectionDataSource:(id<NSTextSelectionDataSource>)dataSource {
    _dataSource = dataSource;
}

- (BOOL)allowsNonContiguousRanges {
    return _allowsNonContiguousRanges;
}

- (void)setAllowsNonContiguousRanges:(BOOL)flag {
    _allowsNonContiguousRanges = flag;
}

- (BOOL)rotatesCoordinateSystemForLayoutOrientation {
    return _rotatesCoordinateSystemForLayoutOrientation;
}

- (void)setRotatesCoordinateSystemForLayoutOrientation:(BOOL)flag {
    _rotatesCoordinateSystemForLayoutOrientation = flag;
}

- (void)flushLayoutCache {
}

- (NSTextSelection *)destinationSelectionForTextSelection:(NSTextSelection *)textSelection
                                                direction:(NSTextSelectionNavigationDirection)direction
                                              destination:(NSTextSelectionNavigationDestination)destination
                                                extending:(BOOL)extending
                                                 confined:(BOOL)confined {
    (void)direction;
    (void)destination;
    (void)extending;
    (void)confined;
    if (textSelection == nil)
        return nil;
    return nil;
}

- (NSArray *)textSelectionsInteractingAtPoint:(CGPoint)point
                       inContainerAtLocation:(id<NSTextLocation>)containerLocation
                                     anchors:(NSArray *)anchors
                                   modifiers:(NSTextSelectionNavigationModifier)modifiers
                                   selecting:(BOOL)selecting
                                      bounds:(CGRect)bounds {
    (void)point;
    (void)containerLocation;
    (void)anchors;
    (void)modifiers;
    (void)selecting;
    (void)bounds;
    return @[];
}

- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                   enclosingTextSelection:(NSTextSelection *)textSelection {
    (void)selectionGranularity;
    (void)textSelection;
    return nil;
}

- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                           enclosingPoint:(CGPoint)point
                                 inContainerAtLocation:(id<NSTextLocation>)location {
    (void)selectionGranularity;
    (void)point;
    (void)location;
    return nil;
}

- (id<NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection
                                               writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection {
    (void)writingDirection;
    return nil;
}

- (NSArray<NSTextRange *> *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                                 direction:(NSTextSelectionNavigationDirection)direction
                                               destination:(NSTextSelectionNavigationDestination)destination
                                     allowsDecomposition:(BOOL)allowsDecomposition {
    (void)textSelection;
    (void)direction;
    (void)destination;
    (void)allowsDecomposition;
    return @[];
}

@end
