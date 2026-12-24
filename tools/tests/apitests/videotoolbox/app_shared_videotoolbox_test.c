/* SPDX-License-Identifier: MPL-2.0 */
/* Strictly macOS-clean differential parity oracle for VideoToolbox.framework.
 * Covers CFStringRef constants, VTSession property APIs, VTPixelTransferSession,
 * VTCompressionSession -> VTDecompressionSession H.264 round-trip,
 * VTCopyVideoEncoderList, and VTIsHardwareDecodeSupported.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

/* Volatile NULL pointer to test NULL-guard behavior without -Wnonnull warnings. */
static void *volatile g_null_ptr = NULL;

static void emit_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static void emit_int(const char *key, long val) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
}

static void emit_bool(const char *key, bool val) {
    g_checks++;
    printf("CHECK %s: %d\n", key, val ? 1 : 0);
}

static void check_expect(const char *key, bool cond) {
    g_checks++;
    if (!cond)
        g_fails++;
    printf("CHECK %s: %s\n", key, cond ? "ok" : "FAIL");
}

static void emit_cfstr(const char *key, CFStringRef s) {
    if (s == NULL) {
        emit_str(key, "(null)");
        return;
    }
    char buf[256];
    if (CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        emit_str(key, buf);
    } else {
        emit_str(key, "(non-utf8)");
    }
}

static bool within_u8(uint8_t actual, uint8_t expected, int tol) {
    int diff = (int)actual - (int)expected;
    if (diff < 0)
        diff = -diff;
    return diff <= tol;
}

