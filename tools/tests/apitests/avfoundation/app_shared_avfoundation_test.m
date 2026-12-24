/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-SHARED-AVFOUNDATION-1
 * (firefox, vscodium, iterm2, coteditor):
 *   - AVFoundation exported string constants
 *   - AVCaptureDevice, AVCaptureDeviceDiscoverySession, AVCaptureDeviceInput,
 *     AVCaptureSession, AVCaptureVideoDataOutput, AVCapturePhotoOutput,
 *     AVCapturePhotoSettings
 *   - AVSampleBufferDisplayLayer, AVSampleBufferAudioRenderer,
 *     AVSampleBufferRenderSynchronizer
 *   - AVMetadataItem, AVMutableMetadataItem
 *   - AVURLAsset, AVAssetTrack, AVAssetWriter, AVAssetWriterInput,
 *     AVAssetReader, AVAssetReaderTrackOutput, AVPlayer, AVPlayerItem
 * Strictly macOS-clean; emits CHECK <key>: <val> lines for host-vs-EdenOS diff. */

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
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

static void check_str_eq(const char *key, NSString *actual, const char *expected) {
    const char *s = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
    if (!expected) {
        if (actual != nil) {
            fprintf(stderr, "FAIL %s: actual='%s' expected=(null)\n", key, s);
            g_fails++;
        }
    } else if (!actual || strcmp(s, expected) != 0) {
        fprintf(stderr, "FAIL %s: actual='%s' expected='%s'\n", key, s, expected);
        g_fails++;
    }
}

static void check_str_val(const char *key, NSString *actual) {
    const char *s = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
}

static void check_int_val(const char *key, long actual) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
}

@interface DummyVideoDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@end

@implementation DummyVideoDelegate
@end

static CMSampleBufferRef make_bgra_sample_buffer(int w, int h, CMTime pts) {
    CVPixelBufferRef pb = NULL;
    if (CVPixelBufferCreate(kCFAllocatorDefault, (size_t)w, (size_t)h, kCVPixelFormatType_32BGRA,
                            NULL, &pb) != kCVReturnSuccess ||
        !pb) {
        return NULL;
    }
    CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
    size_t bpr = CVPixelBufferGetBytesPerRow(pb);
    if (base) {
        for (int y = 0; y < h; y++) {
            memset(base + (size_t)y * bpr, 0x7F, (size_t)w * 4);
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);

    CMVideoFormatDescriptionRef vfd = NULL;
    if (CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &vfd) != noErr ||
        !vfd) {
        CVPixelBufferRelease(pb);
        return NULL;
    }
    CMSampleTimingInfo timing = {CMTimeMake(1, 30), pts, kCMTimeInvalid};
    CMSampleBufferRef sbuf = NULL;
    CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault, pb, true, NULL, NULL, vfd, &timing,
                                       &sbuf);
    CFRelease(vfd);
    CVPixelBufferRelease(pb);
    return sbuf;
}

static void test_constants(void) {
    check_str_val("const.error_domain", AVFoundationErrorDomain);

    check_str_val("const.media.video", AVMediaTypeVideo);
    check_str_val("const.media.audio", AVMediaTypeAudio);
    check_str_val("const.media.text", AVMediaTypeText);
    check_str_val("const.media.closed_caption", AVMediaTypeClosedCaption);
    check_str_val("const.media.subtitle", AVMediaTypeSubtitle);
    check_str_val("const.media.timecode", AVMediaTypeTimecode);
    check_str_val("const.media.metadata", AVMediaTypeMetadata);
    check_str_val("const.media.muxed", AVMediaTypeMuxed);

    check_str_val("const.dev.wide_camera", AVCaptureDeviceTypeBuiltInWideAngleCamera);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    check_str_val("const.dev.builtin_mic", AVCaptureDeviceTypeBuiltInMicrophone);
    check_str_val("const.dev.external_unknown", AVCaptureDeviceTypeExternalUnknown);
#pragma clang diagnostic pop
    check_str_val("const.dev.external", AVCaptureDeviceTypeExternal);
    check_str_val("const.notif.dev_connected", AVCaptureDeviceWasConnectedNotification);
    check_str_val("const.notif.dev_disconnected", AVCaptureDeviceWasDisconnectedNotification);

    check_str_val("const.preset.photo", AVCaptureSessionPresetPhoto);
    check_str_val("const.preset.high", AVCaptureSessionPresetHigh);
    check_str_val("const.preset.medium", AVCaptureSessionPresetMedium);
    check_str_val("const.preset.low", AVCaptureSessionPresetLow);
    check_str_val("const.preset.352x288", AVCaptureSessionPreset352x288);
    check_str_val("const.preset.640x480", AVCaptureSessionPreset640x480);
    check_str_val("const.preset.1280x720", AVCaptureSessionPreset1280x720);
    check_str_val("const.preset.1920x1080", AVCaptureSessionPreset1920x1080);
    check_str_val("const.preset.3840x2160", AVCaptureSessionPreset3840x2160);
    check_str_val("const.preset.iframe960x540", AVCaptureSessionPresetiFrame960x540);
    check_str_val("const.preset.iframe1280x720", AVCaptureSessionPresetiFrame1280x720);

    check_str_val("const.notif.sess_runtime_err", AVCaptureSessionRuntimeErrorNotification);
    check_str_val("const.sess.error_key", AVCaptureSessionErrorKey);
    check_str_val("const.notif.sess_did_start", AVCaptureSessionDidStartRunningNotification);
    check_str_val("const.notif.sess_did_stop", AVCaptureSessionDidStopRunningNotification);

    check_str_val("const.gravity.resize", AVLayerVideoGravityResize);
    check_str_val("const.gravity.resize_aspect", AVLayerVideoGravityResizeAspect);
    check_str_val("const.gravity.resize_aspect_fill", AVLayerVideoGravityResizeAspectFill);

    check_str_val("const.video.codec_key", AVVideoCodecKey);
    check_str_val("const.video.codec_jpeg", AVVideoCodecTypeJPEG);
    check_str_val("const.video.codec_h264", AVVideoCodecTypeH264);
    check_str_val("const.video.codec_hevc", AVVideoCodecTypeHEVC);
    check_str_val("const.video.width_key", AVVideoWidthKey);
    check_str_val("const.video.height_key", AVVideoHeightKey);
    check_str_val("const.video.scaling_key", AVVideoScalingModeKey);
    check_str_val("const.video.scaling_fit", AVVideoScalingModeFit);
    check_str_val("const.video.scaling_resize", AVVideoScalingModeResize);
    check_str_val("const.video.scaling_aspect", AVVideoScalingModeResizeAspect);
    check_str_val("const.video.scaling_aspect_fill", AVVideoScalingModeResizeAspectFill);
    check_str_val("const.video.comp_props_key", AVVideoCompressionPropertiesKey);
    check_str_val("const.video.avg_bitrate_key", AVVideoAverageBitRateKey);
    check_str_val("const.video.profile_level_key", AVVideoProfileLevelKey);
    check_str_val("const.video.h264_baseline", AVVideoProfileLevelH264BaselineAutoLevel);
    check_str_val("const.video.h264_main", AVVideoProfileLevelH264MainAutoLevel);
    check_str_val("const.video.h264_high", AVVideoProfileLevelH264HighAutoLevel);

    check_str_val("const.filetype.mov", AVFileTypeQuickTimeMovie);
    check_str_val("const.filetype.mp4", AVFileTypeMPEG4);

    check_str_val("const.meta.ks_common", AVMetadataKeySpaceCommon);
    check_str_val("const.meta.ks_qt", AVMetadataKeySpaceQuickTimeMetadata);
    check_str_val("const.meta.ck_title", AVMetadataCommonKeyTitle);
    check_str_val("const.meta.ck_creator", AVMetadataCommonKeyCreator);
    check_str_val("const.meta.ck_cdate", AVMetadataCommonKeyCreationDate);
    check_str_val("const.meta.ck_software", AVMetadataCommonKeySoftware);
}

