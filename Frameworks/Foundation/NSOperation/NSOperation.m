/*
Original Author: Michael Ash on 11/9/08.
Copyright (c) 2008 Rogue Amoeba Software LLC

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#include <Block.h>
#include <dispatch/dispatch.h>
#include <os/lock.h>
#import <Foundation/NSOperation.h>
#import <Foundation/NSString.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSKeyValueObserving.h>
#import <Foundation/NSInvocation.h>

@implementation NSOperation {
    os_unfair_lock _opLock;
    NSMutableArray *_finishObservers;
    dispatch_semaphore_t _finishSem;
}

- (id)init {
    self = [super init];
    if (self != nil) {
        _opLock = OS_UNFAIR_LOCK_INIT;
        _finishObservers = nil;
        _finishSem = NULL;
    }
    return self;
}

- (void)main {
    NSLog(@"NSOperation is an abstract class, implement -[%@ %@]", [self class], NSStringFromSelector(_cmd));
    [self doesNotRecognizeSelector:_cmd];
}

- (NSArray *)dependencies {
    os_unfair_lock_lock(&_opLock);
    NSArray *copy = dependencies ? [[NSArray alloc] initWithArray:dependencies] : [[NSArray alloc] init];
    os_unfair_lock_unlock(&_opLock);
    return [copy autorelease];
}

- (void)addDependency:(NSOperation *)operation {
    if (operation == nil || operation == self) {
        return;
    }
    os_unfair_lock_lock(&_opLock);
    if (dependencies == nil) {
        dependencies = [[NSMutableArray alloc] init];
    }
    if (![dependencies containsObject:operation]) {
        [dependencies addObject:operation];
    }
    os_unfair_lock_unlock(&_opLock);
}

- (void)removeDependency:(NSOperation *)operation {
    if (operation == nil) {
        return;
    }
    os_unfair_lock_lock(&_opLock);
    if (dependencies != nil) {
        [dependencies removeObject:operation];
    }
    os_unfair_lock_unlock(&_opLock);
}

- (void)_edenAddFinishObserver:(void (^)(void))observer {
    if (observer == NULL) {
        return;
    }
    BOOL alreadyFinished = NO;
    os_unfair_lock_lock(&_opLock);
    if (finished) {
        alreadyFinished = YES;
    } else {
        if (_finishObservers == nil) {
            _finishObservers = [[NSMutableArray alloc] init];
        }
        void (^copied)(void) = Block_copy(observer);
        [_finishObservers addObject:(id)copied];
        Block_release(copied);
    }
    os_unfair_lock_unlock(&_opLock);

    if (alreadyFinished) {
        observer();
    }
}

- (void)_edenNotifyFinished {
    NSArray *observers = nil;
    dispatch_semaphore_t sem = NULL;

    os_unfair_lock_lock(&_opLock);
    if (_finishObservers != nil) {
        observers = _finishObservers;
        _finishObservers = nil;
    }
    sem = _finishSem;
    os_unfair_lock_unlock(&_opLock);

    if (sem != NULL) {
        dispatch_semaphore_signal(sem);
    }
    if (observers != nil) {
        for (id blkObj in observers) {
            void (^blk)(void) = (void (^)(void))blkObj;
            blk();
        }
        [observers release];
    }
}

- (NSOperationQueuePriority)queuePriority {
    os_unfair_lock_lock(&_opLock);
    NSOperationQueuePriority p = priority;
    os_unfair_lock_unlock(&_opLock);
    return p;
}

- (void)setQueuePriority:(NSOperationQueuePriority)newPriority {
    if (newPriority <= NSOperationQueuePriorityVeryLow) {
        newPriority = NSOperationQueuePriorityVeryLow;
    } else if (newPriority <= NSOperationQueuePriorityLow) {
        newPriority = NSOperationQueuePriorityLow;
    } else if (newPriority >= NSOperationQueuePriorityVeryHigh) {
        newPriority = NSOperationQueuePriorityVeryHigh;
    } else if (newPriority >= NSOperationQueuePriorityHigh) {
        newPriority = NSOperationQueuePriorityHigh;
    } else {
        newPriority = NSOperationQueuePriorityNormal;
    }
    os_unfair_lock_lock(&_opLock);
    priority = newPriority;
    os_unfair_lock_unlock(&_opLock);
}

- (NSComparisonResult)comparePriority:(NSOperation *)op {
    NSOperationQueuePriority selfP = [self queuePriority];
    NSOperationQueuePriority otherP = [op queuePriority];
    if (otherP > selfP) {
        return NSOrderedDescending;
    }
    if (otherP < selfP) {
        return NSOrderedAscending;
    }
    return NSOrderedSame;
}

- (BOOL)isCancelled {
    os_unfair_lock_lock(&_opLock);
    BOOL c = cancelled ? YES : NO;
    os_unfair_lock_unlock(&_opLock);
    return c;
}

- (void)cancel {
    [self willChangeValueForKey:@"isCancelled"];
    os_unfair_lock_lock(&_opLock);
    cancelled = 1;
    os_unfair_lock_unlock(&_opLock);
    [self didChangeValueForKey:@"isCancelled"];
}

- (BOOL)isConcurrent {
    return NO;
}

- (BOOL)isAsynchronous {
    return [self isConcurrent];
}

- (BOOL)isExecuting {
    os_unfair_lock_lock(&_opLock);
    BOOL e = executing ? YES : NO;
    os_unfair_lock_unlock(&_opLock);
    return e;
}

- (BOOL)isFinished {
    os_unfair_lock_lock(&_opLock);
    BOOL f = finished ? YES : NO;
    os_unfair_lock_unlock(&_opLock);
    return f;
}

- (BOOL)isReady {
    os_unfair_lock_lock(&_opLock);
    NSArray *deps = dependencies ? [[NSArray alloc] initWithArray:dependencies] : nil;
    os_unfair_lock_unlock(&_opLock);

    BOOL ready = YES;
    if (deps != nil) {
        for (NSOperation *op in deps) {
            if (![op isFinished]) {
                ready = NO;
                break;
            }
        }
        [deps release];
    }
    return ready;
}

- (void)setCompletionBlock:(void (^)(void))block {
    void (^copied)(void) = block ? Block_copy(block) : NULL;
    os_unfair_lock_lock(&_opLock);
    void (^old)(void) = completionBlock;
    completionBlock = copied;
    os_unfair_lock_unlock(&_opLock);
    if (old != NULL) {
        Block_release(old);
    }
}

- (void (^)(void))completionBlock {
    os_unfair_lock_lock(&_opLock);
    void (^block)(void) = completionBlock ? Block_copy(completionBlock) : NULL;
    os_unfair_lock_unlock(&_opLock);
    return block ? [block autorelease] : NULL;
}

- (void)waitUntilFinished {
    os_unfair_lock_lock(&_opLock);
    if (finished) {
        os_unfair_lock_unlock(&_opLock);
        return;
    }
    if (_finishSem == NULL) {
        _finishSem = dispatch_semaphore_create(0);
    }
    dispatch_semaphore_t sem = _finishSem;
    dispatch_retain(sem);
    os_unfair_lock_unlock(&_opLock);

    dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
    dispatch_semaphore_signal(sem);
    dispatch_release(sem);
}

- (void)start {
    os_unfair_lock_lock(&_opLock);
    BOOL shouldRun = (!executing && !finished);
    BOOL wasCancelled = (cancelled != 0);
    os_unfair_lock_unlock(&_opLock);

    if (shouldRun) {
        if (!wasCancelled) {
            [self willChangeValueForKey:@"isExecuting"];
            os_unfair_lock_lock(&_opLock);
            executing = 1;
            os_unfair_lock_unlock(&_opLock);
            [self didChangeValueForKey:@"isExecuting"];

            [self main];
        }

        [self willChangeValueForKey:@"isExecuting"];
        [self willChangeValueForKey:@"isFinished"];
        os_unfair_lock_lock(&_opLock);
        executing = 0;
        finished = 1;
        os_unfair_lock_unlock(&_opLock);
        [self didChangeValueForKey:@"isFinished"];
        [self didChangeValueForKey:@"isExecuting"];

        [self _edenNotifyFinished];
    }

    void (^block)(void) = NULL;
    os_unfair_lock_lock(&_opLock);
    block = completionBlock;
    completionBlock = NULL;
    os_unfair_lock_unlock(&_opLock);

    if (block != NULL) {
        block();
        Block_release(block);
    }
}

- (void)dealloc {
    [dependencies release];
    [_finishObservers release];
    if (completionBlock != NULL) {
        Block_release(completionBlock);
        completionBlock = NULL;
    }
    if (_finishSem != NULL) {
        dispatch_release(_finishSem);
        _finishSem = NULL;
    }
    [super dealloc];
}

static NSString *NSStringFromQueuePriority(NSOperationQueuePriority priority) {
    switch (priority) {
        case NSOperationQueuePriorityVeryLow:
            return @"very low";
        case NSOperationQueuePriorityLow:
            return @"low";
        case NSOperationQueuePriorityNormal:
            return @"normal";
        case NSOperationQueuePriorityHigh:
            return @"high";
        case NSOperationQueuePriorityVeryHigh:
            return @"very high";
        default:
            return [NSString stringWithFormat:@"%ld", (long)priority];
    }
}

- (NSString *)description {
    return [NSString stringWithFormat:@"%@, priority: %@", [super description], NSStringFromQueuePriority([self queuePriority])];
}

@end

NSString * const NSInvocationOperationVoidResultException = @"NSInvocationOperationVoidResultException";
NSString * const NSInvocationOperationCancelledException = @"NSInvocationOperationCancelledException";

@implementation NSInvocationOperation

- (id)init {
    [self release];
    return nil;
}

- (id)initWithInvocation:(NSInvocation *)invocation {
    if ([super init] == nil) {
        return nil;
    }
    _invocation = [invocation retain];
    [_invocation retainArguments];
    return self;
}

- (id)initWithTarget:(id)target selector:(SEL)selector object:(id)argument {
    NSMethodSignature *signature = [target methodSignatureForSelector:selector];
    NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];

    [invocation setTarget:target];
    [invocation setSelector:selector];
    if ([signature numberOfArguments] > 2) {
        [invocation setArgument:&argument atIndex:2];
    }
    return [self initWithInvocation:invocation];
}

- (NSInvocation *)invocation {
    return _invocation;
}

- (id)result {
    if ([self isCancelled]) {
        [NSException raise:NSInvocationOperationCancelledException format:@""];
    }

    id result = 0;
    if ([[_invocation methodSignature] methodReturnLength] != sizeof(result)) {
        [NSException raise:NSInvocationOperationVoidResultException format:@""];
    }
    [_invocation getReturnValue:&result];
    return result;
}

- (void)dealloc {
    [_invocation release];
    [super dealloc];
}

- (void)main {
    [_invocation invoke];
}

#pragma mark - Debugging

- (NSString *)description {
    return [NSString stringWithFormat:@"%@, selector: %@", [super description], NSStringFromSelector([_invocation selector])];
}

@end
