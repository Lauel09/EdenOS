/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CADisplayLink.m — Apple-compatible CADisplayLink backed by CoreVideo's
 * CVDisplayLink with thread-safe runloop delivery and deterministic invalidation.
 */

#import <QuartzCore/CADisplayLink.h>
#import <CoreVideo/CVDisplayLink.h>
#import <objc/message.h>
#import <mach/mach_time.h>
#import <fcntl.h>
#import <math.h>
#import <pthread.h>
#import <stdatomic.h>
#import <stdlib.h>
#import <sys/mman.h>
#import <unistd.h>

const CAFrameRateRange CAFrameRateRangeDefault = { 0.0f, 0.0f, 0.0f };

/* P8-PERF-3: Compositor shared vblank page published by SkyLightServer
 * (CARenderServerCore.c:vblank_publish_present_locked). */
#define EDEN_DISPLAY_VBLANK_PATH  "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL /* "EDVBVLNK" */

typedef struct eden_vblank_page {
    uint64_t         magic;
    _Atomic uint64_t seq;
    _Atomic uint64_t host_time;
    _Atomic uint64_t refresh_ns;
} eden_vblank_page_t;

static pthread_mutex_t g_vblank_map_lock = PTHREAD_MUTEX_INITIALIZER;
static const eden_vblank_page_t *g_vblank_page = NULL;
static mach_timebase_info_data_t g_vblank_tb = { 0, 0 };

static CFTimeInterval _CADisplayLinkHostTimeToSeconds(uint64_t hostTime)
{
    if (g_vblank_tb.denom == 0) {
        mach_timebase_info_data_t tb = { 1, 1 };
        (void)mach_timebase_info(&tb);
        if (tb.numer == 0) tb.numer = 1;
        if (tb.denom == 0) tb.denom = 1;
        g_vblank_tb = tb;
    }
    return ((double)hostTime * (double)g_vblank_tb.numer) /
           ((double)g_vblank_tb.denom * 1e9);
}

static const eden_vblank_page_t *_CADisplayLinkVblankPage(void)
{
    const eden_vblank_page_t *p = g_vblank_page;
    if (p != NULL) {
        return p;
    }
    pthread_mutex_lock(&g_vblank_map_lock);
    if (g_vblank_page == NULL) {
        int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_RDONLY);
        if (fd >= 0) {
            void *m = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
            close(fd);
            if (m != MAP_FAILED) {
                const eden_vblank_page_t *vp = (const eden_vblank_page_t *)m;
                if (vp->magic == EDEN_DISPLAY_VBLANK_MAGIC) {
                    g_vblank_page = vp;
                } else {
                    munmap(m, 4096);
                }
            }
        }
    }
    p = g_vblank_page;
    pthread_mutex_unlock(&g_vblank_map_lock);
    return p;
}

static BOOL _CADisplayLinkReadVblank(uint64_t *outHostTime,
                                     uint64_t *outRefreshNs,
                                     uint64_t *outSeq)
{
    const eden_vblank_page_t *vp = _CADisplayLinkVblankPage();
    if (vp == NULL || vp->magic != EDEN_DISPLAY_VBLANK_MAGIC) {
        return NO;
    }
    uint64_t s1 = atomic_load_explicit(&vp->seq, memory_order_acquire);
    uint64_t ht = atomic_load_explicit(&vp->host_time, memory_order_relaxed);
    uint64_t rns = atomic_load_explicit(&vp->refresh_ns, memory_order_relaxed);
    uint64_t s2 = atomic_load_explicit(&vp->seq, memory_order_acquire);
    if (s1 != s2) {
        ht = atomic_load_explicit(&vp->host_time, memory_order_relaxed);
        rns = atomic_load_explicit(&vp->refresh_ns, memory_order_relaxed);
        s1 = s2;
    }
    if (rns < 1000000ULL || rns > 100000000ULL) {
        return NO;
    }
    if (outHostTime) *outHostTime = ht;
    if (outRefreshNs) *outRefreshNs = rns;
    if (outSeq) *outSeq = s1;
    return YES;
}

