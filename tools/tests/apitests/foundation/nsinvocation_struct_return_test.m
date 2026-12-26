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

        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("FND-NSINVOCATION-STRUCT-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
