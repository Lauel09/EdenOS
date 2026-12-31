/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTextKit2.h -- TextKit 2 core types and
 * UIFoundation attributed-string/document constants.
 */

#ifndef EDEN_UIFOUNDATION_NSTEXTKIT2_H
#define EDEN_UIFOUNDATION_NSTEXTKIT2_H

#import <Foundation/NSArray.h>
#import <Foundation/NSAttributedString.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSString.h>
#import <Foundation/NSHashTable.h>
#import <Foundation/NSException.h>

#ifndef UIF_EXTERN
#if defined(__cplusplus)
#define UIF_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define UIF_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

#ifndef NS_ASSUME_NONNULL_BEGIN
#define NS_ASSUME_NONNULL_BEGIN _Pragma("clang assume_nonnull begin")
#define NS_ASSUME_NONNULL_END   _Pragma("clang assume_nonnull end")
#endif

NS_ASSUME_NONNULL_BEGIN

/* Text-selection navigation enumeration options use the Foundation NSString enumeration values. */
#ifndef EDEN_UIFOUNDATION_STRING_ENUMERATION_OPTIONS
#define EDEN_UIFOUNDATION_STRING_ENUMERATION_OPTIONS
typedef NS_OPTIONS(NSUInteger, NSStringEnumerationOptions) {
    NSStringEnumerationByLines = 0,
    NSStringEnumerationByParagraphs = 1,
    NSStringEnumerationByComposedCharacterSequences = 2,
    NSStringEnumerationByWords = 3,
    NSStringEnumerationBySentences = 4,
    NSStringEnumerationByCaretPositions = 5,
    NSStringEnumerationByDeletionClusters = 6,
    NSStringEnumerationReverse = (1UL << 8),
    NSStringEnumerationSubstringNotRequired = (1UL << 9),
    NSStringEnumerationLocalized = (1UL << 10)
};
#endif

@class NSTextContainer;
@class NSTextContentManager;
@class NSTextContentStorage;
@class NSTextElement;
@class NSTextLayoutFragment;
@class NSTextLayoutManager;
@class NSTextLineFragment;
@class NSTextParagraph;
@class NSTextRange;
@class NSTextStorage;
@class NSTextSelection;
@class NSTextViewportLayoutController;
@class NSTextSelectionNavigation;
@protocol NSTextSelectionDataSource;

/* ---- Attributed-string / Document Constants (verified on macOS) ---- */

UIF_EXTERN NSString *const NSCharacterEncodingDocumentAttribute;
UIF_EXTERN NSString *const NSDocumentTypeDocumentOption;
UIF_EXTERN NSString *const NSTextMovementUserInfoKey;
UIF_EXTERN NSString *const NSVerticalGlyphFormAttributeName;
UIF_EXTERN NSString *const NSTextLocationTypeCountable;

/* ---- TextKit 2 Enums & Options ---- */

typedef NS_OPTIONS(NSUInteger, NSTextContentManagerEnumerationOptions) {
    NSTextContentManagerEnumerationOptionsNone    = 0,
    NSTextContentManagerEnumerationOptionsReverse = (1UL << 0)
};

typedef NS_OPTIONS(NSUInteger, NSTextLayoutFragmentEnumerationOptions) {
    NSTextLayoutFragmentEnumerationOptionsNone                    = 0,
    NSTextLayoutFragmentEnumerationOptionsReverse                 = (1UL << 0),
    NSTextLayoutFragmentEnumerationOptionsEstimatesSize           = (1UL << 1),
    NSTextLayoutFragmentEnumerationOptionsEnsuresLayout           = (1UL << 2),
    NSTextLayoutFragmentEnumerationOptionsEnsuresExtraLineFragment = (1UL << 3)
};

typedef NS_ENUM(NSUInteger, NSTextLayoutFragmentState) {
    NSTextLayoutFragmentStateNone                  = 0,
    NSTextLayoutFragmentStateEstimatedUsageBounds  = 1,
    NSTextLayoutFragmentStateCalculatedUsageBounds = 2,
    NSTextLayoutFragmentStateLayoutAvailable       = 3
};

