// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// cfurl_enumerator_test.c
// Differential test for CFURLEnumeratorGetNextURL on a missing directory.
// macOS reports the failure once (kCFURLEnumeratorError with
// NSCocoaErrorDomain / NSFileReadNoSuchFileError) and then reports
// kCFURLEnumeratorEnd on every later call.

#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static CFURLEnumeratorResult next_url(CFURLEnumeratorRef enumerator, CFURLRef *url,
                                      CFErrorRef *error) {
    if (!enumerator)
        return (CFURLEnumeratorResult)-1;
    return CFURLEnumeratorGetNextURL(enumerator, url, error);
}

int main(void) {
    const char *missing = "/tmp/eden-cfurl-enumerator-missing-dir";
    const char *empty = "/tmp/eden-cfurl-enumerator-empty-dir";

    rmdir(missing);
    rmdir(empty);
    mkdir(empty, 0700);

    CFURLRef missingURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)missing, (CFIndex)strlen(missing), true);
    check("missing_url_created", missingURL != NULL);

    CFURLEnumeratorRef missingEnum = CFURLEnumeratorCreateForDirectoryURL(
        kCFAllocatorDefault, missingURL, kCFURLEnumeratorDefaultBehavior, NULL);
    check("missing_enum_created", missingEnum != NULL);

    CFURLRef url0 = NULL;
    CFErrorRef err0 = NULL;
    CFURLEnumeratorResult res0 = next_url(missingEnum, &url0, &err0);
    check("missing_first_is_error", res0 == kCFURLEnumeratorError);
    check("missing_first_url_is_null", url0 == NULL);
    check("missing_first_has_error", err0 != NULL);
    check("missing_first_error_domain",
          err0 != NULL && CFEqual(CFErrorGetDomain(err0), CFSTR("NSCocoaErrorDomain")));
    check("missing_first_error_code", err0 != NULL && CFErrorGetCode(err0) == 260);

    CFURLRef url1 = NULL;
    CFErrorRef err1 = NULL;
    CFURLEnumeratorResult res1 = next_url(missingEnum, &url1, &err1);
    check("missing_second_is_end", res1 == kCFURLEnumeratorEnd);
    check("missing_second_url_is_null", url1 == NULL);
    check("missing_second_no_error", err1 == NULL);

    CFURLRef url2 = NULL;
    CFErrorRef err2 = NULL;
    CFURLEnumeratorResult res2 = next_url(missingEnum, &url2, &err2);
    check("missing_third_is_end", res2 == kCFURLEnumeratorEnd);
    check("missing_third_no_error", err2 == NULL);

    CFURLRef url3 = NULL;
    CFErrorRef err3 = NULL;
    CFURLEnumeratorResult res3 = next_url(missingEnum, &url3, &err3);
    check("missing_fourth_is_end", res3 == kCFURLEnumeratorEnd);
    check("missing_fourth_no_error", err3 == NULL);

    if (err0)
        CFRelease(err0);
    if (err1)
        CFRelease(err1);
    if (err2)
        CFRelease(err2);
    if (err3)
        CFRelease(err3);
    if (url0)
        CFRelease(url0);
    if (url1)
        CFRelease(url1);
    if (url2)
        CFRelease(url2);
    if (url3)
        CFRelease(url3);
    if (missingEnum)
        CFRelease(missingEnum);
    if (missingURL)
        CFRelease(missingURL);

    CFURLRef emptyURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)empty, (CFIndex)strlen(empty), true);
    check("empty_url_created", emptyURL != NULL);

    CFURLEnumeratorRef emptyEnum = CFURLEnumeratorCreateForDirectoryURL(
        kCFAllocatorDefault, emptyURL, kCFURLEnumeratorDefaultBehavior, NULL);
    check("empty_enum_created", emptyEnum != NULL);

    CFURLRef emptyOut1 = NULL;
    CFErrorRef emptyErr1 = NULL;
    CFURLEnumeratorResult emptyRes1 = next_url(emptyEnum, &emptyOut1, &emptyErr1);
    check("empty_first_is_end", emptyRes1 == kCFURLEnumeratorEnd);
    check("empty_first_no_error", emptyErr1 == NULL);

    CFURLRef emptyOut2 = NULL;
    CFErrorRef emptyErr2 = NULL;
    CFURLEnumeratorResult emptyRes2 = next_url(emptyEnum, &emptyOut2, &emptyErr2);
    check("empty_second_is_end", emptyRes2 == kCFURLEnumeratorEnd);
    check("empty_second_no_error", emptyErr2 == NULL);

    if (emptyErr1)
        CFRelease(emptyErr1);
    if (emptyErr2)
        CFRelease(emptyErr2);
    if (emptyOut1)
        CFRelease(emptyOut1);
    if (emptyOut2)
        CFRelease(emptyOut2);
    if (emptyEnum)
        CFRelease(emptyEnum);
    if (emptyURL)
        CFRelease(emptyURL);

    rmdir(empty);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("CF-CFURL-ENUMERATOR-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
