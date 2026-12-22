/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMATTACHMENT_H
#define EDEN_COREMEDIA_CMATTACHMENT_H

#include <CoreMedia/CMBase.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef CFTypeRef CMAttachmentBearerRef;
typedef uint32_t CMAttachmentMode;

enum {
    kCMAttachmentMode_ShouldNotPropagate = 0,
    kCMAttachmentMode_ShouldPropagate    = 1
};

CM_EXPORT void CMSetAttachment(
    CMAttachmentBearerRef target,
    CFStringRef key,
    CFTypeRef value,
    CMAttachmentMode attachmentMode);

CM_EXPORT CFTypeRef CMGetAttachment(
    CMAttachmentBearerRef target,
    CFStringRef key,
    CMAttachmentMode *attachmentModeOut);

CM_EXPORT void CMRemoveAttachment(
    CMAttachmentBearerRef target,
    CFStringRef key);

CM_EXPORT void CMRemoveAllAttachments(
    CMAttachmentBearerRef target);

CM_EXPORT CFDictionaryRef CMCopyDictionaryOfAttachments(
    CFAllocatorRef allocator,
    CMAttachmentBearerRef target,
    CMAttachmentMode attachmentMode);

CM_EXPORT void CMSetAttachments(
    CMAttachmentBearerRef target,
    CFDictionaryRef theAttachments,
    CMAttachmentMode attachmentMode);

CM_EXPORT void CMPropagateAttachments(
    CMAttachmentBearerRef source,
    CMAttachmentBearerRef destination);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMATTACHMENT_H */
