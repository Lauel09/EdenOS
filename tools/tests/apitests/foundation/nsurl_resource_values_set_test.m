// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// API test for NSURL/CFURL setResourceValue round-trip and error reporting (#315).

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

@interface NSURL (EdenResourceValueDecls)
- (BOOL)getResourceValue:(out id *)value forKey:(NSString *)key error:(out NSError **)error;
- (BOOL)setResourceValue:(id)value forKey:(NSString *)key error:(out NSError **)error;
@end

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) {
        g_pass++;
    } else {
        fprintf(stderr, "FAIL: %s\n", name);
        g_fail++;
    }
}

int main(void) {
    @autoreleasepool {
        NSString *path = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString
                                               stringWithFormat:@"res_set_%d.txt", (int)getpid()]];
        NSURL *url = [NSURL fileURLWithPath:path];
        [@"data" writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:nil];

        NSError *err = nil;
        id val = nil;

        /* Hidden flag round-trip */
        check([url setResourceValue:@YES forKey:@"NSURLIsHiddenKey" error:&err] == YES &&
                  err == nil,
              "set hidden YES");
        check([url getResourceValue:&val forKey:@"NSURLIsHiddenKey" error:&err] == YES &&
                  [val boolValue] == YES,
              "get hidden YES");
        check([url setResourceValue:@NO forKey:@"NSURLIsHiddenKey" error:&err] == YES && err == nil,
              "set hidden NO");

        /* User-immutable flag round-trip */
        check([url setResourceValue:@YES forKey:@"NSURLIsUserImmutableKey" error:&err] == YES &&
                  err == nil,
              "set immutable YES");
        check([url getResourceValue:&val forKey:@"NSURLIsUserImmutableKey" error:&err] == YES &&
                  [val boolValue] == YES,
              "get immutable YES");
        check([url setResourceValue:@NO forKey:@"NSURLIsUserImmutableKey" error:&err] == YES &&
                  err == nil,
              "set immutable NO");

        /* Backup exclusion round-trip */
        check([url setResourceValue:@YES forKey:@"NSURLIsExcludedFromBackupKey"
                              error:&err] == YES &&
                  err == nil,
              "set backup excluded YES");
        check([url getResourceValue:&val forKey:@"NSURLIsExcludedFromBackupKey"
                              error:&err] == YES &&
                  [val boolValue] == YES,
              "get backup excluded YES");
        check([url setResourceValue:@NO forKey:@"NSURLIsExcludedFromBackupKey" error:&err] == YES &&
                  err == nil,
              "set backup excluded NO");

        /* CFURLSetResourcePropertyForKey round-trip */
        CFErrorRef cerr = NULL;
        CFTypeRef cval = NULL;
        check(CFURLSetResourcePropertyForKey((__bridge CFURLRef)url, kCFURLIsHiddenKey,
                                             kCFBooleanTrue, &cerr) == true &&
                  cerr == NULL,
              "CF set hidden true");
        check(CFURLCopyResourcePropertyForKey((__bridge CFURLRef)url, kCFURLIsHiddenKey, &cval,
                                              &cerr) == true &&
                  cval == kCFBooleanTrue,
              "CF get hidden true");
        if (cval) {
            CFRelease(cval);
            cval = NULL;
        }
        CFURLSetResourcePropertyForKey((__bridge CFURLRef)url, kCFURLIsHiddenKey, kCFBooleanFalse,
                                       NULL);

        /* Missing file returns NO + error */
        NSURL *missing = [NSURL fileURLWithPath:[path stringByAppendingString:@".missing"]];
        err = nil;
        check([missing setResourceValue:@YES forKey:@"NSURLIsHiddenKey" error:&err] == NO &&
                  err != nil,
              "missing file returns NO with error");

        /* Unknown key matches macOS (returns YES, nil error) */
        err = nil;
        check([url setResourceValue:@YES forKey:@"com.edenos.unknownKey" error:&err] == YES &&
                  err == nil,
              "unknown key returns YES like macOS");

        [[NSFileManager defaultManager] removeItemAtURL:url error:nil];
    }
    printf("PASS=%d FAILS=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
