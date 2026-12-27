/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsinvocation_struct_return_test.m -- FND-nsinvocation-struct differential probe.
 *
 * Verifies macOS parity for NSInvocation methods returning structures larger
 * than two integer registers and for key-value coding of an NSRect property.
 */

#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    long a, b, c, d, e, f, g, h;
} TestBigInts;

@interface TestStructTarget : NSObject {
    NSRect _rect;
}
- (NSRect)rectProperty;
- (TestBigInts)bigIntsWithA:(long)a
                          b:(long)b
                          c:(long)c
                          d:(long)d
                          e:(long)e
                          f:(long)f
                          g:(long)g
                          h:(long)h;
@end

@implementation TestStructTarget
- (id)init {
    self = [super init];
    if (self != nil) {
        _rect = NSMakeRect(11.5, -22.25, 333.75, 444.5);
    }
    return self;
}
- (NSRect)rectProperty {
    return _rect;
}
- (TestBigInts)bigIntsWithA:(long)a
                          b:(long)b
                          c:(long)c
                          d:(long)d
                          e:(long)e
                          f:(long)f
                          g:(long)g
                          h:(long)h {
    TestBigInts result = {a, b, c, d, e, f, g, h};
    return result;
}
@end

@protocol TestStructForwarding <NSObject>
@optional
- (NSRect)forwardedRect;
- (TestBigInts)forwardedBig;
@end

@interface TestStructProxy : NSObject <TestStructForwarding> {
    NSInteger _forwardCount;
}
- (NSRect)rectSignatureAnchor;
- (TestBigInts)bigSignatureAnchor;
- (NSInteger)forwardCount;
@end

@implementation TestStructProxy
- (NSRect)rectSignatureAnchor {
    return NSZeroRect;
}
- (TestBigInts)bigSignatureAnchor {
    TestBigInts zero;
    memset(&zero, 0, sizeof(zero));
    return zero;
}
- (NSInteger)forwardCount {
    return _forwardCount;
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
    if (selector == @selector(forwardedRect))
        return [super methodSignatureForSelector:@selector(rectSignatureAnchor)];
    if (selector == @selector(forwardedBig))
        return [super methodSignatureForSelector:@selector(bigSignatureAnchor)];
    return [super methodSignatureForSelector:selector];
}
- (void)forwardInvocation:(NSInvocation *)invocation {
    SEL selector = [invocation selector];
    if (selector == @selector(forwardedRect)) {
        _forwardCount++;
        NSRect result = NSMakeRect(9.25, -3.5, 77.75, 88.125);
        [invocation setReturnValue:&result];
        return;
    }
    if (selector == @selector(forwardedBig)) {
        _forwardCount++;
        TestBigInts result = {11, 22, 33, 44, 55, 66, 77, 88};
        [invocation setReturnValue:&result];
        return;
    }
    [super forwardInvocation:invocation];
}
@end

static int gChecks = 0;
static int gFails = 0;

