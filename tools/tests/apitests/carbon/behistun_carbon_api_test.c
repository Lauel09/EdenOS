/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 Carbon parity probe: TIS constants, AH help book NULL/missing
 * validation, and ShowHideProcess NULL validation. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

extern OSStatus AHRegisterHelpBookWithURL(CFURLRef);

static const char *cs(CFStringRef s) {
    static char b[4][256];
    static int k;
    char *o = b[k++ & 3];
    if (!s) return "(null)";
    if (!CFStringGetCString(s, o, 256, kCFStringEncodingUTF8)) return "(bad)";
    return o;
}

int main(void) {
    setbuf(stdout, NULL);
    printf("CHECK tis_mode_enabled: %s\n", cs(kTISTypeKeyboardInputMethodModeEnabled));
    printf("CHECK tis_without_modes: %s\n", cs(kTISTypeKeyboardInputMethodWithoutModes));
    printf("CHECK tis_nonnull: %d\n",
           kTISTypeKeyboardInputMethodModeEnabled != NULL &&
           kTISTypeKeyboardInputMethodWithoutModes != NULL);

    printf("CHECK ah_null: %d\n", (int)AHRegisterHelpBookWithURL(NULL));
    CFURLRef missing = CFURLCreateWithFileSystemPath(
        NULL, CFSTR("/tmp/behistun183-no-such-helpbook"), kCFURLPOSIXPathStyle, true);
    printf("CHECK ah_missing: %d\n", (int)AHRegisterHelpBookWithURL(missing));
    CFRelease(missing);

    /* EdenOS-specific AH existing-path unimpErr, AE suspend/resume runtime and
     * process hide/show effects live in tools/tests/unittests/behistun/. */
    printf("CHECK showhide_null: %d\n", (int)ShowHideProcess(NULL, true));
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-CARBON-DONE\n");
    return 0;
}
