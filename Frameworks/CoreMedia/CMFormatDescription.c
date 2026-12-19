/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMFormatDescription.h>
#include <CoreVideo/CVPixelBuffer.h>
#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct opaqueCMFormatDescription {
    CFRuntimeBase _base;
    CMMediaType   media_type;
    FourCharCode  media_subtype;
    CFDictionaryRef extensions;

    /* Audio */
    bool has_asbd;
    AudioStreamBasicDescription asbd;
    void  *channel_layout;
    size_t channel_layout_size;
    void  *magic_cookie;
    size_t magic_cookie_size;

    /* Video */
    CMVideoDimensions dimensions;
};

static pthread_once_t g_fd_once = PTHREAD_ONCE_INIT;
static CFTypeID g_fd_type_id = _kCFRuntimeNotATypeID;

static void fd_finalize(CFTypeRef cf) {
    struct opaqueCMFormatDescription *fd = (struct opaqueCMFormatDescription *)(uintptr_t)cf;
    if (fd->extensions) CFRelease(fd->extensions);
    free(fd->channel_layout);
    free(fd->magic_cookie);
}

static Boolean fd_equal(CFTypeRef cf1, CFTypeRef cf2) {
    return CMFormatDescriptionEqual((CMFormatDescriptionRef)cf1, (CMFormatDescriptionRef)cf2);
}

static const CFRuntimeClass g_fd_class = {
    0, "CMFormatDescription", NULL, NULL, fd_finalize, fd_equal, NULL, NULL, NULL
};

static void fd_init_type(void) {
    g_fd_type_id = _CFRuntimeRegisterClass(&g_fd_class);
}

CFTypeID CMFormatDescriptionGetTypeID(void) {
    pthread_once(&g_fd_once, fd_init_type);
    return g_fd_type_id;
}

static struct opaqueCMFormatDescription *fd_alloc(
    CFAllocatorRef allocator,
    CMMediaType mediaType,
    FourCharCode mediaSubType,
    CFDictionaryRef extensions)
{
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct opaqueCMFormatDescription *fd =
        (struct opaqueCMFormatDescription *)(uintptr_t)_CFRuntimeCreateInstance(
            alloc, CMFormatDescriptionGetTypeID(),
            sizeof(struct opaqueCMFormatDescription) - sizeof(CFRuntimeBase), NULL);
    if (!fd) return NULL;
    fd->media_type = mediaType;
    fd->media_subtype = mediaSubType;
    fd->extensions = extensions ? CFDictionaryCreateCopy(alloc, extensions) : NULL;
    fd->has_asbd = false;
    memset(&fd->asbd, 0, sizeof(fd->asbd));
    fd->channel_layout = NULL;
    fd->channel_layout_size = 0;
    fd->magic_cookie = NULL;
    fd->magic_cookie_size = 0;
    fd->dimensions.width = 0;
    fd->dimensions.height = 0;
    return fd;
}

OSStatus CMFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMMediaType mediaType,
    FourCharCode mediaSubType,
    CFDictionaryRef extensions,
    CMFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut) return kCMFormatDescriptionError_InvalidParameter;
    *formatDescriptionOut = NULL;
    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, mediaType, mediaSubType, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;
    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMAudioFormatDescriptionCreate(
    CFAllocatorRef allocator,
    const AudioStreamBasicDescription *asbd,
    size_t layoutSize,
    const AudioChannelLayout *layout,
    size_t magicCookieSize,
    const void *magicCookie,
    CFDictionaryRef extensions,
    CMAudioFormatDescriptionRef *formatDescriptionOut)
{
    if (!asbd || !formatDescriptionOut) return kCMFormatDescriptionError_InvalidParameter;
    *formatDescriptionOut = NULL;

    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, kCMMediaType_Audio, asbd->mFormatID, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;

    fd->has_asbd = true;
    fd->asbd = *asbd;
    if (layout && layoutSize > 0) {
        fd->channel_layout = malloc(layoutSize);
        if (!fd->channel_layout) { CFRelease(fd); return kCMFormatDescriptionError_AllocationFailed; }
        memcpy(fd->channel_layout, layout, layoutSize);
        fd->channel_layout_size = layoutSize;
    }
    if (magicCookie && magicCookieSize > 0) {
        fd->magic_cookie = malloc(magicCookieSize);
        if (!fd->magic_cookie) { CFRelease(fd); return kCMFormatDescriptionError_AllocationFailed; }
        memcpy(fd->magic_cookie, magicCookie, magicCookieSize);
        fd->magic_cookie_size = magicCookieSize;
    }
    *formatDescriptionOut = fd;
    return noErr;
}

const AudioStreamBasicDescription *CMAudioFormatDescriptionGetStreamBasicDescription(
    CMAudioFormatDescriptionRef desc)
{
    if (!desc || !desc->has_asbd) return NULL;
    return &desc->asbd;
}

OSStatus CMVideoFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMVideoCodecType codecType,
    int32_t width,
    int32_t height,
    CFDictionaryRef extensions,
    CMVideoFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut || width <= 0 || height <= 0) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;
    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, kCMMediaType_Video, codecType, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;
    fd->dimensions.width = width;
    fd->dimensions.height = height;
    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMVideoFormatDescriptionCreateForImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    CMVideoFormatDescriptionRef *formatDescriptionOut)
{
    if (!imageBuffer || !formatDescriptionOut) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;
    CVPixelBufferRef pb = (CVPixelBufferRef)imageBuffer;
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    OSType pf = CVPixelBufferGetPixelFormatType(pb);
    if (w == 0 || h == 0) return kCMFormatDescriptionError_InvalidParameter;
    return CMVideoFormatDescriptionCreate(allocator, pf, (int32_t)w, (int32_t)h, NULL, formatDescriptionOut);
}

CMVideoDimensions CMVideoFormatDescriptionGetDimensions(CMVideoFormatDescriptionRef videoDesc) {
    CMVideoDimensions d = { 0, 0 };
    if (!videoDesc) return d;
    return videoDesc->dimensions;
}

CMMediaType CMFormatDescriptionGetMediaType(CMFormatDescriptionRef desc) {
    return desc ? desc->media_type : 0;
}

FourCharCode CMFormatDescriptionGetMediaSubType(CMFormatDescriptionRef desc) {
    return desc ? desc->media_subtype : 0;
}

CFDictionaryRef CMFormatDescriptionGetExtensions(CMFormatDescriptionRef desc) {
    return desc ? desc->extensions : NULL;
}

CFPropertyListRef CMFormatDescriptionGetExtension(CMFormatDescriptionRef desc, CFStringRef extensionKey) {
    if (!desc || !desc->extensions || !extensionKey) return NULL;
    return CFDictionaryGetValue(desc->extensions, extensionKey);
}

Boolean CMFormatDescriptionEqual(CMFormatDescriptionRef d1, CMFormatDescriptionRef d2) {
    if (d1 == d2) return true;
    if (!d1 || !d2) return false;
    if (d1->media_type != d2->media_type || d1->media_subtype != d2->media_subtype) return false;
    if (d1->media_type == kCMMediaType_Video) {
        if (d1->dimensions.width != d2->dimensions.width ||
            d1->dimensions.height != d2->dimensions.height) return false;
    }
    if (d1->has_asbd != d2->has_asbd) return false;
    if (d1->has_asbd && memcmp(&d1->asbd, &d2->asbd, sizeof(AudioStreamBasicDescription)) != 0) return false;
    if (d1->extensions == NULL && d2->extensions == NULL) return true;
    if (d1->extensions == NULL || d2->extensions == NULL) return false;
    return CFEqual(d1->extensions, d2->extensions);
}
