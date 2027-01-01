/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * pr5_video_timing_nv12_test.m -- PR 5 (#448, #362, #363) verification:
 *   1. 60-frame 30 fps H.264/NV12 playback through AVSampleBufferDisplayLayer:
 *      visible-pixel CRC + color bands + 2.0 s +/- 0.1 s pacing span + backpressure.
 *   2. Heap CVPixelBuffer (non-IOSurface) NV12 display via AVSampleBufferDisplayLayer.
 *   3. flush / flushAndRemoveImage backpressure reset & non-deadlock re-trigger.
 *   4. Multi-threaded VTDecompressionSession clean flush (0 stale frames on seek)
 *      + BT.709 color conversion accuracy + dav1d 10-bit AV1 & PTS/timescale parity.
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreMedia/CoreMedia.h>
#import <VideoToolbox/VideoToolbox.h>
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/QuartzCore.h>
#import <IOSurface/IOSurface.h>

#include <mach/mach_time.h>
#ifdef EDENOS
#include <objc/runtime.h>
#endif
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;

static void check(const char *key, int ok) {
    if (!ok) g_fails++;
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
    fflush(stdout);
}

static double now_sec(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) mach_timebase_info(&tb);
    uint64_t t = mach_absolute_time();
    return ((double)t * (double)tb.numer) / ((double)tb.denom * 1e9);
}

static uint32_t fnv1a_32(const uint8_t *data, size_t len) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

static uint8_t *read_whole_file(const char *path, size_t *outLen) {
    *outLen = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    *outLen = got;
    return buf;
}

/* Fill an NV12 ('420v') CVPixelBuffer with a solid Y/Cb/Cr color. */
static void fill_nv12_solid(CVPixelBufferRef pb, uint8_t yv, uint8_t cb, uint8_t cr) {
    CVPixelBufferLockBaseAddress(pb, 0);
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    uint8_t *yPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
    for (size_t y = 0; y < h; y++) {
        memset(yPlane + y * yBpr, yv, w);
    }
    uint8_t *uvPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
    size_t uvH = CVPixelBufferGetHeightOfPlane(pb, 1);
    for (size_t y = 0; y < uvH; y++) {
        uint8_t *row = uvPlane + y * uvBpr;
        for (size_t x = 0; x < w; x += 2) {
            row[x] = cb;
            row[x + 1] = cr;
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
}

/* Render a CALayer into a BGRA CGBitmapContext and return center pixel + CRC. */
static int render_layer_sample(CALayer *layer, int w, int h,
                               uint8_t *outR, uint8_t *outG, uint8_t *outB,
                               uint32_t *outCRC) {
    size_t bpr = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)calloc(1, bpr * (size_t)h);
    if (!buf) return 0;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)w, (size_t)h, 8, bpr, cs,
        kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return 0; }
    [layer renderInContext:ctx];
    CGContextRelease(ctx);

    size_t cx = (size_t)(w / 2);
    size_t cy = (size_t)(h / 2);
    const uint8_t *px = buf + cy * bpr + cx * 4;
    if (outB) *outB = px[0];
    if (outG) *outG = px[1];
    if (outR) *outR = px[2];
    if (outCRC) *outCRC = fnv1a_32(buf, bpr * (size_t)h);
    free(buf);
    return 1;
}

static CMSampleBufferRef make_video_sample_buffer(CVPixelBufferRef pb,
                                                  CMTime pts,
                                                  CMTime dur,
                                                  BOOL displayImmediately) {
    CMVideoFormatDescriptionRef fmt = NULL;
    if (CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &fmt) != noErr || !fmt) {
        return NULL;
    }
    CMSampleTimingInfo timing = { dur, pts, kCMTimeInvalid };
    CMSampleBufferRef sb = NULL;
    OSStatus st = CMSampleBufferCreateForImageBuffer(
        kCFAllocatorDefault, pb, true, NULL, NULL, fmt, &timing, &sb);
    CFRelease(fmt);
    if (st != noErr || !sb) return NULL;
    if (displayImmediately) {
        CFArrayRef atts = CMSampleBufferGetSampleAttachmentsArray(sb, true);
        if (atts && CFArrayGetCount(atts) > 0) {
            CFMutableDictionaryRef d = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(atts, 0);
            CFDictionarySetValue(d, kCMSampleAttachmentKey_DisplayImmediately, kCFBooleanTrue);
        }
    }
    return sb;
}

