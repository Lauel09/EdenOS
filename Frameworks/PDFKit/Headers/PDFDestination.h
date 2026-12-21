// SPDX-License-Identifier: MPL-2.0
//
// PDFDestination.h — Target page & coordinate destination in a PDF document
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>

@class PDFPage;

NS_ASSUME_NONNULL_BEGIN

PDFKIT_EXTERN const CGFloat kPDFDestinationUnspecifiedValue;

PDFKIT_EXPORT
@interface PDFDestination : NSObject <NSCopying>

- (instancetype)initWithPage:(PDFPage *)page atPoint:(PDFPoint)point NS_DESIGNATED_INITIALIZER;

@property (nonatomic, weak, readonly, nullable) PDFPage *page;
@property (nonatomic, readonly) PDFPoint point;
@property (nonatomic) CGFloat zoom;

- (NSComparisonResult)compare:(PDFDestination *)destination;

@end

NS_ASSUME_NONNULL_END
