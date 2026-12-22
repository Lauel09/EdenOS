/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coremedia_parity_test.c -- Differential parity test for APP-VLC-COREMEDIA.
 *
 * Strictly macOS-clean: builds and runs identically on host macOS (ground-truth
 * oracle) and EdenOS (stock-SDK cross-compiled binary). Emits deterministic
 * `CHECK <key>: ...` lines for diff-oracle.sh comparison.
 */

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cfstr(const char *name, CFStringRef s, const char *expected) {
    char buf[256];
    memset(buf, 0, sizeof(buf));
    int ok = 0;
    if (s && CFStringGetCString(s, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8)) {
        ok = (strcmp(buf, expected) == 0) ? 1 : 0;
    }
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: val=%s ok=%d\n", name, buf[0] ? buf : "(null)", ok);
}

static void test_constants(void) {
    check_cfstr("kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms",
                kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms,
                "SampleDescriptionExtensionAtoms");
    check_cfstr("kCMFormatDescriptionExtension_Depth", kCMFormatDescriptionExtension_Depth,
                "Depth");
    check_cfstr("kCMFormatDescriptionExtension_FormatName",
                kCMFormatDescriptionExtension_FormatName, "FormatName");
    check_cfstr("kCMFormatDescriptionExtension_FullRangeVideo",
                kCMFormatDescriptionExtension_FullRangeVideo, "FullRangeVideo");
    check_cfstr("kCMFormatDescriptionColorPrimaries_DCI_P3",
                kCMFormatDescriptionColorPrimaries_DCI_P3, "DCI_P3");
    check_cfstr("kCMFormatDescriptionColorPrimaries_ITU_R_2020",
                kCMFormatDescriptionColorPrimaries_ITU_R_2020, "ITU_R_2020");
    check_cfstr("kCMFormatDescriptionColorPrimaries_P3_D65",
                kCMFormatDescriptionColorPrimaries_P3_D65, "P3_D65");
    check_cfstr("kCMFormatDescriptionTransferFunction_ITU_R_2020",
                kCMFormatDescriptionTransferFunction_ITU_R_2020, "ITU_R_2020");
    check_cfstr("kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG",
                kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG, "ITU_R_2100_HLG");
    check_cfstr("kCMFormatDescriptionTransferFunction_Linear",
                kCMFormatDescriptionTransferFunction_Linear, "Linear");
    check_cfstr("kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ",
                kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ, "SMPTE_ST_2084_PQ");
    check_cfstr("kCMFormatDescriptionTransferFunction_SMPTE_ST_428_1",
                kCMFormatDescriptionTransferFunction_SMPTE_ST_428_1, "SMPTE_ST_428_1");
    check_cfstr("kCMFormatDescriptionTransferFunction_sRGB",
                kCMFormatDescriptionTransferFunction_sRGB, "IEC_sRGB");
    check_cfstr("kCMFormatDescriptionYCbCrMatrix_ITU_R_2020",
                kCMFormatDescriptionYCbCrMatrix_ITU_R_2020, "ITU_R_2020");
    check_cfstr("kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding",
                kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding,
                "ResetDecoderBeforeDecoding");
    check_cfstr("kCMMetadataBaseDataType_RawData", kCMMetadataBaseDataType_RawData,
                "com.apple.metadata.datatype.raw-data");
}