typedef NS_ENUM(NSInteger, NSTextSelectionGranularity) {
    NSTextSelectionGranularityCharacter = 0,
    NSTextSelectionGranularityWord = 1,
    NSTextSelectionGranularityParagraph = 2,
    NSTextSelectionGranularityLine = 3,
    NSTextSelectionGranularitySentence = 4
};

typedef NS_ENUM(NSInteger, NSTextSelectionAffinity) {
    NSTextSelectionAffinityUpstream = 0,
    NSTextSelectionAffinityDownstream = 1
};

/* ---- Protocols ---- */

@protocol NSTextLocation <NSObject>
- (NSComparisonResult)compare:(id<NSTextLocation>)location;
@end

@protocol NSTextElementProvider <NSObject>
@property (nonatomic, readonly, strong) NSTextRange *documentRange;
- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block;
- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(nullable NSArray *)textElements;
- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler;
@optional
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to;
- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange
                         forEditingTextSelection:(BOOL)forEditingTextSelection;
@end

/* ---- NSTextRange ---- */

UIF_EXTERN
@interface NSTextRange : NSObject

@property (nonatomic, readonly, strong) id<NSTextLocation> location;
@property (nonatomic, readonly, strong) id<NSTextLocation> endLocation;
@property (nonatomic, readonly, getter=isEmpty) BOOL empty;
@property (nonatomic, readonly, getter=isNotEmpty) BOOL notEmpty;

- (nullable instancetype)initWithLocation:(id<NSTextLocation>)location
                              endLocation:(nullable id<NSTextLocation>)endLocation;
- (instancetype)initWithLocation:(id<NSTextLocation>)location;

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (BOOL)containsRange:(NSTextRange *)textRange;
- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange;
- (nullable instancetype)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange;
- (instancetype)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange;
- (id<NSTextLocation>)terminator;
- (nullable NSTextRange *)textRangeWithAdjustment:(NSUInteger)adjustments
                                   rangeProvider:(nullable NSTextRange * _Nullable (^)(id<NSTextLocation> location, BOOL forward))rangeProvider;
+ (nullable NSArray *)combineTextRanges:(NSArray *)textRanges
                       withTextRanges:(NSArray *)otherTextRanges
                         usingOperator:(NSUInteger)operatorType;

@end

UIF_EXTERN
@interface NSCountableTextLocation : NSObject <NSTextLocation>
@property (nonatomic, readonly) NSUInteger characterIndex;

+ (instancetype)endOfDocumentLocation;
- (instancetype)initWithIndex:(NSUInteger)characterIndex;
- (BOOL)isEndOfDocument;
- (NSString *)type;
- (void)setCharacterIndex:(NSUInteger)characterIndex;
- (BOOL)isEqualToTextLocation:(id)location;

@end

UIF_EXTERN
@interface NSCountableTextRange : NSTextRange
@property (nonatomic, readonly) NSRange range;

+ (instancetype)documentRange;
+ (BOOL)isBaseClassTestingMode;
+ (void)setBaseClassTestingMode:(BOOL)mode;
- (instancetype)initWithRange:(NSRange)range;
- (instancetype)initWithLocation:(id<NSTextLocation>)location
                     endLocation:(nullable id<NSTextLocation>)endLocation;
- (BOOL)isEndingAtEOD;
- (NSString *)type;

@end

/* ---- NSTextElement & NSTextParagraph ---- */

UIF_EXTERN
@interface NSTextElement : NSObject

@property (nonatomic, weak, nullable) NSTextContentManager *textContentManager;
@property (nonatomic, strong, nullable) NSTextRange *elementRange;
@property (nonatomic, readonly, copy) NSArray *childElements;
@property (nonatomic, readonly, weak, nullable) NSTextElement *parentElement;
@property (nonatomic, readonly) BOOL isRepresentedElement;
@property (nonatomic, assign) unsigned char coalescingType;

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager;
- (BOOL)isBeginningOfDocument;
- (BOOL)isEndOfDocument;
- (NSSize)estimatedIntrinsicContentSizeForTextLayoutManager:(nullable NSTextLayoutManager *)layoutManager;
- (nullable NSTextElement *)_firstRepresentableChildElement;
- (nullable NSTextElement *)childTextElementForLocation:(id<NSTextLocation>)location
                                            elementIndex:(nullable NSInteger *)elementIndex;
