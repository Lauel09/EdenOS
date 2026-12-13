/* ravynOS NSProgress, clean-room from the public Foundation/NSProgress.h
   interface and host behaviour probes (tools/tests/diff-cf). */
#import <Foundation/NSProgress.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSException.h>
#import <Foundation/NSByteCountFormatter.h>
#import <Foundation/NSValue.h>
#import <objc/objc.h>
#import <Block.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

@interface _NSProgressChild : NSObject {
    NSProgress *_child;
    long long _pending;
    BOOL _credited;
}
- (instancetype)initWithChild:(NSProgress *)child pending:(long long)pending;
@property (assign) NSProgress *child;
@property long long pending;
@property BOOL credited;
@end

@implementation _NSProgressChild
@synthesize child = _child;
@synthesize pending = _pending;
@synthesize credited = _credited;
- (instancetype)initWithChild:(NSProgress *)child pending:(long long)pending {
    self = [super init];
    if (self) {
        _child = [child retain];
        _pending = pending;
        _credited = NO;
    }
    return self;
}
- (void)dealloc {
    [_child release];
    [super dealloc];
}
@end

static NSMutableArray *F12CurrentStack(void) {
    NSMutableDictionary *td = [[NSThread currentThread] threadDictionary];
    NSMutableArray *stack = [td objectForKey:@"__f12ProgressStack"];
    if (!stack) {
        stack = [NSMutableArray array];
        [td setObject:stack forKey:@"__f12ProgressStack"];
    }
    return stack;
}

static NSString *F12DurationString(double value) {
    long long s = (long long)value;
    if (s < 0) s = 0;
    long long day = s / 86400;
    long long hour = (s % 86400) / 3600;
    long long min = (s % 3600) / 60;
    long long sec = s % 60;
    NSMutableArray *parts = [NSMutableArray array];
    if (day) [parts addObject:[NSString stringWithFormat:@"%lld %@", day, day == 1 ? @"day" : @"days"]];
    if (hour) [parts addObject:[NSString stringWithFormat:@"%lld %@", hour, hour == 1 ? @"hour" : @"hours"]];
    if (min) [parts addObject:[NSString stringWithFormat:@"%lld %@", min, min == 1 ? @"minute" : @"minutes"]];
    if (sec || [parts count] == 0) [parts addObject:[NSString stringWithFormat:@"%lld %@", sec, sec == 1 ? @"second" : @"seconds"]];
    return [parts componentsJoinedByString:@", "];
}

static NSString *F12ByteString(long long v) {
    return [NSByteCountFormatter stringFromByteCount:v countStyle:NSByteCountFormatterCountStyleFile];
}

static NSString *F12FileVerb(NSString *opKind) {
    if (!opKind) return @"Processing";
    if ([opKind isEqualToString:NSProgressFileOperationKindDownloading]) return @"Downloading";
    if ([opKind isEqualToString:NSProgressFileOperationKindCopying]) return @"Copying";
    if ([opKind isEqualToString:NSProgressFileOperationKindUploading]) return @"Uploading";
    if ([opKind isEqualToString:NSProgressFileOperationKindReceiving]) return @"Receiving";
    if ([opKind isEqualToString:NSProgressFileOperationKindDuplicating]) return @"Duplicating";
    if ([opKind isEqualToString:NSProgressFileOperationKindDecompressingAfterDownloading]) return @"Decompressing";
    NSString *prefix = @"NSProgressFileOperationKind";
    if ([opKind hasPrefix:prefix]) return [opKind substringFromIndex:[prefix length]];
    return @"Processing";
}

static void F12UnimplOnce(const char *sym) {
    static int loggedPublish, loggedUnpublish, loggedSub, loggedRemove;
    int *slot = NULL;
    if (!strcmp(sym, "publish")) slot = &loggedPublish;
    else if (!strcmp(sym, "unpublish")) slot = &loggedUnpublish;
    else if (!strcmp(sym, "addSubscriberForFileURL")) slot = &loggedSub;
    else if (!strcmp(sym, "removeSubscriber")) slot = &loggedRemove;
    if (slot && !*slot) {
        *slot = 1;
        fprintf(stderr, "[EDEN-UNIMPL] NSProgress %s\n", sym);
    }
}

@interface NSProgress ()
- (void)_maybeCreditToParent;
- (void)_childDidFinish:(NSProgress *)child;
- (void)_addChildInternal:(NSProgress *)child pending:(long long)pending;
- (void)_attachToCurrentFrame;
- (void)_consumeDiscreteFrame;
@end

@implementation NSProgress

