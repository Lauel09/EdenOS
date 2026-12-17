#import <CoreVideo/CVBase.h>
#import <CoreVideo/CVReturn.h>

typedef struct CV_BRIDGED_TYPE(id) __CVBuffer *CVBufferRef;
typedef CVBufferRef CVImageBufferRef;
typedef CVBufferRef CVPixelBufferRef;

typedef int32_t CVAttachmentMode;
enum {
    kCVAttachmentMode_ShouldNotPropagate = 0,
    kCVAttachmentMode_ShouldPropagate = 1
};

COREVIDEO_EXPORT const CFStringRef kCVBufferPropagatedAttachmentsKey;
COREVIDEO_EXPORT const CFStringRef kCVBufferNonPropagatedAttachmentsKey;
COREVIDEO_EXPORT const CFStringRef kCVBufferMovieTimeKey;
COREVIDEO_EXPORT const CFStringRef kCVBufferTimeValueKey;
COREVIDEO_EXPORT const CFStringRef kCVBufferTimeScaleKey;

COREVIDEO_EXPORT CVBufferRef CVBufferRetain(CVBufferRef buffer);
COREVIDEO_EXPORT void CVBufferRelease(CVBufferRef buffer);

COREVIDEO_EXPORT void CVBufferSetAttachment(CVBufferRef buffer, CFStringRef key, CFTypeRef value, CVAttachmentMode attachmentMode);
COREVIDEO_EXPORT CFTypeRef CVBufferGetAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *attachmentMode);
COREVIDEO_EXPORT void CVBufferRemoveAttachment(CVBufferRef buffer, CFStringRef key);
COREVIDEO_EXPORT void CVBufferRemoveAllAttachments(CVBufferRef buffer);
COREVIDEO_EXPORT CFDictionaryRef CVBufferGetAttachments(CVBufferRef buffer, CVAttachmentMode attachmentMode);
COREVIDEO_EXPORT void CVBufferSetAttachments(CVBufferRef buffer, CFDictionaryRef theAttachments, CVAttachmentMode attachmentMode);
COREVIDEO_EXPORT void CVBufferPropagateAttachments(CVBufferRef sourceBuffer, CVBufferRef destinationBuffer);
COREVIDEO_EXPORT CFDictionaryRef CVBufferCopyAttachments(CVBufferRef buffer, CVAttachmentMode attachmentMode);
COREVIDEO_EXPORT CFTypeRef CVBufferCopyAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *attachmentMode);
COREVIDEO_EXPORT Boolean CVBufferHasAttachment(CVBufferRef buffer, CFStringRef key);
