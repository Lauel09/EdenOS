#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import "probeutil.h"
int main(void) {
    @autoreleasepool {
        NSArray *a = @[@"x", @(42), @YES];
        printf("class=%s count=%lu super=%s\n", canonClass(a), (unsigned long)[a count], class_getName(class_getSuperclass(object_getClass(a))));
        printf("items %s %lld %d %d %s\n", [[[a objectAtIndex:0] description] UTF8String], [[a objectAtIndex:1] longLongValue], [[a objectAtIndex:2] boolValue],
            [[a objectAtIndex:0] isKindOfClass:[NSString class]], canonClass([a objectAtIndex:1]));
        printf("contains %d %d idx %lu %ld\n", [a containsObject:@"x"], [a containsObject:@"zz"], (unsigned long)[a indexOfObject:@(42)], (long)[a indexOfObject:@"zz"]);
        NSMutableString *joined = [NSMutableString string];
        for (id o in a) [joined appendFormat:@"%@;", o];
        printf("joined %s\n", [joined UTF8String]);
        printf("descOK %d\n", [[a description] isEqualToString:@"(\n    x,\n    42,\n    1\n)"]);
        id objs[3]; [a getObjects:objs range:NSMakeRange(1, 2)];
        printf("getObjects %lld %d\n", [objs[0] longLongValue], [objs[1] boolValue]);
        printf("enumerator %lu %d\n", (unsigned long)[[a objectEnumerator] allObjects].count, [[[a objectEnumerator] allObjects] isEqualToArray:a]);
        printf("copySame %d copyClass %s mutIsMutable %d\n", [a copy] == a, canonClass([a copy]), [[a mutableCopy] isKindOfClass:[NSMutableArray class]]);
        NSMutableArray *m = [a mutableCopy]; [m addObject:@"new"];
        printf("mutCount %lu origCount %lu\n", (unsigned long)[m count], (unsigned long)[a count]);
        NSArray *e = @[];
        printf("empty class=%s count=%lu samePtr %d eq %d\n", canonClass(e), (unsigned long)[e count], e == @[], [e isEqual:@[]]);
        printf("emptyDesc %s\n", [[e description] UTF8String]);
        @try { [a objectAtIndex:9]; printf("oob none\n"); } @catch (NSException *ex) { printf("oob %s\n", [[ex name] UTF8String]); }
        NSArray *one = @[@"only"];
        printf("one class=%s first=%s\n", canonClass(one), [[[one objectAtIndex:0] description] UTF8String]);
    }
    return 0;
}
