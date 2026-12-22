/* SPDX-License-Identifier: MPL-2.0 */
#include <QuickLook/QLGenerator.h>

#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <string.h>

/* Exact macOS runtime CFString values verified against host MacOSX.sdk. */
const CFStringRef kQLPreviewPropertyDisplayNameKey = CFSTR("DisplayName");
const CFStringRef kQLPreviewPropertyWidthKey = CFSTR("Width");
const CFStringRef kQLPreviewPropertyHeightKey = CFSTR("Height");
const CFStringRef kQLPreviewPropertyBaseBundlePathKey = CFSTR("BaseBundlePath");
const CFStringRef kQLPreviewPropertyStringEncodingKey = CFSTR("StringEncoding");
const CFStringRef kQLPreviewPropertyPDFStyleKey = CFSTR("PDFStyle");
const CFStringRef kQLPreviewOptionCursorKey = CFSTR("Cursor");
const CFStringRef kQLPreviewPropertyCursorKey = CFSTR("Cursor");
const CFStringRef kQLPreviewPropertyMIMETypeKey = CFSTR("MimeType");
const CFStringRef kQLPreviewPropertyTextEncodingNameKey = CFSTR("TextEncoding");
const CFStringRef kQLPreviewPropertyAttachmentDataKey = CFSTR("AttachmentData");
const CFStringRef kQLPreviewPropertyAttachmentsKey = CFSTR("Attachments");
const CFStringRef kQLPreviewContentIDScheme = CFSTR("cid");

const CFStringRef kQLThumbnailPropertyExtensionKey = CFSTR("Extension");
const CFStringRef kQLThumbnailPropertyBadgeImageKey = CFSTR("Badge");
const CFStringRef kQLThumbnailPropertyBaseBundlePathKey = CFSTR("BaseBundlePath");

struct __QLPreviewRequest {
    CFRuntimeBase base;
    pthread_mutex_t lock;
    Boolean cancelled;
    CFURLRef url;
    CFStringRef contentTypeUTI;
    CFDictionaryRef options;
    CFBundleRef generatorBundle;
    const void *documentObject;
    CFArrayCallBacks documentCallbacks;
    Boolean hasDocumentCallbacks;
    CFDataRef representationData;
    CFURLRef representationURL;
    CFStringRef representationUTI;
    CFDictionaryRef representationProperties;
};

struct __QLThumbnailRequest {
    CFRuntimeBase base;
    pthread_mutex_t lock;
    Boolean cancelled;
    CFURLRef url;
    CFStringRef contentTypeUTI;
    CFDictionaryRef options;
    CFBundleRef generatorBundle;
    CGSize maximumSize;
    const void *documentObject;
    CFArrayCallBacks documentCallbacks;
    Boolean hasDocumentCallbacks;
    CFDataRef representationData;
    CFURLRef representationURL;
    CFStringRef representationUTI;
    CFDictionaryRef previewProperties;
    CFDictionaryRef properties;
};

static pthread_once_t sPreviewOnce = PTHREAD_ONCE_INIT;
static CFTypeID sPreviewTypeID = _kCFRuntimeNotATypeID;

static pthread_once_t sThumbnailOnce = PTHREAD_ONCE_INIT;
static CFTypeID sThumbnailTypeID = _kCFRuntimeNotATypeID;

static void ql_release_if_nonnull(CFTypeRef ref) {
    if (ref != NULL) {
        CFRelease(ref);
    }
}

static void ql_preview_finalize(CFTypeRef cf) {
    struct __QLPreviewRequest *req = (struct __QLPreviewRequest *)(uintptr_t)cf;
    if (req == NULL) {
        return;
    }

    pthread_mutex_lock(&req->lock);
    ql_release_if_nonnull(req->url);
    ql_release_if_nonnull(req->contentTypeUTI);
    ql_release_if_nonnull(req->options);
    ql_release_if_nonnull(req->generatorBundle);
    ql_release_if_nonnull(req->representationData);
    ql_release_if_nonnull(req->representationURL);
    ql_release_if_nonnull(req->representationUTI);
    ql_release_if_nonnull(req->representationProperties);
    if (req->documentObject != NULL && req->hasDocumentCallbacks &&
        req->documentCallbacks.release != NULL) {
        req->documentCallbacks.release(kCFAllocatorDefault, req->documentObject);
    }
    req->url = NULL;
    req->contentTypeUTI = NULL;
    req->options = NULL;
    req->generatorBundle = NULL;
    req->documentObject = NULL;
    req->representationData = NULL;
    req->representationURL = NULL;
    req->representationUTI = NULL;
    req->representationProperties = NULL;
    pthread_mutex_unlock(&req->lock);
    pthread_mutex_destroy(&req->lock);
}

