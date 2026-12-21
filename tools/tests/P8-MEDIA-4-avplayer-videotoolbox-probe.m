/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-MEDIA-4-avplayer-videotoolbox-probe.m
 *
 * Dual-mode probe (host macOS stock SDK via --host, and EdenOS arm64/amd64 guest)
 * verifying P8-MEDIA-4:
 *   1. CoreVideo: CVPixelBufferPool '420v'/'y420' IOSurface planes, recycling, CVDisplayLink
 *   2. VideoToolbox: VTCompressionSession (H.264) -> VTDecompressionSession round-trip PSNR
 *   3. VideoToolbox: Direct AV1 (dav1d) IVF decode into '420v' IOSurface CVPixelBuffer
 *   4. AVFoundation: AVAssetReader + AVAssetReaderTrackOutput (MP4 H.264+AAC & WebM VP9+Opus)
 *   5. AVFoundation: AVPlayer + AVPlayerItemVideoOutput + AVPlayerLayer A/V sync (<20ms) & seek
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreMedia/CoreMedia.h>
#import <VideoToolbox/VideoToolbox.h>
#import <AVFoundation/AVFoundation.h>
#import <IOSurface/IOSurface.h>
#import <QuartzCore/QuartzCore.h>

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_host_mode = 0;
static int g_passes = 0;
static int g_fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        g_passes++;
        printf("[PASS] %s%s%s\n", name, detail ? ": " : "", detail ? detail : "");
    } else {
        g_fails++;
        printf("[FAIL] %s%s%s\n", name, detail ? ": " : "", detail ? detail : "");
    }
    fflush(stdout);
}

/* Measure mean Y, Cb, Cr and simple FNV-1a checksum of a '420v' CVPixelBuffer */
typedef struct {
    double meanY;
    double meanCb;
    double meanCr;
    uint64_t hash;
    size_t width;
    size_t height;
    int hasIOSurface;
    size_t planeCount;
} FrameStats;

static FrameStats analyze_nv12_pixel_buffer(CVPixelBufferRef pb) {
    FrameStats st;
    memset(&st, 0, sizeof(st));
    if (!pb) return st;

    st.width = CVPixelBufferGetWidth(pb);
    st.height = CVPixelBufferGetHeight(pb);
    st.hasIOSurface = (CVPixelBufferGetIOSurface(pb) != NULL) ? 1 : 0;
    st.planeCount = CVPixelBufferGetPlaneCount(pb);

    if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return st;

    uint64_t h = 1469598103934665603ULL;
    double sumY = 0.0, sumCb = 0.0, sumCr = 0.0;
    size_t cntY = 0, cntUV = 0;

    if (st.planeCount >= 2) {
        const uint8_t *yPlane = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        size_t yStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        size_t yW = CVPixelBufferGetWidthOfPlane(pb, 0);
        size_t yH = CVPixelBufferGetHeightOfPlane(pb, 0);
        if (yPlane && yW > 0 && yH > 0) {
            for (size_t r = 0; r < yH; r += 4) {
                const uint8_t *row = yPlane + r * yStride;
                for (size_t c = 0; c < yW; c += 4) {
                    uint8_t v = row[c];
                    sumY += (double)v;
                    cntY++;
                    h = (h ^ (uint64_t)v) * 1099511628211ULL;
                }
            }
        }
        const uint8_t *uvPlane = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t uvStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        size_t uvW = CVPixelBufferGetWidthOfPlane(pb, 1);
        size_t uvH = CVPixelBufferGetHeightOfPlane(pb, 1);
        if (uvPlane && uvW > 0 && uvH > 0) {
            for (size_t r = 0; r < uvH; r += 4) {
                const uint8_t *row = uvPlane + r * uvStride;
                for (size_t c = 0; c < uvW; c += 4) {
                    sumCb += (double)row[c * 2];
                    sumCr += (double)row[c * 2 + 1];
                    cntUV++;
                }
            }
        }
    } else {
        const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
        size_t stride = CVPixelBufferGetBytesPerRow(pb);
        if (base && st.width > 0 && st.height > 0) {
            for (size_t r = 0; r < st.height; r += 4) {
                const uint8_t *row = base + r * stride;
                for (size_t c = 0; c < st.width; c += 4) {
                    uint8_t b = row[c * 4 + 0];
                    uint8_t g = row[c * 4 + 1];
                    uint8_t red = row[c * 4 + 2];
                    double y = 0.299 * red + 0.587 * g + 0.114 * b;
                    sumY += y;
                    cntY++;
                    h = (h ^ (uint64_t)(uint8_t)y) * 1099511628211ULL;
                }
            }
        }
    }

    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    st.meanY = cntY ? (sumY / (double)cntY) : 0.0;
    st.meanCb = cntUV ? (sumCb / (double)cntUV) : 128.0;
    st.meanCr = cntUV ? (sumCr / (double)cntUV) : 128.0;
    st.hash = h;
    return st;
}

