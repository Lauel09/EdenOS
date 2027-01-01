/* SPDX-License-Identifier: MPL-2.0 */
/* AVSampleBufferDisplayLayer, AVSampleBufferAudioRenderer, and
 * AVSampleBufferRenderSynchronizer matching macOS AVFoundation semantics. */

#import <AVFoundation/AVSampleBufferDisplayLayer.h>
#import <AVFoundation/AVMediaFormat.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreVideo/CVDisplayLink.h>
#import <CoreVideo/CVPixelBufferIOSurface.h>
#import <VideoToolbox/VideoToolbox.h>
#import <IOSurface/IOSurface.h>
#include <pthread.h>
#include <string.h>

#define SBDL_QUEUE_HIGH_WATERMARK 16
#define SBDL_QUEUE_LOW_WATERMARK  8
#define SBDL_QUEUE_MAX_CAPACITY   64
#define SBDL_FALLBACK_TICK_NS     8333333ULL /* ~120 Hz headless fallback */

static void sbdl_init_recursive_mutex(pthread_mutex_t *mtx) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(mtx, &attr);
    pthread_mutexattr_destroy(&attr);
}

static BOOL sbdl_sample_display_immediately(CMSampleBufferRef sb) {
    CFArrayRef atts = CMSampleBufferGetSampleAttachmentsArray(sb, false);
    if (!atts || CFArrayGetCount(atts) <= 0) return NO;
    CFTypeRef first = CFArrayGetValueAtIndex(atts, 0);
    if (!first || CFGetTypeID(first) != CFDictionaryGetTypeID()) return NO;
    CFTypeRef val = CFDictionaryGetValue((CFDictionaryRef)first,
                                         kCMSampleAttachmentKey_DisplayImmediately);
    return (val == kCFBooleanTrue) ? YES : NO;
}

static void sbdl_copy_cv_color_attachments(CVPixelBufferRef src, CVPixelBufferRef dst) {
    CFStringRef kMatrix = kCVImageBufferYCbCrMatrixKey;
    CFStringRef kPrim = kCVImageBufferColorPrimariesKey;
    CFStringRef kTrc = kCVImageBufferTransferFunctionKey;
    CFStringRef list[3] = { kMatrix, kPrim, kTrc };
    for (int i = 0; i < 3; i++) {
        CFTypeRef v = CVBufferGetAttachment(src, list[i], NULL);
        if (v) {
            CVBufferSetAttachment(dst, list[i], v, kCVAttachmentMode_ShouldPropagate);
        }
    }
}

static CVPixelBufferPoolRef sbdl_create_iosurface_pool(size_t w, size_t h, OSType pf) {
    if (w == 0 || h == 0) return NULL;
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!attrs) return NULL;

    int32_t iw = (int32_t)w;
    int32_t ih = (int32_t)h;
    int32_t ipf = (int32_t)pf;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef npf = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ipf);
    CFDictionaryRef ioProps = CFDictionaryCreate(
        kCFAllocatorDefault, NULL, NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    if (nw) { CFDictionarySetValue(attrs, kCVPixelBufferWidthKey, nw); CFRelease(nw); }
    if (nh) { CFDictionarySetValue(attrs, kCVPixelBufferHeightKey, nh); CFRelease(nh); }
    if (npf) { CFDictionarySetValue(attrs, kCVPixelBufferPixelFormatTypeKey, npf); CFRelease(npf); }
    if (ioProps) { CFDictionarySetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps); CFRelease(ioProps); }

    CVPixelBufferPoolRef pool = NULL;
    (void)CVPixelBufferPoolCreate(kCFAllocatorDefault, NULL, attrs, &pool);
    CFRelease(attrs);
    return pool;
}

