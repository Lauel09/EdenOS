// SPDX-License-Identifier: MPL-2.0
//
// PDFOutline.h — Document outline / bookmark tree node
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>

@class PDFDocument, PDFDestination, PDFAction;

NS_ASSUME_NONNULL_BEGIN

PDFKIT_EXPORT
@interface PDFOutline : NSObject

@property (nonatomic, weak, readonly, nullable) PDFDocument *document;
@property (nonatomic, weak, readonly, nullable) PDFOutline *parent;
@property (nonatomic, readonly) NSUInteger numberOfChildren;
@property (nonatomic, readonly) NSUInteger index;
@property (nonatomic, copy, nullable) NSString *label;
@property (nonatomic) BOOL isOpen;
@property (nonatomic, strong, nullable) PDFDestination *destination;
@property (nonatomic, strong, nullable) PDFAction *action;

- (nullable PDFOutline *)childAtIndex:(NSUInteger)index;
- (void)insertChild:(PDFOutline *)child atIndex:(NSUInteger)index;
- (void)removeFromParent;

@end

NS_ASSUME_NONNULL_END
