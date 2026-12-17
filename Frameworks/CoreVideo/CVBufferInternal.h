/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CVBUFFERINTERNAL_H
#define CVBUFFERINTERNAL_H

#import <CoreVideo/CVBuffer.h>
#import <CoreFoundation/CFRuntime.h>

/* Common prefix shared by every CoreVideo buffer type: a real CF object with
   a per-attachment-mode dictionary pair and the image geometry. */
typedef struct {
    CFRuntimeBase base;
    CFMutableDictionaryRef attachments[2];
    int32_t width;
    int32_t height;
} CVBufferStorage;

static inline CVBufferStorage *CVStorage(CVBufferRef b) {
    return (CVBufferStorage *)b;
}

CFMutableDictionaryRef CVAttachmentsForMode(CVBufferRef b, CVAttachmentMode mode, int create);

#endif
