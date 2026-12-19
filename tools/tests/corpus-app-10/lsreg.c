/* SPDX-License-Identifier: MPL-2.0
 * lsreg.c -- Minimal stock-SDK LaunchServices bundle registration helper.
 * Calls LSRegisterURL() on the given .app bundle path and exits 0 on noErr.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s /path/to/App.app\n", argv[0]);
        return 2;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)argv[1], (CFIndex)strlen(argv[1]), true);
    if (!url) return 1;
    OSStatus st = LSRegisterURL(url, true);
    CFRelease(url);
    if (st != noErr) {
        fprintf(stderr, "LSRegisterURL(%s) failed status=%d\n", argv[1], (int)st);
        return 1;
    }
    return 0;
}
