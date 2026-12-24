/* SPDX-License-Identifier: MPL-2.0 */
/* APP-SHARED-COREVIDEO-1 differential parity probe for CoreVideo
 * (CVBuffer, CVImageBuffer, CVPixelBuffer, CVPixelBufferPool).
 * Runs identically on host macOS (oracle) and EdenOS arm64 HVF. */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <IOSurface/IOSurface.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *name, long long got, long long want) {
    g_checks++;
    int ok = (got == want);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %lld\n", name, got);
    if (!ok) {
        fprintf(stderr, "FAIL %s: got=%lld want=%lld\n", name, got, want);
    }
}

static void check_str(const char *name, CFStringRef got, const char *want) {
    g_checks++;
    char buf[256] = "(null)";
    if (got) {
        CFStringGetCString(got, buf, sizeof(buf), kCFStringEncodingUTF8);
    }
    int ok = (strcmp(buf, want) == 0);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, buf);
    if (!ok) {
        fprintf(stderr, "FAIL %s: got=\"%s\" want=\"%s\"\n", name, buf, want);
    }
}

static void check_near(const char *name, double got, double want, double eps) {
    g_checks++;
    int ok = (fabs(got - want) <= eps);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, ok);
    if (!ok) {
        fprintf(stderr, "FAIL %s: got=%.4f want=%.4f\n", name, got, want);
    }
}

static CFNumberRef make_int_num(int v) {
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &v);
}

static CFNumberRef make_ostype_num(OSType v) {
    int32_t sv = (int32_t)v;
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &sv);
}

static int g_bytes_release_count = 0;
static const void *g_bytes_release_addr = NULL;
static void *g_bytes_release_refcon = NULL;

static void on_bytes_release(void *refCon, const void *baseAddress) {
    g_bytes_release_count++;
    g_bytes_release_refcon = refCon;
    g_bytes_release_addr = baseAddress;
}

static int g_planar_release_count = 0;
static size_t g_planar_release_planes = 0;
static const void *g_planar_release_data = NULL;
static const void *g_planar_release_p0 = NULL;
static const void *g_planar_release_p1 = NULL;
static void *g_planar_release_refcon = NULL;

static void on_planar_release(void *refCon, const void *dataPtr, size_t dataSize,
                              size_t numberOfPlanes, const void *planeAddresses[]) {
    (void)dataSize;
    g_planar_release_count++;
    g_planar_release_refcon = refCon;
    g_planar_release_data = dataPtr;
    g_planar_release_planes = numberOfPlanes;
    if (planeAddresses && numberOfPlanes >= 2) {
        g_planar_release_p0 = planeAddresses[0];
        g_planar_release_p1 = planeAddresses[1];
    }
}

static void test_key_constants(void) {
    check_str("key_buf_propagated", kCVBufferPropagatedAttachmentsKey, "PropagatedAttachments");
    check_str("key_buf_nonpropagated", kCVBufferNonPropagatedAttachmentsKey,
              "NonPropagatedAttachments");
    check_str("key_buf_movietime", kCVBufferMovieTimeKey, "QTMovieTime");
    check_str("key_buf_timevalue", kCVBufferTimeValueKey, "TimeValue");
    check_str("key_buf_timescale", kCVBufferTimeScaleKey, "TimeScale");

    check_str("key_img_cgcolorspace", kCVImageBufferCGColorSpaceKey, "CGColorSpace");
    check_str("key_img_ycbcr", kCVImageBufferYCbCrMatrixKey, "CVImageBufferYCbCrMatrix");
    check_str("key_img_primaries", kCVImageBufferColorPrimariesKey, "CVImageBufferColorPrimaries");
    check_str("key_img_transfer", kCVImageBufferTransferFunctionKey,
              "CVImageBufferTransferFunction");
    check_str("key_img_transfer_srgb", kCVImageBufferTransferFunction_sRGB, "IEC_sRGB");
    check_str("key_img_par", kCVImageBufferPixelAspectRatioKey, "CVPixelAspectRatio");
    check_str("key_img_par_h", kCVImageBufferPixelAspectRatioHorizontalSpacingKey,
              "HorizontalSpacing");
    check_str("key_img_par_v", kCVImageBufferPixelAspectRatioVerticalSpacingKey, "VerticalSpacing");
    check_str("key_img_clap", kCVImageBufferCleanApertureKey, "CVCleanAperture");
    check_str("key_img_clap_w", kCVImageBufferCleanApertureWidthKey, "Width");
    check_str("key_img_clap_h", kCVImageBufferCleanApertureHeightKey, "Height");
    check_str("key_img_clap_ho", kCVImageBufferCleanApertureHorizontalOffsetKey,
              "HorizontalOffset");
    check_str("key_img_clap_vo", kCVImageBufferCleanApertureVerticalOffsetKey, "VerticalOffset");

    check_str("key_pb_pf", kCVPixelBufferPixelFormatTypeKey, "PixelFormatType");
    check_str("key_pb_w", kCVPixelBufferWidthKey, "Width");
    check_str("key_pb_h", kCVPixelBufferHeightKey, "Height");
    check_str("key_pb_bpr_align", kCVPixelBufferBytesPerRowAlignmentKey, "BytesPerRowAlignment");
    check_str("key_pb_iosurface", kCVPixelBufferIOSurfacePropertiesKey, "IOSurfaceProperties");
    check_str("key_pb_cgimage", kCVPixelBufferCGImageCompatibilityKey, "CGImageCompatibility");
    check_str("key_pb_cgbitmap", kCVPixelBufferCGBitmapContextCompatibilityKey,
              "CGBitmapContextCompatibility");
    check_str("key_pb_metal", kCVPixelBufferMetalCompatibilityKey, "MetalCompatibility");
    check_str("key_pb_opengl", kCVPixelBufferOpenGLCompatibilityKey, "OpenGLCompatibility");
    check_str("key_pb_ios_gltex", kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey,
              "IOSurfaceOpenGLTextureCompatibility");
    check_str("key_pb_ios_glfbo", kCVPixelBufferIOSurfaceOpenGLFBOCompatibilityKey,
              "IOSurfaceOpenGLFBOCompatibility");
    check_str("key_pb_ios_ca", kCVPixelBufferIOSurfaceCoreAnimationCompatibilityKey,
              "IOSurfaceCoreAnimationCompatibility");

    check_str("key_pool_min_cnt", kCVPixelBufferPoolMinimumBufferCountKey, "MinimumBufferCount");
    check_str("key_pool_max_age", kCVPixelBufferPoolMaximumBufferAgeKey, "MaximumBufferAge");
    check_str("key_pool_alloc_thr", kCVPixelBufferPoolAllocationThresholdKey,
              "BufferPoolAllocationThreshold");
    check_str("key_pool_free_notif", kCVPixelBufferPoolFreeBufferNotification,
              "BufferPoolFreeBufferNotification");
}

