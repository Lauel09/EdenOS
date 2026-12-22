/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity oracle for FND-COREVIDEO-1:
 *   - Exact string values of all 37 CoreVideo CFStringRef constants
 *   - CVPixelBufferCreateWithPlanarBytes (2-plane 420v & 3-plane y420)
 *   - Invalid-argument rejection (kCVReturnInvalidArgument)
 *
 * Strictly macOS-clean C: links only -framework CoreVideo -framework CoreFoundation.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond)
        g_fails++;
    printf("CHECK %s: ok=%d\n", name, cond ? 1 : 0);
}

static void check_key(const char *name, CFStringRef key) {
    char buf[256];
    memset(buf, 0, sizeof(buf));
    int ok = 0;
    if (key && CFStringGetCString(key, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8) &&
        buf[0] != '\0') {
        ok = 1;
    }
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: val=%s ok=%d\n", name, ok ? buf : "<NULL>", ok);
}

typedef struct {
    int calls;
    void *refCon;
    const void *dataPtr;
    size_t dataSize;
    size_t numberOfPlanes;
    const void *planes[4];
} ReleaseRecord;

static void planar_release_cb(void *releaseRefCon, const void *dataPtr, size_t dataSize,
                              size_t numberOfPlanes, const void *planeAddresses[]) {
    ReleaseRecord *rec = (ReleaseRecord *)releaseRefCon;
    if (!rec)
        return;
    rec->calls++;
    rec->refCon = releaseRefCon;
    rec->dataPtr = dataPtr;
    rec->dataSize = dataSize;
    rec->numberOfPlanes = numberOfPlanes;
    for (size_t i = 0; i < numberOfPlanes && i < 4; i++) {
        rec->planes[i] = planeAddresses ? planeAddresses[i] : NULL;
    }
}