static void test_attachments(void) {
    CMBlockBufferRef bb = NULL;
    OSStatus st = CMBlockBufferCreateWithMemoryBlock(NULL, NULL, 16, NULL, NULL, 0, 16,
                                                     kCMBlockBufferAssureMemoryNowFlag, &bb);

    CFDictionaryRef empty_d =
        CMCopyDictionaryOfAttachments(NULL, bb, kCMAttachmentMode_ShouldPropagate);
    int empty_null = (empty_d == NULL) ? 1 : 0;
    if (empty_d)
        CFRelease(empty_d);

    CMSetAttachment(bb, CFSTR("propKey"), CFSTR("propVal"), kCMAttachmentMode_ShouldPropagate);
    CMSetAttachment(bb, CFSTR("noPropKey"), CFSTR("noPropVal"),
                    kCMAttachmentMode_ShouldNotPropagate);

    CFDictionaryRef dp = CMCopyDictionaryOfAttachments(NULL, bb, kCMAttachmentMode_ShouldPropagate);
    CFDictionaryRef dn =
        CMCopyDictionaryOfAttachments(NULL, bb, kCMAttachmentMode_ShouldNotPropagate);

    long pc = dp ? (long)CFDictionaryGetCount(dp) : -1L;
    long nc = dn ? (long)CFDictionaryGetCount(dn) : -1L;
    int dp_match = 0;
    int dn_match = 0;
    if (dp) {
        CFTypeRef v = CFDictionaryGetValue(dp, CFSTR("propKey"));
        dp_match =
            (v && CFEqual(v, CFSTR("propVal")) && !CFDictionaryContainsKey(dp, CFSTR("noPropKey")))
                ? 1
                : 0;
        CFRelease(dp);
    }
    if (dn) {
        CFTypeRef v = CFDictionaryGetValue(dn, CFSTR("noPropKey"));
        dn_match =
            (v && CFEqual(v, CFSTR("noPropVal")) && !CFDictionaryContainsKey(dn, CFSTR("propKey")))
                ? 1
                : 0;
        CFRelease(dn);
    }

    /* Switch mode of existing key: must move out of ShouldPropagate into ShouldNotPropagate */
    CMSetAttachment(bb, CFSTR("propKey"), CFSTR("movedVal"), kCMAttachmentMode_ShouldNotPropagate);
    CFDictionaryRef dp2 =
        CMCopyDictionaryOfAttachments(NULL, bb, kCMAttachmentMode_ShouldPropagate);
    CFDictionaryRef dn2 =
        CMCopyDictionaryOfAttachments(NULL, bb, kCMAttachmentMode_ShouldNotPropagate);
    int moved_ok = ((dp2 == NULL || CFDictionaryGetCount(dp2) == 0) && dn2 != NULL &&
                    CFDictionaryGetCount(dn2) == 2)
                       ? 1
                       : 0;
    if (dp2)
        CFRelease(dp2);
    if (dn2)
        CFRelease(dn2);

    CFRelease(bb);

    int ok = (st == 0 && empty_null == 1 && pc == 1 && nc == 1 && dp_match == 1 && dn_match == 1 &&
              moved_ok == 1)
                 ? 1
                 : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK attachments_roundtrip: empty_null=%d pc=%ld nc=%ld dp=%d dn=%d moved=%d ok=%d\n",
           empty_null, pc, nc, dp_match, dn_match, moved_ok, ok);
}

