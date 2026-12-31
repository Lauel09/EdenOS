/* SPDX-License-Identifier: MPL-2.0 */
/*
 * UIFoundation.h -- UIFoundation framework implementation.
 *
 * Public API and ABI surface for UIFoundation.framework:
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
#import <CoreGraphics/CoreGraphics.h>
#include "nibarchive.h"

typedef unsigned int NSGlyph;
typedef NS_ENUM(NSUInteger, NSGlyphInscription) {
    NSGlyphInscribeBase = 0,
    NSGlyphInscribeBelow = 1,
    NSGlyphInscribeAbove = 2,
    NSGlyphInscribeOverstrike = 3,
    NSGlyphInscribeOverBelow = 4
};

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

#ifndef EDEN_TARGET_ABI_USES_IOS_VALUES
#if defined(__arm64__) || defined(__aarch64__)
#define EDEN_TARGET_ABI_USES_IOS_VALUES 1
#else
#define EDEN_TARGET_ABI_USES_IOS_VALUES 0
#endif
#endif
#define EDEN_NSTEXT_ALIGNMENT_DEFINED 1
typedef NS_ENUM(NSInteger, NSTextAlignment) {
    NSTextAlignmentLeft      = 0,
#if EDEN_TARGET_ABI_USES_IOS_VALUES
    NSTextAlignmentCenter    = 1,
    NSTextAlignmentRight     = 2,
#else
    NSTextAlignmentRight     = 1,
    NSTextAlignmentCenter    = 2,
#endif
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

typedef NS_OPTIONS(NSUInteger, NSLineBreakStrategy) {
    NSLineBreakStrategyNone = 0,
    NSLineBreakStrategyPushOut = (1UL << 0),
    NSLineBreakStrategyHangulWordPriority = (1UL << 1),
    NSLineBreakStrategyStandard = 0xFFFF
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

@class NSTextTab;

/* ========================================================================= */
/* NSParagraphStyle / NSMutableParagraphStyle                                */
/* ========================================================================= */

UIF_EXTERN
@interface NSParagraphStyle : NSObject <NSCopying, NSMutableCopying, NSSecureCoding, NSCoding>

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
@property (nonatomic, readonly, copy) NSArray *textBlocks;
@property (nonatomic, readonly, copy) NSArray *textLists;
@property (nonatomic, readonly) NSInteger headerLevel;
@property (nonatomic, readonly) float tighteningFactorForTruncation;
@property (nonatomic, readonly) BOOL allowsDefaultTighteningForTruncation;
@property (nonatomic, readonly) BOOL usesDefaultHyphenation;
@property (nonatomic, readonly) NSLineBreakStrategy lineBreakStrategy;

+ (NSParagraphStyle *)defaultParagraphStyle;
+ (NSWritingDirection)defaultWritingDirectionForLanguage:(nullable NSString *)languageName;
+ (BOOL)supportsSecureCoding;

@end

UIF_EXTERN
@interface NSParagraphStyle (NSParagraphStylePrivate)
@property (nonatomic, readonly) BOOL allowsHangingPunctuation;
@property (nonatomic, readonly) BOOL usesOpticalAlignment;
@property (nonatomic, readonly) NSInteger horizontalAlignment;
@property (nonatomic, readonly, getter=isFullyJustified) BOOL fullyJustified;
@property (nonatomic, readonly) NSLineBreakMode secondaryLineBreakMode;
@property (nonatomic, readonly) BOOL spansAllLines;
@property (nonatomic, readonly) NSInteger baselineIntervalType;
@property (nonatomic, readonly) CGFloat baselineInterval;
@property (nonatomic, readonly) NSInteger compositionLanguage;
@property (nonatomic, readonly) NSUInteger lineBoundsOptions;
@property (nonatomic, readonly) BOOL alignmentFollowsWritingDirection;
- (NSUInteger)_lineBoundsOptions;
- (BOOL)_alignmentFollowsWritingDirection;
@end