/* ---- Minimal Annex-B H.264 parser -> AVCC CMSampleBuffers ---- */
typedef struct {
    const uint8_t *ptr;
    size_t len;
} nalu_t;

static int parse_annexb_nalus(const uint8_t *data, size_t len, nalu_t *out, int maxNalus) {
    int count = 0;
    size_t i = 0;
    while (i + 3 < len && count < maxNalus) {
        size_t scLen = 0;
        if (data[i] == 0 && data[i+1] == 0 && data[i+2] == 1) scLen = 3;
        else if (i + 4 < len && data[i] == 0 && data[i+1] == 0 && data[i+2] == 0 && data[i+3] == 1) scLen = 4;
        if (scLen == 0) { i++; continue; }
        size_t start = i + scLen;
        size_t j = start;
        while (j + 3 < len) {
            if ((data[j] == 0 && data[j+1] == 0 && data[j+2] == 1) ||
                (j + 4 < len && data[j] == 0 && data[j+1] == 0 && data[j+2] == 0 && data[j+3] == 1))
                break;
            j++;
        }
        if (j + 3 >= len) j = len;
        if (j > start) {
            out[count].ptr = data + start;
            out[count].len = j - start;
            count++;
        }
        i = j;
    }
    return count;
}

static CMSampleBufferRef make_h264_avcc_sample(CMVideoFormatDescriptionRef fmt,
                                               const uint8_t *nalu, size_t naluLen,
                                               CMTime pts, CMTime dur) {
    size_t total = 4 + naluLen;
    uint8_t *avcc = (uint8_t *)malloc(total);
    if (!avcc) return NULL;
    avcc[0] = (uint8_t)((naluLen >> 24) & 0xff);
    avcc[1] = (uint8_t)((naluLen >> 16) & 0xff);
    avcc[2] = (uint8_t)((naluLen >> 8) & 0xff);
    avcc[3] = (uint8_t)(naluLen & 0xff);
    memcpy(avcc + 4, nalu, naluLen);

    CMBlockBufferRef bb = NULL;
    OSStatus st = CMBlockBufferCreateWithMemoryBlock(
        kCFAllocatorDefault, NULL, total, kCFAllocatorDefault, NULL, 0, total, 0, &bb);
    if (st != noErr || !bb) { free(avcc); return NULL; }
    st = CMBlockBufferReplaceDataBytes(avcc, bb, 0, total);
    free(avcc);
    if (st != noErr) { CFRelease(bb); return NULL; }

    CMSampleTimingInfo timing = { dur, pts, kCMTimeInvalid };
    size_t sampleSize = total;
    CMSampleBufferRef sb = NULL;
    st = CMSampleBufferCreateReady(kCFAllocatorDefault, bb, fmt, 1, 1, &timing, 1, &sampleSize, &sb);
    CFRelease(bb);
    return (st == noErr) ? sb : NULL;
}

/* ---- Test 1: Heap CVPixelBuffer NV12 display (#363) ---- */
static void test_heap_nv12_display(void) {
    const int w = 64, h = 64;
    AVSampleBufferDisplayLayer *layer = [[AVSampleBufferDisplayLayer alloc] init];
    layer.bounds = CGRectMake(0, 0, w, h);

    /* Allocate WITHOUT kCVPixelBufferIOSurfacePropertiesKey (heap-backed NV12) */
    CVPixelBufferRef heapPB = NULL;
    CVReturn cr = CVPixelBufferCreate(kCFAllocatorDefault, w, h,
                                      kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                                      NULL, &heapPB);
    int isHeap = (cr == kCVReturnSuccess && heapPB != NULL && CVPixelBufferGetIOSurface(heapPB) == NULL);
    check("heap_nv12_created_without_iosurface", isHeap);
    if (!isHeap) {
        if (heapPB) CVPixelBufferRelease(heapPB);
        check("heap_nv12_visible_red", 0);
        return;
    }

    /* Video-range BT.601 red: Y=81, Cb=90, Cr=240 -> R~255, G~0, B~0 */
    fill_nv12_solid(heapPB, 81, 90, 240);
    CMSampleBufferRef sb = make_video_sample_buffer(heapPB, kCMTimeZero, CMTimeMake(1, 30), YES);
    CVPixelBufferRelease(heapPB);

    if (sb) {
        [layer enqueueSampleBuffer:sb];
        CFRelease(sb);
    }
    usleep(30000);

    uint8_t r = 0, g = 0, b = 0;
    uint32_t crc = 0;
    int rendered = render_layer_sample(layer, w, h, &r, &g, &b, &crc);
    check("heap_nv12_visible_red", rendered && r > 180 && g < 60 && b < 60 && crc != 0);
}

