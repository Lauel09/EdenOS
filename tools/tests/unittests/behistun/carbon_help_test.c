/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific Help Manager registration errors (#183): existing paths
 * report unimpErr (-4), invalid paths keep paramErr (-50).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <unistd.h>

extern OSStatus AHRegisterHelpBookWithURL(CFURLRef);

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    ck("ah_null", AHRegisterHelpBookWithURL(NULL), -50);

    CFURLRef missing = CFURLCreateWithFileSystemPath(
        NULL, CFSTR("/tmp/behistun183-no-such-helpbook"), kCFURLPOSIXPathStyle, true);
    ck("ah_missing", AHRegisterHelpBookWithURL(missing), -50);
    CFRelease(missing);

    CFURLRef dir = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp"),
                                                 kCFURLPOSIXPathStyle, true);
    ck("ah_existing_dir", AHRegisterHelpBookWithURL(dir), -4);
    CFRelease(dir);

    const char *path = "/tmp/behistun183-ah-file";
    FILE *f = fopen(path, "w");
    if (f) { fputs("x", f); fclose(f); }
    CFURLRef file = CFURLCreateWithFileSystemPath(
        NULL, CFSTR("/tmp/behistun183-ah-file"), kCFURLPOSIXPathStyle, false);
    ck("ah_existing_file", AHRegisterHelpBookWithURL(file), -4);
    CFRelease(file);
    unlink(path);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-CARBON-HELP-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
