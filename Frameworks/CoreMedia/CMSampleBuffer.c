/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMSampleBuffer.h>
#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* --- Thread-safe CMAttachment storage for CMAttachmentBearerRef --- */

typedef struct {
    const void *target;
    CFMutableDictionaryRef prop;
    CFMutableDictionaryRef noprop;
} CMAttachmentEntry;

static pthread_mutex_t g_att_mutex = PTHREAD_MUTEX_INITIALIZER;
static CMAttachmentEntry *g_att_entries = NULL;
static size_t g_att_count = 0;
static size_t g_att_cap = 0;

static CMAttachmentEntry *att_find_locked(const void *target) {
    for (size_t i = 0; i < g_att_count; i++) {
        if (g_att_entries[i].target == target) {
            return &g_att_entries[i];
        }
    }
    return NULL;
}

static CMAttachmentEntry *att_get_or_create_locked(const void *target) {
    CMAttachmentEntry *e = att_find_locked(target);
    if (e) return e;
    if (g_att_count == g_att_cap) {
        size_t new_cap = g_att_cap ? g_att_cap * 2 : 16;
        CMAttachmentEntry *ne = (CMAttachmentEntry *)realloc(
            g_att_entries, new_cap * sizeof(CMAttachmentEntry));
        if (!ne) return NULL;
        g_att_entries = ne;
        g_att_cap = new_cap;
    }
    e = &g_att_entries[g_att_count++];
    e->target = target;
    e->prop = NULL;
    e->noprop = NULL;
    return e;
}

static void att_erase_locked(const void *target) {
    for (size_t i = 0; i < g_att_count; i++) {
        if (g_att_entries[i].target == target) {
            if (g_att_entries[i].prop) CFRelease(g_att_entries[i].prop);
            if (g_att_entries[i].noprop) CFRelease(g_att_entries[i].noprop);
            g_att_entries[i] = g_att_entries[g_att_count - 1];
            g_att_count--;
            return;
        }
    }
}

void _CMRemoveAllAttachmentsForBearer(CFTypeRef target) {
    if (!target) return;
    pthread_mutex_lock(&g_att_mutex);
    att_erase_locked(target);
    pthread_mutex_unlock(&g_att_mutex);
}

void CMSetAttachment(
    CMAttachmentBearerRef target,
    CFStringRef key,
    CFTypeRef value,
    CMAttachmentMode attachmentMode)
{
    if (!target || !key) return;
    if (attachmentMode != kCMAttachmentMode_ShouldNotPropagate &&
        attachmentMode != kCMAttachmentMode_ShouldPropagate) {
        return;
    }
    pthread_mutex_lock(&g_att_mutex);
    CMAttachmentEntry *e = att_get_or_create_locked(target);
    if (!e) {
        pthread_mutex_unlock(&g_att_mutex);
        return;
    }
    if (e->prop) CFDictionaryRemoveValue(e->prop, key);
    if (e->noprop) CFDictionaryRemoveValue(e->noprop, key);
    if (value) {
        CFMutableDictionaryRef *dst = (attachmentMode == kCMAttachmentMode_ShouldPropagate)
            ? &e->prop : &e->noprop;
        if (!*dst) {
            *dst = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 0,
                &kCFTypeDictionaryKeyCallBacks,
                &kCFTypeDictionaryValueCallBacks);
        }
        if (*dst) {
            CFDictionarySetValue(*dst, key, value);
        }
    }
    pthread_mutex_unlock(&g_att_mutex);
}

CFTypeRef CMGetAttachment(
    CMAttachmentBearerRef target,
    CFStringRef key,
    CMAttachmentMode *attachmentModeOut)
{
    if (!target || !key) return NULL;
    CFTypeRef result = NULL;
    CMAttachmentMode mode = kCMAttachmentMode_ShouldNotPropagate;
    pthread_mutex_lock(&g_att_mutex);
    CMAttachmentEntry *e = att_find_locked(target);
    if (e) {
        if (e->prop && CFDictionaryGetValueIfPresent(e->prop, key, (const void **)&result)) {
            mode = kCMAttachmentMode_ShouldPropagate;
        } else if (e->noprop && CFDictionaryGetValueIfPresent(e->noprop, key, (const void **)&result)) {
            mode = kCMAttachmentMode_ShouldNotPropagate;
        }
    }
    pthread_mutex_unlock(&g_att_mutex);
    if (result && attachmentModeOut) *attachmentModeOut = mode;
    return result;
}

