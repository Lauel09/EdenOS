// SPDX-License-Identifier: MPL-2.0
//
// PDFActionGoTo.h — GoTo destination PDF action
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFAction.h>

@class PDFDestination;

NS_ASSUME_NONNULL_BEGIN

PDFKIT_EXPORT
@interface PDFActionGoTo : PDFAction <NSCopying>

- (instancetype)initWithDestination:(PDFDestination *)destination NS_DESIGNATED_INITIALIZER;

@property (nonatomic, strong) PDFDestination *destination;

@end

NS_ASSUME_NONNULL_END