+ (NSUInteger)_searchElements:(NSArray *)elements forLocation:(id<NSTextLocation>)location;

@end

UIF_EXTERN
@interface NSTextParagraph : NSTextElement

@property (nonatomic, readonly, strong, nullable) NSAttributedString *attributedString;
@property (nonatomic, readonly, strong, nullable) NSTextRange *paragraphContentRange;
@property (nonatomic, readonly, strong, nullable) NSTextRange *paragraphSeparatorRange;
@property (nonatomic, readonly, strong, nullable) NSTextRange *paragraphRange;
@property (nonatomic, copy, nullable) NSDictionary *attributes;
@property (nonatomic) BOOL isBeginningOfParagraph;
@property (nonatomic) BOOL isEndOfParagraph;

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString;
- (instancetype)initWithString:(NSString *)string attributes:(nullable NSDictionary *)attributes;
- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString range:(NSRange)range;
- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager;
- (instancetype)initWithTextAttachment:(id)textAttachment attributes:(nullable NSDictionary *)attributes;
- (void)setAttributedString:(nullable NSAttributedString *)attributedString;
- (void)setParagraphContentRange:(nullable NSTextRange *)range;
- (void)setParagraphSeparatorRange:(nullable NSTextRange *)range;
- (void)synchronizeDocumentRange;

+ (NSArray *)textParagraphsForAttributedString:(NSAttributedString *)attributedString range:(NSRange)range;

- (void)enumerateSubstringsInRange:(NSRange)range
                           options:(NSUInteger)options
                        usingBlock:(void (^)(NSString * _Nullable substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop))block;
- (void)enumerateSubstringsFromLocation:(nullable id<NSTextLocation>)location
                               options:(NSUInteger)options
                            usingBlock:(void (^)(NSString * _Nullable substring, NSTextRange *substringRange, NSTextRange * _Nullable enclosingRange, BOOL *stop))block;

- (nullable id<NSTextLocation>)locationForCharacterIndex:(NSInteger)characterIndex
                                               actualRange:(nullable NSRangePointer)actualRange;
- (nullable id<NSTextLocation>)locationForCharacterIndex:(NSInteger)characterIndex
                                 dataSourceLocationsOnly:(BOOL)dataSourceLocationsOnly
                                             actualRange:(nullable NSRangePointer)actualRange;
- (NSRange)rangeForLocation:(nullable id<NSTextLocation>)location
          allowsTrailingEdge:(BOOL)allowsTrailingEdge;

- (BOOL)_containsTextAttachments;
- (void)_setContainsTextAttachments:(BOOL)flag;
- (NSArray *)anchoredTextAttachments;
- (NSInteger)_resolvedBaseWritingDirectionWithFallbackDirection:(NSInteger)fallbackDirection;
- (nullable const void *)_bidiLevelsForFallbackWritingDirection:(NSInteger)fallbackDirection
                           resolvedBaseWritingDirectionPointer:(nullable NSInteger *)resolvedDirection;
- (nullable id)_textElementLocationForCharacterIndex:(NSInteger)characterIndex;
- (void)_setElementTextLocation:(id)location forCharacterIndex:(NSInteger)characterIndex;

@end

/* ---- NSTextSelection ---- */

UIF_EXTERN
@interface NSTextSelection : NSObject <NSSecureCoding>

