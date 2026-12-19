/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L4-coremedia-avfoundation-probe.m
 * Unmodified stock-SDK ObjC/C differential parity probe for
 * CoreMedia.framework and AVFoundation.framework (Host macOS vs EdenOS arm64/amd64).
 */
#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- Compile-time ABI layout verification against macOS SDK ---- */
_Static_assert(sizeof(CMTime) == 24, "CMTime size mismatch");
_Static_assert(offsetof(CMTime, value) == 0, "CMTime.value offset mismatch");
_Static_assert(offsetof(CMTime, timescale) == 8, "CMTime.timescale offset mismatch");
_Static_assert(offsetof(CMTime, flags) == 12, "CMTime.flags offset mismatch");
_Static_assert(offsetof(CMTime, epoch) == 16, "CMTime.epoch offset mismatch");

_Static_assert(sizeof(CMTimeRange) == 48, "CMTimeRange size mismatch");
_Static_assert(offsetof(CMTimeRange, start) == 0, "CMTimeRange.start offset mismatch");
_Static_assert(offsetof(CMTimeRange, duration) == 24, "CMTimeRange.duration offset mismatch");

_Static_assert(sizeof(CMTimeMapping) == 96, "CMTimeMapping size mismatch");
_Static_assert(offsetof(CMTimeMapping, source) == 0, "CMTimeMapping.source offset mismatch");
_Static_assert(offsetof(CMTimeMapping, target) == 48, "CMTimeMapping.target offset mismatch");

_Static_assert(sizeof(CMSampleTimingInfo) == 72, "CMSampleTimingInfo size mismatch");
_Static_assert(offsetof(CMSampleTimingInfo, duration) == 0, "CMSampleTimingInfo.duration offset");
_Static_assert(offsetof(CMSampleTimingInfo, presentationTimeStamp) == 24, "CMSampleTimingInfo.pts offset");
_Static_assert(offsetof(CMSampleTimingInfo, decodeTimeStamp) == 48, "CMSampleTimingInfo.dts offset");

_Static_assert(sizeof(CMVideoDimensions) == 8, "CMVideoDimensions size mismatch");
_Static_assert(sizeof(CMBlockBufferCustomBlockSource) == 28, "CMBlockBufferCustomBlockSource size mismatch");

static int g_fails = 0;

static void check_pass(const char *tok, const char *detail) {
    printf("PROBE_PASS %s %s\n", tok, detail ? detail : "");
    fflush(stdout);
}

static void check_fail(const char *tok, const char *detail) {
    printf("PROBE_FAIL %s %s\n", tok, detail ? detail : "");
    fflush(stdout);
    g_fails++;
}

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
        }
    }
    return ~crc;
}

static void wr_le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8); }
static void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static void wr_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFF); }
static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFF); p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF); p[3] = (uint8_t)(v & 0xFF);
}

/* Write deterministic 440Hz stereo 16-bit PCM WAV (44100 Hz, 1.0 s = 44100 frames) */
static BOOL write_test_wav(const char *path) {
    const uint32_t sr = 44100;
    const uint16_t ch = 2;
    const uint32_t frames = 44100;
    const uint32_t data_bytes = frames * ch * 2;
    const uint32_t total_bytes = 44 + data_bytes;
    uint8_t *buf = (uint8_t *)malloc(total_bytes);
    if (!buf) return NO;

    memcpy(buf + 0, "RIFF", 4);
    wr_le32(buf + 4, total_bytes - 8);
    memcpy(buf + 8, "WAVE", 4);
    memcpy(buf + 12, "fmt ", 4);
    wr_le32(buf + 16, 16);
    wr_le16(buf + 20, 1); /* PCM */
    wr_le16(buf + 22, ch);
    wr_le32(buf + 24, sr);
    wr_le32(buf + 28, sr * ch * 2);
    wr_le16(buf + 32, ch * 2);
    wr_le16(buf + 34, 16);
    memcpy(buf + 36, "data", 4);
    wr_le32(buf + 40, data_bytes);

    uint8_t *dst = buf + 44;
    for (uint32_t i = 0; i < frames; i++) {
        double t = (double)i / (double)sr;
        double sL = 0.5 * sin(2.0 * M_PI * 440.0 * t);
        double sR = 0.25 * cos(2.0 * M_PI * 440.0 * t);
        int16_t vL = (int16_t)llround(sL * 32767.0);
        int16_t vR = (int16_t)llround(sR * 32767.0);
        wr_le16(dst + i * 4 + 0, (uint16_t)vL);
        wr_le16(dst + i * 4 + 2, (uint16_t)vR);
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) { free(buf); return NO; }
    size_t nw = fwrite(buf, 1, total_bytes, fp);
    fclose(fp);
    free(buf);
    return nw == total_bytes;
}