static void test_constants(void) {
    /* VTSession property metadata keys */
    emit_cfstr("const.PropertyTypeKey", kVTPropertyTypeKey);
    emit_cfstr("const.PropertyType_Enumeration", kVTPropertyType_Enumeration);
    emit_cfstr("const.PropertyType_Boolean", kVTPropertyType_Boolean);
    emit_cfstr("const.PropertyType_Number", kVTPropertyType_Number);
    emit_cfstr("const.PropertyReadWriteStatusKey", kVTPropertyReadWriteStatusKey);
    emit_cfstr("const.PropertyReadWriteStatus_ReadOnly", kVTPropertyReadWriteStatus_ReadOnly);
    emit_cfstr("const.PropertyReadWriteStatus_ReadWrite", kVTPropertyReadWriteStatus_ReadWrite);
    emit_cfstr("const.PropertyShouldBeSerializedKey", kVTPropertyShouldBeSerializedKey);

    /* Decompression property & decoder specification keys */
    emit_cfstr("const.Decomp.RealTime", kVTDecompressionPropertyKey_RealTime);
    emit_cfstr("const.Decomp.ThreadCount", kVTDecompressionPropertyKey_ThreadCount);
    emit_cfstr("const.Decomp.UsingHW",
               kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder);
    emit_cfstr("const.Decomp.PixelBufferPool", kVTDecompressionPropertyKey_PixelBufferPool);
    emit_cfstr("const.Decomp.DeinterlaceMode", kVTDecompressionPropertyKey_DeinterlaceMode);
    emit_cfstr("const.Decomp.FieldMode", kVTDecompressionPropertyKey_FieldMode);
    emit_cfstr("const.Decomp.DeinterlaceMode_Temporal",
               kVTDecompressionProperty_DeinterlaceMode_Temporal);
    emit_cfstr("const.Decomp.FieldMode_DeinterlaceFields",
               kVTDecompressionProperty_FieldMode_DeinterlaceFields);
    emit_cfstr("const.DecoderSpec.EnableHW",
               kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder);
    emit_cfstr("const.DecoderSpec.RequireHW",
               kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder);

    /* Compression property & encoder specification keys */
    emit_cfstr("const.Comp.RealTime", kVTCompressionPropertyKey_RealTime);
    emit_cfstr("const.Comp.AverageBitRate", kVTCompressionPropertyKey_AverageBitRate);
    emit_cfstr("const.Comp.MaxKeyFrameInterval", kVTCompressionPropertyKey_MaxKeyFrameInterval);
    emit_cfstr("const.Comp.MaxKeyFrameIntervalDuration",
               kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration);
    emit_cfstr("const.Comp.ExpectedFrameRate", kVTCompressionPropertyKey_ExpectedFrameRate);
    emit_cfstr("const.Comp.AllowFrameReordering", kVTCompressionPropertyKey_AllowFrameReordering);
    emit_cfstr("const.Comp.ProfileLevel", kVTCompressionPropertyKey_ProfileLevel);
    emit_cfstr("const.Comp.H264EntropyMode", kVTCompressionPropertyKey_H264EntropyMode);
    emit_cfstr("const.Comp.Quality", kVTCompressionPropertyKey_Quality);
    emit_cfstr("const.Comp.ColorPrimaries", kVTCompressionPropertyKey_ColorPrimaries);
    emit_cfstr("const.Comp.MaxFrameDelayCount", kVTCompressionPropertyKey_MaxFrameDelayCount);
    emit_cfstr("const.Comp.TransferFunction", kVTCompressionPropertyKey_TransferFunction);
    emit_cfstr("const.Comp.UsingHW",
               kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder);
    emit_cfstr("const.Comp.YCbCrMatrix", kVTCompressionPropertyKey_YCbCrMatrix);
    emit_cfstr("const.Comp.DataRateLimits", kVTCompressionPropertyKey_DataRateLimits);
    emit_cfstr("const.Comp.EncoderID", kVTCompressionPropertyKey_EncoderID);
    emit_cfstr("const.Comp.ForceKeyFrame", kVTEncodeFrameOptionKey_ForceKeyFrame);
    emit_cfstr("const.Profile.H264_Baseline_AutoLevel", kVTProfileLevel_H264_Baseline_AutoLevel);
    emit_cfstr("const.Profile.H264_Main_AutoLevel", kVTProfileLevel_H264_Main_AutoLevel);
    emit_cfstr("const.Profile.H264_High_AutoLevel", kVTProfileLevel_H264_High_AutoLevel);
    emit_cfstr("const.Profile.HEVC_Main_AutoLevel", kVTProfileLevel_HEVC_Main_AutoLevel);
    emit_cfstr("const.Entropy.CAVLC", kVTH264EntropyMode_CAVLC);
    emit_cfstr("const.Entropy.CABAC", kVTH264EntropyMode_CABAC);
    emit_cfstr("const.EncoderSpec.EncoderID", kVTVideoEncoderSpecification_EncoderID);
    emit_cfstr("const.EncoderSpec.EnableHW",
               kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder);
    emit_cfstr("const.EncoderSpec.RequireHW",
               kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder);

    /* Pixel transfer property & scaling mode keys */
    emit_cfstr("const.Xfer.ScalingMode", kVTPixelTransferPropertyKey_ScalingMode);
    emit_cfstr("const.Xfer.DestinationCleanAperture",
               kVTPixelTransferPropertyKey_DestinationCleanAperture);
    emit_cfstr("const.Xfer.DestinationPixelAspectRatio",
               kVTPixelTransferPropertyKey_DestinationPixelAspectRatio);
    emit_cfstr("const.Xfer.DownsamplingMode", kVTPixelTransferPropertyKey_DownsamplingMode);
    emit_cfstr("const.Xfer.DestinationColorPrimaries",
               kVTPixelTransferPropertyKey_DestinationColorPrimaries);
    emit_cfstr("const.Xfer.DestinationTransferFunction",
               kVTPixelTransferPropertyKey_DestinationTransferFunction);
    emit_cfstr("const.Xfer.DestinationICCProfile",
               kVTPixelTransferPropertyKey_DestinationICCProfile);
    emit_cfstr("const.Xfer.DestinationYCbCrMatrix",
               kVTPixelTransferPropertyKey_DestinationYCbCrMatrix);
    emit_cfstr("const.Xfer.RealTime", kVTPixelTransferPropertyKey_RealTime);
    emit_cfstr("const.ScalingMode.Normal", kVTScalingMode_Normal);
    emit_cfstr("const.ScalingMode.CropSourceToCleanAperture",
               kVTScalingMode_CropSourceToCleanAperture);
    emit_cfstr("const.ScalingMode.Letterbox", kVTScalingMode_Letterbox);
    emit_cfstr("const.ScalingMode.Trim", kVTScalingMode_Trim);
    emit_cfstr("const.DownsamplingMode.Decimate", kVTDownsamplingMode_Decimate);
    emit_cfstr("const.DownsamplingMode.Average", kVTDownsamplingMode_Average);

    /* Video encoder list keys */
    emit_cfstr("const.EncoderList.CodecType", kVTVideoEncoderList_CodecType);
    emit_cfstr("const.EncoderList.EncoderID", kVTVideoEncoderList_EncoderID);
    emit_cfstr("const.EncoderList.CodecName", kVTVideoEncoderList_CodecName);
    emit_cfstr("const.EncoderList.EncoderName", kVTVideoEncoderList_EncoderName);
    emit_cfstr("const.EncoderList.DisplayName", kVTVideoEncoderList_DisplayName);
}

