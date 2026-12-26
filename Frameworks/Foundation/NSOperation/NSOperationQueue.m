/*
Original Author: Michael Ash on 11/9/08
Copyright (c) 2008 Rogue Amoeba Software LLC

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#include <Block.h>
#include <dispatch/dispatch.h>
#include <os/lock.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <string.h>

#import <Foundation/NSThread.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSDebug.h>
#import <Foundation/NSOperation.h>
#import <Foundation/NSOperationQueue.h>
#import <Foundation/NSRaise.h>

static NSString *const kEdenCurrentOperationQueueKey = @"__EdenCurrentOperationQueue";

@interface NSOperation (EdenOperationInternal)
- (void)_edenAddFinishObserver:(void (^)(void))observer;
@end

@interface _EdenOperationQueueBarrier : NSOperation {
    void (^_barrierBlock)(void);
}
- (id)initWithBlock:(void (^)(void))block;
- (BOOL)_edenIsBarrier;
@end

@implementation _EdenOperationQueueBarrier

- (id)initWithBlock:(void (^)(void))block {
    self = [super init];
    if (self != nil) {
        _barrierBlock = block ? Block_copy(block) : NULL;
    }
    return self;
}

- (BOOL)_edenIsBarrier {
    return YES;
}

- (void)main {
    if (_barrierBlock != NULL) {
        _barrierBlock();
    }
}

- (void)dealloc {
    if (_barrierBlock != NULL) {
        Block_release(_barrierBlock);
        _barrierBlock = NULL;
    }
    [super dealloc];
}

@end

static NSQualityOfService _edenNormalizeQualityOfService(NSQualityOfService qos) {
    switch (qos) {
        case NSQualityOfServiceUserInteractive:
        case NSQualityOfServiceUserInitiated:
        case NSQualityOfServiceUtility:
        case NSQualityOfServiceBackground:
        case NSQualityOfServiceDefault:
            return qos;
        default:
            return NSQualityOfServiceDefault;
    }
}

typedef struct {
    qos_class_t qos;
    int relpri;
    BOOL changed;
} _EdenSavedQoS;

/* The legacy workqueue wrapper reports DEFAULT workers as USER_INITIATED.
 * Pin NSQualityOfServiceDefault work to QOS_CLASS_DEFAULT while it runs,
 * then restore the worker's previous QoS class. */
static void _edenOverrideThreadQoS(qos_class_t target, _EdenSavedQoS *saved) {
    saved->changed = NO;
    saved->qos = QOS_CLASS_UNSPECIFIED;
    saved->relpri = 0;
    int relpri = 0;
    qos_class_t current = QOS_CLASS_UNSPECIFIED;
    if (pthread_get_qos_class_np(pthread_self(), &current, &relpri) != 0) {
        current = QOS_CLASS_UNSPECIFIED;
        relpri = 0;
    }
    if (current == target) {
        return;
    }
    if (pthread_set_qos_class_self_np(target, 0) == 0) {
        saved->qos = current;
        saved->relpri = relpri;
        saved->changed = YES;
    }
}

static void _edenRestoreThreadQoS(const _EdenSavedQoS *saved) {
    if (saved->changed && saved->qos != QOS_CLASS_UNSPECIFIED) {
        (void)pthread_set_qos_class_self_np(saved->qos, saved->relpri);
    }
}

static dispatch_queue_t _edenGlobalQueueForQoS(NSQualityOfService qos) {
    long priority = DISPATCH_QUEUE_PRIORITY_DEFAULT;
    switch (qos) {
        case NSQualityOfServiceUserInteractive:
            /* libdispatch maps DISPATCH_QUEUE_PRIORITY_HIGH to UserInitiated;
             * select UserInteractive through its QOS class value instead. */
            return dispatch_get_global_queue((long)QOS_CLASS_USER_INTERACTIVE, 0);
        case NSQualityOfServiceUserInitiated:
            priority = DISPATCH_QUEUE_PRIORITY_HIGH;
            break;
        case NSQualityOfServiceUtility:
            priority = DISPATCH_QUEUE_PRIORITY_LOW;
            break;
        case NSQualityOfServiceBackground:
            priority = DISPATCH_QUEUE_PRIORITY_BACKGROUND;
            break;
        case NSQualityOfServiceDefault:
        default:
            priority = DISPATCH_QUEUE_PRIORITY_DEFAULT;
            break;
    }
    return dispatch_get_global_queue(priority, 0);
}