@property (nonatomic, readonly, copy) NSArray *textRanges;
@property (nonatomic, readonly) NSTextSelectionGranularity granularity;
@property (nonatomic, readonly) NSTextSelectionAffinity affinity;
@property (nonatomic, readonly, getter=isTransient) BOOL transient;
@property (nonatomic) CGFloat anchorPositionOffset;
@property (nonatomic, getter=isLogical) BOOL logical;
@property (nonatomic, strong, nullable) id<NSTextLocation> secondarySelectionLocation;
@property (nonatomic, copy, nullable) NSDictionary *typingAttributes;
@property (nonatomic, strong, nullable) id<NSTextLocation> selectionAnchorLocation;

+ (NSString *)descriptionForGranularity:(NSTextSelectionGranularity)granularity;
+ (NSString *)descriptionForAffinity:(NSTextSelectionAffinity)affinity;

- (instancetype)initWithRanges:(NSArray *)textRanges
                      affinity:(NSTextSelectionAffinity)affinity
                   granularity:(NSTextSelectionGranularity)granularity;
- (instancetype)initWithRange:(NSTextRange *)range
                     affinity:(NSTextSelectionAffinity)affinity
                  granularity:(NSTextSelectionGranularity)granularity;
- (instancetype)initWithLocation:(id<NSTextLocation>)location
                        affinity:(NSTextSelectionAffinity)affinity;
- (instancetype)init __attribute__((unavailable));

- (NSTextSelection *)textSelectionWithTextRanges:(NSArray *)textRanges;
- (BOOL)isEqualToTextSelection:(NSTextSelection *)textSelection;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (nullable NSTextRange *)textRangeContainingLocation:(id<NSTextLocation>)location;
- (BOOL)_containsLocation:(id<NSTextLocation>)location rangeIndex:(nullable NSUInteger *)rangeIndex;

@end

/* ---- NSTextSelectionNavigation ---- */

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationDirection) {
    NSTextSelectionNavigationDirectionForward = 0,
    NSTextSelectionNavigationDirectionBackward = 1,
    NSTextSelectionNavigationDirectionRight = 2,
    NSTextSelectionNavigationDirectionLeft = 3,
    NSTextSelectionNavigationDirectionUp = 4,
    NSTextSelectionNavigationDirectionDown = 5
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationDestination) {
    NSTextSelectionNavigationDestinationCharacter = 0,
    NSTextSelectionNavigationDestinationWord = 1,
    NSTextSelectionNavigationDestinationLine = 2,
    NSTextSelectionNavigationDestinationSentence = 3,
    NSTextSelectionNavigationDestinationParagraph = 4,
    NSTextSelectionNavigationDestinationContainer = 5,
    NSTextSelectionNavigationDestinationDocument = 6
};

typedef NS_OPTIONS(NSUInteger, NSTextSelectionNavigationModifier) {
    NSTextSelectionNavigationModifierExtend = (1UL << 0),
    NSTextSelectionNavigationModifierVisual = (1UL << 1),
    NSTextSelectionNavigationModifierMultiple = (1UL << 2)
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationWritingDirection) {
    NSTextSelectionNavigationWritingDirectionLeftToRight = 0,
    NSTextSelectionNavigationWritingDirectionRightToLeft = 1
};

typedef NS_ENUM(NSInteger, NSTextSelectionNavigationLayoutOrientation) {
    NSTextSelectionNavigationLayoutOrientationHorizontal = 0,
    NSTextSelectionNavigationLayoutOrientationVertical = 1
};

@protocol NSTextSelectionDataSource <NSObject>
@required
@property (strong, readonly) NSTextRange *documentRange;
- (void)enumerateSubstringsFromLocation:(id<NSTextLocation>)location
                                options:(NSStringEnumerationOptions)options
                             usingBlock:(void (^)(NSString * _Nullable substring,
                                                  NSTextRange *substringRange,
                                                  NSTextRange * _Nullable enclosingRange,
                                                  BOOL *stop))block;
- (nullable NSTextRange *)textRangeForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                         enclosingLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to;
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
                                      usingBlock:(void (^)(id<NSTextLocation> boundaryLocation, BOOL *stop))block;
- (NSTextSelectionNavigationLayoutOrientation)textLayoutOrientationAtLocation:(id<NSTextLocation>)location;
@end

