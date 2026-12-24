/* SPDX-License-Identifier: MPL-2.0 */
/*
 * cfurl_bridge_test.m
 * Found by ticket APP-VSCODIUM-5.
 *
 * Differential host-vs-EdenOS probe for CF-CFURL-BRIDGE:
 *   Verifies CoreFoundation CF_OBJC_CALLV / toll-free bridging for Foundation
 *   NSURL, NSError, and NSMutableArray — specifically the exact
 *   CFURLCopyScheme + CFURLCopyFileSystemPath sequence used by Electron's
 *   base::apple::NSURLToFilePath(NSURL*) that crashed VSCodium with
 *   SIGSEGV (far=0x8) in CFStringGetLength(NULL).
 *
 * Pure public CoreFoundation + Foundation APIs only (macOS-clean).
 */

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static int cfstr_eq(CFStringRef s, const char *expected) {
    if (!s)
        return 0;
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8))
        return 0;
    return strcmp(buf, expected) == 0;
}

static CFComparisonResult cmp_cfstr(const void *a, const void *b, void *ctx) {
    (void)ctx;
    return CFStringCompare((CFStringRef)a, (CFStringRef)b, 0);
}

int main(void) {
    @autoreleasepool {
        /* 1. Exact Electron base::apple::NSURLToFilePath(NSURL*) pattern,
         *    including a space (%20) in the path like "Electron Framework.framework". */
        NSString *spacedPath = @"/Applications/VSCodium.app/Contents/Frameworks/Electron "
                               @"Framework.framework/Versions/A/Resources/Info.plist";
        NSURL *fileURL = [NSURL fileURLWithPath:spacedPath];
        check("file_nsurl_nonnull", fileURL != nil);

        CFURLRef cfFileURL = (__bridge CFURLRef)fileURL;
        CFStringRef scheme = CFURLCopyScheme(cfFileURL);
        check("file_cfurl_copy_scheme_nonnull", scheme != NULL);
        check("file_cfurl_scheme_is_file",
              scheme != NULL && CFStringCompare(scheme, CFSTR("file"), kCFCompareCaseInsensitive) ==
                                    kCFCompareEqualTo);
        if (scheme)
            CFRelease(scheme);

        CFStringRef fsPath = CFURLCopyFileSystemPath(cfFileURL, kCFURLPOSIXPathStyle);
        check("file_cfurl_copy_fspath_nonnull", fsPath != NULL);
        check("file_cfurl_copy_fspath_exact",
              cfstr_eq(fsPath, "/Applications/VSCodium.app/Contents/Frameworks/Electron "
                               "Framework.framework/Versions/A/Resources/Info.plist"));
        if (fsPath)
            CFRelease(fsPath);

        uint8_t fsBuf[1024];
        memset(fsBuf, 0, sizeof(fsBuf));
        Boolean gotFS = CFURLGetFileSystemRepresentation(cfFileURL, true, fsBuf, sizeof(fsBuf));
        check("file_cfurl_get_fsrep_ok",
              gotFS && strcmp((const char *)fsBuf,
                              "/Applications/VSCodium.app/Contents/Frameworks/Electron "
                              "Framework.framework/Versions/A/Resources/Info.plist") == 0);

        Boolean isFileRef = CFURLIsFileReferenceURL(cfFileURL);
        check("file_cfurl_not_file_ref", !isFileRef);

        /* 2. NSBundle URLs (bundleURL / executableURL) bridged to CFURL */
        NSURL *bundleURL = [[NSBundle mainBundle] bundleURL];
        check("bundle_url_nonnull", bundleURL != nil);
        CFStringRef bScheme = CFURLCopyScheme((__bridge CFURLRef)bundleURL);
        check("bundle_url_scheme_file", cfstr_eq(bScheme, "file"));
        if (bScheme)
            CFRelease(bScheme);

        CFStringRef bPath =
            CFURLCopyFileSystemPath((__bridge CFURLRef)bundleURL, kCFURLPOSIXPathStyle);
        check("bundle_url_fspath_nonnull", bPath != NULL && CFStringGetLength(bPath) > 0);
        if (bPath)
            CFRelease(bPath);

        /* 3. Full hierarchical NSURL components via CFURL accessors (CF_OBJC_CALLV) */
        NSString *webStr =
            [NSString stringWithFormat:@"%@://%@:%@@%@:8443/dir/my%%20file.txt?k=v%%201#sec%%202",
                                       @"custom", @"alice", @"secret", @"host.local"];
        NSURL *webURL = [NSURL URLWithString:webStr];
        check("web_nsurl_nonnull", webURL != nil);
        CFURLRef cfWeb = (__bridge CFURLRef)webURL;

        CFStringRef wScheme = CFURLCopyScheme(cfWeb);
        check("web_scheme", cfstr_eq(wScheme, "custom"));
        if (wScheme)
            CFRelease(wScheme);

        CFStringRef wHost = CFURLCopyHostName(cfWeb);
        check("web_host", cfstr_eq(wHost, "host.local"));
        if (wHost)
            CFRelease(wHost);

        SInt32 wPort = CFURLGetPortNumber(cfWeb);
        check("web_port", wPort == 8443);

        CFStringRef wUser = CFURLCopyUserName(cfWeb);
        check("web_user", cfstr_eq(wUser, "alice"));
        if (wUser)
            CFRelease(wUser);

        CFStringRef wPass = CFURLCopyPassword(cfWeb);
        check("web_pass", cfstr_eq(wPass, "secret"));
        if (wPass)
            CFRelease(wPass);

        CFStringRef wQuery = CFURLCopyQueryString(cfWeb, CFSTR(""));
        check("web_query_decoded", cfstr_eq(wQuery, "k=v 1"));
        if (wQuery)
            CFRelease(wQuery);

        CFStringRef wFrag = CFURLCopyFragment(cfWeb, CFSTR(""));
        check("web_fragment_decoded", cfstr_eq(wFrag, "sec 2"));
        if (wFrag)
            CFRelease(wFrag);

        /* 4. Relative NSURL -> CFURLCopyAbsoluteURL + CFURLCopyScheme */
        NSString *baseStr = [NSString stringWithFormat:@"%@://%@/a/b/", @"custom", @"host.local"];
        NSURL *baseURL = [NSURL URLWithString:baseStr];
        NSURL *relURL = [NSURL URLWithString:@"c/d.html" relativeToURL:baseURL];
        check("rel_nsurl_nonnull", relURL != nil);

        CFURLRef absCF = CFURLCopyAbsoluteURL((__bridge CFURLRef)relURL);
        check("rel_copy_abs_nonnull", absCF != NULL);
        char expectedAbs[128];
        snprintf(expectedAbs, sizeof(expectedAbs), "%s://%s/a/b/c/d.html", "custom", "host.local");
        check("rel_copy_abs_string", absCF != NULL && cfstr_eq(CFURLGetString(absCF), expectedAbs));
        if (absCF)
            CFRelease(absCF);

        CFStringRef relScheme = CFURLCopyScheme((__bridge CFURLRef)relURL);
        check("rel_copy_scheme", cfstr_eq(relScheme, "custom"));
        if (relScheme)
            CFRelease(relScheme);

        /* 5. NSError -> CFErrorCopy{Description,FailureReason,RecoverySuggestion} */
        NSDictionary *ui = [NSDictionary
            dictionaryWithObjectsAndKeys:@"custom desc", NSLocalizedDescriptionKey,
                                         @"custom reason", NSLocalizedFailureReasonErrorKey,
                                         @"custom recovery", NSLocalizedRecoverySuggestionErrorKey,
                                         nil];
        NSError *nsErr = [NSError errorWithDomain:@"org.edenos.cfbridge" code:77 userInfo:ui];
        CFErrorRef cfErr = (__bridge CFErrorRef)nsErr;

        CFStringRef eDesc = CFErrorCopyDescription(cfErr);
        check("cferror_desc", cfstr_eq(eDesc, "custom desc"));
        if (eDesc)
            CFRelease(eDesc);

        CFStringRef eReason = CFErrorCopyFailureReason(cfErr);
        check("cferror_reason", cfstr_eq(eReason, "custom reason"));
        if (eReason)
            CFRelease(eReason);

        CFStringRef eRecov = CFErrorCopyRecoverySuggestion(cfErr);
        check("cferror_recovery", cfstr_eq(eRecov, "custom recovery"));
        if (eRecov)
            CFRelease(eRecov);

        /* 6. NSMutableArray -> CFArraySortValues (CF_OBJC_CALLV isKindOfClass:) */
        NSMutableArray *arr = [NSMutableArray arrayWithObjects:@"charlie", @"alpha", @"bravo", nil];
        CFArraySortValues((__bridge CFMutableArrayRef)arr, CFRangeMake(0, 3), cmp_cfstr, NULL);
        check("cfarray_sort_nsmutablearray",
              [[arr objectAtIndex:0] isEqualToString:@"alpha"] &&
                  [[arr objectAtIndex:1] isEqualToString:@"bravo"] &&
                  [[arr objectAtIndex:2] isEqualToString:@"charlie"]);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("CF-CFURL-BRIDGE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
