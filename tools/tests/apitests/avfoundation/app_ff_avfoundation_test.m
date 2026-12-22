/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-FF-AVFOUNDATION-1 (18 AVFoundation symbols):
 * error domain, capture discovery & photo settings/output, video settings
 * constants, sample buffer playback layers/renderers/synchronizer, and speech
 * synthesis voice/utterance/synthesizer. Strictly macOS-clean. */

#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <string.h>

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

@interface TestSpeechDelegate : NSObject <AVSpeechSynthesizerDelegate>
@property (nonatomic) int startCount;
@property (nonatomic) int finishCount;
@property (nonatomic) int cancelCount;
@end

@implementation TestSpeechDelegate
- (void)speechSynthesizer:(AVSpeechSynthesizer *)s didStartSpeechUtterance:(AVSpeechUtterance *)u {
    (void)s;
    (void)u;
    self.startCount++;
}
- (void)speechSynthesizer:(AVSpeechSynthesizer *)s didFinishSpeechUtterance:(AVSpeechUtterance *)u {
    (void)s;
    (void)u;
    self.finishCount++;
}
- (void)speechSynthesizer:(AVSpeechSynthesizer *)s didCancelSpeechUtterance:(AVSpeechUtterance *)u {
    (void)s;
    (void)u;
    self.cancelCount++;
}
@end

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        /* 1. Error domain & video/capture string constants */
        check_str("error_domain", AVFoundationErrorDomain, "AVFoundationErrorDomain");
        check_str("dev_type_wide_cam", AVCaptureDeviceTypeBuiltInWideAngleCamera,
                  "AVCaptureDeviceTypeBuiltInWideAngleCamera");
        check_str("dev_type_ext_unknown", AVCaptureDeviceTypeExternalUnknown,
                  "AVCaptureDeviceTypeExternal");
        check_str("notif_connected", AVCaptureDeviceWasConnectedNotification,
                  "AVCaptureDeviceWasConnectedNotification");
        check_str("notif_disconnected", AVCaptureDeviceWasDisconnectedNotification,
                  "AVCaptureDeviceWasDisconnectedNotification");
        check_str("video_codec_key", AVVideoCodecKey, "AVVideoCodecKey");
        check_str("video_codec_jpeg", AVVideoCodecTypeJPEG, "jpeg");
        check_str("video_scaling_key", AVVideoScalingModeKey, "AVVideoScalingModeKey");
        check_str("video_scaling_fill", AVVideoScalingModeResizeAspectFill,
                  "AVVideoScalingModeResizeAspectFill");

        /* 2. Class hierarchies */
        check_int("cls_discovery_nsobj",
                  [[AVCaptureDeviceDiscoverySession class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_photo_output_super",
                  [[AVCapturePhotoOutput class] isSubclassOfClass:[AVCaptureOutput class]], 1);
        check_int("cls_photo_settings_nsobj",
                  [[AVCapturePhotoSettings class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_sbdl_calayer",
                  [[AVSampleBufferDisplayLayer class] isSubclassOfClass:[CALayer class]], 1);
        check_int("cls_sbar_nsobj",
                  [[AVSampleBufferAudioRenderer class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_sbrs_nsobj",
                  [[AVSampleBufferRenderSynchronizer class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_voice_nsobj",
                  [[AVSpeechSynthesisVoice class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_synth_nsobj",
                  [[AVSpeechSynthesizer class] isSubclassOfClass:[NSObject class]], 1);
        check_int("cls_utterance_nsobj",
                  [[AVSpeechUtterance class] isSubclassOfClass:[NSObject class]], 1);

        /* 3. AVCaptureDeviceDiscoverySession */
        AVCaptureDeviceDiscoverySession *ds = [AVCaptureDeviceDiscoverySession
            discoverySessionWithDeviceTypes:@[
                AVCaptureDeviceTypeBuiltInWideAngleCamera, AVCaptureDeviceTypeExternalUnknown
            ]
                                  mediaType:AVMediaTypeVideo
                                   position:AVCaptureDevicePositionUnspecified];
        check_int("discovery_nonnil", ds != nil, 1);
        check_int("discovery_devices_array", [ds.devices isKindOfClass:[NSArray class]], 1);

        /* 4. AVCapturePhotoSettings & AVCapturePhotoOutput */
        AVCapturePhotoSettings *ps1 = [AVCapturePhotoSettings photoSettings];
        AVCapturePhotoSettings *ps2 = [AVCapturePhotoSettings
            photoSettingsWithFormat:@{AVVideoCodecKey : AVVideoCodecTypeJPEG}];
        AVCapturePhotoSettings *ps3 = [AVCapturePhotoSettings photoSettingsFromPhotoSettings:ps2];
        check_int("photo_settings_ids_monotonic",
                  (ps1.uniqueID > 0 && ps2.uniqueID > ps1.uniqueID && ps3.uniqueID > ps2.uniqueID),
                  1);
        check_str("photo_settings_default_codec", ps1.format[AVVideoCodecKey], "jpeg");
        check_str("photo_settings_custom_codec", ps2.format[AVVideoCodecKey], "jpeg");
        check_int("photo_settings_flash_off", (long)ps1.flashMode, (long)AVCaptureFlashModeOff);

        AVCapturePhotoOutput *po = [[AVCapturePhotoOutput alloc] init];
        check_int("photo_output_nonnil", po != nil, 1);
        check_int("photo_output_codecs_array",
                  [po.availablePhotoCodecTypes isKindOfClass:[NSArray class]], 1);
        check_int("photo_output_pixfmt_nonempty", po.availablePhotoPixelFormatTypes.count > 0, 1);
        check_int("photo_output_highres_default", po.highResolutionCaptureEnabled, 0);
        po.highResolutionCaptureEnabled = YES;
        check_int("photo_output_highres_set", po.highResolutionCaptureEnabled, 1);

        AVCaptureSession *capSession = [[AVCaptureSession alloc] init];
        check_int("photo_output_can_add", [capSession canAddOutput:po], 1);
        [capSession addOutput:po];
        check_int("photo_output_added", [capSession.outputs containsObject:po], 1);
        [capSession removeOutput:po];
        check_int("photo_output_removed", ![capSession.outputs containsObject:po], 1);

        /* 5. AVSampleBufferDisplayLayer */
        AVSampleBufferDisplayLayer *dl = [[AVSampleBufferDisplayLayer alloc] init];
        check_int("sbdl_is_calayer", [dl isKindOfClass:[CALayer class]], 1);
        check_int("sbdl_initial_status", (long)dl.status,
                  (long)AVQueuedSampleBufferRenderingStatusUnknown);
        check_int("sbdl_initial_ready", dl.isReadyForMoreMediaData, 1);
        check_str("sbdl_initial_gravity", dl.videoGravity, "AVLayerVideoGravityResizeAspect");
        check_int("sbdl_timebase_nonnull", dl.timebase != NULL, 1);
        check_int("sbdl_control_timebase_null", dl.controlTimebase == NULL, 1);

        dl.videoGravity = AVLayerVideoGravityResizeAspectFill;
        check_str("sbdl_gravity_updated", dl.videoGravity, "AVLayerVideoGravityResizeAspectFill");

        CMTimebaseRef tb = NULL;
        OSStatus tbErr =
            CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &tb);
        check_int("cmtimebase_created", (tbErr == noErr && tb != NULL), 1);
        dl.controlTimebase = tb;
        check_int("sbdl_control_timebase_set", dl.controlTimebase == tb, 1);
        dl.controlTimebase = NULL;
        check_int("sbdl_control_timebase_cleared", dl.controlTimebase == NULL, 1);
        if (tb)
            CFRelease(tb);

        /* Enqueue a real 16x16 BGRA CMSampleBufferRef and flush */
        CVPixelBufferRef pb = NULL;
        CVReturn cvr =
            CVPixelBufferCreate(kCFAllocatorDefault, 16, 16, kCVPixelFormatType_32BGRA, NULL, &pb);
        check_int("sbdl_pb_created", (cvr == kCVReturnSuccess && pb != NULL), 1);
        CMVideoFormatDescriptionRef vfd = NULL;
        OSStatus vfdErr =
            CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &vfd);
        check_int("sbdl_vfd_created", (vfdErr == noErr && vfd != NULL), 1);
        CMSampleTimingInfo timing = {CMTimeMake(1, 30), CMTimeMake(0, 30), kCMTimeInvalid};
        CMSampleBufferRef sbuf = NULL;
        OSStatus sbErr = CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault, pb, true, NULL,
                                                            NULL, vfd, &timing, &sbuf);
        check_int("sbdl_sbuf_created", (sbErr == noErr && sbuf != NULL), 1);
        if (sbuf) {
            [dl enqueueSampleBuffer:sbuf];
            CFRelease(sbuf);
        }
        [dl flush];
        [dl flushAndRemoveImage];
        [dl stopRequestingMediaData];
        check_int("sbdl_not_failed_after_flush",
                  dl.status != AVQueuedSampleBufferRenderingStatusFailed, 1);
        if (vfd)
            CFRelease(vfd);
        if (pb)
            CVPixelBufferRelease(pb);

        /* 6. AVSampleBufferAudioRenderer (protocol + runtime check) */
        check_int("sbar_responds_enqueue",
                  [AVSampleBufferAudioRenderer
                      instancesRespondToSelector:@selector(enqueueSampleBuffer:)],
                  1);
        check_int("sbar_responds_flush",
                  [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(flush)], 1);
        check_int("sbar_responds_volume",
                  [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(volume)], 1);
        check_int("sbar_responds_muted",
                  [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(isMuted)], 1);
        check_int("sbar_responds_status",
                  [AVSampleBufferAudioRenderer instancesRespondToSelector:@selector(status)], 1);
        check_int("sbar_responds_flush_from_source_time",
                  [AVSampleBufferAudioRenderer
                      instancesRespondToSelector:@selector(flushFromSourceTime:completionHandler:)],
                  1);
        AVSampleBufferAudioRenderer *ar = [[AVSampleBufferAudioRenderer alloc] init];
        if (ar) {
            ar.volume = 0.5f;
            ar.muted = YES;
            if (ar.volume < 0.49f || ar.volume > 0.51f || !ar.isMuted) {
                fprintf(stderr, "FAIL sbar_props: vol=%.2f muted=%d\n", ar.volume, ar.isMuted);
                g_fails++;
            }
            AVSampleBufferRenderSynchronizer *arSync =
                [[AVSampleBufferRenderSynchronizer alloc] init];
            [arSync addRenderer:ar];
            [ar flush];

            /* Apple's flushFromSourceTime:completionHandler: invokes its completion
             * handler asynchronously and may return NO when the queue is empty or
             * the receiver configuration does not support partial flush; callers
             * wait for completion and fall back to -flush if needed. */
            dispatch_semaphore_t flushSem = dispatch_semaphore_create(0);
            __block int flushCbCalled = 0;
            __block BOOL flushOk = NO;
            [ar flushFromSourceTime:CMTimeMake(10, 1)
                  completionHandler:^(BOOL ok) {
                      flushCbCalled = 1;
                      flushOk = ok;
                      dispatch_semaphore_signal(flushSem);
                  }];
            NSDate *flushDeadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
            while (dispatch_semaphore_wait(flushSem, DISPATCH_TIME_NOW) != 0 &&
                   [[NSDate date] compare:flushDeadline] == NSOrderedAscending) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
            }
            if (!flushCbCalled) {
                fprintf(stderr, "FAIL sbar_flush_from_source_time: callback not invoked\n");
                g_fails++;
            }
            if (!flushOk) {
                [ar flush];
            }
            if (ar.status == AVQueuedSampleBufferRenderingStatusFailed ||
                !ar.isReadyForMoreMediaData) {
                fprintf(stderr, "FAIL sbar_post_flush_state: status=%ld ready=%d\n",
                        (long)ar.status, ar.isReadyForMoreMediaData);
                g_fails++;
            }

            dispatch_semaphore_t arRemSem = dispatch_semaphore_create(0);
            [arSync removeRenderer:ar
                            atTime:kCMTimeInvalid
                 completionHandler:^(BOOL didRemove) {
                     (void)didRemove;
                     dispatch_semaphore_signal(arRemSem);
                 }];
            dispatch_semaphore_wait(arRemSem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        }

        /* 7. AVSampleBufferRenderSynchronizer */
        AVSampleBufferRenderSynchronizer *sync = [[AVSampleBufferRenderSynchronizer alloc] init];
        check_int("sbrs_nonnil", sync != nil, 1);
        check_int("sbrs_timebase_nonnull", sync.timebase != NULL, 1);
        check_int("sbrs_initial_rate_zero", (sync.rate == 0.0f), 1);
        check_int("sbrs_initial_renderers_zero", (long)sync.renderers.count, 0);

        [sync addRenderer:dl];
        check_int("sbrs_renderers_after_add", (long)sync.renderers.count, 1);

        [sync setRate:1.0f time:CMTimeMake(10, 1)];
        check_int("sbrs_rate_one", (sync.rate > 0.99f && sync.rate < 1.01f), 1);

        dispatch_semaphore_t remSem = dispatch_semaphore_create(0);
        __block int removedOK = 0;
        [sync removeRenderer:dl
                       atTime:kCMTimeInvalid
            completionHandler:^(BOOL didRemove) {
                removedOK = didRemove ? 1 : 0;
                dispatch_semaphore_signal(remSem);
            }];
        dispatch_semaphore_wait(remSem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        check_int("sbrs_remove_cb", removedOK, 1);
        check_int("sbrs_renderers_after_remove", (long)sync.renderers.count, 0);

        int threwInvalid = 0;
        id badRenderer = nil;
        @try {
            [sync addRenderer:badRenderer];
        } @catch (NSException *e) {
            threwInvalid = [e.name isEqualToString:NSInvalidArgumentException] ? 1 : 0;
        }
        check_int("sbrs_add_nil_throws", threwInvalid, 1);

        /* 8. AVSpeechSynthesisVoice, AVSpeechUtterance, AVSpeechSynthesizer */
        NSArray *voices = [AVSpeechSynthesisVoice speechVoices];
        check_int("speech_voices_nonempty", voices.count > 0, 1);
        NSString *curLang = [AVSpeechSynthesisVoice currentLanguageCode];
        check_int("speech_cur_lang_nonempty", (curLang != nil && curLang.length > 0), 1);

        AVSpeechSynthesisVoice *enVoice = [AVSpeechSynthesisVoice voiceWithLanguage:@"en-US"];
        check_int("speech_en_voice_nonnil", enVoice != nil, 1);
        check_int("speech_en_voice_fields",
                  (enVoice.language.length > 0 && enVoice.identifier.length > 0 &&
                   enVoice.name.length > 0 &&
                   enVoice.quality == AVSpeechSynthesisVoiceQualityDefault),
                  1);

        AVSpeechUtterance *utt = [AVSpeechUtterance speechUtteranceWithString:@"Hello EdenOS"];
        check_str("speech_utt_text", utt.speechString, "Hello EdenOS");
        check_int("speech_utt_rate_default", (utt.rate >= 0.49f && utt.rate <= 0.51f), 1);
        check_int("speech_utt_pitch_default",
                  (utt.pitchMultiplier >= 0.99f && utt.pitchMultiplier <= 1.01f), 1);
        check_int("speech_utt_vol_default", (utt.volume >= 0.99f && utt.volume <= 1.01f), 1);
        utt.voice = enVoice;
        utt.rate = 0.6f;
        utt.pitchMultiplier = 1.2f;
        utt.volume = 0.8f;
        check_int("speech_utt_props_set",
                  (utt.voice == enVoice && utt.rate > 0.59f && utt.pitchMultiplier > 1.19f &&
                   utt.volume < 0.81f),
                  1);

        AVSpeechSynthesizer *synth = [[AVSpeechSynthesizer alloc] init];
        TestSpeechDelegate *sdel = [[TestSpeechDelegate alloc] init];
        synth.delegate = sdel;
        check_int("speech_synth_initial_idle", (!synth.isSpeaking && !synth.isPaused), 1);
        check_int("speech_synth_stop_idle_false",
                  [synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate], 0);
        [synth speakUtterance:utt];
        [synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
        check_int("speech_synth_no_crash", 1, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-FF-AVFOUNDATION-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
