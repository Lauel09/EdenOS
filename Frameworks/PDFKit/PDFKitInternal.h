// SPDX-License-Identifier: MPL-2.0
//
// PDFKitInternal.h — Private internal declarations for EdenOS PDFKit.framework
// Copyright (C) 2026 EdenOS Contributors

#ifndef PDFKIT_INTERNAL_H
#define PDFKIT_INTERNAL_H

#import <PDFKit/PDFKit.h>

@class PDFiumDocHandle;

NS_ASSUME_NONNULL_BEGIN

/* EdenOS Harmony appearance & semantic color helpers (no heavy backdrop blur). */
BOOL PDFKitIsDarkAppearance(NSView * _Nullable view);
NSColor *PDFKitHarmonyCanvasColor(BOOL dark);
NSColor *PDFKitHarmonySidebarColor(BOOL dark);
NSColor *PDFKitHarmonyAccentColor(BOOL dark);
NSColor *PDFKitHarmonySelectionFillColor(BOOL dark, BOOL active);
NSColor *PDFKitHarmonyHairlineColor(BOOL dark);
NSColor *PDFKitHarmonySecondaryLabelColor(BOOL dark);

@interface PDFDocument (PDFKitInternal)
@property (nonatomic, readonly, nullable) PDFiumDocHandle *pdfiumHandle;
- (nullable PDFAction *)_actionFromFPDFAction:(void *)fpdfAction;
- (nullable PDFDestination *)_destinationFromFPDFDest:(void *)fpdfDest;
- (void)_notifyPagesMutated;
@end

@interface PDFPage (PDFKitInternal)
- (instancetype)_initWithDocument:(PDFDocument *)document pageIndex:(NSUInteger)pageIndex;
@property (nonatomic, readwrite) NSUInteger _pageIndex;
@property (nonatomic, weak, readwrite, nullable) PDFDocument *_documentRef;
- (nullable CGImageRef)_createRenderedCGImageForBox:(PDFDisplayBox)box
                                              scale:(CGFloat)scale
                                          clipRect:(CGRect)pageSubRect
                                   drawAnnotations:(BOOL)drawAnnotations CF_RETURNS_RETAINED;
- (NSArray<NSValue *> *)_lineRectsForRange:(NSRange)range;
@end

@interface PDFSelection (PDFKitInternal)
- (void)_addRange:(NSRange)range onPage:(PDFPage *)page;
- (NSArray<NSValue *> *)_rangesForPage:(PDFPage *)page;
@end

@interface PDFOutline (PDFKitInternal)
- (instancetype)_initWithDocument:(PDFDocument *)document
                           parent:(nullable PDFOutline *)parent
                            label:(nullable NSString *)label
                           isOpen:(BOOL)isOpen;
@end

@interface PDFAnnotation (PDFKitInternal)
@property (nonatomic, readwrite) BOOL _isFromPDFium;
+ (NSString *)_normalizedTypeString:(NSString *)rawType;
@end

NS_ASSUME_NONNULL_END

#endif /* PDFKIT_INTERNAL_H */