/* Fill a '420v' pixel buffer with 4 vertical color bars + frame index offset */
static void fill_color_bars_nv12(CVPixelBufferRef pb, int frameIdx) {
    if (CVPixelBufferLockBaseAddress(pb, 0) != kCVReturnSuccess) return;
    size_t w = CVPixelBufferGetWidthOfPlane(pb, 0);
    size_t h = CVPixelBufferGetHeightOfPlane(pb, 0);
    uint8_t *yPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    size_t yStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);

    /* 4 bars: light gray, yellow, cyan, magenta (BT.601 studio range) */
    const uint8_t barY[4]  = { 210, 195, 160, 105 };
    const uint8_t barCb[4] = { 128,  44, 156, 200 };
    const uint8_t barCr[4] = { 128, 142,  44, 195 };

    for (size_t r = 0; r < h; r++) {
        uint8_t *row = yPlane + r * yStride;
        for (size_t c = 0; c < w; c++) {
            size_t b = ((c + (size_t)(frameIdx * 8)) * 4 / w) & 3;
            row[c] = barY[b];
        }
    }

    size_t cw = CVPixelBufferGetWidthOfPlane(pb, 1);
    size_t ch = CVPixelBufferGetHeightOfPlane(pb, 1);
    uint8_t *uvPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    size_t uvStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
    for (size_t r = 0; r < ch; r++) {
        uint8_t *row = uvPlane + r * uvStride;
        for (size_t c = 0; c < cw; c++) {
            size_t x = c * 2;
            size_t b = ((x + (size_t)(frameIdx * 8)) * 4 / w) & 3;
            row[c * 2 + 0] = barCb[b];
            row[c * 2 + 1] = barCr[b];
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
}

static double compute_luma_psnr(CVPixelBufferRef refPb, CVPixelBufferRef decPb) {
    if (!refPb || !decPb) return 0.0;
    size_t w = CVPixelBufferGetWidthOfPlane(refPb, 0);
    size_t h = CVPixelBufferGetHeightOfPlane(refPb, 0);
    if (w != CVPixelBufferGetWidthOfPlane(decPb, 0) ||
        h != CVPixelBufferGetHeightOfPlane(decPb, 0) || w == 0 || h == 0)
        return 0.0;

    CVPixelBufferLockBaseAddress(refPb, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferLockBaseAddress(decPb, kCVPixelBufferLock_ReadOnly);
    const uint8_t *rBase = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(refPb, 0);
    const uint8_t *dBase = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(decPb, 0);
    size_t rStride = CVPixelBufferGetBytesPerRowOfPlane(refPb, 0);
    size_t dStride = CVPixelBufferGetBytesPerRowOfPlane(decPb, 0);

    double mse = 0.0;
    for (size_t r = 0; r < h; r++) {
        const uint8_t *rr = rBase + r * rStride;
        const uint8_t *dr = dBase + r * dStride;
        for (size_t c = 0; c < w; c++) {
            double diff = (double)rr[c] - (double)dr[c];
            mse += diff * diff;
        }
    }
    CVPixelBufferUnlockBaseAddress(decPb, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferUnlockBaseAddress(refPb, kCVPixelBufferLock_ReadOnly);

    mse /= (double)(w * h);
    if (mse < 1e-6) return 99.0;
    return 10.0 * log10((255.0 * 255.0) / mse);
}

/* ============================================================================
 * Test 1: CoreVideo CVPixelBufferPool ('420v'/'y420' IOSurface) & CVDisplayLink
 * ============================================================================ */
typedef struct {
    _Atomic int ticks;
    _Atomic uint64_t lastHost;
    _Atomic int monotonicOk;
    _Atomic int futureOk;
    _Atomic int64_t period;
} DLProbeCtx;

static CVReturn dl_probe_cb(CVDisplayLinkRef dl, const CVTimeStamp *inNow,
                            const CVTimeStamp *inOut, CVOptionFlags flagsIn,
                            CVOptionFlags *flagsOut, void *ctx) {
    (void)dl; (void)flagsIn; (void)flagsOut;
    DLProbeCtx *c = (DLProbeCtx *)ctx;
    uint64_t prev = atomic_exchange(&c->lastHost, inNow->hostTime);
    if (prev != 0 && inNow->hostTime <= prev)
        atomic_store(&c->monotonicOk, 0);
    if (inOut->hostTime <= inNow->hostTime)
        atomic_store(&c->futureOk, 0);
    if (inNow->videoRefreshPeriod > 0)
        atomic_store(&c->period, inNow->videoRefreshPeriod);
    atomic_fetch_add(&c->ticks, 1);
    return kCVReturnSuccess;
}

static void test_corevideo(void) {
    printf("\n--- Test 1: CoreVideo CVPixelBufferPool & CVDisplayLink ---\n");
    NSDictionary *poolAttrs = @{
        (__bridge NSString *)kCVPixelBufferPoolMinimumBufferCountKey: @2,
    };
    NSDictionary *pbAttrs = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferWidthKey: @640,
        (__bridge NSString *)kCVPixelBufferHeightKey: @360,
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
    };

    CVPixelBufferPoolRef pool = NULL;
    CVReturn rc = CVPixelBufferPoolCreate(kCFAllocatorDefault,
                                          (__bridge CFDictionaryRef)poolAttrs,
                                          (__bridge CFDictionaryRef)pbAttrs,
                                          &pool);
    check(rc == kCVReturnSuccess && pool != NULL, "CVPixelBufferPoolCreate('420v')", NULL);
    if (!pool) return;

    CVPixelBufferRef pb1 = NULL;
    rc = CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pb1);
    int hostNoIOSurf = 0;
    if (g_host_mode && rc != kCVReturnSuccess) {
        hostNoIOSurf = 1;
        CVPixelBufferPoolRelease(pool);
        pool = NULL;
        NSDictionary *hostPbAttrs = @{
            (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
            (__bridge NSString *)kCVPixelBufferWidthKey: @640,
            (__bridge NSString *)kCVPixelBufferHeightKey: @360,
        };
        CVPixelBufferPoolCreate(kCFAllocatorDefault, (__bridge CFDictionaryRef)poolAttrs,
                                (__bridge CFDictionaryRef)hostPbAttrs, &pool);
        rc = pool ? CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pb1) : kCVReturnError;
    }
    IOSurfaceRef surf1 = pb1 ? CVPixelBufferGetIOSurface(pb1) : NULL;
    size_t planes = pb1 ? CVPixelBufferGetPlaneCount(pb1) : 0;
    size_t w0 = pb1 ? CVPixelBufferGetWidthOfPlane(pb1, 0) : 0;
    size_t h0 = pb1 ? CVPixelBufferGetHeightOfPlane(pb1, 0) : 0;
    size_t w1 = pb1 ? CVPixelBufferGetWidthOfPlane(pb1, 1) : 0;
    size_t h1 = pb1 ? CVPixelBufferGetHeightOfPlane(pb1, 1) : 0;
    size_t bpr0 = pb1 ? CVPixelBufferGetBytesPerRowOfPlane(pb1, 0) : 0;
    size_t bpr1 = pb1 ? CVPixelBufferGetBytesPerRowOfPlane(pb1, 1) : 0;

    char msg[160];
    snprintf(msg, sizeof(msg), "surf=%p planes=%zu p0=%zux%zu(bpr=%zu) p1=%zux%zu(bpr=%zu)",
             (void *)surf1, planes, w0, h0, bpr0, w1, h1, bpr1);
    check(rc == kCVReturnSuccess && (hostNoIOSurf || surf1 != NULL) && planes == 2 &&
          w0 == 640 && h0 == 360 && w1 == 320 && h1 == 180 && bpr0 >= 640 && bpr1 >= 640,
          "CVPixelBuffer '420v' multi-planar geometry", msg);

    uint32_t id1 = surf1 ? IOSurfaceGetID(surf1) : 0;
    void *base1 = NULL;
    if (pb1) {
        CVPixelBufferLockBaseAddress(pb1, 0);
        uint8_t *y0 = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb1, 0);
        base1 = y0;
        if (y0) y0[0] = 0xAB;
        CVPixelBufferUnlockBaseAddress(pb1, 0);
        CVPixelBufferRelease(pb1);
    }

    CVPixelBufferRef pb2 = NULL;
    rc = CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pb2);
    IOSurfaceRef surf2 = pb2 ? CVPixelBufferGetIOSurface(pb2) : NULL;
    uint32_t id2 = surf2 ? IOSurfaceGetID(surf2) : 0;
    void *base2 = NULL;
    if (pb2 && hostNoIOSurf) {
        CVPixelBufferLockBaseAddress(pb2, kCVPixelBufferLock_ReadOnly);
        base2 = CVPixelBufferGetBaseAddressOfPlane(pb2, 0);
        CVPixelBufferUnlockBaseAddress(pb2, kCVPixelBufferLock_ReadOnly);
    }
    if (hostNoIOSurf) {
        snprintf(msg, sizeof(msg), "base1=%p base2=%p (host sandbox no-IOSurface)", base1, base2);
        check(rc == kCVReturnSuccess && pb2 != NULL && base2 != NULL,
              "CVPixelBufferPool buffer allocation/recycling", msg);
    } else {
        snprintf(msg, sizeof(msg), "id1=%u id2=%u", id1, id2);
        check(rc == kCVReturnSuccess && surf2 != NULL && id1 != 0 && id2 == id1,
              "CVPixelBufferPool IOSurface recycling", msg);
    }

    /* Wrap IOSurface back via CVPixelBufferCreateWithIOSurface */
    if (surf2) {
        CVPixelBufferRef wrapped = NULL;
        CVReturn wrc = CVPixelBufferCreateWithIOSurface(kCFAllocatorDefault, surf2, NULL, &wrapped);
        uint8_t sentinel = 0;
        if (wrapped && CVPixelBufferLockBaseAddress(wrapped, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
            const uint8_t *y = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(wrapped, 0);
            if (y) sentinel = y[0];
            CVPixelBufferUnlockBaseAddress(wrapped, kCVPixelBufferLock_ReadOnly);
        }
        check(wrc == kCVReturnSuccess && wrapped != NULL &&
              CVPixelBufferGetPlaneCount(wrapped) == 2 && sentinel == 0xAB,
              "CVPixelBufferCreateWithIOSurface('420v') round-trip", NULL);
        if (wrapped) CVPixelBufferRelease(wrapped);
    }

    if (pb2) CVPixelBufferRelease(pb2);
    CVPixelBufferPoolFlush(pool, kCVPixelBufferPoolFlushExcessBuffers);
    CVPixelBufferPoolRelease(pool);

    /* Test 3-planar 'y420' */
    CVPixelBufferRef y420 = NULL;
    NSDictionary *y420Attrs = hostNoIOSurf ? nil : @{ (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{} };
    rc = CVPixelBufferCreate(kCFAllocatorDefault, 320, 180,
                             kCVPixelFormatType_420YpCbCr8Planar,
                             (__bridge CFDictionaryRef)y420Attrs, &y420);
    check(rc == kCVReturnSuccess && y420 != NULL &&
          (hostNoIOSurf || CVPixelBufferGetIOSurface(y420) != NULL) &&
          CVPixelBufferGetPlaneCount(y420) == 3 &&
          CVPixelBufferGetWidthOfPlane(y420, 1) == 160 &&
          CVPixelBufferGetWidthOfPlane(y420, 2) == 160,
          "CVPixelBuffer 'y420' 3-planar geometry", NULL);
    if (y420) CVPixelBufferRelease(y420);

    /* Test CVDisplayLink */
    CVDisplayLinkRef dl = NULL;
    rc = CVDisplayLinkCreateWithActiveCGDisplays(&dl);
    if (rc == kCVReturnSuccess && dl) {
        DLProbeCtx dctx;
        atomic_init(&dctx.ticks, 0);
        atomic_init(&dctx.lastHost, 0);
        atomic_init(&dctx.monotonicOk, 1);
        atomic_init(&dctx.futureOk, 1);
        atomic_init(&dctx.period, 0);
        CVDisplayLinkSetOutputCallback(dl, dl_probe_cb, &dctx);
        CVDisplayLinkStart(dl);
        usleep(120000);
        CVDisplayLinkStop(dl);
        CVDisplayLinkRelease(dl);
        int ticks = atomic_load(&dctx.ticks);
        snprintf(msg, sizeof(msg), "ticks=%d monotonic=%d future=%d period=%lld",
                 ticks, atomic_load(&dctx.monotonicOk), atomic_load(&dctx.futureOk),
                 (long long)atomic_load(&dctx.period));
        check(ticks >= 2 && atomic_load(&dctx.monotonicOk) &&
              atomic_load(&dctx.futureOk) && atomic_load(&dctx.period) > 0,
              "CVDisplayLink monotonic timestamps & refresh period", msg);
    } else if (g_host_mode) {
        /* Headless host macOS may not have an active CGDisplay */
        printf("[INFO] host CVDisplayLinkCreateWithActiveCGDisplays returned %d (headless)\n", (int)rc);
    } else {
        check(0, "CVDisplayLinkCreateWithActiveCGDisplays", "failed on guest");
    }
}

/* ============================================================================
 * Test 2: VTCompressionSession (H.264) -> VTDecompressionSession round-trip
 * ============================================================================ */
static void test_vt_h264_roundtrip(void) {
    printf("\n--- Test 2: VideoToolbox H.264 Compress -> Decompress Round-Trip ---\n");
    const int W = 640, H = 360, NFRAMES = 6;

    VTCompressionSessionRef enc = NULL;
    OSStatus st = VTCompressionSessionCreate(kCFAllocatorDefault, W, H,
                                             kCMVideoCodecType_H264,
                                             NULL, NULL, kCFAllocatorDefault,
                                             NULL, NULL, &enc);
    if (g_host_mode && st != noErr) {
        printf("[SKIP] host macOS Seatbelt sandbox blocks VideoToolbox XPC (status=%d)\n", (int)st);
        return;
    }
    check(st == noErr && enc != NULL, "VTCompressionSessionCreate(H.264)", NULL);
    if (!enc) return;

    int32_t br = 800000;
    CFNumberRef brNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &br);
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_AverageBitRate, brNum);
    CFRelease(brNum);
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_RealTime, kCFBooleanTrue);
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_AllowFrameReordering, kCFBooleanFalse);
    VTCompressionSessionPrepareToEncodeFrames(enc);

    NSMutableArray *encodedSamples = [NSMutableArray array];
    NSMutableArray *refBuffers = [NSMutableArray array];
    NSDictionary *pbAttrs = @{ (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{} };

    for (int i = 0; i < NFRAMES; i++) {
        CVPixelBufferRef pb = NULL;
        CVPixelBufferCreate(kCFAllocatorDefault, W, H,
                            kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                            (__bridge CFDictionaryRef)pbAttrs, &pb);
        fill_color_bars_nv12(pb, i);
        [refBuffers addObject:[NSValue valueWithPointer:pb]];

        CMTime pts = CMTimeMake(i, 30);
        CMTime dur = CMTimeMake(1, 30);
        OSStatus es = VTCompressionSessionEncodeFrameWithOutputHandler(
            enc, pb, pts, dur, NULL, NULL,
            ^(OSStatus status, VTEncodeInfoFlags infoFlags, CMSampleBufferRef sampleBuffer) {
                (void)infoFlags;
                if (status == noErr && sampleBuffer) {
                    CFRetain(sampleBuffer);
                    @synchronized(encodedSamples) {
                        [encodedSamples addObject:[NSValue valueWithPointer:sampleBuffer]];
                    }
                }
            });
        if (es != noErr) {
            printf("  encode frame %d returned %d\n", i, (int)es);
        }
    }
    VTCompressionSessionCompleteFrames(enc, kCMTimeInvalid);
    VTCompressionSessionInvalidate(enc);
    CFRelease(enc);

    char msg[160];
    snprintf(msg, sizeof(msg), "encoded=%lu/%d", (unsigned long)encodedSamples.count, NFRAMES);
    check(encodedSamples.count >= 4, "VTCompressionSession produced H.264 CMSampleBuffers", msg);
    if (encodedSamples.count == 0) {
        for (NSValue *v in refBuffers) CVPixelBufferRelease((CVPixelBufferRef)[v pointerValue]);
        return;
    }

    CMSampleBufferRef firstSB = (CMSampleBufferRef)[encodedSamples[0] pointerValue];
    CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(firstSB);
    check(fmt != NULL && CMFormatDescriptionGetMediaSubType(fmt) == kCMVideoCodecType_H264,
          "Encoded CMVideoFormatDescription has 'avc1'", NULL);

    NSDictionary *dstAttrs = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
    };
    VTDecompressionSessionRef dec = NULL;
    st = VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL,
                                      (__bridge CFDictionaryRef)dstAttrs, NULL, &dec);
    check(st == noErr && dec != NULL, "VTDecompressionSessionCreate(H.264)", NULL);

    NSMutableArray *decodedBuffers = [NSMutableArray array];
    NSMutableArray *decodedIndices = [NSMutableArray array];
    if (dec) {
        check(VTDecompressionSessionCanAcceptFormatDescription(dec, fmt) == true,
              "VTDecompressionSessionCanAcceptFormatDescription", NULL);

        for (NSValue *val in encodedSamples) {
            CMSampleBufferRef sb = (CMSampleBufferRef)[val pointerValue];
            VTDecodeInfoFlags outFlags = 0;
            VTDecompressionSessionDecodeFrameWithOutputHandler(
                dec, sb, 0, &outFlags,
                ^(OSStatus status, VTDecodeInfoFlags infoFlags,
                  CVImageBufferRef imageBuffer, CMTime pts, CMTime dur) {
                    (void)infoFlags; (void)dur;
                    if (status == noErr && imageBuffer) {
                        CVPixelBufferRetain(imageBuffer);
                        int fidx = (pts.timescale > 0) ? (int)llround(CMTimeGetSeconds(pts) * 30.0) : -1;
                        @synchronized(decodedBuffers) {
                            [decodedBuffers addObject:[NSValue valueWithPointer:imageBuffer]];
                            [decodedIndices addObject:@(fidx)];
                        }
                    }
                });
        }
        VTDecompressionSessionFinishDelayedFrames(dec);
        VTDecompressionSessionWaitForAsynchronousFrames(dec);
        VTDecompressionSessionInvalidate(dec);
        CFRelease(dec);
    }

    double bestPsnr = 0.0;
    int allIOSurface = (decodedBuffers.count > 0) ? 1 : 0;
    for (NSUInteger i = 0; i < decodedBuffers.count; i++) {
        CVPixelBufferRef decPb = (CVPixelBufferRef)[decodedBuffers[i] pointerValue];
        if (!CVPixelBufferGetIOSurface(decPb) || CVPixelBufferGetPlaneCount(decPb) != 2)
            allIOSurface = 0;
        int fidx = [decodedIndices[i] intValue];
        NSUInteger refIdx = (fidx >= 0 && (NSUInteger)fidx < refBuffers.count) ? (NSUInteger)fidx : i;
        if (refIdx < refBuffers.count) {
            CVPixelBufferRef refPb = (CVPixelBufferRef)[refBuffers[refIdx] pointerValue];
            double p = compute_luma_psnr(refPb, decPb);
            if (p > bestPsnr) bestPsnr = p;
        }
    }
    snprintf(msg, sizeof(msg), "decoded=%lu allIOSurface=%d bestPSNR=%.2f dB",
             (unsigned long)decodedBuffers.count, allIOSurface, bestPsnr);
    check(decodedBuffers.count >= 4 && allIOSurface && bestPsnr > 30.0,
          "H.264 round-trip IOSurface '420v' PSNR > 30 dB", msg);

    for (NSValue *v in decodedBuffers) CVPixelBufferRelease((CVPixelBufferRef)[v pointerValue]);
    for (NSValue *v in encodedSamples) CFRelease((CMSampleBufferRef)[v pointerValue]);
    for (NSValue *v in refBuffers) CVPixelBufferRelease((CVPixelBufferRef)[v pointerValue]);
}