UIF_EXTERN
@interface NSTextSelectionNavigation : NSObject

@property (nonatomic, readonly, weak) id <NSTextSelectionDataSource> textSelectionDataSource;
@property (nonatomic) BOOL allowsNonContiguousRanges;
@property (nonatomic) BOOL rotatesCoordinateSystemForLayoutOrientation;
@property (nonatomic) BOOL prefersVisuallyContiguousNavigation;

- (instancetype)initWithDataSource:(id <NSTextSelectionDataSource>)dataSource;
- (void)flushLayoutCache;
- (nullable NSTextSelection *)destinationSelectionForTextSelection:(NSTextSelection *)textSelection
                                                         direction:(NSTextSelectionNavigationDirection)direction
                                                       destination:(NSTextSelectionNavigationDestination)destination
                                                          extending:(BOOL)extending
                                                          confined:(BOOL)confined;
- (NSArray *)textSelectionsInteractingAtPoint:(CGPoint)point
                       inContainerAtLocation:(id<NSTextLocation>)containerLocation
                                      anchors:(NSArray *)anchors
                                    modifiers:(NSTextSelectionNavigationModifier)modifiers
                                    selecting:(BOOL)selecting
                                       bounds:(CGRect)bounds;
- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                    enclosingTextSelection:(NSTextSelection *)textSelection;
- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                                    enclosingPoint:(CGPoint)point
                                          inContainerAtLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection
                                                         writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection;