UIF_EXTERN
@interface NSParagraphStyle (_NSParagraphStyleMarkdownSettings)
@property (nonatomic, readonly) NSArray *presentationIntents;
- (NSArray *)_presentationIntents;
@property (nonatomic, readonly) NSInteger listIntentOrdinal;
- (NSInteger)_listIntentOrdinal;
- (NSString *)codeBlockIntentLanguageHint;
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
@property (nonatomic, copy) NSArray *textBlocks;
@property (nonatomic, copy) NSArray *textLists;
@property (nonatomic, assign) NSInteger headerLevel;
@property (nonatomic, assign) float tighteningFactorForTruncation;
@property (nonatomic, assign) BOOL allowsDefaultTighteningForTruncation;
@property (nonatomic, assign) BOOL usesDefaultHyphenation;
@property (nonatomic, assign) NSLineBreakStrategy lineBreakStrategy;

- (void)addTabStop:(NSTextTab *)anObject;
- (void)removeTabStop:(NSTextTab *)anObject;
- (void)setParagraphStyle:(NSParagraphStyle *)obj;

@end

UIF_EXTERN
@interface NSMutableParagraphStyle (NSMutableParagraphStylePrivate)
@property (nonatomic, assign) BOOL allowsHangingPunctuation;
@property (nonatomic, assign) BOOL usesOpticalAlignment;
@property (nonatomic, assign) NSInteger horizontalAlignment;
@property (nonatomic, assign, getter=isFullyJustified) BOOL fullyJustified;
@property (nonatomic, assign) NSLineBreakMode secondaryLineBreakMode;
@property (nonatomic, assign) BOOL spansAllLines;
@property (nonatomic, assign) NSInteger baselineIntervalType;
@property (nonatomic, assign) CGFloat baselineInterval;
@property (nonatomic, assign) NSInteger compositionLanguage;
- (void)_setLineBoundsOptions:(NSUInteger)options;
@end

UIF_EXTERN
@interface NSMutableParagraphStyle (_NSMutableParagraphStyleMarkdownSettings)
@property (nonatomic, assign) NSArray *presentationIntents;
- (void)_setPresentationIntents:(NSArray *)value;
@property (nonatomic, assign) NSInteger listIntentOrdinal;
- (void)_setListIntentOrdinal:(NSInteger)value;
- (void)setCodeBlockIntentLanguageHint:(NSString *)value;
@end

/* ========================================================================= */
/* NSTextStorage, NSTextContainer, NSLayoutManager                           */
/* ========================================================================= */

@class NSLayoutManager, NSTextContainer, NSTextStorage, NSTextTab, NSTextLayoutManager;

#ifndef EDEN_NSTEXT_LAYOUT_ORIENTATION_DEFINED
#define EDEN_NSTEXT_LAYOUT_ORIENTATION_DEFINED 1
typedef NS_ENUM(NSInteger, NSTextLayoutOrientation) {
    NSTextLayoutOrientationHorizontal = 0,
    NSTextLayoutOrientationVertical = 1
};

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
#endif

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
@interface NSTextStorage : NSMutableAttributedString <NSCoding, NSSecureCoding>

@property (nonatomic, readonly, copy) NSArray *layoutManagers;
@property (nonatomic, readonly) NSTextStorageEditActions editedMask;
@property (nonatomic, readonly) NSRange editedRange;
@property (nonatomic, readonly) NSInteger changeInLength;
@property (nonatomic, assign, nullable) id<NSTextStorageDelegate> delegate;

+ (BOOL)supportsSecureCoding;
- (Class)classForCoder;

- (void)addLayoutManager:(NSLayoutManager *)aLayoutManager;
- (void)removeLayoutManager:(NSLayoutManager *)aLayoutManager;

- (void)edited:(NSTextStorageEditActions)editedMask
         range:(NSRange)editedRange
