#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import "probeutil.h"
int main(void) {
    @autoreleasepool {
        NSDictionary *d = @{@"k": @(1), @"a": @"v", @"z": @YES};
        printf("class=%s count=%lu super=%s\n", canonClass(d), (unsigned long)[d count], class_getName(class_getSuperclass(object_getClass(d))));
        printf("vals %lld %s %d %d\n", [d objectForKey:@"k"] == nil ? 0 : [[d objectForKey:@"k"] longLongValue], [d objectForKey:@"a"] == nil ? "(null)" : [[d objectForKey:@"a"] UTF8String], [[d objectForKey:@"z"] boolValue], [d objectForKey:@"missing"] == nil);
        NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
        NSMutableString *pairs = [NSMutableString string];
        for (id k in keys) [pairs appendFormat:@"%@=%@;", k, [d objectForKey:k]];
        printf("pairs %s\n", [pairs UTF8String]);
        id objs[3], ks[3]; [d getObjects:objs andKeys:ks count:3];
        printf("getObjectsKeys %d\n", ks[0] != nil && objs[0] != nil);
        BOOL allValuesOk = YES;
        for (id v in [d allValues]) if (![v isKindOfClass:[NSString class]] && ![v isKindOfClass:[NSNumber class]]) allValuesOk = NO;
        printf("keyEnumCount %lu valIsString %d\n", (unsigned long)[[[d keyEnumerator] allObjects] count], allValuesOk);
        printf("copySame %d mutIsMutable %d copyEq %d\n", [d copy] == d, [[d mutableCopy] isKindOfClass:[NSMutableDictionary class]], [[d copy] isEqualToDictionary:d]);
        NSMutableDictionary *m = [d mutableCopy]; [m setObject:@(9) forKey:@"new"];
        printf("mutCount %lu origCount %lu\n", (unsigned long)[m count], (unsigned long)[d count]);
        NSDictionary *e = @{};
        printf("empty class=%s count=%lu samePtr %d\n", canonClass(e), (unsigned long)[e count], e == @{});
        printf("emptyDesc %s\n", [[e description] UTF8String]);
        NSDictionary *one = @{@"only": @(5)};
        printf("one class=%s val=%lld\n", canonClass(one), [[one objectForKey:@"only"] longLongValue]);
        __block NSMutableString *enumPairs = [NSMutableString string];
        [d enumerateKeysAndObjectsUsingBlock:^(id key, id obj, BOOL *stop) { (void)stop; [enumPairs appendFormat:@"%@;", key]; }];
        printf("enumKeys %lu\n", (unsigned long)[enumPairs length] > 0 ? 1 : 0);
        printf("countByEnum %lu\n", (unsigned long)[d count]);
    }
    return 0;
}