static void test_capture_and_photo(void) {
    id nilObj = nil;

    /* AVCaptureDevice lookup edge cases */
    check_int("cap.dev_nil_uid", [AVCaptureDevice deviceWithUniqueID:nilObj] == nil, 1);
    check_int("cap.dev_unknown_uid",
              [AVCaptureDevice deviceWithUniqueID:@"eden-nonexistent-device-id-999"] == nil, 1);

    /* AVCaptureDeviceDiscoverySession */
    AVCaptureDeviceDiscoverySession *dsVid = [AVCaptureDeviceDiscoverySession
        discoverySessionWithDeviceTypes:@[
            AVCaptureDeviceTypeBuiltInWideAngleCamera,
            AVCaptureDeviceTypeExternal,
        ]
                              mediaType:AVMediaTypeVideo
                               position:AVCaptureDevicePositionUnspecified];
    check_int("cap.ds_vid_nonnil", dsVid != nil, 1);
    check_int("cap.ds_vid_devices_array", [dsVid.devices isKindOfClass:[NSArray class]], 1);

    AVCaptureDeviceDiscoverySession *dsEmpty = [AVCaptureDeviceDiscoverySession
        discoverySessionWithDeviceTypes:@[]
                              mediaType:AVMediaTypeVideo
                               position:AVCaptureDevicePositionUnspecified];
    check_int("cap.ds_empty_types_count", (long)dsEmpty.devices.count, 0);

    /* AVCaptureDeviceInput with nil device */
    NSError *inpErr = nil;
    int inpThrew = 0;
    AVCaptureDeviceInput *nilInp = nil;
    @try {
        nilInp = [AVCaptureDeviceInput deviceInputWithDevice:nilObj error:&inpErr];
    } @catch (NSException *e) {
        (void)e;
        inpThrew = 1;
    }
    check_int_val("cap.nil_input_is_nil", nilInp == nil ? 1 : 0);
    check_int_val("cap.nil_input_threw", inpThrew);
    check_int_val("cap.nil_input_has_err", inpErr != nil ? 1 : 0);

    /* AVCaptureSession */
    AVCaptureSession *sess = [[AVCaptureSession alloc] init];
    check_str_eq("cap.sess_default_preset", sess.sessionPreset, "AVCaptureSessionPresetHigh");
    check_int("cap.sess_can_preset_720", [sess canSetSessionPreset:AVCaptureSessionPreset1280x720],
              1);
    check_int("cap.sess_can_preset_photo", [sess canSetSessionPreset:AVCaptureSessionPresetPhoto],
              1);
    check_int("cap.sess_can_preset_bogus",
              [sess canSetSessionPreset:@"AVCaptureSessionPresetBogus999"], 0);
    sess.sessionPreset = AVCaptureSessionPreset640x480;
    check_str_eq("cap.sess_preset_updated", sess.sessionPreset, "AVCaptureSessionPreset640x480");

    int badPresetThrew = 0;
    @try {
        sess.sessionPreset = @"AVCaptureSessionPresetBogus999";
    } @catch (NSException *e) {
        badPresetThrew = [e.name isEqualToString:NSInvalidArgumentException] ? 1 : 0;
    }
    check_int("cap.sess_bad_preset_throws", badPresetThrew, 1);

    check_int("cap.sess_initial_running", sess.isRunning, 0);
    check_int("cap.sess_initial_inputs", (long)sess.inputs.count, 0);
    check_int("cap.sess_initial_outputs", (long)sess.outputs.count, 0);
    check_int("cap.sess_can_add_nil_in", [sess canAddInput:nilObj], 0);
    check_int("cap.sess_can_add_nil_out", [sess canAddOutput:nilObj], 0);

    /* AVCaptureVideoDataOutput */
    AVCaptureVideoDataOutput *vout = [[AVCaptureVideoDataOutput alloc] init];
    check_int("cap.vout_discards_default", vout.alwaysDiscardsLateVideoFrames, 1);
    vout.alwaysDiscardsLateVideoFrames = NO;
    check_int("cap.vout_discards_false", vout.alwaysDiscardsLateVideoFrames, 0);
    NSArray *vfmts = vout.availableVideoCVPixelFormatTypes;
    check_int("cap.vout_has_bgra", [vfmts containsObject:@(kCVPixelFormatType_32BGRA)], 1);
    check_int("cap.vout_has_nv12",
              [vfmts containsObject:@(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)], 1);

    DummyVideoDelegate *vdel = [[DummyVideoDelegate alloc] init];
    dispatch_queue_t vq = dispatch_queue_create("org.edenos.avf.vout", DISPATCH_QUEUE_SERIAL);
    [vout setSampleBufferDelegate:vdel queue:vq];
    check_int("cap.vout_del_set", vout.sampleBufferDelegate == vdel, 1);
    check_int("cap.vout_queue_set", vout.sampleBufferCallbackQueue == vq, 1);
    [vout setSampleBufferDelegate:nil queue:nil];
    check_int("cap.vout_del_cleared", vout.sampleBufferDelegate == nil, 1);
    check_int("cap.vout_queue_cleared", vout.sampleBufferCallbackQueue == nil, 1);

    [sess beginConfiguration];
    check_int("cap.sess_can_add_vout", [sess canAddOutput:vout], 1);
    [sess addOutput:vout];
    check_int("cap.sess_dup_vout_no", [sess canAddOutput:vout], 0);
    check_int("cap.sess_outputs_1", (long)sess.outputs.count, 1);
    [sess commitConfiguration];

    /* AVCapturePhotoSettings & AVCapturePhotoOutput */
    AVCapturePhotoSettings *ps1 = [AVCapturePhotoSettings photoSettings];
    AVCapturePhotoSettings *ps2 =
        [AVCapturePhotoSettings photoSettingsWithFormat:@{AVVideoCodecKey : AVVideoCodecTypeJPEG}];
    AVCapturePhotoSettings *ps3 = [AVCapturePhotoSettings photoSettingsFromPhotoSettings:ps2];
    AVCapturePhotoSettings *psCopy = [ps2 copy];
    check_int("cap.ps_ids_monotonic",
              (ps1.uniqueID > 0 && ps2.uniqueID > ps1.uniqueID && ps3.uniqueID > ps2.uniqueID), 1);
    check_int_val("cap.ps_copy_same_id", psCopy.uniqueID == ps2.uniqueID ? 1 : 0);
    check_str_eq("cap.ps_default_codec", ps1.format[AVVideoCodecKey], "jpeg");
    check_int("cap.ps_default_flash", (long)ps1.flashMode, (long)AVCaptureFlashModeOff);

    AVCapturePhotoOutput *pout = [[AVCapturePhotoOutput alloc] init];
    check_int("cap.pout_codecs_array",
              [pout.availablePhotoCodecTypes isKindOfClass:[NSArray class]], 1);
    check_int("cap.pout_pixfmt_bgra",
              [pout.availablePhotoPixelFormatTypes containsObject:@(kCVPixelFormatType_32BGRA)], 1);
    check_int("cap.pout_flash_modes_array",
              [pout.supportedFlashModes isKindOfClass:[NSArray class]], 1);
    check_int("cap.pout_can_add", [sess canAddOutput:pout], 1);
    [sess addOutput:pout];
    check_int("cap.sess_outputs_2", (long)sess.outputs.count, 2);
    [sess removeOutput:pout];
    [sess removeOutput:vout];
    check_int("cap.sess_outputs_0", (long)sess.outputs.count, 0);
}