static void test_blockbuffer_contiguous(void) {
    uint8_t part1[8] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    uint8_t part2[8] = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27};

    /* Non-contiguous multi-subblock buffer -> contiguous copy */
    CMBlockBufferRef multi = NULL;
    OSStatus st = CMBlockBufferCreateEmpty(NULL, 2, 0, &multi);
    if (st == 0) {
        st = CMBlockBufferAppendMemoryBlock(multi, part1, sizeof(part1), kCFAllocatorNull, NULL, 0,
                                            sizeof(part1), 0);
    }
    if (st == 0) {
        st = CMBlockBufferAppendMemoryBlock(multi, part2, sizeof(part2), kCFAllocatorNull, NULL, 0,
                                            sizeof(part2), 0);
    }

    CMBlockBufferRef contig = NULL;
    OSStatus stc = CMBlockBufferCreateContiguous(NULL, multi, NULL, NULL, 0, 0, 0, &contig);
    size_t len_at = 0;
    size_t total_len = 0;
    char *ptr = NULL;
    OSStatus stp = (stc == 0 && contig)
                       ? CMBlockBufferGetDataPointer(contig, 0, &len_at, &total_len, &ptr)
                       : -1;
    int bytes_ok = (stp == 0 && len_at == 16 && total_len == 16 && ptr != NULL &&
                    memcmp(ptr, part1, 8) == 0 && memcmp(ptr + 8, part2, 8) == 0)
                       ? 1
                       : 0;

    /* Subrange contiguous copy [4, 4+8) */
    CMBlockBufferRef sub = NULL;
    OSStatus sts = CMBlockBufferCreateContiguous(NULL, multi, NULL, NULL, 4, 8, 0, &sub);
    size_t sub_len = 0;
    char *sub_ptr = NULL;
    OSStatus stsp =
        (sts == 0 && sub) ? CMBlockBufferGetDataPointer(sub, 0, &sub_len, NULL, &sub_ptr) : -1;
    uint8_t expected_sub[8] = {0x14, 0x15, 0x16, 0x17, 0x20, 0x21, 0x22, 0x23};
    int sub_ok =
        (stsp == 0 && sub_len == 8 && sub_ptr != NULL && memcmp(sub_ptr, expected_sub, 8) == 0) ? 1
                                                                                                : 0;

    /* Fast-path zero-copy on already contiguous buffer vs AlwaysCopy */
    CMBlockBufferRef fast = NULL;
    CMBlockBufferRef forced = NULL;
    OSStatus stf = CMBlockBufferCreateContiguous(NULL, contig, NULL, NULL, 0, 0, 0, &fast);
    OSStatus stfc = CMBlockBufferCreateContiguous(NULL, contig, NULL, NULL, 0, 0,
                                                  kCMBlockBufferAlwaysCopyDataFlag, &forced);
    char *fast_ptr = NULL;
    char *forced_ptr = NULL;
    if (stf == 0 && fast) {
        (void)CMBlockBufferGetDataPointer(fast, 0, NULL, NULL, &fast_ptr);
    }
    if (stfc == 0 && forced) {
        (void)CMBlockBufferGetDataPointer(forced, 0, NULL, NULL, &forced_ptr);
    }
    int fast_ok = (stf == 0 && fast_ptr != NULL && fast_ptr == ptr) ? 1 : 0;
    int copy_ok =
        (stfc == 0 && forced_ptr != NULL && forced_ptr != ptr && memcmp(forced_ptr, ptr, 16) == 0)
            ? 1
            : 0;

    if (forced)
        CFRelease(forced);
    if (fast)
        CFRelease(fast);
    if (sub)
        CFRelease(sub);
    if (contig)
        CFRelease(contig);
    if (multi)
        CFRelease(multi);

    int ok = (st == 0 && stc == 0 && bytes_ok == 1 && sub_ok == 1 && fast_ok == 1 && copy_ok == 1)
                 ? 1
                 : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK blockbuffer_contiguous: bytes=%d sub=%d fast=%d copy=%d ok=%d\n", bytes_ok,
           sub_ok, fast_ok, copy_ok, ok);
}

