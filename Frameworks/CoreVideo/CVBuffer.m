/* SPDX-License-Identifier: MPL-2.0 */
/* CVBuffer: the CF object shared by CoreVideo image buffers, with the
   propagated / non-propagated attachment dictionaries CoreVideo clients use
   to carry color space, clean aperture and movie timing metadata. */
#import "CVBufferInternal.h"
#import <CoreVideo/CVImageBuffer.h>

const CFStringRef kCVBufferPropagatedAttachmentsKey = CFSTR("CVBufferPropagatedAttachments");
const CFStringRef kCVBufferNonPropagatedAttachmentsKey = CFSTR("CVBufferNonPropagatedAttachments");
const CFStringRef kCVBufferMovieTimeKey = CFSTR("CVBufferMovieTime");
const CFStringRef kCVBufferTimeValueKey = CFSTR("CVBufferTimeValue");
const CFStringRef kCVBufferTimeScaleKey = CFSTR("CVBufferTimeScale");

const CFStringRef kCVImageBufferCGColorSpaceKey = CFSTR("CVImageBufferCGColorSpace");
const CFStringRef kCVImageBufferYCbCrMatrixKey = CFSTR("CVImageBufferYCbCrMatrix");
const CFStringRef kCVImageBufferColorPrimariesKey = CFSTR("CVImageBufferColorPrimaries");
const CFStringRef kCVImageBufferTransferFunctionKey = CFSTR("CVImageBufferTransferFunction");
const CFStringRef kCVImageBufferChromaLocationTopFieldKey = CFSTR("CVImageBufferChromaLocationTopField");
const CFStringRef kCVImageBufferChromaSubsamplingKey = CFSTR("CVImageBufferChromaSubsampling");

CFMutableDictionaryRef CVAttachmentsForMode(CVBufferRef b, CVAttachmentMode mode, int create) {
    CVBufferStorage *s = CVStorage(b);
    int idx = mode == kCVAttachmentMode_ShouldPropagate ? 1 : 0;
    if (!s->attachments[idx] && create)
        s->attachments[idx] = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return s->attachments[idx];
}

CVBufferRef CVBufferRetain(CVBufferRef buffer) {
    if (!buffer) return NULL;
    CFRetain(buffer);
    return buffer;
}

void CVBufferRelease(CVBufferRef buffer) {
    if (buffer) CFRelease(buffer);
}

void CVBufferSetAttachment(CVBufferRef buffer, CFStringRef key, CFTypeRef value, CVAttachmentMode mode) {
    if (!buffer || !key) return;
    CFMutableDictionaryRef d = CVAttachmentsForMode(buffer, mode, 1);
    if (!d) return;
    if (value) CFDictionarySetValue(d, key, value);
    else CVBufferRemoveAttachment(buffer, key);
}

CFTypeRef CVBufferGetAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *mode) {
    if (!buffer || !key) return NULL;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 1; idx >= 0; idx--) {
        if (!s->attachments[idx]) continue;
        CFTypeRef v = CFDictionaryGetValue(s->attachments[idx], key);
        if (v) {
            if (mode) *mode = idx ? kCVAttachmentMode_ShouldPropagate : kCVAttachmentMode_ShouldNotPropagate;
            return v;
        }
    }
    return NULL;
}

void CVBufferRemoveAttachment(CVBufferRef buffer, CFStringRef key) {
    if (!buffer || !key) return;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 0; idx < 2; idx++)
        if (s->attachments[idx]) CFDictionaryRemoveValue(s->attachments[idx], key);
}

void CVBufferRemoveAllAttachments(CVBufferRef buffer) {
    if (!buffer) return;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 0; idx < 2; idx++)
        if (s->attachments[idx]) CFDictionaryRemoveAllValues(s->attachments[idx]);
}

CFDictionaryRef CVBufferGetAttachments(CVBufferRef buffer, CVAttachmentMode mode) {
    if (!buffer) return NULL;
    return CVAttachmentsForMode(buffer, mode, 0);
}

void CVBufferSetAttachments(CVBufferRef buffer, CFDictionaryRef attachments, CVAttachmentMode mode) {
    if (!buffer || !attachments) return;
    CFMutableDictionaryRef d = CVAttachmentsForMode(buffer, mode, 1);
    if (!d) return;
    CFIndex n = CFDictionaryGetCount(attachments);
    if (n <= 0) return;
    const void **keys = malloc(sizeof(void *) * (size_t)n);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!keys || !vals) { free(keys); free(vals); return; }
    CFDictionaryGetKeysAndValues(attachments, keys, vals);
    for (CFIndex i = 0; i < n; i++) CFDictionarySetValue(d, keys[i], vals[i]);
    free(keys);
    free(vals);
}

CFDictionaryRef CVBufferCopyAttachments(CVBufferRef buffer, CVAttachmentMode mode) {
    CFDictionaryRef d = CVBufferGetAttachments(buffer, mode);
    return d ? CFDictionaryCreateCopy(kCFAllocatorDefault, d) : NULL;
}

CFTypeRef CVBufferCopyAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *mode) {
    CFTypeRef v = CVBufferGetAttachment(buffer, key, mode);
    return v ? CFRetain(v) : NULL;
}

Boolean CVBufferHasAttachment(CVBufferRef buffer, CFStringRef key) {
    CVAttachmentMode mode;
    return CVBufferGetAttachment(buffer, key, &mode) != NULL;
}

void CVBufferPropagateAttachments(CVBufferRef source, CVBufferRef destination) {
    if (!source || !destination) return;
    CFDictionaryRef src = CVAttachmentsForMode(source, kCVAttachmentMode_ShouldPropagate, 0);
    if (!src) return;
    CFMutableDictionaryRef dst = CVAttachmentsForMode(destination, kCVAttachmentMode_ShouldPropagate, 1);
    if (!dst) return;
    CFIndex n = CFDictionaryGetCount(src);
    if (n <= 0) return;
    const void **keys = malloc(sizeof(void *) * (size_t)n);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!keys || !vals) { free(keys); free(vals); return; }
    CFDictionaryGetKeysAndValues(src, keys, vals);
    for (CFIndex i = 0; i < n; i++) CFDictionarySetValue(dst, keys[i], vals[i]);
    free(keys);
    free(vals);
}

CGSize CVImageBufferGetEncodedSize(CVImageBufferRef imageBuffer) {
    CGSize s = {0, 0};
    if (!imageBuffer) return s;
    s.width = CVStorage(imageBuffer)->width;
    s.height = CVStorage(imageBuffer)->height;
    return s;
}

CGSize CVImageBufferGetDisplaySize(CVImageBufferRef imageBuffer) {
    return CVImageBufferGetEncodedSize(imageBuffer);
}

CGRect CVImageBufferGetCleanRect(CVImageBufferRef imageBuffer) {
    CGRect r = {{0, 0}, {0, 0}};
    if (!imageBuffer) return r;
    r.size.width = CVStorage(imageBuffer)->width;
    r.size.height = CVStorage(imageBuffer)->height;
    return r;
}

Boolean CVImageBufferIsFlipped(CVImageBufferRef imageBuffer) {
    (void)imageBuffer;
    return false;
}