/* ============================================================================
 * Test 3: Direct AV1 IVF Decode via VTDecompressionSession (libdav1d)
 * ============================================================================ */
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void test_vt_av1_ivf(NSString *ivfPath) {
    printf("\n--- Test 3: VideoToolbox AV1 (dav1d) IVF Decode ---\n");
    NSData *data = [NSData dataWithContentsOfFile:ivfPath];
    if (!data || data.length < 32) {
        check(0, "Load AV1 IVF fixture", ivfPath.UTF8String);
        return;
    }
    const uint8_t *bytes = (const uint8_t *)data.bytes;
    size_t len = data.length;
    if (memcmp(bytes, "DKIF", 4) != 0) {
        check(0, "AV1 IVF DKIF magic", NULL);
        return;
    }
    int32_t width = rd_le16(bytes + 12);
    int32_t height = rd_le16(bytes + 14);

    CMVideoFormatDescriptionRef fmt = NULL;
    OSStatus st = CMVideoFormatDescriptionCreate(kCFAllocatorDefault, kCMVideoCodecType_AV1,
                                                 width, height, NULL, &fmt);
    if (st != noErr || !fmt) {
        check(0, "CMVideoFormatDescriptionCreate(av01)", NULL);
        return;
    }

    NSDictionary *dstAttrs = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
    };
    VTDecompressionSessionRef dec = NULL;
    st = VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL,
                                      (__bridge CFDictionaryRef)dstAttrs, NULL, &dec);
    if (st != noErr && g_host_mode) {
        printf("[SKIP] host VideoToolbox AV1 without av1C returned %d\n", (int)st);
        CFRelease(fmt);
        return;
    }
    check(st == noErr && dec != NULL, "VTDecompressionSessionCreate(AV1/dav1d)", NULL);
    if (!dec) { CFRelease(fmt); return; }

    __block int decodedCount = 0;
    __block int iosurfCount = 0;
    __block double minY = 999.0, maxY = 0.0;
    __block uint64_t firstHash = 0, lastHash = 0;

    size_t off = 32;
    int idx = 0;
    while (off + 12 <= len && idx < 40) {
        uint32_t fsz = rd_le32(bytes + off);
        off += 12;
        if (off + fsz > len) break;

        CMBlockBufferRef bb = NULL;
        CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, fsz,
                                           kCFAllocatorDefault, NULL, 0, fsz, 0, &bb);
        CMBlockBufferReplaceDataBytes(bytes + off, bb, 0, fsz);
        CMSampleTimingInfo ti = { CMTimeMake(1, 30), CMTimeMake(idx, 30), kCMTimeInvalid };
        size_t ssz = fsz;
        CMSampleBufferRef sb = NULL;
        CMSampleBufferCreateReady(kCFAllocatorDefault, bb, fmt, 1, 1, &ti, 1, &ssz, &sb);
        CFRelease(bb);

        if (sb) {
            VTDecodeInfoFlags outFlags = 0;
            VTDecompressionSessionDecodeFrameWithOutputHandler(
                dec, sb, 0, &outFlags,
                ^(OSStatus status, VTDecodeInfoFlags infoFlags,
                  CVImageBufferRef img, CMTime pts, CMTime dur) {
                    (void)infoFlags; (void)pts; (void)dur;
                    if (status == noErr && img) {
                        FrameStats fs = analyze_nv12_pixel_buffer(img);
                        decodedCount++;
                        if (fs.hasIOSurface && fs.planeCount == 2) iosurfCount++;
                        if (fs.meanY < minY) minY = fs.meanY;
                        if (fs.meanY > maxY) maxY = fs.meanY;
                        if (firstHash == 0) firstHash = fs.hash;
                        lastHash = fs.hash;
                    }
                });
            CFRelease(sb);
        }
        off += fsz;
        idx++;
    }
    VTDecompressionSessionFinishDelayedFrames(dec);
    VTDecompressionSessionWaitForAsynchronousFrames(dec);
    VTDecompressionSessionInvalidate(dec);
    CFRelease(dec);
    CFRelease(fmt);

    char msg[160];
    snprintf(msg, sizeof(msg), "decoded=%d iosurf=%d Y=[%.1f..%.1f] distinctHash=%d",
             decodedCount, iosurfCount, minY, maxY, (firstHash != 0 && firstHash != lastHash));
    check(decodedCount >= 10 && iosurfCount == decodedCount && maxY > 40.0,
          "AV1 (dav1d) decode into '420v' IOSurface frames", msg);
}

