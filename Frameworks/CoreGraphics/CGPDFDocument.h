/* Copyright(c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CoreGraphicsExport.h>
#import <CoreFoundation/CFBase.h>

typedef struct O2PDFDocument *CGPDFDocumentRef;

#import <CoreGraphics/CGPDFPage.h>
#import <CoreGraphics/CGPDFArray.h>
#import <CoreGraphics/CGDataProvider.h>

typedef uint32_t CGPDFAccessPermissions;
enum {
    kCGPDFAllowsLowQualityPrinting = (1 << 0),
    kCGPDFAllowsHighQualityPrinting = (1 << 1),
    kCGPDFAllowsDocumentChanges = (1 << 2),
    kCGPDFAllowsDocumentAssembly = (1 << 3),
    kCGPDFAllowsContentCopying = (1 << 4),
    kCGPDFAllowsContentAccessibility = (1 << 5),
    kCGPDFAllowsCommenting = (1 << 6),
    kCGPDFAllowsFormFieldEntry = (1 << 7)
};

COREGRAPHICS_EXPORT const CFStringRef kCGPDFOutlineTitle;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFOutlineChildren;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFOutlineDestination;
COREGRAPHICS_EXPORT const CFStringRef kCGPDFOutlineDestinationRect;

COREGRAPHICS_EXPORT CGPDFDocumentRef CGPDFDocumentRetain(CGPDFDocumentRef self);
COREGRAPHICS_EXPORT void CGPDFDocumentRelease(CGPDFDocumentRef self);

COREGRAPHICS_EXPORT CGPDFDocumentRef CGPDFDocumentCreateWithProvider(CGDataProviderRef provider);
COREGRAPHICS_EXPORT CGPDFDocumentRef CGPDFDocumentCreateWithURL(CFURLRef url);

COREGRAPHICS_EXPORT void CGPDFDocumentGetVersion(CGPDFDocumentRef document, int *majorVersion, int *minorVersion);
COREGRAPHICS_EXPORT bool CGPDFDocumentIsEncrypted(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT bool CGPDFDocumentUnlockWithPassword(CGPDFDocumentRef document, const char *password);
COREGRAPHICS_EXPORT bool CGPDFDocumentIsUnlocked(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT bool CGPDFDocumentAllowsPrinting(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT bool CGPDFDocumentAllowsCopying(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CGPDFDictionaryRef CGPDFDocumentGetCatalog(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CGPDFDictionaryRef CGPDFDocumentGetInfo(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CGPDFArrayRef CGPDFDocumentGetID(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CFDictionaryRef CGPDFDocumentGetOutline(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CGPDFAccessPermissions CGPDFDocumentGetAccessPermissions(CGPDFDocumentRef document);
COREGRAPHICS_EXPORT CGRect CGPDFDocumentGetMediaBox(CGPDFDocumentRef document, int pageNumber);
COREGRAPHICS_EXPORT CGRect CGPDFDocumentGetCropBox(CGPDFDocumentRef document, int pageNumber);
COREGRAPHICS_EXPORT CGRect CGPDFDocumentGetBleedBox(CGPDFDocumentRef document, int pageNumber);
COREGRAPHICS_EXPORT CGRect CGPDFDocumentGetTrimBox(CGPDFDocumentRef document, int pageNumber);
COREGRAPHICS_EXPORT CGRect CGPDFDocumentGetArtBox(CGPDFDocumentRef document, int pageNumber);
COREGRAPHICS_EXPORT int CGPDFDocumentGetRotationAngle(CGPDFDocumentRef document, int pageNumber);

COREGRAPHICS_EXPORT size_t CGPDFDocumentGetNumberOfPages(CGPDFDocumentRef self);
COREGRAPHICS_EXPORT CGPDFPageRef CGPDFDocumentGetPage(CGPDFDocumentRef self, size_t pageNumber);
COREGRAPHICS_EXPORT CFTypeID CGPDFDocumentGetTypeID(void);
