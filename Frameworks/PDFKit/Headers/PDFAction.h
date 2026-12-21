// SPDX-License-Identifier: MPL-2.0
//
// PDFAction.h — Base class for PDF actions
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>

NS_ASSUME_NONNULL_BEGIN

PDFKIT_EXPORT
@interface PDFAction : NSObject <NSCopying>

@property (nonatomic, readonly) NSString *type;

@end

NS_ASSUME_NONNULL_END
