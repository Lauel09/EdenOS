/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVSAMPLEBUFFERDISPLAYLAYER_H
#define EDEN_AVFOUNDATION_AVSAMPLEBUFFERDISPLAYLAYER_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <QuartzCore/CALayer.h>
#import <dispatch/dispatch.h>
#import <AVFoundation/AVPlayerLayer.h>

typedef NS_ENUM(NSInteger, AVQueuedSampleBufferRenderingStatus) {
    AVQueuedSampleBufferRenderingStatusUnknown   = 0,
    AVQueuedSampleBufferRenderingStatusRendering = 1,
    AVQueuedSampleBufferRenderingStatusFailed    = 2
};

@protocol AVQueuedSampleBufferRendering <NSObject>

@property (nonatomic, readonly) CMTimebaseRef timebase;
@property (nonatomic, readonly, getter=isReadyForMoreMediaData) BOOL readyForMoreMediaData;
@property (nonatomic, readonly) BOOL hasSufficientMediaDataForReliablePlaybackStart;

- (void)enqueueSampleBuffer:(CMSampleBufferRef)sampleBuffer;
- (void)flush;
- (void)requestMediaDataWhenReadyOnQueue:(dispatch_queue_t)queue usingBlock:(void (^)(void))block;
- (void)stopRequestingMediaData;

@end

@interface AVSampleBufferDisplayLayer : CALayer <AVQueuedSampleBufferRendering>

@property (nonatomic) CMTimebaseRef controlTimebase;
@property (copy) AVLayerVideoGravity videoGravity;
@property (nonatomic, readonly) AVQueuedSampleBufferRenderingStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic, readonly) BOOL requiresFlushToResumeDecoding;
@property (nonatomic) BOOL preventsCapture;
@property (nonatomic) BOOL preventsDisplaySleepDuringVideoPlayback;

- (void)flushAndRemoveImage;

@end

@interface AVSampleBufferAudioRenderer : NSObject <AVQueuedSampleBufferRendering>

@property (nonatomic, readonly) AVQueuedSampleBufferRenderingStatus status;
@property (nonatomic, readonly) NSError *error;
@property (nonatomic) float volume;
@property (nonatomic, getter=isMuted) BOOL muted;
@property (nonatomic, copy) NSString *audioTimePitchAlgorithm;
@property (nonatomic, copy) NSString *audioOutputDeviceUniqueID;

- (void)flushFromSourceTime:(CMTime)time completionHandler:(void (^)(BOOL flushSucceeded))completionHandler;

@end

@interface AVSampleBufferRenderSynchronizer : NSObject

@property (nonatomic, readonly) CMTimebaseRef timebase;
@property (nonatomic) float rate;
@property (nonatomic, readonly) NSArray *renderers;
@property (nonatomic) BOOL delaysRateChangeUntilHasSufficientMediaData;

- (CMTime)currentTime;
- (void)setRate:(float)rate time:(CMTime)time;
- (void)setRate:(float)rate time:(CMTime)time atHostTime:(CMTime)hostTime;

- (void)addRenderer:(id<AVQueuedSampleBufferRendering>)renderer;
- (void)removeRenderer:(id<AVQueuedSampleBufferRendering>)renderer
                atTime:(CMTime)time
     completionHandler:(void (^)(BOOL didRemoveRenderer))completionHandler;

- (id)addPeriodicTimeObserverForInterval:(CMTime)interval
                                   queue:(dispatch_queue_t)queue
                              usingBlock:(void (^)(CMTime time))block;
- (id)addBoundaryTimeObserverForTimes:(NSArray *)times
                                queue:(dispatch_queue_t)queue
                           usingBlock:(void (^)(void))block;
- (void)removeTimeObserver:(id)observer;

@end

#endif /* EDEN_AVFOUNDATION_AVSAMPLEBUFFERDISPLAYLAYER_H */