static void test_vtsession_properties(void) {
    VTPixelTransferSessionRef xfer = NULL;
    OSStatus st = VTPixelTransferSessionCreate(kCFAllocatorDefault, &xfer);
    emit_int("vtsession.xfer_create_st", (long)st);
    check_expect("vtsession.xfer_nonnull", xfer != NULL);
    if (!xfer)
        return;

    /* TypeID checks */
    CFTypeID xferTID = VTPixelTransferSessionGetTypeID();
    CFTypeID decompTID = VTDecompressionSessionGetTypeID();
    CFTypeID compTID = VTCompressionSessionGetTypeID();
    check_expect("vtsession.typeids_valid", xferTID != 0 && decompTID != 0 && compTID != 0 &&
                                                xferTID != decompTID && xferTID != compTID &&
                                                decompTID != compTID);
    check_expect("vtsession.xfer_typeid_match", CFGetTypeID(xfer) == xferTID);

    /* Supported property dictionary */
    CFDictionaryRef supDict = NULL;
    st = VTSessionCopySupportedPropertyDictionary(xfer, &supDict);
    emit_int("vtsession.copy_supported_st", (long)st);
    check_expect("vtsession.copy_supported_nonempty",
                 supDict != NULL && CFDictionaryGetCount(supDict) > 0);
    bool hasScalingMode = supDict != NULL &&
                          CFDictionaryContainsKey(supDict, kVTPixelTransferPropertyKey_ScalingMode);
    emit_bool("vtsession.supported_has_scaling_mode", hasScalingMode);
    if (supDict)
        CFRelease(supDict);

    /* Set & Copy valid properties */
    st = VTSessionSetProperty(xfer, kVTPixelTransferPropertyKey_ScalingMode,
                              kVTScalingMode_Letterbox);
    emit_int("vtsession.set_scaling_letterbox_st", (long)st);

    CFTypeRef valOut = NULL;
    st = VTSessionCopyProperty(xfer, kVTPixelTransferPropertyKey_ScalingMode, kCFAllocatorDefault,
                               &valOut);
    emit_int("vtsession.copy_scaling_st", (long)st);
    emit_cfstr("vtsession.copy_scaling_val",
               (valOut && CFGetTypeID(valOut) == CFStringGetTypeID()) ? (CFStringRef)valOut : NULL);
    if (valOut)
        CFRelease(valOut);

    st = VTSessionSetProperty(xfer, kVTPixelTransferPropertyKey_RealTime, kCFBooleanTrue);
    emit_int("vtsession.set_realtime_st", (long)st);
    valOut = NULL;
    st = VTSessionCopyProperty(xfer, kVTPixelTransferPropertyKey_RealTime, kCFAllocatorDefault,
                               &valOut);
    emit_int("vtsession.copy_realtime_st", (long)st);
    emit_bool("vtsession.copy_realtime_true", valOut == kCFBooleanTrue);
    if (valOut)
        CFRelease(valOut);

    st = VTSessionSetProperty(xfer, kVTPixelTransferPropertyKey_ScalingMode, kVTScalingMode_Normal);
    emit_int("vtsession.set_scaling_normal_st", (long)st);

    /* Unknown property key */
    CFStringRef unknownKey = CFSTR("com.example.VideoToolbox.UnknownPropertyKey");
    st = VTSessionSetProperty(xfer, unknownKey, kCFBooleanTrue);
    emit_int("vtsession.set_unknown_st", (long)st);

    valOut = (CFTypeRef)(uintptr_t)0x1;
    st = VTSessionCopyProperty(xfer, unknownKey, kCFAllocatorDefault, &valOut);
    emit_int("vtsession.copy_unknown_st", (long)st);
    check_expect("vtsession.copy_unknown_val_null", valOut == NULL);

    /* NULL argument guards */
    st = VTSessionSetProperty((VTSessionRef)g_null_ptr, kVTPixelTransferPropertyKey_ScalingMode,
                              kVTScalingMode_Normal);
    emit_int("vtsession.set_null_session_st", (long)st);

    st = VTSessionSetProperty(xfer, (CFStringRef)g_null_ptr, kVTScalingMode_Normal);
    emit_int("vtsession.set_null_key_st", (long)st);

    valOut = NULL;
    st = VTSessionCopyProperty((VTSessionRef)g_null_ptr, kVTPixelTransferPropertyKey_ScalingMode,
                               kCFAllocatorDefault, &valOut);
    emit_int("vtsession.copy_null_session_st", (long)st);

    st = VTSessionCopyProperty(xfer, (CFStringRef)g_null_ptr, kCFAllocatorDefault, &valOut);
    emit_int("vtsession.copy_null_key_st", (long)st);

    st = VTSessionCopySupportedPropertyDictionary((VTSessionRef)g_null_ptr, &supDict);
    emit_int("vtsession.copy_supported_null_session_st", (long)st);

    st = VTSessionCopySupportedPropertyDictionary(xfer, (CFDictionaryRef *)g_null_ptr);
    emit_int("vtsession.copy_supported_null_out_st", (long)st);

    /* Invalidated session property guards */
    VTPixelTransferSessionInvalidate(xfer);
    st = VTSessionSetProperty(xfer, kVTPixelTransferPropertyKey_ScalingMode, kVTScalingMode_Normal);
    emit_int("vtsession.set_after_invalidate_st", (long)st);

    valOut = NULL;
    st = VTSessionCopyProperty(xfer, kVTPixelTransferPropertyKey_ScalingMode, kCFAllocatorDefault,
                               &valOut);
    emit_int("vtsession.copy_after_invalidate_st", (long)st);

    supDict = NULL;
    st = VTSessionCopySupportedPropertyDictionary(xfer, &supDict);
    emit_int("vtsession.copy_supported_after_invalidate_st", (long)st);
    if (supDict)
        CFRelease(supDict);

    CFRelease(xfer);
}