static BOOL sbdl_copy_pixel_buffer_planes(CVPixelBufferRef src, CVPixelBufferRef dst) {
    if (!src || !dst) return NO;
    if (CVPixelBufferLockBaseAddress(src, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        return NO;
    }
    if (CVPixelBufferLockBaseAddress(dst, 0) != kCVReturnSuccess) {
        CVPixelBufferUnlockBaseAddress(src, kCVPixelBufferLock_ReadOnly);
        return NO;
    }

    BOOL ok = YES;
    if (CVPixelBufferIsPlanar(src) && CVPixelBufferIsPlanar(dst)) {
        size_t planes = CVPixelBufferGetPlaneCount(src);
        size_t dstPlanes = CVPixelBufferGetPlaneCount(dst);
        if (dstPlanes < planes) planes = dstPlanes;
        for (size_t p = 0; p < planes; p++) {
            const uint8_t *sp = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(src, p);
            uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dst, p);
            size_t sbpr = CVPixelBufferGetBytesPerRowOfPlane(src, p);
            size_t dbpr = CVPixelBufferGetBytesPerRowOfPlane(dst, p);
            size_t sh = CVPixelBufferGetHeightOfPlane(src, p);
            size_t dh = CVPixelBufferGetHeightOfPlane(dst, p);
            size_t copyH = (sh < dh) ? sh : dh;
            size_t copyBpr = (sbpr < dbpr) ? sbpr : dbpr;
            if (!sp || !dp || copyBpr == 0 || copyH == 0) {
                ok = NO;
                break;
            }
            for (size_t y = 0; y < copyH; y++) {
                memcpy(dp + y * dbpr, sp + y * sbpr, copyBpr);
            }
        }
    } else if (!CVPixelBufferIsPlanar(src) && !CVPixelBufferIsPlanar(dst)) {
        const uint8_t *sp = (const uint8_t *)CVPixelBufferGetBaseAddress(src);
        uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddress(dst);
        size_t sbpr = CVPixelBufferGetBytesPerRow(src);
        size_t dbpr = CVPixelBufferGetBytesPerRow(dst);
        size_t sh = CVPixelBufferGetHeight(src);
        size_t dh = CVPixelBufferGetHeight(dst);
        size_t copyH = (sh < dh) ? sh : dh;
        size_t copyBpr = (sbpr < dbpr) ? sbpr : dbpr;
        if (!sp || !dp || copyBpr == 0 || copyH == 0) {
            ok = NO;
        } else {
            for (size_t y = 0; y < copyH; y++) {
                memcpy(dp + y * dbpr, sp + y * sbpr, copyBpr);
            }
        }
    } else {
        ok = NO;
    }

    CVPixelBufferUnlockBaseAddress(dst, 0);
    CVPixelBufferUnlockBaseAddress(src, kCVPixelBufferLock_ReadOnly);
    if (ok) {
        sbdl_copy_cv_color_attachments(src, dst);
    }
    return ok;
}

@interface _SBDLQueuedFrame : NSObject {
@public
    CVPixelBufferRef _pixelBuffer;
    IOSurfaceRef _surface;
    CMTime _pts;
    CMTime _duration;
    BOOL _displayImmediately;
    uint64_t _order;
}
- (instancetype)initWithPixelBuffer:(CVPixelBufferRef)pb
                            surface:(IOSurfaceRef)surf
                                pts:(CMTime)pts
                           duration:(CMTime)dur
                 displayImmediately:(BOOL)immediate
                              order:(uint64_t)order;
@end

@implementation _SBDLQueuedFrame
- (instancetype)initWithPixelBuffer:(CVPixelBufferRef)pb
                            surface:(IOSurfaceRef)surf
                                pts:(CMTime)pts
                           duration:(CMTime)dur
                 displayImmediately:(BOOL)immediate
                              order:(uint64_t)order {
    self = [super init];
    if (self) {
        _pixelBuffer = pb ? CVPixelBufferRetain(pb) : NULL;
        _surface = surf ? (IOSurfaceRef)(uintptr_t)CFRetain(surf) : NULL;
        _pts = pts;
        _duration = dur;
        _displayImmediately = immediate;
        _order = order;
    }
    return self;
}
- (void)dealloc {
    if (_surface) { CFRelease(_surface); _surface = NULL; }
    if (_pixelBuffer) { CVPixelBufferRelease(_pixelBuffer); _pixelBuffer = NULL; }
}
@end

@protocol AVSampleBufferRendererInternal <NSObject>
@optional
- (void)_setSynchronizerTimebase:(CMTimebaseRef)timebase;
@end

/* ========================================================================
 * AVSampleBufferDisplayLayer
 * ======================================================================== */

static char sbdlFallbackQueueKey;

@interface _SBDLDisplayLinkTarget : NSObject {
@public
    __weak AVSampleBufferDisplayLayer *_layer;
}
- (instancetype)initWithLayer:(AVSampleBufferDisplayLayer *)layer;
@end

@implementation _SBDLDisplayLinkTarget
- (instancetype)initWithLayer:(AVSampleBufferDisplayLayer *)layer {
    self = [super init];
    if (self) {
        _layer = layer;
    }
    return self;
}
@end

