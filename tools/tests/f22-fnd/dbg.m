// SPDX-License-Identifier: MPL-2.0
// F22 isolation probe: call the DATE-section primitives one at a time, with a
// flushed step line before each, so a crash names its exact call.
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void step(const char *s) { printf("DBG %s\n", s); fflush(stdout); }

int main(void) {
    step("start");
    NSTimeZone *z0 = [NSTimeZone timeZoneForSecondsFromGMT:0];
    printf("DBG tz0 name=[%s] abbrev=[%s]\n", [[z0 name] UTF8String], [[z0 abbreviation] UTF8String]);
    fflush(stdout);

    step("cf-name-GMT");
    CFTimeZoneRef tz = CFTimeZoneCreateWithName(NULL, CFSTR("GMT"), true);
    printf("DBG cf-GMT=%p\n", (void *)tz); fflush(stdout);
    if (tz) CFRelease(tz);

    step("cf-name-GMT-space-0000");
    tz = CFTimeZoneCreateWithName(NULL, CFSTR("GMT +0000"), true);
    printf("DBG cf-GMT+0000=%p\n", (void *)tz); fflush(stdout);
    if (tz) CFRelease(tz);

    step("cf-name-UTC");
    tz = CFTimeZoneCreateWithName(NULL, CFSTR("UTC"), true);
    printf("DBG cf-UTC=%p\n", (void *)tz); fflush(stdout);
    if (tz) CFRelease(tz);

    step("path-append");
    CFURLRef base = CFURLCreateWithFileSystemPath(NULL, CFSTR("/usr/share/zoneinfo"),
        kCFURLPOSIXPathStyle, true);
    CFURLRef u = CFURLCreateCopyAppendingPathComponent(NULL, base, CFSTR("GMT"), false);
    printf("DBG url=%p\n", (void *)u); fflush(stdout);
    if (u) CFRelease(u);
    if (base) CFRelease(base);

    step("formatter-create");
    NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
    [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
    step("formatter-set-tz");
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"UTC"]];
    step("formatter-set-format");
    [f setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
    step("formatter-stringFromDate");
    NSString *s = [f stringFromDate:[NSDate dateWithTimeIntervalSince1970:1234567890]];
    printf("DBG fmt=[%s]\n", [s UTF8String]); fflush(stdout);

    step("DONE");
    return 0;
}
