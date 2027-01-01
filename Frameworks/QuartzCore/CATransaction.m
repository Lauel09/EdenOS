#import <Foundation/Foundation.h>
#import <Foundation/NSThread-Private.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CARenderServer.h>
#import <QuartzCore/CATransaction.h>
#import "CATransactionGroup.h"
#include <pthread.h>

NSString *const kCATransactionAnimationDuration = @"animationDuration";
NSString *const kCATransactionDisableActions = @"disableActions";
NSString *const kCATransactionAnimationTimingFunction = @"animationTimingFunction";
NSString *const kCATransactionCompletionBlock = @"completionBlock";

static pthread_mutex_t s_transaction_lock;
static pthread_once_t s_transaction_lock_once = PTHREAD_ONCE_INIT;

static void initTransactionLock(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&s_transaction_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}

enum {
    kCATransactionPhaseCount = 6,
};

static const CATransactionPhase kCATransactionPhaseOrder[kCATransactionPhaseCount] = {
    kCATransactionPhasePreUpdate,
    kCATransactionPhasePreLayout,
    kCATransactionPhasePostLayout,
    kCATransactionPhasePreCommit,
    kCATransactionPhasePostCommit,
    kCATransactionPhasePostDraw,
};

static int transactionPhaseRank(CATransactionPhase phase) {
    switch (phase) {
        case kCATransactionPhasePreUpdate:
            return 0;
        case kCATransactionPhasePreLayout:
            return 1;
        case kCATransactionPhasePostLayout:
            return 2;
        case kCATransactionPhasePreCommit:
            return 3;
        case kCATransactionPhasePostCommit:
            return 4;
        case kCATransactionPhasePostDraw:
            return 5;
        default:
            return -1;
    }
}

@interface _CATransactionCommitState : NSObject {
  @public
    NSMutableArray *_phaseHandlers[kCATransactionPhaseCount];
    int _currentPhase;
    int _currentRank;
}
@end

@implementation _CATransactionCommitState

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        for (int i = 0; i < kCATransactionPhaseCount; i++) {
            _phaseHandlers[i] = nil;
        }
        _currentPhase = kCATransactionPhaseNull;
        _currentRank = -1;
    }
    return self;
}

- (void)dealloc {
    for (int i = 0; i < kCATransactionPhaseCount; i++) {
        [_phaseHandlers[i] release];
        _phaseHandlers[i] = nil;
    }
    [super dealloc];
}

@end

@implementation CATransaction

static _CATransactionCommitState *commitStateIfPresent(void) {
    NSMutableDictionary *shared = [NSCurrentThread() sharedDictionary];
    return [shared objectForKey:@"CATransactionCommitState"];
}

static _CATransactionCommitState *commitStateForCurrentThread(void) {
    NSMutableDictionary *shared = [NSCurrentThread() sharedDictionary];
    _CATransactionCommitState *state = [shared objectForKey:@"CATransactionCommitState"];

    if (state == nil) {
        state = [[_CATransactionCommitState alloc] init];
        [shared setObject:state forKey:@"CATransactionCommitState"];
        [state release];
    }

    return state;
}

static void enqueueCommitHandler(_CATransactionCommitState *state,
                                 CATransactionPhase phase,
                                 void (^block)(void)) {
    int idx = (int)phase;
    NSMutableArray *list = state->_phaseHandlers[idx];
    if (list == nil) {
        list = [[NSMutableArray alloc] init];
        state->_phaseHandlers[idx] = list;
    }
    void (^copied)(void) = [block copy];
    if (copied != nil) {
        [list addObject:copied];
        [copied release];
    }
}

static void runCommitPhase(_CATransactionCommitState *state,
                           CATransactionPhase phase,
                           int rank) {
    state->_currentPhase = (int)phase;
    state->_currentRank = rank;

    NSMutableArray *list = state->_phaseHandlers[(int)phase];
    if (list == nil || [list count] == 0) {
        return;
    }

    NSArray *snapshot = [[NSArray alloc] initWithArray:list];
    [list removeAllObjects];
    @try {
        for (NSInteger i = (NSInteger)[snapshot count] - 1; i >= 0; i--) {
            void (^handler)(void) = [snapshot objectAtIndex:(NSUInteger)i];
            if (handler != nil) {
                handler();
            }
        }
    } @finally {
        [snapshot release];
    }
}

static void runCommitHandlersAndFlush(void) {
    _CATransactionCommitState *state = commitStateIfPresent();
    if (state == nil || state->_currentRank >= 0) {
        _CACommitAllClients();
        return;
    }

    [state retain];
    @try {
        for (int rank = 0; rank < 4; rank++) {
            runCommitPhase(state, kCATransactionPhaseOrder[rank], rank);
        }
        _CACommitAllClients();
        for (int rank = 4; rank < kCATransactionPhaseCount; rank++) {
            runCommitPhase(state, kCATransactionPhaseOrder[rank], rank);
        }
    } @finally {
        state->_currentPhase = kCATransactionPhaseNull;
        state->_currentRank = -1;
        [state release];
    }
}

static NSMutableArray *transactionStack(void) {
    NSMutableDictionary *shared = [NSCurrentThread() sharedDictionary];
    id stack = [shared objectForKey:@"CATransactionStack"];

    if (stack == nil) {
        stack = [NSMutableArray array];
        [shared setObject:stack forKey:@"CATransactionStack"];
    }

    return stack;
}

