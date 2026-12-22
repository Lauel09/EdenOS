/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVCAPTURESESSION_H
#define EDEN_AVFOUNDATION_AVCAPTURESESSION_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <dispatch/dispatch.h>
#import <AVFoundation/AVMediaFormat.h>
#import <AVFoundation/AVCaptureDevice.h>

typedef NSString *AVCaptureSessionPreset;

AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetPhoto;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetHigh;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetMedium;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetLow;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPreset352x288;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPreset640x480;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPreset1280x720;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPreset1920x1080;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPreset3840x2160;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetiFrame960x540;
AVF_EXPORT AVCaptureSessionPreset const AVCaptureSessionPresetiFrame1280x720;

AVF_EXPORT NSNotificationName const AVCaptureSessionRuntimeErrorNotification;
AVF_EXPORT NSString *const AVCaptureSessionErrorKey;
AVF_EXPORT NSNotificationName const AVCaptureSessionDidStartRunningNotification;
AVF_EXPORT NSNotificationName const AVCaptureSessionDidStopRunningNotification;

@class AVCaptureInput;
@class AVCaptureOutput;
@class AVCaptureSession;

@interface AVCaptureInputPort : NSObject

@property (nonatomic, readonly, weak) AVCaptureInput *input;
@property (nonatomic, readonly) AVMediaType mediaType;
@property (nonatomic, readonly) CMFormatDescriptionRef formatDescription;
@property (nonatomic, getter=isEnabled) BOOL enabled;

@end

@interface AVCaptureInput : NSObject

@property (nonatomic, readonly) NSArray *ports;

@end

@interface AVCaptureDeviceInput : AVCaptureInput

+ (instancetype)deviceInputWithDevice:(AVCaptureDevice *)device error:(NSError **)outError;
- (instancetype)initWithDevice:(AVCaptureDevice *)device error:(NSError **)outError;

@property (nonatomic, readonly) AVCaptureDevice *device;

@end

@interface AVCaptureConnection : NSObject

@property (nonatomic, readonly) NSArray *inputPorts;
@property (nonatomic, readonly, weak) AVCaptureOutput *output;
@property (nonatomic, getter=isEnabled) BOOL enabled;
@property (nonatomic, readonly, getter=isActive) BOOL active;
@property (nonatomic) CMTime videoMinFrameDuration;
@property (nonatomic) CMTime videoMaxFrameDuration;

@end

@interface AVCaptureOutput : NSObject

@property (nonatomic, readonly) NSArray *connections;

- (AVCaptureConnection *)connectionWithMediaType:(AVMediaType)mediaType;

@end

@protocol AVCaptureAudioDataOutputSampleBufferDelegate <NSObject>
@optional
- (void)captureOutput:(AVCaptureOutput *)output
didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
       fromConnection:(AVCaptureConnection *)connection;
@end

@interface AVCaptureAudioDataOutput : AVCaptureOutput

- (void)setSampleBufferDelegate:(id<AVCaptureAudioDataOutputSampleBufferDelegate>)sampleBufferDelegate
                          queue:(dispatch_queue_t)sampleBufferCallbackQueue;

@property (nonatomic, readonly, weak) id<AVCaptureAudioDataOutputSampleBufferDelegate> sampleBufferDelegate;
@property (nonatomic, readonly) dispatch_queue_t sampleBufferCallbackQueue;
@property (nonatomic, copy) NSDictionary *audioSettings;

- (NSDictionary *)recommendedAudioSettingsForAssetWriterWithOutputFileType:(NSString *)outputFileType;

@end

@protocol AVCaptureVideoDataOutputSampleBufferDelegate <NSObject>
@optional
- (void)captureOutput:(AVCaptureOutput *)output
didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
       fromConnection:(AVCaptureConnection *)connection;
- (void)captureOutput:(AVCaptureOutput *)output
  didDropSampleBuffer:(CMSampleBufferRef)sampleBuffer
       fromConnection:(AVCaptureConnection *)connection;
@end

@interface AVCaptureVideoDataOutput : AVCaptureOutput

- (void)setSampleBufferDelegate:(id<AVCaptureVideoDataOutputSampleBufferDelegate>)sampleBufferDelegate
                          queue:(dispatch_queue_t)sampleBufferCallbackQueue;

@property (nonatomic, readonly, weak) id<AVCaptureVideoDataOutputSampleBufferDelegate> sampleBufferDelegate;
@property (nonatomic, readonly) dispatch_queue_t sampleBufferCallbackQueue;
@property (nonatomic, copy) NSDictionary *videoSettings;
@property (nonatomic) BOOL alwaysDiscardsLateVideoFrames;
@property (nonatomic, readonly) NSArray *availableVideoCVPixelFormatTypes;

@end

@interface AVCaptureSession : NSObject

@property (nonatomic, copy) AVCaptureSessionPreset sessionPreset;
- (BOOL)canSetSessionPreset:(AVCaptureSessionPreset)preset;

@property (nonatomic, readonly) NSArray *inputs;
@property (nonatomic, readonly) NSArray *outputs;

- (BOOL)canAddInput:(AVCaptureInput *)input;
- (void)addInput:(AVCaptureInput *)input;
- (void)removeInput:(AVCaptureInput *)input;

- (BOOL)canAddOutput:(AVCaptureOutput *)output;
- (void)addOutput:(AVCaptureOutput *)output;
- (void)removeOutput:(AVCaptureOutput *)output;

- (void)beginConfiguration;
- (void)commitConfiguration;

- (void)startRunning;
- (void)stopRunning;
@property (nonatomic, readonly, getter=isRunning) BOOL running;

@end

#endif /* EDEN_AVFOUNDATION_AVCAPTURESESSION_H */
