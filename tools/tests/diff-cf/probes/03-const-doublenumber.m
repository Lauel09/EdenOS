#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import "probeutil.h"
#import <math.h>
static void show(id v, const char *tag) {
    printf("%s class=%s type=%s d=%.17g f=%.9g ll=%lld desc=%s str=%s\n", tag,
        canonClass(v), [v objCType], [v doubleValue], [v floatValue], [v longLongValue],
        [[v description] UTF8String], [[v stringValue] UTF8String]);
}
int main(void) {
    @autoreleasepool {
        show(@(3.14), "double");
        show(@(3.14f), "float");
        show(@(0.0), "zero");
        show(@(-0.0), "negzero");
        show(@(1e300), "big");
        printf("negzeroEq %d negzeroSign %d\n", [@(-0.0) isEqual:@(0.0)], signbit([@(-0.0) doubleValue]) != 0);
        printf("eqInt %d cmp %ld\n", [@(42.0) isEqual:@(42)], (long)[@(2.5) compare:@(2)]);
        show([NSNumber numberWithDouble:INFINITY], "inf");
        show([NSNumber numberWithDouble:-INFINITY], "neginf");
        printf("nanClass %s isnan %d\n", canonClass(@(NAN)), isnan([@(NAN) doubleValue]) != 0);
        printf("hashEq %d\n", [@(3.14) hash] == [@(3.14) hash]);
    }
    return 0;
}