void CMRemoveAttachment(CMAttachmentBearerRef target, CFStringRef key) {
    if (!target || !key) return;
    pthread_mutex_lock(&g_att_mutex);
    CMAttachmentEntry *e = att_find_locked(target);
    if (e) {
        if (e->prop) CFDictionaryRemoveValue(e->prop, key);
        if (e->noprop) CFDictionaryRemoveValue(e->noprop, key);
    }
    pthread_mutex_unlock(&g_att_mutex);
}

void CMRemoveAllAttachments(CMAttachmentBearerRef target) {
    _CMRemoveAllAttachmentsForBearer(target);
}

CFDictionaryRef CMCopyDictionaryOfAttachments(
    CFAllocatorRef allocator,
    CMAttachmentBearerRef target,
    CMAttachmentMode attachmentMode)
{
    if (!target) return NULL;
    if (attachmentMode != kCMAttachmentMode_ShouldNotPropagate &&
        attachmentMode != kCMAttachmentMode_ShouldPropagate) {
        return NULL;
    }
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFDictionaryRef copy = NULL;
    pthread_mutex_lock(&g_att_mutex);
    CMAttachmentEntry *e = att_find_locked(target);
    if (e) {
        CFMutableDictionaryRef src = (attachmentMode == kCMAttachmentMode_ShouldPropagate)
            ? e->prop : e->noprop;
        if (src && CFDictionaryGetCount(src) > 0) {
            copy = CFDictionaryCreateCopy(alloc, src);
        }
    }
    pthread_mutex_unlock(&g_att_mutex);
    return copy;
}

typedef struct {
    CMAttachmentBearerRef target;
    CMAttachmentMode mode;
} CMSetAttCtx;

static void cm_set_att_applier(const void *key, const void *value, void *context) {
    CMSetAttCtx *ctx = (CMSetAttCtx *)context;
    CMSetAttachment(ctx->target, (CFStringRef)key, (CFTypeRef)value, ctx->mode);
}

void CMSetAttachments(
    CMAttachmentBearerRef target,
    CFDictionaryRef theAttachments,
    CMAttachmentMode attachmentMode)
{
    if (!target || !theAttachments) return;
    CMSetAttCtx ctx = { target, attachmentMode };
    CFDictionaryApplyFunction(theAttachments, cm_set_att_applier, &ctx);
}

void CMPropagateAttachments(
    CMAttachmentBearerRef source,
    CMAttachmentBearerRef destination)
{
    if (!source || !destination) return;
    CFDictionaryRef prop = CMCopyDictionaryOfAttachments(
        kCFAllocatorDefault, source, kCMAttachmentMode_ShouldPropagate);
    if (!prop) return;
    CMSetAttachments(destination, prop, kCMAttachmentMode_ShouldPropagate);
    CFRelease(prop);
}

/* --- CMSampleBuffer --- */

const CMSampleTimingInfo kCMTimingInfoInvalid = {
    { 0, 0, 0, 0 },
    { 0, 0, 0, 0 },
    { 0, 0, 0, 0 }
};

struct opaqueCMSampleBuffer {
    CFRuntimeBase _base;
    CMBlockBufferRef data_buffer;
    CVImageBufferRef image_buffer;
    CMFormatDescriptionRef format_desc;
    CMItemCount num_samples;

    CMItemCount num_timing;
    CMSampleTimingInfo *timings;

    CMItemCount num_sizes;
    size_t *sizes;

    Boolean data_ready;
    Boolean is_valid;
    CMSampleBufferMakeDataReadyCallback ready_cb;
    void *ready_refcon;
    CFMutableArrayRef sample_attachments;
};

const CFStringRef kCMSampleAttachmentKey_NotSync                    = CFSTR("NotSync");
const CFStringRef kCMSampleAttachmentKey_PartialSync                = CFSTR("PartialSync");
const CFStringRef kCMSampleAttachmentKey_HasRedundantCoding         = CFSTR("HasRedundantCoding");
const CFStringRef kCMSampleAttachmentKey_IsDependedOnByOthers       = CFSTR("IsDependedOnByOthers");
const CFStringRef kCMSampleAttachmentKey_DependsOnOthers            = CFSTR("DependsOnOthers");
const CFStringRef kCMSampleAttachmentKey_EarlierDisplayTimesAllowed = CFSTR("EarlierDisplayTimesAllowed");
const CFStringRef kCMSampleAttachmentKey_DisplayImmediately         = CFSTR("DisplayImmediately");
const CFStringRef kCMSampleAttachmentKey_DoNotDisplay               = CFSTR("DoNotDisplay");
const CFStringRef kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding =
    CFSTR("ResetDecoderBeforeDecoding");