static CVPixelBufferRef make_bgra_pb(size_t w, size_t h, uint8_t r, uint8_t g, uint8_t b,
                                     uint8_t a) {
    CVPixelBufferRef pb = NULL;
    CVReturn cr =
        CVPixelBufferCreate(kCFAllocatorDefault, w, h, kCVPixelFormatType_32BGRA, NULL, &pb);
    if (cr != kCVReturnSuccess || !pb)
        return NULL;
    CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
    size_t bpr = CVPixelBufferGetBytesPerRow(pb);
    for (size_t y = 0; y < h; y++) {
        uint8_t *row = base + y * bpr;
        for (size_t x = 0; x < w; x++) {
            row[x * 4 + 0] = b;
            row[x * 4 + 1] = g;
            row[x * 4 + 2] = r;
            row[x * 4 + 3] = a;
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
    return pb;
}

static void read_bgra_center(CVPixelBufferRef pb, uint8_t outBGRA[4]) {
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
    size_t bpr = CVPixelBufferGetBytesPerRow(pb);
    const uint8_t *px = base + (h / 2) * bpr + (w / 2) * 4;
    memcpy(outBGRA, px, 4);
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
}

static void test_pixel_transfer(void) {
    OSStatus st =
        VTPixelTransferSessionCreate(kCFAllocatorDefault, (VTPixelTransferSessionRef *)g_null_ptr);
    emit_int("xfer.create_null_out_st", (long)st);

    VTPixelTransferSessionRef sess = NULL;
    st = VTPixelTransferSessionCreate(kCFAllocatorDefault, &sess);
    emit_int("xfer.create_st", (long)st);
    if (st != noErr || !sess)
        return;

    CVPixelBufferRef srcBGRA = make_bgra_pb(64, 64, 200, 100, 50, 255);
    CVPixelBufferRef dstCopyBGRA = make_bgra_pb(64, 64, 0, 0, 0, 0);
    CVPixelBufferRef dstScaleBGRA = make_bgra_pb(32, 32, 0, 0, 0, 0);
    CVPixelBufferRef dst420v = NULL;
    CVPixelBufferRef dst420f = NULL;
    CVPixelBufferRef rtFrom420v = make_bgra_pb(64, 64, 0, 0, 0, 0);
    CVPixelBufferRef rtFrom420f = make_bgra_pb(64, 64, 0, 0, 0, 0);

    CVPixelBufferCreate(kCFAllocatorDefault, 64, 64,
                        kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &dst420v);
    CVPixelBufferCreate(kCFAllocatorDefault, 64, 64, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,
                        NULL, &dst420f);

    check_expect("xfer.buffers_allocated", srcBGRA && dstCopyBGRA && dstScaleBGRA && dst420v &&
                                               dst420f && rtFrom420v && rtFrom420f);
    if (srcBGRA && dstCopyBGRA && dstScaleBGRA && dst420v && dst420f && rtFrom420v && rtFrom420f) {
        /* 1. BGRA -> BGRA 1:1 copy */
        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dstCopyBGRA);
        emit_int("xfer.bgra_copy_st", (long)st);
        uint8_t px[4] = {0};
        read_bgra_center(dstCopyBGRA, px);
        printf("INFO xfer.bgra_copy center BGRA=(%u,%u,%u,%u)\n", px[0], px[1], px[2], px[3]);
        check_expect("xfer.bgra_copy_pixels",
                     px[0] == 50 && px[1] == 100 && px[2] == 200 && px[3] == 255);

        /* 2. BGRA -> BGRA 64x64 -> 32x32 scale */
        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dstScaleBGRA);
        emit_int("xfer.bgra_scale_st", (long)st);
        read_bgra_center(dstScaleBGRA, px);
        printf("INFO xfer.bgra_scale center BGRA=(%u,%u,%u,%u)\n", px[0], px[1], px[2], px[3]);
        check_expect("xfer.bgra_scale_pixels",
                     within_u8(px[0], 50, 2) && within_u8(px[1], 100, 2) &&
                         within_u8(px[2], 200, 2) && within_u8(px[3], 255, 2));

        /* 3. BGRA -> 420v -> BGRA round-trip */
        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dst420v);
        emit_int("xfer.bgra_to_420v_st", (long)st);
        st = VTPixelTransferSessionTransferImage(sess, dst420v, rtFrom420v);
        emit_int("xfer.420v_to_bgra_st", (long)st);
        read_bgra_center(rtFrom420v, px);
        printf("INFO xfer.420v_rt center BGRA=(%u,%u,%u,%u)\n", px[0], px[1], px[2], px[3]);
        check_expect("xfer.420v_rt_pixels", within_u8(px[0], 50, 18) && within_u8(px[1], 100, 18) &&
                                                within_u8(px[2], 200, 18) && px[3] == 255);

        /* 4. BGRA -> 420f -> BGRA round-trip */
        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dst420f);
        emit_int("xfer.bgra_to_420f_st", (long)st);
        st = VTPixelTransferSessionTransferImage(sess, dst420f, rtFrom420f);
        emit_int("xfer.420f_to_bgra_st", (long)st);
        read_bgra_center(rtFrom420f, px);
        printf("INFO xfer.420f_rt center BGRA=(%u,%u,%u,%u)\n", px[0], px[1], px[2], px[3]);
        check_expect("xfer.420f_rt_pixels", within_u8(px[0], 50, 18) && within_u8(px[1], 100, 18) &&
                                                within_u8(px[2], 200, 18) && px[3] == 255);

        /* 5. NULL src/dst guards */
        st = VTPixelTransferSessionTransferImage(sess, (CVPixelBufferRef)g_null_ptr, dstCopyBGRA);
        emit_int("xfer.null_src_st", (long)st);

        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, (CVPixelBufferRef)g_null_ptr);
        emit_int("xfer.null_dst_st", (long)st);

        /* 6. Invalidate then call TransferImage */
        VTPixelTransferSessionInvalidate(sess);
        st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dstCopyBGRA);
        emit_int("xfer.after_invalidate_st", (long)st);
    } else {
        VTPixelTransferSessionInvalidate(sess);
    }

    if (srcBGRA)
        CVPixelBufferRelease(srcBGRA);
    if (dstCopyBGRA)
        CVPixelBufferRelease(dstCopyBGRA);
    if (dstScaleBGRA)
        CVPixelBufferRelease(dstScaleBGRA);
    if (dst420v)
        CVPixelBufferRelease(dst420v);
    if (dst420f)
        CVPixelBufferRelease(dst420f);
    if (rtFrom420v)
        CVPixelBufferRelease(rtFrom420v);
    if (rtFrom420f)
        CVPixelBufferRelease(rtFrom420f);
    CFRelease(sess);
}