@interface AVSampleBufferDisplayLayer () <AVSampleBufferRendererInternal>
- (void)_pumpDisplayQueue;
@end

static CVReturn sbdl_display_link_cb(CVDisplayLinkRef link,
                                     const CVTimeStamp *inNow,
                                     const CVTimeStamp *inOut,
                                     CVOptionFlags flagsIn,
                                     CVOptionFlags *flagsOut,
                                     void *ctx) {
    (void)link;
    (void)inNow;
    (void)inOut;
    (void)flagsIn;
    (void)flagsOut;
    _SBDLDisplayLinkTarget *target = (__bridge _SBDLDisplayLinkTarget *)ctx;
    AVSampleBufferDisplayLayer *layer = target ? target->_layer : nil;
    if (layer) {
        @autoreleasepool {
            [layer _pumpDisplayQueue];
        }
    }
    return kCVReturnSuccess;
}

@implementation AVSampleBufferDisplayLayer {
    pthread_mutex_t _lock;
    CMTimebaseRef _internalTimebase;
    CMTimebaseRef _controlTimebase;
    CMTimebaseRef _syncTimebase;
    BOOL _internalTimebaseAnchored;
    AVLayerVideoGravity _videoGravity;
    AVQueuedSampleBufferRenderingStatus _status;
    NSError *_error;
    BOOL _readyForMoreMediaData;
    BOOL _requiresFlushToResumeDecoding;
    BOOL _hasSufficientMediaData;
    BOOL _preventsCapture;
    BOOL _preventsDisplaySleep;
    NSMutableArray *_frameQueue;
    uint64_t _enqueueOrder;
    uint64_t _flushGeneration;
    BOOL _requestingMediaData;
    BOOL _mediaDataDispatchPending;
    dispatch_queue_t _mediaDataQueue;
    void (^_mediaDataBlock)(void);

    /* Compressed-sample VideoToolbox decoder (#363) */
    VTDecompressionSessionRef _vtSession;
    /* Heap CVPixelBuffer -> IOSurface upload pool (#363) */
    CVPixelBufferPoolRef _uploadPool;
    size_t _uploadW;
    size_t _uploadH;
    OSType _uploadPF;

    /* Pacing timer (#362) */
    CVDisplayLinkRef _displayLink;
    void *_displayLinkTarget;
    dispatch_queue_t _fallbackQueue;
    dispatch_source_t _fallbackTimer;
    BOOL _pacerRunning;
    IOSurfaceRef _displayedSurface;
    CVPixelBufferRef _displayedPixelBuffer;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        sbdl_init_recursive_mutex(&_lock);
        CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, CMClockGetHostTimeClock(), &_internalTimebase);
        _controlTimebase = NULL;
        _syncTimebase = NULL;
        _internalTimebaseAnchored = NO;
        _videoGravity = AVLayerVideoGravityResizeAspect;
        _status = AVQueuedSampleBufferRenderingStatusUnknown;
        _error = nil;
        _readyForMoreMediaData = YES;
        _requiresFlushToResumeDecoding = NO;
        _hasSufficientMediaData = NO;
        _preventsCapture = NO;
        _preventsDisplaySleep = YES;
        _frameQueue = [[NSMutableArray alloc] init];
        _enqueueOrder = 0;
        _flushGeneration = 0;
        _requestingMediaData = NO;
        _mediaDataDispatchPending = NO;
        _vtSession = NULL;
        _uploadPool = NULL;
        _uploadW = 0;
        _uploadH = 0;
        _uploadPF = 0;
        _displayLink = NULL;
        _displayLinkTarget = NULL;
        _fallbackQueue = NULL;
        _fallbackTimer = NULL;
        _pacerRunning = NO;
        _displayedSurface = NULL;
        _displayedPixelBuffer = NULL;
    }
    return self;
}

- (void)_detachPacerLocked:(CVDisplayLinkRef *)outDL
                    target:(void **)outTarget
                     timer:(dispatch_source_t *)outTimer
                     queue:(dispatch_queue_t *)outQueue {
    _pacerRunning = NO;
    if (outDL) *outDL = _displayLink;
    _displayLink = NULL;
    if (outTarget) *outTarget = _displayLinkTarget;
    _displayLinkTarget = NULL;
    if (outTimer) *outTimer = _fallbackTimer;
    _fallbackTimer = NULL;
    if (outQueue) *outQueue = _fallbackQueue;
    _fallbackQueue = NULL;
}

