/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__QUICKLOOK_QLGENERATOR__)
#define __QUICKLOOK_QLGENERATOR__

#include <CoreFoundation/CoreFoundation.h>
#include <QuickLook/QLBase.h>

#if !defined(CGFLOAT_DEFINED)
#if defined(__LP64__) && __LP64__
#define CGFLOAT_TYPE double
#define CGFLOAT_IS_DOUBLE 1
#else
#define CGFLOAT_TYPE float
#define CGFLOAT_IS_DOUBLE 0
#endif
typedef CGFLOAT_TYPE CGFloat;
#define CGFLOAT_DEFINED 1

typedef struct CGPoint {
    CGFloat x;
    CGFloat y;
} CGPoint;

typedef struct CGSize {
    CGFloat width;
    CGFloat height;
} CGSize;

typedef struct CGRect {
    CGPoint origin;
    CGSize size;
} CGRect;
#endif /* !CGFLOAT_DEFINED */

QL_EXTERN_C_BEGIN

#define kQLReturnMask 0xaf00
#define kQLReturnNoError 0
#define kQLReturnHasMore (kQLReturnMask | 10)

typedef struct __QLThumbnailRequest *QLThumbnailRequestRef;
typedef struct __QLPreviewRequest *QLPreviewRequestRef;

typedef enum {
    kQLPreviewPDFStandardStyle = 0,
    kQLPreviewPDFPagesWithThumbnailsOnRightStyle = 3,
    kQLPreviewPDFPagesWithThumbnailsOnLeftStyle = 4,
} QLPreviewPDFStyle;

/* Thumbnail request API */
QL_EXPORT CFTypeID QLThumbnailRequestGetTypeID(void);
QL_EXPORT CFURLRef QLThumbnailRequestCopyURL(QLThumbnailRequestRef thumbnail);
QL_EXPORT CFDictionaryRef QLThumbnailRequestCopyOptions(QLThumbnailRequestRef thumbnail);
QL_EXPORT CFStringRef QLThumbnailRequestCopyContentUTI(QLThumbnailRequestRef thumbnail);
QL_EXPORT CFStringRef QLThumbnailRequestCopyContentTypeUTI(QLThumbnailRequestRef thumbnail);
QL_EXPORT CGSize QLThumbnailRequestGetMaximumSize(QLThumbnailRequestRef thumbnail);
QL_EXPORT CFBundleRef QLThumbnailRequestGetGeneratorBundle(QLThumbnailRequestRef thumbnail);
QL_EXPORT void QLThumbnailRequestSetDocumentObject(QLThumbnailRequestRef thumbnail,
                                                   const void *object,
                                                   const CFArrayCallBacks *callbacks);
QL_EXPORT const void *QLThumbnailRequestGetDocumentObject(QLThumbnailRequestRef thumbnail);
QL_EXPORT void QLThumbnailRequestSetImageWithData(QLThumbnailRequestRef thumbnail,
                                                  CFDataRef data,
                                                  CFDictionaryRef properties);
QL_EXPORT void QLThumbnailRequestSetImageAtURL(QLThumbnailRequestRef thumbnail,
                                               CFURLRef url,
                                               CFDictionaryRef properties);
QL_EXPORT void QLThumbnailRequestSetThumbnailWithDataRepresentation(QLThumbnailRequestRef thumbnail,
                                                                    CFDataRef data,
                                                                    CFStringRef contentTypeUTI,
                                                                    CFDictionaryRef previewProperties,
                                                                    CFDictionaryRef properties);
QL_EXPORT void QLThumbnailRequestSetThumbnailWithURLRepresentation(QLThumbnailRequestRef thumbnail,
                                                                   CFURLRef url,
                                                                   CFStringRef contentTypeUTI,
                                                                   CFDictionaryRef previewProperties,
                                                                   CFDictionaryRef properties);
QL_EXPORT Boolean QLThumbnailRequestIsCancelled(QLThumbnailRequestRef thumbnail);

QL_EXPORT const CFStringRef kQLThumbnailPropertyExtensionKey;
QL_EXPORT const CFStringRef kQLThumbnailPropertyBadgeImageKey;
QL_EXPORT const CFStringRef kQLThumbnailPropertyBaseBundlePathKey;

/* Preview request API */
QL_EXPORT CFTypeID QLPreviewRequestGetTypeID(void);
QL_EXPORT const CFStringRef kQLPreviewPropertyDisplayNameKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyWidthKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyHeightKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyBaseBundlePathKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyStringEncodingKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyPDFStyleKey;
QL_EXPORT const CFStringRef kQLPreviewOptionCursorKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyCursorKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyMIMETypeKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyTextEncodingNameKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyAttachmentDataKey;
QL_EXPORT const CFStringRef kQLPreviewPropertyAttachmentsKey;
QL_EXPORT const CFStringRef kQLPreviewContentIDScheme;

QL_EXPORT CFURLRef QLPreviewRequestCopyURL(QLPreviewRequestRef preview);
QL_EXPORT CFDictionaryRef QLPreviewRequestCopyOptions(QLPreviewRequestRef preview);
QL_EXPORT CFStringRef QLPreviewRequestCopyContentUTI(QLPreviewRequestRef preview);
QL_EXPORT CFStringRef QLPreviewRequestCopyContentTypeUTI(QLPreviewRequestRef preview);
QL_EXPORT CFBundleRef QLPreviewRequestGetGeneratorBundle(QLPreviewRequestRef preview);
QL_EXPORT void QLPreviewRequestSetDocumentObject(QLPreviewRequestRef preview,
                                                 const void *object,
                                                 const CFArrayCallBacks *callbacks);
QL_EXPORT const void *QLPreviewRequestGetDocumentObject(QLPreviewRequestRef preview);
QL_EXPORT Boolean QLPreviewRequestIsCancelled(QLPreviewRequestRef preview);
QL_EXPORT void QLPreviewRequestSetDataRepresentation(QLPreviewRequestRef preview,
                                                     CFDataRef data,
                                                     CFStringRef contentTypeUTI,
                                                     CFDictionaryRef properties);
QL_EXPORT void QLPreviewRequestSetURLRepresentation(QLPreviewRequestRef preview,
                                                    CFURLRef url,
                                                    CFStringRef contentTypeUTI,
                                                    CFDictionaryRef properties);

#define kQLGeneratorTypeID \
    CFUUIDGetConstantUUIDWithBytes(kCFAllocatorDefault, \
                                   0x5E, 0x2D, 0x96, 0x80, 0x50, 0x22, 0x40, 0xFA, \
                                   0xB8, 0x06, 0x43, 0x34, 0x96, 0x22, 0xE5, 0xB9)
#define kQLGeneratorCallbacksInterfaceID \
    CFUUIDGetConstantUUIDWithBytes(kCFAllocatorDefault, \
                                   0x86, 0x5A, 0xF5, 0xE0, 0x6D, 0x30, 0x43, 0x45, \
                                   0x95, 0x1B, 0xD3, 0x71, 0x05, 0x75, 0x4F, 0x2D)

QL_EXTERN_C_END

#endif /* __QUICKLOOK_QLGENERATOR__ */
