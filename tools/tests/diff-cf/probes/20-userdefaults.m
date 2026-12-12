#import <Foundation/Foundation.h>
#import "probeutil.h"

int main(void) {
    @autoreleasepool {
        NSString *suite = @"diffcf.probe.suite";
        NSUserDefaults *ud = [[NSUserDefaults alloc] initWithSuiteName:suite];
        [ud removePersistentDomainForName:suite];

        [ud setObject:@"hello" forKey:@"s"];
        [ud setInteger:42 forKey:@"i"];
        [ud setDouble:3.5 forKey:@"d"];
        [ud setBool:YES forKey:@"b"];
        [ud setObject:@[@"x", @"y"] forKey:@"a"];
        [ud setObject:@{@"k": @(7)} forKey:@"dict"];
        [ud setObject:[@"bytes" dataUsingEncoding:NSUTF8StringEncoding] forKey:@"data"];
        [ud setObject:[NSDate dateWithTimeIntervalSinceReferenceDate:12345] forKey:@"date"];
        printf("sync=%d\n", [ud synchronize]);

        NSUserDefaults *rd = [[NSUserDefaults alloc] initWithSuiteName:suite];
        printf("s %s\n", [[rd stringForKey:@"s"] UTF8String]);
        printf("i %ld\n", (long)[rd integerForKey:@"i"]);
        printf("d %.2f\n", [rd doubleForKey:@"d"]);
        printf("b %d\n", [rd boolForKey:@"b"]);
        printf("a %s\n", [[[rd arrayForKey:@"a"] componentsJoinedByString:@","] UTF8String]);
        printf("dict %ld\n", (long)[[[rd dictionaryForKey:@"dict"] objectForKey:@"k"] integerValue]);
        printf("data %s\n", [[[[NSString alloc] initWithData:[rd dataForKey:@"data"] encoding:NSUTF8StringEncoding] autorelease] UTF8String]);
        printf("missing nil=%d int=%ld bool=%d\n", [rd objectForKey:@"nope"] == nil,
            (long)[rd integerForKey:@"nope"], [rd boolForKey:@"nope"]);
        printf("domain count=%lu\n", (unsigned long)[[rd persistentDomainForName:suite] count]);

        [rd registerDefaults:@{@"reg": @"R", @"i": @(99)}];
        printf("reg %s i %ld\n", [[rd stringForKey:@"reg"] UTF8String], (long)[rd integerForKey:@"i"]);

        [rd removeObjectForKey:@"s"];
        printf("removed nil=%d\n", [rd objectForKey:@"s"] == nil);

        id obj = [rd objectForKey:@"i"];
        printf("types i=%s d=%s b=%s a=%s\n", canonClass(obj),
            canonClass([rd objectForKey:@"d"]), canonClass([rd objectForKey:@"b"]),
            canonClass([rd objectForKey:@"a"]));
        printf("objcType i=%s d=%s b=%s\n", [[rd objectForKey:@"i"] objCType],
            [[rd objectForKey:@"d"] objCType], [[rd objectForKey:@"b"] objCType]);

        [rd removePersistentDomainForName:suite];
        printf("afterRemove count=%lu\n", (unsigned long)[[rd persistentDomainForName:suite] count]);
        [rd release];
        [ud release];
    }
    return 0;
}
