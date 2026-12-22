/*
 * d5foundation.m -- Foundation probes for the D5 host-binary suite.
 * Built on the host with Apple's SDK for x86_64, run unchanged in the guest.
 * Select a case with -DCASE_<NAME>.  ASCII-only output; no host-specific
 * paths, locales, PIDs or hostnames are printed.
 */
#import <Foundation/Foundation.h>
#include <stdio.h>

static void d5puts(const char *tag, NSString *s)
{
    printf("D5P:%s:%s\n", tag, s ? [s UTF8String] : "null");
}

#ifdef CASE_NSSTRING
int main(void)
{
    @autoreleasepool {
        NSString *s = [NSString stringWithFormat:@"n-%d", 6 * 7];
        printf("D5P:nsstring:len=%lu\n", (unsigned long)[s length]);
        d5puts("nsstring", s);
        d5puts("nsstring", [s uppercaseString]);
    }
    return 0;
}
#endif

#ifdef CASE_NSARRAY
int main(void)
{
    @autoreleasepool {
        NSArray *a = @[ @"alpha", @"beta" ];
        printf("D5P:nsarray:count=%lu\n", (unsigned long)[a count]);
        d5puts("nsarray", [a objectAtIndex:0]);
        d5puts("nsarray", [a componentsJoinedByString:@","]);
    }
    return 0;
}
#endif

#ifdef CASE_NSDICT
int main(void)
{
    @autoreleasepool {
        NSDictionary *d = @{ @"k": @"v", @"n": @"2" };
        printf("D5P:nsdict:count=%lu\n", (unsigned long)[d count]);
        d5puts("nsdict", [d objectForKey:@"k"]);
        printf("D5P:nsdict:hasK=%s hasZ=%s\n",
               [d objectForKey:@"k"] ? "yes" : "no",
               [d objectForKey:@"z"] ? "yes" : "no");
    }
    return 0;
}
#endif

#ifdef CASE_NSFILEMGR
int main(void)
{
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        BOOL isdir = NO;
        BOOL tmp = [fm fileExistsAtPath:@"/private/tmp" isDirectory:&isdir];
        printf("D5P:nsfilemgr:tmp=%s dir=%s etc=%s\n",
               tmp ? "yes" : "no", isdir ? "yes" : "no",
               [fm fileExistsAtPath:@"/etc"] ? "yes" : "no");
    }
    return 0;
}
#endif

#ifdef CASE_NSDATE
/* NSClassFromString keeps _OBJC_CLASS_$_NSDate out of this binary's load-time
 * binds: ravyn CF does not re-export that class yet (cross-lane request),
 * though the class itself exists in Foundation. */
int main(void)
{
    @autoreleasepool {
        Class C = NSClassFromString(@"NSDate");
        id d = [C dateWithTimeIntervalSinceReferenceDate:0.0];
        printf("D5P:nsdate:ref=%.0f later=%s\n", [d timeIntervalSinceReferenceDate],
               [[d earlierDate:[C distantFuture]] isEqualToDate:d] ? "yes" : "no");
    }
    return 0;
}
#endif

#ifdef CASE_NSPROC
int main(void)
{
    @autoreleasepool {
        NSProcessInfo *p = [NSProcessInfo processInfo];
        d5puts("nsproc", [p processName]);
        printf("D5P:nsproc:argc=%lu\n", (unsigned long)[[p arguments] count]);
    }
    return 0;
}
#endif

#ifdef CASE_NSJSON
int main(void)
{
    @autoreleasepool {
        NSDictionary *src = @{ @"a": @(1), @"b": @"two" };
        NSData *j = [NSJSONSerialization dataWithJSONObject:src options:0 error:NULL];
        if (!j) { printf("D5P:nsjson:encodefail\n"); return 1; }
        id o = [NSJSONSerialization JSONObjectWithData:j options:0 error:NULL];
        d5puts("nsjson", [o[@"a"] description]);
        d5puts("nsjson", o[@"b"]);
        printf("D5P:nsjson:len=%lu\n", (unsigned long)[j length]);
    }
    return 0;
}
#endif

#ifdef CASE_NSDEFAULTS
/* Runtime class lookup for the same reason as CASE_NSDATE (CF re-export gap). */
int main(void)
{
    @autoreleasepool {
        Class C = NSClassFromString(@"NSUserDefaults");
        id u = [C standardUserDefaults];
        [u setObject:@"d5v" forKey:@"D5ProbeKey"];
        BOOL ok = [u synchronize];
        d5puts("nsdefaults", [u objectForKey:@"D5ProbeKey"]);
        printf("D5P:nsdefaults:sync=%s\n", ok ? "yes" : "no");
        [u removeObjectForKey:@"D5ProbeKey"];
    }
    return 0;
}
#endif

#ifdef CASE_NSDATA
int main(void)
{
    @autoreleasepool {
        NSData *d = [@"d5" dataUsingEncoding:NSUTF8StringEncoding];
        printf("D5P:nsdata:len=%lu\n", (unsigned long)[d length]);
        d5puts("nsdata", [d base64EncodedStringWithOptions:0]);
    }
    return 0;
}
#endif

#ifdef CASE_NSNUMBER
int main(void)
{
    @autoreleasepool {
        NSNumber *n = @(42);
        printf("D5P:nsnumber:i=%d d=%.1f\n", [n intValue], [n doubleValue]);
        d5puts("nsnumber", [n stringValue]);
    }
    return 0;
}
#endif

#ifdef CASE_NSSSET
int main(void)
{
    @autoreleasepool {
        id s = [NSClassFromString(@"NSSet") setWithObjects:@"a", @"b", nil];
        printf("D5P:nsset:count=%lu hasA=%s hasZ=%s\n",
               (unsigned long)[s count], [s containsObject:@"a"] ? "yes" : "no",
               [s containsObject:@"z"] ? "yes" : "no");
    }
    return 0;
}
#endif

#ifdef CASE_NSVALUE
int main(void)
{
    @autoreleasepool {
        NSValue *v = [NSValue valueWithRange:NSMakeRange(2, 3)];
        NSRange r = [v rangeValue];
        printf("D5P:nsvalue:loc=%lu len=%lu\n",
               (unsigned long)r.location, (unsigned long)r.length);
    }
    return 0;
}
#endif

#ifdef CASE_NSURL
int main(void)
{
    @autoreleasepool {
        id u = [NSClassFromString(@"NSURL") URLWithString:@"https://example.com/a"];
        d5puts("nsurl", [u host]);
        d5puts("nsurl", [u path]);
        printf("D5P:nsurl:port=%s\n", [(NSURL *)u port] ? "set" : "null");
    }
    return 0;
}
#endif

#ifdef CASE_NSNULL
int main(void)
{
    @autoreleasepool {
        Class C = NSClassFromString(@"NSNull");
        id n = [C null];
        printf("D5P:nsnull:singleton=%s\n", n == [C null] ? "yes" : "no");
    }
    return 0;
}
#endif

#ifdef CASE_NSINDEXSET
int main(void)
{
    @autoreleasepool {
        NSIndexSet *s = [NSIndexSet indexSetWithIndex:3];
        printf("D5P:nsindexset:count=%lu first=%lu\n",
               (unsigned long)[s count], (unsigned long)[s firstIndex]);
    }
    return 0;
}
#endif
