/* SPDX-License-Identifier: MPL-2.0 */
/*
 * UIFoundation.h -- Clean-room Apple-compatible UIFoundation PrivateFramework.
 *
 * Public API and ABI surface for PrivateFrameworks/UIFoundation.framework:
 *   - UINibDecoder / UINibDecodedObject (NIBArchive binary format reader)
 *   - NSParagraphStyle / NSMutableParagraphStyle
 *   - NSTextStorage (NSMutableAttributedString subclass + layout manager sync)
 *   - NSTextContainer & NSLayoutManager core TextKit primitives
 */

#ifndef EDEN_UIFOUNDATION_H
#define EDEN_UIFOUNDATION_H

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSData.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSAttributedString.h>
#import <Foundation/NSMutableAttributedString.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSRange.h>
#include "nibarchive.h"

#ifndef NS_ASSUME_NONNULL_BEGIN
#define NS_ASSUME_NONNULL_BEGIN _Pragma("clang assume_nonnull begin")
#define NS_ASSUME_NONNULL_END   _Pragma("clang assume_nonnull end")
#endif

#ifndef NS_ENUM
#define NS_ENUM(_type, _name) enum _name : _type _name; enum _name : _type
#endif

#ifndef NS_OPTIONS
#define NS_OPTIONS(_type, _name) enum _name : _type _name; enum _name : _type
#endif

#if defined(__cplusplus)
#define UIF_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define UIF_EXTERN extern __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

UIF_EXTERN const double UIFoundationVersionNumber;
UIF_EXTERN const unsigned char UIFoundationVersionString[];

/* ---- Text Alignment / Line Break / Writing Direction ---- */

typedef NS_ENUM(NSInteger, NSTextAlignment) {
    NSTextAlignmentLeft      = 0,
    NSTextAlignmentRight     = 1,
    NSTextAlignmentCenter    = 2,
    NSTextAlignmentJustified = 3,
    NSTextAlignmentNatural   = 4
};

typedef NS_ENUM(NSUInteger, NSLineBreakMode) {
    NSLineBreakByWordWrapping     = 0,
    NSLineBreakByCharWrapping     = 1,
    NSLineBreakByClipping         = 2,
    NSLineBreakByTruncatingHead   = 3,
    NSLineBreakByTruncatingTail   = 4,
    NSLineBreakByTruncatingMiddle = 5
};

typedef NS_ENUM(NSInteger, NSWritingDirection) {
    NSWritingDirectionNatural     = -1,
    NSWritingDirectionLeftToRight = 0,
    NSWritingDirectionRightToLeft = 1
};

typedef NS_OPTIONS(NSUInteger, NSTextStorageEditActions) {
    NSTextStorageEditedAttributes = (1UL << 0),
    NSTextStorageEditedCharacters = (1UL << 1)
};

UIF_EXTERN NSString *const NSTextStorageWillProcessEditingNotification;
UIF_EXTERN NSString *const NSTextStorageDidProcessEditingNotification;
UIF_EXTERN NSString *const UIFoundationParagraphStyleAttributeName;

/* ========================================================================= */
/* UINibDecoder & UINibDecodedObject (NIBArchive object graph decoder)       */
/* ========================================================================= */

UIF_EXTERN
@interface UINibDecodedObject : NSObject

@property (nonatomic, readonly, copy) NSString *nibClassName;
@property (nonatomic, readonly, copy) NSArray *nibFallbackClassNames;
@property (nonatomic, readonly) uint32_t nibObjectIndex;
@property (nonatomic, readonly, copy) NSDictionary *attributes;
@property (nonatomic, readonly, copy) NSArray *inlinedValues;

- (nullable id)objectForKey:(NSString *)key;

@end

UIF_EXTERN
@interface UINibDecoder : NSCoder

@property (nonatomic, readonly) uint32_t formatVersion;
@property (nonatomic, readonly) uint32_t coderVersion;
@property (nonatomic, readonly) uint32_t objectCount;
@property (nonatomic, readonly) uint32_t classCount;
@property (nonatomic, readonly) uint32_t keyCount;
@property (nonatomic, readonly) uint32_t valueCount;
@property (nonatomic, readonly) BOOL hasLNETrailer;
@property (nonatomic, assign, nullable) id delegate;