static CATransactionGroup *currentTransactionGroup(void) {
    return [transactionStack() lastObject];
}

+ (BOOL)_hasOpenTransaction {
    return [transactionStack() count] > 0;
}

static CATransactionGroup *createImplicitTransactionGroupIfNeeded(void) {
    CATransactionGroup *check = currentTransactionGroup();

    if (check == nil) {
        check = [[CATransactionGroup alloc] init];

        [transactionStack() addObject:check];
        [check release];
        [[NSRunLoop currentRunLoop] performSelector:@selector(commit)
                                             target:[CATransaction class]
                                           argument:nil
                                              order:0
                                              modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
    }

    return check;
}

+ (id)valueForKey:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    NSArray *stack = transactionStack();

    for (NSInteger i = (NSInteger)[stack count] - 1; i >= 0; i--) {
        id value = [[stack objectAtIndex:(NSUInteger)i] valueForKey:key];

        if (value != nil) {
            if (value == [NSNull null]) {
                if ([key isEqualToString:kCATransactionAnimationDuration]) {
                    return [NSNumber numberWithDouble:0.0];
                }
                if ([key isEqualToString:kCATransactionDisableActions]) {
                    return [NSNumber numberWithBool:NO];
                }
                return nil;
            }
            return value;
        }
    }

    if ([key isEqualToString:kCATransactionAnimationDuration]) {
        return [NSNumber numberWithDouble:0.25];
    }
    if ([key isEqualToString:kCATransactionDisableActions]) {
        return [NSNumber numberWithBool:NO];
    }

    return nil;
}

+ (BOOL)disableActions {
    return [[self valueForKey:kCATransactionDisableActions] boolValue];
}

+ (CFTimeInterval)animationDuration {
    return [[self valueForKey:kCATransactionAnimationDuration] doubleValue];
}

+ (CAMediaTimingFunction *)animationTimingFunction {
    return [self valueForKey:kCATransactionAnimationTimingFunction];
}

+ (void)setAnimationDuration:(CFTimeInterval)value {
    [self setValue:[NSNumber numberWithDouble:value] forKey:kCATransactionAnimationDuration];
}

+ (void)setAnimationTimingFunction:(CAMediaTimingFunction *)value {
    [self setValue:value forKey:kCATransactionAnimationTimingFunction];
}

+ (void (^)(void))completionBlock {
    return [self valueForKey:kCATransactionCompletionBlock];
}

+ (void)setCompletionBlock:(void (^)(void))value {
    void (^copied)(void) = value != nil ? [[value copy] autorelease] : nil;
    [self setValue:copied forKey:kCATransactionCompletionBlock];
}

+ (void)_runCompletionBlock:(id)block {
    void (^completion)(void) = block;

    if (completion != nil) {
        completion();
    }
}

+ (void)setDisableActions:(BOOL)value {
    [self setValue:[NSNumber numberWithBool:value] forKey:kCATransactionDisableActions];
}

+ (void)setValue:(id)value forKey:(NSString *)key {
    if (key == nil) {
        return;
    }
    if (value != nil && [key isEqualToString:kCATransactionCompletionBlock]) {
        value = [[value copy] autorelease];
    }
    [createImplicitTransactionGroupIfNeeded() setValue:value forKey:key];
}

+ (BOOL)addCommitHandler:(void (^)(void))block forPhase:(CATransactionPhase)phase {
    _CATransactionCommitState *state = commitStateForCurrentThread();

    if (phase == kCATransactionPhaseNull) {
        [NSException raise:@"CATransaction"
                    format:@"cannot add handler to %d from %d", (int)phase, state->_currentPhase];
    }
    if (block == nil) {
        return NO;
    }

    int targetRank = transactionPhaseRank(phase);
    if (targetRank < 0) {
        return NO;
    }

    if (state->_currentRank >= 0) {
        if (targetRank == state->_currentRank) {
            return NO;
        }
        enqueueCommitHandler(state, phase, block);
        return targetRank > state->_currentRank;
    }

    enqueueCommitHandler(state, phase, block);
    return YES;
}

+ (void)begin {
    CATransactionGroup *group = [[CATransactionGroup alloc] init];

    [transactionStack() addObject:group];
    [group release];
}

+ (void)commit {
    NSMutableArray *stack = transactionStack();

    if ([stack count] > 0) {
        CATransactionGroup *group = [stack lastObject];
        id completion = [group valueForKey:kCATransactionCompletionBlock];
        if (completion == [NSNull null]) {
            completion = nil;
        }
        if (completion != nil) {
            completion = [completion copy];
        }

        [stack removeLastObject];
        if (completion != nil) {
            [[NSRunLoop currentRunLoop]
                performSelector:@selector(_runCompletionBlock:)
                         target:[CATransaction class]
                       argument:completion
                          order:0
                          modes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
            [completion release];
        }
    }
    if ([stack count] == 0) {
        runCommitHandlersAndFlush();
    }
}

+ (void)flush {
    _CACommitAllClients();
}

+ (void)lock {
    pthread_once(&s_transaction_lock_once, initTransactionLock);
    pthread_mutex_lock(&s_transaction_lock);
}

+ (void)unlock {
    pthread_once(&s_transaction_lock_once, initTransactionLock);
    pthread_mutex_unlock(&s_transaction_lock);
}

@end
