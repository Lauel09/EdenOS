// SPDX-License-Identifier: MPL-2.0
//
// PDFAnnotation.h — PDF page annotations (Link, Highlight, Text, Widget, etc.)
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>
#import <PDFKit/PDFPage.h>

@class PDFAction, PDFDestination;

NS_ASSUME_NONNULL_BEGIN

typedef NSString *PDFAnnotationSubtype NS_TYPED_ENUM;
typedef NSString *PDFAnnotationKey NS_TYPED_ENUM;

PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeText;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeLink;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeFreeText;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeLine;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeSquare;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeCircle;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeHighlight;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeUnderline;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeStrikeOut;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeInk;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeStamp;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypePopup;
PDFKIT_EXTERN PDFAnnotationSubtype const PDFAnnotationSubtypeWidget;

PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyColor;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyContents;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyFlags;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyDate;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyName;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyPage;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyRect;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeySubtype;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyAction;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyDestination;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyBorder;
PDFKIT_EXTERN PDFAnnotationKey const PDFAnnotationKeyQuadPoints;

PDFKIT_EXPORT
@interface PDFAnnotation : NSObject <NSCopying>

- (instancetype)initWithBounds:(PDFRect)bounds
                       forType:(PDFAnnotationSubtype)annotationType
                withProperties:(nullable NSDictionary *)properties NS_DESIGNATED_INITIALIZER;

@property (nonatomic, weak, nullable) PDFPage *page;
@property (nonatomic, copy, nullable) NSString *type;
@property (nonatomic) PDFRect bounds;
@property (nonatomic) BOOL shouldDisplay;
@property (nonatomic) BOOL shouldPrint;
@property (nonatomic, copy, nullable) NSDate *modificationDate;
@property (nonatomic, copy, nullable) NSString *userName;
@property (nonatomic, copy, nullable) NSString *contents;
@property (nonatomic, copy, nullable) PDFKitPlatformColor *color;
@property (nonatomic, strong, nullable) PDFAction *action;
@property (nonatomic, strong, nullable) PDFDestination *destination;
@property (nonatomic, copy, nullable) NSURL *URL;
@property (nonatomic, readonly) BOOL hasAppearanceStream;

- (void)drawWithBox:(PDFDisplayBox)box inContext:(CGContextRef)context;
- (BOOL)setValue:(id)value forAnnotationKey:(PDFAnnotationKey)key;
- (nullable id)valueForAnnotationKey:(PDFAnnotationKey)key;
- (void)removeValueForAnnotationKey:(PDFAnnotationKey)key;

@end

NS_ASSUME_NONNULL_END
