/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_UIFOUNDATION_NSTEXT_SUPPORT_H
#define EDEN_UIFOUNDATION_NSTEXT_SUPPORT_H

#import "UIFoundation.h"
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSException.h>

NS_ASSUME_NONNULL_BEGIN

@class NSColor;


typedef NSUInteger NSTextTabType;
enum {
    NSLeftTabStopType = 0,
    NSRightTabStopType,
    NSCenterTabStopType,
    NSDecimalTabStopType
};

UIF_EXTERN NSString *const NSTabColumnTerminatorsAttributeName;

typedef NS_ENUM(NSUInteger, NSCharacterCollection) {
    NSIdentityMappingCharacterCollection = 0,
    NSAdobeCNS1CharacterCollection = 1,
    NSAdobeGB1CharacterCollection = 2,
    NSAdobeJapan1CharacterCollection = 3,
    NSAdobeJapan2CharacterCollection = 4,
    NSAdobeKorea1CharacterCollection = 5,
};

UIF_EXTERN
@interface NSTextTab : NSObject <NSCoding, NSSecureCoding, NSCopying>

@property (readonly) NSTextAlignment alignment;
@property (readonly, copy) NSDictionary *options;
@property (readonly) NSTextTabType tabStopType;
@property (readonly) CGFloat location;

+ (NSCharacterSet *)columnTerminatorsForLocale:(nullable NSLocale *)aLocale;
- (instancetype)initWithTextAlignment:(NSTextAlignment)alignment
                             location:(CGFloat)location
                              options:(nullable NSDictionary *)options;
- (instancetype)initWithType:(NSTextTabType)type location:(CGFloat)location;

@end

UIF_EXTERN
@interface NSGlyphInfo : NSObject <NSCoding, NSSecureCoding, NSCopying>

@property (readonly) CGGlyph glyphID;
@property (readonly, copy, nullable) NSString *baseString;
@property (readonly, copy, nullable) NSString *glyphName;
@property (readonly) NSUInteger characterIdentifier;
@property (readonly) NSCharacterCollection characterCollection;

+ (nullable NSGlyphInfo *)glyphInfoWithCharacterIdentifier:(NSUInteger)identifier
                                                 collection:(NSCharacterCollection)collection
                                                 baseString:(nullable NSString *)baseString;
+ (nullable NSGlyphInfo *)glyphInfoWithCGGlyph:(CGGlyph)glyph
                                       forFont:(nullable id)font
                                    baseString:(nullable NSString *)baseString;
+ (nullable NSGlyphInfo *)glyphInfoWithGlyph:(NSGlyph)glyph
                                     forFont:(nullable id)font
                                  baseString:(nullable NSString *)baseString;
+ (nullable NSGlyphInfo *)glyphInfoWithGlyphName:(nullable NSString *)glyphName
                                         forFont:(nullable id)font
                                      baseString:(nullable NSString *)baseString;

@end

UIF_EXTERN NSString *const NSTextAlternativesSelectedAlternativeStringNotification;

UIF_EXTERN
@interface NSTextAlternatives : NSObject <NSCoding, NSSecureCoding, NSCopying>

@property (readonly, copy) NSString *primaryString;
@property (readonly, copy) NSArray<NSString *> *alternativeStrings;
@property (readonly, copy, nullable) NSString *identifier;
@property (readonly) BOOL isLowConfidence;
@property (readonly, copy) NSString *originalText;
@property (readonly, copy) NSArray<NSString *> *alternatives;
@property (readonly) NSUInteger numberOfAlternatives;

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings;
- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                          isLowConfidence:(BOOL)isLowConfidence;
- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                           identifier:(nullable NSString *)identifier;
- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                           identifier:(nullable NSString *)identifier
                      isLowConfidence:(BOOL)isLowConfidence;
- (instancetype)initWithOriginalText:(NSString *)originalText
                        alternatives:(NSArray<NSString *> *)alternatives;
- (instancetype)initWithOriginalText:(NSString *)originalText
                        alternatives:(NSArray<NSString *> *)alternatives
                          identifier:(nullable NSString *)identifier;
- (nullable NSString *)alternativeAtIndex:(NSUInteger)index;
- (void)noteSelectedAlternativeString:(NSString *)alternativeString;
- (void)setIsLowConfidence:(BOOL)isLowConfidence;

@end

UIF_EXTERN
@interface NSStringDrawingContext : NSObject <NSCopying>

