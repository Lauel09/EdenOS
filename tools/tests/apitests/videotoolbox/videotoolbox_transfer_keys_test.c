/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Differential parity oracle for FND-VIDEOTOOLBOX-1:
 *   - All 18 missing kVT* CFStringRef constants (exact string values)
 *   - VTPixelTransferSessionCreate / TransferImage (BGRA, 420v, 420v->BGRA) /
 *     Invalidate / CFRelease
 *   - VTIsHardwareDecodeSupported & VTRegisterSupplementalVideoDecoderIfAvailable
 *
 * Strictly macOS-clean: builds & passes on host macOS first, then compared
 * line-for-line against EdenOS arm64 HVF via gate_diff_compare.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cfstr(const char *name, CFStringRef actual, const char *expected) {
    char buf[256];
    int ok = 0;
    buf[0] = '\0';
    if (actual && CFGetTypeID(actual) == CFStringGetTypeID() &&
        CFStringGetCString(actual, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8)) {
        ok = (strcmp(buf, expected) == 0) ? 1 : 0;
    } else {
        snprintf(buf, sizeof(buf), "<NULL>");
    }
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: val=%s ok=%d\n", name, buf, ok);
}

static void record_check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: ok=%d\n", name, ok);
}

static void test_constants(void) {
    check_cfstr("kVTCompressionPropertyKey_ColorPrimaries",
                kVTCompressionPropertyKey_ColorPrimaries, "ColorPrimaries");
    check_cfstr("kVTCompressionPropertyKey_MaxFrameDelayCount",
                kVTCompressionPropertyKey_MaxFrameDelayCount, "MaxFrameDelayCount");
    check_cfstr("kVTCompressionPropertyKey_TransferFunction",
                kVTCompressionPropertyKey_TransferFunction, "TransferFunction");
    check_cfstr("kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder",
                kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,
                "UsingHardwareAcceleratedVideoEncoder");
    check_cfstr("kVTCompressionPropertyKey_YCbCrMatrix", kVTCompressionPropertyKey_YCbCrMatrix,
                "YCbCrMatrix");
    check_cfstr("kVTCompressionPropertyKey_BaseLayerFrameRateFraction",
                kVTCompressionPropertyKey_BaseLayerFrameRateFraction, "BaseLayerFrameRateFraction");
    check_cfstr("kVTCompressionPropertyKey_DataRateLimits",
                kVTCompressionPropertyKey_DataRateLimits, "DataRateLimits");
    check_cfstr("kVTCompressionPropertyKey_EncoderID", kVTCompressionPropertyKey_EncoderID,
                "EncoderID");
    check_cfstr("kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality",
                kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality,
                "PrioritizeEncodingSpeedOverQuality");

    check_cfstr("kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder",
                kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder,
                "EnableHardwareAcceleratedVideoEncoder");
    check_cfstr("kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder",
                kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder,
                "RequireHardwareAcceleratedVideoEncoder");
    check_cfstr("kVTVideoEncoderSpecification_EnableLowLatencyRateControl",
                kVTVideoEncoderSpecification_EnableLowLatencyRateControl,
                "EnableLowLatencyRateControl");

    check_cfstr("kVTProfileLevel_HEVC_Main_AutoLevel", kVTProfileLevel_HEVC_Main_AutoLevel,
                "HEVC_Main_AutoLevel");
    check_cfstr("kVTEncodeFrameOptionKey_BaseFrameQP", kVTEncodeFrameOptionKey_BaseFrameQP,
                "BaseFrameQP");

    check_cfstr("kVTDecompressionPropertyKey_DeinterlaceMode",
                kVTDecompressionPropertyKey_DeinterlaceMode, "DeinterlaceMode");
    check_cfstr("kVTDecompressionPropertyKey_FieldMode", kVTDecompressionPropertyKey_FieldMode,
                "FieldMode");
    check_cfstr("kVTDecompressionProperty_DeinterlaceMode_Temporal",
                kVTDecompressionProperty_DeinterlaceMode_Temporal, "Temporal");
    check_cfstr("kVTDecompressionProperty_FieldMode_DeinterlaceFields",
                kVTDecompressionProperty_FieldMode_DeinterlaceFields, "DeinterlaceFields");
}