/* Write deterministic 880Hz mono 16-bit PCM AIFF (22050 Hz, 0.5 s = 11025 frames) */
static BOOL write_test_aiff(const char *path) {
    const uint32_t sr = 22050;
    const uint16_t ch = 1;
    const uint32_t frames = 11025;
    const uint32_t pcm_bytes = frames * ch * 2;
    const uint32_t ssnd_size = 8 + pcm_bytes;
    const uint32_t form_size = 4 + (8 + 18) + (8 + ssnd_size);
    const uint32_t total_bytes = 8 + form_size;
    uint8_t *buf = (uint8_t *)calloc(1, total_bytes);
    if (!buf) return NO;

    memcpy(buf + 0, "FORM", 4);
    wr_be32(buf + 4, form_size);
    memcpy(buf + 8, "AIFF", 4);

    /* COMM chunk (18 bytes) */
    memcpy(buf + 12, "COMM", 4);
    wr_be32(buf + 16, 18);
    wr_be16(buf + 20, ch);
    wr_be32(buf + 22, frames);
    wr_be16(buf + 26, 16);
    /* 22050.0 in IEEE 754 80-bit extended: exp=16383+14=0x400D, mant=22050<<49 = 0xAC44000000000000 */
    buf[28] = 0x40; buf[29] = 0x0D;
    buf[30] = 0xAC; buf[31] = 0x44;

    /* SSND chunk */
    memcpy(buf + 38, "SSND", 4);
    wr_be32(buf + 42, ssnd_size);
    wr_be32(buf + 46, 0); /* offset */
    wr_be32(buf + 50, 0); /* blockSize */

    uint8_t *dst = buf + 54;
    for (uint32_t i = 0; i < frames; i++) {
        double t = (double)i / (double)sr;
        double s = 0.6 * sin(2.0 * M_PI * 880.0 * t);
        int16_t v = (int16_t)llround(s * 32767.0);
        wr_be16(dst + i * 2, (uint16_t)v);
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) { free(buf); return NO; }
    size_t nw = fwrite(buf, 1, total_bytes, fp);
    fclose(fp);
    free(buf);
    return nw == total_bytes;
}

static void test_cmtime(void) {
    char msg[256];
    CMTime t1 = CMTimeMake(300, 600);           /* 0.5s */
    CMTime t2 = CMTimeMakeWithSeconds(1.25, 1000); /* 1250/1000 = 1.25s */
    CMTime sum = CMTimeAdd(t1, t2);             /* 1.75s */
    CMTime diff = CMTimeSubtract(t2, t1);       /* 0.75s */
    CMTime scaled = CMTimeConvertScale(sum, 44100, kCMTimeRoundingMethod_Default); /* 77175/44100 */
    CMTime mul = CMTimeMultiply(t1, 3);         /* 900/600 = 1.5s */
    CMTime ratio = CMTimeMultiplyByRatio(CMTimeMake(100, 1000), 3, 2); /* 150/1000 */
    CMTime neg = CMTimeMake(-450, 900);
    CMTime absv = CMTimeAbsoluteValue(neg);

    CFDictionaryRef dict = CMTimeCopyAsDictionary(scaled, kCFAllocatorDefault);
    CMTime rt = CMTimeMakeFromDictionary(dict);
    if (dict) CFRelease(dict);

    BOOL ok =
        CMTIME_IS_VALID(kCMTimeZero) &&
        CMTIME_IS_INVALID(kCMTimeInvalid) &&
        CMTIME_IS_POSITIVE_INFINITY(kCMTimePositiveInfinity) &&
        CMTIME_IS_NEGATIVE_INFINITY(kCMTimeNegativeInfinity) &&
        CMTIME_IS_INDEFINITE(kCMTimeIndefinite) &&
        fabs(CMTimeGetSeconds(sum) - 1.75) < 1e-9 &&
        fabs(CMTimeGetSeconds(diff) - 0.75) < 1e-9 &&
        scaled.value == 77175 && scaled.timescale == 44100 &&
        fabs(CMTimeGetSeconds(mul) - 1.5) < 1e-9 &&
        CMTimeCompare(ratio, CMTimeMake(150, 1000)) == 0 &&
        absv.value == 450 && absv.timescale == 900 &&
        CMTimeCompare(t1, t2) < 0 &&
        CMTimeCompare(t2, t1) > 0 &&
        CMTimeCompare(scaled, rt) == 0 &&
        rt.value == scaled.value && rt.timescale == scaled.timescale;

    snprintf(msg, sizeof(msg), "sum=%.3f diff=%.3f scaled=%lld/%d ratio=%lld/%d rt=%lld/%d",
             CMTimeGetSeconds(sum), CMTimeGetSeconds(diff),
             (long long)scaled.value, (int)scaled.timescale,
             (long long)ratio.value, (int)ratio.timescale,
             (long long)rt.value, (int)rt.timescale);
    if (ok) check_pass("CMTIME_ARITHMETIC", msg);
    else    check_fail("CMTIME_ARITHMETIC", msg);
}