@property (nonatomic) CGFloat minimumScaleFactor;
@property (nonatomic, readonly) CGFloat actualScaleFactor;
@property (nonatomic) NSUInteger maximumNumberOfLines;
@property (nonatomic, readonly) NSUInteger numberOfLineFragments;
@property (nonatomic) BOOL wantsNumberOfLineFragments;
@property (nonatomic) BOOL wrapsForTruncationMode;
@property (nonatomic) BOOL wantsBaselineOffset;
@property (nonatomic) BOOL wantsScaledBaselineOffset;
@property (nonatomic) BOOL wantsScaledLineHeight;
@property (nonatomic) BOOL wantsMultilineDeviceMetrics;
@property (nonatomic, readonly) BOOL drawsDebugBaselines;
@property (nonatomic, readonly) BOOL cachesLayout;
@property (nonatomic) BOOL usesSimpleTextEffects;
@property (nonatomic, readonly) CGRect totalBounds;
@property (nonatomic, readonly) CGFloat baselineOffset;
@property (nonatomic, readonly) CGFloat scaledBaselineOffset;
@property (nonatomic, readonly) CGFloat scaledLineHeight;
@property (nonatomic, readonly) CGFloat firstBaselineOffset;
@property (nonatomic, readonly) CGRect multilineDeviceMetricsRect;
@property (nonatomic, readonly) BOOL hasTruncatedRanges;
@property (nonatomic, readonly) NSWritingDirection fallbackBaseWritingDirection;
@property (nonatomic, readonly, strong, nullable) id layout;
@property (nonatomic, readonly, strong, nullable) id cuiCatalog;
@property (nonatomic, readonly, strong, nullable) id cuiStyleEffects;
@property (nonatomic, readonly, strong, nullable) id activeRenderers;
@property (nonatomic, readonly, strong, nullable) id linkTextAttributesProvider;
@property (nonatomic, readonly) NSInteger applicationFrameworkContext;

- (void)setActualScaleFactor:(CGFloat)value;
- (void)setNumberOfLineFragments:(NSUInteger)value;
- (void)setTotalBounds:(CGRect)value;
- (void)setDrawsDebugBaselines:(BOOL)value;
- (void)setCachesLayout:(BOOL)value;
- (void)setBaselineOffset:(CGFloat)value;
- (void)setScaledBaselineOffset:(CGFloat)value;
- (void)setScaledLineHeight:(CGFloat)value;
- (void)setFirstBaselineOffset:(CGFloat)value;
- (void)setMultilineDeviceMetricsRect:(CGRect)value;
- (void)setHasTruncatedRanges:(BOOL)value;
- (void)setFallbackBaseWritingDirection:(NSWritingDirection)value;
- (void)setLayout:(nullable id)value;
- (void)setCuiCatalog:(nullable id)value;
- (void)setCuiStyleEffects:(nullable id)value;
- (void)setActiveRenderers:(nullable id)value;
- (void)setLinkTextAttributesProvider:(nullable id)value;
- (void)setApplicationFrameworkContext:(NSInteger)value;

@end

typedef NSUInteger NSTextListOptions;
enum {
    NSTextListPrependEnclosingMarker = 0x01
};

UIF_EXTERN
@interface NSTextList : NSObject <NSCoding, NSSecureCoding, NSCopying>

@property (readonly, copy) NSString *markerFormat;
@property (readonly) NSTextListOptions listOptions;
@property (readonly, getter=isOrdered) BOOL ordered;
@property (nonatomic) NSInteger startingItemNumber;
@property (nonatomic, strong, nullable) id markerTextAttachment;

+ (BOOL)includesTextListMarkers;
- (instancetype)initWithMarkerFormat:(NSString *)format
                             options:(NSTextListOptions)options;
- (instancetype)initWithMarkerFormat:(NSString *)format
                             options:(NSTextListOptions)options
                  startingItemNumber:(NSInteger)startingItemNumber;
- (NSTextListOptions)options;
- (NSString *)markerForItemNumber:(NSInteger)itemNumber;

@end

UIF_EXTERN
@interface NSShadow : NSObject <NSCopying, NSSecureCoding, NSCoding>

@property (nonatomic) NSSize shadowOffset;
@property (nonatomic) CGFloat shadowBlurRadius;
@property (nonatomic, strong, nullable) NSColor *shadowColor;