- (void)_finishStoppingPacerDL:(CVDisplayLinkRef)dl
                        target:(void *)target
                         timer:(dispatch_source_t)timer
                         queue:(dispatch_queue_t)fqueue {
    if (dl) {
        CVDisplayLinkStop(dl);
        CVDisplayLinkRelease(dl);
    }
    if (target) {
        CFRelease(target);
    }
    if (timer) {
        dispatch_source_cancel(timer);
        if (fqueue && dispatch_get_specific(&sbdlFallbackQueueKey) != (__bridge void *)self) {
            dispatch_sync(fqueue, ^{});
        }
    }
}

- (void)_stopPacer {
    CVDisplayLinkRef dl = NULL;
    void *target = NULL;
    dispatch_source_t timer = NULL;
    dispatch_queue_t fqueue = NULL;

    pthread_mutex_lock(&_lock);
    [self _detachPacerLocked:&dl target:&target timer:&timer queue:&fqueue];
    pthread_mutex_unlock(&_lock);

    [self _finishStoppingPacerDL:dl target:target timer:timer queue:fqueue];
}

- (void)_ensurePacerRunningLocked {
    if (_pacerRunning) return;
    CVDisplayLinkRef dl = NULL;
    if (CVDisplayLinkCreateWithActiveCGDisplays(&dl) == kCVReturnSuccess && dl != NULL) {
        _SBDLDisplayLinkTarget *targetObj = [[_SBDLDisplayLinkTarget alloc] initWithLayer:self];
        void *targetPtr = (__bridge_retained void *)targetObj;
        if (CVDisplayLinkSetOutputCallback(dl, sbdl_display_link_cb, targetPtr) == kCVReturnSuccess &&
            CVDisplayLinkStart(dl) == kCVReturnSuccess) {
            _displayLink = dl;
            _displayLinkTarget = targetPtr;
            _pacerRunning = YES;
            return;
        }
        CVDisplayLinkRelease(dl);
        CFRelease(targetPtr);
    }

    if (!_fallbackQueue) {
        _fallbackQueue = dispatch_queue_create("org.edenos.AVSampleBufferDisplayLayer.pacer",
                                               DISPATCH_QUEUE_SERIAL);
        if (_fallbackQueue) {
            dispatch_queue_set_specific(_fallbackQueue, &sbdlFallbackQueueKey,
                                        (__bridge void *)self, NULL);
        }
    }
    if (_fallbackQueue) {
        dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, _fallbackQueue);
        if (t) {
            __weak AVSampleBufferDisplayLayer *weakSelf = self;
            dispatch_source_set_timer(t,
                                      dispatch_time(DISPATCH_TIME_NOW, (int64_t)SBDL_FALLBACK_TICK_NS),
                                      SBDL_FALLBACK_TICK_NS,
                                      1000000ULL);
            dispatch_source_set_event_handler(t, ^{
                AVSampleBufferDisplayLayer *strongSelf = weakSelf;
                if (strongSelf) {
                    @autoreleasepool {
                        [strongSelf _pumpDisplayQueue];
                    }
                }
            });
            _fallbackTimer = t;
            _pacerRunning = YES;
            dispatch_resume(t);
        }
    }
}