static void test_all_keys(void) {
    check_key("kCVImageBufferColorPrimaries_ITU_R_709_2", kCVImageBufferColorPrimaries_ITU_R_709_2);
    check_key("kCVImageBufferColorPrimaries_ITU_R_2020", kCVImageBufferColorPrimaries_ITU_R_2020);
    check_key("kCVImageBufferColorPrimaries_P3_D65", kCVImageBufferColorPrimaries_P3_D65);
    check_key("kCVImageBufferColorPrimaries_SMPTE_C", kCVImageBufferColorPrimaries_SMPTE_C);
    check_key("kCVImageBufferColorPrimaries_DCI_P3", kCVImageBufferColorPrimaries_DCI_P3);
    check_key("kCVImageBufferColorPrimaries_EBU_3213", kCVImageBufferColorPrimaries_EBU_3213);
    check_key("kCVImageBufferColorPrimaries_P22", kCVImageBufferColorPrimaries_P22);

    check_key("kCVImageBufferYCbCrMatrix_ITU_R_601_4", kCVImageBufferYCbCrMatrix_ITU_R_601_4);
    check_key("kCVImageBufferYCbCrMatrix_ITU_R_709_2", kCVImageBufferYCbCrMatrix_ITU_R_709_2);
    check_key("kCVImageBufferYCbCrMatrix_ITU_R_2020", kCVImageBufferYCbCrMatrix_ITU_R_2020);
    check_key("kCVImageBufferYCbCrMatrix_SMPTE_240M_1995",
              kCVImageBufferYCbCrMatrix_SMPTE_240M_1995);

    check_key("kCVImageBufferTransferFunction_ITU_R_709_2",
              kCVImageBufferTransferFunction_ITU_R_709_2);
    check_key("kCVImageBufferTransferFunction_ITU_R_2020",
              kCVImageBufferTransferFunction_ITU_R_2020);
    check_key("kCVImageBufferTransferFunction_ITU_R_2100_HLG",
              kCVImageBufferTransferFunction_ITU_R_2100_HLG);
    check_key("kCVImageBufferTransferFunction_Linear", kCVImageBufferTransferFunction_Linear);
    check_key("kCVImageBufferTransferFunction_SMPTE_240M_1995",
              kCVImageBufferTransferFunction_SMPTE_240M_1995);
    check_key("kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ",
              kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ);
    check_key("kCVImageBufferTransferFunction_SMPTE_ST_428_1",
              kCVImageBufferTransferFunction_SMPTE_ST_428_1);
    check_key("kCVImageBufferTransferFunction_UseGamma", kCVImageBufferTransferFunction_UseGamma);
    check_key("kCVImageBufferTransferFunction_sRGB", kCVImageBufferTransferFunction_sRGB);

    check_key("kCVImageBufferChromaLocationBottomFieldKey",
              kCVImageBufferChromaLocationBottomFieldKey);
    check_key("kCVImageBufferChromaLocation_Left", kCVImageBufferChromaLocation_Left);
    check_key("kCVImageBufferChromaLocation_Bottom", kCVImageBufferChromaLocation_Bottom);
    check_key("kCVImageBufferChromaLocation_BottomLeft", kCVImageBufferChromaLocation_BottomLeft);
    check_key("kCVImageBufferChromaLocation_Center", kCVImageBufferChromaLocation_Center);
    check_key("kCVImageBufferChromaLocation_DV420", kCVImageBufferChromaLocation_DV420);
    check_key("kCVImageBufferChromaLocation_Top", kCVImageBufferChromaLocation_Top);
    check_key("kCVImageBufferChromaLocation_TopLeft", kCVImageBufferChromaLocation_TopLeft);

    check_key("kCVImageBufferPixelAspectRatioKey", kCVImageBufferPixelAspectRatioKey);
    check_key("kCVImageBufferPixelAspectRatioHorizontalSpacingKey",
              kCVImageBufferPixelAspectRatioHorizontalSpacingKey);
    check_key("kCVImageBufferPixelAspectRatioVerticalSpacingKey",
              kCVImageBufferPixelAspectRatioVerticalSpacingKey);

    check_key("kCVImageBufferContentLightLevelInfoKey", kCVImageBufferContentLightLevelInfoKey);
    check_key("kCVImageBufferMasteringDisplayColorVolumeKey",
              kCVImageBufferMasteringDisplayColorVolumeKey);
    check_key("kCVImageBufferAmbientViewingEnvironmentKey",
              kCVImageBufferAmbientViewingEnvironmentKey);
    check_key("kCVImageBufferGammaLevelKey", kCVImageBufferGammaLevelKey);

    check_key("kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey",
              kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey);
    check_key("kCVPixelBufferOpenGLCompatibilityKey", kCVPixelBufferOpenGLCompatibilityKey);
}

