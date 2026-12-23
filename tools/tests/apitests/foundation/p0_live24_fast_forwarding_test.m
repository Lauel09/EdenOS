// SPDX-License-Identifier: MPL-2.0
/*
 * P0-LIVE-24 host-first differential parity test:
 * Objective-C fast forwarding (forwardingTargetForSelector:), slow forwarding
 * (forwardInvocation:), exception unwinding across _objc_msgForward, and
 * NSFont -> CTFontRef toll-free bridged CTFontCopyCharacterSet on main and
 * background threads (the exact path that aborted Hex Fiend 2.18.1).
 *
 * Emits deterministic CHECK <key>: <val> lines for diff-oracle.sh.
 */
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <pthread.h>
#import <stdint.h>
#import <stdio.h>
#import <string.h>

typedef struct {
    int64_t a;
    int64_t b;
    int64_t c;
    int64_t d;
    int64_t e;
} BigIntStruct;

@protocol P24TargetProto <NSObject>
@optional
- (NSString *)zeroArgTag;
- (NSInteger)sumTwo:(NSInteger)a b:(NSInteger)b;
- (NSInteger)sumEight:(NSInteger)a1
                   a2:(NSInteger)a2
                   a3:(NSInteger)a3
                   a4:(NSInteger)a4
                   a5:(NSInteger)a5
                   a6:(NSInteger)a6
                   a7:(NSInteger)a7
                   a8:(NSInteger)a8;
- (double)weightedSumD1:(double)d1 d2:(double)d2 d3:(double)d3 scale:(NSInteger)scale;
- (NSRect)rectWithX:(CGFloat)x y:(CGFloat)y w:(CGFloat)w h:(CGFloat)h;
- (BigIntStruct)bigStructWithSeed:(int64_t)seed;
- (NSInteger)slowMul:(NSInteger)x by:(NSInteger)y;
- (void)definitelyUnrecognizedSelectorP24;
@end

@interface P24Target : NSObject <P24TargetProto>
@property (nonatomic, copy) NSString *tag;
@end

@implementation P24Target
- (void)dealloc {
    [_tag release];
    [super dealloc];
}

- (NSString *)zeroArgTag {
    return _tag;
}

- (NSInteger)sumTwo:(NSInteger)a b:(NSInteger)b {
    return a + b;
}

- (NSInteger)sumEight:(NSInteger)a1
                   a2:(NSInteger)a2
                   a3:(NSInteger)a3
                   a4:(NSInteger)a4
                   a5:(NSInteger)a5
                   a6:(NSInteger)a6
                   a7:(NSInteger)a7
                   a8:(NSInteger)a8 {
    return a1 + a2 * 2 + a3 * 3 + a4 * 4 + a5 * 5 + a6 * 6 + a7 * 7 + a8 * 8;
}

- (double)weightedSumD1:(double)d1 d2:(double)d2 d3:(double)d3 scale:(NSInteger)scale {
    return (d1 * 1.0 + d2 * 2.0 + d3 * 3.0) * (double)scale;
}

- (NSRect)rectWithX:(CGFloat)x y:(CGFloat)y w:(CGFloat)w h:(CGFloat)h {
    return NSMakeRect(x + 1.0, y + 2.0, w + 3.0, h + 4.0);
}

- (BigIntStruct)bigStructWithSeed:(int64_t)seed {
    BigIntStruct s;
    s.a = seed + 1;
    s.b = seed + 2;
    s.c = seed + 3;
    s.d = seed + 4;
    s.e = seed + 5;
    return s;
}
@end

@interface P24FastProxy : NSObject <P24TargetProto> {
    id _target;
}
- (instancetype)initWithTarget:(id)target;
@end

@implementation P24FastProxy
- (instancetype)initWithTarget:(id)target {
    self = [super init];
    if (self != nil) {
        _target = [target retain];
    }
    return self;
}

- (void)dealloc {
    [_target release];
    [super dealloc];
}

- (id)forwardingTargetForSelector:(SEL)aSelector {
    if (aSelector == @selector(definitelyUnrecognizedSelectorP24)) {
        /* Returning self must NOT infinite-loop; it must fall through to slow path. */
        return self;
    }
    return _target;
}
@end

@interface P24SlowProxy : NSObject <P24TargetProto>
@end