static pthread_once_t g_sb_once = PTHREAD_ONCE_INIT;
static CFTypeID g_sb_type_id = _kCFRuntimeNotATypeID;

static void sb_finalize(CFTypeRef cf) {
    struct opaqueCMSampleBuffer *sb = (struct opaqueCMSampleBuffer *)(uintptr_t)cf;
    _CMRemoveAllAttachmentsForBearer(cf);
    if (sb->data_buffer) CFRelease(sb->data_buffer);
    if (sb->image_buffer) CFRelease(sb->image_buffer);
    if (sb->format_desc) CFRelease(sb->format_desc);
    if (sb->sample_attachments) CFRelease(sb->sample_attachments);
    free(sb->timings);
    free(sb->sizes);
}

static const CFRuntimeClass g_sb_class = {
    0, "CMSampleBuffer", NULL, NULL, sb_finalize, NULL, NULL, NULL, NULL
};

static void sb_init_type(void) {
    g_sb_type_id = _CFRuntimeRegisterClass(&g_sb_class);
}

CFTypeID CMSampleBufferGetTypeID(void) {
    pthread_once(&g_sb_once, sb_init_type);
    return g_sb_type_id;
}

OSStatus CMSampleBufferCreate(
    CFAllocatorRef allocator,
    CMBlockBufferRef dataBuffer,
    Boolean dataReady,
    CMSampleBufferMakeDataReadyCallback makeDataReadyCallback,
    void *makeDataReadyRefcon,
    CMFormatDescriptionRef formatDescription,
    CMItemCount numSamples,
    CMItemCount numSampleTimingEntries,
    const CMSampleTimingInfo *sampleTimingArray,
    CMItemCount numSampleSizeEntries,
    const size_t *sampleSizeArray,
    CMSampleBufferRef *sampleBufferOut)
{
    if (!sampleBufferOut) return kCMSampleBufferError_RequiredParameterMissing;
    *sampleBufferOut = NULL;
    if (numSamples < 0) return kCMSampleBufferError_InvalidEntryCount;
    if (numSampleTimingEntries != 0 && numSampleTimingEntries != 1 && numSampleTimingEntries != numSamples) {
        return kCMSampleBufferError_InvalidEntryCount;
    }
    if (numSampleTimingEntries > 0 && !sampleTimingArray) {
        return kCMSampleBufferError_RequiredParameterMissing;
    }
    if (numSampleSizeEntries != 0 && numSampleSizeEntries != 1 && numSampleSizeEntries != numSamples) {
        return kCMSampleBufferError_InvalidEntryCount;
    }
    if (numSampleSizeEntries > 0 && !sampleSizeArray) {
        return kCMSampleBufferError_RequiredParameterMissing;
    }

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct opaqueCMSampleBuffer *sb =
        (struct opaqueCMSampleBuffer *)(uintptr_t)_CFRuntimeCreateInstance(
            alloc, CMSampleBufferGetTypeID(),
            sizeof(struct opaqueCMSampleBuffer) - sizeof(CFRuntimeBase), NULL);
    if (!sb) return kCMSampleBufferError_AllocationFailed;

    sb->data_buffer = dataBuffer ? (CMBlockBufferRef)CFRetain(dataBuffer) : NULL;
    sb->image_buffer = NULL;
    sb->format_desc = formatDescription ? (CMFormatDescriptionRef)CFRetain(formatDescription) : NULL;
    sb->num_samples = numSamples;
    sb->data_ready = dataReady;
    sb->is_valid = true;
    sb->ready_cb = makeDataReadyCallback;
    sb->ready_refcon = makeDataReadyRefcon;
    sb->num_timing = 0;
    sb->timings = NULL;
    sb->num_sizes = 0;
    sb->sizes = NULL;
    sb->sample_attachments = NULL;

    if (numSampleTimingEntries > 0) {
        sb->timings = (CMSampleTimingInfo *)malloc(sizeof(CMSampleTimingInfo) * (size_t)numSampleTimingEntries);
        if (!sb->timings) { CFRelease(sb); return kCMSampleBufferError_AllocationFailed; }
        memcpy(sb->timings, sampleTimingArray, sizeof(CMSampleTimingInfo) * (size_t)numSampleTimingEntries);
        sb->num_timing = numSampleTimingEntries;
    }
    if (numSampleSizeEntries > 0) {
        sb->sizes = (size_t *)malloc(sizeof(size_t) * (size_t)numSampleSizeEntries);
        if (!sb->sizes) { CFRelease(sb); return kCMSampleBufferError_AllocationFailed; }
        memcpy(sb->sizes, sampleSizeArray, sizeof(size_t) * (size_t)numSampleSizeEntries);
        sb->num_sizes = numSampleSizeEntries;
    }

    *sampleBufferOut = sb;
    return noErr;
}

