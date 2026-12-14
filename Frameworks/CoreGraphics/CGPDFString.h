/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CGPDFSTRING_H_
#define CGPDFSTRING_H_

#import <CoreGraphics/CGPDFObject.h>
#import <CoreFoundation/CFDate.h>

typedef struct O2PDFArray *CGPDFArrayRef;
typedef struct O2PDFDictionary *CGPDFDictionaryRef;
typedef struct O2PDFString *CGPDFStringRef;
typedef struct O2PDFStream *CGPDFStreamRef;

COREGRAPHICS_EXPORT size_t CGPDFStringGetLength(CGPDFStringRef string);
COREGRAPHICS_EXPORT const unsigned char *CGPDFStringGetBytePtr(CGPDFStringRef string);
COREGRAPHICS_EXPORT CFStringRef CGPDFStringCopyTextString(CGPDFStringRef string);
COREGRAPHICS_EXPORT CFDateRef CGPDFStringCopyDate(CGPDFStringRef string);

#endif /* CGPDFSTRING_H_ */
