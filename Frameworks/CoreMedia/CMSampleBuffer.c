/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMSampleBuffer.h>
#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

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

static pthread_once_t g_sb_once = PTHREAD_ONCE_INIT;
static CFTypeID g_sb_type_id = _kCFRuntimeNotATypeID;

static void sb_finalize(CFTypeRef cf) {
    struct opaqueCMSampleBuffer *sb = (struct opaqueCMSampleBuffer *)(uintptr_t)cf;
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
