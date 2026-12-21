// SPDX-License-Identifier: MPL-2.0
//
// PDFThumbnailView.h — Async page thumbnail sidebar for PDFView
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>

@class PDFView, PDFPage;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, PDFThumbnailLayoutMode) {
    PDFThumbnailLayoutModeVertical = 0,
    PDFThumbnailLayoutModeHorizontal = 1
};

PDFKIT_EXTERN NSString *const PDFThumbnailViewDocumentEditedNotification;

PDFKIT_EXPORT
@interface PDFThumbnailView : PDFKitPlatformView

@property (nonatomic, weak, nullable) PDFView *PDFView;
@property (nonatomic, copy, nullable) PDFKitPlatformColor *backgroundColor;
@property (nonatomic, readonly, nullable) NSArray<PDFPage *> *selectedPages;
@property (nonatomic) PDFSize thumbnailSize;
@property (nonatomic) NSUInteger maximumNumberOfColumns;
@property (nonatomic) BOOL allowsDragging;
@property (nonatomic) BOOL allowsMultipleSelection;
@property (nonatomic) PDFThumbnailLayoutMode layoutMode;

@end

NS_ASSUME_NONNULL_END