+ (NSProgress *)currentProgress {
    NSMutableArray *stack = F12CurrentStack();
    if ([stack count] == 0) return nil;
    return [[stack lastObject] objectForKey:@"progress"];
}

- (instancetype)initWithParent:(NSProgress *)parent userInfo:(NSDictionary *)userInfo {
    self = [super init];
    if (self) {
        _userInfo = userInfo ? [[userInfo mutableCopy] retain] : [[NSMutableDictionary alloc] init];
        _children = [[NSMutableArray alloc] init];
        _cancellable = YES;
        _parent = parent;
        if (parent) {
            long long pending = 0;
            NSMutableArray *stack = F12CurrentStack();
            if ([stack count] > 0) {
                NSMutableDictionary *frame = [stack lastObject];
                if ([frame objectForKey:@"progress"] == parent && ![[frame objectForKey:@"consumed"] boolValue]) {
                    pending = [[frame objectForKey:@"pending"] longLongValue];
                    [frame setObject:[NSNumber numberWithBool:YES] forKey:@"consumed"];
                }
            }
            [parent _addChildInternal:self pending:pending];
        }
    }
    return self;
}

- (void)dealloc {
    for (_NSProgressChild *att in _children) {
        if (att.child->_parent == self) att.child->_parent = nil;
    }
    [_children release];
    [_userInfo release];
    [_kind release];
    [_localizedDescription release];
    [_localizedAdditionalDescription release];
    if (_cancellationHandler) Block_release(_cancellationHandler);
    if (_pausingHandler) Block_release(_pausingHandler);
    if (_resumingHandler) Block_release(_resumingHandler);
    [super dealloc];
}

- (void)_addChildInternal:(NSProgress *)child pending:(long long)pending {
    _NSProgressChild *att = [[_NSProgressChild alloc] initWithChild:child pending:pending];
    [_children addObject:att];
    [att release];
    child->_parent = self;
    child->_pendingFromParent = pending;
    child->_creditedToParent = NO;
    if ([child isFinished]) {
        att.credited = YES;
        child->_creditedToParent = YES;
        _completedUnitCount += pending;
        [self _maybeCreditToParent];
    }
}

- (void)_attachToCurrentFrame {
    NSMutableArray *stack = F12CurrentStack();
    if ([stack count] == 0) return;
    NSMutableDictionary *frame = [stack lastObject];
    if ([[frame objectForKey:@"consumed"] boolValue]) return;
    [frame setObject:[NSNumber numberWithBool:YES] forKey:@"consumed"];
    NSProgress *parent = [frame objectForKey:@"progress"];
    [parent _addChildInternal:self pending:[[frame objectForKey:@"pending"] longLongValue]];
}

- (void)_consumeDiscreteFrame {
    NSMutableArray *stack = F12CurrentStack();
    if ([stack count] == 0) return;
    NSMutableDictionary *frame = [stack lastObject];
    if ([[frame objectForKey:@"consumed"] boolValue]) return;
    [frame setObject:[NSNumber numberWithBool:YES] forKey:@"consumed"];
    [frame setObject:[frame objectForKey:@"pending"] forKey:@"discPending"];
}

+ (NSProgress *)progressWithTotalUnitCount:(long long)unitCount {
    NSProgress *p = [[self alloc] initWithParent:nil userInfo:nil];
    p->_totalUnitCount = unitCount;
    [p _attachToCurrentFrame];
    return [p autorelease];
}

+ (NSProgress *)discreteProgressWithTotalUnitCount:(long long)unitCount {
    NSProgress *p = [[self alloc] initWithParent:nil userInfo:nil];
    p->_totalUnitCount = unitCount;
    [p _consumeDiscreteFrame];
    return [p autorelease];
}

+ (NSProgress *)progressWithTotalUnitCount:(long long)unitCount parent:(NSProgress *)parent pendingUnitCount:(long long)pending {
    NSProgress *p = [[self alloc] initWithParent:nil userInfo:nil];
    p->_totalUnitCount = unitCount;
    if (parent) [parent addChild:p withPendingUnitCount:pending];
    return [p autorelease];
}

- (void)becomeCurrentWithPendingUnitCount:(long long)unitCount {
    NSMutableDictionary *frame = [NSMutableDictionary dictionary];
    [frame setObject:self forKey:@"progress"];
    [frame setObject:[NSNumber numberWithLongLong:unitCount] forKey:@"pending"];
    [frame setObject:[NSNumber numberWithBool:NO] forKey:@"consumed"];
    [frame setObject:[NSNumber numberWithLongLong:0] forKey:@"discPending"];
    [F12CurrentStack() addObject:frame];
}