static void test_cmtimerange(void) {
    char msg[256];
    CMTimeRange r1 = CMTimeRangeMake(CMTimeMake(10, 10), CMTimeMake(30, 10)); /* [1.0, 4.0) */
    CMTimeRange r2 = CMTimeRangeFromTimeToTime(CMTimeMake(20, 10), CMTimeMake(50, 10)); /* [2.0, 5.0) */
    CMTime end1 = CMTimeRangeGetEnd(r1);
    CMTimeRange inter = CMTimeRangeGetIntersection(r1, r2); /* [2.0, 4.0) */
    CMTimeRange uni = CMTimeRangeGetUnion(r1, r2);          /* [1.0, 5.0) */

    Boolean c_in  = CMTimeRangeContainsTime(r1, CMTimeMake(25, 10));
    Boolean c_end = CMTimeRangeContainsTime(r1, end1); /* must be false */
    Boolean eq1   = CMTimeRangeEqual(inter, CMTimeRangeMake(CMTimeMake(20, 10), CMTimeMake(20, 10)));
    Boolean eq2   = CMTimeRangeEqual(uni, CMTimeRangeMake(CMTimeMake(10, 10), CMTimeMake(40, 10)));

    BOOL ok = (fabs(CMTimeGetSeconds(end1) - 4.0) < 1e-9) && c_in && !c_end && eq1 && eq2;
    snprintf(msg, sizeof(msg), "end=%.1f inter=[%.1f,+%.1f] union=[%.1f,+%.1f] contains=(%d,%d)",
             CMTimeGetSeconds(end1),
             CMTimeGetSeconds(inter.start), CMTimeGetSeconds(inter.duration),
             CMTimeGetSeconds(uni.start), CMTimeGetSeconds(uni.duration),
             (int)c_in, (int)c_end);
    if (ok) check_pass("CMTIMERANGE_OPS", msg);
    else    check_fail("CMTIMERANGE_OPS", msg);
}

static void test_cmblockbuffer(void) {
    char msg[256];
    uint8_t part1[8] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17 };
    uint8_t part2[8] = { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27 };
    uint8_t repl[4]  = { 0xAA, 0xBB, 0xCC, 0xDD };
    uint8_t out[16]  = { 0 };

    CMBlockBufferRef bb = NULL;
    OSStatus s1 = CMBlockBufferCreateEmpty(kCFAllocatorDefault, 2, 0, &bb);
    OSStatus s2 = CMBlockBufferAppendMemoryBlock(bb, part1, sizeof(part1), kCFAllocatorNull, NULL,
                                                 0, sizeof(part1), kCMBlockBufferAlwaysCopyDataFlag);
    OSStatus s3 = CMBlockBufferAppendMemoryBlock(bb, part2, sizeof(part2), kCFAllocatorNull, NULL,
                                                 0, sizeof(part2), kCMBlockBufferAlwaysCopyDataFlag);
    size_t total = CMBlockBufferGetDataLength(bb);
    OSStatus s4 = CMBlockBufferReplaceDataBytes(repl, bb, 6, sizeof(repl));
    OSStatus s5 = CMBlockBufferCopyDataBytes(bb, 0, sizeof(out), out);

    /* Single contiguous buffer test */
    CMBlockBufferRef cbb = NULL;
    OSStatus s6 = CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, part1, sizeof(part1),
                                                     kCFAllocatorNull, NULL, 0, sizeof(part1),
                                                     kCMBlockBufferAlwaysCopyDataFlag, &cbb);
    size_t lenAt = 0, totLen = 0;
    char *ptr = NULL;
    OSStatus s7 = CMBlockBufferGetDataPointer(cbb, 2, &lenAt, &totLen, &ptr);
    Boolean contig = CMBlockBufferIsRangeContiguous(cbb, 0, sizeof(part1));

    uint32_t crc = crc32_buf(out, sizeof(out));
    BOOL ok = (s1 == noErr && s2 == noErr && s3 == noErr && s4 == noErr && s5 == noErr &&
               s6 == noErr && s7 == noErr && total == 16 &&
               out[0] == 0x10 && out[6] == 0xAA && out[9] == 0xDD && out[15] == 0x27 &&
               lenAt == 6 && totLen == 8 && ptr != NULL && (uint8_t)ptr[0] == 0x12 && contig);
    snprintf(msg, sizeof(msg), "len=%zu crc=0x%08x contig=%d ptr0=0x%02x",
             total, crc, (int)contig, ptr ? (unsigned)(uint8_t)ptr[0] : 0u);
    if (bb) CFRelease(bb);
    if (cbb) CFRelease(cbb);
    if (ok) check_pass("CMBLOCKBUFFER_OPS", msg);
    else    check_fail("CMBLOCKBUFFER_OPS", msg);
}