@implementation NSOperationQueue {
    os_unfair_lock _qLock;
    dispatch_queue_t _dispatchQueue;
    dispatch_queue_t _underlyingQueue;
    dispatch_group_t _workGroup;
    NSMutableArray *_activeOperations;
    NSQualityOfService _qualityOfService;
    BOOL _barrierActive;
    BOOL _isMainQueue;
}

- (id)init {
    self = [super init];
    if (self != nil) {
        _qLock = OS_UNFAIR_LOCK_INIT;
        isSuspended = NO;
        _operations = [[NSMutableArray alloc] init];
        _activeOperations = [[NSMutableArray alloc] init];
        _runningOperations = 0;
        _maxConcurrentOperationCount = NSOperationQueueDefaultMaxConcurrentOperationCount;
        _qualityOfService = NSQualityOfServiceDefault;
        _barrierActive = NO;
        _isMainQueue = NO;
        _underlyingQueue = NULL;
        _dispatchQueue = dispatch_queue_create("org.edenos.NSOperationQueue", DISPATCH_QUEUE_CONCURRENT);
        _workGroup = dispatch_group_create();
    }
    return self;
}

static NSQualityOfService _edenQualityOfServiceFromPthreadQoS(qos_class_t qc) {
    switch (qc) {
        case QOS_CLASS_USER_INTERACTIVE:
            return NSQualityOfServiceUserInteractive;
        case QOS_CLASS_USER_INITIATED:
            return NSQualityOfServiceUserInitiated;
        case QOS_CLASS_UTILITY:
            return NSQualityOfServiceUtility;
        case QOS_CLASS_BACKGROUND:
            return NSQualityOfServiceBackground;
        case QOS_CLASS_DEFAULT:
        case QOS_CLASS_UNSPECIFIED:
        default:
            return NSQualityOfServiceDefault;
    }
}

- (id)_initMainQueue {
    self = [self init];
    if (self != nil) {
        _isMainQueue = YES;
        _maxConcurrentOperationCount = 1;
        _qualityOfService = _edenQualityOfServiceFromPthreadQoS(qos_class_main());
        dispatch_set_target_queue(_dispatchQueue, dispatch_get_main_queue());
    }
    return self;
}

- (void)dealloc {
    [_operations release];
    [_activeOperations release];
    [_name release];
    if (_dispatchQueue != NULL) {
        dispatch_release(_dispatchQueue);
        _dispatchQueue = NULL;
    }
    if (_underlyingQueue != NULL) {
        dispatch_release(_underlyingQueue);
        _underlyingQueue = NULL;
    }
    if (_workGroup != NULL) {
        dispatch_release(_workGroup);
        _workGroup = NULL;
    }
    [super dealloc];
}

