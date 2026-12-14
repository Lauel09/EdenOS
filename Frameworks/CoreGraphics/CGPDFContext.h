/* Copyright (c) 2009 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGContext.h>
#import <CoreGraphics/CGDataConsumer.h>
#import <CoreGraphics/CGPDFDictionary.h>

typedef struct O2PDFContext *CGPDFContextRef;

COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextMediaBox;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextCropBox;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextBleedBox;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextTrimBox;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextArtBox;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextTitle;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextAuthor;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextSubject;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextKeywords;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextCreator;

COREGRAPHICS_EXPORT CGContextRef CGPDFContextCreate(CGDataConsumerRef consumer, const CGRect *mediaBox, CFDictionaryRef auxiliaryInfo);
COREGRAPHICS_EXPORT CGContextRef CGPDFContextCreateWithURL(CFURLRef url, const CGRect *mediaBox, CFDictionaryRef auxiliaryInfo);

COREGRAPHICS_EXPORT void CGPDFContextClose(CGContextRef self);
COREGRAPHICS_EXPORT void CGPDFContextBeginPage(CGContextRef context, CFDictionaryRef pageInfo);
COREGRAPHICS_EXPORT void CGPDFContextEndPage(CGContextRef context);
COREGRAPHICS_EXPORT void CGPDFContextAddDocumentMetadata(CGContextRef context, CFDataRef metadata);
COREGRAPHICS_EXPORT void CGPDFContextSetOutline(CGContextRef context, CFDictionaryRef outline);
COREGRAPHICS_EXPORT void CGPDFContextSetIDTree(CGContextRef context, CGPDFDictionaryRef idTree);
COREGRAPHICS_EXPORT void CGPDFContextSetParentTree(CGContextRef context, CGPDFDictionaryRef parentTree);
COREGRAPHICS_EXPORT void CGPDFContextSetPageTagStructureTree(CGContextRef context, CFDictionaryRef pageTagStructureTree);

typedef enum {
    CGPDFTagTypeDocument = 100,
    CGPDFTagTypePart,
    CGPDFTagTypeArt,
    CGPDFTagTypeSection,
    CGPDFTagTypeDiv,
    CGPDFTagTypeBlockQuote,
    CGPDFTagTypeCaption,
    CGPDFTagTypeTOC,
    CGPDFTagTypeTOCI,
    CGPDFTagTypeIndex,
    CGPDFTagTypeNonStructure,
    CGPDFTagTypePrivate,
    CGPDFTagTypeParagraph = 200,
    CGPDFTagTypeHeader,
    CGPDFTagTypeHeader1,
    CGPDFTagTypeHeader2,
    CGPDFTagTypeHeader3,
    CGPDFTagTypeHeader4,
    CGPDFTagTypeHeader5,
    CGPDFTagTypeHeader6,
    CGPDFTagTypeList = 300,
    CGPDFTagTypeListItem,
    CGPDFTagTypeLabel,
    CGPDFTagTypeListBody,
    CGPDFTagTypeTable = 400,
    CGPDFTagTypeTableRow,
    CGPDFTagTypeTableHeaderCell,
    CGPDFTagTypeTableDataCell,
    CGPDFTagTypeTableHeader,
    CGPDFTagTypeTableBody,
    CGPDFTagTypeTableFooter,
    CGPDFTagTypeSpan = 500,
    CGPDFTagTypeQuote,
    CGPDFTagTypeNote,
    CGPDFTagTypeReference,
    CGPDFTagTypeBibliography,
    CGPDFTagTypeCode,
    CGPDFTagTypeLink,
    CGPDFTagTypeAnnotation,
    CGPDFTagTypeRuby = 600,
    CGPDFTagTypeRubyBaseText,
    CGPDFTagTypeRubyAnnotationText,
    CGPDFTagTypeRubyPunctuation,
    CGPDFTagTypeWarichu,
    CGPDFTagTypeWarichuText,
    CGPDFTagTypeWarichuPunctiation,
    CGPDFTagTypeFigure = 700,
    CGPDFTagTypeFormula,
    CGPDFTagTypeForm,
    CGPDFTagTypeObject = 800
} CGPDFTagType;

typedef CFStringRef CGPDFTagProperty;

COREGRAPHICS_EXPORT const CGPDFTagProperty kCGPDFTagPropertyActualText;
COREGRAPHICS_EXPORT const CGPDFTagProperty kCGPDFTagPropertyAlternativeText;
COREGRAPHICS_EXPORT const CGPDFTagProperty kCGPDFTagPropertyTitleText;
COREGRAPHICS_EXPORT const CGPDFTagProperty kCGPDFTagPropertyLanguageText;

COREGRAPHICS_EXPORT const char *CGPDFTagTypeGetName(CGPDFTagType tagType);
COREGRAPHICS_EXPORT void CGPDFContextBeginTag(CGContextRef context, CGPDFTagType tagType, CFDictionaryRef tagProperties);
COREGRAPHICS_EXPORT void CGPDFContextEndTag(CGContextRef context);

COREGRAPHICS_EXPORT void CGPDFContextSetURLForRect(CGContextRef context, CFURLRef url, CGRect rect);
COREGRAPHICS_EXPORT void CGPDFContextAddDestinationAtPoint(CGContextRef context, CFStringRef name, CGPoint point);
COREGRAPHICS_EXPORT void CGPDFContextSetDestinationForRect(CGContextRef context, CFStringRef name, CGRect rect);

COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextOwnerPassword;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextUserPassword;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextEncryptionKeyLength;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextAllowsPrinting;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextAllowsCopying;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFContextAccessPermissions;