- (void)resignCurrent {
    NSMutableArray *stack = F12CurrentStack();
    for (NSInteger i = (NSInteger)[stack count] - 1; i >= 0; i--) {
        NSMutableDictionary *frame = [stack objectAtIndex:(NSUInteger)i];
        if ([frame objectForKey:@"progress"] == self) {
            [stack removeObjectAtIndex:(NSUInteger)i];
            long long disc = [[frame objectForKey:@"discPending"] longLongValue];
            if (disc) [self setCompletedUnitCount:_completedUnitCount + disc];
            return;
        }
    }
}

- (void)performAsCurrentWithPendingUnitCount:(long long)unitCount usingBlock:(void (^)(void))work {
    [self becomeCurrentWithPendingUnitCount:unitCount];
    @try {
        if (work) work();
    } @finally {
        [self resignCurrent];
    }
}

- (void)addChild:(NSProgress *)child withPendingUnitCount:(long long)pending {
    if (!child) {
        [NSException raise:NSInvalidArgumentException format:@"addChild:withPendingUnitCount: child is nil"];
    }
    [self _addChildInternal:child pending:pending];
}

- (long long)totalUnitCount { return _totalUnitCount; }
- (void)setTotalUnitCount:(long long)v {
    _totalUnitCount = v;
    [self _maybeCreditToParent];
}

- (long long)completedUnitCount { return _completedUnitCount; }
- (void)setCompletedUnitCount:(long long)v {
    _completedUnitCount = v;
    [self _maybeCreditToParent];
}

- (BOOL)isIndeterminate { return _totalUnitCount <= 0 || _completedUnitCount < 0; }

- (double)fractionCompleted {
    if ([self isIndeterminate]) return 0.0;
    double num = (double)_completedUnitCount;
    for (_NSProgressChild *att in _children) {
        if (!att.credited) num += (double)att.pending * [att.child fractionCompleted];
    }
    return num / (double)_totalUnitCount;
}

- (BOOL)isFinished {
    if ([self isIndeterminate]) return NO;
    return [self fractionCompleted] >= 1.0;
}

- (void)_maybeCreditToParent {
    if (_parent && !_creditedToParent && [self isFinished]) {
        _creditedToParent = YES;
        [_parent _childDidFinish:self];
    }
}

- (void)_childDidFinish:(NSProgress *)child {
    for (_NSProgressChild *att in _children) {
        if (att.child == child && !att.credited) {
            att.credited = YES;
            _completedUnitCount += att.pending;
            break;
        }
    }
    [self _maybeCreditToParent];
}

- (NSString *)localizedDescription {
    if (_localizedDescription) return _localizedDescription;
    if ([self isIndeterminate]) return @"";
    if (_kind && [_kind isEqualToString:NSProgressKindFile]) {
        NSString *verb = F12FileVerb([self fileOperationKind]);
        NSNumber *ftc = [self fileTotalCount];
        if (ftc) {
            long long n = [ftc longLongValue];
            return [NSString stringWithFormat:@"%@ %lld %@\u2026", verb, n, n == 1 ? @"file" : @"files"];
        }
        if ([self fileURL]) return [NSString stringWithFormat:@"%@ 1 file\u2026", verb];
        return [NSString stringWithFormat:@"%@ files\u2026", verb];
    }
    return [NSString stringWithFormat:@"%lld%% completed", (long long)llround([self fractionCompleted] * 100.0)];
}

- (void)setLocalizedDescription:(NSString *)v {
    [_localizedDescription release];
    _localizedDescription = [v copy];
}

- (NSString *)localizedAdditionalDescription {
    if (_localizedAdditionalDescription) return _localizedAdditionalDescription;
    if ([self isIndeterminate]) return @"";
    if (_kind && [_kind isEqualToString:NSProgressKindFile]) {
        NSMutableString *s = [NSMutableString stringWithFormat:@"%@ of %@",
            F12ByteString(_completedUnitCount), F12ByteString(_totalUnitCount)];
        NSString *opKind = [self fileOperationKind];
        NSNumber *tp = [self throughput];
        if (tp && opKind && [opKind isEqualToString:NSProgressFileOperationKindDownloading]) {
            [s appendFormat:@" (%@/s)", F12ByteString([tp longLongValue])];
        }
        NSNumber *est = [self estimatedTimeRemaining];
        if (est) {
            [s appendFormat:@" \u2014 About %@ remaining", F12DurationString([est doubleValue])];
        }
        return s;
    }
    return [NSString stringWithFormat:@"%lld of %lld", _completedUnitCount, _totalUnitCount];
}

