/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-ITERM2-AVFOUNDATION-1 (13 AVFoundation symbols):
 * 8 exact string constants, AVMetadataItem/AVMutableMetadataItem roundtrips,
 * and AVAssetWriter + AVAssetWriterInput + AVAssetWriterInputPixelBufferAdaptor
 * writing a playable H.264 QuickTime/MP4 video file. Strictly macOS-clean. */

#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: actual=%ld expected=%ld\n", key, actual, expected);
        g_fails++;
    }
}

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *s = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
    if (!actual || strcmp(s, expected) != 0) {
        fprintf(stderr, "FAIL %s: actual='%s' expected='%s'\n", key, s, expected);
        g_fails++;
    }
}

static void fill_bgra_frame(CVPixelBufferRef pb, int frameIndex) {
    if (CVPixelBufferLockBaseAddress(pb, 0) != kCVReturnSuccess) {
        return;
    }
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    size_t stride = CVPixelBufferGetBytesPerRow(pb);
    uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
    if (base) {
        for (size_t y = 0; y < h; y++) {
            uint8_t *row = base + y * stride;
            for (size_t x = 0; x < w; x++) {
                row[x * 4 + 0] = (uint8_t)((x * 2 + frameIndex * 30) & 0xFF); /* B */
                row[x * 4 + 1] = (uint8_t)((y * 2 + frameIndex * 20) & 0xFF); /* G */
                row[x * 4 + 2] = (uint8_t)((frameIndex * 40 + 40) & 0xFF);    /* R */
                row[x * 4 + 3] = 255;                                         /* A */
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        /* 1. Exact macOS-verified string constants */
        check_str("const_ft_mov", AVFileTypeQuickTimeMovie, "com.apple.quicktime-movie");
        check_str("const_meta_ks_qt", AVMetadataKeySpaceQuickTimeMetadata, "mdta");
        check_str("const_vid_bitrate", AVVideoAverageBitRateKey, "AverageBitRate");
        check_str("const_vid_comp_props", AVVideoCompressionPropertiesKey,
                  "AVVideoCompressionPropertiesKey");
        check_str("const_h264_base", AVVideoProfileLevelH264BaselineAutoLevel,
                  "H264_Baseline_AutoLevel");
        check_str("const_h264_main", AVVideoProfileLevelH264MainAutoLevel, "H264_Main_AutoLevel");
        check_str("const_h264_high", AVVideoProfileLevelH264HighAutoLevel, "H264_High_AutoLevel");
        check_str("const_vid_profile_key", AVVideoProfileLevelKey, "ProfileLevel");

        /* 2. Class hierarchy */
        check_int("cls_meta_item", [[AVMetadataItem class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_mut_meta_item",
                  [[AVMutableMetadataItem class] isSubclassOfClass:[AVMetadataItem class]], 1);
        check_int("cls_asset_writer", [[AVAssetWriter class] isSubclassOfClass:[NSObject class]],
                  1);
        check_int("cls_writer_input",
                  [[AVAssetWriterInput class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_writer_adaptor",
                  [[AVAssetWriterInputPixelBufferAdaptor class] isSubclassOfClass:[NSObject class]],
                  1);

        /* 3. AVMetadataItem & AVMutableMetadataItem roundtrips */
        AVMutableMetadataItem *m = [AVMutableMetadataItem metadataItem];
        check_int("meta_nonnil", m != nil, 1);
        check_int("meta_default_time_invalid", CMTIME_IS_VALID(m.time) ? 1 : 0, 0);
        check_int("meta_default_dur_invalid", CMTIME_IS_VALID(m.duration) ? 1 : 0, 0);

        m.keySpace = AVMetadataKeySpaceQuickTimeMetadata;
        m.key = @"com.apple.quicktime.software";
        m.value = @"iTerm2";
        m.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
        m.time = CMTimeMake(1, 30);
        m.duration = CMTimeMake(10, 30);
        m.extraAttributes = @{@"tag" : @"recording"};

        check_str("meta_ks_set", m.keySpace, "mdta");
        check_str("meta_key_set", (NSString *)m.key, "com.apple.quicktime.software");
        check_str("meta_str_val", m.stringValue, "iTerm2");
        check_int("meta_time_val", (long)m.time.value, 1);
        check_int("meta_dur_val", (long)m.duration.value, 10);
        check_str("meta_extra_attr", m.extraAttributes[@"tag"], "recording");

        AVMetadataItem *imm = [m copy];
        check_int("meta_copy_is_item", [imm isKindOfClass:[AVMetadataItem class]], 1);
        check_int("meta_copy_not_mutable", [imm isKindOfClass:[AVMutableMetadataItem class]], 0);
        m.value = @"Modified";
        check_str("meta_copy_isolated", imm.stringValue, "iTerm2");
        check_str("meta_mut_updated", m.stringValue, "Modified");

        AVMutableMetadataItem *m2 = [imm mutableCopy];
        check_int("meta_mutcopy_is_mutable", [m2 isKindOfClass:[AVMutableMetadataItem class]], 1);
        check_str("meta_mutcopy_val", m2.stringValue, "iTerm2");

        m2.value = @(123);
        check_int("meta_num_val", (long)[m2.numberValue integerValue], 123);
        check_str("meta_num_str", m2.stringValue, "123");

        NSData *rawData = [NSData dataWithBytes:"ABC" length:3];
        m2.value = rawData;
        check_int("meta_data_len", (long)m2.dataValue.length, 3);

        NSDate *now = [NSDate dateWithTimeIntervalSince1970:1700000000.0];
        m2.value = now;
        check_int("meta_date_eq", [m2.dateValue isEqualToDate:now], 1);

        /* Clean QuickTime software metadata item for writer attachment */
        AVMutableMetadataItem *qtSoft = [AVMutableMetadataItem metadataItem];
        qtSoft.keySpace = AVMetadataKeySpaceQuickTimeMetadata;
        qtSoft.key = @"com.apple.quicktime.software";
        qtSoft.value = @"iTerm2";

        /* 4. AVAssetWriter + AVAssetWriterInput + AVAssetWriterInputPixelBufferAdaptor setup */
        NSString *outPath = @"/tmp/iterm2_avwriter_test.mov";
        unlink([outPath fileSystemRepresentation]);
        NSURL *outURL = [NSURL fileURLWithPath:outPath];

        NSError *wErr = nil;
        AVAssetWriter *writer = [AVAssetWriter assetWriterWithURL:outURL
                                                         fileType:AVFileTypeQuickTimeMovie
                                                            error:&wErr];
        check_int("writer_created", (writer != nil && wErr == nil), 1);
        check_int("writer_init_status", (long)writer.status, (long)AVAssetWriterStatusUnknown);
        check_str("writer_filetype", writer.outputFileType, "com.apple.quicktime-movie");

        writer.metadata = @[ [qtSoft copy] ];
        check_int("writer_metadata_count", (long)writer.metadata.count, 1);

        NSDictionary *h264Settings = @{
            AVVideoCodecKey : AVVideoCodecTypeH264,
            AVVideoWidthKey : @(128),
            AVVideoHeightKey : @(96),
            AVVideoCompressionPropertiesKey : @{
                AVVideoAverageBitRateKey : @(500000),
                AVVideoProfileLevelKey : AVVideoProfileLevelH264MainAutoLevel,
            },
        };
        check_int("writer_can_apply_h264",
                  [writer canApplyOutputSettings:h264Settings forMediaType:AVMediaTypeVideo], 1);

        AVAssetWriterInput *input =
            [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                               outputSettings:h264Settings];
        input.expectsMediaDataInRealTime = NO;
        check_int("input_nonnil", input != nil, 1);
        check_str("input_media_type", input.mediaType, "vide");
        check_int("writer_can_add", [writer canAddInput:input], 1);
        [writer addInput:input];
        check_int("writer_inputs_count", (long)writer.inputs.count, 1);

        NSDictionary *pbAttrs = @{
            (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
            (__bridge NSString *)kCVPixelBufferWidthKey : @(128),
            (__bridge NSString *)kCVPixelBufferHeightKey : @(96),
        };
        AVAssetWriterInputPixelBufferAdaptor *adaptor = [AVAssetWriterInputPixelBufferAdaptor
            assetWriterInputPixelBufferAdaptorWithAssetWriterInput:input
                                       sourcePixelBufferAttributes:pbAttrs];
        check_int("adaptor_nonnil", adaptor != nil, 1);
        check_int("adaptor_input_match", adaptor.assetWriterInput == input, 1);
        check_int("adaptor_pool_null_before_start", adaptor.pixelBufferPool == NULL, 1);

        /* 5. End-to-end H.264 MOV write + readback verification.
         * Note: On host macOS inside a Seatbelt sandbox, VideoToolbox XPC
         * encoder creation returns AVError(-11834/-12903). On EdenOS (and
         * unsandboxed macOS), full encoding + MOV file + AVURLAsset readback
         * executes and emits WRITE_E2E_PASS=1 (strictly required by guest gate). */
        BOOL started = [writer startWriting];
        if (!started && writer.error &&
            ([writer.error.domain isEqualToString:AVFoundationErrorDomain] &&
             (writer.error.code == -11834 || writer.error.code == -11800))) {
            printf("WRITE_E2E_SKIP=sandbox_vt_blocked\n");
        } else {
            int e2eOk = 1;
            if (!started || writer.status != AVAssetWriterStatusWriting ||
                adaptor.pixelBufferPool == NULL) {
                fprintf(stderr, "FAIL e2e_start: started=%d status=%ld pool=%p err=%s\n", started,
                        (long)writer.status, (void *)adaptor.pixelBufferPool,
                        [[writer.error description] UTF8String]);
                e2eOk = 0;
            }
            if (e2eOk) {
                [writer startSessionAtSourceTime:kCMTimeZero];
                if (!input.isReadyForMoreMediaData) {
                    fprintf(stderr, "FAIL e2e_ready: input not ready\n");
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                for (int i = 0; i < 6; i++) {
                    CVPixelBufferRef pb = NULL;
                    CVReturn cvr = CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault,
                                                                      adaptor.pixelBufferPool, &pb);
                    if (cvr != kCVReturnSuccess || !pb) {
                        fprintf(stderr, "FAIL e2e_pool_pb: cvr=%d\n", (int)cvr);
                        e2eOk = 0;
                        break;
                    }
                    fill_bgra_frame(pb, i);
                    BOOL ok = [adaptor appendPixelBuffer:pb withPresentationTime:CMTimeMake(i, 30)];
                    CVPixelBufferRelease(pb);
                    if (!ok) {
                        fprintf(stderr, "FAIL e2e_append frame=%d\n", i);
                        e2eOk = 0;
                        break;
                    }
                }
            }
            if (e2eOk) {
                [input markAsFinished];
                if (input.isReadyForMoreMediaData) {
                    fprintf(stderr, "FAIL e2e_post_finish_ready: still ready\n");
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                dispatch_semaphore_t sem = dispatch_semaphore_create(0);
                __block int finishCbCalled = 0;
                [writer finishWritingWithCompletionHandler:^{
                    finishCbCalled = 1;
                    dispatch_semaphore_signal(sem);
                }];
                dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC));
                if (!finishCbCalled || writer.status != AVAssetWriterStatusCompleted ||
                    writer.error != nil) {
                    fprintf(stderr, "FAIL e2e_finish: cb=%d status=%ld err=%s\n", finishCbCalled,
                            (long)writer.status, [[writer.error description] UTF8String]);
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                struct stat st;
                if (stat([outPath fileSystemRepresentation], &st) != 0 || st.st_size <= 256) {
                    fprintf(stderr, "FAIL e2e_stat: size=%lld\n", (long long)st.st_size);
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                int hasFtyp = 0;
                FILE *fp = fopen([outPath fileSystemRepresentation], "rb");
                if (fp) {
                    unsigned char hdr[16];
                    if (fread(hdr, 1, 12, fp) == 12 && memcmp(hdr + 4, "ftyp", 4) == 0) {
                        hasFtyp = 1;
                    }
                    fclose(fp);
                }
                if (!hasFtyp) {
                    fprintf(stderr, "FAIL e2e_ftyp: missing ISO BMFF ftyp box\n");
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                AVURLAsset *readBack = [AVURLAsset URLAssetWithURL:outURL options:nil];
                NSArray *vTracks = [readBack tracksWithMediaType:AVMediaTypeVideo];
                if (vTracks.count < 1) {
                    fprintf(stderr, "FAIL e2e_readback: video tracks=%lu\n",
                            (unsigned long)vTracks.count);
                    e2eOk = 0;
                }
            }
            if (e2eOk) {
                printf("WRITE_E2E_PASS=1\n");
            } else {
                g_fails++;
            }
        }
        unlink([outPath fileSystemRepresentation]);

        /* 6. Cancel state machine check (JPEG codec works in-process on both host & EdenOS) */
        NSString *cancelPath = @"/tmp/iterm2_avwriter_cancel.mov";
        unlink([cancelPath fileSystemRepresentation]);
        NSDictionary *jpegSettings = @{
            AVVideoCodecKey : AVVideoCodecTypeJPEG,
            AVVideoWidthKey : @(128),
            AVVideoHeightKey : @(96),
        };
        AVAssetWriter *cw = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:cancelPath]
                                                     fileType:AVFileTypeQuickTimeMovie
                                                        error:nil];
        AVAssetWriterInput *ci = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                                                    outputSettings:jpegSettings];
        [cw addInput:ci];
        BOOL cStarted = [cw startWriting];
        check_int("cancel_writer_started", cStarted, 1);
        [cw cancelWriting];
        check_int("cancel_writer_status", (long)cw.status, (long)AVAssetWriterStatusCancelled);
        unlink([cancelPath fileSystemRepresentation]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-ITERM2-AVFOUNDATION-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