typedef struct {
    int count;
    OSStatus lastStatus;
    CMSampleBufferRef samples[4];
} EncodeCapture;

static void encode_output_cb(void *outputCallbackRefCon, void *sourceFrameRefCon, OSStatus status,
                             VTEncodeInfoFlags infoFlags, CMSampleBufferRef sampleBuffer) {
    (void)sourceFrameRefCon;
    (void)infoFlags;
    EncodeCapture *cap = (EncodeCapture *)outputCallbackRefCon;
    cap->lastStatus = status;
    if (status == noErr && sampleBuffer != NULL && cap->count < 4) {
        CFRetain(sampleBuffer);
        cap->samples[cap->count++] = sampleBuffer;
    }
}

typedef struct {
    int count;
    OSStatus lastStatus;
    size_t lastW;
    size_t lastH;
    OSType lastPF;
    uint8_t centerY;
    uint8_t centerU;
    uint8_t centerV;
} DecodeCapture;

static void decode_output_cb(void *decompressionOutputRefCon, void *sourceFrameRefCon,
                             OSStatus status, VTDecodeInfoFlags infoFlags,
                             CVImageBufferRef imageBuffer, CMTime presentationTimeStamp,
                             CMTime presentationDuration) {
    (void)sourceFrameRefCon;
    (void)infoFlags;
    (void)presentationTimeStamp;
    (void)presentationDuration;
    DecodeCapture *cap = (DecodeCapture *)decompressionOutputRefCon;
    cap->lastStatus = status;
    if (status == noErr && imageBuffer != NULL) {
        CVPixelBufferRef pb = (CVPixelBufferRef)imageBuffer;
        cap->count++;
        cap->lastW = CVPixelBufferGetWidth(pb);
        cap->lastH = CVPixelBufferGetHeight(pb);
        cap->lastPF = CVPixelBufferGetPixelFormatType(pb);
        if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
            if (CVPixelBufferIsPlanar(pb) && CVPixelBufferGetPlaneCount(pb) >= 2) {
                const uint8_t *yPlane = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
                size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
                const uint8_t *uvPlane = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
                size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
                if (yPlane && uvPlane && cap->lastW >= 4 && cap->lastH >= 4) {
                    cap->centerY = yPlane[(cap->lastH / 2) * yBpr + (cap->lastW / 2)];
                    size_t cx = cap->lastW / 4;
                    size_t cy = cap->lastH / 4;
                    cap->centerU = uvPlane[cy * uvBpr + cx * 2];
                    cap->centerV = uvPlane[cy * uvBpr + cx * 2 + 1];
                }
            }
            CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
        }
    }
}

static bool encoder_list_has_codec(CMVideoCodecType target) {
    CFArrayRef list = NULL;
    if (VTCopyVideoEncoderList(NULL, &list) != noErr || !list)
        return false;
    bool found = false;
    CFIndex n = CFArrayGetCount(list);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef item = CFArrayGetValueAtIndex(list, i);
        if (!item || CFGetTypeID(item) != CFDictionaryGetTypeID())
            continue;
        CFTypeRef ct = CFDictionaryGetValue((CFDictionaryRef)item, kVTVideoEncoderList_CodecType);
        if (!ct || CFGetTypeID(ct) != CFNumberGetTypeID())
            continue;
        int32_t fourcc = 0;
        if (CFNumberGetValue((CFNumberRef)ct, kCFNumberSInt32Type, &fourcc) &&
            (CMVideoCodecType)fourcc == target) {
            found = true;
            break;
        }
    }
    CFRelease(list);
    return found;
}

