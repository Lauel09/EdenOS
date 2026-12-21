// SPDX-License-Identifier: MPL-2.0
//
// PDFActionURL.h — URI/URL PDF action
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFAction.h>

NS_ASSUME_NONNULL_BEGIN

PDFKIT_EXPORT
@interface PDFActionURL : PDFAction <NSCopying>

- (instancetype)initWithURL:(NSURL *)url NS_DESIGNATED_INITIALIZER;

@property (nonatomic, copy, nullable) NSURL *URL;

@end

NS_ASSUME_NONNULL_END