static void check(const char *name, int ok) {
    gChecks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        gFails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static int rectEquals(NSRect a, NSRect b) {
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.size.width == b.size.width &&
           a.size.height == b.size.height;
}

int main(void) {
    @autoreleasepool {
        TestStructTarget *target = [[TestStructTarget alloc] init];
        TestStructProxy *proxy = [[TestStructProxy alloc] init];
        NSRect expected = NSMakeRect(11.5, -22.25, 333.75, 444.5);

        /* 1. Direct NSInvocation of a zero-argument method returning NSRect. */
        NSMethodSignature *rectSig = [target methodSignatureForSelector:@selector(rectProperty)];
        check("rect_signature_present",
              rectSig != nil && [rectSig methodReturnLength] == sizeof(NSRect));
        NSInvocation *rectInv = [NSInvocation invocationWithMethodSignature:rectSig];
        [rectInv setTarget:target];
        [rectInv setSelector:@selector(rectProperty)];
        [rectInv invoke];
        NSRect rectOut = NSZeroRect;
        [rectInv getReturnValue:&rectOut];
        check("invocation_rect_return", rectEquals(rectOut, expected));

        /* 2. Key-value coding wraps the NSRect getter result as an NSValue. */
        id kvc = [target valueForKey:@"rectProperty"];
        check("kvc_value_class", [kvc isKindOfClass:[NSValue class]]);
        NSRect kvcOut = NSZeroRect;
        if ([kvc isKindOfClass:[NSValue class]]) {
            [kvc getValue:&kvcOut];
        }
        check("kvc_rect_matches", rectEquals(kvcOut, expected));

        /* 3. NSInvocation with many arguments returning a 64-byte struct. */
        SEL bigSel = @selector(bigIntsWithA:b:c:d:e:f:g:h:);
        NSMethodSignature *bigSig = [target methodSignatureForSelector:bigSel];
        check("big_signature_present",
              bigSig != nil && [bigSig methodReturnLength] == sizeof(TestBigInts));
        NSInvocation *bigInv = [NSInvocation invocationWithMethodSignature:bigSig];
        [bigInv setTarget:target];
        [bigInv setSelector:bigSel];
        long args[8] = {101, -202, 303, -404, 505, -606, 707, -808};
        for (int i = 0; i < 8; i++) {
            [bigInv setArgument:&args[i] atIndex:(NSUInteger)(i + 2)];
        }
        [bigInv invoke];
        TestBigInts bigOut;
        memset(&bigOut, 0, sizeof(bigOut));
        [bigInv getReturnValue:&bigOut];
        check("big_struct_return", bigOut.a == args[0] && bigOut.b == args[1] &&
                                       bigOut.c == args[2] && bigOut.d == args[3] &&
                                       bigOut.e == args[4] && bigOut.f == args[5] &&
                                       bigOut.g == args[6] && bigOut.h == args[7]);

        /* 4. Missing NSRect selector must forward and raise, not return zeros. */
        NSInvocation *missingRectInv = [NSInvocation invocationWithMethodSignature:rectSig];
        [missingRectInv setTarget:target];
        [missingRectInv setSelector:@selector(rectDoesNotExist)];
        BOOL missingRectRaised = NO;
        @try {
            [missingRectInv invoke];
        } @catch (NSException *exception) {
            missingRectRaised = [[exception name] isEqualToString:NSInvalidArgumentException];
        }
        check("missing_rect_raises", missingRectRaised);

        /* 5. Missing large-struct selector must forward and raise, not return zeros. */
        NSInvocation *missingBigInv = [NSInvocation invocationWithMethodSignature:bigSig];
        [missingBigInv setTarget:target];
        [missingBigInv setSelector:@selector(bigIntsDoNotExist)];
        BOOL missingBigRaised = NO;
        @try {
            [missingBigInv invoke];
        } @catch (NSException *exception) {
            missingBigRaised = [[exception name] isEqualToString:NSInvalidArgumentException];
        }
        check("missing_big_raises", missingBigRaised);

        /* 6. NSRect forwarded through forwardInvocation:. */
        NSMethodSignature *fwdRectSig = [proxy methodSignatureForSelector:@selector(forwardedRect)];
        check("forwarded_rect_signature_present",
              fwdRectSig != nil && [fwdRectSig methodReturnLength] == sizeof(NSRect));
        NSInvocation *fwdRectInv = [NSInvocation invocationWithMethodSignature:fwdRectSig];
        [fwdRectInv setTarget:proxy];
        [fwdRectInv setSelector:@selector(forwardedRect)];
        [fwdRectInv invoke];
        NSRect fwdRectOut = NSZeroRect;
        [fwdRectInv getReturnValue:&fwdRectOut];
        check("forwarded_rect_invoked", [proxy forwardCount] == 1);
        check("forwarded_rect_value",
              rectEquals(fwdRectOut, NSMakeRect(9.25, -3.5, 77.75, 88.125)));

        /* 7. Large struct forwarded through forwardInvocation:. */
        NSMethodSignature *fwdBigSig = [proxy methodSignatureForSelector:@selector(forwardedBig)];
        check("forwarded_big_signature_present",
              fwdBigSig != nil && [fwdBigSig methodReturnLength] == sizeof(TestBigInts));
        NSInvocation *fwdBigInv = [NSInvocation invocationWithMethodSignature:fwdBigSig];
        [fwdBigInv setTarget:proxy];
        [fwdBigInv setSelector:@selector(forwardedBig)];
        [fwdBigInv invoke];
        TestBigInts fwdBigOut;
        memset(&fwdBigOut, 0, sizeof(fwdBigOut));
        [fwdBigInv getReturnValue:&fwdBigOut];
        check("forwarded_big_invoked", [proxy forwardCount] == 2);
        check("forwarded_big_value",
              fwdBigOut.a == 11 && fwdBigOut.b == 22 && fwdBigOut.c == 33 && fwdBigOut.d == 44 &&
                  fwdBigOut.e == 55 && fwdBigOut.f == 66 && fwdBigOut.g == 77 && fwdBigOut.h == 88);

        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("FND-NSINVOCATION-STRUCT-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
