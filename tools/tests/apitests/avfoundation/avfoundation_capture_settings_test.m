/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for AVFoundation AVAudioSettings PCM keys and
 * AVCaptureSession / AVCaptureDeviceInput / AVCaptureAudioDataOutput /
 * AVCaptureVideoDataOutput (Host macOS vs EdenOS). */

#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    g_checks++;
    const char *s = actual ? [actual UTF8String] : "(null)";
    if (!actual || strcmp(s, expected) != 0) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, s);
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", key, actual);
}

@interface AVFTestCaptureDelegate : NSObject <AVCaptureAudioDataOutputSampleBufferDelegate,
                                              AVCaptureVideoDataOutputSampleBufferDelegate>
@end

@implementation AVFTestCaptureDelegate
- (void)captureOutput:(AVCaptureOutput *)output
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
           fromConnection:(AVCaptureConnection *)connection {
    (void)output;
    (void)sampleBuffer;
    (void)connection;
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Exact string values of all 6 AVAudioSettings PCM keys */
        check_str("key_AVLinearPCMBitDepthKey", AVLinearPCMBitDepthKey, "AVLinearPCMBitDepthKey");
        check_str("key_AVLinearPCMIsBigEndianKey", AVLinearPCMIsBigEndianKey,
                  "AVLinearPCMIsBigEndianKey");
        check_str("key_AVLinearPCMIsFloatKey", AVLinearPCMIsFloatKey, "AVLinearPCMIsFloatKey");
        check_str("key_AVLinearPCMIsNonInterleaved", AVLinearPCMIsNonInterleaved,
                  "AVLinearPCMIsNonInterleaved");
        check_str("key_AVNumberOfChannelsKey", AVNumberOfChannelsKey, "AVNumberOfChannelsKey");
        check_str("key_AVSampleRateKey", AVSampleRateKey, "AVSampleRateKey");

        /* 2. AVCaptureSession presets & notifications */
        check_str("preset_High", AVCaptureSessionPresetHigh, "AVCaptureSessionPresetHigh");
        check_str("preset_Low", AVCaptureSessionPresetLow, "AVCaptureSessionPresetLow");
        check_str("preset_640x480", AVCaptureSessionPreset640x480, "AVCaptureSessionPreset640x480");
        check_str("preset_1280x720", AVCaptureSessionPreset1280x720,
                  "AVCaptureSessionPreset1280x720");
        check_str("notif_RuntimeError", AVCaptureSessionRuntimeErrorNotification,
                  "AVCaptureSessionRuntimeErrorNotification");
        check_str("key_SessionError", AVCaptureSessionErrorKey, "AVCaptureSessionErrorKey");

        /* 3. AVCaptureDeviceInput nil-device error handling */
        NSError *err = nil;
        AVCaptureDevice *nilDev = nil;
        AVCaptureDeviceInput *nilInput = [AVCaptureDeviceInput deviceInputWithDevice:nilDev
                                                                               error:&err];
        check_int("devinput_nil_returns_nil", nilInput == nil ? 1 : 0, 1);
        check_int("devinput_nil_sets_error", err != nil ? 1 : 0, 1);
        check_str("devinput_nil_error_domain", err.domain, "AVFoundationErrorDomain");
        check_int("devinput_nil_error_code", (long)err.code, -11814);

        /* 4. AVCaptureSession lifecycle, preset, begin/commit, add/remove/dedup */
        AVCaptureSession *session = [[AVCaptureSession alloc] init];
        check_int("session_alloc", session != nil ? 1 : 0, 1);
        check_str("session_default_preset", session.sessionPreset, "AVCaptureSessionPresetHigh");
        check_int("session_can_set_high",
                  [session canSetSessionPreset:AVCaptureSessionPresetHigh] ? 1 : 0, 1);
        check_int("session_can_set_low",
                  [session canSetSessionPreset:AVCaptureSessionPresetLow] ? 1 : 0, 1);
        check_int("session_can_set_bogus",
                  [session canSetSessionPreset:@"InvalidPresetName"] ? 1 : 0, 0);
        check_int("session_init_running", session.isRunning ? 1 : 0, 0);
        check_int("session_init_inputs", (long)session.inputs.count, 0);
        check_int("session_init_outputs", (long)session.outputs.count, 0);

        AVCaptureInput *nullIn = nil;
        AVCaptureOutput *nullOut = nil;
        check_int("session_can_add_nil_input", [session canAddInput:nullIn] ? 1 : 0, 0);
        check_int("session_can_add_nil_output", [session canAddOutput:nullOut] ? 1 : 0, 0);

        /* 5. AVCaptureAudioDataOutput delegate/queue/settings + session dedup */
        AVCaptureAudioDataOutput *audioOut = [[AVCaptureAudioDataOutput alloc] init];
        check_int("audio_out_alloc", audioOut != nil ? 1 : 0, 1);
        check_int("audio_out_init_delegate_nil", audioOut.sampleBufferDelegate == nil ? 1 : 0, 1);
        check_int("audio_out_init_queue_nil", audioOut.sampleBufferCallbackQueue == NULL ? 1 : 0,
                  1);
        check_int("audio_out_init_settings_nonnil", audioOut.audioSettings != nil ? 1 : 0, 1);

        AVFTestCaptureDelegate *del = [[AVFTestCaptureDelegate alloc] init];
        dispatch_queue_t q = dispatch_queue_create("org.edenos.avf.test", DISPATCH_QUEUE_SERIAL);
        [audioOut setSampleBufferDelegate:del queue:q];
        check_int("audio_out_delegate_match", audioOut.sampleBufferDelegate == del ? 1 : 0, 1);
        check_int("audio_out_queue_match", audioOut.sampleBufferCallbackQueue == q ? 1 : 0, 1);
        [audioOut setSampleBufferDelegate:nil queue:NULL];
        check_int("audio_out_delegate_cleared", audioOut.sampleBufferDelegate == nil ? 1 : 0, 1);
        check_int("audio_out_queue_cleared", audioOut.sampleBufferCallbackQueue == NULL ? 1 : 0, 1);

        audioOut.audioSettings = @{AVFormatIDKey : @(kAudioFormatLinearPCM)};
        check_int("audio_out_settings_format_pcm",
                  [audioOut.audioSettings[AVFormatIDKey] unsignedIntValue] == kAudioFormatLinearPCM
                      ? 1
                      : 0,
                  1);
        audioOut.audioSettings = nil;
        check_int("audio_out_settings_reset_nonnil", audioOut.audioSettings != nil ? 1 : 0, 1);

        check_int("session_can_add_audio_out", [session canAddOutput:audioOut] ? 1 : 0, 1);
        [session addOutput:audioOut];
        check_int("session_outputs_after_add1", (long)session.outputs.count, 1);
        check_int("session_dedup_audio_out", [session canAddOutput:audioOut] ? 1 : 0, 0);

        /* 6. AVCaptureVideoDataOutput delegate/queue/settings/pixel-formats/connection */
        AVCaptureVideoDataOutput *videoOut = [[AVCaptureVideoDataOutput alloc] init];
        check_int("video_out_alloc", videoOut != nil ? 1 : 0, 1);
        check_int("video_out_default_discards_late", videoOut.alwaysDiscardsLateVideoFrames ? 1 : 0,
                  1);
        videoOut.alwaysDiscardsLateVideoFrames = NO;
        check_int("video_out_set_discards_late_no", videoOut.alwaysDiscardsLateVideoFrames ? 1 : 0,
                  0);
        videoOut.alwaysDiscardsLateVideoFrames = YES;
        check_int("video_out_set_discards_late_yes", videoOut.alwaysDiscardsLateVideoFrames ? 1 : 0,
                  1);

        [videoOut setSampleBufferDelegate:del queue:q];
        check_int("video_out_delegate_match", videoOut.sampleBufferDelegate == del ? 1 : 0, 1);
        check_int("video_out_queue_match", videoOut.sampleBufferCallbackQueue == q ? 1 : 0, 1);

        NSArray *pixFmts = videoOut.availableVideoCVPixelFormatTypes;
        check_int("video_out_has_bgra",
                  [pixFmts containsObject:@(kCVPixelFormatType_32BGRA)] ? 1 : 0, 1);
        check_int(
            "video_out_has_420v",
            [pixFmts containsObject:@(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)] ? 1 : 0, 1);
        check_int("video_out_has_2vuy",
                  [pixFmts containsObject:@(kCVPixelFormatType_422YpCbCr8)] ? 1 : 0, 1);
        check_int("video_out_no_video_conn",
                  [videoOut connectionWithMediaType:AVMediaTypeVideo] == nil ? 1 : 0, 1);

        [session beginConfiguration];
        session.sessionPreset = AVCaptureSessionPreset640x480;
        [session addOutput:videoOut];
        [session commitConfiguration];
        check_str("session_preset_after_commit", session.sessionPreset,
                  "AVCaptureSessionPreset640x480");
        check_int("session_outputs_after_add2", (long)session.outputs.count, 2);
        check_int("session_dedup_video_out", [session canAddOutput:videoOut] ? 1 : 0, 0);

        [session startRunning];
        check_int("session_running_after_start", session.isRunning ? 1 : 0, 1);
        [session stopRunning];
        check_int("session_running_after_stop", session.isRunning ? 1 : 0, 0);

        [session removeOutput:audioOut];
        [session removeOutput:videoOut];
        check_int("session_outputs_after_remove", (long)session.outputs.count, 0);
        check_int("session_can_readd_audio_out", [session canAddOutput:audioOut] ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VLC-AVFOUNDATION-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