- (void)dealloc {
    [self _stopPacer];
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataDispatchPending = NO;
    _mediaDataBlock = nil;
    _mediaDataQueue = nil;
    [_frameQueue removeAllObjects];
    if (_vtSession) {
        VTDecompressionSessionInvalidate(_vtSession);
        CFRelease(_vtSession);
        _vtSession = NULL;
    }
    if (_uploadPool) { CVPixelBufferPoolRelease(_uploadPool); _uploadPool = NULL; }
    if (_displayedSurface) { CFRelease(_displayedSurface); _displayedSurface = NULL; }
    if (_displayedPixelBuffer) { CVPixelBufferRelease(_displayedPixelBuffer); _displayedPixelBuffer = NULL; }
    if (_controlTimebase) { CFRelease(_controlTimebase); _controlTimebase = NULL; }
    if (_syncTimebase) { CFRelease(_syncTimebase); _syncTimebase = NULL; }
    if (_internalTimebase) { CFRelease(_internalTimebase); _internalTimebase = NULL; }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (CMTimebaseRef)_activeTimebaseLocked {
    if (_controlTimebase) return _controlTimebase;
    if (_syncTimebase) return _syncTimebase;
    return _internalTimebase;
}

- (void)_scheduleMediaDataRequestIfNeededLocked:(dispatch_queue_t *)outQueue
                                          block:(void (^*)(void))outBlock {
    if (outQueue) *outQueue = nil;
    if (outBlock) *outBlock = nil;
    if (_requestingMediaData && _readyForMoreMediaData &&
        _mediaDataQueue && _mediaDataBlock && !_mediaDataDispatchPending) {
        _mediaDataDispatchPending = YES;
        if (outQueue) *outQueue = _mediaDataQueue;
        if (outBlock) *outBlock = _mediaDataBlock;
    }
}

- (void)_dispatchMediaDataRequestOnQueue:(dispatch_queue_t)queue
                                   block:(void (^)(void))block {
    if (!queue || !block) return;
    __weak AVSampleBufferDisplayLayer *weakSelf = self;
    dispatch_async(queue, ^{
        AVSampleBufferDisplayLayer *strongSelf = weakSelf;
        if (!strongSelf) return;
        void (^cb)(void) = nil;
        pthread_mutex_lock(&strongSelf->_lock);
        strongSelf->_mediaDataDispatchPending = NO;
        if (strongSelf->_requestingMediaData && strongSelf->_readyForMoreMediaData) {
            cb = strongSelf->_mediaDataBlock;
        }
        pthread_mutex_unlock(&strongSelf->_lock);
        if (cb) {
            cb();
        }
    });
}

- (CVPixelBufferRef)_copyHeapPixelBufferToIOSurfaceLocked:(CVPixelBufferRef)srcPB {
    if (!srcPB) return NULL;
    size_t w = CVPixelBufferGetWidth(srcPB);
    size_t h = CVPixelBufferGetHeight(srcPB);
    OSType pf = CVPixelBufferGetPixelFormatType(srcPB);
    if (w == 0 || h == 0) return NULL;

    if (!_uploadPool || _uploadW != w || _uploadH != h || _uploadPF != pf) {
        if (_uploadPool) {
            CVPixelBufferPoolRelease(_uploadPool);
            _uploadPool = NULL;
        }
        _uploadPool = sbdl_create_iosurface_pool(w, h, pf);
        _uploadW = w;
        _uploadH = h;
        _uploadPF = pf;
    }
    if (!_uploadPool) return NULL;

    CVPixelBufferRef dstPB = NULL;
    if (CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, _uploadPool, &dstPB) != kCVReturnSuccess ||
        !dstPB) {
        return NULL;
    }
    if (!sbdl_copy_pixel_buffer_planes(srcPB, dstPB)) {
        CVPixelBufferRelease(dstPB);
        return NULL;
    }
    return dstPB;
}

- (void)_insertFrameLocked:(_SBDLQueuedFrame *)frame {
    if (!frame) return;
    while (_frameQueue.count >= SBDL_QUEUE_MAX_CAPACITY) {
        [_frameQueue removeObjectAtIndex:0];
    }
    if (frame->_displayImmediately || !CMTIME_IS_NUMERIC(frame->_pts)) {
        [_frameQueue addObject:frame];
    } else {
        NSUInteger idx = _frameQueue.count;
        while (idx > 0) {
            _SBDLQueuedFrame *prev = _frameQueue[idx - 1];
            if (prev->_displayImmediately || !CMTIME_IS_NUMERIC(prev->_pts)) {
                break;
            }
            if (CMTimeCompare(prev->_pts, frame->_pts) <= 0) {
                break;
            }
            idx--;
        }
        [_frameQueue insertObject:frame atIndex:idx];
    }
    if (_frameQueue.count >= SBDL_QUEUE_HIGH_WATERMARK) {
        _readyForMoreMediaData = NO;
    }
    _status = AVQueuedSampleBufferRenderingStatusRendering;
    _hasSufficientMediaData = YES;
    _requiresFlushToResumeDecoding = NO;
}