static void test_image_sample_buffer(void) {
    CVPixelBufferRef pb = NULL;
    CVReturn cvr = CVPixelBufferCreate(NULL, 16, 16, kCVPixelFormatType_32BGRA, NULL, &pb);
    CMVideoFormatDescriptionRef vfd = NULL;
    OSStatus stf = (cvr == kCVReturnSuccess && pb)
                       ? CMVideoFormatDescriptionCreateForImageBuffer(NULL, pb, &vfd)
                       : -1;

    CMSampleTimingInfo timing;
    timing.duration = CMTimeMake(1, 30);
    timing.presentationTimeStamp = CMTimeMake(10, 30);
    timing.decodeTimeStamp = kCMTimeInvalid;

    CMSampleBufferRef sb = NULL;
    OSStatus sts = (stf == 0 && vfd)
                       ? CMSampleBufferCreateReadyWithImageBuffer(NULL, pb, vfd, &timing, &sb)
                       : -1;

    int ready = (sb && CMSampleBufferDataIsReady(sb)) ? 1 : 0;
    int has_img = (sb && CMSampleBufferGetImageBuffer(sb) == pb) ? 1 : 0;
    CMTime out_dur = sb ? CMSampleBufferGetOutputDuration(sb) : kCMTimeInvalid;
    int dur_ok =
        (CMTIME_IS_VALID(out_dur) && out_dur.value == 1 && out_dur.timescale == 30) ? 1 : 0;

    /* Test CMAttachment on CMSampleBufferRef with kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding */
    if (sb) {
        CMSetAttachment(sb, kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding, kCFBooleanTrue,
                        kCMAttachmentMode_ShouldPropagate);
    }
    CFDictionaryRef att =
        sb ? CMCopyDictionaryOfAttachments(NULL, sb, kCMAttachmentMode_ShouldPropagate) : NULL;
    int att_ok =
        (att && CFDictionaryGetValue(
                    att, kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding) == kCFBooleanTrue)
            ? 1
            : 0;
    if (att)
        CFRelease(att);
    if (sb)
        CFRelease(sb);
    if (vfd)
        CFRelease(vfd);
    if (pb)
        CFRelease(pb);

    int ok = (cvr == kCVReturnSuccess && stf == 0 && sts == 0 && ready == 1 && has_img == 1 &&
              dur_ok == 1 && att_ok == 1)
                 ? 1
                 : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK image_samplebuffer_output_dur: ready=%d img=%d dur=%d att=%d ok=%d\n", ready,
           has_img, dur_ok, att_ok, ok);
}

static void test_audio_buffer_list(void) {
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate = 48000.0;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    asbd.mBytesPerPacket = 4;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = 4;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel = 16;

    CMAudioFormatDescriptionRef afd = NULL;
    OSStatus st_fd = CMAudioFormatDescriptionCreate(NULL, &asbd, 0, NULL, 0, NULL, NULL, &afd);

    uint8_t pcm[64];
    for (size_t i = 0; i < sizeof(pcm); i++)
        pcm[i] = (uint8_t)(0xA0 ^ i);

    CMBlockBufferRef bb = NULL;
    OSStatus st_bb = CMBlockBufferCreateWithMemoryBlock(NULL, pcm, sizeof(pcm), kCFAllocatorNull,
                                                        NULL, 0, sizeof(pcm), 0, &bb);

    CMSampleTimingInfo timing;
    timing.duration = CMTimeMake(1, 48000);
    timing.presentationTimeStamp = CMTimeMake(0, 48000);
    timing.decodeTimeStamp = kCMTimeInvalid;

    CMSampleBufferRef sb = NULL;
    OSStatus st_sb = (st_fd == 0 && st_bb == 0)
                         ? CMSampleBufferCreateReady(NULL, bb, afd, 16, 1, &timing, 0, NULL, &sb)
                         : -1;

    /* 1. Size query (bufferListOut == NULL) */
    size_t needed = 0;
    OSStatus st_q = sb ? CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
                             sb, &needed, NULL, 0, NULL, NULL, 0, NULL)
                       : -1;

    /* 2. Too-small buffer -> kCMSampleBufferError_ArrayTooSmall (-12737) */
    AudioBufferList abl;
    memset(&abl, 0, sizeof(abl));
    CMBlockBufferRef retained_small = NULL;
    OSStatus st_small = sb ? CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
                                 sb, NULL, &abl, 4, NULL, NULL, 0, &retained_small)
                           : -1;
    if (retained_small)
        CFRelease(retained_small);

    /* 3. Full population with retained block buffer */
    CMBlockBufferRef retained = NULL;
    OSStatus st_fill =
        sb ? CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
                 sb, &needed, &abl, sizeof(abl), NULL, NULL,
                 kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment, &retained)
           : -1;

    int data_ok =
        (st_fill == 0 && retained != NULL && abl.mNumberBuffers == 1 &&
         abl.mBuffers[0].mNumberChannels == 2 && abl.mBuffers[0].mDataByteSize == sizeof(pcm) &&
         abl.mBuffers[0].mData != NULL && memcmp(abl.mBuffers[0].mData, pcm, sizeof(pcm)) == 0)
            ? 1
            : 0;

    if (retained)
        CFRelease(retained);
    if (sb)
        CFRelease(sb);
    if (bb)
        CFRelease(bb);
    if (afd)
        CFRelease(afd);

    int ok =
        (st_fd == 0 && st_bb == 0 && st_sb == 0 && st_q == 0 && needed == sizeof(AudioBufferList) &&
         st_small == kCMSampleBufferError_ArrayTooSmall && data_ok == 1)
            ? 1
            : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK audio_buffer_list: q=%d needed=%zu small=%d fill=%d data=%d ok=%d\n", (int)st_q,
           needed, (int)st_small, (int)st_fill, data_ok, ok);
}