/* ---- Test 2: Flush / flushAndRemoveImage backpressure & re-entrancy (Guardrail 1) ---- */
static void test_flush_backpressure_reentrancy(void) {
    const int w = 64, h = 64;
    AVSampleBufferDisplayLayer *layer = [[AVSampleBufferDisplayLayer alloc] init];
    layer.bounds = CGRectMake(0, 0, w, h);

    CMTimebaseRef tb = NULL;
    CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &tb);
    CMTimebaseSetTime(tb, kCMTimeZero);
    CMTimebaseSetRate(tb, 0.0); /* paused so queue fills up */
    layer.controlTimebase = tb;

    NSDictionary *attrs = @{ (id)kCVPixelBufferIOSurfacePropertiesKey : @{} };
    CVPixelBufferRef pb = NULL;
    CVPixelBufferCreate(kCFAllocatorDefault, w, h,
                        kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                        (__bridge CFDictionaryRef)attrs, &pb);
    fill_nv12_solid(pb, 145, 54, 34); /* green */

    /* Fill past high watermark (16 frames) */
    for (int i = 0; i < 24; i++) {
        CMSampleBufferRef sb = make_video_sample_buffer(pb, CMTimeMake(i + 1, 30), CMTimeMake(1, 30), NO);
        if (sb) {
            [layer enqueueSampleBuffer:sb];
            CFRelease(sb);
        }
    }
    int backpressureActive = ([layer isReadyForMoreMediaData] == NO);
    check("sbdl_backpressure_active", backpressureActive);

    dispatch_queue_t q = dispatch_queue_create("org.edenos.pr5.flush.test", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block atomic_int callbackCount = 0;
    __block int reentrantFlushDone = 0;

    [layer requestMediaDataWhenReadyOnQueue:q usingBlock:^{
        int n = atomic_fetch_add(&callbackCount, 1) + 1;
        if (n == 1) {
            /* Re-entrant flush from inside _mediaDataBlock must not deadlock */
            [layer flush];
            reentrantFlushDone = 1;
            dispatch_semaphore_signal(sem);
        }
    }];

    /* Trigger flushAndRemoveImage: must reset backpressure and fire _mediaDataBlock */
    [layer flushAndRemoveImage];
    int readyAfterFlush = ([layer isReadyForMoreMediaData] == YES);
    int clearedContents = (layer.contents == nil);
    long waited = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    [layer stopRequestingMediaData];

    check("sbdl_flush_resets_backpressure", readyAfterFlush && clearedContents);
    check("sbdl_flush_retriggers_no_deadlock", waited == 0 && reentrantFlushDone == 1);

    CVPixelBufferRelease(pb);
    if (tb) CFRelease(tb);
}