OSStatus CMSampleBufferCreateReady(
    CFAllocatorRef allocator,
    CMBlockBufferRef dataBuffer,
    CMFormatDescriptionRef formatDescription,
    CMItemCount numSamples,
    CMItemCount numSampleTimingEntries,
    const CMSampleTimingInfo *sampleTimingArray,
    CMItemCount numSampleSizeEntries,
    const size_t *sampleSizeArray,
    CMSampleBufferRef *sampleBufferOut)
{
    return CMSampleBufferCreate(
        allocator, dataBuffer, true, NULL, NULL, formatDescription,
        numSamples, numSampleTimingEntries, sampleTimingArray,
        numSampleSizeEntries, sampleSizeArray, sampleBufferOut);
}

OSStatus CMSampleBufferCreateForImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    Boolean dataReady,
    CMSampleBufferMakeDataReadyCallback makeDataReadyCallback,
    void *makeDataReadyRefcon,
    CMVideoFormatDescriptionRef formatDescription,
    const CMSampleTimingInfo *sampleTiming,
    CMSampleBufferRef *sampleBufferOut)
{
    if (!imageBuffer || !formatDescription || !sampleTiming || !sampleBufferOut) {
        return kCMSampleBufferError_RequiredParameterMissing;
    }
    *sampleBufferOut = NULL;
    CMSampleBufferRef sb = NULL;
    OSStatus st = CMSampleBufferCreate(
        allocator, NULL, dataReady, makeDataReadyCallback, makeDataReadyRefcon,
        formatDescription, 1, 1, sampleTiming, 0, NULL, &sb);
    if (st != noErr) return st;
    sb->image_buffer = (CVImageBufferRef)CFRetain(imageBuffer);
    *sampleBufferOut = sb;
    return noErr;
}

OSStatus CMSampleBufferCreateReadyWithImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    CMVideoFormatDescriptionRef formatDescription,
    const CMSampleTimingInfo *sampleTiming,
    CMSampleBufferRef *sampleBufferOut)
{
    return CMSampleBufferCreateForImageBuffer(
        allocator, imageBuffer, true, NULL, NULL,
        formatDescription, sampleTiming, sampleBufferOut);
}