- (void)_sortSegmentSinceLastBarrierLocked {
    NSUInteger count = [_operations count];
    if (count < 2) {
        return;
    }
    NSUInteger start = count;
    while (start > 0) {
        id item = [_operations objectAtIndex:start - 1];
        if ([item isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            break;
        }
        start--;
    }
    NSUInteger segLen = count - start;
    if (segLen < 2) {
        return;
    }
    /* Insertion sort preserves FIFO order for equal-priority operations. */
    for (NSUInteger i = start + 1; i < count; i++) {
        NSOperation *key = [_operations objectAtIndex:i];
        NSOperationQueuePriority keyP = [key queuePriority];
        NSUInteger j = i;
        while (j > start) {
            NSOperation *prev = [_operations objectAtIndex:j - 1];
            if ([prev queuePriority] >= keyP) {
                break;
            }
            [_operations replaceObjectAtIndex:j withObject:prev];
            j--;
        }
        [_operations replaceObjectAtIndex:j withObject:key];
    }
}

- (void)_schedule {
    NSMutableArray *toLaunch = nil;
    _EdenOperationQueueBarrier *barrierToLaunch = nil;
    dispatch_queue_t targetQ = NULL;
    BOOL enforceDefaultQoS = NO;

    os_unfair_lock_lock(&_qLock);
    if (isSuspended || _barrierActive) {
        os_unfair_lock_unlock(&_qLock);
        return;
    }

    enforceDefaultQoS =
        (_underlyingQueue == NULL && _qualityOfService == NSQualityOfServiceDefault);
    targetQ = _dispatchQueue;
    if (targetQ != NULL) {
        dispatch_retain(targetQ);
    }

    NSUInteger idx = 0;
    while (idx < [_operations count]) {
        NSOperation *op = [_operations objectAtIndex:idx];
        if ([op isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            /* Barrier must wait until all earlier pending ops and active ops finish. */
            if (idx == 0 && _runningOperations == 0) {
                barrierToLaunch = [(_EdenOperationQueueBarrier *)op retain];
                [_operations removeObjectAtIndex:0];
                _barrierActive = YES;
                _runningOperations++;
            }
            break;
        }

        if (_maxConcurrentOperationCount > 0 &&
            (NSInteger)_runningOperations >= _maxConcurrentOperationCount) {
            break;
        }

        if ([op isReady]) {
            if (toLaunch == nil) {
                toLaunch = [[NSMutableArray alloc] init];
            }
            [toLaunch addObject:op];
            [_activeOperations addObject:op];
            [_operations removeObjectAtIndex:idx];
            _runningOperations++;
            /* Do not increment idx because we removed the element at idx. */
        } else {
            idx++;
        }
    }
    os_unfair_lock_unlock(&_qLock);

    if (barrierToLaunch != nil && targetQ != NULL) {
        [self retain];
        dispatch_async(targetQ, ^{
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            NSMutableDictionary *tdict = [[NSThread currentThread] threadDictionary];
            id prevQ = [[tdict objectForKey:kEdenCurrentOperationQueueKey] retain];
            [tdict setObject:self forKey:kEdenCurrentOperationQueueKey];

            _EdenSavedQoS savedQoS;
            if (enforceDefaultQoS) {
                _edenOverrideThreadQoS(QOS_CLASS_DEFAULT, &savedQoS);
            }
            @try {
                [barrierToLaunch start];
            } @finally {
                if (enforceDefaultQoS) {
                    _edenRestoreThreadQoS(&savedQoS);
                }
            }

            if (prevQ != nil) {
                [tdict setObject:prevQ forKey:kEdenCurrentOperationQueueKey];
                [prevQ release];
            } else {
                [tdict removeObjectForKey:kEdenCurrentOperationQueueKey];
            }

            os_unfair_lock_lock(&_qLock);
            _barrierActive = NO;
            if (_runningOperations > 0) {
                _runningOperations--;
            }
            os_unfair_lock_unlock(&_qLock);

            dispatch_group_leave(_workGroup);
            [barrierToLaunch release];
            [self _schedule];
            [self release];
            [pool release];
        });
    } else if (barrierToLaunch != nil) {
        [barrierToLaunch release];
    }

    if (toLaunch != nil) {
        if (targetQ != NULL) {
            for (NSOperation *op in toLaunch) {
                [op retain];
                [self retain];
                dispatch_async(targetQ, ^{
                    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                    NSMutableDictionary *tdict = [[NSThread currentThread] threadDictionary];
                    id prevQ = [[tdict objectForKey:kEdenCurrentOperationQueueKey] retain];
                    [tdict setObject:self forKey:kEdenCurrentOperationQueueKey];

                    _EdenSavedQoS savedQoS;
                    if (enforceDefaultQoS) {
                        _edenOverrideThreadQoS(QOS_CLASS_DEFAULT, &savedQoS);
                    }
                    @try {
                        [op start];
                    } @finally {
                        if (enforceDefaultQoS) {
                            _edenRestoreThreadQoS(&savedQoS);
                        }
                    }

                    if (prevQ != nil) {
                        [tdict setObject:prevQ forKey:kEdenCurrentOperationQueueKey];
                        [prevQ release];
                    } else {
                        [tdict removeObjectForKey:kEdenCurrentOperationQueueKey];
                    }

                    os_unfair_lock_lock(&_qLock);
                    [_activeOperations removeObjectIdenticalTo:op];
                    if (_runningOperations > 0) {
                        _runningOperations--;
                    }
                    os_unfair_lock_unlock(&_qLock);

                    dispatch_group_leave(_workGroup);
                    [op release];
                    [self _schedule];
                    [self release];
                    [pool release];
                });
            }
        }
        [toLaunch release];
    }

    if (targetQ != NULL) {
        dispatch_release(targetQ);
    }
}

- (void)_registerDependencyObserversForOperation:(NSOperation *)op {
    NSArray *deps = [op dependencies];
    for (NSOperation *dep in deps) {
        if (![dep isFinished]) {
            [self retain];
            [dep _edenAddFinishObserver:^{
                [self _schedule];
                [self release];
            }];
        }
    }
}

- (void)addOperation:(NSOperation *)op {
    if (op == nil) {
        return;
    }
    dispatch_group_enter(_workGroup);
    os_unfair_lock_lock(&_qLock);
    [_operations addObject:op];
    [self _sortSegmentSinceLastBarrierLocked];
    os_unfair_lock_unlock(&_qLock);

    [self _registerDependencyObserversForOperation:op];
    [self _schedule];
}

- (void)addOperations:(NSArray *)ops waitUntilFinished:(BOOL)wait {
    if ([ops count] > 0) {
        for (NSOperation *op in ops) {
            if (op == nil) {
                continue;
            }
            dispatch_group_enter(_workGroup);
            os_unfair_lock_lock(&_qLock);
            [_operations addObject:op];
            os_unfair_lock_unlock(&_qLock);
        }
        os_unfair_lock_lock(&_qLock);
        [self _sortSegmentSinceLastBarrierLocked];
        os_unfair_lock_unlock(&_qLock);

        for (NSOperation *op in ops) {
            if (op != nil) {
                [self _registerDependencyObserversForOperation:op];
            }
        }
        [self _schedule];
    }
    if (wait) {
        [self waitUntilAllOperationsAreFinished];
    }
}

- (void)addOperationWithBlock:(void (^)(void))block {
    if (block == NULL) {
        return;
    }
    [self addOperation:[NSBlockOperation blockOperationWithBlock:block]];
}

- (void)addBarrierBlock:(void (^)(void))barrier {
    if (barrier == NULL) {
        return;
    }
    _EdenOperationQueueBarrier *op = [[_EdenOperationQueueBarrier alloc] initWithBlock:barrier];
    dispatch_group_enter(_workGroup);
    os_unfair_lock_lock(&_qLock);
    [_operations addObject:op];
    os_unfair_lock_unlock(&_qLock);
    [op release];

    [self _schedule];
}

- (void)cancelAllOperations {
    NSArray *snapshot = [self operations];
    for (NSOperation *op in snapshot) {
        [op cancel];
    }
}

- (NSInteger)maxConcurrentOperationCount {
    os_unfair_lock_lock(&_qLock);
    NSInteger c = _maxConcurrentOperationCount;
    os_unfair_lock_unlock(&_qLock);
    return c;
}

- (void)setMaxConcurrentOperationCount:(NSInteger)count {
    if (count == 0) {
        [NSException raise:NSInvalidArgumentException
                    format:@"maxConcurrentOperationCount cannot be 0"];
    }
    os_unfair_lock_lock(&_qLock);
    _maxConcurrentOperationCount = count;
    os_unfair_lock_unlock(&_qLock);
    [self _schedule];
}

- (NSQualityOfService)qualityOfService {
    os_unfair_lock_lock(&_qLock);
    NSQualityOfService qos = _qualityOfService;
    os_unfair_lock_unlock(&_qLock);
    return qos;
}

- (void)setQualityOfService:(NSQualityOfService)qualityOfService {
    os_unfair_lock_lock(&_qLock);
    if (_isMainQueue) {
        os_unfair_lock_unlock(&_qLock);
        return;
    }
    _qualityOfService = _edenNormalizeQualityOfService(qualityOfService);
    if (_underlyingQueue == NULL && _dispatchQueue != NULL) {
        dispatch_set_target_queue(_dispatchQueue, _edenGlobalQueueForQoS(_qualityOfService));
    }
    os_unfair_lock_unlock(&_qLock);
}

- (dispatch_queue_t)underlyingQueue {
    os_unfair_lock_lock(&_qLock);
    dispatch_queue_t q = _underlyingQueue;
    os_unfair_lock_unlock(&_qLock);
    return q;
}

- (void)setUnderlyingQueue:(dispatch_queue_t)queue {
    os_unfair_lock_lock(&_qLock);
    if (_isMainQueue) {
        os_unfair_lock_unlock(&_qLock);
        return;
    }
    if (_underlyingQueue != queue) {
        if (queue != NULL) {
            dispatch_retain(queue);
        }
        if (_underlyingQueue != NULL) {
            dispatch_release(_underlyingQueue);
        }
        _underlyingQueue = queue;
        dispatch_queue_t target = _underlyingQueue ? _underlyingQueue
            : _edenGlobalQueueForQoS(_qualityOfService);
        dispatch_set_target_queue(_dispatchQueue, target);
    }
    os_unfair_lock_unlock(&_qLock);
}

- (NSString *)name {
    os_unfair_lock_lock(&_qLock);
    NSString *res = _name ? [_name retain] : nil;
    os_unfair_lock_unlock(&_qLock);
    return res ? [res autorelease] : [NSString stringWithFormat:@"NSOperationQueue %p", self];
}

- (void)setName:(NSString *)newName {
    NSString *copied = [newName copy];
    os_unfair_lock_lock(&_qLock);
    NSString *old = _name;
    _name = copied;
    os_unfair_lock_unlock(&_qLock);
    [old release];
}

- (NSArray *)operations {
    NSMutableArray *all = [[NSMutableArray alloc] init];
    os_unfair_lock_lock(&_qLock);
    for (NSOperation *op in _activeOperations) {
        if (![op isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            [all addObject:op];
        }
    }
    for (NSOperation *op in _operations) {
        if (![op isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            [all addObject:op];
        }
    }
    os_unfair_lock_unlock(&_qLock);
    return [all autorelease];
}

- (NSUInteger)operationCount {
    os_unfair_lock_lock(&_qLock);
    NSUInteger count = 0;
    for (NSOperation *op in _activeOperations) {
        if (![op isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            count++;
        }
    }
    for (NSOperation *op in _operations) {
        if (![op isKindOfClass:[_EdenOperationQueueBarrier class]]) {
            count++;
        }
    }
    os_unfair_lock_unlock(&_qLock);
    return count;
}

- (BOOL)isSuspended {
    os_unfair_lock_lock(&_qLock);
    BOOL result = isSuspended;
    os_unfair_lock_unlock(&_qLock);
    return result;
}

- (void)setSuspended:(BOOL)suspend {
    os_unfair_lock_lock(&_qLock);
    BOOL wasSuspended = isSuspended;
    isSuspended = suspend;
    os_unfair_lock_unlock(&_qLock);
    if (wasSuspended && !suspend) {
        [self _schedule];
    }
}

- (void)waitUntilAllOperationsAreFinished {
    dispatch_group_wait(_workGroup, DISPATCH_TIME_FOREVER);
}

+ (id)currentQueue {
    NSMutableDictionary *tdict = [[NSThread currentThread] threadDictionary];
    NSOperationQueue *q = [tdict objectForKey:kEdenCurrentOperationQueueKey];
    if (q != nil) {
        return q;
    }
    if ([NSThread isMainThread]) {
        return [self mainQueue];
    }
    return nil;
}

+ (id)mainQueue {
    static NSOperationQueue *mainQueue = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        mainQueue = [[NSOperationQueue alloc] _initMainQueue];
    });
    return mainQueue;
}

@end