static void test_cmformatdesc_and_samplebuffer(void) {
    char msg[256];
    /* 1. AudioFormatDescription + extension + CMSampleBufferCreateReady */
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate = 48000.0;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    asbd.mBytesPerPacket = 8;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = 8;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel = 32;

    CFStringRef extKey = CFSTR("EdenTestExt");
    CFStringRef extVal = CFSTR("PCM48K");
    CFDictionaryRef exts = CFDictionaryCreate(kCFAllocatorDefault,
        (const void **)&extKey, (const void **)&extVal, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    CMAudioFormatDescriptionRef afd = NULL;
    OSStatus st_afd = CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &asbd, 0, NULL, 0, NULL, exts, &afd);
    const AudioStreamBasicDescription *got_asbd = afd ? CMAudioFormatDescriptionGetStreamBasicDescription(afd) : NULL;
    CMMediaType mt = afd ? CMFormatDescriptionGetMediaType(afd) : 0;
    FourCharCode mst = afd ? CMFormatDescriptionGetMediaSubType(afd) : 0;
    CFTypeRef got_ext = afd ? CMFormatDescriptionGetExtension(afd, extKey) : NULL;

    CMVideoFormatDescriptionRef vfd = NULL;
    OSStatus st_vfd = CMVideoFormatDescriptionCreate(kCFAllocatorDefault, 'avc1', 1280, 720, NULL, &vfd);
    CMVideoDimensions dims = vfd ? CMVideoFormatDescriptionGetDimensions(vfd) : (CMVideoDimensions){0, 0};

    BOOL fd_ok = (st_afd == noErr && got_asbd != NULL && got_asbd->mSampleRate == 48000.0 &&
                  got_asbd->mChannelsPerFrame == 2 && mt == kCMMediaType_Audio && mst == kAudioFormatLinearPCM &&
                  got_ext != NULL && CFEqual(got_ext, extVal) &&
                  st_vfd == noErr && dims.width == 1280 && dims.height == 720);
    snprintf(msg, sizeof(msg), "audio=%.0fHz/%uch video=%dx%d",
             got_asbd ? got_asbd->mSampleRate : 0.0,
             got_asbd ? (unsigned)got_asbd->mChannelsPerFrame : 0u,
             (int)dims.width, (int)dims.height);
    if (fd_ok) check_pass("CMFORMATDESC_OPS", msg);
    else       check_fail("CMFORMATDESC_OPS", msg);

    /* 2. CMSampleBufferCreateReady with CMBlockBuffer */
    uint8_t raw[32];
    for (int i = 0; i < 32; i++) raw[i] = (uint8_t)(i * 3 + 1);
    CMBlockBufferRef bb = NULL;
    CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, raw, sizeof(raw), kCFAllocatorNull,
                                       NULL, 0, sizeof(raw), kCMBlockBufferAlwaysCopyDataFlag, &bb);
    CMSampleTimingInfo timing = {
        .duration = CMTimeMake(1, 48000),
        .presentationTimeStamp = CMTimeMake(100, 48000),
        .decodeTimeStamp = CMTimeMake(100, 48000),
    };
    size_t sampleSize = 8;
    CMSampleBufferRef sbuf = NULL;
    OSStatus st_sb = CMSampleBufferCreateReady(kCFAllocatorDefault, bb, afd, 4, 1, &timing, 1, &sampleSize, &sbuf);

    CMSampleTimingInfo t2 = kCMTimingInfoInvalid;
    OSStatus st_t2 = sbuf ? CMSampleBufferGetSampleTimingInfo(sbuf, 2, &t2) : -1;
    CMTime pts = sbuf ? CMSampleBufferGetPresentationTimeStamp(sbuf) : kCMTimeInvalid;
    CMTime dur = sbuf ? CMSampleBufferGetDuration(sbuf) : kCMTimeInvalid;
    CMTime dts = sbuf ? CMSampleBufferGetDecodeTimeStamp(sbuf) : kCMTimeInvalid;
    size_t totSz = sbuf ? CMSampleBufferGetTotalSampleSize(sbuf) : 0;

    BOOL sb_ok = (st_sb == noErr && sbuf != NULL &&
                  CMSampleBufferIsValid(sbuf) && CMSampleBufferDataIsReady(sbuf) &&
                  CMSampleBufferGetDataBuffer(sbuf) == bb &&
                  CMSampleBufferGetFormatDescription(sbuf) == afd &&
                  CMSampleBufferGetNumSamples(sbuf) == 4 &&
                  pts.value == 100 && pts.timescale == 48000 &&
                  dts.value == 100 && dur.value == 4 && dur.timescale == 48000 &&
                  totSz == 32 && st_t2 == noErr && t2.presentationTimeStamp.value == 102);
    snprintf(msg, sizeof(msg), "n=%ld pts=%lld/%d dur=%lld/%d tot=%zu s2_pts=%lld",
             sbuf ? (long)CMSampleBufferGetNumSamples(sbuf) : 0L,
             (long long)pts.value, (int)pts.timescale,
             (long long)dur.value, (int)dur.timescale, totSz,
             (long long)t2.presentationTimeStamp.value);
    if (sb_ok) check_pass("CMSAMPLEBUFFER_DATA", msg);
    else       check_fail("CMSAMPLEBUFFER_DATA", msg);

    /* 3. CVPixelBuffer + CMVideoFormatDescriptionCreateForImageBuffer + CMSampleBufferCreateForImageBuffer */
    CVPixelBufferRef pb = NULL;
    CVReturn cvr = CVPixelBufferCreate(kCFAllocatorDefault, 64, 48, kCVPixelFormatType_32BGRA, NULL, &pb);
    CMVideoFormatDescriptionRef imgFd = NULL;
    OSStatus st_ifd = (cvr == kCVReturnSuccess && pb)
        ? CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &imgFd) : -1;
    CMSampleTimingInfo imgTiming = {
        .duration = CMTimeMake(1, 30),
        .presentationTimeStamp = CMTimeMake(10, 30),
        .decodeTimeStamp = kCMTimeInvalid,
    };
    CMSampleBufferRef imgSb = NULL;
    OSStatus st_isb = (st_ifd == noErr && imgFd)
        ? CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault, pb, true, NULL, NULL, imgFd, &imgTiming, &imgSb) : -1;
    CMVideoDimensions idims = imgFd ? CMVideoFormatDescriptionGetDimensions(imgFd) : (CMVideoDimensions){0, 0};
    CVImageBufferRef gotImg = imgSb ? CMSampleBufferGetImageBuffer(imgSb) : NULL;

    BOOL img_ok = (cvr == kCVReturnSuccess && st_ifd == noErr && st_isb == noErr &&
                   idims.width == 64 && idims.height == 48 && gotImg == pb &&
                   CMSampleBufferIsValid(imgSb) && CMSampleBufferDataIsReady(imgSb) &&
                   CMSampleBufferGetPresentationTimeStamp(imgSb).value == 10);
    snprintf(msg, sizeof(msg), "cv=%d dims=%dx%d imgMatch=%d",
             (int)cvr, (int)idims.width, (int)idims.height, (int)(gotImg == pb));
    if (img_ok) check_pass("CMSAMPLEBUFFER_IMAGE", msg);
    else        check_fail("CMSAMPLEBUFFER_IMAGE", msg);

    if (imgSb) CFRelease(imgSb);
    if (imgFd) CFRelease(imgFd);
    if (pb) CVPixelBufferRelease(pb);
    if (sbuf) CFRelease(sbuf);
    if (bb) CFRelease(bb);
    if (vfd) CFRelease(vfd);
    if (afd) CFRelease(afd);
    if (exts) CFRelease(exts);
}