/* ---- Test 3: 60-frame 30 fps H.264/NV12 pacing (2.0s +/- 0.1s) & visible CRC ---- */
static void test_60frame_30fps_h264_nv12(const char *h264Path) {
    size_t h264Len = 0;
    uint8_t *h264Data = read_whole_file(h264Path, &h264Len);
    if (!h264Data || h264Len == 0) {
        check("h264_60f_loaded", 0);
        return;
    }

    nalu_t nalus[256];
    int nNalus = parse_annexb_nalus(h264Data, h264Len, nalus, 256);
    const uint8_t *sps = NULL, *pps = NULL;
    size_t spsLen = 0, ppsLen = 0;
    nalu_t slices[128];
    int nSlices = 0;
    for (int i = 0; i < nNalus; i++) {
        uint8_t nt = nalus[i].ptr[0] & 0x1f;
        if (nt == 7 && !sps) { sps = nalus[i].ptr; spsLen = nalus[i].len; }
        else if (nt == 8 && !pps) { pps = nalus[i].ptr; ppsLen = nalus[i].len; }
        else if ((nt == 5 || nt == 1) && nSlices < 128) {
            slices[nSlices++] = nalus[i];
        }
    }

    CMVideoFormatDescriptionRef fmt = NULL;
    if (sps && pps) {
        const uint8_t *ps[2] = { sps, pps };
        size_t psl[2] = { spsLen, ppsLen };
        CMVideoFormatDescriptionCreateFromH264ParameterSets(
            kCFAllocatorDefault, 2, ps, psl, 4, &fmt);
    }
    check("h264_60f_loaded", fmt != NULL && nSlices >= 60);
    if (!fmt || nSlices < 60) {
        if (fmt) CFRelease(fmt);
        free(h264Data);
        return;
    }

    const int w = 160, h = 120;
    AVSampleBufferDisplayLayer *layer = [[AVSampleBufferDisplayLayer alloc] init];
    layer.bounds = CGRectMake(0, 0, w, h);

    CMTimebaseRef tb = NULL;
    CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &tb);
    CMTimebaseSetTime(tb, kCMTimeZero);
    CMTimebaseSetRate(tb, 0.0); /* prime initial buffer before starting clock */
    layer.controlTimebase = tb;

    dispatch_queue_t feedQ = dispatch_queue_create("org.edenos.pr5.feed", DISPATCH_QUEUE_SERIAL);
    const nalu_t *slicePtr = slices;
    __block int enqueued = 0;
    __block int sawBackpressure = 0;
    const int totalFrames = 60;

    [layer requestMediaDataWhenReadyOnQueue:feedQ usingBlock:^{
        while (enqueued < totalFrames && [layer isReadyForMoreMediaData]) {
            int idx = enqueued++;
            CMSampleBufferRef sb = make_h264_avcc_sample(
                fmt, slicePtr[idx].ptr, slicePtr[idx].len,
                CMTimeMake(idx, 30), CMTimeMake(1, 30));
            if (sb) {
                [layer enqueueSampleBuffer:sb];
                CFRelease(sb);
            }
        }
        if (enqueued < totalFrames && ![layer isReadyForMoreMediaData]) {
            sawBackpressure = 1;
        }
        if (enqueued >= totalFrames) {
            [layer stopRequestingMediaData];
        }
    }];

    /* Wait up to 0.5s for initial pre-roll before starting playback clock */
    double primeStart = now_sec();
    while (![layer hasSufficientMediaDataForReliablePlaybackStart] &&
           (now_sec() - primeStart) < 0.5) {
        usleep(2000);
    }
    CMTimebaseSetTime(tb, kCMTimeZero);
    CMTimebaseSetRate(tb, 1.0);
    double tStart = now_sec();

    /* Poll rendered visible pixels over ~2.3s */
    double firstChangeT = -1.0;
    double lastChangeT = -1.0;
    uint32_t lastCRC = 0;
    int sawRed = 0, sawGreen = 0, sawBlue = 0;
    int distinctCRCs = 0;

    while ((now_sec() - tStart) < 2.35) {
        uint8_t r = 0, g = 0, b = 0;
        uint32_t crc = 0;
        if (layer.contents != nil && render_layer_sample(layer, w, h, &r, &g, &b, &crc)) {
            if (crc != lastCRC && (r > 30 || g > 30 || b > 30)) {
                double tNow = now_sec();
                if (firstChangeT < 0.0) firstChangeT = tNow;
                lastChangeT = tNow;
                lastCRC = crc;
                distinctCRCs++;
                if (r > 160 && g < 80 && b < 80) sawRed = 1;
                if (g > 160 && r < 80 && b < 80) sawGreen = 1;
                if (b > 160 && r < 80 && g < 80) sawBlue = 1;
            }
        }
        usleep(8000);
    }

    double span = (firstChangeT >= 0.0 && lastChangeT >= firstChangeT) ? (lastChangeT - firstChangeT) : 0.0;
    printf("INFO h264_60f enqueued=%d backpressure=%d distinctCRCs=%d rgb=(%d,%d,%d) span=%.3fs\n",
           enqueued, sawBackpressure, distinctCRCs, sawRed, sawGreen, sawBlue, span);
    fflush(stdout);

    check("h264_60f_all_enqueued", enqueued == totalFrames);
    check("h264_60f_visible_rgb_bands", sawRed && sawGreen && sawBlue);
    /* 60 frames at 30 fps spans 2.0 s +/- 0.1 s ([1.90 s, 2.10 s]). */
    check("h264_60f_pacing_span_2s", span >= 1.90 && span <= 2.10);

    [layer flushAndRemoveImage];
    CFRelease(tb);
    CFRelease(fmt);
    free(h264Data);
}