- (void)_pumpDisplayQueue {
    IOSurfaceRef surfToShow = NULL;
    CVPixelBufferRef pbToShow = NULL;
    dispatch_queue_t reqQueue = nil;
    void (^reqBlock)(void) = nil;
    CVDisplayLinkRef stopDL = NULL;
    void *stopTarget = NULL;
    dispatch_source_t stopTimer = NULL;
    dispatch_queue_t stopQueue = NULL;

    pthread_mutex_lock(&_lock);
    if (_frameQueue.count == 0) {
        if (_pacerRunning) {
            [self _detachPacerLocked:&stopDL target:&stopTarget timer:&stopTimer queue:&stopQueue];
        }
        pthread_mutex_unlock(&_lock);
        if (stopDL || stopTarget || stopTimer) {
            [self _finishStoppingPacerDL:stopDL target:stopTarget timer:stopTimer queue:stopQueue];
        }
        return;
    }

    CMTimebaseRef tb = [self _activeTimebaseLocked];
    Float64 rate = tb ? CMTimebaseGetRate(tb) : 1.0;
    CMTime nowTime = tb ? CMTimebaseGetTime(tb) : kCMTimeInvalid;

    _SBDLQueuedFrame *chosen = nil;
    while (_frameQueue.count > 0) {
        _SBDLQueuedFrame *front = _frameQueue[0];
        BOOL due = NO;
        if (front->_displayImmediately || !CMTIME_IS_NUMERIC(front->_pts) || !CMTIME_IS_NUMERIC(nowTime)) {
            due = YES;
        } else if (rate > 0.0 && CMTimeCompare(front->_pts, nowTime) <= 0) {
            due = YES;
        } else if (rate < 0.0 && CMTimeCompare(front->_pts, nowTime) >= 0) {
            due = YES;
        }
        if (!due) {
            break;
        }
        chosen = front;
        [_frameQueue removeObjectAtIndex:0];
    }

    if (chosen && chosen->_surface) {
        surfToShow = (IOSurfaceRef)(uintptr_t)CFRetain(chosen->_surface);
        pbToShow = chosen->_pixelBuffer ? CVPixelBufferRetain(chosen->_pixelBuffer) : NULL;
        if (_displayedSurface) CFRelease(_displayedSurface);
        if (_displayedPixelBuffer) CVPixelBufferRelease(_displayedPixelBuffer);
        _displayedSurface = (IOSurfaceRef)(uintptr_t)CFRetain(surfToShow);
        _displayedPixelBuffer = pbToShow ? CVPixelBufferRetain(pbToShow) : NULL;
    }

    if (!_readyForMoreMediaData && _frameQueue.count <= SBDL_QUEUE_LOW_WATERMARK) {
        _readyForMoreMediaData = YES;
        [self _scheduleMediaDataRequestIfNeededLocked:&reqQueue block:&reqBlock];
    }
    if (_frameQueue.count == 0) {
        _hasSufficientMediaData = NO;
        if (_pacerRunning) {
            [self _detachPacerLocked:&stopDL target:&stopTarget timer:&stopTimer queue:&stopQueue];
        }
    }
    pthread_mutex_unlock(&_lock);

    if (surfToShow) {
        self.contents = (__bridge id)surfToShow;
        [self setNeedsDisplay];
        CFRelease(surfToShow);
    }
    if (pbToShow) {
        CVPixelBufferRelease(pbToShow);
    }
    if (stopDL || stopTarget || stopTimer) {
        [self _finishStoppingPacerDL:stopDL target:stopTarget timer:stopTimer queue:stopQueue];
    }
    if (reqQueue && reqBlock) {
        [self _dispatchMediaDataRequestOnQueue:reqQueue block:reqBlock];
    }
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
    CMTimebaseRef tb = _internalTimebase;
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

    CMTime pts = CMSampleBufferGetPresentationTimeStamp(sampleBuffer);
    CMTime dur = CMSampleBufferGetDuration(sampleBuffer);
    BOOL displayNow = sbdl_sample_display_immediately(sampleBuffer);

    CVImageBufferRef imgBuf = CMSampleBufferGetImageBuffer(sampleBuffer);
    if (imgBuf) {
        CVPixelBufferRef pb = (CVPixelBufferRef)imgBuf;
        CVPixelBufferRef ownedPB = NULL;
        IOSurfaceRef surf = CVPixelBufferGetIOSurface(pb);

        pthread_mutex_lock(&_lock);
        if (!surf) {
            ownedPB = [self _copyHeapPixelBufferToIOSurfaceLocked:pb];
            if (ownedPB) {
                pb = ownedPB;
                surf = CVPixelBufferGetIOSurface(ownedPB);
            }
        }
        if (surf) {
            if (!_controlTimebase && !_syncTimebase && !_internalTimebaseAnchored &&
                CMTIME_IS_NUMERIC(pts) && _internalTimebase) {
                CMTimebaseSetRateAndAnchorTime(_internalTimebase, 1.0, pts,
                                               CMClockGetTime(CMClockGetHostTimeClock()));
                _internalTimebaseAnchored = YES;
            }
            _SBDLQueuedFrame *frame = [[_SBDLQueuedFrame alloc]
                initWithPixelBuffer:pb
                            surface:surf
                                pts:pts
                           duration:dur
                 displayImmediately:displayNow
                              order:++_enqueueOrder];
            [self _insertFrameLocked:frame];
            [self _ensurePacerRunningLocked];
        }
        pthread_mutex_unlock(&_lock);

        if (ownedPB) {
            CVPixelBufferRelease(ownedPB);
        }
        if (surf) {
            [self _pumpDisplayQueue];
        }
        return;
    }

    /* Compressed video sample path (#363): decode via VideoToolbox to NV12 IOSurface. */
    CMBlockBufferRef bb = CMSampleBufferGetDataBuffer(sampleBuffer);
    CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(sampleBuffer);
    if (!bb || !fmt || CMFormatDescriptionGetMediaType(fmt) != kCMMediaType_Video) {
        return;
    }

    pthread_mutex_lock(&_lock);
    uint64_t gen = _flushGeneration;
    if (_vtSession && !VTDecompressionSessionCanAcceptFormatDescription(_vtSession, fmt)) {
        VTDecompressionSessionFinishDelayedFrames(_vtSession);
        VTDecompressionSessionInvalidate(_vtSession);
        CFRelease(_vtSession);
        _vtSession = NULL;
    }
    if (!_vtSession) {
        int32_t nv12 = (int32_t)kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
        CFNumberRef npf = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &nv12);
        CFDictionaryRef ioProps = CFDictionaryCreate(
            kCFAllocatorDefault, NULL, NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFMutableDictionaryRef dstAttrs = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (dstAttrs) {
            if (npf) CFDictionarySetValue(dstAttrs, kCVPixelBufferPixelFormatTypeKey, npf);
            if (ioProps) CFDictionarySetValue(dstAttrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps);
        }
        OSStatus cr = VTDecompressionSessionCreate(kCFAllocatorDefault,
                                                   (CMVideoFormatDescriptionRef)fmt,
                                                   NULL, dstAttrs, NULL, &_vtSession);
        if (dstAttrs) CFRelease(dstAttrs);
        if (ioProps) CFRelease(ioProps);
        if (npf) CFRelease(npf);
        if (cr != noErr || !_vtSession) {
            _status = AVQueuedSampleBufferRenderingStatusFailed;
            _requiresFlushToResumeDecoding = YES;
            _error = [NSError errorWithDomain:@"AVFoundationErrorDomain" code:(NSInteger)cr userInfo:nil];
            pthread_mutex_unlock(&_lock);
            return;
        }
    }

    VTDecompressionSessionRef session = (VTDecompressionSessionRef)(uintptr_t)CFRetain(_vtSession);
    pthread_mutex_unlock(&_lock);

    __block BOOL enqueuedAny = NO;
    VTDecodeInfoFlags infoFlags = 0;
    OSStatus decStatus = VTDecompressionSessionDecodeFrameWithOutputHandler(
        session, sampleBuffer, 0, &infoFlags,
        ^(OSStatus status, VTDecodeInfoFlags outFlags, CVImageBufferRef decodedImg,
          CMTime outPTS, CMTime outDur) {
            (void)outFlags;
            if (status != noErr || !decodedImg) return;
            CVPixelBufferRef decPB = (CVPixelBufferRef)decodedImg;
            CVPixelBufferRef ownedPB = NULL;
            IOSurfaceRef decSurf = CVPixelBufferGetIOSurface(decPB);

            pthread_mutex_lock(&self->_lock);
            if (self->_flushGeneration != gen) {
                pthread_mutex_unlock(&self->_lock);
                return;
            }
            if (!decSurf) {
                ownedPB = [self _copyHeapPixelBufferToIOSurfaceLocked:decPB];
                if (ownedPB) {
                    decPB = ownedPB;
                    decSurf = CVPixelBufferGetIOSurface(ownedPB);
                }
            }
            if (decSurf) {
                CMTime usePTS = CMTIME_IS_NUMERIC(outPTS) ? outPTS : pts;
                CMTime useDur = CMTIME_IS_NUMERIC(outDur) ? outDur : dur;
                if (!self->_controlTimebase && !self->_syncTimebase &&
                    !self->_internalTimebaseAnchored && CMTIME_IS_NUMERIC(usePTS) &&
                    self->_internalTimebase) {
                    CMTimebaseSetRateAndAnchorTime(self->_internalTimebase, 1.0, usePTS,
                                                   CMClockGetTime(CMClockGetHostTimeClock()));
                    self->_internalTimebaseAnchored = YES;
                }
                _SBDLQueuedFrame *frame = [[_SBDLQueuedFrame alloc]
                    initWithPixelBuffer:decPB
                                surface:decSurf
                                    pts:usePTS
                               duration:useDur
                     displayImmediately:displayNow
                                  order:++self->_enqueueOrder];
                [self _insertFrameLocked:frame];
                [self _ensurePacerRunningLocked];
                enqueuedAny = YES;
            }
            pthread_mutex_unlock(&self->_lock);
            if (ownedPB) {
                CVPixelBufferRelease(ownedPB);
            }
        });
    CFRelease(session);

    if (decStatus != noErr) {
        pthread_mutex_lock(&_lock);
        if (_flushGeneration == gen) {
            _status = AVQueuedSampleBufferRenderingStatusFailed;
            _requiresFlushToResumeDecoding = YES;
            _error = [NSError errorWithDomain:@"AVFoundationErrorDomain" code:(NSInteger)decStatus userInfo:nil];
        }
        pthread_mutex_unlock(&_lock);
        return;
    }

    if (enqueuedAny) {
        [self _pumpDisplayQueue];
    }
}

