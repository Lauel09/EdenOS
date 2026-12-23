/* SPDX-License-Identifier: MPL-2.0 */
/* ScreenCaptureKit stream, content filter, and configuration interfaces. */

#ifndef SCREENCAPTUREKIT_SCSTREAM_H
#define SCREENCAPTUREKIT_SCSTREAM_H

#import <CoreGraphics/CGColor.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreMedia/CMSampleBuffer.h>
#import <CoreMedia/CMSync.h>
#import <CoreMedia/CMTime.h>
#import <Foundation/Foundation.h>
#import "SCShareableContent.h"
#include <dispatch/dispatch.h>
#include <stdint.h>

NS_ASSUME_NONNULL_BEGIN

#ifndef OSType
typedef uint32_t OSType;
#endif

typedef NS_ENUM(NSInteger, SCStreamOutputType) {
    SCStreamOutputTypeScreen = 0,
    SCStreamOutputTypeAudio = 1,
    SCStreamOutputTypeMicrophone = 2,
};

typedef NS_ENUM(NSInteger, SCFrameStatus) {
    SCFrameStatusComplete = 0,
    SCFrameStatusIdle = 1,
    SCFrameStatusBlank = 2,
    SCFrameStatusSuspended = 3,
    SCFrameStatusStarted = 4,
    SCFrameStatusStopped = 5,
};

typedef NS_ENUM(NSInteger, SCPresenterOverlayAlertSetting) {
    SCPresenterOverlayAlertSettingSystem = 0,
    SCPresenterOverlayAlertSettingNever = 1,
    SCPresenterOverlayAlertSettingAlways = 2,
};

typedef NS_ENUM(NSInteger, SCStreamType) {
    SCStreamTypeWindow = 0,
    SCStreamTypeDisplay = 1,
};

typedef NS_ENUM(NSInteger, SCCaptureResolutionType) {
    SCCaptureResolutionAutomatic = 0,
    SCCaptureResolutionBest = 1,
    SCCaptureResolutionNominal = 2,
};

typedef NS_ENUM(NSInteger, SCCaptureDynamicRange) {
    SCCaptureDynamicRangeSDR = 0,
    SCCaptureDynamicRangeHDRLocalDisplay = 1,
    SCCaptureDynamicRangeHDRCanonicalDisplay = 2,
};

typedef NS_ENUM(NSInteger, SCStreamConfigurationPreset) {
    SCStreamConfigurationPresetCaptureHDRStreamLocalDisplay = 0,
    SCStreamConfigurationPresetCaptureHDRStreamCanonicalDisplay = 1,
    SCStreamConfigurationPresetCaptureHDRScreenshotLocalDisplay = 2,
    SCStreamConfigurationPresetCaptureHDRScreenshotCanonicalDisplay = 3,
    SCStreamConfigurationPresetCaptureHDRRecordingPreservedSDRHDR10 = 4,
};

@interface SCContentFilter : NSObject
@property (nonatomic, readonly) SCStreamType streamType;
@property (nonatomic, readonly) SCShareableContentStyle style;
@property (nonatomic, readonly) float pointPixelScale;
@property (nonatomic, readonly) CGRect contentRect;
@property (nonatomic, assign) BOOL includeMenuBar;
@property (nonnull, nonatomic, readonly) NSArray *includedDisplays;
@property (nonnull, nonatomic, readonly) NSArray *includedApplications;
@property (nonnull, nonatomic, readonly) NSArray *includedWindows;

- (instancetype)initWithDesktopIndependentWindow:(SCWindow *)window;
- (instancetype)initWithDisplay:(SCDisplay *)display
               excludingWindows:(NSArray *)excluded;
- (instancetype)initWithDisplay:(SCDisplay *)display
               includingWindows:(NSArray *)includedWindows;
- (instancetype)initWithDisplay:(SCDisplay *)display
          includingApplications:(NSArray *)applications
               exceptingWindows:(NSArray *)exceptingWindows;
- (instancetype)initWithDisplay:(SCDisplay *)display
          excludingApplications:(NSArray *)applications
               exceptingWindows:(NSArray *)exceptingWindows;
@end