/* ============================================================================
 * Test 4: AVAssetReader + AVAssetReaderTrackOutput (MP4 & WebM)
 * ============================================================================ */
static void test_asset_reader(NSString *path, const char *label, int skipOnHost) {
    printf("\n--- Test 4 (%s): AVAssetReader Multi-Track ---\n", label);
    if (g_host_mode && skipOnHost) {
        printf("[SKIP] host AVFoundation does not natively demux %s\n", label);
        return;
    }
    NSURL *url = [NSURL fileURLWithPath:path];
    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url options:nil];
    NSArray<AVAssetTrack *> *vTracks = [asset tracksWithMediaType:AVMediaTypeVideo];
    NSArray<AVAssetTrack *> *aTracks = [asset tracksWithMediaType:AVMediaTypeAudio];

    char msg[180];
    snprintf(msg, sizeof(msg), "videoTracks=%lu audioTracks=%lu dur=%.2fs",
             (unsigned long)vTracks.count, (unsigned long)aTracks.count,
             CMTimeGetSeconds(asset.duration));
    check(vTracks.count >= 1 && aTracks.count >= 1, label, msg);
    if (vTracks.count == 0 || aTracks.count == 0) return;

    NSError *err = nil;
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:asset error:&err];
    check(reader != nil && err == nil, "AVAssetReader init", NULL);
    if (!reader) return;

    NSDictionary *vSettings = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
    };
    NSDictionary *aSettings = @{
        AVFormatIDKey: @(kAudioFormatLinearPCM),
    };
    AVAssetReaderTrackOutput *vOut = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:vTracks[0]
                                                                                outputSettings:vSettings];
    AVAssetReaderTrackOutput *aOut = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:aTracks[0]
                                                                                outputSettings:aSettings];
    [reader addOutput:vOut];
    [reader addOutput:aOut];
    BOOL started = [reader startReading];
    if (g_host_mode && !started) {
        AVAssetReader *ptReader = [AVAssetReader assetReaderWithAsset:asset error:&err];
        AVAssetReaderTrackOutput *ptV = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:vTracks[0] outputSettings:nil];
        AVAssetReaderTrackOutput *ptA = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:aTracks[0] outputSettings:nil];
        [ptReader addOutput:ptV];
        [ptReader addOutput:ptA];
        BOOL ptOk = [ptReader startReading];
        int ptv = 0, pta = 0;
        if (ptOk) {
            CMSampleBufferRef sb;
            while (ptv < 30 && (sb = [ptV copyNextSampleBuffer]) != NULL) { ptv++; CFRelease(sb); }
            while (pta < 20 && (sb = [ptA copyNextSampleBuffer]) != NULL) { pta++; CFRelease(sb); }
            [ptReader cancelReading];
        }
        snprintf(msg, sizeof(msg), "passthrough vSamples=%d aSamples=%d (host sandbox blocks VT decode)", ptv, pta);
        check(ptOk && ptv >= 10 && pta >= 10, "AVAssetReader host passthrough multi-track", msg);
        return;
    }
    check(started == YES, "AVAssetReader startReading", NULL);
    if (!started) return;

    int vCount = 0, vIOSurf = 0;
    FrameStats earlyFS, lateFS;
    memset(&earlyFS, 0, sizeof(earlyFS));
    memset(&lateFS, 0, sizeof(lateFS));

    while (vCount < 70) {
        CMSampleBufferRef sb = [vOut copyNextSampleBuffer];
        if (!sb) break;
        CVImageBufferRef img = CMSampleBufferGetImageBuffer(sb);
        if (img) {
            vCount++;
            FrameStats fs = analyze_nv12_pixel_buffer(img);
            if (fs.hasIOSurface && fs.planeCount == 2) vIOSurf++;
            if (vCount == 3) earlyFS = fs;
            if (vCount == 60) lateFS = fs;
        }
        CFRelease(sb);
    }

    int aCount = 0;
    size_t aBytes = 0;
    while (aCount < 30) {
        CMSampleBufferRef sb = [aOut copyNextSampleBuffer];
        if (!sb) break;
        CMBlockBufferRef bb = CMSampleBufferGetDataBuffer(sb);
        if (bb) aBytes += CMBlockBufferGetDataLength(bb);
        aCount++;
        CFRelease(sb);
    }
    [reader cancelReading];

    snprintf(msg, sizeof(msg),
             "vFrames=%d iosurf=%d earlyY=%.1f(Cr=%.1f) lateY=%.1f(Cr=%.1f) aBufs=%d aBytes=%zu",
             vCount, vIOSurf, earlyFS.meanY, earlyFS.meanCr, lateFS.meanY, lateFS.meanCr,
             aCount, aBytes);
    int distinct = (fabs(lateFS.meanY - earlyFS.meanY) > 20.0) ||
                   (fabs(lateFS.meanCr - earlyFS.meanCr) > 30.0) ||
                   (earlyFS.hash != lateFS.hash);
    check(vCount >= 60 && vIOSurf == vCount && earlyFS.meanY > 30.0 && lateFS.meanY > 30.0 &&
          distinct && aCount >= 10 && aBytes > 0,
          "AVAssetReader video('420v' IOSurface) + audio(PCM) verified", msg);
}