typedef struct _CADisplayLinkRunLoopReg {
    NSRunLoop *nsRunLoop;
    CFRunLoopRef cfRunLoop; /* non-NULL only when getCFRunLoop returns a distinct CFRunLoopRef */
    NSString *mode;
    BOOL isMainRunLoop;
} _CADisplayLinkRunLoopReg;

@interface CADisplayLink () {
    pthread_mutex_t _lock;
    id _target;
    SEL _selector;
    CVDisplayLinkRef _cvLink;

    CFTimeInterval _timestamp;
    CFTimeInterval _duration;
    CFTimeInterval _targetTimestamp;
    CFTimeInterval _lastDeliveredTime;

    BOOL _paused;
    BOOL _invalidated;
    BOOL _pendingDispatch;
    BOOL _retainedByRunLoop;

    NSInteger _preferredFramesPerSecond;
    CAFrameRateRange _preferredFrameRateRange;

    _CADisplayLinkRunLoopReg *_regs;
    size_t _regCount;
    size_t _regCap;
}
- (void)_handleCVDisplayLinkTickWithNow:(const CVTimeStamp *)inNow
                             outputTime:(const CVTimeStamp *)inOutputTime;
- (void)_deliverTick;
- (void)_deliverTickFromRunLoop:(id)unused;
@end

static CVReturn _CADisplayLinkCVCallback(CVDisplayLinkRef displayLink,
                                         const CVTimeStamp *inNow,
                                         const CVTimeStamp *inOutputTime,
                                         CVOptionFlags flagsIn,
                                         CVOptionFlags *flagsOut,
                                         void *displayLinkContext)
{
    (void)displayLink;
    (void)flagsIn;
    (void)flagsOut;
    CADisplayLink *link = (CADisplayLink *)displayLinkContext;
    if (link != nil) {
        [link _handleCVDisplayLinkTickWithNow:inNow outputTime:inOutputTime];
    }
    return kCVReturnSuccess;
}

static CFStringRef _CADisplayLinkCFModeForNSMode(NSString *mode)
{
    if (mode == nil || [mode isEqualToString:NSDefaultRunLoopMode]) {
        return kCFRunLoopDefaultMode;
    }
    if ([mode isEqualToString:NSRunLoopCommonModes]) {
        return kCFRunLoopCommonModes;
    }
    return (CFStringRef)mode;
}

@implementation CADisplayLink

+ (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)sel
{
    return [[[self alloc] initWithTarget:target selector:sel] autorelease];
}

- (instancetype)initWithTarget:(id)target selector:(SEL)sel
{
    self = [super init];
    if (self != nil) {
        pthread_mutex_init(&_lock, NULL);
        _target = [target retain];
        _selector = sel;
        _duration = 0.0;
        _timestamp = 0.0;
        _targetTimestamp = 0.0;
        _lastDeliveredTime = 0.0;
        _paused = NO;
        _invalidated = NO;
        _pendingDispatch = NO;
        _retainedByRunLoop = NO;
        _preferredFramesPerSecond = 0;
        _preferredFrameRateRange = CAFrameRateRangeDefault;
        _regs = NULL;
        _regCount = 0;
        _regCap = 0;

        uint64_t vbHost = 0, vbRefreshNs = 0, vbSeq = 0;
        if (_CADisplayLinkReadVblank(&vbHost, &vbRefreshNs, &vbSeq)) {
            _duration = (CFTimeInterval)vbRefreshNs / 1e9;
        }

        CVDisplayLinkRef link = NULL;
        if (CVDisplayLinkCreateWithActiveCGDisplays(&link) == kCVReturnSuccess && link != NULL) {
            if (_duration <= 0.0) {
                CVTime nominal = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link);
                if (!(nominal.flags & kCVTimeIsIndefinite) && nominal.timeScale > 0 && nominal.timeValue > 0) {
                    _duration = (CFTimeInterval)nominal.timeValue / (CFTimeInterval)nominal.timeScale;
                }
            }
            CVDisplayLinkSetOutputCallback(link, _CADisplayLinkCVCallback, self);
            _cvLink = link;
        }
        if (_duration <= 0.0) {
            _duration = 1.0 / 60.0;
        }
    }
    return self;
}

