// SPDX-License-Identifier: MPL-2.0
// app_transmission_10_nsurl_cfurl_test.m
// Differential parity test for APP-TRANSMISSION-10: -[NSURL _cfurl]
// Verifies macOS-parity CFURLRef bridging, CFGetTypeID, CFURLGetString,
// CFURLCopyFileSystemPath, CFURLGetBaseURL, CFURLCopyAbsoluteURL,
// CFURLHasDirectoryPath, CFEqual, repeated-call stability, and lifetime
// semantics across file URLs, relative URLs, HTTP/HTTPS URLs, magnet URLs,
// percent-encoded paths, and CF-created bridged URLs.

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

@interface NSURL (EdenPrivateCFURL)
- (CFURLRef)_cfurl;
@end

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static NSString *make_url_str(NSString *scheme, NSString *rest) {
    return [NSString stringWithFormat:@"%@:%c%c%@", scheme, '/', '/', rest];
}

static NSString *make_opaque_url_str(NSString *scheme, NSString *rest) {
    return [NSString stringWithFormat:@"%@:%@", scheme, rest];
}

static int cfstr_eq(CFStringRef s, const char *expected) {
    if (!s || !expected)
        return 0;
    NSString *ns = (__bridge NSString *)s;
    const char *u = [ns UTF8String];
    return u != NULL && strcmp(u, expected) == 0;
}