- (void)setLocalizedAdditionalDescription:(NSString *)v {
    [_localizedAdditionalDescription release];
    _localizedAdditionalDescription = [v copy];
}

- (BOOL)isCancellable { return _cancellable; }
- (void)setCancellable:(BOOL)v { _cancellable = v; }
- (BOOL)isPausable { return _pausable; }
- (void)setPausable:(BOOL)v { _pausable = v; }
- (BOOL)isCancelled { return _cancelled; }
- (BOOL)isPaused { return _paused; }

- (void (^)(void))cancellationHandler { return (void (^)(void))_cancellationHandler; }
- (void)setCancellationHandler:(void (^)(void))v {
    if (_cancellationHandler) Block_release(_cancellationHandler);
    _cancellationHandler = v ? Block_copy(v) : NULL;
}
- (void (^)(void))pausingHandler { return (void (^)(void))_pausingHandler; }
- (void)setPausingHandler:(void (^)(void))v {
    if (_pausingHandler) Block_release(_pausingHandler);
    _pausingHandler = v ? Block_copy(v) : NULL;
}
- (void (^)(void))resumingHandler { return (void (^)(void))_resumingHandler; }
- (void)setResumingHandler:(void (^)(void))v {
    if (_resumingHandler) Block_release(_resumingHandler);
    _resumingHandler = v ? Block_copy(v) : NULL;
}

- (void)cancel {
    _cancelled = YES;
    if (_cancellationHandler) ((void (^)(void))_cancellationHandler)();
    for (_NSProgressChild *att in [_children copy]) {
        [att.child cancel];
    }
}

- (void)pause {
    _paused = YES;
    if (_pausingHandler) ((void (^)(void))_pausingHandler)();
}

- (void)resume {
    _paused = NO;
    if (_resumingHandler) ((void (^)(void))_resumingHandler)();
}

- (NSDictionary *)userInfo {
    return [[_userInfo copy] autorelease];
}

- (void)setUserInfoObject:(id)object forKey:(NSProgressUserInfoKey)key {
    if (!key) return;
    if (!object) [_userInfo removeObjectForKey:key];
    else [_userInfo setObject:object forKey:key];
}

- (NSProgressKind)kind { return _kind; }
- (void)setKind:(NSProgressKind)v {
    [_kind release];
    _kind = [v copy];
}

- (NSNumber *)estimatedTimeRemaining { return [_userInfo objectForKey:NSProgressEstimatedTimeRemainingKey]; }
- (void)setEstimatedTimeRemaining:(NSNumber *)v { [self setUserInfoObject:v forKey:NSProgressEstimatedTimeRemainingKey]; }
- (NSNumber *)throughput { return [_userInfo objectForKey:NSProgressThroughputKey]; }
- (void)setThroughput:(NSNumber *)v { [self setUserInfoObject:v forKey:NSProgressThroughputKey]; }
- (NSProgressFileOperationKind)fileOperationKind { return [_userInfo objectForKey:NSProgressFileOperationKindKey]; }
- (void)setFileOperationKind:(NSProgressFileOperationKind)v { [self setUserInfoObject:v forKey:NSProgressFileOperationKindKey]; }
- (NSURL *)fileURL { return [_userInfo objectForKey:NSProgressFileURLKey]; }
- (void)setFileURL:(NSURL *)v { [self setUserInfoObject:v forKey:NSProgressFileURLKey]; }
- (NSNumber *)fileTotalCount { return [_userInfo objectForKey:NSProgressFileTotalCountKey]; }
- (void)setFileTotalCount:(NSNumber *)v { [self setUserInfoObject:v forKey:NSProgressFileTotalCountKey]; }
- (NSNumber *)fileCompletedCount { return [_userInfo objectForKey:NSProgressFileCompletedCountKey]; }
- (void)setFileCompletedCount:(NSNumber *)v { [self setUserInfoObject:v forKey:NSProgressFileCompletedCountKey]; }

- (void)publish { F12UnimplOnce("publish"); }
- (void)unpublish { F12UnimplOnce("unpublish"); }
- (BOOL)isOld { return NO; }

+ (id)addSubscriberForFileURL:(NSURL *)url withPublishingHandler:(id)handler {
    (void)url; (void)handler;
    F12UnimplOnce("addSubscriberForFileURL");
    return nil;
}

+ (void)removeSubscriber:(id)subscriber {
    (void)subscriber;
    F12UnimplOnce("removeSubscriber");
}

@end