changeInLength:(NSInteger)delta;
- (void)processEditing;
- (NSRange)invalidatedRange;
- (void)invalidateAttributesInRange:(NSRange)range;
- (void)coordinateReading:(void (^)(NSTextStorage *storage))block;
- (void)coordinateEditing:(void (^)(NSTextStorage *storage))block;
- (void)fontSetChanged;

@end

UIF_EXTERN
@interface NSTextStorage (NSTextStoragePrivate)
@property (nonatomic, readonly) BOOL fixesAttributesLazily;
@property (nonatomic, readonly) BOOL ensuresFixingAttributes;
@property (nonatomic, readonly) BOOL ensuresFixingFontAttributes;
@property (nonatomic, readonly) BOOL _isEditing;
@property (nonatomic, readonly) BOOL _forceFixAttributes;
@property (nonatomic, readonly) BOOL _attributeFixingInProgress;
@property (nonatomic, readonly) BOOL _shouldSetOriginalFontAttribute;
@property (nonatomic, readonly) BOOL _usesSimpleTextEffects;
@property (nonatomic, readonly) BOOL _isSwiftAttributedString;
@property (nonatomic, weak, nullable) id textStorageObserver;
@property (nonatomic, weak, nullable) id textStorageController;
- (void)setEditedMask:(NSTextStorageEditActions)editedMask;
- (void)setDelegate:(nullable id<NSTextStorageDelegate>)delegate;
- (void)setEnsuresFixingAttributes:(BOOL)value;
- (void)setEnsuresFixingFontAttributes:(BOOL)value;
- (void)_setForceFixAttributes:(BOOL)value;
- (void)_setAttributeFixingInProgress:(BOOL)value;
- (void)_setShouldSetOriginalFontAttribute:(BOOL)value;
- (void)_setUsesSimpleTextEffects:(BOOL)value;
- (void)set_isSwiftAttributedString:(BOOL)value;
- (void)setTextStorageObserver:(nullable id)observer;
- (void)setTextStorageController:(nullable id)controller;
- (BOOL)_shouldFixFontAttributes;
- (void)_fixAttributesInRange:(NSRange)range;
- (void)fixAttributesInRange:(NSRange)range;
- (void)fixFontAttributeInRange:(NSRange)range;
- (void)fixGlyphInfoAttributeInRange:(NSRange)range;
- (void)ensureAttributesAreFixedInRange:(NSRange)range;
- (NSRange)_rangeByEstimatingAttributeFixingForRange:(NSRange)range;
- (NSAttributedString *)_nsAttributedStringFromRange:(NSRange)range;
- (void)_notifyEdited:(NSTextStorageEditActions)editedMask
                range:(NSRange)range
       changeInLength:(NSInteger)delta
    invalidatedRange:(NSRange)invalidatedRange;
- (nullable id)_editingTracker;
- (void)beginEditTrackingForContextRange:(NSRange)range;
- (NSRange)endEditTracking;
@end

UIF_EXTERN
@interface NSTextContainer : NSObject <NSSecureCoding>

@property (nonatomic, readonly, weak, nullable) NSTextLayoutManager *textLayoutManager;
@property (nonatomic, assign) NSSize size;
@property (nonatomic, assign) NSLineBreakMode lineBreakMode;
@property (nonatomic, assign) CGFloat lineFragmentPadding;
@property (nonatomic, assign) NSUInteger maximumNumberOfLines;
@property (nonatomic, readonly, getter=isSimpleRectangularTextContainer) BOOL simpleRectangularTextContainer;
@property (nonatomic, assign) BOOL widthTracksTextView;
@property (nonatomic, assign) BOOL heightTracksTextView;

- (instancetype)initWithSize:(NSSize)size;
- (instancetype)initWithCoder:(NSCoder *)coder;
- (CGRect)lineFragmentRectForProposedRect:(CGRect)proposedRect
                                  atIndex:(NSUInteger)characterIndex
                         writingDirection:(NSWritingDirection)baseWritingDirection
                            remainingRect:(nullable CGRect *)remainingRect;

