/* SPDX-License-Identifier: MPL-2.0 */
/* CGPDFScanner: tokenizes a PDF content stream and dispatches operators. */

#ifndef CORE_GRAPHICS_PDF_SCANNER_H
#define CORE_GRAPHICS_PDF_SCANNER_H

#include <CoreGraphics/CoreGraphicsExport.h>
#include <CoreGraphics/CGPDFContentStream.h>
#include <CoreGraphics/CGPDFOperatorTable.h>
#include <CoreGraphics/CGPDFObject.h>
#include <CoreGraphics/CGPDFArray.h>
#include <CoreGraphics/CGPDFDictionary.h>
#include <CoreGraphics/CGPDFString.h>
#include <CoreGraphics/CGPDFStream.h>

typedef struct CGPDFScanner *CGPDFScannerRef;

COREGRAPHICS_EXPORT CGPDFScannerRef CGPDFScannerCreate(CGPDFContentStreamRef cs,
    CGPDFOperatorTableRef table, void *info);
COREGRAPHICS_EXPORT CGPDFScannerRef CGPDFScannerRetain(CGPDFScannerRef scanner);
COREGRAPHICS_EXPORT void CGPDFScannerRelease(CGPDFScannerRef scanner);
COREGRAPHICS_EXPORT bool CGPDFScannerScan(CGPDFScannerRef scanner);
COREGRAPHICS_EXPORT CGPDFContentStreamRef CGPDFScannerGetContentStream(CGPDFScannerRef scanner);
COREGRAPHICS_EXPORT bool CGPDFScannerPopObject(CGPDFScannerRef scanner, CGPDFObjectRef *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopBoolean(CGPDFScannerRef scanner, CGPDFBoolean *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopInteger(CGPDFScannerRef scanner, CGPDFInteger *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopNumber(CGPDFScannerRef scanner, CGPDFReal *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopName(CGPDFScannerRef scanner, const char **value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopString(CGPDFScannerRef scanner, CGPDFStringRef *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopArray(CGPDFScannerRef scanner, CGPDFArrayRef *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopDictionary(CGPDFScannerRef scanner, CGPDFDictionaryRef *value);
COREGRAPHICS_EXPORT bool CGPDFScannerPopStream(CGPDFScannerRef scanner, CGPDFStreamRef *value);
COREGRAPHICS_EXPORT void CGPDFScannerStop(CGPDFScannerRef scanner);

#endif
