// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// open_files_launch_probe.m -- calls LSOpenFromURLSpec and reports its result
// and elapsed wall time.  --app PATH selects the explicit-application path.

#import <CoreFoundation/CoreFoundation.h>
#import <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static CFURLRef probe_url_from_arg(const char *arg) {
    if (strstr(arg, "://") != NULL) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, arg, kCFStringEncodingUTF8);
        if (!s)
            return NULL;
        CFURLRef u = CFURLCreateWithString(kCFAllocatorDefault, s, NULL);
        CFRelease(s);
        return u;
    }
    return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)arg,
                                                   (CFIndex)strlen(arg), false);
}

int main(int argc, char **argv) {
    const char *app = NULL;
    int first = 1;
    if (argc >= 4 && strcmp(argv[1], "--app") == 0) {
        app = argv[2];
        first = 3;
    }
    if (first >= argc) {
        fprintf(stderr, "usage: open-files-probe [--app PATH] file-or-url...\n");
        return 2;
    }
    CFMutableArrayRef items = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (int i = first; i < argc; i++) {
        CFURLRef u = probe_url_from_arg(argv[i]);
        if (u) {
            CFArrayAppendValue(items, u);
            CFRelease(u);
        }
    }
    CFURLRef appURL = NULL;
    if (app) {
        appURL = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)app,
                                                         (CFIndex)strlen(app), true);
    }
    LSLaunchURLSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.appURL = appURL;
    spec.itemURLs = items;
    spec.launchFlags = kLSLaunchDefaults;

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CFURLRef out = NULL;
    OSStatus st = LSOpenFromURLSpec(&spec, &out);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    long ms = (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000);
    char outpath[1024] = "";
    if (out) {
        CFURLGetFileSystemRepresentation(out, true, (UInt8 *)outpath, sizeof(outpath));
        CFRelease(out);
    }
    printf("OPEN_STATUS=%d MS=%ld OUT=%s\n", (int)st, ms, outpath);
    fflush(stdout);
    if (appURL)
        CFRelease(appURL);
    CFRelease(items);
    return 0;
}
