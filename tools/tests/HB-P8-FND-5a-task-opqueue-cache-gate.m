/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-FND-5a-task-opqueue-cache-gate.m — Differential parity probe for
 * P8-FND-5a: NSTask (posix_spawn + DISPATCH_SOURCE_TYPE_PROC), NSOperationQueue
 * (libdispatch, underlyingQueue, addBarrierBlock:, dependencies, KVO), and
 * NSCache (os_unfair_lock LRU eviction, re-entrant delegate, NSDiscardableContent).
 */

#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *key, NSString *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? [val UTF8String] : "(nil)");
    fflush(stdout);
}

static void emit_check_int(const char *key, long long val) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, val);
    fflush(stdout);
}

static void check_assert(int cond, const char *desc) {
    if (!cond) {
        g_fails++;
        fprintf(stderr, "FAIL: %s\n", desc);
        fflush(stderr);
    }
}

/* =========================================================================
 * Helper classes for NSOperation KVO & NSCache delegate / NSDiscardableContent
 * ========================================================================= */

@interface KVOTracker : NSObject
@property (atomic) int executingChanges;
@property (atomic) int finishedChanges;
@property (atomic) int cancelledChanges;
@end

@implementation KVOTracker
- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context {
    (void)object;
    (void)change;
    (void)context;
    if ([keyPath isEqualToString:@"isExecuting"]) {
        self.executingChanges++;
    } else if ([keyPath isEqualToString:@"isFinished"]) {
        self.finishedChanges++;
    } else if ([keyPath isEqualToString:@"isCancelled"]) {
        self.cancelledChanges++;
    }
}
@end

@interface ReentrantCacheDelegate : NSObject <NSCacheDelegate>
@property (nonatomic, assign) NSCache *cache;
@property (nonatomic, strong) NSMutableArray *evicted;
@property (atomic) int reentrantReads;
@end

