/*
 * Y9-host-cf.m -- host-built CoreFoundation / Foundation CLI for the M5 gate.
 *
 * Built with Apple's SDK/toolchain for x86_64 (not the ravyn SDK) and copied
 * into the guest unchanged.  Exercises CFStringCreateWithFormat, NSArray and
 * NSDictionary -description, and NSFileManager.  All output lines are prefixed
 * "Y9F:" so a serial gate can extract exactly the program output.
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

        NSArray *a = @[ @"alpha", @"beta" ];
        printf("Y9F:array=%s\n", [[a description] UTF8String]);

        NSDictionary *d = @{ @"k": @"v" };
        printf("Y9F:dict=%s\n", [[d description] UTF8String]);

        NSFileManager *fm = [NSFileManager defaultManager];
        BOOL ok = [fm fileExistsAtPath:@"/private/tmp"];
        printf("Y9F:filemgr=%s\n", ok ? "yes" : "no");
    }
    return 0;
}