static void test_h264_parameter_sets(void) {
    const uint8_t sps[] = {0x67, 0x42, 0x00, 0x0a, 0xf8, 0x41, 0xa2};
    const uint8_t pps[] = {0x68, 0xce, 0x38, 0x80};
    const uint8_t *ptrs[2] = {sps, pps};
    const size_t sizes[2] = {sizeof(sps), sizeof(pps)};

    CMFormatDescriptionRef fd = NULL;
    OSStatus st = CMVideoFormatDescriptionCreateFromH264ParameterSets(NULL, 2, ptrs, sizes, 4, &fd);

    CMVideoDimensions dim =
        fd ? CMVideoFormatDescriptionGetDimensions(fd) : (CMVideoDimensions){0, 0};
    size_t count = 0;
    int nal_len = 0;
    OSStatus st_cnt = fd ? CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fd, 99, NULL, NULL,
                                                                              &count, &nal_len)
                         : -1;

    const uint8_t *p0 = NULL;
    const uint8_t *p1 = NULL;
    size_t s0 = 0;
    size_t s1 = 0;
    OSStatus st0 =
        fd ? CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fd, 0, &p0, &s0, NULL, NULL) : -1;
    OSStatus st1 =
        fd ? CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fd, 1, &p1, &s1, NULL, NULL) : -1;

    const uint8_t *p_oor = NULL;
    size_t s_oor = 0;
    OSStatus st_oor =
        fd ? CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fd, 5, &p_oor, &s_oor, NULL, NULL)
           : 0;

    CFDictionaryRef atoms =
        fd ? (CFDictionaryRef)CMFormatDescriptionGetExtension(
                 fd, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms)
           : NULL;
    int has_avcc = (atoms && CFDictionaryContainsKey(atoms, CFSTR("avcC"))) ? 1 : 0;

    int match0 = (st0 == 0 && s0 == sizeof(sps) && p0 && memcmp(p0, sps, s0) == 0) ? 1 : 0;
    int match1 = (st1 == 0 && s1 == sizeof(pps) && p1 && memcmp(p1, pps, s1) == 0) ? 1 : 0;
    int oor_err = (st_oor != 0) ? 1 : 0;

    if (fd)
        CFRelease(fd);

    int ok = (st == 0 && dim.width == 128 && dim.height == 96 && st_cnt == 0 && count == 2 &&
              nal_len == 4 && match0 == 1 && match1 == 1 && oor_err == 1 && has_avcc == 1)
                 ? 1
                 : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK h264_param_sets: dim=%dx%d cnt=%zu nal=%d m0=%d m1=%d oor=%d avcC=%d ok=%d\n",
           dim.width, dim.height, count, nal_len, match0, match1, oor_err, has_avcc, ok);
}