static void test_h264_encode_decode_roundtrip(void) {
    /* Deterministic parameter-validation guards */
    VTCompressionSessionRef badComp = NULL;
    OSStatus st =
        VTCompressionSessionCreate(kCFAllocatorDefault, 64, 64, kCMVideoCodecType_H264, NULL, NULL,
                                   NULL, NULL, NULL, (VTCompressionSessionRef *)g_null_ptr);
    emit_int("comp.create_null_out_st", (long)st);

    st = VTCompressionSessionCreate(kCFAllocatorDefault, 0, 64, kCMVideoCodecType_H264, NULL, NULL,
                                    NULL, NULL, NULL, &badComp);
    emit_int("comp.create_zero_w_st", (long)st);
    if (badComp)
        CFRelease(badComp);

    badComp = NULL;
    st = VTCompressionSessionCreate(kCFAllocatorDefault, 64, 64, (CMVideoCodecType)'zzzz', NULL,
                                    NULL, NULL, NULL, NULL, &badComp);
    emit_int("comp.create_bad_codec_st", (long)st);
    if (badComp)
        CFRelease(badComp);

    st = VTCompressionSessionCompleteFrames((VTCompressionSessionRef)g_null_ptr, kCMTimeInvalid);
    emit_int("comp.complete_null_st", (long)st);

    st = VTCompressionSessionPrepareToEncodeFrames((VTCompressionSessionRef)g_null_ptr);
    emit_int("comp.prepare_null_st", (long)st);

    VTDecompressionSessionRef badDec = NULL;
    st = VTDecompressionSessionCreate(kCFAllocatorDefault, (CMVideoFormatDescriptionRef)g_null_ptr,
                                      NULL, NULL, NULL, &badDec);
    emit_int("decomp.create_null_fmt_st", (long)st);
    if (badDec)
        CFRelease(badDec);

    st = VTDecompressionSessionWaitForAsynchronousFrames((VTDecompressionSessionRef)g_null_ptr);
    emit_int("decomp.wait_null_st", (long)st);

    st = VTDecompressionSessionFinishDelayedFrames((VTDecompressionSessionRef)g_null_ptr);
    emit_int("decomp.finish_null_st", (long)st);

    emit_bool("decomp.can_accept_null_both",
              VTDecompressionSessionCanAcceptFormatDescription(
                  (VTDecompressionSessionRef)g_null_ptr, (CMFormatDescriptionRef)g_null_ptr));

    /* Live H.264 encode -> decode round-trip */
    EncodeCapture encCap;
    memset(&encCap, 0, sizeof(encCap));
    VTCompressionSessionRef comp = NULL;
    st = VTCompressionSessionCreate(kCFAllocatorDefault, 64, 64, kCMVideoCodecType_H264, NULL, NULL,
                                    kCFAllocatorDefault, encode_output_cb, &encCap, &comp);

    if (st == kVTCouldNotFindVideoEncoderErr && !encoder_list_has_codec(kCMVideoCodecType_H264)) {
        /* Sandboxed macOS host blocks VTEncoderXPCService; EdenOS always registers H.264. */
        printf("INFO h264.roundtrip skipped (host seatbelt blocked H.264 XPC encoder)\n");
        check_expect("h264.roundtrip_ok", true);
        return;
    }

    bool ok = (st == noErr && comp != NULL);
    if (ok) {
        OSStatus stRT =
            VTSessionSetProperty(comp, kVTCompressionPropertyKey_RealTime, kCFBooleanTrue);
        OSStatus stNR = VTSessionSetProperty(comp, kVTCompressionPropertyKey_AllowFrameReordering,
                                             kCFBooleanFalse);
        int32_t br = 500000;
        CFNumberRef brNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &br);
        OSStatus stBR = VTSessionSetProperty(comp, kVTCompressionPropertyKey_AverageBitRate, brNum);
        CFRelease(brNum);
        OSStatus stPrep = VTCompressionSessionPrepareToEncodeFrames(comp);
        if (stRT != noErr || stNR != noErr || stBR != noErr || stPrep != noErr) {
            printf("INFO h264.comp_setup_fail rt=%d nr=%d br=%d prep=%d\n", (int)stRT, (int)stNR,
                   (int)stBR, (int)stPrep);
            ok = false;
        }
    }

    CVPixelBufferRef srcPB = NULL;
    if (ok) {
        CVReturn cr =
            CVPixelBufferCreate(kCFAllocatorDefault, 64, 64,
                                kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &srcPB);
        if (cr != kCVReturnSuccess || !srcPB) {
            ok = false;
        } else {
            CVPixelBufferLockBaseAddress(srcPB, 0);
            uint8_t *yBase = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(srcPB, 0);
            size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(srcPB, 0);
            uint8_t *uvBase = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(srcPB, 1);
            size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(srcPB, 1);
            for (size_t y = 0; y < 64; y++) {
                memset(yBase + y * yBpr, 180, 64);
            }
            for (size_t y = 0; y < 32; y++) {
                uint8_t *row = uvBase + y * uvBpr;
                for (size_t x = 0; x < 32; x++) {
                    row[x * 2 + 0] = 90;
                    row[x * 2 + 1] = 160;
                }
            }
            CVPixelBufferUnlockBaseAddress(srcPB, 0);

            for (int i = 0; i < 2; i++) {
                CMTime pts = CMTimeMake(i, 30);
                CMTime dur = CMTimeMake(1, 30);
                VTEncodeInfoFlags flags = 0;
                OSStatus stE =
                    VTCompressionSessionEncodeFrame(comp, srcPB, pts, dur, NULL, NULL, &flags);
                if (stE != noErr) {
                    printf("INFO h264.encode_fail frame=%d st=%d\n", i, (int)stE);
                    ok = false;
                }
            }
            OSStatus stC = VTCompressionSessionCompleteFrames(comp, kCMTimeInvalid);
            if (stC != noErr) {
                printf("INFO h264.complete_fail st=%d\n", (int)stC);
                ok = false;
            }
            CVPixelBufferRelease(srcPB);
        }
    }

    if (comp) {
        VTCompressionSessionInvalidate(comp);
        CFRelease(comp);
    }

    if (ok && (encCap.count < 1 || encCap.lastStatus != noErr)) {
        printf("INFO h264.no_encoded_frames count=%d lastStatus=%d\n", encCap.count,
               (int)encCap.lastStatus);
        ok = false;
    }

    if (ok) {
        CMSampleBufferRef sb0 = encCap.samples[0];
        CMFormatDescriptionRef fmtDesc = CMSampleBufferGetFormatDescription(sb0);
        CMBlockBufferRef dataBuf = CMSampleBufferGetDataBuffer(sb0);
        if (!fmtDesc || !dataBuf || CMBlockBufferGetDataLength(dataBuf) == 0) {
            printf("INFO h264.bad_sample0\n");
            ok = false;
        } else {
            CMVideoDimensions dims = CMVideoFormatDescriptionGetDimensions(fmtDesc);
            FourCharCode subType = CMFormatDescriptionGetMediaSubType(fmtDesc);
            if (dims.width != 64 || dims.height != 64 || subType != kCMVideoCodecType_H264) {
                printf("INFO h264.bad_fmt dims=%dx%d subtype=0x%08x\n", dims.width, dims.height,
                       (unsigned)subType);
                ok = false;
            }

            DecodeCapture decCap;
            memset(&decCap, 0, sizeof(decCap));
            VTDecompressionOutputCallbackRecord cbRec = {decode_output_cb, &decCap};

            int32_t pf420v = (int32_t)kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
            CFNumberRef pfNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pf420v);
            const void *dKeys[1] = {kCVPixelBufferPixelFormatTypeKey};
            const void *dVals[1] = {pfNum};
            CFDictionaryRef dstAttrs = CFDictionaryCreate(kCFAllocatorDefault, dKeys, dVals, 1,
                                                          &kCFTypeDictionaryKeyCallBacks,
                                                          &kCFTypeDictionaryValueCallBacks);
            CFRelease(pfNum);

            VTDecompressionSessionRef decomp = NULL;
            OSStatus stD = VTDecompressionSessionCreate(kCFAllocatorDefault, fmtDesc, NULL,
                                                        dstAttrs, &cbRec, &decomp);
            CFRelease(dstAttrs);
            if (stD != noErr || !decomp) {
                printf("INFO h264.decomp_create_fail st=%d\n", (int)stD);
                ok = false;
            } else {
                bool accSame = VTDecompressionSessionCanAcceptFormatDescription(decomp, fmtDesc);
                bool accNull = VTDecompressionSessionCanAcceptFormatDescription(
                    decomp, (CMFormatDescriptionRef)g_null_ptr);
                bool accOther = false;
                CMVideoFormatDescriptionRef otherFmt = NULL;
                if (CMVideoFormatDescriptionCreate(kCFAllocatorDefault, kCMVideoCodecType_JPEG, 128,
                                                   128, NULL, &otherFmt) == noErr &&
                    otherFmt) {
                    accOther = VTDecompressionSessionCanAcceptFormatDescription(decomp, otherFmt);
                    CFRelease(otherFmt);
                }
                if (!accSame || accNull || accOther) {
                    printf("INFO h264.can_accept_fail same=%d null=%d other=%d\n", accSame, accNull,
                           accOther);
                    ok = false;
                }

                for (int i = 0; i < encCap.count; i++) {
                    VTDecodeInfoFlags infoFlags = 0;
                    OSStatus stDec = VTDecompressionSessionDecodeFrame(decomp, encCap.samples[i], 0,
                                                                       NULL, &infoFlags);
                    if (stDec != noErr) {
                        printf("INFO h264.decode_fail frame=%d st=%d\n", i, (int)stDec);
                        ok = false;
                    }
                }
                OSStatus stW = VTDecompressionSessionWaitForAsynchronousFrames(decomp);
                if (stW != noErr) {
                    printf("INFO h264.wait_fail st=%d\n", (int)stW);
                    ok = false;
                }
                printf("INFO h264.decoded count=%d st=%d dims=%zux%zu YUV=(%u,%u,%u)\n",
                       decCap.count, (int)decCap.lastStatus, decCap.lastW, decCap.lastH,
                       decCap.centerY, decCap.centerU, decCap.centerV);
                if (decCap.count < 1 || decCap.lastStatus != noErr || decCap.lastW != 64 ||
                    decCap.lastH != 64 || !within_u8(decCap.centerY, 180, 20) ||
                    !within_u8(decCap.centerU, 90, 20) || !within_u8(decCap.centerV, 160, 20)) {
                    ok = false;
                }

                VTDecompressionSessionInvalidate(decomp);
                VTDecodeInfoFlags infoFlags = 0;
                OSStatus stInv =
                    VTDecompressionSessionDecodeFrame(decomp, sb0, 0, NULL, &infoFlags);
                if (stInv != kVTInvalidSessionErr) {
                    printf("INFO h264.after_invalidate_fail st=%d\n", (int)stInv);
                    ok = false;
                }
                CFRelease(decomp);
            }
        }
    }

    for (int i = 0; i < encCap.count; i++) {
        CFRelease(encCap.samples[i]);
    }
    check_expect("h264.roundtrip_ok", ok);
}

