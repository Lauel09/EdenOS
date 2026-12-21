// SPDX-License-Identifier: MPL-2.0
//
// PDFSelection.h — Multi-page text selection in a PDF document
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>
#import <PDFKit/PDFPage.h>

@class PDFDocument;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, PDFSelectionGranularity) {
    PDFSelectionGranularityCharacter = 0,
    PDFSelectionGranularityWord = 1,
    PDFSelectionGranularityLine = 2
};

PDFKIT_EXPORT
@interface PDFSelection : NSObject <NSCopying>

- (instancetype)initWithDocument:(PDFDocument *)document NS_DESIGNATED_INITIALIZER;

@property (nonatomic, readonly) NSArray<PDFPage *> *pages;
@property (nonatomic, copy, nullable) PDFKitPlatformColor *color;
@property (nonatomic, readonly, nullable) NSString *string;
@property (nonatomic, readonly, nullable) NSAttributedString *attributedString;

- (PDFRect)boundsForPage:(PDFPage *)page;
- (NSUInteger)numberOfTextRangesOnPage:(PDFPage *)page;
- (NSRange)rangeAtIndex:(NSUInteger)index onPage:(PDFPage *)page;
- (NSArray<PDFSelection *> *)selectionsByLine;

- (void)addSelection:(PDFSelection *)selection;
- (void)addSelections:(NSArray<PDFSelection *> *)selections;
- (void)extendSelectionAtEnd:(NSInteger)succeed;
- (void)extendSelectionAtStart:(NSInteger)precede;
- (void)extendSelectionForLineBoundaries;

- (void)drawForPage:(PDFPage *)page active:(BOOL)active;
- (void)drawForPage:(PDFPage *)page withBox:(PDFDisplayBox)box active:(BOOL)active;

@end

NS_ASSUME_NONNULL_END
