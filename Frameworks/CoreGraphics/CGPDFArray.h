/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CGPDFARRAY_H_
#define CGPDFARRAY_H_

#import <CoreGraphics/CGPDFObject.h>

typedef struct O2PDFArray *CGPDFArrayRef;
typedef struct O2PDFDictionary *CGPDFDictionaryRef;
typedef struct O2PDFString *CGPDFStringRef;
typedef struct O2PDFStream *CGPDFStreamRef;

COREGRAPHICS_EXPORT size_t CGPDFArrayGetCount(CGPDFArrayRef array);
COREGRAPHICS_EXPORT bool CGPDFArrayGetObject(CGPDFArrayRef array, size_t index, CGPDFObjectRef *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetNull(CGPDFArrayRef array, size_t index);
COREGRAPHICS_EXPORT bool CGPDFArrayGetBoolean(CGPDFArrayRef array, size_t index, CGPDFBoolean *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetInteger(CGPDFArrayRef array, size_t index, CGPDFInteger *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetNumber(CGPDFArrayRef array, size_t index, CGPDFReal *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetName(CGPDFArrayRef array, size_t index, const char **value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetString(CGPDFArrayRef array, size_t index, CGPDFStringRef *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetArray(CGPDFArrayRef array, size_t index, CGPDFArrayRef *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetDictionary(CGPDFArrayRef array, size_t index, CGPDFDictionaryRef *value);
COREGRAPHICS_EXPORT bool CGPDFArrayGetStream(CGPDFArrayRef array, size_t index, CGPDFStreamRef *value);

typedef bool (^CGPDFArrayApplierBlock)(size_t index, CGPDFObjectRef value, void *info);
COREGRAPHICS_EXPORT void CGPDFArrayApplyBlock(CGPDFArrayRef array, CGPDFArrayApplierBlock block, void *info);

#endif /* CGPDFARRAY_H_ */
