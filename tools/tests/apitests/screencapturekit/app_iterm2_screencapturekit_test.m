/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-ITERM2-SCREENCAPTUREKIT-1:
 * Verifies ScreenCaptureKit.framework ObjC classes, constants, error codes,
 * enums, SCStreamConfiguration defaults and setters, SCContentFilter state,
 * SCShareableContent selectors, and SCStream output registration against
 * host macOS (without triggering host TCC screen-recording prompts). */

#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <Foundation/Foundation.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
}

static int float_eq(float a, float b) {
    return fabsf(a - b) < 1e-5f;
}

static int rect_eq(CGRect a, CGRect b) {
    return fabs((double)(a.origin.x - b.origin.x)) < 1e-5 &&
           fabs((double)(a.origin.y - b.origin.y)) < 1e-5 &&
           fabs((double)(a.size.width - b.size.width)) < 1e-5 &&
           fabs((double)(a.size.height - b.size.height)) < 1e-5;
}

@interface TestSCOutput : NSObject <SCStreamOutput>
@end

@implementation TestSCOutput
- (void)stream:(SCStream *)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type {
    (void)stream;
    (void)sampleBuffer;
    (void)type;
}
@end

@interface TestSCDelegate : NSObject <SCStreamDelegate>
@end

@implementation TestSCDelegate
@end

