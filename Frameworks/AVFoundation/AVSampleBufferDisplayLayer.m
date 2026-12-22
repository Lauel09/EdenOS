/* SPDX-License-Identifier: MPL-2.0 */
/* AVSampleBufferDisplayLayer, AVSampleBufferAudioRenderer, and
 * AVSampleBufferRenderSynchronizer matching macOS AVFoundation semantics. */

#import <AVFoundation/AVSampleBufferDisplayLayer.h>
#import <AVFoundation/AVMediaFormat.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreVideo/CVPixelBufferIOSurface.h>
#import <IOSurface/IOSurface.h>
#include <pthread.h>

static void sbdl_init_recursive_mutex(pthread_mutex_t *mtx) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(mtx, &attr);
    pthread_mutexattr_destroy(&attr);
}

@protocol AVSampleBufferRendererInternal <NSObject>
@optional
- (void)_setSynchronizerTimebase:(CMTimebaseRef)timebase;
@end

/* ========================================================================
 * AVSampleBufferDisplayLayer
 * ======================================================================== */

@interface AVSampleBufferDisplayLayer () <AVSampleBufferRendererInternal>
@end

@implementation AVSampleBufferDisplayLayer {
    pthread_mutex_t _lock;
    CMTimebaseRef _internalTimebase;
    CMTimebaseRef _controlTimebase;
    CMTimebaseRef _syncTimebase;
    AVLayerVideoGravity _videoGravity;
    AVQueuedSampleBufferRenderingStatus _status;
    NSError *_error;
    BOOL _readyForMoreMediaData;
    BOOL _requiresFlushToResumeDecoding;
    BOOL _hasSufficientMediaData;
    BOOL _preventsCapture;
    BOOL _preventsDisplaySleep;
    NSMutableArray *_sampleQueue;
    BOOL _requestingMediaData;
    dispatch_queue_t _mediaDataQueue;
    void (^_mediaDataBlock)(void);
}

