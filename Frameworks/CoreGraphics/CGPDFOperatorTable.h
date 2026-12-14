/* SPDX-License-Identifier: MPL-2.0 */
/* CGPDFOperatorTable: operator-name -> callback table for CGPDFScanner. */

#ifndef CORE_GRAPHICS_PDF_OPERATOR_TABLE_H
#define CORE_GRAPHICS_PDF_OPERATOR_TABLE_H

#include <CoreGraphics/CoreGraphicsExport.h>

typedef struct CGPDFScanner *CGPDFScannerRef;
typedef struct CGPDFOperatorTable *CGPDFOperatorTableRef;

typedef void (*CGPDFOperatorCallback)(CGPDFScannerRef scanner, void *info);

COREGRAPHICS_EXPORT CGPDFOperatorTableRef CGPDFOperatorTableCreate(void);
COREGRAPHICS_EXPORT CGPDFOperatorTableRef CGPDFOperatorTableRetain(CGPDFOperatorTableRef table);
COREGRAPHICS_EXPORT void CGPDFOperatorTableRelease(CGPDFOperatorTableRef table);
COREGRAPHICS_EXPORT void CGPDFOperatorTableSetCallback(CGPDFOperatorTableRef table,
    const char *name, CGPDFOperatorCallback callback);

#endif