@implementation P24SlowProxy
- (id)forwardingTargetForSelector:(SEL)aSelector {
    (void)aSelector;
    return nil;
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)aSelector {
    if (aSelector == @selector(slowMul:by:)) {
        return [NSMethodSignature signatureWithObjCTypes:"q@:qq"];
    }
    return [super methodSignatureForSelector:aSelector];
}

- (void)forwardInvocation:(NSInvocation *)anInvocation {
    if ([anInvocation selector] == @selector(slowMul:by:)) {
        NSInteger x = 0, y = 0;
        [anInvocation getArgument:&x atIndex:2];
        [anInvocation getArgument:&y atIndex:3];
        NSInteger result = x * y;
        [anInvocation setReturnValue:&result];
        return;
    }
    [super forwardInvocation:anInvocation];
}
@end

typedef struct {
    id proxy;
    int tid;
    int ok;
} ThreadCtx;

static void *fastForwardWorker(void *arg) {
    ThreadCtx *ctx = (ThreadCtx *)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int allOk = 1;
    for (int i = 0; i < 200; i++) {
        NSInteger s = [ctx->proxy sumEight:1 a2:2 a3:3 a4:4 a5:5 a6:6 a7:7 a8:ctx->tid + i];
        NSInteger expected = 1 + 4 + 9 + 16 + 25 + 36 + 49 + (ctx->tid + i) * 8;
        if (s != expected) {
            allOk = 0;
            break;
        }
        NSRect r = [ctx->proxy rectWithX:10.0 y:20.0 w:30.0 h:40.0];
        if (fabs(r.origin.x - 11.0) > 1e-6 || fabs(r.origin.y - 22.0) > 1e-6 ||
            fabs(r.size.width - 33.0) > 1e-6 || fabs(r.size.height - 44.0) > 1e-6) {
            allOk = 0;
            break;
        }
    }
    ctx->ok = allOk;
    [pool drain];
    return NULL;
}

typedef struct {
    NSFont *font;
    int hasA;
    int hasZero;
    int nonNull;
} CTFontThreadCtx;