- (void)flush {
    VTDecompressionSessionRef oldSession = NULL;
    dispatch_queue_t reqQueue = nil;
    void (^reqBlock)(void) = nil;
    CVDisplayLinkRef stopDL = NULL;
    void *stopTarget = NULL;
    dispatch_source_t stopTimer = NULL;
    dispatch_queue_t stopQueue = NULL;

    pthread_mutex_lock(&_lock);
    _flushGeneration++;
    [_frameQueue removeAllObjects];
    if (_pacerRunning) {
        [self _detachPacerLocked:&stopDL target:&stopTarget timer:&stopTimer queue:&stopQueue];
    }
    _internalTimebaseAnchored = NO;
    _hasSufficientMediaData = NO;
    _requiresFlushToResumeDecoding = NO;
    _readyForMoreMediaData = YES;
    _error = nil;
    if (_status == AVQueuedSampleBufferRenderingStatusFailed) {
        _status = AVQueuedSampleBufferRenderingStatusUnknown;
    }
    /* Tear down VT session on flush so multi-threaded FF_THREAD_FRAME decoders
     * cannot emit stale pre-seek frames after a flush. */
    oldSession = _vtSession;
    _vtSession = NULL;
    [self _scheduleMediaDataRequestIfNeededLocked:&reqQueue block:&reqBlock];
    pthread_mutex_unlock(&_lock);

    if (oldSession) {
        VTDecompressionSessionInvalidate(oldSession);
        CFRelease(oldSession);
    }
    if (stopDL || stopTarget || stopTimer) {
        [self _finishStoppingPacerDL:stopDL target:stopTarget timer:stopTimer queue:stopQueue];
    }
    if (reqQueue && reqBlock) {
        [self _dispatchMediaDataRequestOnQueue:reqQueue block:reqBlock];
    }
}

- (void)flushAndRemoveImage {
    pthread_mutex_lock(&_lock);
    if (_displayedSurface) { CFRelease(_displayedSurface); _displayedSurface = NULL; }
    if (_displayedPixelBuffer) { CVPixelBufferRelease(_displayedPixelBuffer); _displayedPixelBuffer = NULL; }
    pthread_mutex_unlock(&_lock);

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
    dispatch_queue_t reqQueue = nil;
    void (^reqBlock)(void) = nil;

    pthread_mutex_lock(&_lock);
    _requestingMediaData = YES;
    _mediaDataQueue = queue;
    _mediaDataBlock = [block copy];
    _mediaDataDispatchPending = NO;
    [self _scheduleMediaDataRequestIfNeededLocked:&reqQueue block:&reqBlock];
    pthread_mutex_unlock(&_lock);

    if (reqQueue && reqBlock) {
        [self _dispatchMediaDataRequestOnQueue:reqQueue block:reqBlock];
    }
}

- (void)stopRequestingMediaData {
    pthread_mutex_lock(&_lock);
    _requestingMediaData = NO;
    _mediaDataDispatchPending = NO;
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
    CMTimebaseRef tb = _internalTimebase;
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
        if (completionHandler) {
            completionHandler(NO);
        }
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