@property (nonatomic, assign, nullable) NSLayoutManager *layoutManager;
- (void)replaceLayoutManager:(NSLayoutManager *)newLayoutManager;
@property (nonatomic, copy, nullable) NSArray *exclusionPaths;
@property (nonatomic, assign, nullable) id textView;

- (instancetype)initWithContainerSize:(NSSize)aContainerSize;
@property NSSize containerSize;
- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                           sweepDirection:(NSLineSweepDirection)sweepDirection
                        movementDirection:(NSLineMovementDirection)movementDirection
                            remainingRect:(nullable NSRectPointer)remainingRect;
- (BOOL)containsPoint:(NSPoint)point;
@property (nonatomic, readonly) NSTextLayoutOrientation layoutOrientation;

@end

UIF_EXTERN
@interface NSTextContainer (NSTextContainerPrivate)
@property (nonatomic, readonly) NSParagraphStyle *defaultParagraphStyle;
@property (nonatomic, readonly) NSDictionary *attributesForExtraLineFragment;
- (void)setAttributesForExtraLineFragment:(nullable NSDictionary *)attributes;
@property (nonatomic, readonly) NSDictionary *selectedTextAttributes;
@property (nonatomic, readonly) NSDictionary *linkTextAttributes;
- (nullable NSDictionary *)markedTextAttributesAtCharacterIndex:(NSUInteger)characterIndex
                                                 effectiveRange:(nullable NSRangePointer)effectiveRange;
- (id)renderingColorForDocumentColor:(id)documentColor;
- (NSPoint)textContainerOrigin;
- (NSInteger)_textLength;
@property (nonatomic, assign) CGFloat minimumLineFragmentWidth;
- (void)setLayoutOrientation:(NSTextLayoutOrientation)orientation;
- (void)setTextLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager;
- (void)setExclusionPaths:(nullable NSArray *)exclusionPaths temporarily:(BOOL)temporarily;
- (nullable id)textViewportLayoutController;
- (BOOL)_hasLayoutManager:(nullable NSLayoutManager *)layoutManager;
- (void)_resizeAccordingToTextView:(nullable id)textView;
- (BOOL)_containerObservesTextViewFrameChanges;
- (void)_setContainerObservesTextViewFrameChanges:(BOOL)observes;
- (void)_containerTextViewFrameChanged:(nullable NSNotification *)notification;
- (BOOL)_textViewAllowsMigratingToLayoutManager;
- (NSDictionary *)textHighlightRenderingAttributesForAttributes:(NSDictionary *)attributes;
- (void)_invalidateTextContainerOrigin;
@end

UIF_EXTERN
@interface NSGlyphGenerator : NSObject
+ (nullable instancetype)defaultGlyphGenerator;
+ (nullable instancetype)sharedGlyphGenerator;
@end

UIF_EXTERN
@interface NSTypesetter : NSObject
+ (nullable instancetype)sharedTypesetter;
+ (nullable instancetype)sharedSystemTypesetterForBehavior:(NSInteger)behavior;
@end

UIF_EXTERN
@interface NSLayoutManager : NSObject

@property (nonatomic, assign, nullable) NSTextStorage *textStorage;
@property (nonatomic, assign, nullable) id delegate;
@property (nonatomic, readonly, copy) NSArray *textContainers;
@property (nonatomic, readonly) NSUInteger numberOfGlyphs;
@property (nonatomic, assign) CGFloat defaultLineHeight;
@property (nonatomic, assign) CGFloat defaultGlyphAdvance;
@property (nonatomic, assign) BOOL allowsNonContiguousLayout;
@property (nonatomic, readonly) BOOL hasNonContiguousLayout;
@property (nonatomic, assign) BOOL backgroundLayoutEnabled;
@property (nonatomic, assign) BOOL usesFontLeading;
@property (nonatomic, assign) BOOL usesDefaultHyphenation;
@property (nonatomic, assign) float hyphenationFactor;
@property (nonatomic, assign) NSInteger typesetterBehavior;
@property (nonatomic, assign) BOOL showsInvisibleCharacters;
@property (nonatomic, assign) BOOL showsControlCharacters;
@property (nonatomic, assign) BOOL synchronizesAlignmentToDirection;
@property (nonatomic, assign) NSInteger defaultAttachmentScaling;
@property (nonatomic, assign) BOOL limitsLayoutForSuspiciousContents;
@property (nonatomic, readonly) BOOL usesScreenFonts;

