/* SPDX-License-Identifier: MPL-2.0 */
/* CGPDFContentStream: a PDF content stream (and its resources) for CGPDFScanner. */

#ifndef CORE_GRAPHICS_PDF_CONTENT_STREAM_H
#define CORE_GRAPHICS_PDF_CONTENT_STREAM_H

#include <CoreGraphics/CGPDFPage.h>
#include <CoreGraphics/CGPDFStream.h>
#include <CoreGraphics/CGPDFDictionary.h>
#include <CoreGraphics/CGPDFObject.h>
#include <CoreFoundation/CFArray.h>

typedef struct CGPDFContentStream *CGPDFContentStreamRef;

COREGRAPHICS_EXPORT CGPDFContentStreamRef CGPDFContentStreamCreateWithPage(CGPDFPageRef page);
COREGRAPHICS_EXPORT CGPDFContentStreamRef CGPDFContentStreamCreateWithStream(CGPDFStreamRef stream,
    CGPDFDictionaryRef streamResources, CGPDFContentStreamRef parent);
COREGRAPHICS_EXPORT CGPDFContentStreamRef CGPDFContentStreamRetain(CGPDFContentStreamRef cs);
COREGRAPHICS_EXPORT void CGPDFContentStreamRelease(CGPDFContentStreamRef cs);
COREGRAPHICS_EXPORT CFArrayRef CGPDFContentStreamGetStreams(CGPDFContentStreamRef cs);
COREGRAPHICS_EXPORT CGPDFObjectRef CGPDFContentStreamGetResource(CGPDFContentStreamRef cs,
    const char *category, const char *name);

#endif