- (void)dealloc
{
    [self invalidate];
    if (_regs != NULL) {
        free(_regs);
        _regs = NULL;
    }
    pthread_mutex_destroy(&_lock);
    [super dealloc];
}

- (void)_updateCVLinkRunningLocked
{
    if (_cvLink == NULL) {
        return;
    }
    BOOL shouldRun = (!_invalidated && !_paused && _regCount > 0);
    BOOL isRunning = CVDisplayLinkIsRunning(_cvLink) ? YES : NO;
    if (shouldRun && !isRunning) {
        CVDisplayLinkStart(_cvLink);
    } else if (!shouldRun && isRunning) {
        CVDisplayLinkStop(_cvLink);
    }
}

- (void)addToRunLoop:(NSRunLoop *)runloop forMode:(NSString *)mode
{
    if (runloop == nil || mode == nil) {
        return;
    }

    CFRunLoopRef rawCF = [runloop getCFRunLoop];
    /*
     * On Apple macOS, [NSRunLoop getCFRunLoop] returns a distinct CFRunLoopRef.
     * On EdenOS Foundation (Cocotron NSRunLoop), getCFRunLoop returns (CFRunLoopRef)self.
     * Only treat rawCF as a CFRunLoopRef when it is distinct from the NSRunLoop object.
     */
    CFRunLoopRef cfRL = (rawCF != NULL && (void *)rawCF != (void *)runloop) ? rawCF : NULL;
    BOOL isMain = (runloop == [NSRunLoop mainRunLoop]);

    pthread_mutex_lock(&_lock);
    if (_invalidated) {
        pthread_mutex_unlock(&_lock);
        return;
    }

    for (size_t i = 0; i < _regCount; i++) {
        if (_regs[i].nsRunLoop == runloop && [_regs[i].mode isEqualToString:mode]) {
            [self _updateCVLinkRunningLocked];
            pthread_mutex_unlock(&_lock);
            return;
        }
    }

    if (_regCount == _regCap) {
        size_t newCap = (_regCap == 0) ? 4 : (_regCap * 2);
        _CADisplayLinkRunLoopReg *newRegs =
            (_CADisplayLinkRunLoopReg *)realloc(_regs, newCap * sizeof(_CADisplayLinkRunLoopReg));
        if (newRegs == NULL) {
            pthread_mutex_unlock(&_lock);
            return;
        }
        _regs = newRegs;
        _regCap = newCap;
    }

    _regs[_regCount].nsRunLoop = [runloop retain];
    _regs[_regCount].cfRunLoop = (cfRL != NULL) ? (CFRunLoopRef)CFRetain(cfRL) : NULL;
    _regs[_regCount].mode = [mode copy];
    _regs[_regCount].isMainRunLoop = isMain;
    _regCount++;

    if (!_retainedByRunLoop) {
        _retainedByRunLoop = YES;
        [self retain];
    }

    [self _updateCVLinkRunningLocked];
    pthread_mutex_unlock(&_lock);
}

- (void)removeFromRunLoop:(NSRunLoop *)runloop forMode:(NSString *)mode
{
    if (runloop == nil || mode == nil) {
        return;
    }
    NSRunLoop *rlToRelease = nil;
    CFRunLoopRef cfToRelease = NULL;
    NSString *modeToRelease = nil;
    BOOL shouldReleaseSelf = NO;

    pthread_mutex_lock(&_lock);
    for (size_t i = 0; i < _regCount; i++) {
        if (_regs[i].nsRunLoop == runloop && [_regs[i].mode isEqualToString:mode]) {
            rlToRelease = _regs[i].nsRunLoop;
            cfToRelease = _regs[i].cfRunLoop;
            modeToRelease = _regs[i].mode;
            _regs[i] = _regs[_regCount - 1];
            _regCount--;
            break;
        }
    }
    [self _updateCVLinkRunningLocked];
    if (_regCount == 0 && _retainedByRunLoop) {
        _retainedByRunLoop = NO;
        shouldReleaseSelf = YES;
    }
    pthread_mutex_unlock(&_lock);

    if (cfToRelease != NULL) {
        CFRelease(cfToRelease);
    }
    [modeToRelease release];
    [rlToRelease release];
    if (shouldReleaseSelf) {
        [self release];
    }
}