+ (BOOL)supportsSecureCoding;

- (nullable instancetype)initWithCoder:(NSCoder *)coder;
- (void)encodeWithCoder:(NSCoder *)coder;
- (NSAttributedString *)attributedString;
- (NSUInteger)layoutOptions;
- (nullable NSGlyphGenerator *)glyphGenerator;
- (void)setGlyphGenerator:(nullable NSGlyphGenerator *)generator;
- (nullable NSTypesetter *)typesetter;
- (void)setTypesetter:(nullable NSTypesetter *)typesetter;
- (void)awakeFromNib;

- (void)setUsesScreenFonts:(BOOL)flag;
- (void)addTextContainer:(NSTextContainer *)container;
- (void)insertTextContainer:(NSTextContainer *)container atIndex:(NSUInteger)index;
- (void)removeTextContainerAtIndex:(NSUInteger)index;
- (void)replaceTextStorage:(NSTextStorage *)newStorage;
- (void)textContainerChangedGeometry:(NSTextContainer *)container;
- (void)textContainerChangedTextView:(NSTextContainer *)container;
- (void)textContainerChangedTextView:(NSTextContainer *)container fromTextView:(id)textView;

- (void)textStorage:(NSTextStorage *)str
             edited:(NSTextStorageEditActions)editedMask
              range:(NSRange)newCharRange
     changeInLength:(NSInteger)delta
   invalidatedRange:(NSRange)invalidatedCharRange;
- (void)processEditingForTextStorage:(NSTextStorage *)str
                              edited:(NSTextStorageEditActions)editedMask
                               range:(NSRange)newCharRange
                      changeInLength:(NSInteger)delta
                    invalidatedRange:(NSRange)invalidatedCharRange;

- (void)insertGlyph:(NSGlyph)glyph atGlyphIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)characterIndex;
- (void)insertGlyphs:(const NSGlyph *)glyphs length:(NSUInteger)length
forStartingGlyphAtIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)characterIndex;
- (void)replaceGlyphAtIndex:(NSUInteger)glyphIndex withGlyph:(NSGlyph)glyph;
- (void)deleteGlyphsInRange:(NSRange)glyphRange;
- (void)setCharacterIndex:(NSUInteger)characterIndex forGlyphAtIndex:(NSUInteger)glyphIndex;
- (void)setNotShownAttribute:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex;
- (void)setDrawsOutsideLineFragment:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex;
- (void)setAttachmentSize:(NSSize)attachmentSize forGlyphRange:(NSRange)glyphRange;
- (void)setEllipsisGlyphAttribute:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex;
- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValid;
- (BOOL)isValidGlyphIndex:(NSUInteger)glyphIndex;
- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex;
- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValid;
- (NSUInteger)getGlyphs:(NSGlyph *)glyphs range:(NSRange)glyphRange;
- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
              characterIndexes:(nullable NSUInteger *)characterIndexes
            glyphInscriptions:(nullable NSGlyphInscription *)inscriptions
                  elasticBits:(nullable BOOL *)elasticBits;
- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
              characterIndexes:(nullable NSUInteger *)characterIndexes
            glyphInscriptions:(nullable NSGlyphInscription *)inscriptions
                  elasticBits:(nullable BOOL *)elasticBits bidiLevels:(nullable unsigned char *)bidiLevels;
- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphs
                    properties:(nullable NSInteger *)props characterIndexes:(nullable NSUInteger *)characterIndexes
                    bidiLevels:(nullable unsigned char *)bidiLevels;
- (void)setGlyphs:(const NSGlyph *)glyphs properties:(const NSInteger *)props
 characterIndexes:(const NSUInteger *)characterIndexes font:(id)font forGlyphRange:(NSRange)glyphRange;
- (NSInteger)intAttribute:(NSInteger)attribute forGlyphAtIndex:(NSUInteger)glyphIndex;
- (void)setIntAttribute:(NSInteger)attribute value:(NSInteger)value forGlyphAtIndex:(NSUInteger)glyphIndex;
- (unsigned char)propertyForGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSUInteger)characterIndexForGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSUInteger)glyphIndexForCharacterAtIndex:(NSUInteger)characterIndex;
- (BOOL)notShownAttributeForGlyphAtIndex:(NSUInteger)glyphIndex;
- (BOOL)drawsOutsideLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSSize)attachmentSizeForGlyphAtIndex:(NSUInteger)glyphIndex;

- (void)ensureGlyphsForCharacterRange:(NSRange)charRange;
- (void)ensureGlyphsForGlyphRange:(NSRange)glyphRange;
- (void)ensureLayoutForCharacterRange:(NSRange)charRange;
- (void)ensureLayoutForGlyphRange:(NSRange)glyphRange;
- (void)ensureLayoutForTextContainer:(NSTextContainer *)container;
- (void)ensureLayoutForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container;

- (void)invalidateGlyphsForCharacterRange:(NSRange)charRange
                          changeInLength:(NSInteger)delta
                    actualCharacterRange:(nullable NSRangePointer)actualCharRange;
- (void)invalidateLayoutForCharacterRange:(NSRange)charRange
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange;
- (void)invalidateLayoutForCharacterRange:(NSRange)charRange isSoft:(BOOL)isSoft
                     actualCharacterRange:(nullable NSRangePointer)actualCharRange;
- (void)invalidateDisplayForGlyphRange:(NSRange)glyphRange;
- (void)invalidateDisplayForCharacterRange:(NSRange)charRange;
- (void)invalidateGlyphsOnLayoutInvalidationForGlyphRange:(NSRange)glyphRange;

- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange
                  actualCharacterRange:(nullable NSRangePointer)actualCharRange;
- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange
                      actualGlyphRange:(nullable NSRangePointer)actualGlyphRange;
- (NSRange)glyphRangeForTextContainer:(NSTextContainer *)container;
- (NSRange)glyphRangeForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container;
- (NSRange)glyphRangeForBoundingRectWithoutAdditionalLayout:(NSRect)bounds inTextContainer:(NSTextContainer *)container;
- (NSRange)rangeOfNominallySpacedGlyphsContainingIndex:(NSUInteger)glyphIndex;
- (NSUInteger)firstUnlaidGlyphIndex;
- (NSUInteger)firstUnlaidCharacterIndex;
- (void)getFirstUnlaidCharacterIndex:(nullable NSUInteger *)charIndex glyphIndex:(nullable NSUInteger *)glyphIndex;

- (void)setTextContainer:(NSTextContainer *)container forGlyphRange:(NSRange)glyphRange;
- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect;
- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect baselineOffset:(CGFloat)baselineOffset;
- (void)setLocation:(NSPoint)location forStartOfGlyphRange:(NSRange)glyphRange;
- (void)setLocation:(NSPoint)location forStartOfGlyphRange:(NSRange)glyphRange coalesceRuns:(BOOL)coalesceRuns;
- (void)setLocations:(NSPoint *)locations startingGlyphIndexes:(NSUInteger *)glyphIndexes count:(NSUInteger)count forGlyphRange:(NSRange)glyphRange;
- (void)setExtraLineFragmentRect:(NSRect)fragmentRect usedRect:(NSRect)usedRect textContainer:(NSTextContainer *)container;
- (NSRect)extraLineFragmentRect;
- (NSRect)extraLineFragmentUsedRect;
- (nullable NSTextContainer *)extraLineFragmentTextContainer;

- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex
                           effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex
                           effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                  withoutAdditionalLayout:(BOOL)flag;
- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                          withoutAdditionalLayout:(BOOL)flag;
- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex
                               effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                                  allowLayout:(BOOL)flag;
- (NSPoint)locationForGlyphAtIndex:(NSUInteger)glyphIndex;
- (NSRect)usedRectForTextContainer:(NSTextContainer *)container;
- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                            effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex
                                            effectiveRange:(nullable NSRangePointer)effectiveGlyphRange
                                   withoutAdditionalLayout:(BOOL)flag;
- (NSRect)boundingRectForGlyphRange:(NSRange)glyphRange inTextContainer:(NSTextContainer *)container;
- (NSRect *)rectArrayForGlyphRange:(NSRange)glyphRange withinSelectedGlyphRange:(NSRange)selectedGlyphRange inTextContainer:(NSTextContainer *)container rectCount:(NSUInteger *)rectCount;
- (NSRect *)rectArrayForCharacterRange:(NSRange)charRange withinSelectedCharacterRange:(NSRange)selectedCharRange inTextContainer:(NSTextContainer *)container rectCount:(NSUInteger *)rectCount;
- (void)enumerateLineFragmentsForGlyphRange:(NSRange)glyphRange usingBlock:(void (^)(NSRect rect, NSRect usedRect, NSTextContainer * _Nullable container, NSRange glyphRange, BOOL *stop))block;
- (void)enumerateEnclosingRectsForGlyphRange:(NSRange)glyphRange withinSelectedGlyphRange:(NSRange)selectedGlyphRange inTextContainer:(NSTextContainer *)container usingBlock:(void (^)(NSRect rect, BOOL *stop))block;
- (void)enumerateEnclosingRectsForCharacterRange:(NSRange)charRange withinSelectedCharacterRange:(NSRange)selectedCharRange inTextContainer:(NSTextContainer *)container usingBlock:(void (^)(NSRect rect, BOOL *stop))block;
- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container;
- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceThroughGlyph:(nullable CGFloat *)fraction;
- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container;
- (NSUInteger)characterIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceBetweenInsertionPoints:(nullable CGFloat *)fraction;
- (NSRange)truncatedGlyphRangeInLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex;

- (void)setLayoutRect:(NSRect)rect forTextBlock:(id)block glyphRange:(NSRange)glyphRange;
- (void)setBoundsRect:(NSRect)rect forTextBlock:(id)block glyphRange:(NSRange)glyphRange;
- (NSRect)layoutRectForTextBlock:(id)block glyphRange:(NSRange)glyphRange;
- (NSRect)boundsRectForTextBlock:(id)block glyphRange:(NSRange)glyphRange;
- (NSRect)layoutRectForTextBlock:(id)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;
- (NSRect)boundsRectForTextBlock:(id)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;

- (nullable NSDictionary *)temporaryAttributesAtCharacterIndex:(NSUInteger)charIndex effectiveRange:(nullable NSRangePointer)effectiveCharRange;
- (void)setTemporaryAttributes:(NSDictionary *)attrs forCharacterRange:(NSRange)charRange;
- (void)addTemporaryAttributes:(NSDictionary *)attrs forCharacterRange:(NSRange)charRange;
- (void)addTemporaryAttribute:(NSString *)attrName value:(id)value forCharacterRange:(NSRange)charRange;
- (void)removeTemporaryAttribute:(NSString *)attrName forCharacterRange:(NSRange)charRange;
- (nullable id)temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location effectiveRange:(nullable NSRangePointer)range;
- (nullable id)temporaryAttribute:(NSString *)attrName atCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit;
- (nullable NSDictionary *)temporaryAttributesAtCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit;