static void *ctFontCharSetWorker(void *arg) {
    CTFontThreadCtx *ctx = (CTFontThreadCtx *)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CFCharacterSetRef cs = CTFontCopyCharacterSet((CTFontRef)ctx->font);
    if (cs != NULL) {
        ctx->nonNull = 1;
        ctx->hasA = CFCharacterSetIsCharacterMember(cs, (UniChar)'A') ? 1 : 0;
        ctx->hasZero = CFCharacterSetIsCharacterMember(cs, (UniChar)'0') ? 1 : 0;
        CFRelease(cs);
    }
    [pool drain];
    return NULL;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    P24Target *target = [[P24Target alloc] init];
    target.tag = @"p24-ok";
    P24FastProxy *proxy = [[P24FastProxy alloc] initWithTarget:target];
    P24FastProxy *chained = [[P24FastProxy alloc] initWithTarget:proxy];

    int fails = 0;

    /* 1. Zero-arg object return via fast forwarding */
    NSString *tag = [proxy zeroArgTag];
    int ok1 = [tag isEqualToString:@"p24-ok"] ? 1 : 0;
    if (!ok1)
        fails++;
    printf("CHECK fast_zero_arg: %s\n", ok1 ? "pass" : "fail");

    /* 2. Chained fast forwarding (proxy -> proxy -> target) */
    NSString *chainedTag = [chained zeroArgTag];
    int ok2 = [chainedTag isEqualToString:@"p24-ok"] ? 1 : 0;
    if (!ok2)
        fails++;
    printf("CHECK fast_chained: %s\n", ok2 ? "pass" : "fail");

    /* 3. Two-arg integer fast forwarding */
    NSInteger s2 = [proxy sumTwo:19 b:23];
    if (s2 != 42)
        fails++;
    printf("CHECK fast_two_int: %ld\n", (long)s2);

    /* 4. Eight-arg integer fast forwarding (registers + stack spill) */
    NSInteger s8 = [proxy sumEight:1 a2:2 a3:3 a4:4 a5:5 a6:6 a7:7 a8:8];
    if (s8 != 204)
        fails++;
    printf("CHECK fast_eight_int: %ld\n", (long)s8);

    /* 5. Floating-point + integer mixed fast forwarding */
    double wsum = [proxy weightedSumD1:1.5 d2:2.25 d3:3.5 scale:4];
    if (fabs(wsum - 66.0) > 1e-6)
        fails++;
    printf("CHECK fast_fp_mixed: %.2f\n", wsum);

    /* 6. Struct return (NSRect: HFA on arm64, _stret on x86_64) */
    NSRect r = [proxy rectWithX:10.0 y:20.0 w:30.0 h:40.0];
    if (fabs(r.origin.x - 11.0) > 1e-6 || fabs(r.origin.y - 22.0) > 1e-6 ||
        fabs(r.size.width - 33.0) > 1e-6 || fabs(r.size.height - 44.0) > 1e-6) {
        fails++;
    }
    printf("CHECK fast_stret_rect: %.1f,%.1f,%.1f,%.1f\n", r.origin.x, r.origin.y, r.size.width,
           r.size.height);

    /* 7. Large non-HFA struct return (40 bytes: indirect x8 on arm64, _stret on x86_64) */
    BigIntStruct bs = [proxy bigStructWithSeed:100];
    if (bs.a != 101 || bs.b != 102 || bs.c != 103 || bs.d != 104 || bs.e != 105) {
        fails++;
    }
    printf("CHECK fast_stret_big: %lld,%lld,%lld,%lld,%lld\n", (long long)bs.a, (long long)bs.b,
           (long long)bs.c, (long long)bs.d, (long long)bs.e);

    /* 8. Slow forwarding via forwardInvocation: */
    P24SlowProxy *slow = [[P24SlowProxy alloc] init];
    NSInteger prod = [slow slowMul:7 by:6];
    if (prod != 42)
        fails++;
    printf("CHECK slow_forward_mul: %ld\n", (long)prod);

    /* 9. Returning self from forwardingTargetForSelector: must throw NSInvalidArgumentException */
    int caughtUnrecognized = 0;
    @try {
        [proxy definitelyUnrecognizedSelectorP24];
    } @catch (NSException *ex) {
        if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
            caughtUnrecognized = 1;
        }
    }
    if (!caughtUnrecognized)
        fails++;
    printf("CHECK self_target_throws_invalid_arg: %d\n", caughtUnrecognized);

    /* 10. Multi-threaded fast-forwarding stress */
    pthread_t threads[4];
    ThreadCtx ctxs[4];
    for (int t = 0; t < 4; t++) {
        ctxs[t].proxy = chained;
        ctxs[t].tid = t + 1;
        ctxs[t].ok = 0;
        pthread_create(&threads[t], NULL, fastForwardWorker, &ctxs[t]);
    }
    int mtOk = 1;
    for (int t = 0; t < 4; t++) {
        pthread_join(threads[t], NULL);
        if (!ctxs[t].ok)
            mtOk = 0;
    }
    if (!mtOk)
        fails++;
    printf("CHECK fast_multithread_stress: %d\n", mtOk);

    /* 11. Exact Hex Fiend path: CTFontCopyCharacterSet((CTFontRef)NSFont) on main & bg thread */
    NSFont *mono = [NSFont userFixedPitchFontOfSize:11.0];
    if (mono == nil)
        mono = [NSFont systemFontOfSize:11.0];
    CFCharacterSetRef mainCS = CTFontCopyCharacterSet((CTFontRef)mono);
    int mainOk = 0;
    if (mainCS != NULL) {
        mainOk = (CFCharacterSetIsCharacterMember(mainCS, (UniChar)'A') &&
                  CFCharacterSetIsCharacterMember(mainCS, (UniChar)'0'))
                     ? 1
                     : 0;
        CFRelease(mainCS);
    }
    if (!mainOk)
        fails++;
    printf("CHECK ctfont_charset_nsfont_main: %d\n", mainOk);

    CTFontThreadCtx bgCtx = {mono, 0, 0, 0};
    pthread_t bgThread;
    pthread_create(&bgThread, NULL, ctFontCharSetWorker, &bgCtx);
    pthread_join(bgThread, NULL);
    int bgOk = (bgCtx.nonNull && bgCtx.hasA && bgCtx.hasZero) ? 1 : 0;
    if (!bgOk)
        fails++;
    printf("CHECK ctfont_charset_nsfont_bg: %d\n", bgOk);

    printf("FAILS=%d\n", fails);
    printf("P0-LIVE-24-HEXFIEND-OPEN-PROBE-DONE\n");

    [slow release];
    [chained release];
    [proxy release];
    [target release];
    [pool drain];
    return fails ? 1 : 0;
}