- (void)invalidate
{
    CVDisplayLinkRef linkToRelease = NULL;
    id targetToRelease = nil;
    _CADisplayLinkRunLoopReg *regsToFree = NULL;
    size_t regCountToFree = 0;
    BOOL shouldReleaseSelf = NO;

    pthread_mutex_lock(&_lock);
    if (_invalidated) {
        pthread_mutex_unlock(&_lock);
        return;
    }
    _invalidated = YES;
    _pendingDispatch = NO;
    linkToRelease = _cvLink;
    _cvLink = NULL;
    targetToRelease = _target;
    _target = nil;
    _selector = NULL;

    if (_regCount > 0) {
        regsToFree = _regs;
        regCountToFree = _regCount;
        _regs = NULL;
        _regCount = 0;
        _regCap = 0;
    }
    if (_retainedByRunLoop) {
        _retainedByRunLoop = NO;
        shouldReleaseSelf = YES;
    }
    pthread_mutex_unlock(&_lock);

    if (linkToRelease != NULL) {
        CVDisplayLinkStop(linkToRelease);
        CVDisplayLinkRelease(linkToRelease);
    }
    if (regsToFree != NULL) {
        for (size_t i = 0; i < regCountToFree; i++) {
            if (regsToFree[i].cfRunLoop != NULL) {
                CFRelease(regsToFree[i].cfRunLoop);
            }
            [regsToFree[i].mode release];
            [regsToFree[i].nsRunLoop release];
        }
        free(regsToFree);
    }
    if (targetToRelease != nil) {
        [targetToRelease release];
    }
    if (shouldReleaseSelf) {
        [self release];
    }
}