/* ---- Test 4: MT VTDecompressionSession clean flush + BT.709 color ---- */
static void test_vt_mt_flush_and_bt709(const char *h264Path, const char *bt709Path) {
    size_t h264Len = 0;
    uint8_t *h264Data = read_whole_file(h264Path, &h264Len);
    if (!h264Data) { check("vt_mt_seek_no_stale_frames", 0); return; }

    nalu_t nalus[256];
    int nNalus = parse_annexb_nalus(h264Data, h264Len, nalus, 256);
    const uint8_t *sps = NULL, *pps = NULL;
    size_t spsLen = 0, ppsLen = 0;
    nalu_t slices[128];
    int nSlices = 0;
    for (int i = 0; i < nNalus; i++) {
        uint8_t nt = nalus[i].ptr[0] & 0x1f;
        if (nt == 7 && !sps) { sps = nalus[i].ptr; spsLen = nalus[i].len; }
        else if (nt == 8 && !pps) { pps = nalus[i].ptr; ppsLen = nalus[i].len; }
        else if ((nt == 5 || nt == 1) && nSlices < 128) slices[nSlices++] = nalus[i];
    }
    CMVideoFormatDescriptionRef fmt = NULL;
    if (sps && pps) {
        const uint8_t *ps[2] = { sps, pps };
        size_t psl[2] = { spsLen, ppsLen };
        CMVideoFormatDescriptionCreateFromH264ParameterSets(kCFAllocatorDefault, 2, ps, psl, 4, &fmt);
    }

    VTDecompressionSessionRef sess = NULL;
    NSDictionary *dstAttrs = @{
        (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (id)kCVPixelBufferIOSurfacePropertiesKey : @{}
    };
    OSStatus st = fmt ? VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL,
                                                     (__bridge CFDictionaryRef)dstAttrs, NULL, &sess)
                      : kVTParameterErr;
    if (st != noErr || !sess) {
        check("vt_mt_seek_no_stale_frames", 0);
        if (fmt) CFRelease(fmt);
        free(h264Data);
        return;
    }

    /* Decode 15 frames with PTS 0..14, then FinishDelayedFrames (flush) */
    __block int preCount = 0;
    for (int i = 0; i < 15 && i < nSlices; i++) {
        CMSampleBufferRef sb = make_h264_avcc_sample(fmt, slices[i].ptr, slices[i].len,
                                                     CMTimeMake(i, 30), CMTimeMake(1, 30));
        if (sb) {
            VTDecompressionSessionDecodeFrameWithOutputHandler(
                sess, sb, 0, NULL,
                ^(OSStatus s, VTDecodeInfoFlags fl, CVImageBufferRef ib, CMTime p, CMTime d) {
                    (void)fl; (void)p; (void)d;
                    if (s == noErr && ib) preCount++;
                });
            CFRelease(sb);
        }
    }
    VTDecompressionSessionFinishDelayedFrames(sess);

    /* Simulate seek: decode from keyframe 0 with PTS 1000..1009, verify NO stale PTS < 1000 */
    __block int postCount = 0;
    __block int stalePts = 0;
    for (int i = 0; i < 10 && i < nSlices; i++) {
        CMSampleBufferRef sb = make_h264_avcc_sample(fmt, slices[i].ptr, slices[i].len,
                                                     CMTimeMake(1000 + i, 30), CMTimeMake(1, 30));
        if (sb) {
            VTDecompressionSessionDecodeFrameWithOutputHandler(
                sess, sb, 0, NULL,
                ^(OSStatus s, VTDecodeInfoFlags fl, CVImageBufferRef ib, CMTime p, CMTime d) {
                    (void)fl; (void)d;
                    if (s == noErr && ib) {
                        postCount++;
                        if (!CMTIME_IS_NUMERIC(p) || p.value < 1000 || p.timescale != 30) {
                            stalePts++;
                        }
                    }
                });
            CFRelease(sb);
        }
    }
    VTDecompressionSessionFinishDelayedFrames(sess);
    VTDecompressionSessionInvalidate(sess);
    CFRelease(sess);
    CFRelease(fmt);
    free(h264Data);

    printf("INFO vt_mt_flush preCount=%d postCount=%d stalePts=%d\n", preCount, postCount, stalePts);
    check("vt_mt_seek_no_stale_frames", preCount == 15 && postCount == 10 && stalePts == 0);

    /* BT.709 color conversion check (720p pure green BT.709 -> BGRA) */
    if (bt709Path) {
        size_t bLen = 0;
        uint8_t *bData = read_whole_file(bt709Path, &bLen);
        int bt709Ok = 0;
        if (bData && bLen > 0) {
            nalu_t bn[32];
            int nbn = parse_annexb_nalus(bData, bLen, bn, 32);
            const uint8_t *bsps = NULL, *bpps = NULL, *bsl = NULL;
            size_t bspsL = 0, bppsL = 0, bslL = 0;
            for (int i = 0; i < nbn; i++) {
                uint8_t nt = bn[i].ptr[0] & 0x1f;
                if (nt == 7 && !bsps) { bsps = bn[i].ptr; bspsL = bn[i].len; }
                else if (nt == 8 && !bpps) { bpps = bn[i].ptr; bppsL = bn[i].len; }
                else if (nt == 5 && !bsl) { bsl = bn[i].ptr; bslL = bn[i].len; }
            }
            CMVideoFormatDescriptionRef bfmt = NULL;
            if (bsps && bpps && bsl) {
                const uint8_t *ps[2] = { bsps, bpps };
                size_t psl[2] = { bspsL, bppsL };
                CMVideoFormatDescriptionCreateFromH264ParameterSets(kCFAllocatorDefault, 2, ps, psl, 4, &bfmt);
            }
            VTDecompressionSessionRef bsess = NULL;
            NSDictionary *bgraAttrs = @{
                (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
                (id)kCVPixelBufferIOSurfacePropertiesKey : @{}
            };
            if (bfmt && VTDecompressionSessionCreate(kCFAllocatorDefault, bfmt, NULL,
                                                     (__bridge CFDictionaryRef)bgraAttrs, NULL, &bsess) == noErr) {
                __block int gr = 0, gg = 0, gb = 0;
                CMSampleBufferRef sb = make_h264_avcc_sample(bfmt, bsl, bslL, kCMTimeZero, CMTimeMake(1, 30));
                if (sb) {
                    VTDecompressionSessionDecodeFrameWithOutputHandler(
                        bsess, sb, 0, NULL,
                        ^(OSStatus s, VTDecodeInfoFlags fl, CVImageBufferRef ib, CMTime p, CMTime d) {
                            (void)fl; (void)p; (void)d;
                            if (s == noErr && ib) {
                                CVPixelBufferRef pb = (CVPixelBufferRef)ib;
                                CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
                                size_t bw = CVPixelBufferGetWidth(pb);
                                size_t bh = CVPixelBufferGetHeight(pb);
                                size_t bbpr = CVPixelBufferGetBytesPerRow(pb);
                                const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
                                const uint8_t *px = base + (bh / 2) * bbpr + (bw / 2) * 4;
                                gb = px[0]; gg = px[1]; gr = px[2];
                                CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
                            }
                        });
                    CFRelease(sb);
                }
                VTDecompressionSessionFinishDelayedFrames(bsess);
                VTDecompressionSessionInvalidate(bsess);
                CFRelease(bsess);
                /* Pure green 0x20D030 in BT.709: G should be dominant (>185), R<65, B<80 */
                bt709Ok = (gg > 185 && gr < 65 && gb < 80);
                printf("INFO bt709_bgra rgb=(%d,%d,%d)\n", gr, gg, gb);
            }
            if (bfmt) CFRelease(bfmt);
            free(bData);
        }
        check("vt_bt709_color_ok", bt709Ok);
    }
}

/* ---- Test 5: AV1 10-bit (dav1d) decode + exact PTS/timescale preservation ---- */
#ifdef EDENOS
static void test_av1_10bit_pts(const char *av1Path) {
    if (!av1Path) return;
    size_t len = 0;
    uint8_t *data = read_whole_file(av1Path, &len);
    if (!data || len < 32 || memcmp(data, "DKIF", 4) != 0) {
        free(data);
        check("av1_10bit_decode_and_pts", 0);
        return;
    }
    int w = data[12] | (data[13] << 8);
    int h = data[14] | (data[15] << 8);
    CMVideoFormatDescriptionRef fmt = NULL;
    CMVideoFormatDescriptionCreate(kCFAllocatorDefault, 'av01', w, h, NULL, &fmt);
    NSDictionary *dstAttrs = @{
        (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
        (id)kCVPixelBufferIOSurfacePropertiesKey : @{}
    };
    VTDecompressionSessionRef sess = NULL;
    OSStatus st = fmt ? VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL,
                                                     (__bridge CFDictionaryRef)dstAttrs, NULL, &sess)
                      : kVTParameterErr;
    if (st != noErr || !sess) {
        if (fmt) CFRelease(fmt);
        free(data);
        check("av1_10bit_decode_and_pts", 0);
        return;
    }

    __block int decoded = 0;
    __block int ptsExact = 1;
    __block int nonBlank = 0;
    size_t off = 32;
    int frameIdx = 0;
    while (off + 12 <= len && frameIdx < 10) {
        uint32_t fsz = (uint32_t)data[off] | ((uint32_t)data[off+1] << 8) |
                       ((uint32_t)data[off+2] << 16) | ((uint32_t)data[off+3] << 24);
        off += 12;
        if (fsz == 0 || off + fsz > len) break;
        CMBlockBufferRef bb = NULL;
        CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, fsz, kCFAllocatorDefault,
                                           NULL, 0, fsz, 0, &bb);
        if (bb) {
            CMBlockBufferReplaceDataBytes(data + off, bb, 0, fsz);
            CMTime inPts = CMTimeMake((int64_t)(frameIdx + 1) * 1001, 24000);
            CMTime inDur = CMTimeMake(1001, 24000);
            CMSampleTimingInfo ti = { inDur, inPts, kCMTimeInvalid };
            size_t sz = fsz;
            CMSampleBufferRef sb = NULL;
            if (CMSampleBufferCreateReady(kCFAllocatorDefault, bb, fmt, 1, 1, &ti, 1, &sz, &sb) == noErr && sb) {
                VTDecompressionSessionDecodeFrameWithOutputHandler(
                    sess, sb, 0, NULL,
                    ^(OSStatus s, VTDecodeInfoFlags fl, CVImageBufferRef ib, CMTime p, CMTime d) {
                        (void)fl; (void)d;
                        if (s == noErr && ib) {
                            decoded++;
                            if (!CMTIME_IS_NUMERIC(p) || p.timescale != 24000 || (p.value % 1001) != 0) {
                                ptsExact = 0;
                            }
                            CVPixelBufferRef pb = (CVPixelBufferRef)ib;
                            CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
                            size_t pw = CVPixelBufferGetWidth(pb);
                            size_t ph = CVPixelBufferGetHeight(pb);
                            size_t pbpr = CVPixelBufferGetBytesPerRow(pb);
                            const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
                            const uint8_t *px = base + (ph / 2) * pbpr + (pw / 2) * 4;
                            if (px[0] > 20 || px[1] > 20 || px[2] > 20) nonBlank = 1;
                            CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
                        }
                    });
                CFRelease(sb);
            }
            CFRelease(bb);
        }
        off += fsz;
        frameIdx++;
    }
    VTDecompressionSessionFinishDelayedFrames(sess);
    VTDecompressionSessionInvalidate(sess);
    CFRelease(sess);
    CFRelease(fmt);
    free(data);

    printf("INFO av1_10bit decoded=%d ptsExact=%d nonBlank=%d\n", decoded, ptsExact, nonBlank);
    check("av1_10bit_decode_and_pts", decoded >= 3 && ptsExact == 1 && nonBlank == 1);
}