static void test_sample_buffer_rendering(void) {
    /* AVSampleBufferDisplayLayer */
    AVSampleBufferDisplayLayer *dl = [[AVSampleBufferDisplayLayer alloc] init];
    check_int("sb.dl_is_calayer", [dl isKindOfClass:[CALayer class]], 1);
    check_int("sb.dl_conforms_proto",
              [dl conformsToProtocol:@protocol(AVQueuedSampleBufferRendering)], 1);
    check_str_eq("sb.dl_default_gravity", dl.videoGravity, "AVLayerVideoGravityResizeAspect");
    dl.videoGravity = AVLayerVideoGravityResize;
    check_str_eq("sb.dl_gravity_resize", dl.videoGravity, "AVLayerVideoGravityResize");
    dl.videoGravity = AVLayerVideoGravityResizeAspectFill;
    check_str_eq("sb.dl_gravity_fill", dl.videoGravity, "AVLayerVideoGravityResizeAspectFill");

    check_int("sb.dl_initial_status", (long)dl.status,
              (long)AVQueuedSampleBufferRenderingStatusUnknown);
    check_int("sb.dl_initial_err_nil", dl.error == nil, 1);
    check_int("sb.dl_initial_ready", dl.isReadyForMoreMediaData, 1);
    check_int("sb.dl_initial_req_flush", dl.requiresFlushToResumeDecoding, 0);
    check_int("sb.dl_initial_sufficient", dl.hasSufficientMediaDataForReliablePlaybackStart, 0);
    check_int("sb.dl_initial_prevents_cap", dl.preventsCapture, 0);
    dl.preventsCapture = YES;
    check_int("sb.dl_prevents_cap_yes", dl.preventsCapture, 1);
    check_int("sb.dl_timebase_nonnull", dl.timebase != NULL, 1);
    check_int("sb.dl_ctrl_tb_null", dl.controlTimebase == NULL, 1);

    CMTimebaseRef customTB = NULL;
    OSStatus tbErr =
        CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &customTB);
    check_int("sb.custom_tb_ok", (tbErr == noErr && customTB != NULL), 1);
    dl.controlTimebase = customTB;
    check_int("sb.dl_ctrl_tb_set", dl.controlTimebase == customTB, 1);
    check_int_val("sb.dl_tb_distinct_from_ctrl", dl.timebase != customTB ? 1 : 0);
    dl.controlTimebase = NULL;
    check_int("sb.dl_ctrl_tb_cleared", dl.controlTimebase == NULL, 1);
    if (customTB) {
        CFRelease(customTB);
    }

    /* requestMediaDataWhenReadyOnQueue:usingBlock: */
    dispatch_queue_t rq = dispatch_queue_create("org.edenos.avf.sbdl", DISPATCH_QUEUE_SERIAL);
    dispatch_semaphore_t reqSem = dispatch_semaphore_create(0);
    __block int dlReqCalled = 0;
    [dl requestMediaDataWhenReadyOnQueue:rq
                              usingBlock:^{
                                  dlReqCalled = 1;
                                  [dl stopRequestingMediaData];
                                  dispatch_semaphore_signal(reqSem);
                              }];
    dispatch_semaphore_wait(reqSem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    check_int("sb.dl_req_called", dlReqCalled, 1);

    CMSampleBufferRef sbuf = make_bgra_sample_buffer(32, 32, CMTimeMake(0, 30));
    check_int("sb.sbuf_created", sbuf != NULL, 1);
    if (sbuf) {
        [dl enqueueSampleBuffer:sbuf];
        CFRelease(sbuf);
    }
    check_int("sb.dl_not_failed", dl.status != AVQueuedSampleBufferRenderingStatusFailed, 1);
    [dl flush];
    [dl flushAndRemoveImage];
    check_int("sb.dl_not_failed_after_flush",
              dl.status != AVQueuedSampleBufferRenderingStatusFailed, 1);

    /* AVSampleBufferAudioRenderer class/protocol contract */
    check_int(
        "sb.ar_cls_conforms_proto",
        [AVSampleBufferAudioRenderer conformsToProtocol:@protocol(AVQueuedSampleBufferRendering)],
        1);
    check_int(
        "sb.ar_resp_enqueue",
        [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(enqueueSampleBuffer:)],
        1);
    check_int("sb.ar_resp_flush",
              [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(flush)], 1);
    check_int("sb.ar_resp_flush_from",
              [AVSampleBufferAudioRenderer
                  instancesRespondToSelector:@selector(flushFromSourceTime:completionHandler:)],
              1);
    check_int("sb.ar_resp_volume",
              [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(volume)], 1);
    check_int("sb.ar_resp_muted",
              [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(isMuted)], 1);

    AVSampleBufferAudioRenderer *ar = [[AVSampleBufferAudioRenderer alloc] init];
    if (ar) {
        if (ar.status != AVQueuedSampleBufferRenderingStatusUnknown || ar.error != nil ||
            !ar.isReadyForMoreMediaData || ar.timebase == NULL ||
            fabsf(ar.volume - 1.0f) >= 0.01f || ar.isMuted || ar.audioOutputDeviceUniqueID != nil) {
            fprintf(stderr, "FAIL sb.ar_defaults\n");
            g_fails++;
        }
        ar.volume = 0.25f;
        ar.muted = YES;
        if (fabsf(ar.volume - 0.25f) >= 0.01f || !ar.isMuted) {
            fprintf(stderr, "FAIL sb.ar_props\n");
            g_fails++;
        }
    }

    /* AVSampleBufferRenderSynchronizer */
    AVSampleBufferRenderSynchronizer *sync = [[AVSampleBufferRenderSynchronizer alloc] init];
    check_int("sb.sync_nonnil", sync != nil, 1);
    check_int("sb.sync_tb_nonnull", sync.timebase != NULL, 1);
    check_int("sb.sync_default_rate_0", (sync.rate == 0.0f), 1);
    check_int("sb.sync_default_delays", sync.delaysRateChangeUntilHasSufficientMediaData, 1);
    sync.delaysRateChangeUntilHasSufficientMediaData = NO;
    check_int("sb.sync_delays_false", sync.delaysRateChangeUntilHasSufficientMediaData, 0);
    check_int("sb.sync_initial_renderers", (long)sync.renderers.count, 0);

    [sync addRenderer:dl];
    check_int("sb.sync_renderers_1", (long)sync.renderers.count, 1);
    check_int_val("sb.sync_dl_tb_distinct", dl.timebase != sync.timebase ? 1 : 0);

    [sync setRate:0.0f time:CMTimeMake(5, 1)];
    double syncCur = CMTimeGetSeconds([sync currentTime]);
    check_int("sb.sync_cur_time_5s", (syncCur >= 4.9 && syncCur <= 5.1), 1);

    /* Periodic & boundary time observers */
    id pTok = [sync addPeriodicTimeObserverForInterval:CMTimeMake(1, 2)
                                                 queue:rq
                                            usingBlock:^(CMTime t) {
                                                (void)t;
                                            }];
    check_int("sb.sync_periodic_tok", pTok != nil, 1);
    [sync removeTimeObserver:pTok];

    id bTok = [sync addBoundaryTimeObserverForTimes:@[ [NSValue valueWithCMTime:CMTimeMake(1, 1)] ]
                                              queue:rq
                                         usingBlock:^{
                                         }];
    check_int("sb.sync_boundary_tok", bTok != nil, 1);
    [sync removeTimeObserver:bTok];

    if (ar) {
        [sync addRenderer:ar];
        dispatch_semaphore_t fSem = dispatch_semaphore_create(0);
        __block int fCalled = 0;
        [ar flushFromSourceTime:CMTimeMake(10, 1)
              completionHandler:^(BOOL ok) {
                  (void)ok;
                  fCalled = 1;
                  dispatch_semaphore_signal(fSem);
              }];
        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
        while (dispatch_semaphore_wait(fSem, DISPATCH_TIME_NOW) != 0 &&
               [[NSDate date] compare:deadline] == NSOrderedAscending) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        if (!fCalled) {
            fprintf(stderr, "FAIL sb.ar_flush_from_cb\n");
            g_fails++;
        }
        dispatch_semaphore_t r2Sem = dispatch_semaphore_create(0);
        __block int r2Ok = 0;
        [sync removeRenderer:ar
                       atTime:kCMTimeInvalid
            completionHandler:^(BOOL didRemove) {
                r2Ok = didRemove ? 1 : 0;
                dispatch_semaphore_signal(r2Sem);
            }];
        dispatch_semaphore_wait(r2Sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        if (!r2Ok) {
            fprintf(stderr, "FAIL sb.sync_rem_ar\n");
            g_fails++;
        }
    }

    /* Remove display layer renderer */
    dispatch_semaphore_t r1Sem = dispatch_semaphore_create(0);
    __block int r1Ok = 0;
    [sync removeRenderer:dl
                   atTime:kCMTimeInvalid
        completionHandler:^(BOOL didRemove) {
            r1Ok = didRemove ? 1 : 0;
            dispatch_semaphore_signal(r1Sem);
        }];
    dispatch_semaphore_wait(r1Sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    check_int("sb.sync_rem_dl", r1Ok, 1);
    check_int("sb.sync_renderers_0", (long)sync.renderers.count, 0);

    id nilRenderer = nil;
    int addNilThrew = 0;
    @try {
        [sync addRenderer:nilRenderer];
    } @catch (NSException *e) {
        addNilThrew = [e.name isEqualToString:NSInvalidArgumentException] ? 1 : 0;
    }
    check_int("sb.sync_add_nil_throws", addNilThrew, 1);

    int remUnattachedThrew = 0;
    dispatch_semaphore_t remUnSem = dispatch_semaphore_create(0);
    __block int remUnCalled = 0;
    __block int remUnDidRemove = -1;
    @try {
        [sync removeRenderer:dl
                       atTime:kCMTimeInvalid
            completionHandler:^(BOOL didRemove) {
                remUnCalled = 1;
                remUnDidRemove = didRemove ? 1 : 0;
                dispatch_semaphore_signal(remUnSem);
            }];
    } @catch (NSException *e) {
        remUnattachedThrew = [e.name isEqualToString:NSInvalidArgumentException] ? 1 : 0;
    }
    if (!remUnattachedThrew) {
        dispatch_semaphore_wait(remUnSem, dispatch_time(DISPATCH_TIME_NOW, 1 * NSEC_PER_SEC));
    }
    check_int("sb.sync_rem_unattached_throws", remUnattachedThrew, 0);
    check_int_val("sb.sync_rem_unattached_called", remUnCalled);
    check_int_val("sb.sync_rem_unattached_ok", remUnDidRemove);
}

static void test_metadata_item(void) {
    AVMutableMetadataItem *def = [AVMutableMetadataItem metadataItem];
    check_int("meta.def_key_nil", def.key == nil, 1);
    check_int("meta.def_ks_nil", def.keySpace == nil, 1);
    check_int("meta.def_ck_nil", def.commonKey == nil, 1);
    check_int("meta.def_id_nil", def.identifier == nil, 1);
    check_int("meta.def_loc_nil", def.locale == nil, 1);
    check_int("meta.def_time_inv", CMTIME_IS_INVALID(def.time), 1);
    check_int("meta.def_dur_inv", CMTIME_IS_INVALID(def.duration), 1);
    check_int("meta.def_val_nil", def.value == nil, 1);

    /* Common key space */
    AVMutableMetadataItem *m1 = [AVMutableMetadataItem metadataItem];
    m1.keySpace = AVMetadataKeySpaceCommon;
    m1.key = AVMetadataCommonKeyTitle;
    m1.value = @"EdenOS Parity";
    m1.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    check_str_val("meta.m1_common_key", m1.commonKey);
    check_str_val("meta.m1_identifier", m1.identifier);
    check_str_eq("meta.m1_str_val", m1.stringValue, "EdenOS Parity");
    check_int("meta.m1_num_val_nil", m1.numberValue == nil, 1);
    check_int("meta.m1_date_val_nil", m1.dateValue == nil, 1);
    check_int("meta.m1_data_val_nil", m1.dataValue == nil, 1);

    /* QuickTime metadata key space */
    AVMutableMetadataItem *m2 = [AVMutableMetadataItem metadataItem];
    m2.keySpace = AVMetadataKeySpaceQuickTimeMetadata;
    m2.key = @"com.apple.quicktime.software";
    m2.value = @"iTerm2";
    check_str_val("meta.m2_common_key", m2.commonKey);
    check_str_val("meta.m2_identifier", m2.identifier);

    /* Setting identifier directly -> key / keySpace / commonKey derivation */
    AVMutableMetadataItem *mId = [AVMutableMetadataItem metadataItem];
    mId.identifier = @"mdta/com.apple.quicktime.title";
    mId.value = @"ByID";
    check_str_val("meta.mid_ks", mId.keySpace);
    check_str_val("meta.mid_key",
                  [mId.key isKindOfClass:[NSString class]] ? (NSString *)mId.key : nil);
    check_str_val("meta.mid_ck", mId.commonKey);

    AVMutableMetadataItem *mIdCommon = [AVMutableMetadataItem metadataItem];
    mIdCommon.identifier = @"common/title";
    mIdCommon.value = @"ByCommonID";
    check_str_val("meta.midc_ks", mIdCommon.keySpace);
    check_str_val("meta.midc_key",
                  [mIdCommon.key isKindOfClass:[NSString class]] ? (NSString *)mIdCommon.key : nil);
    check_str_val("meta.midc_ck", mIdCommon.commonKey);

    /* Numeric / Date / Data typed values */
    AVMutableMetadataItem *mNum = [AVMutableMetadataItem metadataItem];
    mNum.keySpace = AVMetadataKeySpaceCommon;
    mNum.key = AVMetadataCommonKeyTitle;
    mNum.value = @(42);
    check_str_eq("meta.mnum_str", mNum.stringValue, "42");
    check_int("meta.mnum_int", mNum.numberValue.integerValue, 42);

    AVMutableMetadataItem *mNumStr = [AVMutableMetadataItem metadataItem];
    mNumStr.keySpace = AVMetadataKeySpaceCommon;
    mNumStr.key = AVMetadataCommonKeyTitle;
    mNumStr.value = @"3.5";
    check_int("meta.mnumstr_val",
              (mNumStr.numberValue != nil && fabs(mNumStr.numberValue.doubleValue - 3.5) < 0.01),
              1);

    NSDate *now = [NSDate dateWithTimeIntervalSince1970:1700000000];
    AVMutableMetadataItem *mDate = [AVMutableMetadataItem metadataItem];
    mDate.value = now;
    check_int("meta.mdate_eq", [mDate.dateValue isEqualToDate:now], 1);

    NSData *raw = [@"ABC" dataUsingEncoding:NSUTF8StringEncoding];
    AVMutableMetadataItem *mData = [AVMutableMetadataItem metadataItem];
    mData.value = raw;
    check_int("meta.mdata_eq", [mData.dataValue isEqualToData:raw], 1);

    /* Copy / mutableCopy / equality */
    AVMetadataItem *im = [m1 copy];
    check_int("meta.copy_immutable", ![im isKindOfClass:[AVMutableMetadataItem class]], 1);
    check_int("meta.copy_is_meta", [im isKindOfClass:[AVMetadataItem class]], 1);
    check_int("meta.copy_eq", [im isEqual:m1], 1);
    check_int("meta.copy_hash_eq", (im.hash == m1.hash), 1);

    AVMutableMetadataItem *mc = [im mutableCopy];
    check_int("meta.mcopy_mutable", [mc isKindOfClass:[AVMutableMetadataItem class]], 1);
    mc.value = @"Changed";
    check_int("meta.mcopy_independent", ![mc isEqual:im], 1);

    /* Filtering */
    NSArray *all = @[ im, m2 ];
    NSArray *fKey = [AVMetadataItem metadataItemsFromArray:all
                                                   withKey:AVMetadataCommonKeyTitle
                                                  keySpace:AVMetadataKeySpaceCommon];
    check_int("meta.filter_key_ks", (long)fKey.count, 1);
    NSArray *fKsOnly = [AVMetadataItem metadataItemsFromArray:all
                                                      withKey:nil
                                                     keySpace:AVMetadataKeySpaceQuickTimeMetadata];
    check_int("meta.filter_ks_only", (long)fKsOnly.count, 1);
    NSArray *fAll = [AVMetadataItem metadataItemsFromArray:all withKey:nil keySpace:nil];
    check_int("meta.filter_both_nil", (long)fAll.count, 2);
    NSArray *fLoc =
        [AVMetadataItem metadataItemsFromArray:all
                                    withLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]];
    check_int("meta.filter_loc_en", (long)fLoc.count, 1);
    NSArray *fLocMiss =
        [AVMetadataItem metadataItemsFromArray:all
                                    withLocale:[NSLocale localeWithLocaleIdentifier:@"ja_JP"]];
    check_int("meta.filter_loc_miss", (long)fLocMiss.count, 0);
}

static void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static void append_box(NSMutableData *dst, const char tag[4], const void *body, size_t len) {
    uint8_t hdr[8];
    put_be32(hdr, (uint32_t)(8 + len));
    memcpy(hdr + 4, tag, 4);
    [dst appendBytes:hdr length:8];
    if (body && len > 0) {
        [dst appendBytes:body length:len];
    }
}

static BOOL write_raw_rgb_mov(const char *path, int width, int height, int frames) {
    size_t frameBytes = (size_t)width * (size_t)height * 3;
    size_t totalMdat = frameBytes * (size_t)frames;
    NSMutableData *file = [NSMutableData dataWithCapacity:totalMdat + 1024];

    /* ftyp (20 bytes) */
    uint8_t ftyp[12] = {'q', 't', ' ', ' ', 0, 0, 0, 0, 'q', 't', ' ', ' '};
    append_box(file, "ftyp", ftyp, sizeof(ftyp));

    /* mdat header (8 bytes) + raw 24-bit RGB frames -> data starts at offset 28 */
    uint32_t mdatOffset = (uint32_t)file.length + 8;
    uint8_t mdatHdr[8];
    put_be32(mdatHdr, (uint32_t)(8 + totalMdat));
    memcpy(mdatHdr + 4, "mdat", 4);
    [file appendBytes:mdatHdr length:8];
    NSMutableData *pix = [NSMutableData dataWithLength:frameBytes];
    for (int f = 0; f < frames; f++) {
        memset(pix.mutableBytes, 40 + f * 40, frameBytes);
        [file appendData:pix];
    }

    /* stsd: 1 visual sample entry ('raw ', 24-bit RGB) */
    uint8_t stsd[94];
    memset(stsd, 0, sizeof(stsd));
    put_be32(stsd + 4, 1);  /* entry count */
    put_be32(stsd + 8, 86); /* entry size */
    memcpy(stsd + 12, "raw ", 4);
    put_be16(stsd + 22, 1); /* data_reference_index */
    memcpy(stsd + 28, "appl", 4);
    put_be32(stsd + 36, 0x00000200); /* spatial quality */
    put_be16(stsd + 40, (uint16_t)width);
    put_be16(stsd + 42, (uint16_t)height);
    put_be32(stsd + 44, 72u << 16); /* horizresolution */
    put_be32(stsd + 48, 72u << 16); /* vertresolution */
    put_be16(stsd + 56, 1);         /* frame_count */
    put_be16(stsd + 90, 24);        /* depth */
    put_be16(stsd + 92, 0xFFFF);    /* color_table_id */

    uint8_t stts[16] = {0};
    put_be32(stts + 4, 1);
    put_be32(stts + 8, (uint32_t)frames);
    put_be32(stts + 12, 1);

    uint8_t stsc[20] = {0};
    put_be32(stsc + 4, 1);
    put_be32(stsc + 8, 1);
    put_be32(stsc + 12, (uint32_t)frames);
    put_be32(stsc + 16, 1);

    uint8_t stsz[12] = {0};
    put_be32(stsz + 4, (uint32_t)frameBytes);
    put_be32(stsz + 8, (uint32_t)frames);

    uint8_t stco[12] = {0};
    put_be32(stco + 4, 1);
    put_be32(stco + 8, mdatOffset);

    NSMutableData *stbl = [NSMutableData data];
    append_box(stbl, "stsd", stsd, sizeof(stsd));
    append_box(stbl, "stts", stts, sizeof(stts));
    append_box(stbl, "stsc", stsc, sizeof(stsc));
    append_box(stbl, "stsz", stsz, sizeof(stsz));
    append_box(stbl, "stco", stco, sizeof(stco));

    uint8_t urlBox[4] = {0, 0, 0, 1};
    NSMutableData *dref = [NSMutableData data];
    uint8_t drefHdr[8] = {0, 0, 0, 0, 0, 0, 0, 1};
    [dref appendBytes:drefHdr length:8];
    append_box(dref, "url ", urlBox, sizeof(urlBox));
    NSMutableData *dinf = [NSMutableData data];
    append_box(dinf, "dref", dref.bytes, dref.length);

    uint8_t vmhd[12] = {0, 0, 0, 1};
    NSMutableData *minf = [NSMutableData data];
    append_box(minf, "vmhd", vmhd, sizeof(vmhd));
    append_box(minf, "dinf", dinf.bytes, dinf.length);
    append_box(minf, "stbl", stbl.bytes, stbl.length);

    uint8_t mdhd[24] = {0};
    put_be32(mdhd + 12, 30);
    put_be32(mdhd + 16, (uint32_t)frames);

    uint8_t hdlr[25] = {0};
    memcpy(hdlr + 4, "mhlr", 4);
    memcpy(hdlr + 8, "vide", 4);

    NSMutableData *mdia = [NSMutableData data];
    append_box(mdia, "mdhd", mdhd, sizeof(mdhd));
    append_box(mdia, "hdlr", hdlr, sizeof(hdlr));
    append_box(mdia, "minf", minf.bytes, minf.length);

    uint8_t tkhd[84] = {0};
    tkhd[3] = 3;            /* enabled | in_movie */
    put_be32(tkhd + 12, 1); /* track_id */
    put_be32(tkhd + 20, (uint32_t)frames);
    put_be32(tkhd + 40, 0x00010000);
    put_be32(tkhd + 56, 0x00010000);
    put_be32(tkhd + 72, 0x40000000);
    put_be32(tkhd + 76, (uint32_t)width << 16);
    put_be32(tkhd + 80, (uint32_t)height << 16);

    NSMutableData *trak = [NSMutableData data];
    append_box(trak, "tkhd", tkhd, sizeof(tkhd));
    append_box(trak, "mdia", mdia.bytes, mdia.length);

    uint8_t mvhd[100] = {0};
    put_be32(mvhd + 12, 30);
    put_be32(mvhd + 16, (uint32_t)frames);
    put_be32(mvhd + 20, 0x00010000);
    put_be16(mvhd + 24, 0x0100);
    put_be32(mvhd + 36, 0x00010000);
    put_be32(mvhd + 52, 0x00010000);
    put_be32(mvhd + 68, 0x40000000);
    put_be32(mvhd + 96, 2); /* next_track_id */

    NSMutableData *moov = [NSMutableData data];
    append_box(moov, "mvhd", mvhd, sizeof(mvhd));
    append_box(moov, "trak", trak.bytes, trak.length);
    append_box(file, "moov", moov.bytes, moov.length);

    return [file writeToFile:[NSString stringWithUTF8String:path] atomically:NO];
}

static void test_asset_writer_reader_player(void) {
    /* 1. Missing file URL -> AVURLAsset */
    NSURL *missingURL = [NSURL fileURLWithPath:@"/tmp/eden_avf_nonexistent_file_999.mov"];
    AVURLAsset *missing = [AVURLAsset URLAssetWithURL:missingURL options:nil];
    check_int("asset.missing_nonnil", missing != nil, 1);
    check_int("asset.missing_url_eq", [missing.URL.path isEqualToString:missingURL.path], 1);
    check_int("asset.missing_tracks_0", (long)missing.tracks.count, 0);
    check_int("asset.missing_playable_0", missing.isPlayable, 0);
    check_int("asset.missing_readable_0", missing.isReadable, 0);
    check_int("asset.missing_dur_zero", CMTimeCompare(missing.duration, kCMTimeZero) == 0, 1);
    check_int("asset.missing_vid_tracks_0",
              (long)[missing tracksWithMediaType:AVMediaTypeVideo].count, 0);
    check_int("asset.missing_track_id_nil", [missing trackWithTrackID:1] == nil, 1);

    /* 2. AVAssetWriter + AVAssetWriterInput state machine & codec settings */
    NSString *wPath =
        [NSString stringWithFormat:@"/tmp/eden_app_shared_avf_w_%d.mov", (int)getpid()];
    unlink([wPath UTF8String]);
    NSURL *wURL = [NSURL fileURLWithPath:wPath];

    NSError *wErr = nil;
    AVAssetWriter *writer = [AVAssetWriter assetWriterWithURL:wURL
                                                     fileType:AVFileTypeQuickTimeMovie
                                                        error:&wErr];
    check_int("writer.created", (writer != nil && wErr == nil), 1);
    check_int("writer.init_status", (long)writer.status, (long)AVAssetWriterStatusUnknown);
    check_str_eq("writer.filetype", writer.outputFileType, "com.apple.quicktime-movie");

    NSDictionary *h264Settings = @{
        AVVideoCodecKey : AVVideoCodecTypeH264,
        AVVideoWidthKey : @(64),
        AVVideoHeightKey : @(64),
        AVVideoCompressionPropertiesKey : @{
            AVVideoAverageBitRateKey : @(200000),
            AVVideoProfileLevelKey : AVVideoProfileLevelH264MainAutoLevel,
        },
    };
    check_int("writer.can_apply_h264",
              [writer canApplyOutputSettings:h264Settings forMediaType:AVMediaTypeVideo], 1);

    NSDictionary *vSettings = @{
        AVVideoCodecKey : AVVideoCodecTypeJPEG,
        AVVideoWidthKey : @(64),
        AVVideoHeightKey : @(64),
    };
    check_int("writer.can_apply_jpeg",
              [writer canApplyOutputSettings:vSettings forMediaType:AVMediaTypeVideo], 1);
    AVAssetWriterInput *wIn = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                                                 outputSettings:vSettings];
    check_int("writer.can_add_in", [writer canAddInput:wIn], 1);
    [writer addInput:wIn];
    check_int("writer.inputs_count", (long)writer.inputs.count, 1);

    AVMutableMetadataItem *titleMeta = [AVMutableMetadataItem metadataItem];
    titleMeta.keySpace = AVMetadataKeySpaceQuickTimeMetadata;
    titleMeta.key = @"com.apple.quicktime.title";
    titleMeta.value = @"SharedAVF";
    writer.metadata = @[ [titleMeta copy] ];
    check_int("writer.metadata_count", (long)writer.metadata.count, 1);

    BOOL started = [writer startWriting];
    check_int("writer.started", started, 1);
    [writer cancelWriting];
    check_int("writer.cancelled", (long)writer.status, (long)AVAssetWriterStatusCancelled);
    unlink([wPath UTF8String]);

    /* 3. Inspect a deterministic 4-frame 16x16 raw RGB QuickTime movie via AVURLAsset & AVAssetTrack */
    NSString *movPath =
        [NSString stringWithFormat:@"/tmp/eden_app_shared_avf_mov_%d.mov", (int)getpid()];
    unlink([movPath UTF8String]);
    check_int("mov.generated", write_raw_rgb_mov([movPath UTF8String], 16, 16, 4), 1);
    NSURL *movURL = [NSURL fileURLWithPath:movPath];

    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:movURL options:nil];
    check_int("asset.playable", asset.isPlayable, 1);
    check_int("asset.readable", asset.isReadable, 1);
    check_int("asset.dur_pos", CMTimeGetSeconds(asset.duration) > 0.0, 1);
    NSArray *vtracks = [asset tracksWithMediaType:AVMediaTypeVideo];
    check_int("asset.vtracks_1", (long)vtracks.count, 1);
    check_int("asset.atracks_0", (long)[asset tracksWithMediaType:AVMediaTypeAudio].count, 0);

    AVAssetTrack *vt = vtracks.firstObject;
    check_int("track.asset_eq", vt.asset == asset, 1);
    check_str_eq("track.media_type", vt.mediaType, "vide");
    check_int("track.id_pos", vt.trackID > 0, 1);
    check_int("track.lookup_by_id", [asset trackWithTrackID:vt.trackID] == vt, 1);
    check_int("track.natural_w", (long)llround(vt.naturalSize.width), 16);
    check_int("track.natural_h", (long)llround(vt.naturalSize.height), 16);
    check_int("track.playable", vt.isPlayable, 1);
    check_int("track.enabled", vt.isEnabled, 1);
    check_int("track.fmt_descs_nonempty", vt.formatDescriptions.count >= 1, 1);
    check_int("track.pref_xform_id", CGAffineTransformIsIdentity(vt.preferredTransform), 1);
    check_int("track.timescale_pos", vt.naturalTimeScale > 0, 1);

    /* 4. Read back via AVAssetReader + AVAssetReaderTrackOutput */
    NSError *rErr = nil;
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:asset error:&rErr];
    check_int("reader.created", (reader != nil && rErr == nil), 1);
    AVAssetReaderTrackOutput *rout = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:vt
                                                                                outputSettings:nil];
    check_int("reader.can_add_out", [reader canAddOutput:rout], 1);
    [reader addOutput:rout];
    check_int("reader.started", [reader startReading], 1);

    int readCount = 0;
    CMSampleBufferRef sb = NULL;
    while ((sb = [rout copyNextSampleBuffer]) != NULL) {
        readCount++;
        CFRelease(sb);
    }
    check_int("reader.read_nonempty", readCount >= 1, 1);
    check_int("reader.completed", (long)reader.status, (long)AVAssetReaderStatusCompleted);

    /* 5. AVPlayerItem + AVPlayer */
    AVPlayerItem *pitem = [AVPlayerItem playerItemWithAsset:asset];
    check_int("player.item_asset_eq", pitem.asset == asset, 1);
    AVPlayer *player = [AVPlayer playerWithPlayerItem:pitem];
    check_int("player.cur_item_eq", player.currentItem == pitem, 1);
    check_int("player.init_rate_0", (player.rate == 0.0f), 1);
    check_int("player.init_vol_1", (fabsf(player.volume - 1.0f) < 0.01f), 1);
    check_int("player.init_muted_0", player.isMuted, 0);

    unlink([movPath UTF8String]);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        test_constants();
        test_capture_and_photo();
        test_sample_buffer_rendering();
        test_metadata_item();
        test_asset_writer_reader_player();

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-AVFOUNDATION-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