+ (instancetype)shadow;
+ (nullable NSColor *)defaultShadowColor;
- (instancetype)initWithShadow:(nullable NSShadow *)shadow;
- (void)set;
- (void)applyToGraphicsContext:(nullable id)graphicsContext;

@end


enum {
    NSAttachmentCharacter = 0xFFFC
};

typedef NS_ENUM(NSUInteger, NSTextBlockVerticalAlignment) {
    NSTextBlockTopAlignment = 0,
    NSTextBlockMiddleAlignment = 1,
    NSTextBlockBottomAlignment = 2,
    NSTextBlockBaselineAlignment = 3
};

typedef NS_ENUM(NSUInteger, NSTextBlockValueType) {
    NSTextBlockAbsoluteValueType = 0,
    NSTextBlockPercentageValueType = 1
};

typedef NS_ENUM(NSUInteger, NSTextBlockDimension) {
    NSTextBlockWidth = 0,
    NSTextBlockMinimumWidth = 1,
    NSTextBlockMaximumWidth = 2,
    NSTextBlockHeight = 4,
    NSTextBlockMinimumHeight = 5,
    NSTextBlockMaximumHeight = 6
};

typedef NS_ENUM(NSInteger, NSTextBlockLayer) {
    NSTextBlockPadding = -1,
    NSTextBlockBorder = 0,
    NSTextBlockMargin = 1
};

typedef NS_ENUM(NSUInteger, NSTextTableLayoutAlgorithm) {
    NSTextTableAutomaticLayoutAlgorithm = 0,
    NSTextTableFixedLayoutAlgorithm = 1
};

@class NSFileWrapper, NSTextContainer, NSTextTable, NSTextLayoutManager, NSTextView, NSTextAttachmentViewProvider;

UIF_EXTERN
@interface NSTextAttachment : NSObject <NSCoding, NSSecureCoding>

@property (nullable, copy) NSData *contents;
@property (nullable, copy) NSString *fileType;
@property (nullable, strong) NSFileWrapper *fileWrapper;
@property (nullable, strong) id image;
@property (nullable, strong) id attachmentCell;
@property (nullable, strong) id contentView;
@property (assign) NSRect bounds;
@property (assign) NSRect drawingBounds;
@property (assign) CGFloat lineLayoutPadding;
@property (assign) NSInteger embeddingType;
@property (assign) NSInteger standaloneAlignment;
@property (assign) BOOL allowsTextAttachmentView;
@property (assign) BOOL allowsEditingContents;
@property (assign) BOOL ignoresOrientation;
@property (nullable, strong) id accessibilityLabel;
@property (nullable, strong) id adaptiveImageGlyph;

+ (BOOL)supportsSecureCoding;
+ (nullable Class)textAttachmentClassForFileType:(NSString *)fileType;
+ (nullable Class)textAttachmentViewProviderClassForFileType:(NSString *)fileType;
+ (void)registerTextAttachmentClass:(Class)aClass forFileType:(NSString *)fileType;
+ (void)registerTextAttachmentViewProviderClass:(Class)aClass forFileType:(NSString *)fileType;
- (instancetype)initWithData:(nullable NSData *)contentData ofType:(nullable NSString *)uti;
- (instancetype)initWithFileWrapper:(nullable NSFileWrapper *)fileWrapper;
- (BOOL)usesTextAttachmentView;
- (nullable Class)textAttachmentViewProviderClass;
- (nullable id)fileWrapper;
- (void)setFileWrapper:(nullable NSFileWrapper *)fileWrapper;
- (nullable id)attachmentCell;
- (void)setAttachmentCell:(nullable id)cell;
- (nullable id)imageForBounds:(NSRect)imageBounds textContainer:(nullable NSTextContainer *)textContainer characterIndex:(NSUInteger)charIndex;
- (NSRect)attachmentBoundsForTextContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)lineFrag glyphPosition:(NSPoint)position characterIndex:(NSUInteger)charIndex;
- (nullable NSTextAttachmentViewProvider *)viewProviderForParentView:(nullable id)parentView characterIndex:(NSUInteger)charIndex layoutManager:(nullable id)layoutManager;
- (void)detachView:(id)view fromParentView:(id)parentView;
- (void)setAllocatesTextContainer:(BOOL)value;
- (BOOL)_allocatesTextContainer;

@end

UIF_EXTERN
@interface NSTextAttachmentViewProvider : NSObject