static void ql_thumbnail_finalize(CFTypeRef cf) {
    struct __QLThumbnailRequest *req = (struct __QLThumbnailRequest *)(uintptr_t)cf;
    if (req == NULL) {
        return;
    }

    pthread_mutex_lock(&req->lock);
    ql_release_if_nonnull(req->url);
    ql_release_if_nonnull(req->contentTypeUTI);
    ql_release_if_nonnull(req->options);
    ql_release_if_nonnull(req->generatorBundle);
    ql_release_if_nonnull(req->representationData);
    ql_release_if_nonnull(req->representationURL);
    ql_release_if_nonnull(req->representationUTI);
    ql_release_if_nonnull(req->previewProperties);
    ql_release_if_nonnull(req->properties);
    if (req->documentObject != NULL && req->hasDocumentCallbacks &&
        req->documentCallbacks.release != NULL) {
        req->documentCallbacks.release(kCFAllocatorDefault, req->documentObject);
    }
    req->url = NULL;
    req->contentTypeUTI = NULL;
    req->options = NULL;
    req->generatorBundle = NULL;
    req->documentObject = NULL;
    req->representationData = NULL;
    req->representationURL = NULL;
    req->representationUTI = NULL;
    req->previewProperties = NULL;
    req->properties = NULL;
    pthread_mutex_unlock(&req->lock);
    pthread_mutex_destroy(&req->lock);
}

static void ql_register_preview_class(void) {
    static const CFRuntimeClass klass = {
        0,
        "QLPreviewRequest",
        NULL,
        NULL,
        ql_preview_finalize,
        NULL,
        NULL,
        NULL,
        NULL,
    };
    sPreviewTypeID = _CFRuntimeRegisterClass(&klass);
}

static void ql_register_thumbnail_class(void) {
    static const CFRuntimeClass klass = {
        0,
        "QLThumbnailRequest",
        NULL,
        NULL,
        ql_thumbnail_finalize,
        NULL,
        NULL,
        NULL,
        NULL,
    };
    sThumbnailTypeID = _CFRuntimeRegisterClass(&klass);
}

/* Preview Request API */

CFTypeID QLPreviewRequestGetTypeID(void) {
    pthread_once(&sPreviewOnce, ql_register_preview_class);
    return sPreviewTypeID;
}

CFURLRef QLPreviewRequestCopyURL(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&preview->lock);
    CFURLRef url = preview->url;
    if (url != NULL) {
        CFRetain(url);
    }
    pthread_mutex_unlock(&preview->lock);
    return url;
}

CFDictionaryRef QLPreviewRequestCopyOptions(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&preview->lock);
    CFDictionaryRef options = preview->options;
    if (options != NULL) {
        CFRetain(options);
    }
    pthread_mutex_unlock(&preview->lock);
    return options;
}

CFStringRef QLPreviewRequestCopyContentUTI(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&preview->lock);
    CFStringRef uti = preview->contentTypeUTI;
    if (uti != NULL) {
        CFRetain(uti);
    }
    pthread_mutex_unlock(&preview->lock);
    return uti;
}

CFStringRef QLPreviewRequestCopyContentTypeUTI(QLPreviewRequestRef preview) {
    return QLPreviewRequestCopyContentUTI(preview);
}

CFBundleRef QLPreviewRequestGetGeneratorBundle(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&preview->lock);
    CFBundleRef bundle = preview->generatorBundle;
    pthread_mutex_unlock(&preview->lock);
    return bundle;
}

void QLPreviewRequestSetDocumentObject(QLPreviewRequestRef preview,
                                       const void *object,
                                       const CFArrayCallBacks *callbacks) {
    if (preview == NULL) {
        return;
    }
    pthread_mutex_lock(&preview->lock);
    if (preview->documentObject == NULL) {
        if (callbacks != NULL) {
            preview->documentCallbacks = *callbacks;
            preview->hasDocumentCallbacks = true;
            if (object != NULL && callbacks->retain != NULL) {
                object = callbacks->retain(kCFAllocatorDefault, object);
            }
        } else {
            memset(&preview->documentCallbacks, 0, sizeof(preview->documentCallbacks));
            preview->hasDocumentCallbacks = false;
        }
        preview->documentObject = object;
    }
    pthread_mutex_unlock(&preview->lock);
}

const void *QLPreviewRequestGetDocumentObject(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&preview->lock);
    const void *object = preview->documentObject;
    pthread_mutex_unlock(&preview->lock);
    return object;
}

Boolean QLPreviewRequestIsCancelled(QLPreviewRequestRef preview) {
    if (preview == NULL) {
        return false;
    }
    pthread_mutex_lock(&preview->lock);
    Boolean cancelled = preview->cancelled;
    pthread_mutex_unlock(&preview->lock);
    return cancelled;
}