static void test_planar_2plane_420v(void) {
    uint8_t ybuf[32 * 16];
    uint8_t uvbuf[32 * 8];
    memset(ybuf, 0x11, sizeof(ybuf));
    memset(uvbuf, 0x22, sizeof(uvbuf));

    void *addrs[2] = {ybuf, uvbuf};
    size_t widths[2] = {32, 16};
    size_t heights[2] = {16, 8};
    size_t bprs[2] = {32, 32};
    size_t total_size = sizeof(ybuf) + sizeof(uvbuf);
    ReleaseRecord rec;
    memset(&rec, 0, sizeof(rec));
    CVPixelBufferRef pb = NULL;

    CVReturn rc = CVPixelBufferCreateWithPlanarBytes(
        kCFAllocatorDefault, 32, 16, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, ybuf,
        total_size, 2, addrs, widths, heights, bprs, planar_release_cb, &rec, NULL, &pb);
    /* Clobber caller stack array to ensure implementation copied plane pointers. */
    addrs[0] = NULL;
    addrs[1] = NULL;

    check_bool("planar_420v_create", rc == kCVReturnSuccess && pb != NULL);
    if (!pb)
        return;

    check_bool("planar_420v_is_planar", CVPixelBufferIsPlanar(pb) == true);
    check_bool("planar_420v_plane_count", CVPixelBufferGetPlaneCount(pb) == 2);
    check_bool("planar_420v_dims", CVPixelBufferGetWidth(pb) == 32 &&
                                       CVPixelBufferGetHeight(pb) == 16 &&
                                       CVPixelBufferGetPixelFormatType(pb) ==
                                           kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange &&
                                       CVPixelBufferGetDataSize(pb) == total_size);
    check_bool("planar_420v_plane0_geom", CVPixelBufferGetWidthOfPlane(pb, 0) == 32 &&
                                              CVPixelBufferGetHeightOfPlane(pb, 0) == 16 &&
                                              CVPixelBufferGetBytesPerRowOfPlane(pb, 0) == 32);
    check_bool("planar_420v_plane1_geom", CVPixelBufferGetWidthOfPlane(pb, 1) == 16 &&
                                              CVPixelBufferGetHeightOfPlane(pb, 1) == 8 &&
                                              CVPixelBufferGetBytesPerRowOfPlane(pb, 1) == 32);

    CVReturn lrc = CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *p0 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    uint8_t *p1 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    check_bool("planar_420v_lock_addrs", lrc == kCVReturnSuccess && p0 == ybuf && p1 == uvbuf);
    if (p0 && p1) {
        p0[0] = 0xA5;
        p0[sizeof(ybuf) - 1] = 0x5A;
        p1[0] = 0xC3;
        p1[sizeof(uvbuf) - 1] = 0x3C;
    }
    CVReturn urc = CVPixelBufferUnlockBaseAddress(pb, 0);
    check_bool("planar_420v_rw_roundtrip", urc == kCVReturnSuccess && ybuf[0] == 0xA5 &&
                                               ybuf[sizeof(ybuf) - 1] == 0x5A && uvbuf[0] == 0xC3 &&
                                               uvbuf[sizeof(uvbuf) - 1] == 0x3C);

    CFRelease(pb);
    check_bool("planar_420v_release_cb", rec.calls == 1 && rec.refCon == &rec &&
                                             rec.dataPtr == ybuf && rec.dataSize == total_size &&
                                             rec.numberOfPlanes == 2 && rec.planes[0] == ybuf &&
                                             rec.planes[1] == uvbuf);
}

