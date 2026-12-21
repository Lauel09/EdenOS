// SPDX-License-Identifier: MPL-2.0
//
// PDFPage.h — Individual PDF page backed by PDFium
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>

@class PDFDocument, PDFAnnotation, PDFSelection;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, PDFDisplayBox) {
    kPDFDisplayBoxMediaBox = 0,
    kPDFDisplayBoxCropBox = 1,
    kPDFDisplayBoxBleedBox = 2,
    kPDFDisplayBoxTrimBox = 3,
    kPDFDisplayBoxArtBox = 4
};

typedef NS_OPTIONS(NSInteger, PDFAreaOfInterest) {
    kPDFNoArea = 0,
    kPDFPageArea = (1UL << 0),
    kPDFTextArea = (1UL << 1),
    kPDFAnnotationArea = (1UL << 2),
    kPDFLinkArea = (1UL << 3),
    kPDFControlArea = (1UL << 4),
    kPDFTextFieldArea = (1UL << 5),
    kPDFIconArea = (1UL << 6),
    kPDFPopupArea = (1UL << 7),
    kPDFImageArea = (1UL << 8),
    kPDFAnyArea = NSIntegerMax
};

PDFKIT_EXPORT
@interface PDFPage : NSObject <NSCopying>

@property (nonatomic, weak, readonly, nullable) PDFDocument *document;
@property (nonatomic, readonly, nullable) CGPDFPageRef pageRef;
@property (nonatomic, readonly, nullable) NSString *label;
@property (nonatomic) NSInteger rotation;
@property (nonatomic, readonly) NSArray<PDFAnnotation *> *annotations;
@property (nonatomic) BOOL displaysAnnotations;
@property (nonatomic, readonly) NSUInteger numberOfCharacters;
@property (nonatomic, readonly, nullable) NSString *string;
@property (nonatomic, readonly, nullable) NSAttributedString *attributedString;
@property (nonatomic, readonly, nullable) NSData *dataRepresentation;

- (PDFRect)boundsForBox:(PDFDisplayBox)box;
- (void)setBounds:(PDFRect)bounds forBox:(PDFDisplayBox)box;
- (CGAffineTransform)transformForBox:(PDFDisplayBox)box;

- (void)drawWithBox:(PDFDisplayBox)box toContext:(CGContextRef)context;
- (PDFKitPlatformImage *)thumbnailOfSize:(PDFSize)size forBox:(PDFDisplayBox)box;

- (void)addAnnotation:(PDFAnnotation *)annotation;
- (void)removeAnnotation:(PDFAnnotation *)annotation;
- (nullable PDFAnnotation *)annotationAtPoint:(PDFPoint)point;

- (PDFRect)characterBoundsAtIndex:(NSInteger)index;
- (NSInteger)characterIndexAtPoint:(PDFPoint)point;

- (nullable PDFSelection *)selectionForRect:(PDFRect)rect;
- (nullable PDFSelection *)selectionForWordAtPoint:(PDFPoint)point;
- (nullable PDFSelection *)selectionForLineAtPoint:(PDFPoint)point;
- (nullable PDFSelection *)selectionFromPoint:(PDFPoint)startPoint toPoint:(PDFPoint)endPoint;
- (nullable PDFSelection *)selectionForRange:(NSRange)range;

@end

NS_ASSUME_NONNULL_END