- (NSArray *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                   direction:(NSTextSelectionNavigationDirection)direction
                                 destination:(NSTextSelectionNavigationDestination)destination
                          allowsDecomposition:(BOOL)allowsDecomposition;
- (NSArray *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                   direction:(NSTextSelectionNavigationDirection)direction
                                 destination:(NSTextSelectionNavigationDestination)destination
                          allowsDecomposition:(BOOL)allowsDecomposition
                                    confined:(BOOL)confined;

@end

/* ---- NSTextContentManager & NSTextContentStorage ---- */

UIF_EXTERN NSString *const NSTextContentStorageUnsupportedAttributeAddedNotification;

@protocol NSTextContentManagerDelegate <NSObject>
@optional
- (nullable NSTextElement *)textContentManager:(NSTextContentManager *)textContentManager
                            textElementAtLocation:(id<NSTextLocation>)location;
- (BOOL)textContentManager:(NSTextContentManager *)textContentManager
    shouldEnumerateTextElement:(NSTextElement *)textElement
                       options:(NSTextContentManagerEnumerationOptions)options;
@end

@protocol NSTextContentStorageDelegate <NSTextContentManagerDelegate>
@optional
- (nullable NSTextParagraph *)textContentStorage:(NSTextContentStorage *)textContentStorage
                         textParagraphWithRange:(NSRange)range;
@end

UIF_EXTERN
@interface NSTextContentManager : NSObject <NSTextElementProvider, NSSecureCoding>

@property (nonatomic, weak, nullable) id <NSTextContentManagerDelegate> delegate;
@property (nonatomic, readonly, copy) NSArray *textLayoutManagers;
@property (nonatomic, strong, nullable) NSTextLayoutManager *primaryTextLayoutManager;
@property (nonatomic, readonly, strong) NSTextRange *documentRange;
@property (nonatomic, readonly) BOOL hasEditingTransaction;
@property (nonatomic) NSInteger maximumNumberOfUncachedElements;
@property (nonatomic) BOOL automaticallySynchronizesTextLayoutManagers;
@property (nonatomic) BOOL automaticallySynchronizesToBackingStore;
@property (nonatomic, readonly) BOOL containsExtraLineFragment;
@property (nonatomic, readonly) BOOL isCountableDataSource;
@property (nonatomic, readonly) BOOL supportsAnchoredTextAttachments;
@property (nonatomic, readonly) BOOL _hasAnchoredTextAttachments;
@property (nonatomic, readonly) NSInteger baseWritingDirectionResolutionStrategy;

+ (NSInteger)defaultBaseWritingDirectionResolutionStrategy;

- (void)_incrementTransactionStack;
- (void)_decrementTransactionStack;
- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler;
- (NSArray *)textElementsForRange:(NSTextRange *)range;
- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction;
- (void)performEditingTransactionWithBlock:(void (^)(void))transaction;
- (void)recordEditActionInRange:(NSTextRange *)originalTextRange newTextRange:(NSTextRange *)newTextRange;

@end

UIF_EXTERN
@interface NSTextContentStorage : NSTextContentManager

@property (nonatomic, weak, nullable) id <NSTextContentStorageDelegate> delegate;
@property (nonatomic, copy, nullable) NSAttributedString *attributedString;
@property (nonatomic, strong, nullable) NSTextStorage *textStorage;
@property (nonatomic) BOOL copiesContentsInTextParagraphs;
@property (nonatomic) BOOL includesTextListMarkers;
@property (nonatomic) NSInteger baseWritingDirectionResolutionStrategy;

- (void)_commonInitialization;
- (void)_set_hasAnchoredTextAttachments:(BOOL)flag;
- (void)setSupportsAnchoredTextAttachments:(BOOL)flag;
- (BOOL)_supportsTextAttributesInRange:(NSRange)range;
- (void)beginEditingTransaction;
- (void)endEditingTransaction;
- (void)performEditingTransactionForTextStorage:(NSTextStorage *)textStorage usingBlock:(void (^)(void))block;
- (void)performEditingTransactionForTextStorage:(NSTextStorage *)textStorage withBlock:(void (^)(void))block;
- (void)processEditingForTextStorage:(NSTextStorage *)textStorage
                              edited:(NSTextStorageEditActions)editedMask
                               range:(NSRange)newCharRange
                      changeInLength:(NSInteger)delta
                    invalidatedRange:(NSRange)invalidatedCharRange;

- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement;
- (nullable NSAttributedString *)attributedStringForTextElements:(NSArray *)textElements;
- (nullable NSTextElement *)textElementForAttributedString:(NSAttributedString *)attributedString;
- (nullable NSArray *)textElementsForAttributedString:(NSAttributedString *)attributedString;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location offset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to;
- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange
                         forEditingTextSelection:(BOOL)forEditingTextSelection;
- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block;
- (void)replaceContentsInRange:(NSTextRange *)range withTextElements:(nullable NSArray *)textElements;
- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler;
- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler;

@end

/* ---- NSTextLineFragment ---- */

UIF_EXTERN
@interface NSTextLineFragment : NSObject <NSSecureCoding>

@property (nonatomic, readonly, strong) NSAttributedString *attributedString;
@property (nonatomic, readonly) NSRange characterRange;
@property (nonatomic, readonly) NSRect typographicBounds;
@property (nonatomic, readonly) NSPoint glyphOrigin;

- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString range:(NSRange)range;
- (instancetype)initWithString:(NSString *)string
                    attributes:(NSDictionary *)attributes
                         range:(NSRange)range;

- (NSPoint)locationForCharacterAtIndex:(NSInteger)index;
- (NSInteger)characterIndexForPoint:(NSPoint)point;
- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point;
- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context;

@end

/* ---- NSTextLayoutFragment ---- */

UIF_EXTERN
@interface NSTextLayoutFragment : NSObject <NSSecureCoding>

@property (nonatomic, readonly, weak, nullable) NSTextLayoutManager *textLayoutManager;
@property (nonatomic, readonly, weak, nullable) NSTextElement *textElement;
@property (nonatomic, readonly, strong) NSTextRange *rangeInElement;
@property (nonatomic, readonly, copy) NSArray *textLineFragments;
@property (nonatomic, readonly) NSRect layoutFragmentFrame;
@property (nonatomic, readonly) NSRect renderingSurfaceBounds;
@property (nonatomic, readonly) NSTextLayoutFragmentState state;
@property (nonatomic, readonly) CGFloat leadingPadding;
@property (nonatomic, readonly) CGFloat trailingPadding;
@property (nonatomic, readonly) CGFloat topMargin;
@property (nonatomic, readonly) CGFloat bottomMargin;

- (instancetype)initWithTextElement:(NSTextElement *)textElement
                              range:(nullable NSTextRange *)rangeInElement;
- (void)invalidateLayout;
- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context;

@end

/* ---- NSTextViewportLayoutController ---- */

@protocol NSTextViewportLayoutControllerDelegate <NSObject>
- (CGRect)viewportBoundsForTextViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController;
- (void)textViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController
    configureRenderingSurfaceForTextLayoutFragment:(NSTextLayoutFragment *)textLayoutFragment;
@optional
- (void)textViewportLayoutControllerWillLayout:(NSTextViewportLayoutController *)textViewportLayoutController;
- (void)textViewportLayoutControllerDidLayout:(NSTextViewportLayoutController *)textViewportLayoutController;
@end

UIF_EXTERN
@interface NSTextViewportLayoutController : NSObject

@property (nonatomic, weak, nullable) id <NSTextViewportLayoutControllerDelegate> delegate;
@property (nonatomic, weak, readonly, nullable) NSTextLayoutManager *textLayoutManager;
@property (nonatomic, readonly) CGRect viewportBounds;
@property (nonatomic, readonly, strong, nullable) NSTextRange *viewportRange;

- (instancetype)initWithTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (instancetype)initWithTextContainer:(NSTextContainer *)textContainer;
- (instancetype)initWithElementProvider:(id)elementProvider;
- (nullable NSTextContainer *)textContainer;
- (nullable id)elementProvider;
- (void)enumerateViewportElementsFromLocation:(nullable id<NSTextLocation>)location
                                      options:(NSTextLayoutFragmentEnumerationOptions)options
                                   usingBlock:(void (^)(NSTextLayoutFragment * _Nullable fragment, BOOL *stop))block;
- (void)layoutViewport;
- (CGFloat)relocateViewportToTextLocation:(id<NSTextLocation>)textLocation;
- (void)adjustViewportByVerticalOffset:(CGFloat)verticalOffset;

@end

/* ---- NSTextLayoutManager ---- */

UIF_EXTERN
@interface NSTextLayoutManager : NSObject <NSSecureCoding>

@property (nonatomic, weak, nullable) id delegate;
@property (nonatomic, readonly, weak, nullable) NSTextContentManager *textContentManager;
@property (nonatomic, strong, nullable) NSTextContainer *textContainer;
@property (nonatomic, readonly, strong, nullable) id textViewportLayoutController;
@property (nonatomic, copy) NSArray *textSelections;
@property (nonatomic, readonly) NSRect usageBoundsForTextContainer;
@property (nonatomic) BOOL usesFontLeading;
@property (nonatomic) BOOL limitsLayoutForSuspiciousContents;
@property (nonatomic) BOOL usesHyphenation;
@property (nonatomic) BOOL resolvesNaturalAlignmentWithBaseWritingDirection;
- (void)setTextContentManager:(nullable NSTextContentManager *)textContentManager;

- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager;
- (nullable NSTextLayoutFragment *)textLayoutFragmentForPosition:(NSPoint)position;
- (nullable NSTextLayoutFragment *)textLayoutFragmentForLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)enumerateTextLayoutFragmentsFromLocation:(nullable id<NSTextLocation>)location
                                                                options:(NSTextLayoutFragmentEnumerationOptions)options
                                                             usingBlock:(BOOL (^)(NSTextLayoutFragment *layoutFragment))block;
- (void)invalidateLayoutForRange:(NSTextRange *)range;
- (void)ensureLayoutForRange:(NSTextRange *)range;
- (void)ensureLayoutForBounds:(NSRect)bounds;
- (void)invalidateRenderingAttributesForTextRange:(NSTextRange *)textRange;
- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(NSArray *)textElements;
- (void)replaceContentsInRange:(NSTextRange *)range
          withAttributedString:(NSAttributedString *)attributedString;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_UIFOUNDATION_NSTEXTKIT2_H */
