/*
 * Y9-host-cf-runtime.m -- audit-clean variant of the Foundation test.
 *
 * Y9-host-cf.m (the straightforward version) is the repro for a real M5
 * blocker: a host-built Foundation binary has load-time references to
 * _OBJC_CLASS_$_NSArray / _OBJC_CLASS_$_NSDictionary that Apple's
 * CoreFoundation re-exports but ravyn's does not (symaudit finding, routed to
 * the CoreFoundation lane).  This variant resolves the classes at runtime
 * with NSClassFromString so it can actually be launched in the guest and
 * exercise CFStringCreateWithFormat, NSArray/-[description],
 * NSDictionary/-[description] and NSFileManager.  Still built on the host
 * with Apple's SDK for x86_64, copied into the guest unchanged.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

#include <stdio.h>

int main(void)
{
    @autoreleasepool {
        CFStringRef s = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                                 CFSTR("cf-%d"), 6 * 7);
        char buf[128];
        if (s == NULL || !CFStringGetCString(s, buf, sizeof(buf),
                                             kCFStringEncodingUTF8)) {
            printf("Y9F:cfstring=fail\n");
            return 1;
        }
        printf("Y9F:cfstring=%s\n", buf);
        CFRelease(s);

        Class arrayClass = NSClassFromString(@"NSArray");
        id a = [[arrayClass alloc] initWithObjects:@"alpha", @"beta", nil];
        printf("Y9F:array=%s\n", [[a description] UTF8String]);

        Class dictClass = NSClassFromString(@"NSDictionary");
        id d = [[dictClass alloc] initWithObjectsAndKeys:@"v", @"k", nil];
        printf("Y9F:dict=%s\n", [[d description] UTF8String]);

        Class fmClass = NSClassFromString(@"NSFileManager");
        id fm = [fmClass defaultManager];
        BOOL ok = [fm fileExistsAtPath:@"/private/tmp"];
        printf("Y9F:filemgr=%s\n", ok ? "yes" : "no");
    }
    return 0;
}