- (void)showPackedGlyphs:(char *)glyphs length:(NSUInteger)length glyphRange:(NSRange)glyphRange atPoint:(NSPoint)point font:(id)font color:(id)color printingAdjustment:(NSSize)printingAdjustment;
- (void)drawBackgroundForGlyphRange:(NSRange)glyphRange atPoint:(NSPoint)origin;
- (void)drawGlyphsForGlyphRange:(NSRange)glyphRange atPoint:(NSPoint)origin;
- (void)drawUnderlineForGlyphRange:(NSRange)glyphRange underlineType:(NSInteger)underlineVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;
- (void)underlineGlyphRange:(NSRange)glyphRange underlineType:(NSInteger)underlineVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;
- (void)drawStrikethroughForGlyphRange:(NSRange)glyphRange strikethroughType:(NSInteger)strikethroughVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;
- (void)strikethroughGlyphRange:(NSRange)glyphRange strikethroughType:(NSInteger)strikethroughVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;
- (void)fillBackgroundRectArray:(const NSRect *)rectArray count:(NSUInteger)rectCount forCharacterRange:(NSRange)charRange color:(id)color;
- (void)showAttachmentCell:(id)cell inRect:(NSRect)rect characterIndex:(NSUInteger)characterIndex;
- (void)showAttachment:(id)attachment inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterIndex:(NSUInteger)characterIndex fast:(BOOL)fast;
- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)count font:(id)font textMatrix:(CGAffineTransform)textMatrix attributes:(NSDictionary *)attributes inContext:(CGContextRef)context;
- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)count font:(id)font matrix:(CGAffineTransform)matrix attributes:(NSDictionary *)attributes inContext:(CGContextRef)context;

- (CGFloat)defaultLineHeightForFont:(id)font;
- (CGFloat)defaultBaselineOffsetForFont:(id)font;
- (id)substituteFontForFont:(id)font;
- (nullable id)firstTextView;
- (nullable id)textViewForBeginningOfSelection;
- (BOOL)layoutManagerOwnsFirstResponderInWindow:(id)window;
- (NSArray *)rulerMarkersForTextView:(id)textView paragraphStyle:(NSParagraphStyle *)style ruler:(id)ruler;
- (nullable id)rulerAccessoryViewForTextView:(id)textView paragraphStyle:(NSParagraphStyle *)style ruler:(id)ruler enabled:(BOOL)isEnabled;
- (BOOL)backgroundColorProvidesOpaqueSurface;
- (void)coordinateAccess:(void (^)(void))block;
- (void)drawSpellingUnderlineForGlyphRange:(NSRange)glyphRange spellingState:(NSInteger)spellingState inGlyphRange:(NSRange)inGlyphRange lineFragmentRect:(NSRect)lineFragmentRect lineFragmentGlyphRange:(NSRange)lineFragmentGlyphRange containerOrigin:(NSPoint)containerOrigin;

/* Internal TextKit support selectors */
- (BOOL)allowsOriginalFontMetricsOverride;
- (void)setAllowsOriginalFontMetricsOverride:(BOOL)flag;
- (NSInteger)applicationFrameworkContext;
- (void)setApplicationFrameworkContext:(NSInteger)context;
- (id)styleEffectConfiguration;
- (void)setStyleEffectConfiguration:(id)obj;
- (id)paragraphArbitrator;
- (void)setParagraphArbitrator:(id)obj;
- (id)didCompleteLayoutObserverBlock;
- (void)setDidCompleteLayoutObserverBlock:(id)block;
- (BOOL)drawsOutsideLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex;
- (void)_clearTemporaryAttributes;
- (double)_hyphenationFactor;
- (void)_setHyphenationFactor:(double)factor;

@end

NS_ASSUME_NONNULL_END

#import "NSTextKit2.h"
#import "NSTextSupport.h"

#endif /* EDEN_UIFOUNDATION_H */
