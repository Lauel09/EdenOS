/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CADisplayLink.m — Apple-compatible CADisplayLink backed by CoreVideo's
 * CVDisplayLink with thread-safe runloop delivery and deterministic invalidation.
 */

#import <QuartzCore/CADisplayLink.h>
#import <CoreVideo/CVDisplayLink.h>
#import <objc/message.h>
#import <pthread.h>
#import <stdlib.h>

const CAFrameRateRange CAFrameRateRangeDefault = { 0.0f, 0.0f, 0.0f };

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
        _duration = 1.0 / 60.0;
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

        CVDisplayLinkRef link = NULL;
        if (CVDisplayLinkCreateWithActiveCGDisplays(&link) == kCVReturnSuccess && link != NULL) {
            CVTime nominal = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link);
            if (!(nominal.flags & kCVTimeIsIndefinite) && nominal.timeScale > 0 && nominal.timeValue > 0) {
                _duration = (CFTimeInterval)nominal.timeValue / (CFTimeInterval)nominal.timeScale;
            }
            CVDisplayLinkSetOutputCallback(link, _CADisplayLinkCVCallback, self);
            _cvLink = link;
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
    (void)inNow;
    (void)inOutputTime;

    CFTimeInterval now = CACurrentMediaTime();

    pthread_mutex_lock(&_lock);
    if (_invalidated || _paused || _regCount == 0) {
        pthread_mutex_unlock(&_lock);
        return;
    }

    double desiredFPS = 0.0;
    if (_preferredFrameRateRange.preferred > 0.0f) {
        desiredFPS = (double)_preferredFrameRateRange.preferred;
    } else if (_preferredFramesPerSecond > 0) {
        desiredFPS = (double)_preferredFramesPerSecond;
    }

    if (desiredFPS > 0.0 && desiredFPS < 59.0 && _lastDeliveredTime > 0.0) {
        CFTimeInterval minInterval = (1.0 / desiredFPS) * 0.85;
        if ((now - _lastDeliveredTime) < minInterval) {
            pthread_mutex_unlock(&_lock);
            return;
        }
    }

    if (now <= _timestamp) {
        now = _timestamp + 1e-6;
    }
    CFTimeInterval dur = (_duration > 0.0) ? _duration : (1.0 / 60.0);
    if (desiredFPS > 0.0 && desiredFPS < 60.0) {
        dur = 1.0 / desiredFPS;
    }
    _timestamp = now;
    _targetTimestamp = now + dur;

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
    pthread_mutex_unlock(&_lock);
    if (fps <= 0 || fps >= 60) {
        return 1;
    }
    return 60 / fps;
}

- (void)setFrameInterval:(NSInteger)frameInterval
{
    if (frameInterval <= 1) {
        [self setPreferredFramesPerSecond:0];
    } else {
        NSInteger fps = 60 / frameInterval;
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