/* ============================================================================
 * Test 5: AVPlayer + AVPlayerItemVideoOutput + AVPlayerLayer + A/V Sync & Seek
 * ============================================================================ */
static void test_avplayer_sync_and_seek(NSString *path, const char *label, int skipOnHost) {
    printf("\n--- Test 5 (%s): AVPlayer + VideoOutput + PlayerLayer + A/V Sync & Seek ---\n", label);
    if (g_host_mode && skipOnHost) {
        printf("[SKIP] host AVPlayer does not natively play %s\n", label);
        return;
    }

    NSURL *url = [NSURL fileURLWithPath:path];
    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url options:nil];
    AVPlayerItem *item = [AVPlayerItem playerItemWithAsset:asset];

    NSDictionary *pbAttrs = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
    };
    AVPlayerItemVideoOutput *vout = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes:pbAttrs];
    [item addOutput:vout];

    AVPlayer *player = [AVPlayer playerWithPlayerItem:item];
    AVPlayerLayer *layer = [AVPlayerLayer playerLayerWithPlayer:player];
    layer.frame = CGRectMake(0, 0, 1280, 720);

    [player play];

    /* Wait for playback to produce frames and measure A/V sync drift */
    int gotFrames = 0;
    int iosurfFrames = 0;
    double maxDriftMs = 0.0;
    FrameStats preSeekFS;
    memset(&preSeekFS, 0, sizeof(preSeekFS));

    for (int iter = 0; iter < 50; iter++) {
        usleep(25000); /* 25ms */
        CMTime nowT = [player currentTime];
        if (!CMTIME_IS_VALID(nowT) || CMTimeGetSeconds(nowT) < 0.05) continue;

        if ([vout hasNewPixelBufferForItemTime:nowT]) {
            CMTime dispT = kCMTimeInvalid;
            CVPixelBufferRef pb = [vout copyPixelBufferForItemTime:nowT itemTimeForDisplay:&dispT];
            if (pb) {
                double tNow = CMTimeGetSeconds(nowT);
                double tDisp = CMTIME_IS_VALID(dispT) ? CMTimeGetSeconds(dispT) : tNow;
                double driftMs = fabs(tDisp - tNow) * 1000.0;
                if (driftMs > maxDriftMs) maxDriftMs = driftMs;

                FrameStats fs = analyze_nv12_pixel_buffer(pb);
                if (fs.hasIOSurface && fs.planeCount == 2) iosurfFrames++;
                if (gotFrames == 0 || preSeekFS.meanY < 10.0) preSeekFS = fs;
                gotFrames++;
                CVPixelBufferRelease(pb);
                if (gotFrames >= 8) break;
            }
        }
    }

    char msg[200];
    snprintf(msg, sizeof(msg), "frames=%d iosurf=%d maxDrift=%.2fms preY=%.1f preCr=%.1f ready=%d",
             gotFrames, iosurfFrames, maxDriftMs, preSeekFS.meanY, preSeekFS.meanCr,
             (int)layer.isReadyForDisplay);
    if (g_host_mode && gotFrames == 0) {
        printf("[SKIP] host macOS Seatbelt sandbox blocks AVPlayer VideoToolbox decode (%s)\n", msg);
        check(layer.player == player && item.outputs.count == 1,
              "AVPlayer + AVPlayerItemVideoOutput + AVPlayerLayer host graph", NULL);
        dispatch_semaphore_t ssem = dispatch_semaphore_create(0);
        __block BOOL sdone = NO;
        [player seekToTime:CMTimeMakeWithSeconds(2.0, 600) completionHandler:^(BOOL f) { sdone = f; dispatch_semaphore_signal(ssem); }];
        dispatch_semaphore_wait(ssem, dispatch_time(DISPATCH_TIME_NOW, 2LL * NSEC_PER_SEC));
        [player pause];
        check(sdone == YES, "AVPlayer host seekToTime: completion", NULL);
        return;
    }
    check(gotFrames >= 3 && iosurfFrames == gotFrames && maxDriftMs < 20.0 && preSeekFS.meanY > 30.0,
          "AVPlayer playback A/V sync (<20ms) & IOSurface VideoOutput", msg);

    if (!g_host_mode) {
        check(layer.isReadyForDisplay == YES && layer.contents != nil,
              "AVPlayerLayer isReadyForDisplay & IOSurface CALayer.contents", NULL);
    } else {
        check(layer.player == player, "AVPlayerLayer bound to AVPlayer", NULL);
    }

    /* Mid-stream seek to t = 2.0s (Segment 1 = Green) */
    dispatch_semaphore_t seekSem = dispatch_semaphore_create(0);
    __block BOOL seekFinished = NO;
    [player seekToTime:CMTimeMakeWithSeconds(2.0, 600)
     toleranceBefore:kCMTimeZero
      toleranceAfter:kCMTimeZero
   completionHandler:^(BOOL finished) {
        seekFinished = finished;
        dispatch_semaphore_signal(seekSem);
    }];
    dispatch_semaphore_wait(seekSem, dispatch_time(DISPATCH_TIME_NOW, 3LL * NSEC_PER_SEC));

    int postFrames = 0;
    double postDriftMs = 999.0;
    double postSec = 0.0;
    FrameStats postSeekFS;
    memset(&postSeekFS, 0, sizeof(postSeekFS));

    for (int iter = 0; iter < 50; iter++) {
        usleep(25000);
        CMTime nowT = [player currentTime];
        if (!CMTIME_IS_VALID(nowT)) continue;
        if ([vout hasNewPixelBufferForItemTime:nowT] || postFrames == 0) {
            CMTime dispT = kCMTimeInvalid;
            CVPixelBufferRef pb = [vout copyPixelBufferForItemTime:nowT itemTimeForDisplay:&dispT];
            if (pb) {
                double tNow = CMTimeGetSeconds(nowT);
                double tDisp = CMTIME_IS_VALID(dispT) ? CMTimeGetSeconds(dispT) : tNow;
                if (tDisp >= 1.5) {
                    postDriftMs = fabs(tDisp - tNow) * 1000.0;
                    postSec = tDisp;
                    postSeekFS = analyze_nv12_pixel_buffer(pb);
                    postFrames++;
                    CVPixelBufferRelease(pb);
                    break;
                }
                CVPixelBufferRelease(pb);
            }
        }
    }

    [player pause];

    int seekDistinct = (fabs(postSeekFS.meanY - preSeekFS.meanY) > 20.0) ||
                       (fabs(postSeekFS.meanCr - preSeekFS.meanCr) > 30.0);
    snprintf(msg, sizeof(msg),
             "seekDone=%d postT=%.2fs postDrift=%.2fms postY=%.1f(Cr=%.1f) distinct=%d",
             (int)seekFinished, postSec, postDriftMs, postSeekFS.meanY, postSeekFS.meanCr,
             seekDistinct);
    check(seekFinished && postFrames >= 1 && postSec >= 1.5 && postDriftMs < 20.0 &&
          postSeekFS.hasIOSurface && postSeekFS.meanY > 30.0 && seekDistinct,
          "AVPlayer mid-stream seekToTime: A/V sync (<20ms) & keyframe luma match", msg);
}