+ (BOOL)isNibArchiveData:(NSData *)data;
+ (nullable instancetype)unarchiveObjectWithFile:(NSString *)path;
+ (nullable instancetype)unarchiveObjectWithData:(NSData *)data;

- (nullable instancetype)initForReadingWithData:(NSData *)data;
- (nullable instancetype)initWithContentsOfFile:(NSString *)path;

- (nullable id)decodeRootObject;
- (nullable id)decodeObjectAtIndex:(uint32_t)objectIndex;
- (nullable NSString *)classNameForObjectAtIndex:(uint32_t)objectIndex;
- (void)replaceObject:(id)object withObject:(id)newObject;
- (void)finishDecoding;

/* Register custom class mapping override (className -> Class) */
- (void)setClass:(nullable Class)cls forClassName:(NSString *)codedName;
- (nullable Class)classForClassName:(NSString *)codedName;

@end

/* ========================================================================= */
/* NSParagraphStyle / NSMutableParagraphStyle                                */
/* ========================================================================= */

UIF_EXTERN
@interface NSParagraphStyle : NSObject <NSCopying, NSMutableCopying, NSCoding>

@property (nonatomic, readonly) CGFloat lineSpacing;
@property (nonatomic, readonly) CGFloat paragraphSpacing;
@property (nonatomic, readonly) NSTextAlignment alignment;
@property (nonatomic, readonly) CGFloat headIndent;
@property (nonatomic, readonly) CGFloat tailIndent;
@property (nonatomic, readonly) CGFloat firstLineHeadIndent;
@property (nonatomic, readonly) CGFloat minimumLineHeight;
@property (nonatomic, readonly) CGFloat maximumLineHeight;
@property (nonatomic, readonly) NSLineBreakMode lineBreakMode;
@property (nonatomic, readonly) NSWritingDirection baseWritingDirection;
@property (nonatomic, readonly) CGFloat lineHeightMultiple;
@property (nonatomic, readonly) CGFloat paragraphSpacingBefore;
@property (nonatomic, readonly) float hyphenationFactor;
@property (nonatomic, readonly) CGFloat defaultTabInterval;
@property (nonatomic, readonly, copy) NSArray *tabStops;

+ (NSParagraphStyle *)defaultParagraphStyle;
+ (NSWritingDirection)defaultWritingDirectionForLanguage:(nullable NSString *)languageName;

@end

UIF_EXTERN
@interface NSMutableParagraphStyle : NSParagraphStyle

@property (nonatomic, assign) CGFloat lineSpacing;
@property (nonatomic, assign) CGFloat paragraphSpacing;
@property (nonatomic, assign) NSTextAlignment alignment;
@property (nonatomic, assign) CGFloat headIndent;
@property (nonatomic, assign) CGFloat tailIndent;
@property (nonatomic, assign) CGFloat firstLineHeadIndent;
@property (nonatomic, assign) CGFloat minimumLineHeight;
@property (nonatomic, assign) CGFloat maximumLineHeight;
@property (nonatomic, assign) NSLineBreakMode lineBreakMode;
@property (nonatomic, assign) NSWritingDirection baseWritingDirection;
@property (nonatomic, assign) CGFloat lineHeightMultiple;
@property (nonatomic, assign) CGFloat paragraphSpacingBefore;
@property (nonatomic, assign) float hyphenationFactor;
@property (nonatomic, assign) CGFloat defaultTabInterval;
@property (nonatomic, copy) NSArray *tabStops;

- (void)setParagraphStyle:(NSParagraphStyle *)obj;

@end

/* ========================================================================= */
/* NSTextStorage, NSTextContainer, NSLayoutManager                           */
/* ========================================================================= */

@class NSLayoutManager, NSTextContainer, NSTextStorage;

@protocol NSTextStorageDelegate <NSObject>
@optional
- (void)textStorage:(NSTextStorage *)textStorage
  willProcessEditing:(NSTextStorageEditActions)editedMask
               range:(NSRange)editedRange
      changeInLength:(NSInteger)delta;
- (void)textStorage:(NSTextStorage *)textStorage
   didProcessEditing:(NSTextStorageEditActions)editedMask
               range:(NSRange)editedRange
      changeInLength:(NSInteger)delta;
@end

UIF_EXTERN
@interface NSTextStorage : NSMutableAttributedString