int main(void) {
    @autoreleasepool {
        // 1. File URL (non-directory)
        NSURL *f1 = [NSURL fileURLWithPath:@"/tmp/test_file.txt" isDirectory:NO];
        check("file_nondir_responds", [f1 respondsToSelector:@selector(_cfurl)] ? 1 : 0);
        CFURLRef cf_f1 = [f1 _cfurl];
        CFURLRef cf_f1_b = [f1 _cfurl];
        check("file_nondir_nonnull", cf_f1 != NULL);
        check("file_nondir_same_ptr", cf_f1 != NULL && cf_f1 == cf_f1_b);
        check("file_nondir_typeid", cf_f1 != NULL && CFGetTypeID(cf_f1) == CFURLGetTypeID());
        if (cf_f1) {
            CFIndex rc1 = CFGetRetainCount(cf_f1);
            CFURLRef cf_f1_c = [f1 _cfurl];
            CFIndex rc2 = CFGetRetainCount(cf_f1_c);
            check("file_nondir_rc_stable", rc1 == rc2);
            NSString *expStr = make_url_str(@"file", @"/tmp/test_file.txt");
            check("file_nondir_string", cfstr_eq(CFURLGetString(cf_f1), [expStr UTF8String]));
            check("file_nondir_no_base", CFURLGetBaseURL(cf_f1) == NULL);
            CFStringRef p = CFURLCopyFileSystemPath(cf_f1, kCFURLPOSIXPathStyle);
            check("file_nondir_fspath", cfstr_eq(p, "/tmp/test_file.txt"));
            if (p)
                CFRelease(p);
            check("file_nondir_hasdir_false", !CFURLHasDirectoryPath(cf_f1));
        }

        // 2. File URL (directory)
        NSURL *f2 = [NSURL fileURLWithPath:@"/tmp/test_dir" isDirectory:YES];
        CFURLRef cf_f2 = [f2 _cfurl];
        check("file_dir_nonnull", cf_f2 != NULL);
        check("file_dir_typeid", cf_f2 != NULL && CFGetTypeID(cf_f2) == CFURLGetTypeID());
        if (cf_f2) {
            NSString *expStr = make_url_str(@"file", @"/tmp/test_dir/");
            check("file_dir_string", cfstr_eq(CFURLGetString(cf_f2), [expStr UTF8String]));
            CFStringRef p = CFURLCopyFileSystemPath(cf_f2, kCFURLPOSIXPathStyle);
            check("file_dir_fspath", cfstr_eq(p, "/tmp/test_dir"));
            if (p)
                CFRelease(p);
            check("file_dir_hasdir_true", CFURLHasDirectoryPath(cf_f2) ? 1 : 0);
        }

        // 3. Percent-encoded file URL (spaces)
        NSURL *f3 = [NSURL fileURLWithPath:@"/tmp/hello world/test doc.txt" isDirectory:NO];
        CFURLRef cf_f3 = [f3 _cfurl];
        check("file_spaces_nonnull", cf_f3 != NULL);
        if (cf_f3) {
            NSString *expStr = make_url_str(@"file", @"/tmp/hello%20world/test%20doc.txt");
            check("file_spaces_string", cfstr_eq(CFURLGetString(cf_f3), [expStr UTF8String]));
            CFStringRef p = CFURLCopyFileSystemPath(cf_f3, kCFURLPOSIXPathStyle);
            check("file_spaces_fspath", cfstr_eq(p, "/tmp/hello world/test doc.txt"));
            if (p)
                CFRelease(p);
        }

        // 4. HTTPS URL with port, path, query, fragment
        NSString *httpsStr =
            make_url_str(@"https", @"example.invalid:8443/path/to/res?k=v&x=1#frag");
        NSURL *u1 = [NSURL URLWithString:httpsStr];
        CFURLRef cf_u1 = [u1 _cfurl];
        check("https_nonnull", cf_u1 != NULL);
        check("https_typeid", cf_u1 != NULL && CFGetTypeID(cf_u1) == CFURLGetTypeID());
        if (cf_u1) {
            check("https_string", cfstr_eq(CFURLGetString(cf_u1), [httpsStr UTF8String]));
            check("https_no_base", CFURLGetBaseURL(cf_u1) == NULL);
            CFStringRef p = CFURLCopyFileSystemPath(cf_u1, kCFURLPOSIXPathStyle);
            check("https_fspath", cfstr_eq(p, "/path/to/res"));
            if (p)
                CFRelease(p);
            check("https_hasdir_false", !CFURLHasDirectoryPath(cf_u1));
        }

        // 5. Relative URL with baseURL
        NSString *baseStr = make_url_str(@"https", @"example.invalid/base/dir/");
        NSURL *base = [NSURL URLWithString:baseStr];
        NSURL *rel = [NSURL URLWithString:@"sub/item.html?q=1#top" relativeToURL:base];
        CFURLRef cf_rel = [rel _cfurl];
        check("rel_nonnull", cf_rel != NULL);
        if (cf_rel) {
            check("rel_string", cfstr_eq(CFURLGetString(cf_rel), "sub/item.html?q=1#top"));
            CFURLRef cf_base = CFURLGetBaseURL(cf_rel);
            check("rel_has_base", cf_base != NULL);
            check("rel_base_string",
                  cf_base != NULL && cfstr_eq(CFURLGetString(cf_base), [baseStr UTF8String]));
            CFURLRef cf_abs = CFURLCopyAbsoluteURL(cf_rel);
            NSString *expAbs =
                make_url_str(@"https", @"example.invalid/base/dir/sub/item.html?q=1#top");
            check("rel_abs_string",
                  cf_abs != NULL && cfstr_eq(CFURLGetString(cf_abs), [expAbs UTF8String]));
            if (cf_abs)
                CFRelease(cf_abs);
        }

        // 6. Magnet URL (opaque scheme used by Transmission)
        NSString *magStr =
            make_opaque_url_str(@"magnet", @"?xt=urn:btih:0123456789abcdef&dn=test%20file");
        NSURL *mag = [NSURL URLWithString:magStr];
        CFURLRef cf_mag = [mag _cfurl];
        check("magnet_nonnull", cf_mag != NULL);
        if (cf_mag) {
            check("magnet_string", cfstr_eq(CFURLGetString(cf_mag), [magStr UTF8String]));
            check("magnet_no_base", CFURLGetBaseURL(cf_mag) == NULL);
            check("magnet_hasdir_false", !CFURLHasDirectoryPath(cf_mag));
        }

        // 7. CFEqual across distinct equal NSURL instances
        NSURL *f1_dup = [NSURL fileURLWithPath:@"/tmp/test_file.txt" isDirectory:NO];
        CFURLRef cf_f1_dup = [f1_dup _cfurl];
        check("cfequal_same", cf_f1 != NULL && cf_f1_dup != NULL && CFEqual(cf_f1, cf_f1_dup));
        check("cfequal_diff", cf_f1 != NULL && cf_f2 != NULL && !CFEqual(cf_f1, cf_f2));

        // 8. CFURLCreateWithFileSystemPath bridged to NSURL
        CFURLRef rawCF = CFURLCreateWithFileSystemPath(
            kCFAllocatorDefault, CFSTR("/tmp/cf_created.txt"), kCFURLPOSIXPathStyle, false);
        NSURL *bridged = (__bridge NSURL *)rawCF;
        check("bridged_responds", [bridged respondsToSelector:@selector(_cfurl)] ? 1 : 0);
        CFURLRef cf_bridged = [bridged _cfurl];
        check("bridged_same_as_raw", cf_bridged == rawCF);
        check("bridged_typeid", cf_bridged != NULL && CFGetTypeID(cf_bridged) == CFURLGetTypeID());
        if (rawCF)
            CFRelease(rawCF);

        // 9. Lifetime / ownership: CFRetain survives NSURL dealloc without UAF
        CFURLRef retainedCF = NULL;
        @autoreleasepool {
            NSURL *temp = [NSURL fileURLWithPath:@"/tmp/lifetime_check.txt" isDirectory:NO];
            CFURLRef tcf = [temp _cfurl];
            if (tcf) {
                retainedCF = (CFURLRef)CFRetain(tcf);
            }
        }
        NSString *expLife = make_url_str(@"file", @"/tmp/lifetime_check.txt");
        check("lifetime_survives_retain",
              retainedCF != NULL && cfstr_eq(CFURLGetString(retainedCF), [expLife UTF8String]));
        if (retainedCF)
            CFRelease(retainedCF);

        // 10. Repeated-call stability & no leak/crash under loop
        int loop_ok = 1;
        for (int i = 0; i < 64; i++) {
            @autoreleasepool {
                NSURL *u = [NSURL fileURLWithPath:@"/tmp/loop_check.txt" isDirectory:NO];
                CFURLRef a = [u _cfurl];
                CFURLRef b = [u _cfurl];
                if (!a || a != b || CFGetTypeID(a) != CFURLGetTypeID()) {
                    loop_ok = 0;
                    break;
                }
            }
        }
        check("loop_stability", loop_ok);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-TRANSMISSION-10-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