@interface SCStreamConfiguration : NSObject
@property (nonatomic, assign) size_t width;
@property (nonatomic, assign) size_t height;
@property (nonatomic, assign) CMTime minimumFrameInterval;
@property (nonatomic, assign) OSType pixelFormat;
@property (nonatomic, assign) BOOL scalesToFit;
@property (nonatomic, assign) BOOL preservesAspectRatio;
@property (nonatomic, strong, nullable) NSString *streamName;
@property (nonatomic, assign) BOOL showsCursor;
@property (nonatomic, assign) BOOL showMouseClicks;
@property (nonatomic, assign) CGColorRef _Nullable backgroundColor;
@property (nonatomic, assign) CGRect sourceRect;
@property (nonatomic, assign) CGRect destinationRect;
@property (nonatomic, assign) NSInteger queueDepth;
@property (nonatomic, assign) CFStringRef _Nullable colorMatrix;
@property (nonatomic, assign) CFStringRef _Nullable colorSpaceName;
@property (nonatomic, assign) BOOL capturesAudio;
@property (nonatomic, assign) NSInteger sampleRate;
@property (nonatomic, assign) NSInteger channelCount;
@property (nonatomic, assign) BOOL excludesCurrentProcessAudio;
@property (nonatomic, assign) BOOL ignoreShadowsDisplay;
@property (nonatomic, assign) BOOL ignoreShadowsSingleWindow;
@property (nonatomic, assign) SCCaptureResolutionType captureResolution;
@property (nonatomic, assign) BOOL capturesShadowsOnly;
@property (nonatomic, assign) BOOL shouldBeOpaque;
@property (nonatomic, assign) BOOL ignoreGlobalClipDisplay;
@property (nonatomic, assign) BOOL ignoreGlobalClipSingleWindow;
@property (nonatomic, assign) SCPresenterOverlayAlertSetting presenterOverlayPrivacyAlertSetting;
@property (nonatomic, assign) BOOL includeChildWindows;
@property (nonatomic, assign) BOOL captureMicrophone;
@property (nonatomic, strong, nullable) NSString *microphoneCaptureDeviceID;
@property (nonatomic, assign) SCCaptureDynamicRange captureDynamicRange;

+ (instancetype)streamConfigurationWithPreset:(SCStreamConfigurationPreset)preset;
@end

@protocol SCStreamDelegate;
@protocol SCStreamOutput;

#ifdef NS_TYPED_ENUM
typedef NSString *SCStreamFrameInfo NS_TYPED_ENUM;
#else
typedef NSString *SCStreamFrameInfo;
#endif
extern SCStreamFrameInfo const SCStreamFrameInfoStatus;
extern SCStreamFrameInfo const SCStreamFrameInfoDisplayTime;
extern SCStreamFrameInfo const SCStreamFrameInfoScaleFactor;
extern SCStreamFrameInfo const SCStreamFrameInfoContentScale;
extern SCStreamFrameInfo const SCStreamFrameInfoContentRect;
extern SCStreamFrameInfo const SCStreamFrameInfoDirtyRects;
extern SCStreamFrameInfo const SCStreamFrameInfoScreenRect;
extern SCStreamFrameInfo const SCStreamFrameInfoBoundingRect;
extern SCStreamFrameInfo const SCStreamFrameInfoPresenterOverlayContentRect;

@interface SCStream : NSObject
@property (nonatomic, readonly, nullable) CMClockRef synchronizationClock;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)initWithFilter:(SCContentFilter *)contentFilter
                 configuration:(SCStreamConfiguration *)streamConfig
                      delegate:(id<SCStreamDelegate> _Nullable)delegate;

- (BOOL)addStreamOutput:(id<SCStreamOutput>)output
                   type:(SCStreamOutputType)type
     sampleHandlerQueue:(dispatch_queue_t _Nullable)sampleHandlerQueue
                  error:(NSError **)error;
- (BOOL)removeStreamOutput:(id<SCStreamOutput>)output
                      type:(SCStreamOutputType)type
                     error:(NSError **)error;

- (void)updateContentFilter:(SCContentFilter *)contentFilter
          completionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler;
- (void)updateConfiguration:(SCStreamConfiguration *)streamConfig
          completionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler;
- (void)startCaptureWithCompletionHandler:
    (nullable void (^)(NSError *_Nullable error))completionHandler;
- (void)stopCaptureWithCompletionHandler:
    (nullable void (^)(NSError *_Nullable error))completionHandler;
@end

@protocol SCStreamOutput <NSObject>
@optional
- (void)stream:(SCStream *)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type;
@end

@protocol SCStreamDelegate <NSObject>
@optional
- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error;
- (void)outputVideoEffectDidStartForStream:(SCStream *)stream;
- (void)outputVideoEffectDidStopForStream:(SCStream *)stream;
- (void)streamDidBecomeActive:(SCStream *)stream;
- (void)streamDidBecomeInactive:(SCStream *)stream;
@end

NS_ASSUME_NONNULL_END

#endif /* SCREENCAPTUREKIT_SCSTREAM_H */
