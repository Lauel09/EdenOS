#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <limits.h>
#import "probeutil.h"
static void show(id v, const char *tag) {
    printf("%s class=%s type=%s ll=%lld ull=%llu i=%d ui=%u c=%d s=%d d=%g f=%g b=%d\n", tag,
        canonClass(v), [v objCType], [v longLongValue], [v unsignedLongLongValue],
        [v intValue], [v unsignedIntValue], [v charValue], [v shortValue], [v doubleValue], [v floatValue], [v boolValue]);
    printf("%s desc=%s str=%s cmp0=%ld\n", tag, [[v description] UTF8String], [[v stringValue] UTF8String], (long)[v compare:@(0)]);
}
int main(void) {
    @autoreleasepool {
        show(@(42), "int");
        show(@(42u), "uint");
        show(@('a'), "char");
        show(@((short)-3), "short");
        show(@((unsigned char)200), "uchar");
        show(@((unsigned short)60000), "ushort");
        show(@(-7L), "long");
        show(@(42LL), "llong");
        show(@((unsigned long)7), "ulong");
        show([NSNumber numberWithUnsignedLongLong:ULLONG_MAX], "ullongm1");
        show(@(0), "zero");
        printf("eq %d %d %d hashEq %d\n", [@(42) isEqual:@(42LL)], [@(42) isEqual:@(42.0)], [@(42) isEqual:@(43)], [@(42) hash] == [@(42LL) hash]);
        printf("cmp %ld %ld %ld\n", (long)[@(1) compare:@(2)], (long)[@(2) compare:@(2)], (long)[@(3) compare:@(2)]);
        long long gv = 0; [@(42) getValue:&gv]; printf("getValue %lld\n", gv);
        unsigned char small = 0; [@((unsigned char)200) getValue:&small]; printf("getValueUchar %d\n", small);
        NSString *decStr = [[NSDecimalNumber alloc] initWithDecimal:[@(42) decimalValue]].stringValue;
        printf("decimal %s\n", decStr ? [decStr UTF8String] : "(null)");
        printf("isNSNumber %d copyEq %d copyClass=%s\n", [@(42) isKindOfClass:[NSNumber class]], [[@(42) copy] isEqual:@(42)], canonClass([@(42) copy]));
    }
    return 0;
}