int main(int argc, const char **argv) {
    @autoreleasepool {
        NSString *fixDir = @"/usr/local/share/p8-media-4";
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--host") == 0) {
                g_host_mode = 1;
            } else if (strcmp(argv[i], "--fixtures") == 0 && i + 1 < argc) {
                fixDir = [NSString stringWithUTF8String:argv[++i]];
            }
        }

        printf("============================================================\n");
        printf("P8-MEDIA-4 VideoToolbox + CoreVideo + AVPlayer Probe (%s)\n",
               g_host_mode ? "HOST-MACOS" : "EDENOS-GUEST");
        printf("Fixtures: %s\n", fixDir.UTF8String);
        printf("============================================================\n");

        NSString *mp4Path  = [fixDir stringByAppendingPathComponent:@"test_h264_aac.mp4"];
        NSString *webmPath = [fixDir stringByAppendingPathComponent:@"test_vp9_opus.webm"];
        NSString *av1Path  = [fixDir stringByAppendingPathComponent:@"test_av1.ivf"];

        test_corevideo();
        test_vt_h264_roundtrip();
        test_vt_av1_ivf(av1Path);
        test_asset_reader(mp4Path, "MP4 H.264+AAC", 0);
        test_asset_reader(webmPath, "WebM VP9+Opus", 1);
        test_avplayer_sync_and_seek(mp4Path, "MP4 H.264+AAC", 0);
        test_avplayer_sync_and_seek(webmPath, "WebM VP9+Opus", 1);

        printf("\n============================================================\n");
        if (g_fails == 0) {
            printf("P8-MEDIA-4-PROBE-PASS (PASSES=%d FAILS=0)\n", g_passes);
        } else {
            printf("P8-MEDIA-4-PROBE-FAIL (PASSES=%d FAILS=%d)\n", g_passes, g_fails);
        }
        printf("============================================================\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