- (void)_handleCVDisplayLinkTickWithNow:(const CVTimeStamp *)inNow
                             outputTime:(const CVTimeStamp *)inOutputTime
{
    CFTimeInterval now = CACurrentMediaTime();
    uint64_t vbHost = 0, vbRefreshNs = 0, vbSeq = 0;
    BOOL hasVblank = _CADisplayLinkReadVblank(&vbHost, &vbRefreshNs, &vbSeq);

    pthread_mutex_lock(&_lock);
    if (_invalidated || _paused || _regCount == 0) {
        pthread_mutex_unlock(&_lock);
        return;
    }

    /* Refresh native display period from compositor vblank page or CVTimeStamp */
    if (hasVblank && vbRefreshNs >= 1000000ULL && vbRefreshNs <= 100000000ULL) {
        _duration = (CFTimeInterval)vbRefreshNs / 1e9;
    } else if (inOutputTime != NULL && inOutputTime->videoTimeScale > 0 && inOutputTime->videoRefreshPeriod > 0) {
        CFTimeInterval cvDur = (CFTimeInterval)inOutputTime->videoRefreshPeriod / (CFTimeInterval)inOutputTime->videoTimeScale;
        if (cvDur >= 0.001 && cvDur <= 0.1) {
            _duration = cvDur;
        }
    }
    CFTimeInterval nativeDur = (_duration > 0.0) ? _duration : (1.0 / 60.0);
    double nativeFPS = 1.0 / nativeDur;

    double desiredFPS = 0.0;
    if (_preferredFrameRateRange.preferred > 0.0f) {
        desiredFPS = (double)_preferredFrameRateRange.preferred;
    } else if (_preferredFramesPerSecond > 0) {
        desiredFPS = (double)_preferredFramesPerSecond;
    }

    if (desiredFPS > 0.0 && desiredFPS < (nativeFPS - 1.0) && _lastDeliveredTime > 0.0) {
        CFTimeInterval minInterval = (1.0 / desiredFPS) * 0.85;
        if ((now - _lastDeliveredTime) < minInterval) {
            pthread_mutex_unlock(&_lock);
            return;
        }
    }

    /* Phase-align timestamp to compositor vblank grid to avoid beat-frequency jitter */
    CFTimeInterval alignedTs = now;
    if (hasVblank && vbHost > 0) {
        CFTimeInterval vbSec = _CADisplayLinkHostTimeToSeconds(vbHost);
        if (vbSec > 0.0 && fabs(now - vbSec) < 60.0) {
            if (now >= vbSec) {
                double steps = floor((now - vbSec) / nativeDur);
                alignedTs = vbSec + steps * nativeDur;
            } else {
                alignedTs = vbSec;
            }
        }
    } else if (inNow != NULL && (inNow->flags & kCVTimeStampHostTimeValid) && inNow->hostTime > 0) {
        alignedTs = _CADisplayLinkHostTimeToSeconds(inNow->hostTime);
    }

    if (alignedTs <= _timestamp) {
        alignedTs = _timestamp + 1e-6;
    }
    CFTimeInterval stepDur = nativeDur;
    if (desiredFPS > 0.0 && desiredFPS < nativeFPS) {
        stepDur = 1.0 / desiredFPS;
    }
    _timestamp = alignedTs;
    if (!hasVblank && inOutputTime != NULL && (inOutputTime->flags & kCVTimeStampHostTimeValid) && inOutputTime->hostTime > 0) {
        CFTimeInterval outSec = _CADisplayLinkHostTimeToSeconds(inOutputTime->hostTime);
        _targetTimestamp = (outSec > alignedTs) ? outSec : (alignedTs + stepDur);
    } else {
        _targetTimestamp = alignedTs + stepDur;
    }

    if (_pendingDispatch) {
        CFRunLoopRef wakeCF = _regs[0].cfRunLoop;
        if (wakeCF == NULL && _regs[0].isMainRunLoop) {
            wakeCF = CFRunLoopGetMain();
        }
        if (wakeCF != NULL) {
            CFRetain(wakeCF);
        }
        pthread_mutex_unlock(&_lock);
        if (wakeCF != NULL) {
            CFRunLoopWakeUp(wakeCF);
            CFRelease(wakeCF);
        }
        return;
    }

    _pendingDispatch = YES;
    _lastDeliveredTime = now;

    NSRunLoop *nsRL = [_regs[0].nsRunLoop retain];
    CFRunLoopRef cfRL = (_regs[0].cfRunLoop != NULL) ? (CFRunLoopRef)CFRetain(_regs[0].cfRunLoop) : NULL;
    NSString *nsMode = [_regs[0].mode retain];
    BOOL isMain = _regs[0].isMainRunLoop;
    CADisplayLink *retainedSelf = [self retain];
    pthread_mutex_unlock(&_lock);

    @autoreleasepool {
        if (cfRL != NULL) {
            CFStringRef cfMode = _CADisplayLinkCFModeForNSMode(nsMode);
            CFRunLoopPerformBlock(cfRL, cfMode, ^{
                [retainedSelf _deliverTick];
                [retainedSelf release];
            });
            CFRunLoopWakeUp(cfRL);
            CFRelease(cfRL);
        } else {
            /*
             * EdenOS NSRunLoop path: queue on both NSRunLoop (for Cocoa/AppKit pumps)
             * and CFRunLoopGetMain() when targeting mainRunLoop (for CFRunLoop pumps).
             * _deliverTick atomically consumes _pendingDispatch so each tick fires once.
             */
            if (isMain) {
                CFRunLoopRef mainCF = CFRunLoopGetMain();
                if (mainCF != NULL) {
                    CFStringRef cfMode = _CADisplayLinkCFModeForNSMode(nsMode);
                    CADisplayLink *cfRetained = [retainedSelf retain];
                    CFRunLoopPerformBlock(mainCF, cfMode, ^{
                        [cfRetained _deliverTick];
                        [cfRetained release];
                    });
                    CFRunLoopWakeUp(mainCF);
                }
            }
            NSArray *modes = [NSArray arrayWithObject:nsMode];
            [nsRL performSelector:@selector(_deliverTickFromRunLoop:)
                           target:retainedSelf
                         argument:nil
                            order:0
                            modes:modes];
            [retainedSelf release];
        }
        [nsMode release];
        [nsRL release];
    }
}