void QLPreviewRequestSetDataRepresentation(QLPreviewRequestRef preview,
                                           CFDataRef data,
                                           CFStringRef contentTypeUTI,
                                           CFDictionaryRef properties) {
    if (preview == NULL) {
        return;
    }
    pthread_mutex_lock(&preview->lock);
    if (data != NULL) {
        CFRetain(data);
    }
    if (contentTypeUTI != NULL) {
        CFRetain(contentTypeUTI);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(preview->representationData);
    ql_release_if_nonnull(preview->representationURL);
    ql_release_if_nonnull(preview->representationUTI);
    ql_release_if_nonnull(preview->representationProperties);
    preview->representationData = data;
    preview->representationURL = NULL;
    preview->representationUTI = contentTypeUTI;
    preview->representationProperties = properties;
    pthread_mutex_unlock(&preview->lock);
}

void QLPreviewRequestSetURLRepresentation(QLPreviewRequestRef preview,
                                          CFURLRef url,
                                          CFStringRef contentTypeUTI,
                                          CFDictionaryRef properties) {
    if (preview == NULL) {
        return;
    }
    pthread_mutex_lock(&preview->lock);
    if (url != NULL) {
        CFRetain(url);
    }
    if (contentTypeUTI != NULL) {
        CFRetain(contentTypeUTI);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(preview->representationData);
    ql_release_if_nonnull(preview->representationURL);
    ql_release_if_nonnull(preview->representationUTI);
    ql_release_if_nonnull(preview->representationProperties);
    preview->representationData = NULL;
    preview->representationURL = url;
    preview->representationUTI = contentTypeUTI;
    preview->representationProperties = properties;
    pthread_mutex_unlock(&preview->lock);
}

/* Thumbnail Request API */

CFTypeID QLThumbnailRequestGetTypeID(void) {
    pthread_once(&sThumbnailOnce, ql_register_thumbnail_class);
    return sThumbnailTypeID;
}

CFURLRef QLThumbnailRequestCopyURL(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&thumbnail->lock);
    CFURLRef url = thumbnail->url;
    if (url != NULL) {
        CFRetain(url);
    }
    pthread_mutex_unlock(&thumbnail->lock);
    return url;
}

CFDictionaryRef QLThumbnailRequestCopyOptions(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&thumbnail->lock);
    CFDictionaryRef options = thumbnail->options;
    if (options != NULL) {
        CFRetain(options);
    }
    pthread_mutex_unlock(&thumbnail->lock);
    return options;
}

CFStringRef QLThumbnailRequestCopyContentUTI(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&thumbnail->lock);
    CFStringRef uti = thumbnail->contentTypeUTI;
    if (uti != NULL) {
        CFRetain(uti);
    }
    pthread_mutex_unlock(&thumbnail->lock);
    return uti;
}

CFStringRef QLThumbnailRequestCopyContentTypeUTI(QLThumbnailRequestRef thumbnail) {
    return QLThumbnailRequestCopyContentUTI(thumbnail);
}

CGSize QLThumbnailRequestGetMaximumSize(QLThumbnailRequestRef thumbnail) {
    CGSize zero = {0.0, 0.0};
    if (thumbnail == NULL) {
        return zero;
    }
    pthread_mutex_lock(&thumbnail->lock);
    CGSize size = thumbnail->maximumSize;
    pthread_mutex_unlock(&thumbnail->lock);
    return size;
}

CFBundleRef QLThumbnailRequestGetGeneratorBundle(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&thumbnail->lock);
    CFBundleRef bundle = thumbnail->generatorBundle;
    pthread_mutex_unlock(&thumbnail->lock);
    return bundle;
}

void QLThumbnailRequestSetDocumentObject(QLThumbnailRequestRef thumbnail,
                                         const void *object,
                                         const CFArrayCallBacks *callbacks) {
    if (thumbnail == NULL) {
        return;
    }
    pthread_mutex_lock(&thumbnail->lock);
    if (thumbnail->documentObject == NULL) {
        if (callbacks != NULL) {
            thumbnail->documentCallbacks = *callbacks;
            thumbnail->hasDocumentCallbacks = true;
            if (object != NULL && callbacks->retain != NULL) {
                object = callbacks->retain(kCFAllocatorDefault, object);
            }
        } else {
            memset(&thumbnail->documentCallbacks, 0, sizeof(thumbnail->documentCallbacks));
            thumbnail->hasDocumentCallbacks = false;
        }
        thumbnail->documentObject = object;
    }
    pthread_mutex_unlock(&thumbnail->lock);
}

const void *QLThumbnailRequestGetDocumentObject(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&thumbnail->lock);
    const void *object = thumbnail->documentObject;
    pthread_mutex_unlock(&thumbnail->lock);
    return object;
}