OSStatus CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
    CMSampleBufferRef sbuf,
    size_t *bufferListSizeNeededOut,
    AudioBufferList *bufferListOut,
    size_t bufferListSize,
    CFAllocatorRef blockBufferStructureAllocator,
    CFAllocatorRef blockBufferBlockAllocator,
    uint32_t flags,
    CMBlockBufferRef *blockBufferOut)
{
    if (!sbuf) return kCMSampleBufferError_RequiredParameterMissing;
    if (!sbuf->is_valid) return kCMSampleBufferError_Invalidated;
    if (!sbuf->format_desc || CMFormatDescriptionGetMediaType(sbuf->format_desc) != kCMMediaType_Audio) {
        return kCMSampleBufferError_InvalidMediaTypeForOperation;
    }
    const AudioStreamBasicDescription *asbd =
        CMAudioFormatDescriptionGetStreamBasicDescription(sbuf->format_desc);
    if (!asbd) return kCMSampleBufferError_InvalidMediaFormat;

    bool non_interleaved = (asbd->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 num_buffers = non_interleaved
        ? (asbd->mChannelsPerFrame ? asbd->mChannelsPerFrame : 1)
        : 1;
    size_t needed = offsetof(AudioBufferList, mBuffers) + (size_t)num_buffers * sizeof(AudioBuffer);
    if (bufferListSizeNeededOut) *bufferListSizeNeededOut = needed;

    if (!bufferListOut) {
        return noErr;
    }
    if (bufferListSize < needed) {
        return kCMSampleBufferError_ArrayTooSmall;
    }
    if (!sbuf->data_buffer) {
        return kCMSampleBufferError_BufferNotReady;
    }

    CMBlockBufferFlags bb_flags = 0;
    if (flags & kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment) {
        char *probe_ptr = NULL;
        size_t len_at_off = 0;
        size_t total_len = 0;
        if (CMBlockBufferGetDataPointer(sbuf->data_buffer, 0, &len_at_off, &total_len, &probe_ptr) != kCMBlockBufferNoErr ||
            len_at_off < total_len || (((uintptr_t)probe_ptr) & 15U) != 0) {
            bb_flags |= kCMBlockBufferAlwaysCopyDataFlag;
        }
    }

    CMBlockBufferRef contig = NULL;
    OSStatus st = CMBlockBufferCreateContiguous(
        blockBufferStructureAllocator,
        sbuf->data_buffer,
        blockBufferBlockAllocator,
        NULL,
        0,
        0,
        bb_flags,
        &contig);
    if (st != kCMBlockBufferNoErr) return st;

    char *data_ptr = NULL;
    size_t total_len = 0;
    if (CMBlockBufferGetDataLength(contig) > 0) {
        st = CMBlockBufferGetDataPointer(contig, 0, NULL, &total_len, &data_ptr);
        if (st != kCMBlockBufferNoErr) {
            CFRelease(contig);
            return st;
        }
    }

    bufferListOut->mNumberBuffers = num_buffers;
    if (!non_interleaved) {
        bufferListOut->mBuffers[0].mNumberChannels = asbd->mChannelsPerFrame ? asbd->mChannelsPerFrame : 1;
        bufferListOut->mBuffers[0].mDataByteSize = (UInt32)total_len;
        bufferListOut->mBuffers[0].mData = data_ptr;
    } else {
        size_t per_ch = num_buffers ? (total_len / num_buffers) : 0;
        for (UInt32 i = 0; i < num_buffers; i++) {
            bufferListOut->mBuffers[i].mNumberChannels = 1;
            bufferListOut->mBuffers[i].mDataByteSize = (UInt32)per_ch;
            bufferListOut->mBuffers[i].mData = data_ptr ? (data_ptr + (size_t)i * per_ch) : NULL;
        }
    }

    if (blockBufferOut) {
        *blockBufferOut = contig;
    } else {
        CFRelease(contig);
    }
    return noErr;
}

CMBlockBufferRef CMSampleBufferGetDataBuffer(CMSampleBufferRef sbuf) {
    return (sbuf && sbuf->is_valid) ? sbuf->data_buffer : NULL;
}

CVImageBufferRef CMSampleBufferGetImageBuffer(CMSampleBufferRef sbuf) {
    return (sbuf && sbuf->is_valid) ? sbuf->image_buffer : NULL;
}

CMFormatDescriptionRef CMSampleBufferGetFormatDescription(CMSampleBufferRef sbuf) {
    return (sbuf && sbuf->is_valid) ? sbuf->format_desc : NULL;
}

CMItemCount CMSampleBufferGetNumSamples(CMSampleBufferRef sbuf) {
    return (sbuf && sbuf->is_valid) ? sbuf->num_samples : 0;
}

CMTime CMSampleBufferGetPresentationTimeStamp(CMSampleBufferRef sbuf) {
    if (!sbuf || !sbuf->is_valid || sbuf->num_timing == 0) return kCMTimeInvalid;
    return sbuf->timings[0].presentationTimeStamp;
}

CMTime CMSampleBufferGetDuration(CMSampleBufferRef sbuf) {
    if (!sbuf || !sbuf->is_valid || sbuf->num_timing == 0) return kCMTimeInvalid;
    if (sbuf->num_timing == 1) {
        if (sbuf->num_samples <= 1) return sbuf->timings[0].duration;
        if (!CMTIME_IS_NUMERIC(sbuf->timings[0].duration)) return sbuf->timings[0].duration;
        return CMTimeMultiply(sbuf->timings[0].duration, (int32_t)sbuf->num_samples);
    }
    CMTime total = kCMTimeZero;
    for (CMItemCount i = 0; i < sbuf->num_timing; i++) {
        total = CMTimeAdd(total, sbuf->timings[i].duration);
    }
    return total;
}

CMTime CMSampleBufferGetOutputDuration(CMSampleBufferRef sbuf) {
    return CMSampleBufferGetDuration(sbuf);
}

CMTime CMSampleBufferGetDecodeTimeStamp(CMSampleBufferRef sbuf) {
    if (!sbuf || !sbuf->is_valid || sbuf->num_timing == 0) return kCMTimeInvalid;
    return sbuf->timings[0].decodeTimeStamp;
}

size_t CMSampleBufferGetSampleSize(CMSampleBufferRef sbuf, CMItemIndex sampleIndex) {
    if (!sbuf || !sbuf->is_valid || sampleIndex < 0 || sampleIndex >= sbuf->num_samples) return 0;
    if (sbuf->num_sizes == 1) return sbuf->sizes[0];
    if (sbuf->num_sizes == sbuf->num_samples) return sbuf->sizes[sampleIndex];
    return 0;
}

size_t CMSampleBufferGetTotalSampleSize(CMSampleBufferRef sbuf) {
    if (!sbuf || !sbuf->is_valid) return 0;
    if (sbuf->num_sizes == 1) return sbuf->sizes[0] * (size_t)sbuf->num_samples;
    if (sbuf->num_sizes > 1) {
        size_t sum = 0;
        for (CMItemCount i = 0; i < sbuf->num_sizes; i++) sum += sbuf->sizes[i];
        return sum;
    }
    if (sbuf->data_buffer) return CMBlockBufferGetDataLength(sbuf->data_buffer);
    return 0;
}

OSStatus CMSampleBufferGetSampleTimingInfo(
    CMSampleBufferRef sbuf,
    CMItemIndex sampleIndex,
    CMSampleTimingInfo *timingInfoOut)
{
    if (!sbuf || !timingInfoOut) return kCMSampleBufferError_RequiredParameterMissing;
    if (!sbuf->is_valid) return kCMSampleBufferError_Invalidated;
    if (sampleIndex < 0 || sampleIndex >= sbuf->num_samples) {
        return kCMSampleBufferError_SampleIndexOutOfRange;
    }
    if (sbuf->num_timing == 0) return kCMSampleBufferError_BufferHasNoSampleTimingInfo;
    if (sbuf->num_timing == 1) {
        CMSampleTimingInfo info = sbuf->timings[0];
        if (sampleIndex > 0 && CMTIME_IS_NUMERIC(info.duration)) {
            CMTime offset = CMTimeMultiply(info.duration, (int32_t)sampleIndex);
            if (CMTIME_IS_NUMERIC(info.presentationTimeStamp)) {
                info.presentationTimeStamp = CMTimeAdd(info.presentationTimeStamp, offset);
            }
            if (CMTIME_IS_NUMERIC(info.decodeTimeStamp)) {
                info.decodeTimeStamp = CMTimeAdd(info.decodeTimeStamp, offset);
            }
        }
        *timingInfoOut = info;
        return noErr;
    }
    *timingInfoOut = sbuf->timings[sampleIndex];
    return noErr;
}

Boolean CMSampleBufferIsValid(CMSampleBufferRef sbuf) {
    return sbuf ? sbuf->is_valid : false;
}

OSStatus CMSampleBufferInvalidate(CMSampleBufferRef sbuf) {
    if (!sbuf) return kCMSampleBufferError_RequiredParameterMissing;
    sbuf->is_valid = false;
    return noErr;
}

Boolean CMSampleBufferDataIsReady(CMSampleBufferRef sbuf) {
    return (sbuf && sbuf->is_valid) ? sbuf->data_ready : false;
}

OSStatus CMSampleBufferSetDataReady(CMSampleBufferRef sbuf) {
    if (!sbuf) return kCMSampleBufferError_RequiredParameterMissing;
    if (!sbuf->is_valid) return kCMSampleBufferError_Invalidated;
    sbuf->data_ready = true;
    return noErr;
}

CFArrayRef CMSampleBufferGetSampleAttachmentsArray(
    CMSampleBufferRef sbuf,
    Boolean createIfNecessary)
{
    if (!sbuf || !sbuf->is_valid) return NULL;
    if (!sbuf->sample_attachments && createIfNecessary) {
        CMItemCount count = sbuf->num_samples > 0 ? sbuf->num_samples : 1;
        CFMutableArrayRef arr = CFArrayCreateMutable(
            kCFAllocatorDefault, (CFIndex)count, &kCFTypeArrayCallBacks);
        if (!arr) return NULL;
        for (CMItemCount i = 0; i < count; i++) {
            CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 0,
                &kCFTypeDictionaryKeyCallBacks,
                &kCFTypeDictionaryValueCallBacks);
            if (!dict) {
                CFRelease(arr);
                return NULL;
            }
            CFArrayAppendValue(arr, dict);
            CFRelease(dict);
        }
        sbuf->sample_attachments = arr;
    }
    return sbuf->sample_attachments;
}
