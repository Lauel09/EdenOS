/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextSelectionNavigation — selection movement and data-source contract. */
#ifndef EDEN_NS_TEXT_SELECTION_NAVIGATION_H
#define EDEN_NS_TEXT_SELECTION_NAVIGATION_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextSelection.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextRange, NSTextLineFragment;

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationDirection) {
    NSTextSelectionNavigationDirectionForward = 0,
    NSTextSelectionNavigationDirectionBackward = 1,
    NSTextSelectionNavigationDirectionRight = 2,
    NSTextSelectionNavigationDirectionLeft = 3,
    NSTextSelectionNavigationDirectionUp = 4,
    NSTextSelectionNavigationDirectionDown = 5,
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationDestination) {
    NSTextSelectionNavigationDestinationCharacter = 0,
    NSTextSelectionNavigationDestinationWord = 1,
    NSTextSelectionNavigationDestinationLine = 2,
    NSTextSelectionNavigationDestinationSentence = 3,
    NSTextSelectionNavigationDestinationParagraph = 4,
    NSTextSelectionNavigationDestinationContainer = 5,
    NSTextSelectionNavigationDestinationDocument = 6,
};

typedef NS_OPTIONS(NSUInteger, NSTextSelectionNavigationModifier) {
    NSTextSelectionNavigationModifierNone = 0,
    NSTextSelectionNavigationModifierExtend = (1 << 0),
    NSTextSelectionNavigationModifierVisual = (1 << 1),
    NSTextSelectionNavigationModifierMultiple = (1 << 2),
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationWritingDirection) {
    NSTextSelectionNavigationWritingDirectionLeftToRight = 0,
    NSTextSelectionNavigationWritingDirectionRightToLeft = 1,
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationLayoutOrientation) {
    NSTextSelectionNavigationLayoutOrientationHorizontal = 0,
    NSTextSelectionNavigationLayoutOrientationVertical = 1,
};

@protocol NSTextSelectionDataSource <NSObject>
@required
@property (readonly) NSTextRange *documentRange;
- (void)enumerateSubstringsFromLocation:(id<NSTextLocation>)location
                               options:(NSUInteger)options
                            usingBlock:(void (^)(NSString * _Nullable substring,
                                                 NSTextRange *substringRange,
                                                 NSTextRange * _Nullable enclosingRange,
                                                 BOOL *stop))block;
- (nullable NSTextRange *)textRangeForSelectionGranularity:(NSTextSelectionGranularity)granularity
                                         enclosingLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location
                                          withOffset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from
                     toLocation:(id<NSTextLocation>)to;
- (NSTextSelectionNavigationWritingDirection)baseWritingDirectionAtLocation:(id<NSTextLocation>)location;
- (void)enumerateCaretOffsetsInLineFragmentAtLocation:(id<NSTextLocation>)location
                                          usingBlock:(void (^)(CGFloat caretOffset,
                                                               id<NSTextLocation> location,
                                                               BOOL leadingEdge,
                                                               BOOL *stop))block;
- (nullable NSTextRange *)lineFragmentRangeForPoint:(CGPoint)point
                              inContainerAtLocation:(id<NSTextLocation>)location;
@optional
- (void)enumerateContainerBoundariesFromLocation:(id<NSTextLocation>)location
                                         reverse:(BOOL)reverse
                                      usingBlock:(void (^)(id<NSTextLocation> boundaryLocation,
                                                           BOOL *stop))block;
- (NSTextSelectionNavigationLayoutOrientation)textLayoutOrientationAtLocation:(id<NSTextLocation>)location;
@end

@interface NSTextSelectionNavigation : NSObject

- (instancetype)init;
- (instancetype)initWithDataSource:(nullable id<NSTextSelectionDataSource>)dataSource;

@property (nullable, weak) id<NSTextSelectionDataSource> textSelectionDataSource;
@property BOOL allowsNonContiguousRanges;
@property BOOL rotatesCoordinateSystemForLayoutOrientation;

- (void)flushLayoutCache;
- (nullable NSTextSelection *)destinationSelectionForTextSelection:(nullable NSTextSelection *)textSelection
                                                        direction:(NSTextSelectionNavigationDirection)direction
                                                      destination:(NSTextSelectionNavigationDestination)destination
                                                        extending:(BOOL)extending
                                                         confined:(BOOL)confined;
- (nullable NSArray<NSTextSelection *> *)textSelectionsInteractingAtPoint:(CGPoint)point
                                                     inContainerAtLocation:(id<NSTextLocation>)containerLocation
                                                                   anchors:(NSArray<NSTextSelection *> *)anchors
                                                                 modifiers:(NSTextSelectionNavigationModifier)modifiers
                                                                 selecting:(BOOL)selecting
                                                                    bounds:(CGRect)bounds;
- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                              enclosingTextSelection:(NSTextSelection *)textSelection;
- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                                   enclosingPoint:(CGPoint)point
                                         inContainerAtLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection
                                                        writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection;
- (NSArray<NSTextRange *> *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                                 direction:(NSTextSelectionNavigationDirection)direction
                                               destination:(NSTextSelectionNavigationDestination)destination
                                      allowsDecomposition:(BOOL)allowsDecomposition;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_SELECTION_NAVIGATION_H */