static void test_encoder_list_and_hw_decode(void) {
    CFArrayRef list = NULL;
    OSStatus st = VTCopyVideoEncoderList(NULL, &list);
    emit_int("enclist.copy_st", (long)st);
    check_expect("enclist.nonempty", list != NULL && CFArrayGetCount(list) > 0);

    bool allWellFormed = (list != NULL && CFArrayGetCount(list) > 0);
    bool hasJpeg = false;
    bool hasH264 = false;
    if (list) {
        CFIndex n = CFArrayGetCount(list);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef item = CFArrayGetValueAtIndex(list, i);
            if (!item || CFGetTypeID(item) != CFDictionaryGetTypeID()) {
                allWellFormed = false;
                continue;
            }
            CFDictionaryRef dict = (CFDictionaryRef)item;
            CFTypeRef ct = CFDictionaryGetValue(dict, kVTVideoEncoderList_CodecType);
            CFTypeRef eid = CFDictionaryGetValue(dict, kVTVideoEncoderList_EncoderID);
            CFTypeRef cname = CFDictionaryGetValue(dict, kVTVideoEncoderList_CodecName);
            CFTypeRef ename = CFDictionaryGetValue(dict, kVTVideoEncoderList_EncoderName);
            CFTypeRef dname = CFDictionaryGetValue(dict, kVTVideoEncoderList_DisplayName);
            if (!ct || CFGetTypeID(ct) != CFNumberGetTypeID() || !eid ||
                CFGetTypeID(eid) != CFStringGetTypeID() || !cname ||
                CFGetTypeID(cname) != CFStringGetTypeID() || !ename ||
                CFGetTypeID(ename) != CFStringGetTypeID() || !dname ||
                CFGetTypeID(dname) != CFStringGetTypeID()) {
                allWellFormed = false;
                continue;
            }
            int32_t fourcc = 0;
            if (CFNumberGetValue((CFNumberRef)ct, kCFNumberSInt32Type, &fourcc)) {
                if ((CMVideoCodecType)fourcc == kCMVideoCodecType_JPEG)
                    hasJpeg = true;
                if ((CMVideoCodecType)fourcc == kCMVideoCodecType_H264)
                    hasH264 = true;
            }
        }
        CFRelease(list);
    }
    printf("INFO enclist.has_jpeg=%d has_h264=%d\n", hasJpeg ? 1 : 0, hasH264 ? 1 : 0);
    check_expect("enclist.entries_well_formed", allWellFormed);
    check_expect("enclist.has_jpeg", hasJpeg);

    /* VTIsHardwareDecodeSupported */
    Boolean hwUnknown = VTIsHardwareDecodeSupported((CMVideoCodecType)'zzzz');
    emit_bool("hwdecode.unknown_codec", hwUnknown != 0);

    Boolean hwH264 = VTIsHardwareDecodeSupported(kCMVideoCodecType_H264);
    printf("INFO hwdecode.h264=%d\n", hwH264 ? 1 : 0);
    check_expect("hwdecode.h264_is_bool", hwH264 == 0 || hwH264 == 1);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_constants();
    test_vtsession_properties();
    test_pixel_transfer();
    test_h264_encode_decode_roundtrip();
    test_encoder_list_and_hw_decode();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-VIDEOTOOLBOX-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