@property (nullable, weak) NSTextAttachment *textAttachment;
@property (nullable, weak) NSTextLayoutManager *textLayoutManager;
@property (nullable, weak) id layoutManager;
@property (nullable, strong) id location;
@property (nullable, strong) NSTextView *view;
@property (assign) BOOL tracksTextAttachmentViewBounds;
@property (assign) NSUInteger characterIndex;

+ (BOOL)acceptsViewProviderForContext:(CGContextRef)context;
- (instancetype)initWithTextAttachment:(nullable NSTextAttachment *)textAttachment parentView:(nullable id)parentView textLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager location:(nullable id)location;
- (instancetype)initWithTextAttachment:(nullable NSTextAttachment *)textAttachment parentView:(nullable id)parentView characterIndex:(NSUInteger)characterIndex layoutManager:(nullable id)layoutManager;
- (void)loadView;
- (void)removeView;
- (NSRect)attachmentBoundsForAttributes:(nullable NSDictionary *)attributes location:(nullable id)location textContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedLineFragment position:(NSPoint)position;
- (nullable id)previewImageForBounds:(NSRect)bounds attributes:(nullable NSDictionary *)attributes location:(nullable id)location textContainer:(nullable NSTextContainer *)textContainer;
- (NSRect)attachmentBoundsForTextContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)lineFragment glyphPosition:(NSPoint)position characterIndex:(NSUInteger)characterIndex;

@end

UIF_EXTERN
@interface NSTextBlock : NSObject <NSCoding, NSSecureCoding, NSCopying>

+ (BOOL)supportsSecureCoding;
- (nullable id)backgroundColor;
- (void)setBackgroundColor:(nullable id)color;
- (nullable id)borderColorForEdge:(NSRectEdge)edge;
- (void)setBorderColor:(nullable id)color;
- (void)setBorderColor:(nullable id)color forEdge:(NSRectEdge)edge;
- (NSTextBlockVerticalAlignment)verticalAlignment;
- (void)setVerticalAlignment:(NSTextBlockVerticalAlignment)alignment;
- (CGFloat)contentWidth;
- (NSTextBlockValueType)contentWidthValueType;
- (void)setContentWidth:(CGFloat)width type:(NSTextBlockValueType)type;
- (CGFloat)valueForDimension:(NSTextBlockDimension)dimension;
- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension;
- (void)setValue:(CGFloat)value type:(NSTextBlockValueType)type forDimension:(NSTextBlockDimension)dimension;
- (CGFloat)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;
- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;
- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer;
- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;
- (NSRect)rectForLayoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (void)drawBackgroundWithFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager;
- (void)_setValue:(CGFloat)value type:(NSTextBlockValueType)type forParameter:(NSInteger)parameter;
- (CGFloat)_valueForParameter:(NSInteger)parameter;
- (BOOL)_valueTypeForParameter:(NSInteger)parameter;
- (void)_takeValuesFromTextBlock:(NSTextBlock *)block;
- (nullable NSString *)_attributeDescription;

@end

UIF_EXTERN
@interface NSTextTable : NSTextBlock

@property (assign) NSUInteger numberOfColumns;
@property (assign) BOOL collapsesBorders;
@property (assign) BOOL hidesEmptyCells;
@property (assign) NSTextTableLayoutAlgorithm layoutAlgorithm;

+ (BOOL)supportsSecureCoding;
- (NSInteger)_tableFlags;
- (void)_setTableFlags:(NSInteger)flags;
- (NSRect)rectForBlock:(id)block layoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (NSRect)boundsRectForBlock:(id)block contentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (void)drawBackgroundForBlock:(id)block withFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager;

@end

UIF_EXTERN
@interface NSTextTableBlock : NSTextBlock

+ (BOOL)supportsSecureCoding;
- (instancetype)initWithTable:(nullable NSTextTable *)table startingRow:(NSInteger)startingRow rowSpan:(NSInteger)rowSpan startingColumn:(NSInteger)startingColumn columnSpan:(NSInteger)columnSpan;
- (nullable NSTextTable *)table;
- (NSInteger)startingRow;
- (NSInteger)rowSpan;
- (NSInteger)startingColumn;
- (NSInteger)columnSpan;
- (void)_setRowSpan:(NSInteger)span;
- (void)_setColumnSpan:(NSInteger)span;
- (NSRect)rectForLayoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range;
- (void)drawBackgroundWithFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager;

@end

NS_ASSUME_NONNULL_END

#endif