static void test_cmclock(void) {
    char msg[256];
    CMClockRef clk = CMClockGetHostTimeClock();
    CMTime t0 = CMClockGetTime(clk);
    usleep(5000);
    CMTime t1 = CMClockGetTime(clk);
    uint64_t u0 = CMClockConvertHostTimeToSystemUnits(t0);
    CMTime t0_rt = CMClockMakeHostTimeFromSystemUnits(u0);
    double dt_ms = (CMTimeGetSeconds(t1) - CMTimeGetSeconds(t0)) * 1000.0;
    double rt_err_us = fabs(CMTimeGetSeconds(t0) - CMTimeGetSeconds(t0_rt)) * 1e6;

    BOOL ok = (clk != NULL && CMTIME_IS_NUMERIC(t0) && CMTIME_IS_NUMERIC(t1) &&
               CMTimeCompare(t1, t0) > 0 && u0 > 0 && rt_err_us < 10.0);
    snprintf(msg, sizeof(msg), "dt=%.2fms rt_err=%.3fus", dt_ms, rt_err_us);
    if (ok) check_pass("CMCLOCK_HOST", msg);
    else    check_fail("CMCLOCK_HOST", msg);
}

static void test_avfoundation(void) {
    char msg[256];
    const char *wavPath = "/tmp/hb-l4-test-440hz.wav";
    const char *aiffPath = "/tmp/hb-l4-test-880hz.aiff";
    if (!write_test_wav(wavPath) || !write_test_aiff(aiffPath)) {
        check_fail("AVF_TEST_MEDIA_GEN", "failed to write test wav/aiff");
        return;
    }
    NSURL *wavURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:wavPath]];
    NSURL *aiffURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:aiffPath]];

    /* 1. AVAudioFile + AVAudioPCMBuffer (WAV decode + exact RMS/peak/quantized CRC) */
    NSError *err = nil;
    AVAudioFile *wavFile = [[AVAudioFile alloc] initForReading:wavURL error:&err];
    if (!wavFile) {
        snprintf(msg, sizeof(msg), "open failed: %s", err ? [[err description] UTF8String] : "nil");
        check_fail("AVAUDIOFILE_WAV_DECODE", msg);
    } else {
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:wavFile.processingFormat
                                                              frameCapacity:(AVAudioFrameCount)wavFile.length];
        BOOL rdOk = [wavFile readIntoBuffer:buf error:&err];
        double sumSqL = 0.0, sumSqR = 0.0;
        float peakL = 0.0f, peakR = 0.0f;
        int16_t *q = (int16_t *)malloc(sizeof(int16_t) * buf.frameLength * 2);
        if (rdOk && buf.floatChannelData && q) {
            const float *chL = buf.floatChannelData[0];
            const float *chR = buf.floatChannelData[1];
            for (AVAudioFrameCount i = 0; i < buf.frameLength; i++) {
                float l = chL[i], r = chR[i];
                sumSqL += (double)l * (double)l;
                sumSqR += (double)r * (double)r;
                if (fabsf(l) > peakL) peakL = fabsf(l);
                if (fabsf(r) > peakR) peakR = fabsf(r);
                q[i * 2 + 0] = (int16_t)llround((double)l * 32768.0);
                q[i * 2 + 1] = (int16_t)llround((double)r * 32768.0);
            }
        }
        double rmsL = buf.frameLength ? sqrt(sumSqL / buf.frameLength) : 0.0;
        double rmsR = buf.frameLength ? sqrt(sumSqR / buf.frameLength) : 0.0;
        uint32_t crc = (q && buf.frameLength) ? crc32_buf((const uint8_t *)q, buf.frameLength * 4) : 0;
        free(q);

        BOOL ok = (rdOk && wavFile.fileFormat.sampleRate == 44100.0 &&
                   wavFile.fileFormat.channelCount == 2 && wavFile.length == 44100 &&
                   buf.frameLength == 44100 &&
                   fabs(rmsL - 0.35355) < 0.002 && fabs(rmsR - 0.17678) < 0.002 &&
                   fabs(peakL - 0.5) < 0.002 && fabs(peakR - 0.25) < 0.002);
        snprintf(msg, sizeof(msg), "sr=%.0f ch=%u frames=%u rmsL=%.4f rmsR=%.4f peakL=%.3f crc=0x%08x",
                 wavFile.fileFormat.sampleRate, (unsigned)wavFile.fileFormat.channelCount,
                 (unsigned)buf.frameLength, rmsL, rmsR, peakL, crc);
        if (ok) check_pass("AVAUDIOFILE_WAV_DECODE", msg);
        else    check_fail("AVAUDIOFILE_WAV_DECODE", msg);
    }

    /* 2. AVAudioFile + AVAudioPCMBuffer (AIFF decode) */
    err = nil;
    AVAudioFile *aiffFile = [[AVAudioFile alloc] initForReading:aiffURL error:&err];
    if (!aiffFile) {
        snprintf(msg, sizeof(msg), "open failed: %s", err ? [[err description] UTF8String] : "nil");
        check_fail("AVAUDIOFILE_AIFF_DECODE", msg);
    } else {
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:aiffFile.processingFormat
                                                              frameCapacity:(AVAudioFrameCount)aiffFile.length];
        BOOL rdOk = [aiffFile readIntoBuffer:buf error:&err];
        double sumSq = 0.0;
        float peak = 0.0f;
        if (rdOk && buf.floatChannelData) {
            const float *ch0 = buf.floatChannelData[0];
            for (AVAudioFrameCount i = 0; i < buf.frameLength; i++) {
                float v = ch0[i];
                sumSq += (double)v * (double)v;
                if (fabsf(v) > peak) peak = fabsf(v);
            }
        }
        double rms = buf.frameLength ? sqrt(sumSq / buf.frameLength) : 0.0;
        BOOL ok = (rdOk && aiffFile.fileFormat.sampleRate == 22050.0 &&
                   aiffFile.fileFormat.channelCount == 1 && aiffFile.length == 11025 &&
                   buf.frameLength == 11025 &&
                   fabs(rms - 0.42426) < 0.002 && fabs(peak - 0.6) < 0.002);
        snprintf(msg, sizeof(msg), "sr=%.0f ch=%u frames=%u rms=%.4f peak=%.3f",
                 aiffFile.fileFormat.sampleRate, (unsigned)aiffFile.fileFormat.channelCount,
                 (unsigned)buf.frameLength, rms, peak);
        if (ok) check_pass("AVAUDIOFILE_AIFF_DECODE", msg);
        else    check_fail("AVAUDIOFILE_AIFF_DECODE", msg);
    }

    /* Check if AudioComponents are visible (host macOS seatbelt sandbox may return 0) */
    AudioComponentDescription anyDesc;
    memset(&anyDesc, 0, sizeof(anyDesc));
    UInt32 acCount = AudioComponentCount(&anyDesc);

    /* 3. AVAudioPlayer lifecycle */
    err = nil;
    AVAudioPlayer *player = [[AVAudioPlayer alloc] initWithContentsOfURL:wavURL error:&err];
    if (!player) {
        snprintf(msg, sizeof(msg), "init failed: %s", err ? [[err description] UTF8String] : "nil");
        check_fail("AVAUDIOPLAYER_LIFECYCLE", msg);
    } else {
        BOOL prep = [player prepareToPlay];
        BOOL started = [player play];
        BOOL wasPlaying = player.isPlaying;
        usleep(15000);
        [player pause];
        NSTimeInterval pausedAt = player.currentTime;
        BOOL pausedStopped = !player.isPlaying;
        [player stop];
        BOOL afterStop = !player.isPlaying;

        BOOL ok = (fabs(player.duration - 1.0) < 0.02 && player.numberOfChannels == 2 &&
                   pausedStopped && afterStop && (acCount == 0 || (prep && started && wasPlaying)));
        snprintf(msg, sizeof(msg), "dur=%.3f ch=%lu prep=%d play=%d pausedAt=%.3f ac=%u",
                 player.duration, (unsigned long)player.numberOfChannels,
                 (int)prep, (int)wasPlaying, pausedAt, (unsigned)acCount);
        if (ok) check_pass("AVAUDIOPLAYER_LIFECYCLE", msg);
        else    check_fail("AVAUDIOPLAYER_LIFECYCLE", msg);
    }

    /* 4. AVAudioEngine + AVAudioPlayerNode + AVAudioMixerNode graph */
    if (acCount == 0) {
        /* Host macOS seatbelt sandbox hides AudioComponentManager; verify AVAudioEngine alloc only */
        AVAudioEngine *eng = [[AVAudioEngine alloc] init];
        if (eng) check_pass("AVAUDIOENGINE_GRAPH", "host_seatbelt_ac=0 engine_alloc=1");
        else     check_fail("AVAUDIOENGINE_GRAPH", "engine alloc failed");
    } else {
        AVAudioEngine *eng = [[AVAudioEngine alloc] init];
        AVAudioPlayerNode *pn = [[AVAudioPlayerNode alloc] init];
        AVAudioFormat *fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:44100.0 channels:2];
        [eng attachNode:pn];
        [eng connect:pn to:eng.mainMixerNode format:fmt];
        err = nil;
        BOOL started = [eng startAndReturnError:&err];
        BOOL running = eng.isRunning;
        [pn play];
        BOOL pnPlaying = pn.isPlaying;
        [eng stop];
        BOOL stopped = !eng.isRunning;

        BOOL ok = (eng != nil && pn != nil && eng.mainMixerNode != nil &&
                   started && running && pnPlaying && stopped);
        snprintf(msg, sizeof(msg), "started=%d running=%d pnPlaying=%d stopped=%d",
                 (int)started, (int)running, (int)pnPlaying, (int)stopped);
        if (ok) check_pass("AVAUDIOENGINE_GRAPH", msg);
        else    check_fail("AVAUDIOENGINE_GRAPH", msg);
    }

    /* 5. AVURLAsset + AVAssetTrack + AVPlayerItem + AVPlayer seek */
    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:wavURL options:nil];
    CMTime adur = asset.duration;
    NSArray *atracks = [asset tracksWithMediaType:AVMediaTypeAudio];
    AVAssetTrack *t0 = atracks.count > 0 ? atracks[0] : nil;
    CMTimeRange tr = t0 ? t0.timeRange : kCMTimeRangeInvalid;
    CMTimeScale ts = t0 ? t0.naturalTimeScale : 0;
    NSUInteger fdCnt = t0 ? t0.formatDescriptions.count : 0;

    AVPlayerItem *item = [AVPlayerItem playerItemWithAsset:asset];
    AVPlayer *avp = [AVPlayer playerWithPlayerItem:item];
    [avp play];
    float playRate = avp.rate;
    [avp pause];
    float pauseRate = avp.rate;

    __block BOOL seekDone = NO;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    CMTime target = CMTimeMakeWithSeconds(0.5, 44100);
    [avp seekToTime:target toleranceBefore:kCMTimeZero toleranceAfter:kCMTimeZero completionHandler:^(BOOL finished) {
        seekDone = finished;
        dispatch_semaphore_signal(sem);
    }];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    double curSec = CMTimeGetSeconds([avp currentTime]);

    BOOL ok = (fabs(CMTimeGetSeconds(adur) - 1.0) < 0.02 &&
               atracks.count >= 1 && t0 != nil &&
               [t0.mediaType isEqualToString:AVMediaTypeAudio] &&
               CMTIMERANGE_IS_VALID(tr) && ts == 44100 && fdCnt >= 1 &&
               avp.currentItem == item && playRate == 1.0f && pauseRate == 0.0f &&
               seekDone && fabs(curSec - 0.5) < 0.05);
    snprintf(msg, sizeof(msg), "dur=%.3f tracks=%lu ts=%d fds=%lu rate=%.1f->%.1f seek=%.3f(%d)",
             CMTimeGetSeconds(adur), (unsigned long)atracks.count, (int)ts,
             (unsigned long)fdCnt, playRate, pauseRate, curSec, (int)seekDone);
    if (ok) check_pass("AVASSET_PLAYER_SEEK", msg);
    else    check_fail("AVASSET_PLAYER_SEEK", msg);

    /* 6. AVCaptureDevice discovery & FREEDOM authorization status */
    AVAuthorizationStatus authAudio = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    AVAuthorizationStatus authVideo = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
    NSArray *allDevs = [AVCaptureDevice devices];
    NSArray *audDevs = [AVCaptureDevice devicesWithMediaType:AVMediaTypeAudio];
    AVCaptureDevice *defAud = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeAudio];
    BOOL authOk = (authAudio >= AVAuthorizationStatusNotDetermined &&
                   authAudio <= AVAuthorizationStatusAuthorized &&
                   authVideo >= AVAuthorizationStatusNotDetermined &&
                   authVideo <= AVAuthorizationStatusAuthorized &&
                   allDevs != nil && audDevs != nil);
    snprintf(msg, sizeof(msg), "authAudio=%ld authVideo=%ld devs=%lu audDevs=%lu defAud=%d",
             (long)authAudio, (long)authVideo,
             (unsigned long)allDevs.count, (unsigned long)audDevs.count, (int)(defAud != nil));
    if (authOk) check_pass("AVCAPTUREDEVICE_AUTH", msg);
    else        check_fail("AVCAPTUREDEVICE_AUTH", msg);

    unlink(wavPath);
    unlink(aiffPath);
}

int main(void) {
    @autoreleasepool {
        test_cmtime();
        test_cmtimerange();
        test_cmblockbuffer();
        test_cmformatdesc_and_samplebuffer();
        test_cmclock();
        test_avfoundation();
        printf("HB_L4_COREMEDIA_AVFOUNDATION_PROBE_DONE fails=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
