// SPDX-License-Identifier: MPL-2.0
//
// PDFiumBridge.h — Thread-safe PDFium library lifecycle & per-document bridge
// Copyright (C) 2026 EdenOS Contributors

#ifndef PDFIUM_BRIDGE_H
#define PDFIUM_BRIDGE_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <os/lock.h>
#import <dispatch/dispatch.h>

#include <pdfium/fpdfview.h>
#include <pdfium/fpdf_doc.h>
#include <pdfium/fpdf_text.h>
#include <pdfium/fpdf_annot.h>
#include <pdfium/fpdf_save.h>
#include <pdfium/fpdf_edit.h>
#include <pdfium/fpdf_ppo.h>
#include <pdfium/fpdf_transformpage.h>

NS_ASSUME_NONNULL_BEGIN

/* Process-wide refcounted FPDF_InitLibraryWithConfig / FPDF_DestroyLibrary */
void PDFiumLibraryRetain(void);
void PDFiumLibraryRelease(void);

/* UTF-16LE (FPDF_WCHAR / unsigned short) <-> NSString helpers */
NSString * _Nullable PDFiumStringFromUTF16LE(const unsigned short * _Nullable buf, unsigned long byteLength);
NSData *PDFiumUTF16LEDataFromString(NSString *string);

@interface PDFiumDocHandle : NSObject

@property (nonatomic, readonly, nullable) FPDF_DOCUMENT fpdfDocument;
@property (nonatomic, readonly, nullable) NSData *backingData;
@property (nonatomic, readonly) BOOL isEncrypted;
@property (nonatomic, readonly) BOOL isLocked;
@property (nonatomic, readonly) dispatch_queue_t renderQueue;

- (instancetype)initEmptyDocument;
- (nullable instancetype)initWithData:(NSData *)data;
- (BOOL)unlockWithPassword:(NSString *)password;

/* Serializes synchronous access to FPDF_DOCUMENT (PDFium is single-threaded per doc). */
- (void)performLocked:(void (NS_NOESCAPE ^)(FPDF_DOCUMENT _Nullable doc))block;

/* Lazy CoreGraphics CGPDFDocumentRef interop backed by the same NSData. */
- (nullable CGPDFDocumentRef)cgPDFDocument;

/* Serialize document back to NSData via FPDF_SaveAsCopy. */
- (nullable NSData *)saveToData;

/* Render full page or sub-rect tile via FPDF_RenderPageBitmapWithMatrix into premultiplied BGRA8888 CGImage.
 * topLeftSubRect is in top-left page display points; pass CGRectZero for full page. */
- (nullable CGImageRef)createRenderedImageForPageIndex:(int)pageIndex
                                                 scale:(CGFloat)scale
                                        topLeftSubRect:(CGRect)topLeftSubRect
                                       drawAnnotations:(BOOL)drawAnnotations
                                           opaquePaper:(BOOL)opaquePaper CF_RETURNS_RETAINED;

@end

NS_ASSUME_NONNULL_END

#endif /* PDFIUM_BRIDGE_H */