@property (nonatomic, readonly, copy) NSArray *layoutManagers;
@property (nonatomic, readonly) NSTextStorageEditActions editedMask;
@property (nonatomic, readonly) NSRange editedRange;
@property (nonatomic, readonly) NSInteger changeInLength;
@property (nonatomic, weak, nullable) id<NSTextStorageDelegate> delegate;

- (void)addLayoutManager:(NSLayoutManager *)aLayoutManager;
- (void)removeLayoutManager:(NSLayoutManager *)aLayoutManager;

- (void)edited:(NSTextStorageEditActions)editedMask
         range:(NSRange)editedRange
changeInLength:(NSInteger)delta;
- (void)processEditing;
- (void)invalidateAttributesInRange:(NSRange)range;

@end

typedef NS_ENUM(NSUInteger, NSLineSweepDirection) {
    NSLineSweepLeft = 0,
    NSLineSweepRight = 1,
    NSLineSweepDown = 2,
    NSLineSweepUp = 3
};

typedef NS_ENUM(NSUInteger, NSLineMovementDirection) {
    NSLineDoesntMove = 0,
    NSLineMovesLeft = 1,
    NSLineMovesRight = 2,
    NSLineMovesDown = 3,
    NSLineMovesUp = 4
};

UIF_EXTERN
@interface NSTextContainer : NSObject <NSCoding, NSSecureCoding>

@property (nonatomic, weak, nullable) NSLayoutManager *layoutManager;
@property (nonatomic, weak, nullable) id textView;
@property (nonatomic, assign) NSSize size;
@property (nonatomic, assign) NSSize containerSize;
@property (nonatomic, assign) CGFloat lineFragmentPadding;
@property (nonatomic, assign) NSUInteger maximumNumberOfLines;
@property (nonatomic, assign) NSLineBreakMode lineBreakMode;
@property (nonatomic, copy) NSArray *exclusionPaths;
@property (nonatomic, assign) BOOL widthTracksTextView;
@property (nonatomic, assign) BOOL heightTracksTextView;
@property (nonatomic, readonly, getter=isSimpleRectangularTextContainer)
    BOOL simpleRectangularTextContainer;

- (instancetype)initWithSize:(NSSize)size;
- (instancetype)initWithContainerSize:(NSSize)aContainerSize;
- (void)replaceLayoutManager:(NSLayoutManager *)newLayoutManager;
- (BOOL)containsPoint:(NSPoint)point;
- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                                  atIndex:(NSUInteger)characterIndex
                         writingDirection:(NSWritingDirection)baseWritingDirection
                            remainingRect:(nullable NSRectPointer)remainingRect;
- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposed
                           sweepDirection:(NSLineSweepDirection)sweep
                        movementDirection:(NSLineMovementDirection)movement
                            remainingRect:(nullable NSRectPointer)remaining;

@end

UIF_EXTERN
@interface NSLayoutManager : NSObject

@property (nonatomic, weak, nullable) NSTextStorage *textStorage;
@property (nonatomic, readonly, copy) NSArray *textContainers;
@property (nonatomic, readonly) NSUInteger numberOfGlyphs;
@property (nonatomic, assign) CGFloat defaultLineHeight;
@property (nonatomic, assign) CGFloat defaultGlyphAdvance;

- (void)addTextContainer:(NSTextContainer *)container;
- (void)insertTextContainer:(NSTextContainer *)container atIndex:(NSUInteger)index;
- (void)removeTextContainerAtIndex:(NSUInteger)index;

- (void)textStorage:(NSTextStorage *)str
             edited:(NSTextStorageEditActions)editedMask
              range:(NSRange)newCharRange
     changeInLength:(NSInteger)delta
   invalidatedRange:(NSRange)invalidatedCharRange;

- (void)ensureLayoutForTextContainer:(NSTextContainer *)container;
- (void)invalidateLayoutForCharacterRange:(NSRange)charRange
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange;

- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange
                  actualCharacterRange:(nullable NSRangePointer)actualCharRange;
- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange
                      actualGlyphRange:(nullable NSRangePointer)actualGlyphRange;
- (NSRange)glyphRangeForTextContainer:(NSTextContainer *)container;

- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex
                           effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (NSPoint)locationForGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSRect)usedRectForTextContainer:(NSTextContainer *)container;
- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                            effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;

@end

NS_ASSUME_NONNULL_END

#import "NSTextKit2.h"

#endif /* EDEN_UIFOUNDATION_H */
