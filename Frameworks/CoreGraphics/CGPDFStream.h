/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CGPDFSTREAM_H_
#define CGPDFSTREAM_H_

#import <CoreGraphics/CGPDFObject.h>
#import <CoreFoundation/CFData.h>

typedef struct O2PDFArray *CGPDFArrayRef;
typedef struct O2PDFDictionary *CGPDFDictionaryRef;
typedef struct O2PDFString *CGPDFStringRef;
typedef struct O2PDFStream *CGPDFStreamRef;

typedef enum {
    CGPDFDataFormatRaw,
    CGPDFDataFormatJPEGEncoded,
    CGPDFDataFormatJPEG2000,
} CGPDFDataFormat;

COREGRAPHICS_EXPORT CGPDFDictionaryRef CGPDFStreamGetDictionary(CGPDFStreamRef stream);
COREGRAPHICS_EXPORT CFDataRef CGPDFStreamCopyData(CGPDFStreamRef stream, CGPDFDataFormat *format);

#endif /* CGPDFSTREAM_H_ */