static void test_hevc_parameter_sets(void) {
    const uint8_t vps[] = {0x40, 0x01, 0x0c, 0x01, 0xff, 0xff, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00,
                           0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x3c, 0x95, 0x98, 0x09};
    const uint8_t sps[] = {0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0x90,
                           0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x3c, 0xa0, 0x0a,
                           0x08, 0x0f, 0x16, 0x59, 0x59, 0xa4, 0x93, 0x2b, 0xc0, 0x40,
                           0x40, 0x00, 0x00, 0xfa, 0x40, 0x00, 0x17, 0x70, 0x02};
    const uint8_t pps[] = {0x44, 0x01, 0xc1, 0x72, 0xb4, 0x62, 0x40};
    const uint8_t *ptrs[3] = {vps, sps, pps};
    const size_t sizes[3] = {sizeof(vps), sizeof(sps), sizeof(pps)};

    CMFormatDescriptionRef fd = NULL;
    OSStatus st =
        CMVideoFormatDescriptionCreateFromHEVCParameterSets(NULL, 3, ptrs, sizes, 4, NULL, &fd);

    CMVideoDimensions dim =
        fd ? CMVideoFormatDescriptionGetDimensions(fd) : (CMVideoDimensions){0, 0};
    size_t count = 0;
    int nal_len = 0;
    OSStatus st_cnt = fd ? CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fd, 99, NULL, NULL,
                                                                              &count, &nal_len)
                         : -1;

    const uint8_t *p0 = NULL;
    const uint8_t *p1 = NULL;
    const uint8_t *p2 = NULL;
    size_t s0 = 0;
    size_t s1 = 0;
    size_t s2 = 0;
    OSStatus st0 =
        fd ? CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fd, 0, &p0, &s0, NULL, NULL) : -1;
    OSStatus st1 =
        fd ? CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fd, 1, &p1, &s1, NULL, NULL) : -1;
    OSStatus st2 =
        fd ? CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fd, 2, &p2, &s2, NULL, NULL) : -1;

    const uint8_t *p_oor = NULL;
    size_t s_oor = 0;
    OSStatus st_oor =
        fd ? CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fd, 7, &p_oor, &s_oor, NULL, NULL)
           : 0;

    CFDictionaryRef atoms =
        fd ? (CFDictionaryRef)CMFormatDescriptionGetExtension(
                 fd, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms)
           : NULL;
    int has_hvcc = (atoms && CFDictionaryContainsKey(atoms, CFSTR("hvcC"))) ? 1 : 0;

    int match0 = (st0 == 0 && s0 == sizeof(vps) && p0 && memcmp(p0, vps, s0) == 0) ? 1 : 0;
    int match1 = (st1 == 0 && s1 == sizeof(sps) && p1 && memcmp(p1, sps, s1) == 0) ? 1 : 0;
    int match2 = (st2 == 0 && s2 == sizeof(pps) && p2 && memcmp(p2, pps, s2) == 0) ? 1 : 0;
    int oor_err = (st_oor != 0) ? 1 : 0;

    if (fd)
        CFRelease(fd);

    int ok =
        (st == 0 && dim.width == 320 && dim.height == 240 && st_cnt == 0 && count == 3 &&
         nal_len == 4 && match0 == 1 && match1 == 1 && match2 == 1 && oor_err == 1 && has_hvcc == 1)
            ? 1
            : 0;
    g_checks++;
    if (!ok)
        g_fails++;
    printf(
        "CHECK hevc_param_sets: dim=%dx%d cnt=%zu nal=%d m0=%d m1=%d m2=%d oor=%d hvcC=%d ok=%d\n",
        dim.width, dim.height, count, nal_len, match0, match1, match2, oor_err, has_hvcc, ok);
}

int main(void) {
    test_constants();
    test_attachments();
    test_blockbuffer_contiguous();
    test_image_sample_buffer();
    test_audio_buffer_list();
    test_h264_parameter_sets();
    test_hevc_parameter_sets();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-COREMEDIA-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