static void test_attachments_and_geometry(void) {
    CVPixelBufferRef pb = NULL;
    CVReturn rc =
        CVPixelBufferCreate(kCFAllocatorDefault, 100, 100, kCVPixelFormatType_32BGRA, NULL, &pb);
    check_int("att_pb_create", rc, kCVReturnSuccess);
    if (!pb) {
        return;
    }

    /* Empty attachment copy returns non-NULL empty dictionary on macOS */
    CFDictionaryRef d0 = CVBufferCopyAttachments(pb, kCVAttachmentMode_ShouldPropagate);
    CFDictionaryRef d1 = CVBufferCopyAttachments(pb, kCVAttachmentMode_ShouldNotPropagate);
    check_int("att_empty_copy_prop_nonnull", d0 != NULL, 1);
    check_int("att_empty_copy_prop_count", d0 ? (long long)CFDictionaryGetCount(d0) : -1, 0);
    check_int("att_empty_copy_nonprop_nonnull", d1 != NULL, 1);
    check_int("att_empty_copy_nonprop_count", d1 ? (long long)CFDictionaryGetCount(d1) : -1, 0);
    if (d0) {
        CFRelease(d0);
    }
    if (d1) {
        CFRelease(d1);
    }

    /* NULL buffer edge cases */
    CVBufferRef null_buf = NULL;
    CFStringRef null_key = NULL;
    check_int("att_null_copy_all",
              CVBufferCopyAttachments(null_buf, kCVAttachmentMode_ShouldPropagate) == NULL, 1);
    check_int("att_null_has_buf", CVBufferHasAttachment(null_buf, CFSTR("k")), 0);
    check_int("att_null_has_key", CVBufferHasAttachment(pb, null_key), 0);
    CVAttachmentMode mode_sentinel = (CVAttachmentMode)99;
    check_int("att_null_copy_one",
              CVBufferCopyAttachment(pb, CFSTR("missing"), &mode_sentinel) == NULL, 1);
    check_int("att_missing_mode_untouched", mode_sentinel, 99);

    /* Switching mode: ShouldPropagate -> ShouldNotPropagate must clear opposite dict */
    CVBufferSetAttachment(pb, CFSTR("k1"), CFSTR("v_prop"), kCVAttachmentMode_ShouldPropagate);
    check_int("att_has_k1", CVBufferHasAttachment(pb, CFSTR("k1")), 1);
    CVBufferSetAttachment(pb, CFSTR("k1"), CFSTR("v_nonprop"),
                          kCVAttachmentMode_ShouldNotPropagate);
    CVAttachmentMode m = (CVAttachmentMode)99;
    CFTypeRef v = CVBufferCopyAttachment(pb, CFSTR("k1"), &m);
    check_str("att_switch_p2n_val", (CFStringRef)v, "v_nonprop");
    check_int("att_switch_p2n_mode", m, kCVAttachmentMode_ShouldNotPropagate);
    if (v) {
        CFRelease(v);
    }
    d0 = CVBufferCopyAttachments(pb, kCVAttachmentMode_ShouldPropagate);
    d1 = CVBufferCopyAttachments(pb, kCVAttachmentMode_ShouldNotPropagate);
    check_int("att_switch_p2n_prop_cnt", d0 ? (long long)CFDictionaryGetCount(d0) : -1, 0);
    check_int("att_switch_p2n_nonprop_cnt", d1 ? (long long)CFDictionaryGetCount(d1) : -1, 1);
    if (d0) {
        CFRelease(d0);
    }
    if (d1) {
        CFRelease(d1);
    }

    /* Switching mode via CVBufferSetAttachments: ShouldNotPropagate -> ShouldPropagate */
    const void *bk[2] = {CFSTR("k1"), CFSTR("k2")};
    const void *bv[2] = {CFSTR("v_prop2"), CFSTR("v2")};
    CFDictionaryRef batch =
        CFDictionaryCreate(kCFAllocatorDefault, bk, bv, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CVBufferSetAttachments(pb, batch, kCVAttachmentMode_ShouldPropagate);
    CFRelease(batch);
    m = (CVAttachmentMode)99;
    v = CVBufferCopyAttachment(pb, CFSTR("k1"), &m);
    check_str("att_batch_n2p_val", (CFStringRef)v, "v_prop2");
    check_int("att_batch_n2p_mode", m, kCVAttachmentMode_ShouldPropagate);
    if (v) {
        CFRelease(v);
    }
    d1 = CVBufferCopyAttachments(pb, kCVAttachmentMode_ShouldNotPropagate);
    check_int("att_batch_n2p_nonprop_cnt", d1 ? (long long)CFDictionaryGetCount(d1) : -1, 0);
    if (d1) {
        CFRelease(d1);
    }

    /* CVBufferPropagateAttachments must remove propagated keys from destination's non-propagated dict */
    CVPixelBufferRef dst = NULL;
    CVPixelBufferCreate(kCFAllocatorDefault, 100, 100, kCVPixelFormatType_32BGRA, NULL, &dst);
    CVBufferSetAttachment(dst, CFSTR("k1"), CFSTR("dst_nonprop"),
                          kCVAttachmentMode_ShouldNotPropagate);
    CVBufferSetAttachment(dst, CFSTR("dst_only"), CFSTR("stay"),
                          kCVAttachmentMode_ShouldNotPropagate);
    CVBufferPropagateAttachments(pb, dst);
    m = (CVAttachmentMode)99;
    v = CVBufferCopyAttachment(dst, CFSTR("k1"), &m);
    check_str("att_propagate_override_val", (CFStringRef)v, "v_prop2");
    check_int("att_propagate_override_mode", m, kCVAttachmentMode_ShouldPropagate);
    if (v) {
        CFRelease(v);
    }
    d1 = CVBufferCopyAttachments(dst, kCVAttachmentMode_ShouldNotPropagate);
    check_int("att_propagate_dst_nonprop_cnt", d1 ? (long long)CFDictionaryGetCount(d1) : -1, 1);
    if (d1) {
        CFRelease(d1);
    }
    CVPixelBufferRelease(dst);

    /* Remove single & remove all */
    CVBufferRemoveAttachment(pb, CFSTR("k1"));
    check_int("att_remove_k1_gone", CVBufferHasAttachment(pb, CFSTR("k1")), 0);
    check_int("att_remove_k2_remains", CVBufferHasAttachment(pb, CFSTR("k2")), 1);
    CVBufferRemoveAllAttachments(pb);
    check_int("att_remove_all_k2_gone", CVBufferHasAttachment(pb, CFSTR("k2")), 0);

    /* Geometry: EncodedSize, CleanRect, DisplaySize with PAR & CleanAperture */
    CGSize enc = CVImageBufferGetEncodedSize(pb);
    CGSize disp0 = CVImageBufferGetDisplaySize(pb);
    CGRect clean0 = CVImageBufferGetCleanRect(pb);
    check_near("geom_encoded_w", enc.width, 100.0, 0.01);
    check_near("geom_encoded_h", enc.height, 100.0, 0.01);
    check_near("geom_default_disp_w", disp0.width, 100.0, 0.01);
    check_near("geom_default_disp_h", disp0.height, 100.0, 0.01);
    check_near("geom_default_clean_x", clean0.origin.x, 0.0, 0.01);
    check_near("geom_default_clean_y", clean0.origin.y, 0.0, 0.01);
    check_near("geom_default_clean_w", clean0.size.width, 100.0, 0.01);
    check_near("geom_default_clean_h", clean0.size.height, 100.0, 0.01);

    CFNumberRef nh4 = make_int_num(4);
    CFNumberRef nv3 = make_int_num(3);
    const void *pk[2] = {kCVImageBufferPixelAspectRatioHorizontalSpacingKey,
                         kCVImageBufferPixelAspectRatioVerticalSpacingKey};
    const void *pv43[2] = {nh4, nv3};
    const void *pv34[2] = {nv3, nh4};
    CFDictionaryRef par43 =
        CFDictionaryCreate(kCFAllocatorDefault, pk, pv43, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef par34 =
        CFDictionaryCreate(kCFAllocatorDefault, pk, pv34, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CVBufferSetAttachment(pb, kCVImageBufferPixelAspectRatioKey, par43,
                          kCVAttachmentMode_ShouldPropagate);
    CGSize ds43 = CVImageBufferGetDisplaySize(pb);
    check_near("geom_par43_w", ds43.width, 133.3333, 0.05);
    check_near("geom_par43_h", ds43.height, 100.0, 0.01);

    CVBufferSetAttachment(pb, kCVImageBufferPixelAspectRatioKey, par34,
                          kCVAttachmentMode_ShouldPropagate);
    CGSize ds34 = CVImageBufferGetDisplaySize(pb);
    check_near("geom_par34_w", ds34.width, 75.0, 0.01);
    check_near("geom_par34_h", ds34.height, 100.0, 0.01);

    CVBufferRemoveAttachment(pb, kCVImageBufferPixelAspectRatioKey);

    CFNumberRef ncw = make_int_num(80);
    CFNumberRef nch = make_int_num(60);
    CFNumberRef ncho = make_int_num(4);
    CFNumberRef ncvo = make_int_num(5);
    const void *ck[4] = {kCVImageBufferCleanApertureWidthKey, kCVImageBufferCleanApertureHeightKey,
                         kCVImageBufferCleanApertureHorizontalOffsetKey,
                         kCVImageBufferCleanApertureVerticalOffsetKey};
    const void *cv[4] = {ncw, nch, ncho, ncvo};
    CFDictionaryRef clap =
        CFDictionaryCreate(kCFAllocatorDefault, ck, cv, 4, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CVBufferSetAttachment(pb, kCVImageBufferCleanApertureKey, clap,
                          kCVAttachmentMode_ShouldPropagate);
    CGRect cr = CVImageBufferGetCleanRect(pb);
    check_near("geom_clap_x", cr.origin.x, 14.0, 0.01);
    check_near("geom_clap_y", cr.origin.y, 15.0, 0.01);
    check_near("geom_clap_w", cr.size.width, 80.0, 0.01);
    check_near("geom_clap_h", cr.size.height, 60.0, 0.01);
    CGSize ds_clap = CVImageBufferGetDisplaySize(pb);
    check_near("geom_clap_disp_w", ds_clap.width, 80.0, 0.01);
    check_near("geom_clap_disp_h", ds_clap.height, 60.0, 0.01);

    CVBufferSetAttachment(pb, kCVImageBufferPixelAspectRatioKey, par43,
                          kCVAttachmentMode_ShouldPropagate);
    CGSize ds_both = CVImageBufferGetDisplaySize(pb);
    check_near("geom_clap_par43_w", ds_both.width, 106.6667, 0.05);
    check_near("geom_clap_par43_h", ds_both.height, 60.0, 0.01);

    CFRelease(clap);
    CFRelease(ncw);
    CFRelease(nch);
    CFRelease(ncho);
    CFRelease(ncvo);
    CFRelease(par43);
    CFRelease(par34);
    CFRelease(nh4);
    CFRelease(nv3);
    CVPixelBufferRelease(pb);
}

static void test_pixelbuffer_planar_and_locks(void) {
    /* Non-planar BGRA */
    CVPixelBufferRef bgra = NULL;
    CVReturn rc =
        CVPixelBufferCreate(kCFAllocatorDefault, 64, 48, kCVPixelFormatType_32BGRA, NULL, &bgra);
    check_int("pb_bgra_create", rc, kCVReturnSuccess);
    check_int("pb_bgra_w", (long long)CVPixelBufferGetWidth(bgra), 64);
    check_int("pb_bgra_h", (long long)CVPixelBufferGetHeight(bgra), 48);
    check_int("pb_bgra_pf", (long long)CVPixelBufferGetPixelFormatType(bgra),
              (long long)kCVPixelFormatType_32BGRA);
    check_int("pb_bgra_is_planar", CVPixelBufferIsPlanar(bgra), 0);
    check_int("pb_bgra_plane_count", (long long)CVPixelBufferGetPlaneCount(bgra), 0);
    check_int("pb_bgra_unlocked_base_null", CVPixelBufferGetBaseAddress(bgra) == NULL, 1);
    check_int("pb_bgra_unlocked_base0_null", CVPixelBufferGetBaseAddressOfPlane(bgra, 0) == NULL,
              1);
    check_int("pb_bgra_extra_unlock", CVPixelBufferUnlockBaseAddress(bgra, 0), kCVReturnError);

    check_int("pb_bgra_lock1", CVPixelBufferLockBaseAddress(bgra, 0), kCVReturnSuccess);
    void *base = CVPixelBufferGetBaseAddress(bgra);
    void *base0 = CVPixelBufferGetBaseAddressOfPlane(bgra, 0);
    check_int("pb_bgra_locked_base_nonnull", base != NULL, 1);
    check_int("pb_bgra_plane0_matches_base", base0 == base, 1);
    check_int("pb_bgra_plane0_w", (long long)CVPixelBufferGetWidthOfPlane(bgra, 0), 64);
    check_int("pb_bgra_plane0_h", (long long)CVPixelBufferGetHeightOfPlane(bgra, 0), 48);
    check_int("pb_bgra_plane0_bpr_match",
              CVPixelBufferGetBytesPerRowOfPlane(bgra, 0) == CVPixelBufferGetBytesPerRow(bgra), 1);
    check_int("pb_bgra_plane1_w", (long long)CVPixelBufferGetWidthOfPlane(bgra, 1), 0);
    check_int("pb_bgra_plane1_h", (long long)CVPixelBufferGetHeightOfPlane(bgra, 1), 0);
    check_int("pb_bgra_plane1_bpr", (long long)CVPixelBufferGetBytesPerRowOfPlane(bgra, 1), 0);
    check_int("pb_bgra_plane1_base_null", CVPixelBufferGetBaseAddressOfPlane(bgra, 1) == NULL, 1);

    /* Nested lock/unlock */
    check_int("pb_bgra_lock2", CVPixelBufferLockBaseAddress(bgra, 0), kCVReturnSuccess);
    check_int("pb_bgra_unlock1", CVPixelBufferUnlockBaseAddress(bgra, 0), kCVReturnSuccess);
    check_int("pb_bgra_still_locked", CVPixelBufferGetBaseAddress(bgra) == base, 1);
    check_int("pb_bgra_unlock2", CVPixelBufferUnlockBaseAddress(bgra, 0), kCVReturnSuccess);
    check_int("pb_bgra_now_unlocked", CVPixelBufferGetBaseAddress(bgra) == NULL, 1);

    /* Read-only lock */
    check_int("pb_bgra_lock_ro", CVPixelBufferLockBaseAddress(bgra, kCVPixelBufferLock_ReadOnly),
              kCVReturnSuccess);
    check_int("pb_bgra_ro_base_nonnull", CVPixelBufferGetBaseAddress(bgra) != NULL, 1);
    check_int("pb_bgra_unlock_ro",
              CVPixelBufferUnlockBaseAddress(bgra, kCVPixelBufferLock_ReadOnly), kCVReturnSuccess);
    CVPixelBufferRelease(bgra);

    /* Planar formats: 420v, 420f, y420 */
    const OSType fmts[3] = {kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                            kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,
                            kCVPixelFormatType_420YpCbCr8Planar};
    const char *names[3] = {"420v", "420f", "y420"};
    const size_t expected_planes[3] = {2, 2, 3};

    for (int i = 0; i < 3; i++) {
        CVPixelBufferRef p = NULL;
        rc = CVPixelBufferCreate(kCFAllocatorDefault, 64, 48, fmts[i], NULL, &p);
        char key[64];
        snprintf(key, sizeof(key), "pb_%s_create", names[i]);
        check_int(key, rc, kCVReturnSuccess);
        snprintf(key, sizeof(key), "pb_%s_is_planar", names[i]);
        check_int(key, CVPixelBufferIsPlanar(p), 1);
        snprintf(key, sizeof(key), "pb_%s_plane_count", names[i]);
        check_int(key, (long long)CVPixelBufferGetPlaneCount(p), (long long)expected_planes[i]);
        snprintf(key, sizeof(key), "pb_%s_p0_w", names[i]);
        check_int(key, (long long)CVPixelBufferGetWidthOfPlane(p, 0), 64);
        snprintf(key, sizeof(key), "pb_%s_p0_h", names[i]);
        check_int(key, (long long)CVPixelBufferGetHeightOfPlane(p, 0), 48);
        snprintf(key, sizeof(key), "pb_%s_p1_w", names[i]);
        check_int(key, (long long)CVPixelBufferGetWidthOfPlane(p, 1), 32);
        snprintf(key, sizeof(key), "pb_%s_p1_h", names[i]);
        check_int(key, (long long)CVPixelBufferGetHeightOfPlane(p, 1), 24);
        snprintf(key, sizeof(key), "pb_%s_p0_bpr_ge_64", names[i]);
        check_int(key, CVPixelBufferGetBytesPerRowOfPlane(p, 0) >= 64, 1);
        size_t min_p1_bpr = (expected_planes[i] == 2) ? 64 : 32;
        snprintf(key, sizeof(key), "pb_%s_p1_bpr_ge_min", names[i]);
        check_int(key, CVPixelBufferGetBytesPerRowOfPlane(p, 1) >= min_p1_bpr, 1);

        CVPixelBufferLockBaseAddress(p, 0);
        void *p0 = CVPixelBufferGetBaseAddressOfPlane(p, 0);
        void *p1 = CVPixelBufferGetBaseAddressOfPlane(p, 1);
        snprintf(key, sizeof(key), "pb_%s_planes_distinct", names[i]);
        check_int(key, p0 != NULL && p1 != NULL && p0 != p1, 1);
        if (expected_planes[i] == 3) {
            void *p2 = CVPixelBufferGetBaseAddressOfPlane(p, 2);
            check_int("pb_y420_p2_w", (long long)CVPixelBufferGetWidthOfPlane(p, 2), 32);
            check_int("pb_y420_p2_h", (long long)CVPixelBufferGetHeightOfPlane(p, 2), 24);
            check_int("pb_y420_p2_distinct", p2 != NULL && p2 != p1 && p2 != p0, 1);
        }
        CVPixelBufferUnlockBaseAddress(p, 0);
        CVPixelBufferRelease(p);
    }
}

static void test_create_with_bytes_and_errors(void) {
    CVPixelBufferRef bad = NULL;
    CVPixelBufferRef *null_out = NULL;
    void *null_ptr = NULL;

    check_int(
        "err_create_w0",
        CVPixelBufferCreate(kCFAllocatorDefault, 0, 16, kCVPixelFormatType_32BGRA, NULL, &bad),
        kCVReturnInvalidArgument);
    check_int(
        "err_create_h0",
        CVPixelBufferCreate(kCFAllocatorDefault, 16, 0, kCVPixelFormatType_32BGRA, NULL, &bad),
        kCVReturnInvalidArgument);
    check_int("err_create_badfmt",
              CVPixelBufferCreate(kCFAllocatorDefault, 16, 16, (OSType)0xDEADBEEF, NULL, &bad),
              kCVReturnInvalidPixelFormat);
    check_int(
        "err_create_nullout",
        CVPixelBufferCreate(kCFAllocatorDefault, 16, 16, kCVPixelFormatType_32BGRA, NULL, null_out),
        kCVReturnInvalidArgument);

    uint8_t *raw = (uint8_t *)calloc(1, 16 * 16 * 4);
    check_int("err_cwb_w0",
              CVPixelBufferCreateWithBytes(kCFAllocatorDefault, 0, 16, kCVPixelFormatType_32BGRA,
                                           raw, 64, NULL, NULL, NULL, &bad),
              kCVReturnInvalidArgument);
    check_int("err_cwb_nullbase",
              CVPixelBufferCreateWithBytes(kCFAllocatorDefault, 16, 16, kCVPixelFormatType_32BGRA,
                                           null_ptr, 64, NULL, NULL, NULL, &bad),
              kCVReturnInvalidArgument);
    check_int("err_cwb_badfmt",
              CVPixelBufferCreateWithBytes(kCFAllocatorDefault, 16, 16, (OSType)0xDEADBEEF, raw, 64,
                                           NULL, NULL, NULL, &bad),
              kCVReturnInvalidPixelFormat);

    int refcon_token = 42;
    CVPixelBufferRef cwb = NULL;
    CVReturn rc =
        CVPixelBufferCreateWithBytes(kCFAllocatorDefault, 16, 16, kCVPixelFormatType_32BGRA, raw,
                                     64, on_bytes_release, &refcon_token, NULL, &cwb);
    check_int("cwb_create", rc, kCVReturnSuccess);
    check_int("cwb_unlocked_base_null", CVPixelBufferGetBaseAddress(cwb) == NULL, 1);
    CVPixelBufferLockBaseAddress(cwb, 0);
    check_int("cwb_locked_base_match", CVPixelBufferGetBaseAddress(cwb) == raw, 1);
    CVPixelBufferUnlockBaseAddress(cwb, 0);
    check_int("cwb_release_before", g_bytes_release_count, 0);
    CVPixelBufferRelease(cwb);
    check_int("cwb_release_after", g_bytes_release_count, 1);
    check_int("cwb_release_addr_match", g_bytes_release_addr == raw, 1);
    check_int("cwb_release_refcon_match", g_bytes_release_refcon == &refcon_token, 1);
    free(raw);

    /* CreateWithPlanarBytes */
    uint8_t *pbuf = (uint8_t *)calloc(1, 32 * 32 + 32 * 16);
    void *planes[2] = {pbuf, pbuf + 32 * 32};
    size_t pw[2] = {32, 16};
    size_t ph[2] = {32, 16};
    size_t pbpr[2] = {32, 32};
    int prefcon = 99;
    CVPixelBufferRef cwp = NULL;
    rc = CVPixelBufferCreateWithPlanarBytes(
        kCFAllocatorDefault, 32, 32, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, pbuf,
        32 * 32 + 32 * 16, 2, planes, pw, ph, pbpr, on_planar_release, &prefcon, NULL, &cwp);
    check_int("cwp_create", rc, kCVReturnSuccess);
    check_int("cwp_is_planar", CVPixelBufferIsPlanar(cwp), 1);
    check_int("cwp_plane_count", (long long)CVPixelBufferGetPlaneCount(cwp), 2);
    CVPixelBufferLockBaseAddress(cwp, 0);
    check_int("cwp_p0_match", CVPixelBufferGetBaseAddressOfPlane(cwp, 0) == planes[0], 1);
    check_int("cwp_p1_match", CVPixelBufferGetBaseAddressOfPlane(cwp, 1) == planes[1], 1);
    CVPixelBufferUnlockBaseAddress(cwp, 0);
    CVPixelBufferRelease(cwp);
    check_int("cwp_release_after", g_planar_release_count, 1);
    check_int("cwp_release_planes", (long long)g_planar_release_planes, 2);
    check_int("cwp_release_data_match", g_planar_release_data == pbuf, 1);
    check_int("cwp_release_p0_match", g_planar_release_p0 == planes[0], 1);
    check_int("cwp_release_p1_match", g_planar_release_p1 == planes[1], 1);
    check_int("cwp_release_refcon_match", g_planar_release_refcon == &prefcon, 1);
    free(pbuf);
}

static void test_iosurface_roundtrip(void) {
    CFNumberRef nw = make_int_num(32);
    CFNumberRef nh = make_int_num(32);
    CFNumberRef nbpe = make_int_num(4);
    CFNumberRef nbpr = make_int_num(32 * 4);
    CFNumberRef npf = make_ostype_num(kCVPixelFormatType_32BGRA);
    const void *ik[5] = {kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
                         kIOSurfaceBytesPerRow, kIOSurfacePixelFormat};
    const void *iv[5] = {nw, nh, nbpe, nbpr, npf};
    CFDictionaryRef props =
        CFDictionaryCreate(kCFAllocatorDefault, ik, iv, 5, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(props);
    CFRelease(nw);
    CFRelease(nh);
    CFRelease(nbpe);
    CFRelease(nbpr);
    CFRelease(npf);

    if (!surf) {
        printf("CHECK iosurface_suite_ok: 0\n");
        return;
    }

    CVPixelBufferRef pb = NULL;
    CVReturn rc = CVPixelBufferCreateWithIOSurface(kCFAllocatorDefault, surf, NULL, &pb);
    check_int("ios_create_with_surface", rc, kCVReturnSuccess);
    check_int("ios_get_surface_match", CVPixelBufferGetIOSurface(pb) == surf, 1);

    /* Write via CVPixelBuffer, read via IOSurface */
    CVPixelBufferLockBaseAddress(pb, 0);
    uint32_t *px = (uint32_t *)CVPixelBufferGetBaseAddress(pb);
    int wrote_ok = 0;
    if (px) {
        px[0] = 0x11223344U;
        px[1] = 0xAABBCCDDU;
        wrote_ok = 1;
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
    check_int("ios_write_via_cv", wrote_ok, 1);

    uint32_t seed = 0;
    IOSurfaceLock(surf, kIOSurfaceLockReadOnly, &seed);
    const uint32_t *spx = (const uint32_t *)IOSurfaceGetBaseAddress(surf);
    check_int("ios_read_px0", spx ? (long long)spx[0] : -1, 0x11223344LL);
    check_int("ios_read_px1", spx ? (long long)spx[1] : -1, 0xAABBCCDDLL);
    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, &seed);

    CVPixelBufferRelease(pb);
    CFRelease(surf);

    /* CVPixelBufferCreate with kCVPixelBufferIOSurfacePropertiesKey */
    CFDictionaryRef empty_ios =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    const void *ak[1] = {kCVPixelBufferIOSurfacePropertiesKey};
    const void *av[1] = {empty_ios};
    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, ak, av, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CVPixelBufferRef pb2 = NULL;
    rc = CVPixelBufferCreate(kCFAllocatorDefault, 32, 32, kCVPixelFormatType_32BGRA, attrs, &pb2);
    check_int("ios_create_via_attrs", rc, kCVReturnSuccess);
    check_int("ios_attrs_has_surface", pb2 && CVPixelBufferGetIOSurface(pb2) != NULL, 1);
    if (pb2) {
        CVPixelBufferRelease(pb2);
    }
    CFRelease(attrs);
    CFRelease(empty_ios);
    check_int("iosurface_suite_ok", 1, 1);
}

static void test_pixelbuffer_pool(void) {
    CVPixelBufferPoolRef bad_pool = NULL;
    CVPixelBufferPoolRef *null_pool_out = NULL;
    check_int("pool_err_null_out",
              CVPixelBufferPoolCreate(kCFAllocatorDefault, NULL, NULL, null_pool_out),
              kCVReturnInvalidArgument);
    check_int("pool_err_null_attrs",
              CVPixelBufferPoolCreate(kCFAllocatorDefault, NULL, NULL, &bad_pool),
              kCVReturnInvalidPixelBufferAttributes);

    CFNumberRef nw = make_int_num(32);
    CFNumberRef nh = make_int_num(32);
    CFNumberRef npf = make_ostype_num(kCVPixelFormatType_32BGRA);
    CFNumberRef nmin = make_int_num(2);
    const void *pba_k[3] = {kCVPixelBufferWidthKey, kCVPixelBufferHeightKey,
                            kCVPixelBufferPixelFormatTypeKey};
    const void *pba_v[3] = {nw, nh, npf};
    CFDictionaryRef pba =
        CFDictionaryCreate(kCFAllocatorDefault, pba_k, pba_v, 3, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    const void *pa_k[1] = {kCVPixelBufferPoolMinimumBufferCountKey};
    const void *pa_v[1] = {nmin};
    CFDictionaryRef pa =
        CFDictionaryCreate(kCFAllocatorDefault, pa_k, pa_v, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);

    CVPixelBufferPoolRef pool = NULL;
    CVReturn rc = CVPixelBufferPoolCreate(kCFAllocatorDefault, pa, pba, &pool);
    check_int("pool_create", rc, kCVReturnSuccess);
    check_int("pool_get_attrs_nonnull", CVPixelBufferPoolGetAttributes(pool) != NULL, 1);
    check_int("pool_get_pb_attrs_nonnull", CVPixelBufferPoolGetPixelBufferAttributes(pool) != NULL,
              1);

    CFNumberRef nthr = make_int_num(2);
    const void *aux_k[1] = {kCVPixelBufferPoolAllocationThresholdKey};
    const void *aux_v[1] = {nthr};
    CFDictionaryRef aux =
        CFDictionaryCreate(kCFAllocatorDefault, aux_k, aux_v, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);

    CVPixelBufferRef b1 = NULL;
    CVPixelBufferRef b2 = NULL;
    CVPixelBufferRef b3 = NULL;
    CVPixelBufferRef b4 = NULL;
    check_int(
        "pool_alloc1",
        CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(kCFAllocatorDefault, pool, aux, &b1),
        kCVReturnSuccess);
    check_int(
        "pool_alloc2",
        CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(kCFAllocatorDefault, pool, aux, &b2),
        kCVReturnSuccess);
    check_int(
        "pool_alloc3_exceeds",
        CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(kCFAllocatorDefault, pool, aux, &b3),
        kCVReturnWouldExceedAllocationThreshold);
    check_int("pool_alloc3_out_null", b3 == NULL, 1);

    CVPixelBufferLockBaseAddress(b1, 0);
    void *addr1 = CVPixelBufferGetBaseAddress(b1);
    CVPixelBufferUnlockBaseAddress(b1, 0);
    CVBufferSetAttachment(b1, CFSTR("stale_key"), CFSTR("stale_val"),
                          kCVAttachmentMode_ShouldPropagate);
    CVPixelBufferRelease(b1);

    check_int(
        "pool_alloc4_after_release",
        CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(kCFAllocatorDefault, pool, aux, &b4),
        kCVReturnSuccess);
    CVPixelBufferLockBaseAddress(b4, 0);
    void *addr4 = CVPixelBufferGetBaseAddress(b4);
    CVPixelBufferUnlockBaseAddress(b4, 0);
    check_int("pool_backing_reused", addr1 != NULL && addr4 == addr1, 1);
    check_int("pool_recycled_attachments_clean", CVBufferHasAttachment(b4, CFSTR("stale_key")), 0);

    CVPixelBufferRelease(b2);
    CVPixelBufferRelease(b4);

    CVPixelBufferPoolFlush(pool, kCVPixelBufferPoolFlushExcessBuffers);
    CVPixelBufferRef b5 = NULL;
    check_int("pool_alloc_after_flush",
              CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &b5), kCVReturnSuccess);
    if (b5) {
        CVPixelBufferRelease(b5);
    }

    CFRelease(aux);
    CFRelease(nthr);
    CFRelease(pa);
    CFRelease(pba);
    CFRelease(nmin);
    CFRelease(npf);
    CFRelease(nh);
    CFRelease(nw);
    CVPixelBufferPoolRelease(pool);
}

int main(void) {
    test_key_constants();
    test_attachments_and_geometry();
    test_pixelbuffer_planar_and_locks();
    test_create_with_bytes_and_errors();
    test_iosurface_roundtrip();
    test_pixelbuffer_pool();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-COREVIDEO-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