static void test_pixel_transfer(void) {
    CFTypeID tid = VTPixelTransferSessionGetTypeID();
    record_check("VTPixelTransferSessionGetTypeID", tid != 0);

    VTPixelTransferSessionRef sess = NULL;
    OSStatus st = VTPixelTransferSessionCreate(kCFAllocatorDefault, &sess);
    int create_ok = (st == noErr && sess != NULL && CFGetTypeID(sess) == tid) ? 1 : 0;
    g_checks++;
    if (!create_ok)
        g_fails++;
    printf("CHECK VTPixelTransferSessionCreate: status=%d ok=%d\n", (int)st, create_ok);
    if (!sess)
        return;

    /* 1. Packed 32BGRA 16x16 exact copy */
    const size_t W = 16;
    const size_t H = 16;
    CVPixelBufferRef srcBGRA = NULL;
    CVPixelBufferRef dstBGRA = NULL;
    CVReturn cr1 =
        CVPixelBufferCreate(kCFAllocatorDefault, W, H, kCVPixelFormatType_32BGRA, NULL, &srcBGRA);
    CVReturn cr2 =
        CVPixelBufferCreate(kCFAllocatorDefault, W, H, kCVPixelFormatType_32BGRA, NULL, &dstBGRA);
    int bgra_ok = 0;
    int bgra_mismatch = -1;
    OSStatus bgra_st = -1;
    if (cr1 == kCVReturnSuccess && cr2 == kCVReturnSuccess && srcBGRA && dstBGRA) {
        CVPixelBufferLockBaseAddress(srcBGRA, 0);
        uint8_t *sp = (uint8_t *)CVPixelBufferGetBaseAddress(srcBGRA);
        size_t sBpr = CVPixelBufferGetBytesPerRow(srcBGRA);
        for (size_t y = 0; y < H; y++) {
            uint8_t *row = sp + y * sBpr;
            for (size_t x = 0; x < W; x++) {
                row[x * 4 + 0] = (uint8_t)((x * 11 + y * 5) & 0xFF);
                row[x * 4 + 1] = (uint8_t)((x * 7 + y * 13) & 0xFF);
                row[x * 4 + 2] = (uint8_t)((x * 3 + y * 17) & 0xFF);
                row[x * 4 + 3] = 0xFF;
            }
        }
        CVPixelBufferUnlockBaseAddress(srcBGRA, 0);

        CVPixelBufferLockBaseAddress(dstBGRA, 0);
        uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddress(dstBGRA);
        size_t dBpr = CVPixelBufferGetBytesPerRow(dstBGRA);
        for (size_t y = 0; y < H; y++) {
            memset(dp + y * dBpr, 0, W * 4);
        }
        CVPixelBufferUnlockBaseAddress(dstBGRA, 0);

        bgra_st = VTPixelTransferSessionTransferImage(sess, srcBGRA, dstBGRA);

        CVPixelBufferLockBaseAddress(dstBGRA, kCVPixelBufferLock_ReadOnly);
        const uint8_t *dp_ro = (const uint8_t *)CVPixelBufferGetBaseAddress(dstBGRA);
        dBpr = CVPixelBufferGetBytesPerRow(dstBGRA);
        bgra_mismatch = 0;
        for (size_t y = 0; y < H; y++) {
            const uint8_t *row = dp_ro + y * dBpr;
            for (size_t x = 0; x < W; x++) {
                if (row[x * 4 + 0] != (uint8_t)((x * 11 + y * 5) & 0xFF) ||
                    row[x * 4 + 1] != (uint8_t)((x * 7 + y * 13) & 0xFF) ||
                    row[x * 4 + 2] != (uint8_t)((x * 3 + y * 17) & 0xFF) ||
                    row[x * 4 + 3] != 0xFF) {
                    bgra_mismatch++;
                }
            }
        }
        CVPixelBufferUnlockBaseAddress(dstBGRA, kCVPixelBufferLock_ReadOnly);
        bgra_ok = (bgra_st == noErr && bgra_mismatch == 0) ? 1 : 0;
    }
    g_checks++;
    if (!bgra_ok)
        g_fails++;
    printf("CHECK transfer_bgra_16x16: status=%d mismatch=%d ok=%d\n", (int)bgra_st, bgra_mismatch,
           bgra_ok);

    /* 2. Planar 2-plane 420v 16x16 exact copy */
    CVPixelBufferRef src420 = NULL;
    CVPixelBufferRef dst420 = NULL;
    CVReturn cy1 = CVPixelBufferCreate(
        kCFAllocatorDefault, W, H, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &src420);
    CVReturn cy2 = CVPixelBufferCreate(
        kCFAllocatorDefault, W, H, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &dst420);
    int yuv_ok = 0;
    int yuv_mismatch = -1;
    OSStatus yuv_st = -1;
    if (cy1 == kCVReturnSuccess && cy2 == kCVReturnSuccess && src420 && dst420) {
        CVPixelBufferLockBaseAddress(src420, 0);
        uint8_t *sy = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(src420, 0);
        size_t syBpr = CVPixelBufferGetBytesPerRowOfPlane(src420, 0);
        uint8_t *suv = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(src420, 1);
        size_t suvBpr = CVPixelBufferGetBytesPerRowOfPlane(src420, 1);
        for (size_t y = 0; y < H; y++) {
            for (size_t x = 0; x < W; x++) {
                sy[y * syBpr + x] = (uint8_t)(16 + ((x * 5 + y * 9) % 210));
            }
        }
        for (size_t y = 0; y < H / 2; y++) {
            for (size_t x = 0; x < W / 2; x++) {
                suv[y * suvBpr + x * 2 + 0] = (uint8_t)(80 + x * 4 + y * 3);
                suv[y * suvBpr + x * 2 + 1] = (uint8_t)(140 + x * 2 + y * 5);
            }
        }
        CVPixelBufferUnlockBaseAddress(src420, 0);

        CVPixelBufferLockBaseAddress(dst420, 0);
        uint8_t *dy = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dst420, 0);
        size_t dyBpr = CVPixelBufferGetBytesPerRowOfPlane(dst420, 0);
        uint8_t *duv = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dst420, 1);
        size_t duvBpr = CVPixelBufferGetBytesPerRowOfPlane(dst420, 1);
        for (size_t y = 0; y < H; y++)
            memset(dy + y * dyBpr, 0, W);
        for (size_t y = 0; y < H / 2; y++)
            memset(duv + y * duvBpr, 0, W);
        CVPixelBufferUnlockBaseAddress(dst420, 0);

        yuv_st = VTPixelTransferSessionTransferImage(sess, src420, dst420);

        CVPixelBufferLockBaseAddress(dst420, kCVPixelBufferLock_ReadOnly);
        const uint8_t *dy_ro = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dst420, 0);
        dyBpr = CVPixelBufferGetBytesPerRowOfPlane(dst420, 0);
        const uint8_t *duv_ro = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dst420, 1);
        duvBpr = CVPixelBufferGetBytesPerRowOfPlane(dst420, 1);
        yuv_mismatch = 0;
        for (size_t y = 0; y < H; y++) {
            for (size_t x = 0; x < W; x++) {
                uint8_t exp = (uint8_t)(16 + ((x * 5 + y * 9) % 210));
                if (dy_ro[y * dyBpr + x] != exp)
                    yuv_mismatch++;
            }
        }
        for (size_t y = 0; y < H / 2; y++) {
            for (size_t x = 0; x < W / 2; x++) {
                uint8_t expU = (uint8_t)(80 + x * 4 + y * 3);
                uint8_t expV = (uint8_t)(140 + x * 2 + y * 5);
                if (duv_ro[y * duvBpr + x * 2 + 0] != expU ||
                    duv_ro[y * duvBpr + x * 2 + 1] != expV) {
                    yuv_mismatch++;
                }
            }
        }
        CVPixelBufferUnlockBaseAddress(dst420, kCVPixelBufferLock_ReadOnly);
        yuv_ok = (yuv_st == noErr && yuv_mismatch == 0) ? 1 : 0;
    }
    g_checks++;
    if (!yuv_ok)
        g_fails++;
    printf("CHECK transfer_420v_16x16: status=%d mismatch=%d ok=%d\n", (int)yuv_st, yuv_mismatch,
           yuv_ok);

    /* 3. Cross-format 420v -> 32BGRA conversion (bright neutral Y=235, U=128, V=128) */
    int xfmt_ok = 0;
    int xfmt_bright = 0;
    OSStatus xfmt_st = -1;
    if (src420 && dstBGRA) {
        CVPixelBufferLockBaseAddress(src420, 0);
        uint8_t *sy = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(src420, 0);
        size_t syBpr = CVPixelBufferGetBytesPerRowOfPlane(src420, 0);
        uint8_t *suv = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(src420, 1);
        size_t suvBpr = CVPixelBufferGetBytesPerRowOfPlane(src420, 1);
        for (size_t y = 0; y < H; y++)
            memset(sy + y * syBpr, 235, W);
        for (size_t y = 0; y < H / 2; y++)
            memset(suv + y * suvBpr, 128, W);
        CVPixelBufferUnlockBaseAddress(src420, 0);

        CVPixelBufferLockBaseAddress(dstBGRA, 0);
        uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddress(dstBGRA);
        size_t dBpr = CVPixelBufferGetBytesPerRow(dstBGRA);
        for (size_t y = 0; y < H; y++)
            memset(dp + y * dBpr, 0, W * 4);
        CVPixelBufferUnlockBaseAddress(dstBGRA, 0);

        xfmt_st = VTPixelTransferSessionTransferImage(sess, src420, dstBGRA);

        CVPixelBufferLockBaseAddress(dstBGRA, kCVPixelBufferLock_ReadOnly);
        const uint8_t *dp_ro = (const uint8_t *)CVPixelBufferGetBaseAddress(dstBGRA);
        dBpr = CVPixelBufferGetBytesPerRow(dstBGRA);
        const uint8_t *px = dp_ro + (H / 2) * dBpr + (W / 2) * 4;
        if (px[0] >= 200 && px[1] >= 200 && px[2] >= 200) {
            xfmt_bright = 1;
        }
        CVPixelBufferUnlockBaseAddress(dstBGRA, kCVPixelBufferLock_ReadOnly);
        xfmt_ok = (xfmt_st == noErr && xfmt_bright == 1) ? 1 : 0;
    }
    g_checks++;
    if (!xfmt_ok)
        g_fails++;
    printf("CHECK transfer_420v_to_bgra: status=%d bright=%d ok=%d\n", (int)xfmt_st, xfmt_bright,
           xfmt_ok);

    /* 4. Invalidate + transfer on invalidated session -> kVTInvalidSessionErr + CFRelease */
    VTPixelTransferSessionInvalidate(sess);
    OSStatus inv_st = (srcBGRA && dstBGRA)
                          ? VTPixelTransferSessionTransferImage(sess, srcBGRA, dstBGRA)
                          : kVTInvalidSessionErr;
    int inv_ok = (inv_st == kVTInvalidSessionErr) ? 1 : 0;
    g_checks++;
    if (!inv_ok)
        g_fails++;
    printf("CHECK transfer_invalidated: status=%d ok=%d\n", (int)inv_st, inv_ok);

    CFRelease(sess);
    if (srcBGRA)
        CVPixelBufferRelease(srcBGRA);
    if (dstBGRA)
        CVPixelBufferRelease(dstBGRA);
    if (src420)
        CVPixelBufferRelease(src420);
    if (dst420)
        CVPixelBufferRelease(dst420);
}

static void test_decoder_utils(void) {
    Boolean hw = VTIsHardwareDecodeSupported(kCMVideoCodecType_H264);
    int valid = (hw == true || hw == false) ? 1 : 0;
    g_checks++;
    if (!valid)
        g_fails++;
    printf("CHECK VTIsHardwareDecodeSupported_h264: valid=%d ok=%d\n", valid, valid);

    VTRegisterSupplementalVideoDecoderIfAvailable(kCMVideoCodecType_VP9);
    record_check("VTRegisterSupplementalVideoDecoderIfAvailable", 1);
}

int main(void) {
    test_constants();
    test_pixel_transfer();
    test_decoder_utils();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-VIDEOTOOLBOX-TRANSFER-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