int main(void) {
    @autoreleasepool {
        /* 1. Error domain & codes */
        check_bool("error_domain",
                   [SCStreamErrorDomain
                       isEqualToString:@"com.apple.ScreenCaptureKit.SCStreamErrorDomain"]);
        check_bool("error_codes_base",
                   SCStreamErrorUserDeclined == -3801 && SCStreamErrorFailedToStart == -3802 &&
                       SCStreamErrorMissingEntitlements == -3803 &&
                       SCStreamErrorFailedApplicationConnectionInvalid == -3804 &&
                       SCStreamErrorFailedApplicationConnectionInterrupted == -3805 &&
                       SCStreamErrorFailedNoMatchingApplicationContext == -3806 &&
                       SCStreamErrorAttemptToStartStreamState == -3807 &&
                       SCStreamErrorAttemptToStopStreamState == -3808 &&
                       SCStreamErrorAttemptToUpdateFilterState == -3809 &&
                       SCStreamErrorAttemptToConfigState == -3810);
        check_bool("error_codes_ext",
                   SCStreamErrorInternalError == -3811 && SCStreamErrorInvalidParameter == -3812 &&
                       SCStreamErrorNoWindowList == -3813 && SCStreamErrorNoDisplayList == -3814 &&
                       SCStreamErrorNoCaptureSource == -3815 &&
                       SCStreamErrorRemovingStream == -3816 && SCStreamErrorUserStopped == -3817 &&
                       SCStreamErrorFailedToStartAudioCapture == -3818 &&
                       SCStreamErrorFailedToStopAudioCapture == -3819 &&
                       SCStreamErrorFailedToStartMicrophoneCapture == -3820 &&
                       SCStreamErrorSystemStoppedStream == -3821);

        /* 2. Frame info string constants */
        check_bool(
            "frame_info_keys",
            [SCStreamFrameInfoStatus isEqualToString:@"SCStreamUpdateFrameStatus"] &&
                [SCStreamFrameInfoDisplayTime isEqualToString:@"SCStreamUpdateFrameDisplayTime"] &&
                [SCStreamFrameInfoScaleFactor
                    isEqualToString:@"SCStreamUpdateFrameDisplayResolution"] &&
                [SCStreamFrameInfoContentScale
                    isEqualToString:@"SCStreamUpdateFrameContentScale"] &&
                [SCStreamFrameInfoContentRect isEqualToString:@"SCStreamUpdateFrameContentRect"] &&
                [SCStreamFrameInfoDirtyRects isEqualToString:@"SCStreamUpdateFrameDirtyRect"] &&
                [SCStreamFrameInfoScreenRect isEqualToString:@"SCStreamUpdateFrameScreenRect"] &&
                [SCStreamFrameInfoBoundingRect
                    isEqualToString:@"SCStreamUpdateFrameBoundingRect"] &&
                [SCStreamFrameInfoPresenterOverlayContentRect
                    isEqualToString:@"SCStreamUpdateFramePresenterOverlayContentRect"]);

        /* 3. Enums */
        check_bool("enum_style", SCShareableContentStyleNone == 0 &&
                                     SCShareableContentStyleWindow == 1 &&
                                     SCShareableContentStyleDisplay == 2 &&
                                     SCShareableContentStyleApplication == 3);
        check_bool("enum_output_type", SCStreamOutputTypeScreen == 0 &&
                                           SCStreamOutputTypeAudio == 1 &&
                                           SCStreamOutputTypeMicrophone == 2);
        check_bool("enum_frame_status", SCFrameStatusComplete == 0 && SCFrameStatusIdle == 1 &&
                                            SCFrameStatusBlank == 2 &&
                                            SCFrameStatusSuspended == 3 &&
                                            SCFrameStatusStarted == 4 && SCFrameStatusStopped == 5);
        check_bool("enum_resolution_dynamic",
                   SCCaptureResolutionAutomatic == 0 && SCCaptureResolutionBest == 1 &&
                       SCCaptureResolutionNominal == 2 && SCCaptureDynamicRangeSDR == 0 &&
                       SCCaptureDynamicRangeHDRLocalDisplay == 1 &&
                       SCCaptureDynamicRangeHDRCanonicalDisplay == 2);

        /* 4. Required ObjC classes (5 iTerm2 classes + supporting types) */
        check_bool("class_content_filter",
                   NSClassFromString(@"SCContentFilter") == [SCContentFilter class]);
        check_bool("class_shareable_content",
                   NSClassFromString(@"SCShareableContent") == [SCShareableContent class]);
        check_bool("class_stream", NSClassFromString(@"SCStream") == [SCStream class]);
        check_bool("class_stream_config",
                   NSClassFromString(@"SCStreamConfiguration") == [SCStreamConfiguration class]);
        check_bool("class_window", NSClassFromString(@"SCWindow") == [SCWindow class]);
        check_bool("class_supporting",
                   NSClassFromString(@"SCDisplay") == [SCDisplay class] &&
                       NSClassFromString(@"SCRunningApplication") == [SCRunningApplication class] &&
                       NSClassFromString(@"SCShareableContentInfo") ==
                           [SCShareableContentInfo class]);

        /* 5. SCShareableContent class selectors */
        check_bool(
            "shareable_selectors",
            [SCShareableContent
                respondsToSelector:@selector(getShareableContentWithCompletionHandler:)] &&
                [SCShareableContent
                    respondsToSelector:
                        @selector(getCurrentProcessShareableContentWithCompletionHandler:)] &&
                [SCShareableContent
                    respondsToSelector:@selector(getShareableContentExcludingDesktopWindows:
                                                 onScreenWindowsOnly:completionHandler:)] &&
                [SCShareableContent
                    respondsToSelector:@selector(
                                           getShareableContentExcludingDesktopWindows:
                                           onScreenWindowsOnlyBelowWindow:completionHandler:)] &&
                [SCShareableContent
                    respondsToSelector:@selector(
                                           getShareableContentExcludingDesktopWindows:
                                           onScreenWindowsOnlyAboveWindow:completionHandler:)] &&
                [SCShareableContent respondsToSelector:@selector(infoForFilter:)]);

        /* 6. SCStreamConfiguration defaults */
        SCStreamConfiguration *cfg = [[SCStreamConfiguration alloc] init];
        check_bool("cfg_size_defaults", cfg != nil && cfg.width == 1920 && cfg.height == 1080);
        check_bool("cfg_interval_default",
                   cfg.minimumFrameInterval.value == 1 && cfg.minimumFrameInterval.timescale == 60);
        check_bool("cfg_pixel_format_default", cfg.pixelFormat == 0x34323076U);
        check_bool("cfg_video_flags_default",
                   cfg.scalesToFit == NO && cfg.preservesAspectRatio == YES &&
                       cfg.showsCursor == YES && cfg.showMouseClicks == NO &&
                       cfg.backgroundColor == NULL && cfg.queueDepth == 8 &&
                       cfg.colorMatrix == NULL && cfg.colorSpaceName == NULL);
        check_bool("cfg_rects_default",
                   rect_eq(cfg.sourceRect, CGRectZero) && rect_eq(cfg.destinationRect, CGRectZero));
        check_bool("cfg_audio_defaults",
                   cfg.capturesAudio == NO && cfg.sampleRate == 48000 && cfg.channelCount == 2 &&
                       cfg.excludesCurrentProcessAudio == NO && cfg.captureMicrophone == NO &&
                       cfg.microphoneCaptureDeviceID == nil);
        check_bool(
            "cfg_window_flags_default",
            cfg.ignoreShadowsDisplay == NO && cfg.ignoreShadowsSingleWindow == YES &&
                cfg.captureResolution == SCCaptureResolutionAutomatic &&
                cfg.capturesShadowsOnly == NO && cfg.shouldBeOpaque == NO &&
                cfg.ignoreGlobalClipDisplay == NO && cfg.ignoreGlobalClipSingleWindow == YES &&
                cfg.presenterOverlayPrivacyAlertSetting == SCPresenterOverlayAlertSettingSystem &&
                cfg.includeChildWindows == YES &&
                cfg.captureDynamicRange == SCCaptureDynamicRangeSDR);

        /* 7. SCStreamConfiguration round-trip setters */
        cfg.width = 2560;
        cfg.height = 1440;
        cfg.minimumFrameInterval = CMTimeMake(1, 30);
        cfg.pixelFormat = 0x42475241U; /* 'BGRA' */
        cfg.scalesToFit = YES;
        cfg.preservesAspectRatio = NO;
        cfg.streamName = @"iterm2-capture";
        cfg.showsCursor = NO;
        cfg.showMouseClicks = YES;
        CGColorRef bg = CGColorCreateGenericRGB(0.1, 0.2, 0.3, 1.0);
        cfg.backgroundColor = bg;
        cfg.sourceRect = CGRectMake(10.0, 20.0, 640.0, 480.0);
        cfg.destinationRect = CGRectMake(0.0, 0.0, 1280.0, 720.0);
        cfg.queueDepth = 4;
        cfg.capturesAudio = YES;
        cfg.sampleRate = 44100;
        cfg.channelCount = 1;
        cfg.excludesCurrentProcessAudio = YES;
        cfg.ignoreShadowsDisplay = YES;
        cfg.ignoreShadowsSingleWindow = NO;
        cfg.captureResolution = SCCaptureResolutionBest;
        cfg.shouldBeOpaque = YES;
        cfg.includeChildWindows = NO;
        cfg.captureMicrophone = YES;
        cfg.microphoneCaptureDeviceID = @"mic-default";
        cfg.captureDynamicRange = SCCaptureDynamicRangeHDRLocalDisplay;

        check_bool("cfg_roundtrip_video",
                   cfg.width == 2560 && cfg.height == 1440 && cfg.minimumFrameInterval.value == 1 &&
                       cfg.minimumFrameInterval.timescale == 30 && cfg.pixelFormat == 0x42475241U &&
                       cfg.scalesToFit == YES && cfg.preservesAspectRatio == NO &&
                       [cfg.streamName isEqualToString:@"iterm2-capture"] &&
                       cfg.showsCursor == NO && cfg.showMouseClicks == YES &&
                       cfg.backgroundColor != NULL &&
                       rect_eq(cfg.sourceRect, CGRectMake(10.0, 20.0, 640.0, 480.0)) &&
                       rect_eq(cfg.destinationRect, CGRectMake(0.0, 0.0, 1280.0, 720.0)) &&
                       cfg.queueDepth == 4);
        check_bool("cfg_roundtrip_audio_and_flags",
                   cfg.capturesAudio == YES && cfg.sampleRate == 44100 && cfg.channelCount == 1 &&
                       cfg.excludesCurrentProcessAudio == YES && cfg.ignoreShadowsDisplay == YES &&
                       cfg.ignoreShadowsSingleWindow == NO &&
                       cfg.captureResolution == SCCaptureResolutionBest &&
                       cfg.shouldBeOpaque == YES && cfg.includeChildWindows == NO &&
                       cfg.captureMicrophone == YES &&
                       [cfg.microphoneCaptureDeviceID isEqualToString:@"mic-default"] &&
                       cfg.captureDynamicRange == SCCaptureDynamicRangeHDRLocalDisplay);
        CGColorRelease(bg);

        /* 8. SCContentFilter init & state */
        SCContentFilter *filter = [[SCContentFilter alloc] init];
        check_bool("filter_defaults",
                   filter != nil && filter.style == SCShareableContentStyleNone &&
                       float_eq(filter.pointPixelScale, 0.0f) &&
                       rect_eq(filter.contentRect, CGRectZero) && filter.includeMenuBar == NO &&
                       filter.includedDisplays.count == 0 &&
                       filter.includedApplications.count == 0 && filter.includedWindows.count == 0);
        filter.includeMenuBar = YES;
        check_bool("filter_menu_bar_setter", filter.includeMenuBar == YES);
        check_bool(
            "filter_init_selectors",
            [SCContentFilter
                instancesRespondToSelector:@selector(initWithDesktopIndependentWindow:)] &&
                [SCContentFilter
                    instancesRespondToSelector:@selector(initWithDisplay:excludingWindows:)] &&
                [SCContentFilter
                    instancesRespondToSelector:@selector(initWithDisplay:includingWindows:)] &&
                [SCContentFilter
                    instancesRespondToSelector:
                        @selector(initWithDisplay:includingApplications:exceptingWindows:)] &&
                [SCContentFilter
                    instancesRespondToSelector:
                        @selector(initWithDisplay:excludingApplications:exceptingWindows:)]);

        SCShareableContentInfo *info = [SCShareableContent infoForFilter:filter];
        check_bool("info_for_filter", info != nil && info.style == SCShareableContentStyleNone &&
                                          rect_eq(info.contentRect, CGRectZero));

        /* 9. SCStream init, clock, output registration & selectors */
        SCStreamConfiguration *streamCfg = [[SCStreamConfiguration alloc] init];
        TestSCDelegate *del = [[TestSCDelegate alloc] init];
        SCStream *stream = [[SCStream alloc] initWithFilter:filter
                                              configuration:streamCfg
                                                   delegate:del];
        check_bool("stream_init_and_clock", stream != nil && stream.synchronizationClock != NULL);

        TestSCOutput *out = [[TestSCOutput alloc] init];
        NSError *err = nil;
        BOOL addScreen = [stream addStreamOutput:out
                                            type:SCStreamOutputTypeScreen
                              sampleHandlerQueue:nil
                                           error:&err];
        check_bool("stream_add_screen_output", addScreen == YES && err == nil);

        err = nil;
        BOOL addAudio = [stream addStreamOutput:out
                                           type:SCStreamOutputTypeAudio
                             sampleHandlerQueue:dispatch_get_main_queue()
                                          error:&err];
        check_bool("stream_add_audio_output", addAudio == YES && err == nil);

        err = nil;
        BOOL rmScreen = [stream removeStreamOutput:out type:SCStreamOutputTypeScreen error:&err];
        check_bool("stream_remove_screen_output", rmScreen == YES && err == nil);

        err = nil;
        BOOL rmAgain = [stream removeStreamOutput:out type:SCStreamOutputTypeScreen error:&err];
        check_bool("stream_remove_missing_output", rmAgain == NO && err == nil);

        check_bool(
            "stream_lifecycle_selectors",
            [stream respondsToSelector:@selector(startCaptureWithCompletionHandler:)] &&
                [stream respondsToSelector:@selector(stopCaptureWithCompletionHandler:)] &&
                [stream respondsToSelector:@selector(updateContentFilter:completionHandler:)] &&
                [stream respondsToSelector:@selector(updateConfiguration:completionHandler:)]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-ITERM2-SCREENCAPTUREKIT-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