@implementation ReentrantCacheDelegate
- (instancetype)init {
    self = [super init];
    if (self) {
        _evicted = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)cache:(NSCache *)cache willEvictObject:(id)obj {
    @synchronized(self) {
        [self.evicted addObject:[obj description]];
    }
    /* Re-entrant metadata read inside delegate must NOT deadlock. */
    (void)[cache name];
    (void)[cache countLimit];
    self.reentrantReads++;
}
@end

@interface TestDiscardable : NSObject <NSDiscardableContent> {
    BOOL _discarded;
    int _accessCount;
}
@property (nonatomic, copy) NSString *tag;
@end

@implementation TestDiscardable
- (instancetype)initWithTag:(NSString *)tag {
    self = [super init];
    if (self) {
        _tag = [tag copy];
        _discarded = NO;
        _accessCount = 0;
    }
    return self;
}
- (BOOL)beginContentAccess {
    if (_discarded) return NO;
    _accessCount++;
    return YES;
}
- (void)endContentAccess {
    if (_accessCount > 0) _accessCount--;
}
- (void)discardContentIfPossible {
    if (_accessCount == 0) _discarded = YES;
}
- (BOOL)isContentDiscarded {
    return _discarded;
}
- (NSString *)description {
    return self.tag;
}
@end

/* =========================================================================
 * 1. NSTask tests (posix_spawn + DISPATCH_SOURCE_TYPE_PROC)
 * ========================================================================= */

static void test_nstask(void) {
    /* 1a. stdout + stderr NSPipe capture + executableURL + launchAndReturnError: */
    {
        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
        task.arguments = @[@"-c", @"printf 'out-line-1'; printf 'err-line-2' >&2"];
        NSPipe *outPipe = [NSPipe pipe];
        NSPipe *errPipe = [NSPipe pipe];
        task.standardOutput = outPipe;
        task.standardError = errPipe;

        NSError *err = nil;
        BOOL ok = [task launchAndReturnError:&err];
        check_assert(ok && err == nil, "nstask_stdio launchAndReturnError");

        NSData *outData = [[outPipe fileHandleForReading] readDataToEndOfFile];
        NSData *errData = [[errPipe fileHandleForReading] readDataToEndOfFile];
        [task waitUntilExit];

        NSString *outStr = [[NSString alloc] initWithData:outData encoding:NSUTF8StringEncoding];
        NSString *errStr = [[NSString alloc] initWithData:errData encoding:NSUTF8StringEncoding];
        emit_check("task_stdout", outStr);
        emit_check("task_stderr", errStr);
        emit_check_int("task_exit0_status", task.terminationStatus);
        emit_check_int("task_exit0_reason", (long long)task.terminationReason);
        emit_check_int("task_exit0_running", task.isRunning ? 1 : 0);
    }

    /* 1b. Non-zero exit code + async terminationHandler */
    {
        dispatch_semaphore_t handlerSem = dispatch_semaphore_create(0);
        __block int handlerStatus = -1;
        __block long long handlerReason = -1;

        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
        task.arguments = @[@"-c", @"exit 42"];
        task.terminationHandler = ^(NSTask *t) {
            handlerStatus = t.terminationStatus;
            handlerReason = (long long)t.terminationReason;
            dispatch_semaphore_signal(handlerSem);
        };
        NSError *err = nil;
        BOOL ok = [task launchAndReturnError:&err];
        check_assert(ok && err == nil, "nstask_exit42 launch");
        [task waitUntilExit];
        long waited = dispatch_semaphore_wait(
            handlerSem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_assert(waited == 0, "nstask_exit42 terminationHandler fired");

        emit_check_int("task_exit42_status", task.terminationStatus);
        emit_check_int("task_exit42_reason", (long long)task.terminationReason);
        emit_check_int("task_exit42_handler_status", handlerStatus);
        emit_check_int("task_exit42_handler_reason", handlerReason);
    }

    /* 1c. Uncaught signal termination reason */
    {
        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
        task.arguments = @[@"-c", @"kill -TERM $$"];
        NSError *err = nil;
        BOOL ok = [task launchAndReturnError:&err];
        check_assert(ok && err == nil, "nstask_sigterm launch");
        [task waitUntilExit];
        emit_check_int("task_sigterm_status", task.terminationStatus);
        emit_check_int("task_sigterm_reason", (long long)task.terminationReason);
    }

    /* 1d. currentDirectoryURL + environment + stdin pipe */
    {
        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
        task.currentDirectoryURL = [NSURL fileURLWithPath:@"/tmp"];
        task.environment = @{@"EDEN_TEST_VAR": @"p8fnd5a", @"PATH": @"/bin:/usr/bin"};
        task.arguments = @[@"-c", @"read line; printf '%s|%s|%s' \"$(basename \"$(pwd)\")\" \"$EDEN_TEST_VAR\" \"$line\""];
        NSPipe *inPipe = [NSPipe pipe];
        NSPipe *outPipe = [NSPipe pipe];
        task.standardInput = inPipe;
        task.standardOutput = outPipe;

        NSError *err = nil;
        BOOL ok = [task launchAndReturnError:&err];
        check_assert(ok && err == nil, "nstask_env_stdin launch");

        NSData *inData = [@"stdin-ok\n" dataUsingEncoding:NSUTF8StringEncoding];
        [[inPipe fileHandleForWriting] writeData:inData];
        [[inPipe fileHandleForWriting] closeFile];

        NSData *outData = [[outPipe fileHandleForReading] readDataToEndOfFile];
        [task waitUntilExit];
        NSString *outStr = [[NSString alloc] initWithData:outData encoding:NSUTF8StringEncoding];
        emit_check("task_cwd_env_stdin", outStr);
    }

    /* 1e. Missing executable returns NO + NSError */
    {
        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/nonexistent/eden_no_such_bin"];
        NSError *err = nil;
        BOOL ok = [task launchAndReturnError:&err];
        emit_check_int("task_missing_ok", ok ? 1 : 0);
        emit_check_int("task_missing_has_err", err != nil ? 1 : 0);
    }

    /* 1f. Concurrent NSTask launches (8 parallel tasks capturing unique stdout) */
    {
        dispatch_group_t grp = dispatch_group_create();
        dispatch_queue_t conc = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        __block atomic_int okCount = 0;

        for (int i = 0; i < 8; i++) {
            dispatch_group_async(grp, conc, ^{
                @autoreleasepool {
                    NSTask *t = [[NSTask alloc] init];
                    t.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
                    t.arguments = @[@"-c", [NSString stringWithFormat:@"printf 'w%d'", i]];
                    NSPipe *p = [NSPipe pipe];
                    t.standardOutput = p;
                    NSError *err = nil;
                    if ([t launchAndReturnError:&err]) {
                        NSData *d = [[p fileHandleForReading] readDataToEndOfFile];
                        [t waitUntilExit];
                        NSString *s = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
                        NSString *exp = [NSString stringWithFormat:@"w%d", i];
                        if ([s isEqualToString:exp] && t.terminationStatus == 0) {
                            atomic_fetch_add(&okCount, 1);
                        }
                    }
                }
            });
        }
        dispatch_group_wait(grp, DISPATCH_TIME_FOREVER);
        int passed = atomic_load(&okCount);
        check_assert(passed == 8, "nstask_concurrent_8");
        emit_check_int("task_concurrent_8", passed);
    }
}

/* =========================================================================
 * 2. NSOperationQueue & NSOperation tests (libdispatch)
 * ========================================================================= */

static void test_nsoperationqueue(void) {
    /* 2a. Serial queue (maxConcurrentOperationCount = 1) + FIFO ordering */
    {
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        q.maxConcurrentOperationCount = 1;
        NSMutableArray *log = [NSMutableArray array];
        __block atomic_int active = 0;
        __block atomic_int maxActive = 0;

        for (int i = 1; i <= 5; i++) {
            [q addOperationWithBlock:^{
                int cur = atomic_fetch_add(&active, 1) + 1;
                int prev = atomic_load(&maxActive);
                while (cur > prev && !atomic_compare_exchange_weak(&maxActive, &prev, cur)) {}
                @synchronized(log) {
                    [log addObject:[NSString stringWithFormat:@"%d", i]];
                }
                atomic_fetch_sub(&active, 1);
            }];
        }
        [q waitUntilAllOperationsAreFinished];
        emit_check("opq_serial_order", [log componentsJoinedByString:@","]);
        emit_check_int("opq_serial_max_active", atomic_load(&maxActive));
    }

    /* 2b. underlyingQueue dispatch_queue_t */
    {
        static const char *kQueueKey = "eden_uq_key";
        dispatch_queue_t uq = dispatch_queue_create("org.edenos.test.underlying", DISPATCH_QUEUE_SERIAL);
        dispatch_queue_set_specific(uq, kQueueKey, (void *)0x1234, NULL);

        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        q.underlyingQueue = uq;
        __block int onUnderlying = 0;
        __block int currentMatches = 0;

        [q addOperationWithBlock:^{
            if (dispatch_get_specific(kQueueKey) == (void *)0x1234) {
                onUnderlying = 1;
            }
            if ([NSOperationQueue currentQueue] == q) {
                currentMatches = 1;
            }
        }];
        [q waitUntilAllOperationsAreFinished];
        emit_check_int("opq_underlying_match", onUnderlying);
        emit_check_int("opq_current_queue_match", currentMatches);
    }

    /* 2c. Dependency graph (C depends on A & B; B depends on A => A,B,C) */
    {
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        q.maxConcurrentOperationCount = 4;
        NSMutableArray *order = [NSMutableArray array];

        NSBlockOperation *opA = [NSBlockOperation blockOperationWithBlock:^{
            @synchronized(order) { [order addObject:@"A"]; }
        }];
        NSBlockOperation *opB = [NSBlockOperation blockOperationWithBlock:^{
            @synchronized(order) { [order addObject:@"B"]; }
        }];
        NSBlockOperation *opC = [NSBlockOperation blockOperationWithBlock:^{
            @synchronized(order) { [order addObject:@"C"]; }
        }];
        [opB addDependency:opA];
        [opC addDependency:opA];
        [opC addDependency:opB];

        /* Add in reverse order to ensure dependency graph enforces A -> B -> C */
        [q addOperations:@[opC, opB, opA] waitUntilFinished:YES];
        emit_check("opq_dep_order", [order componentsJoinedByString:@","]);
    }

    /* 2d. addBarrierBlock: ordering (all pre-ops before barrier, all post-ops after) */
    {
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        q.maxConcurrentOperationCount = 4;
        __block atomic_int preDone = 0;
        __block int preAtBarrier = -1;
        __block atomic_int barrierDone = 0;
        __block atomic_int postSawBarrier = 0;

        for (int i = 0; i < 4; i++) {
            [q addOperationWithBlock:^{
                atomic_fetch_add(&preDone, 1);
            }];
        }
        [q addBarrierBlock:^{
            preAtBarrier = atomic_load(&preDone);
            atomic_store(&barrierDone, 1);
        }];
        for (int i = 0; i < 4; i++) {
            [q addOperationWithBlock:^{
                if (atomic_load(&barrierDone) == 1) {
                    atomic_fetch_add(&postSawBarrier, 1);
                }
            }];
        }
        [q waitUntilAllOperationsAreFinished];
        emit_check_int("opq_barrier_pre", preAtBarrier);
        emit_check_int("opq_barrier_post", atomic_load(&postSawBarrier));
    }

    /* 2e. isSuspended pause/resume + cancelAllOperations */
    {
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        q.suspended = YES;
        __block atomic_int ran = 0;
        NSBlockOperation *op1 = [NSBlockOperation blockOperationWithBlock:^{
            atomic_fetch_add(&ran, 1);
        }];
        NSBlockOperation *op2 = [NSBlockOperation blockOperationWithBlock:^{
            atomic_fetch_add(&ran, 1);
        }];
        [q addOperation:op1];
        [q addOperation:op2];
        int ranWhileSuspended = atomic_load(&ran);
        [op1 cancel];
        q.suspended = NO;
        [q waitUntilAllOperationsAreFinished];
        emit_check_int("opq_suspended_before", ranWhileSuspended);
        emit_check_int("opq_cancel_ran_count", atomic_load(&ran));
        emit_check_int("opq_op1_cancelled", op1.isCancelled ? 1 : 0);
        emit_check_int("opq_op1_finished", op1.isFinished ? 1 : 0);
    }

    /* 2f. KVO isExecuting / isFinished / isCancelled + completionBlock */
    {
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        KVOTracker *tracker = [[KVOTracker alloc] init];
        dispatch_semaphore_t compSem = dispatch_semaphore_create(0);
        __block int compFired = 0;

        NSBlockOperation *op = [NSBlockOperation blockOperationWithBlock:^{
            /* no-op body */
        }];
        [op addObserver:tracker forKeyPath:@"isExecuting" options:0 context:NULL];
        [op addObserver:tracker forKeyPath:@"isFinished" options:0 context:NULL];
        op.completionBlock = ^{
            compFired = 1;
            dispatch_semaphore_signal(compSem);
        };
        [q addOperation:op];
        [q waitUntilAllOperationsAreFinished];
        long waited = dispatch_semaphore_wait(
            compSem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_assert(waited == 0, "opq_kvo completionBlock fired");

        [op removeObserver:tracker forKeyPath:@"isExecuting"];
        [op removeObserver:tracker forKeyPath:@"isFinished"];

        emit_check_int("opq_kvo_exec_ge2", tracker.executingChanges >= 2 ? 1 : 0);
        emit_check_int("opq_kvo_fin_ge1", tracker.finishedChanges >= 1 ? 1 : 0);
        emit_check_int("opq_completion_fired", compFired);
    }
}

/* =========================================================================
 * 3. NSCache tests (countLimit, totalCostLimit, delegate, NSDiscardableContent,
 *    8-thread concurrent stress)
 * ========================================================================= */

typedef struct {
    __unsafe_unretained NSCache *cache;
    int tid;
    atomic_int *opsDone;
} CacheStressArg;

static void *cache_stress_worker(void *arg) {
    CacheStressArg *a = (CacheStressArg *)arg;
    @autoreleasepool {
        for (int i = 0; i < 200; i++) {
            NSString *k = [NSString stringWithFormat:@"k_%d_%d", a->tid, i % 16];
            NSString *v = [NSString stringWithFormat:@"v_%d_%d", a->tid, i];
            [a->cache setObject:v forKey:k cost:(NSUInteger)((i % 5) + 1)];
            (void)[a->cache objectForKey:k];
            if ((i % 7) == 0) {
                [a->cache removeObjectForKey:k];
            }
            atomic_fetch_add(a->opsDone, 1);
        }
    }
    return NULL;
}

static void test_nscache(void) {
    /* 3a. Basic set/get + countLimit + re-entrant delegate */
    {
        NSCache *c = [[NSCache alloc] init];
        c.name = @"p8-fnd-5a-cache";
        c.countLimit = 2;
        ReentrantCacheDelegate *del = [[ReentrantCacheDelegate alloc] init];
        del.cache = c;
        c.delegate = del;

        [c setObject:@"val1" forKey:@"k1"];
        [c setObject:@"val2" forKey:@"k2"];
        /* Touch k1 so it is recently used, then insert k3 to force eviction. */
        NSString *hit1 = [c objectForKey:@"k1"];
        [c setObject:@"val3" forKey:@"k3"];

        int liveCount = ([c objectForKey:@"k1"] != nil ? 1 : 0) +
                        ([c objectForKey:@"k2"] != nil ? 1 : 0) +
                        ([c objectForKey:@"k3"] != nil ? 1 : 0);
        emit_check("cache_hit1", hit1);
        emit_check_int("cache_count_le2", liveCount <= 2 ? 1 : 0);
        emit_check_int("cache_evicted_ge1", del.evicted.count >= 1 ? 1 : 0);
        emit_check_int("cache_reentrant_ge1", del.reentrantReads >= 1 ? 1 : 0);

        [c removeAllObjects];
        int afterClear = ([c objectForKey:@"k1"] != nil ? 1 : 0) +
                         ([c objectForKey:@"k2"] != nil ? 1 : 0) +
                         ([c objectForKey:@"k3"] != nil ? 1 : 0);
        emit_check_int("cache_after_removeall", afterClear);
        c.delegate = nil;
    }

    /* 3b. totalCostLimit eviction */
    {
        NSCache *c = [[NSCache alloc] init];
        c.totalCostLimit = 10;
        ReentrantCacheDelegate *del = [[ReentrantCacheDelegate alloc] init];
        del.cache = c;
        c.delegate = del;

        [c setObject:@"c1" forKey:@"a" cost:4];
        [c setObject:@"c2" forKey:@"b" cost:4];
        [c setObject:@"c3" forKey:@"c" cost:4]; /* total 12 > 10 => must evict >=1 */

        int liveCost = ([c objectForKey:@"a"] != nil ? 4 : 0) +
                       ([c objectForKey:@"b"] != nil ? 4 : 0) +
                       ([c objectForKey:@"c"] != nil ? 4 : 0);
        emit_check_int("cache_cost_le10", liveCost <= 10 ? 1 : 0);
        emit_check_int("cache_cost_evicted_ge1", del.evicted.count >= 1 ? 1 : 0);
        c.delegate = nil;
    }

    /* 3c. NSDiscardableContent auto-eviction when discarded */
    {
        NSCache *c = [[NSCache alloc] init];
        c.evictsObjectsWithDiscardedContent = YES;
        TestDiscardable *d = [[TestDiscardable alloc] initWithTag:@"disc1"];
        [c setObject:d forKey:@"dk"];
        id before = [c objectForKey:@"dk"];
        [d discardContentIfPossible];
        id after = [c objectForKey:@"dk"];
        emit_check_int("cache_disc_before_hit", before != nil ? 1 : 0);
        emit_check_int("cache_disc_after_nil", after == nil ? 1 : 0);
    }

    /* 3d. 8-thread concurrent NSCache stress with countLimit + totalCostLimit + delegate */
    {
        NSCache *c = [[NSCache alloc] init];
        c.countLimit = 24;
        c.totalCostLimit = 64;
        ReentrantCacheDelegate *del = [[ReentrantCacheDelegate alloc] init];
        del.cache = c;
        c.delegate = del;

        pthread_t threads[8];
        CacheStressArg args[8];
        atomic_int opsDone = 0;

        for (int i = 0; i < 8; i++) {
            args[i].cache = c;
            args[i].tid = i;
            args[i].opsDone = &opsDone;
            pthread_create(&threads[i], NULL, cache_stress_worker, &args[i]);
        }
        for (int i = 0; i < 8; i++) {
            pthread_join(threads[i], NULL);
        }
        int totalOps = atomic_load(&opsDone);
        check_assert(totalOps == 1600, "cache_stress_8thread_ops");
        emit_check_int("cache_stress_8thread_ops", totalOps);
        c.delegate = nil;
    }
}

int main(void) {
    @autoreleasepool {
        test_nstask();
        test_nsoperationqueue();
        test_nscache();
    }
    printf("CHECKS=%d\nFAILS=%d\nHB-P8-FND-5A-PROBE-DONE\n", g_checks, g_fails);
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