- (instancetype)init {
    self = [super init];
    if (self) {
        sbdl_init_recursive_mutex(&_lock);
        CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &_internalTimebase);
        _controlTimebase = NULL;
        _syncTimebase = NULL;
        _videoGravity = AVLayerVideoGravityResizeAspect;
        _status = AVQueuedSampleBufferRenderingStatusUnknown;
        _error = nil;
        _readyForMoreMediaData = YES;
        _requiresFlushToResumeDecoding = NO;
        _hasSufficientMediaData = NO;
        _preventsCapture = NO;
        _preventsDisplaySleep = YES;
        _sampleQueue = [[NSMutableArray alloc] init];
        _requestingMediaData = NO;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataBlock = nil;
    _mediaDataQueue = nil;
    [_sampleQueue removeAllObjects];
    if (_controlTimebase) { CFRelease(_controlTimebase); _controlTimebase = NULL; }
    if (_syncTimebase) { CFRelease(_syncTimebase); _syncTimebase = NULL; }
    if (_internalTimebase) { CFRelease(_internalTimebase); _internalTimebase = NULL; }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (CMTimebaseRef)controlTimebase {
    pthread_mutex_lock(&_lock);
    CMTimebaseRef tb = _controlTimebase;
    pthread_mutex_unlock(&_lock);
    return tb;
}

- (void)setControlTimebase:(CMTimebaseRef)controlTimebase {
    pthread_mutex_lock(&_lock);
    if (_controlTimebase != controlTimebase) {
        if (_controlTimebase) CFRelease(_controlTimebase);
        _controlTimebase = controlTimebase ? (CMTimebaseRef)(uintptr_t)CFRetain(controlTimebase) : NULL;
    }
    pthread_mutex_unlock(&_lock);
}

- (void)_setSynchronizerTimebase:(CMTimebaseRef)timebase {
    pthread_mutex_lock(&_lock);
    if (_syncTimebase != timebase) {
        if (_syncTimebase) CFRelease(_syncTimebase);
        _syncTimebase = timebase ? (CMTimebaseRef)(uintptr_t)CFRetain(timebase) : NULL;
    }
    pthread_mutex_unlock(&_lock);
}

- (CMTimebaseRef)timebase {
    pthread_mutex_lock(&_lock);
    CMTimebaseRef tb = _syncTimebase ?: (_controlTimebase ?: _internalTimebase);
    pthread_mutex_unlock(&_lock);
    return tb;
}

- (AVLayerVideoGravity)videoGravity {
    pthread_mutex_lock(&_lock);
    AVLayerVideoGravity g = _videoGravity ?: AVLayerVideoGravityResizeAspect;
    pthread_mutex_unlock(&_lock);
    return g;
}

- (void)setVideoGravity:(AVLayerVideoGravity)videoGravity {
    pthread_mutex_lock(&_lock);
    _videoGravity = videoGravity ? [videoGravity copy] : AVLayerVideoGravityResizeAspect;
    pthread_mutex_unlock(&_lock);
    [self setNeedsDisplay];
}

- (AVQueuedSampleBufferRenderingStatus)status {
    pthread_mutex_lock(&_lock);
    AVQueuedSampleBufferRenderingStatus s = _status;
    pthread_mutex_unlock(&_lock);
    return s;
}

- (NSError *)error {
    pthread_mutex_lock(&_lock);
    NSError *e = _error;
    pthread_mutex_unlock(&_lock);
    return e;
}

- (BOOL)isReadyForMoreMediaData {
    pthread_mutex_lock(&_lock);
    BOOL r = _readyForMoreMediaData;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (BOOL)requiresFlushToResumeDecoding {
    pthread_mutex_lock(&_lock);
    BOOL r = _requiresFlushToResumeDecoding;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (BOOL)hasSufficientMediaDataForReliablePlaybackStart {
    pthread_mutex_lock(&_lock);
    BOOL r = _hasSufficientMediaData;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (BOOL)preventsCapture {
    pthread_mutex_lock(&_lock);
    BOOL v = _preventsCapture;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setPreventsCapture:(BOOL)preventsCapture {
    pthread_mutex_lock(&_lock);
    _preventsCapture = preventsCapture;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)preventsDisplaySleepDuringVideoPlayback {
    pthread_mutex_lock(&_lock);
    BOOL v = _preventsDisplaySleep;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setPreventsDisplaySleepDuringVideoPlayback:(BOOL)v {
    pthread_mutex_lock(&_lock);
    _preventsDisplaySleep = v;
    pthread_mutex_unlock(&_lock);
}

- (void)enqueueSampleBuffer:(CMSampleBufferRef)sampleBuffer {
    if (!sampleBuffer) return;
    CVImageBufferRef imgBuf = CMSampleBufferGetImageBuffer(sampleBuffer);
    IOSurfaceRef surf = NULL;
    if (imgBuf) {
        surf = CVPixelBufferGetIOSurface((CVPixelBufferRef)imgBuf);
    }

    pthread_mutex_lock(&_lock);
    if (_sampleQueue.count >= 64) {
        [_sampleQueue removeObjectAtIndex:0];
    }
    id wrapped = (__bridge id)sampleBuffer;
    if (wrapped) {
        [_sampleQueue addObject:wrapped];
    }
    _status = AVQueuedSampleBufferRenderingStatusRendering;
    _hasSufficientMediaData = YES;
    _requiresFlushToResumeDecoding = NO;
    pthread_mutex_unlock(&_lock);

    if (surf) {
        self.contents = (__bridge id)surf;
        [self setNeedsDisplay];
    }
}

- (void)flush {
    pthread_mutex_lock(&_lock);
    [_sampleQueue removeAllObjects];
    _hasSufficientMediaData = NO;
    _requiresFlushToResumeDecoding = NO;
    _readyForMoreMediaData = YES;
    pthread_mutex_unlock(&_lock);
}

- (void)flushAndRemoveImage {
    [self flush];
    self.contents = nil;
    [self setNeedsDisplay];
}

- (void)requestMediaDataWhenReadyOnQueue:(dispatch_queue_t)queue usingBlock:(void (^)(void))block {
    if (!queue || !block) {
        [NSException raise:NSInvalidArgumentException
                    format:@"requestMediaDataWhenReadyOnQueue:usingBlock: requires non-nil queue and block"];
        return;
    }
    pthread_mutex_lock(&_lock);
    _requestingMediaData = YES;
    _mediaDataQueue = queue;
    _mediaDataBlock = [block copy];
    BOOL ready = _readyForMoreMediaData;
    void (^copied)(void) = _mediaDataBlock;
    pthread_mutex_unlock(&_lock);

    if (ready && copied) {
        dispatch_async(queue, ^{
            pthread_mutex_lock(&self->_lock);
            BOOL still = self->_requestingMediaData && self->_readyForMoreMediaData;
            void (^cb)(void) = self->_mediaDataBlock;
            pthread_mutex_unlock(&self->_lock);
            if (still && cb) {
                cb();
            }
        });
    }
}

- (void)stopRequestingMediaData {
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataBlock = nil;
    _mediaDataQueue = nil;
    pthread_mutex_unlock(&_lock);
}

@end

/* ========================================================================
 * AVSampleBufferAudioRenderer
 * ======================================================================== */

@interface AVSampleBufferAudioRenderer () <AVSampleBufferRendererInternal>
@end

@implementation AVSampleBufferAudioRenderer {
    pthread_mutex_t _lock;
    CMTimebaseRef _internalTimebase;
    CMTimebaseRef _syncTimebase;
    AVQueuedSampleBufferRenderingStatus _status;
    NSError *_error;
    BOOL _readyForMoreMediaData;
    BOOL _hasSufficientMediaData;
    float _volume;
    BOOL _muted;
    NSString *_audioTimePitchAlgorithm;
    NSString *_audioOutputDeviceUniqueID;
    NSMutableArray *_sampleQueue;
    BOOL _requestingMediaData;
    dispatch_queue_t _mediaDataQueue;
    void (^_mediaDataBlock)(void);
}

- (instancetype)init {
    self = [super init];
    if (self) {
        sbdl_init_recursive_mutex(&_lock);
        CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &_internalTimebase);
        _syncTimebase = NULL;
        _status = AVQueuedSampleBufferRenderingStatusUnknown;
        _error = nil;
        _readyForMoreMediaData = YES;
        _hasSufficientMediaData = NO;
        _volume = 1.0f;
        _muted = NO;
        _sampleQueue = [[NSMutableArray alloc] init];
        _requestingMediaData = NO;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataBlock = nil;
    _mediaDataQueue = nil;
    [_sampleQueue removeAllObjects];
    if (_syncTimebase) { CFRelease(_syncTimebase); _syncTimebase = NULL; }
    if (_internalTimebase) { CFRelease(_internalTimebase); _internalTimebase = NULL; }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (void)_setSynchronizerTimebase:(CMTimebaseRef)timebase {
    pthread_mutex_lock(&_lock);
    if (_syncTimebase != timebase) {
        if (_syncTimebase) CFRelease(_syncTimebase);
        _syncTimebase = timebase ? (CMTimebaseRef)(uintptr_t)CFRetain(timebase) : NULL;
    }
    pthread_mutex_unlock(&_lock);
}

- (CMTimebaseRef)timebase {
    pthread_mutex_lock(&_lock);
    CMTimebaseRef tb = _syncTimebase ?: _internalTimebase;
    pthread_mutex_unlock(&_lock);
    return tb;
}

- (AVQueuedSampleBufferRenderingStatus)status {
    pthread_mutex_lock(&_lock);
    AVQueuedSampleBufferRenderingStatus s = _status;
    pthread_mutex_unlock(&_lock);
    return s;
}

- (NSError *)error {
    pthread_mutex_lock(&_lock);
    NSError *e = _error;
    pthread_mutex_unlock(&_lock);
    return e;
}

- (BOOL)isReadyForMoreMediaData {
    pthread_mutex_lock(&_lock);
    BOOL r = _readyForMoreMediaData;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (BOOL)hasSufficientMediaDataForReliablePlaybackStart {
    pthread_mutex_lock(&_lock);
    BOOL r = _hasSufficientMediaData;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (float)volume {
    pthread_mutex_lock(&_lock);
    float v = _volume;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setVolume:(float)volume {
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    pthread_mutex_lock(&_lock);
    _volume = volume;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)isMuted {
    pthread_mutex_lock(&_lock);
    BOOL m = _muted;
    pthread_mutex_unlock(&_lock);
    return m;
}

- (void)setMuted:(BOOL)muted {
    pthread_mutex_lock(&_lock);
    _muted = muted;
    pthread_mutex_unlock(&_lock);
}

- (NSString *)audioTimePitchAlgorithm {
    pthread_mutex_lock(&_lock);
    NSString *copy = [_audioTimePitchAlgorithm copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (void)setAudioTimePitchAlgorithm:(NSString *)alg {
    pthread_mutex_lock(&_lock);
    _audioTimePitchAlgorithm = [alg copy];
    pthread_mutex_unlock(&_lock);
}

- (NSString *)audioOutputDeviceUniqueID {
    pthread_mutex_lock(&_lock);
    NSString *copy = [_audioOutputDeviceUniqueID copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (void)setAudioOutputDeviceUniqueID:(NSString *)uid {
    pthread_mutex_lock(&_lock);
    _audioOutputDeviceUniqueID = [uid copy];
    pthread_mutex_unlock(&_lock);
}

- (void)enqueueSampleBuffer:(CMSampleBufferRef)sampleBuffer {
    if (!sampleBuffer) return;
    pthread_mutex_lock(&_lock);
    if (_sampleQueue.count >= 128) {
        [_sampleQueue removeObjectAtIndex:0];
    }
    id wrapped = (__bridge id)sampleBuffer;
    if (wrapped) {
        [_sampleQueue addObject:wrapped];
    }
    _status = AVQueuedSampleBufferRenderingStatusRendering;
    _hasSufficientMediaData = YES;
    pthread_mutex_unlock(&_lock);
}

- (void)flush {
    pthread_mutex_lock(&_lock);
    [_sampleQueue removeAllObjects];
    _hasSufficientMediaData = NO;
    _readyForMoreMediaData = YES;
    pthread_mutex_unlock(&_lock);
}

- (void)flushFromSourceTime:(CMTime)time completionHandler:(void (^)(BOOL flushSucceeded))completionHandler {
    BOOL succeeded = NO;
    pthread_mutex_lock(&_lock);
    if (_status != AVQueuedSampleBufferRenderingStatusFailed && CMTIME_IS_NUMERIC(time)) {
        CMTimebaseRef tb = _syncTimebase ?: _internalTimebase;
        CMTime curTime = tb ? CMTimebaseGetTime(tb) : kCMTimeInvalid;
        Float64 rate = tb ? CMTimebaseGetRate(tb) : 0.0;
        BOOL tooEarly = (rate != 0.0 && CMTIME_IS_NUMERIC(curTime) && CMTimeCompare(time, curTime) < 0);
        if (!tooEarly) {
            NSMutableArray *kept = [[NSMutableArray alloc] initWithCapacity:_sampleQueue.count];
            for (id item in _sampleQueue) {
                CMSampleBufferRef sbuf = (__bridge CMSampleBufferRef)item;
                CMTime pts = CMSampleBufferGetPresentationTimeStamp(sbuf);
                if (CMTIME_IS_NUMERIC(pts) && CMTimeCompare(pts, time) < 0) {
                    [kept addObject:item];
                }
            }
            [_sampleQueue setArray:kept];
            if (_sampleQueue.count == 0) {
                _hasSufficientMediaData = NO;
            }
            _readyForMoreMediaData = YES;
            succeeded = YES;
        }
    }
    pthread_mutex_unlock(&_lock);

    if (completionHandler) {
        void (^cb)(BOOL) = [completionHandler copy];
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
            cb(succeeded);
        });
    }
}

- (void)requestMediaDataWhenReadyOnQueue:(dispatch_queue_t)queue usingBlock:(void (^)(void))block {
    if (!queue || !block) {
        [NSException raise:NSInvalidArgumentException
                    format:@"requestMediaDataWhenReadyOnQueue:usingBlock: requires non-nil queue and block"];
        return;
    }
    pthread_mutex_lock(&_lock);
    _requestingMediaData = YES;
    _mediaDataQueue = queue;
    _mediaDataBlock = [block copy];
    BOOL ready = _readyForMoreMediaData;
    void (^copied)(void) = _mediaDataBlock;
    pthread_mutex_unlock(&_lock);

    if (ready && copied) {
        dispatch_async(queue, ^{
            pthread_mutex_lock(&self->_lock);
            BOOL still = self->_requestingMediaData && self->_readyForMoreMediaData;
            void (^cb)(void) = self->_mediaDataBlock;
            pthread_mutex_unlock(&self->_lock);
            if (still && cb) {
                cb();
            }
        });
    }
}

- (void)stopRequestingMediaData {
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataBlock = nil;
    _mediaDataQueue = nil;
    pthread_mutex_unlock(&_lock);
}

@end

/* ========================================================================
 * AVSampleBufferRenderSynchronizer
 * ======================================================================== */

@implementation AVSampleBufferRenderSynchronizer {
    pthread_mutex_t _lock;
    CMTimebaseRef _timebase;
    float _rate;
    BOOL _delaysRateChange;
    NSMutableArray *_renderers;
    NSMutableArray *_observers;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        sbdl_init_recursive_mutex(&_lock);
        CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &_timebase);
        if (_timebase) {
            CMTimebaseSetRateAndAnchorTime(_timebase, 0.0, kCMTimeZero, CMClockGetTime(CMClockGetHostTimeClock()));
        }
        _rate = 0.0f;
        _delaysRateChange = YES;
        _renderers = [[NSMutableArray alloc] init];
        _observers = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    for (id r in _renderers) {
        if ([r respondsToSelector:@selector(_setSynchronizerTimebase:)]) {
            [r _setSynchronizerTimebase:NULL];
        }
    }
    [_renderers removeAllObjects];
    [_observers removeAllObjects];
    if (_timebase) { CFRelease(_timebase); _timebase = NULL; }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (CMTimebaseRef)timebase {
    return _timebase;
}

- (float)rate {
    pthread_mutex_lock(&_lock);
    float r = _rate;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (void)setRate:(float)rate {
    [self setRate:rate time:kCMTimeInvalid];
}

- (CMTime)currentTime {
    if (_timebase) {
        CMTime t = CMTimebaseGetTime(_timebase);
        if (CMTIME_IS_NUMERIC(t)) return t;
    }
    return kCMTimeZero;
}

- (void)setRate:(float)rate time:(CMTime)time {
    [self setRate:rate time:time atHostTime:CMClockGetTime(CMClockGetHostTimeClock())];
}

- (void)setRate:(float)rate time:(CMTime)time atHostTime:(CMTime)hostTime {
    pthread_mutex_lock(&_lock);
    _rate = rate;
    if (_timebase) {
        CMTime anchor = CMTIME_IS_NUMERIC(time) ? time : CMTimebaseGetTime(_timebase);
        if (!CMTIME_IS_NUMERIC(anchor)) anchor = kCMTimeZero;
        CMTime host = CMTIME_IS_NUMERIC(hostTime) ? hostTime : CMClockGetTime(CMClockGetHostTimeClock());
        CMTimebaseSetRateAndAnchorTime(_timebase, (Float64)rate, anchor, host);
    }
    pthread_mutex_unlock(&_lock);
}

- (BOOL)delaysRateChangeUntilHasSufficientMediaData {
    pthread_mutex_lock(&_lock);
    BOOL d = _delaysRateChange;
    pthread_mutex_unlock(&_lock);
    return d;
}

- (void)setDelaysRateChangeUntilHasSufficientMediaData:(BOOL)d {
    pthread_mutex_lock(&_lock);
    _delaysRateChange = d;
    pthread_mutex_unlock(&_lock);
}

- (NSArray *)renderers {
    pthread_mutex_lock(&_lock);
    NSArray *copy = [_renderers copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (void)addRenderer:(id<AVQueuedSampleBufferRendering>)renderer {
    if (!renderer || ![renderer conformsToProtocol:@protocol(AVQueuedSampleBufferRendering)]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"*** -[AVSampleBufferRenderSynchronizer addRenderer:] invalid renderer"];
        return;
    }
    pthread_mutex_lock(&_lock);
    if (![_renderers containsObject:renderer]) {
        [_renderers addObject:renderer];
        if ([(id)renderer respondsToSelector:@selector(_setSynchronizerTimebase:)]) {
            [(id<AVSampleBufferRendererInternal>)renderer _setSynchronizerTimebase:_timebase];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (void)removeRenderer:(id<AVQueuedSampleBufferRendering>)renderer
                atTime:(CMTime)time
     completionHandler:(void (^)(BOOL didRemoveRenderer))completionHandler {
    (void)time;
    if (!renderer) {
        [NSException raise:NSInvalidArgumentException
                    format:@"*** -[AVSampleBufferRenderSynchronizer removeRenderer:atTime:completionHandler:] invalid renderer"];
        return;
    }
    pthread_mutex_lock(&_lock);
    BOOL found = [_renderers containsObject:renderer];
    if (!found) {
        pthread_mutex_unlock(&_lock);
        [NSException raise:NSInvalidArgumentException
                    format:@"*** -[AVSampleBufferRenderSynchronizer removeRenderer:atTime:completionHandler:] invalid renderer"];
        return;
    }
    [_renderers removeObject:renderer];
    if ([(id)renderer respondsToSelector:@selector(_setSynchronizerTimebase:)]) {
        [(id<AVSampleBufferRendererInternal>)renderer _setSynchronizerTimebase:NULL];
    }
    pthread_mutex_unlock(&_lock);
    if (completionHandler) {
        completionHandler(YES);
    }
}

- (id)addPeriodicTimeObserverForInterval:(CMTime)interval
                                   queue:(dispatch_queue_t)queue
                              usingBlock:(void (^)(CMTime time))block {
    (void)interval;
    (void)queue;
    if (!block) return nil;
    NSObject *token = [[NSObject alloc] init];
    pthread_mutex_lock(&_lock);
    [_observers addObject:token];
    pthread_mutex_unlock(&_lock);
    return token;
}

- (id)addBoundaryTimeObserverForTimes:(NSArray *)times
                                queue:(dispatch_queue_t)queue
                           usingBlock:(void (^)(void))block {
    (void)times;
    (void)queue;
    if (!block) return nil;
    NSObject *token = [[NSObject alloc] init];
    pthread_mutex_lock(&_lock);
    [_observers addObject:token];
    pthread_mutex_unlock(&_lock);
    return token;
}

- (void)removeTimeObserver:(id)observer {
    if (!observer) return;
    pthread_mutex_lock(&_lock);
    [_observers removeObject:observer];
    pthread_mutex_unlock(&_lock);
}

@end
