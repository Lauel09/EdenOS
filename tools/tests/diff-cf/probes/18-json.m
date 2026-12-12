#import <Foundation/Foundation.h>
#import "probeutil.h"

static NSData *utf8(NSString *s) {
    return [s dataUsingEncoding:NSUTF8StringEncoding];
}

int main(void) {
    @autoreleasepool {
        NSError *err = nil;
        id arr = @[@"a", @(1), @YES, @[@"nested"], @{@"k": @(2)}];
        NSData *d = [NSJSONSerialization dataWithJSONObject:arr options:0 error:&err];
        printf("ser errNil=%d lenPos=%d\n", err == nil, [d length] > 0);
        id back = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:&err] : nil;
        printf("roundtrip eq=%d count=%lu class=%s\n", [back isEqual:arr], (unsigned long)[back count], canonClass(back));
        NSString *text = d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : @"";
        printf("text %s\n", [text UTF8String]);

        NSData *ds = [NSJSONSerialization dataWithJSONObject:@{@"b": @(2), @"a": @(1)} options:NSJSONWritingSortedKeys error:nil];
        NSString *sorted = ds ? [[[NSString alloc] initWithData:ds encoding:NSUTF8StringEncoding] autorelease] : @"(nil)";
        printf("sorted %s\n", [sorted UTF8String]);

        NSData *numsData = utf8(@"[1,2.5,true,null]");
        id nums = [NSJSONSerialization JSONObjectWithData:numsData options:0 error:&err];
        printf("nums count=%lu int=%d dbl=%.1f bool=%d null=%d\n", (unsigned long)[nums count],
            [[nums objectAtIndex:0] intValue], [[nums objectAtIndex:1] doubleValue],
            [[nums objectAtIndex:2] boolValue], [[nums objectAtIndex:3] isEqual:[NSNull null]]);

        @try {
            err = nil;
            id nan = [NSJSONSerialization dataWithJSONObject:@(NAN) options:0 error:&err];
            printf("nan nil=%d domain=%s code=%ld\n", nan == nil,
                err ? [[err domain] UTF8String] : "-", err ? (long)[err code] : -1);
        } @catch (NSException *e) {
            printf("nan caught=%s\n", [[e name] UTF8String]);
        }

        @try {
            err = nil;
            id frag0 = [NSJSONSerialization dataWithJSONObject:@"x" options:0 error:&err];
            printf("frag0 nil=%d code=%ld\n", frag0 == nil, err ? (long)[err code] : -1);
        } @catch (NSException *e) {
            printf("frag0 caught=%s\n", [[e name] UTF8String]);
        }
        err = nil;
        id frag1 = [NSJSONSerialization dataWithJSONObject:@"x" options:NSJSONWritingFragmentsAllowed error:&err];
        NSString *fragText = frag1 ? [[[NSString alloc] initWithData:frag1 encoding:NSUTF8StringEncoding] autorelease] : @"(nil)";
        printf("frag1 errNil=%d text=%s\n", err == nil, [fragText UTF8String]);

        NSData *fd = utf8(@"\"abc\"");
        err = nil;
        id rf0 = [NSJSONSerialization JSONObjectWithData:fd options:0 error:&err];
        printf("readfrag0 nil=%d code=%ld\n", rf0 == nil, err ? (long)[err code] : -1);
        err = nil;
        id rf1 = [NSJSONSerialization JSONObjectWithData:fd options:NSJSONReadingFragmentsAllowed error:&err];
        printf("readfrag1 eq=%d\n", [rf1 isEqual:@"abc"]);

        id m = [NSJSONSerialization JSONObjectWithData:utf8(@"{ \"a\": [1] }") options:NSJSONReadingMutableContainers error:nil];
        printf("mutable dict=%d array=%d\n", [m isKindOfClass:[NSMutableDictionary class]],
            [[m objectForKey:@"a"] isKindOfClass:[NSMutableArray class]]);

        err = nil;
        id invalid = [NSJSONSerialization JSONObjectWithData:utf8(@"{bad") options:0 error:&err];
        printf("invalid nil=%d domain=%s code=%ld\n", invalid == nil,
            err ? [[err domain] UTF8String] : "-", err ? (long)[err code] : -1);

        NSData *pretty = [NSJSONSerialization dataWithJSONObject:@[@1, @2] options:NSJSONWritingPrettyPrinted error:nil];
        NSString *prettyText = pretty ? [[[NSString alloc] initWithData:pretty encoding:NSUTF8StringEncoding] autorelease] : @"";
        printf("pretty newline=%d\n", [prettyText containsString:@"\n"]);

        NSData *slash = [NSJSONSerialization dataWithJSONObject:@[@"a/b"] options:0 error:nil];
        NSString *slashText = slash ? [[[NSString alloc] initWithData:slash encoding:NSUTF8StringEncoding] autorelease] : @"";
        printf("slash escaped=%d\n", [slashText containsString:@"\\/"]);

        err = nil;
        id empty = [NSJSONSerialization JSONObjectWithData:[NSData data] options:0 error:&err];
        printf("empty nil=%d code=%ld\n", empty == nil, err ? (long)[err code] : -1);
    }
    return 0;
}