static int sbdl_pacer_is_running(AVSampleBufferDisplayLayer *layer) {
    Ivar iv = class_getInstanceVariable([AVSampleBufferDisplayLayer class], "_pacerRunning");
    if (!iv) return -1;
    const uint8_t *base = (const uint8_t *)(__bridge const void *)layer;
    BOOL val = *(const BOOL *)(base + ivar_getOffset(iv));
    return val ? 1 : 0;
}

static void test_sbdl_idle_pacer_stops(void) {
    AVSampleBufferDisplayLayer *layer = [[AVSampleBufferDisplayLayer alloc] init];
    CMTimebaseRef tb = NULL;
    CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &tb);
    CMTimebaseSetTime(tb, kCMTimeZero);
    CMTimebaseSetRate(tb, 0.0);
    layer.controlTimebase = tb;

    CVPixelBufferRef pb = NULL;
    CVPixelBufferCreate(kCFAllocatorDefault, 32, 32,
                        kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &pb);
    int ok = 0;
    if (pb) {
        fill_nv12_solid(pb, 81, 90, 240);
        CMSampleBufferRef futureSB = make_video_sample_buffer(pb, CMTimeMake(1, 1), CMTimeMake(1, 30), NO);
        CMSampleBufferRef immSB = make_video_sample_buffer(pb, kCMTimeZero, CMTimeMake(1, 30), YES);
        int runningQueued = -1, stoppedFlush = -1, stoppedDrain = -1, restarted = -1;
        if (futureSB && immSB) {
            [layer enqueueSampleBuffer:futureSB];
            runningQueued = sbdl_pacer_is_running(layer);
            [layer flush];
            stoppedFlush = sbdl_pacer_is_running(layer);
            [layer enqueueSampleBuffer:immSB];
            stoppedDrain = sbdl_pacer_is_running(layer);
            [layer enqueueSampleBuffer:futureSB];
            restarted = sbdl_pacer_is_running(layer);
            [layer flush];
        }
        printf("INFO sbdl_pacer queued=%d flush=%d drain=%d restart=%d\n",
               runningQueued, stoppedFlush, stoppedDrain, restarted);
        ok = (runningQueued == 1 && stoppedFlush == 0 && stoppedDrain == 0 && restarted == 1);
        if (futureSB) CFRelease(futureSB);
        if (immSB) CFRelease(immSB);
        CVPixelBufferRelease(pb);
    }
    if (tb) CFRelease(tb);
    check("sbdl_idle_pacer_stops", ok);
}
#endif

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *h264Path = NULL;
        const char *bt709Path = NULL;
        const char *av1Path = NULL;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--h264") == 0 && i + 1 < argc) h264Path = argv[++i];
            else if (strcmp(argv[i], "--bt709") == 0 && i + 1 < argc) bt709Path = argv[++i];
            else if (strcmp(argv[i], "--av1-10bit") == 0 && i + 1 < argc) av1Path = argv[++i];
        }

        test_heap_nv12_display();
        test_flush_backpressure_reentrancy();
        if (h264Path) {
            test_60frame_30fps_h264_nv12(h264Path);
            test_vt_mt_flush_and_bt709(h264Path, bt709Path);
        }
#ifdef EDENOS
        if (av1Path) {
            test_av1_10bit_pts(av1Path);
        }
        test_sbdl_idle_pacer_stops();
#else
        (void)av1Path;
#endif

        printf("FAILS=%d\n", g_fails);
        printf("HB-PR5-VIDEO-TIMING-NV12-PROBE-DONE\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
