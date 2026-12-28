// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// sec_constants_init_test.c
// Checks constructor-time Security CFString constants and code-signing lookup.

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void check(const char *name, int ok) {
    checks++;
    if (!ok)
        failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
}

int main(void) {
    check("info_identifier", kSecCodeInfoIdentifier != NULL &&
                                 CFGetTypeID(kSecCodeInfoIdentifier) == CFStringGetTypeID());
    check("info_main_executable",
          kSecCodeInfoMainExecutable != NULL &&
              CFGetTypeID(kSecCodeInfoMainExecutable) == CFStringGetTypeID());
    check("policy_apple_ssl",
          kSecPolicyAppleSSL != NULL && CFGetTypeID(kSecPolicyAppleSSL) == CFStringGetTypeID());
    check("policy_apple_smime",
          kSecPolicyAppleSMIME != NULL && CFGetTypeID(kSecPolicyAppleSMIME) == CFStringGetTypeID());
    check("policy_code_signing",
          kSecPolicyAppleCodeSigning != NULL &&
              CFGetTypeID(kSecPolicyAppleCodeSigning) == CFStringGetTypeID());

    CFURLRef url =
        CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)"/usr/bin/curl",
                                                (CFIndex)strlen("/usr/bin/curl"), false);
    SecStaticCodeRef code = NULL;
    OSStatus st = url ? SecStaticCodeCreateWithPath(url, 0, &code) : -1;
    check("static_code_create", st == 0 && code != NULL);
    CFDictionaryRef info = NULL;
    if (code != NULL) {
        st = SecCodeCopySigningInformation(code, (SecCSFlags)0, &info);
        check("signing_information", st == 0 && info != NULL && CFDictionaryGetCount(info) > 0);
    }
    if (info)
        CFRelease(info);
    if (code)
        CFRelease(code);
    if (url)
        CFRelease(url);

    printf("CHECKS=%d FAILS=%d\n", checks, failures);
    return failures ? 1 : 0;
}