Boolean QLThumbnailRequestIsCancelled(QLThumbnailRequestRef thumbnail) {
    if (thumbnail == NULL) {
        return false;
    }
    pthread_mutex_lock(&thumbnail->lock);
    Boolean cancelled = thumbnail->cancelled;
    pthread_mutex_unlock(&thumbnail->lock);
    return cancelled;
}

void QLThumbnailRequestSetImageWithData(QLThumbnailRequestRef thumbnail,
                                        CFDataRef data,
                                        CFDictionaryRef properties) {
    if (thumbnail == NULL) {
        return;
    }
    pthread_mutex_lock(&thumbnail->lock);
    if (data != NULL) {
        CFRetain(data);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(thumbnail->representationData);
    ql_release_if_nonnull(thumbnail->representationURL);
    ql_release_if_nonnull(thumbnail->representationUTI);
    ql_release_if_nonnull(thumbnail->previewProperties);
    ql_release_if_nonnull(thumbnail->properties);
    thumbnail->representationData = data;
    thumbnail->representationURL = NULL;
    thumbnail->representationUTI = NULL;
    thumbnail->previewProperties = NULL;
    thumbnail->properties = properties;
    pthread_mutex_unlock(&thumbnail->lock);
}

void QLThumbnailRequestSetImageAtURL(QLThumbnailRequestRef thumbnail,
                                     CFURLRef url,
                                     CFDictionaryRef properties) {
    if (thumbnail == NULL) {
        return;
    }
    pthread_mutex_lock(&thumbnail->lock);
    if (url != NULL) {
        CFRetain(url);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(thumbnail->representationData);
    ql_release_if_nonnull(thumbnail->representationURL);
    ql_release_if_nonnull(thumbnail->representationUTI);
    ql_release_if_nonnull(thumbnail->previewProperties);
    ql_release_if_nonnull(thumbnail->properties);
    thumbnail->representationData = NULL;
    thumbnail->representationURL = url;
    thumbnail->representationUTI = NULL;
    thumbnail->previewProperties = NULL;
    thumbnail->properties = properties;
    pthread_mutex_unlock(&thumbnail->lock);
}

void QLThumbnailRequestSetThumbnailWithDataRepresentation(QLThumbnailRequestRef thumbnail,
                                                          CFDataRef data,
                                                          CFStringRef contentTypeUTI,
                                                          CFDictionaryRef previewProperties,
                                                          CFDictionaryRef properties) {
    if (thumbnail == NULL) {
        return;
    }
    pthread_mutex_lock(&thumbnail->lock);
    if (data != NULL) {
        CFRetain(data);
    }
    if (contentTypeUTI != NULL) {
        CFRetain(contentTypeUTI);
    }
    if (previewProperties != NULL) {
        CFRetain(previewProperties);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(thumbnail->representationData);
    ql_release_if_nonnull(thumbnail->representationURL);
    ql_release_if_nonnull(thumbnail->representationUTI);
    ql_release_if_nonnull(thumbnail->previewProperties);
    ql_release_if_nonnull(thumbnail->properties);
    thumbnail->representationData = data;
    thumbnail->representationURL = NULL;
    thumbnail->representationUTI = contentTypeUTI;
    thumbnail->previewProperties = previewProperties;
    thumbnail->properties = properties;
    pthread_mutex_unlock(&thumbnail->lock);
}

void QLThumbnailRequestSetThumbnailWithURLRepresentation(QLThumbnailRequestRef thumbnail,
                                                         CFURLRef url,
                                                         CFStringRef contentTypeUTI,
                                                         CFDictionaryRef previewProperties,
                                                         CFDictionaryRef properties) {
    if (thumbnail == NULL) {
        return;
    }
    pthread_mutex_lock(&thumbnail->lock);
    if (url != NULL) {
        CFRetain(url);
    }
    if (contentTypeUTI != NULL) {
        CFRetain(contentTypeUTI);
    }
    if (previewProperties != NULL) {
        CFRetain(previewProperties);
    }
    if (properties != NULL) {
        CFRetain(properties);
    }
    ql_release_if_nonnull(thumbnail->representationData);
    ql_release_if_nonnull(thumbnail->representationURL);
    ql_release_if_nonnull(thumbnail->representationUTI);
    ql_release_if_nonnull(thumbnail->previewProperties);
    ql_release_if_nonnull(thumbnail->properties);
    thumbnail->representationData = NULL;
    thumbnail->representationURL = url;
    thumbnail->representationUTI = contentTypeUTI;
    thumbnail->previewProperties = previewProperties;
    thumbnail->properties = properties;
    pthread_mutex_unlock(&thumbnail->lock);
}