static void test_planar_3plane_y420(void) {
    uint8_t ybuf[24 * 12];
    uint8_t ubuf[12 * 6];
    uint8_t vbuf[12 * 6];
    memset(ybuf, 0x10, sizeof(ybuf));
    memset(ubuf, 0x20, sizeof(ubuf));
    memset(vbuf, 0x30, sizeof(vbuf));

    void *addrs[3] = {ybuf, ubuf, vbuf};
    size_t widths[3] = {24, 12, 12};
    size_t heights[3] = {12, 6, 6};
    size_t bprs[3] = {24, 12, 12};
    ReleaseRecord rec;
    memset(&rec, 0, sizeof(rec));
    CVPixelBufferRef pb = NULL;

    CVReturn rc = CVPixelBufferCreateWithPlanarBytes(
        kCFAllocatorDefault, 24, 12, kCVPixelFormatType_420YpCbCr8Planar, NULL, 0, 3, addrs, widths,
        heights, bprs, planar_release_cb, &rec, NULL, &pb);
    addrs[0] = NULL;
    addrs[1] = NULL;
    addrs[2] = NULL;

    check_bool("planar_y420_create", rc == kCVReturnSuccess && pb != NULL);
    if (!pb)
        return;

    check_bool("planar_y420_is_planar", CVPixelBufferIsPlanar(pb) == true);
    check_bool("planar_y420_plane_count", CVPixelBufferGetPlaneCount(pb) == 3);
    check_bool("planar_y420_geom", CVPixelBufferGetWidthOfPlane(pb, 0) == 24 &&
                                       CVPixelBufferGetHeightOfPlane(pb, 0) == 12 &&
                                       CVPixelBufferGetBytesPerRowOfPlane(pb, 0) == 24 &&
                                       CVPixelBufferGetWidthOfPlane(pb, 1) == 12 &&
                                       CVPixelBufferGetHeightOfPlane(pb, 1) == 6 &&
                                       CVPixelBufferGetBytesPerRowOfPlane(pb, 1) == 12 &&
                                       CVPixelBufferGetWidthOfPlane(pb, 2) == 12 &&
                                       CVPixelBufferGetHeightOfPlane(pb, 2) == 6 &&
                                       CVPixelBufferGetBytesPerRowOfPlane(pb, 2) == 12);

    CVReturn lrc = CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *p0 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    uint8_t *p1 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    uint8_t *p2 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 2);
    check_bool("planar_y420_lock_addrs",
               lrc == kCVReturnSuccess && p0 == ybuf && p1 == ubuf && p2 == vbuf);
    if (p0 && p1 && p2) {
        p0[5] = 0x71;
        p1[3] = 0x72;
        p2[4] = 0x73;
    }
    CVReturn urc = CVPixelBufferUnlockBaseAddress(pb, 0);
    check_bool("planar_y420_rw_roundtrip",
               urc == kCVReturnSuccess && ybuf[5] == 0x71 && ubuf[3] == 0x72 && vbuf[4] == 0x73);

    CFRelease(pb);
    check_bool("planar_y420_release_cb", rec.calls == 1 && rec.refCon == &rec &&
                                             rec.dataPtr == NULL && rec.dataSize == 0 &&
                                             rec.numberOfPlanes == 3 && rec.planes[0] == ybuf &&
                                             rec.planes[1] == ubuf && rec.planes[2] == vbuf);
}

static void test_invalid_args(void) {
    uint8_t ybuf[16 * 8];
    uint8_t uvbuf[16 * 4];
    void *addrs[2] = {ybuf, uvbuf};
    size_t widths[2] = {16, 8};
    size_t heights[2] = {8, 4};
    size_t bprs[2] = {16, 16};
    CVPixelBufferRef pb = NULL;
    CVPixelBufferRef *null_out = NULL;
    void **null_addrs = NULL;

    CVReturn r_out = CVPixelBufferCreateWithPlanarBytes(
        NULL, 16, 8, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, 0, 2, addrs, widths,
        heights, bprs, NULL, NULL, NULL, null_out);
    CVReturn r_w = CVPixelBufferCreateWithPlanarBytes(
        NULL, 0, 8, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, 0, 2, addrs, widths,
        heights, bprs, NULL, NULL, NULL, &pb);
    CVReturn r_h = CVPixelBufferCreateWithPlanarBytes(
        NULL, 16, 0, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, 0, 2, addrs, widths,
        heights, bprs, NULL, NULL, NULL, &pb);
    CVReturn r_np = CVPixelBufferCreateWithPlanarBytes(
        NULL, 16, 8, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, 0, 0, addrs, widths,
        heights, bprs, NULL, NULL, NULL, &pb);
    CVReturn r_addr = CVPixelBufferCreateWithPlanarBytes(
        NULL, 16, 8, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, 0, 2, null_addrs,
        widths, heights, bprs, NULL, NULL, NULL, &pb);

    check_bool("planar_invalid_out_null", r_out == kCVReturnInvalidArgument);
    check_bool("planar_invalid_width_zero", r_w == kCVReturnInvalidArgument);
    check_bool("planar_invalid_height_zero", r_h == kCVReturnInvalidArgument);
    check_bool("planar_invalid_planes_zero", r_np == kCVReturnInvalidArgument);
    check_bool("planar_invalid_addrs_null", r_addr == kCVReturnInvalidArgument);
}

int main(void) {
    test_all_keys();
    test_planar_2plane_420v();
    test_planar_3plane_y420();
    test_invalid_args();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-COREVIDEO-PLANAR-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