- (void)_deliverTickFromRunLoop:(id)unused
{
    (void)unused;
    [self _deliverTick];
}

- (void)_deliverTick
{
    id target = nil;
    SEL sel = NULL;

    pthread_mutex_lock(&_lock);
    if (!_pendingDispatch || _invalidated || _paused || _target == nil || _selector == NULL) {
        pthread_mutex_unlock(&_lock);
        return;
    }
    _pendingDispatch = NO;
    target = [_target retain];
    sel = _selector;
    pthread_mutex_unlock(&_lock);

    @autoreleasepool {
        ((void (*)(id, SEL, id))objc_msgSend)(target, sel, self);
    }
    [target release];
}

- (CFTimeInterval)timestamp
{
    pthread_mutex_lock(&_lock);
    CFTimeInterval v = _timestamp;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (CFTimeInterval)duration
{
    pthread_mutex_lock(&_lock);
    CFTimeInterval v = _duration;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (CFTimeInterval)targetTimestamp
{
    pthread_mutex_lock(&_lock);
    CFTimeInterval v = _targetTimestamp;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (BOOL)isPaused
{
    pthread_mutex_lock(&_lock);
    BOOL v = _paused;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setPaused:(BOOL)paused
{
    pthread_mutex_lock(&_lock);
    if (_paused != paused) {
        _paused = paused;
        if (paused) {
            _pendingDispatch = NO;
        }
        [self _updateCVLinkRunningLocked];
    }
    pthread_mutex_unlock(&_lock);
}

- (NSInteger)preferredFramesPerSecond
{
    pthread_mutex_lock(&_lock);
    NSInteger v = _preferredFramesPerSecond;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setPreferredFramesPerSecond:(NSInteger)fps
{
    pthread_mutex_lock(&_lock);
    _preferredFramesPerSecond = (fps < 0) ? 0 : fps;
    pthread_mutex_unlock(&_lock);
}

- (NSInteger)frameInterval
{
    pthread_mutex_lock(&_lock);
    NSInteger fps = _preferredFramesPerSecond;
    CFTimeInterval dur = _duration;
    pthread_mutex_unlock(&_lock);
    NSInteger nominalFPS = (dur > 0.0) ? (NSInteger)llround(1.0 / dur) : 60;
    if (nominalFPS <= 0) nominalFPS = 60;
    if (fps <= 0 || fps >= nominalFPS) {
        return 1;
    }
    return nominalFPS / fps;
}

- (void)setFrameInterval:(NSInteger)frameInterval
{
    if (frameInterval <= 1) {
        [self setPreferredFramesPerSecond:0];
    } else {
        pthread_mutex_lock(&_lock);
        CFTimeInterval dur = _duration;
        pthread_mutex_unlock(&_lock);
        NSInteger nominalFPS = (dur > 0.0) ? (NSInteger)llround(1.0 / dur) : 60;
        if (nominalFPS <= 0) nominalFPS = 60;
        NSInteger fps = nominalFPS / frameInterval;
        [self setPreferredFramesPerSecond:(fps > 0 ? fps : 1)];
    }
}

- (CAFrameRateRange)preferredFrameRateRange
{
    pthread_mutex_lock(&_lock);
    CAFrameRateRange r = _preferredFrameRateRange;
    pthread_mutex_unlock(&_lock);
    return r;
}

- (void)setPreferredFrameRateRange:(CAFrameRateRange)range
{
    pthread_mutex_lock(&_lock);
    _preferredFrameRateRange = range;
    pthread_mutex_unlock(&_lock);
}

@end
