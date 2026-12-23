/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTextKit2.h -- Clean-room Apple-compatible TextKit 2 core types and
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

@class NSTextContainer;
@class NSTextContentManager;
@class NSTextElement;
@class NSTextLayoutFragment;
@class NSTextLayoutManager;
@class NSTextLineFragment;
@class NSTextParagraph;
@class NSTextRange;
@class NSTextStorage;

/* ---- Attributed-string / Document Constants (verified on macOS) ---- */

UIF_EXTERN NSString *const NSCharacterEncodingDocumentAttribute;
UIF_EXTERN NSString *const NSDocumentTypeDocumentOption;
UIF_EXTERN NSString *const NSTextMovementUserInfoKey;
UIF_EXTERN NSString *const NSVerticalGlyphFormAttributeName;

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

- (nullable instancetype)initWithLocation:(id<NSTextLocation>)location
                              endLocation:(nullable id<NSTextLocation>)endLocation;
- (instancetype)initWithLocation:(id<NSTextLocation>)location;

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (BOOL)containsRange:(NSTextRange *)textRange;
- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange;
- (nullable instancetype)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange;
- (instancetype)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange;

@end

/* ---- NSTextElement & NSTextParagraph ---- */

UIF_EXTERN
@interface NSTextElement : NSObject

@property (nonatomic, weak, nullable) NSTextContentManager *textContentManager;
@property (nonatomic, strong, nullable) NSTextRange *elementRange;
@property (nonatomic, readonly, copy) NSArray *childElements;
@property (nonatomic, readonly, weak, nullable) NSTextElement *parentElement;
@property (nonatomic, readonly) BOOL isRepresentedElement;

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager;

@end

UIF_EXTERN
@interface NSTextParagraph : NSTextElement

@property (nonatomic, readonly, strong) NSAttributedString *attributedString;
@property (nonatomic, readonly, strong, nullable) NSTextRange *paragraphContentRange;
@property (nonatomic, readonly, strong, nullable) NSTextRange *paragraphSeparatorRange;

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString;

@end

/* ---- NSTextContentManager & NSTextContentStorage ---- */

UIF_EXTERN
@interface NSTextContentManager : NSObject <NSTextElementProvider, NSSecureCoding>

@property (nonatomic, weak, nullable) id delegate;
@property (nonatomic, readonly, copy) NSArray *textLayoutManagers;
@property (nonatomic, strong, nullable) NSTextLayoutManager *primaryTextLayoutManager;
@property (nonatomic, readonly, strong) NSTextRange *documentRange;
@property (nonatomic, readonly) BOOL hasEditingTransaction;
@property (nonatomic) BOOL automaticallySynchronizesTextLayoutManagers;
@property (nonatomic) BOOL automaticallySynchronizesToBackingStore;

- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler;
- (NSArray *)textElementsForRange:(NSTextRange *)range;
- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction;
- (void)recordEditActionInRange:(NSTextRange *)originalTextRange newTextRange:(NSTextRange *)newTextRange;

@end

UIF_EXTERN
@interface NSTextContentStorage : NSTextContentManager

@property (nonatomic, copy, nullable) NSAttributedString *attributedString;
@property (nonatomic, strong, nullable) NSTextStorage *textStorage;

- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement;
- (nullable NSTextElement *)textElementForAttributedString:(NSAttributedString *)attributedString;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to;
- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange
                         forEditingTextSelection:(BOOL)forEditingTextSelection;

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
