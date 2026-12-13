/* SPDX-License-Identifier: MPL-2.0 */
/* Pins which call in the CFBundle empty-Info.plist error path hangs in the guest.
   Each step runs in a forked child with an 8s alarm so one hang does not stop the rest. */
#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdlib.h>

extern void CFLog(int32_t lev, CFStringRef format, ...);

static CFErrorRef makeError(void) {
    CFDataRef ed = CFDataCreate(kCFAllocatorDefault, NULL, 0);
    CFErrorRef err = NULL;
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, ed, kCFPropertyListMutableContainers, NULL, &err);
    if (pl) CFRelease(pl);
    CFRelease(ed);
    return err;
}

static void step(const char *name, void (*fn)(void)) {
    pid_t p = fork();
    if (p == 0) {
        alarm(8);
        fn();
        printf("STEP %s done\n", name);
        fflush(stdout);
        _exit(0);
    }
    int st = 0;
    if (p > 0) waitpid(p, &st, 0);
    const char *r = "fail";
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) r = "ok";
    else if (WIFSIGNALED(st)) r = "HANG";
    printf("STEP %s %s\n", name, r);
    fflush(stdout);
}

static void stUserInfo(void) { CFErrorRef e = makeError(); if (e) { CFDictionaryRef ui = CFErrorCopyUserInfo(e); if (ui) CFRelease(ui); CFRelease(e); } }
static void stDesc(void) { CFErrorRef e = makeError(); if (e) { CFStringRef d = CFErrorCopyDescription(e); if (d) CFRelease(d); CFRelease(e); } }
static void stLogErr(void) { CFErrorRef e = makeError(); if (e) { CFLog(3, CFSTR("f15 err %@"), e); CFRelease(e); } }
static void stLogPlain(void) { CFLog(3, CFSTR("f15 plain log")); }
static void stBundleID(void) { CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.CoreFoundation")); if (b) CFRelease(b); }
static void stInfoDict(void) {
    CFURLRef u = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/System/Library/Frameworks/CoreFoundation.framework"), kCFURLPOSIXPathStyle, true);
    if (u) { CFDictionaryRef d = CFBundleCopyInfoDictionaryInDirectory(u); if (d) CFRelease(d); CFRelease(u); }
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("BEGIN f15-cf errprobe\n");
    step("userinfo", stUserInfo);
    step("desc", stDesc);
    step("logerr", stLogErr);
    step("logplain", stLogPlain);
    step("bundleid", stBundleID);
    step("infodict", stInfoDict);
    printf("END f15-cf errprobe\n");
    return 0;
}
