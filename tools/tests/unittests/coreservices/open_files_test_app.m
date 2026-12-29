// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// open_files_test_app.m -- LaunchServices open-documents test application.
// OPEN_FILES_TEST_MODE selects normal (AppKit), bg (CoreServices handler
// installed on a background thread) or nohandler (never installs a handler).

#import <Cocoa/Cocoa.h>
#import <CoreServices/CoreServices.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static pthread_t g_main_thread;

static void test_log(NSString *msg) {
    const char *path = getenv("OPEN_FILES_TEST_LOG");
    if (!path || !path[0])
        path = "/tmp/open-files-test.log";
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0)
        return;
    const char *s = [msg UTF8String];
    if (!s)
        s = "";
    size_t len = strlen(s);
    while (len > 0) {
        ssize_t n = write(fd, s, len);
        if (n <= 0)
            break;
        s += n;
        len -= (size_t)n;
    }
    close(fd);
}

static void test_log_event(NSArray *paths) {
    NSInteger count = (NSInteger)[paths count];
    NSString *detail;
    if (count <= 8) {
        detail = [NSString stringWithFormat:@"files=%@", [paths componentsJoinedByString:@"|"]];
    } else {
        detail =
            [NSString stringWithFormat:@"first=%@ last=%@", count ? [paths objectAtIndex:0] : @"",
                                       count ? [paths lastObject] : @""];
    }
    int on_main = pthread_equal(pthread_self(), g_main_thread) ? 1 : 0;
    test_log([NSString stringWithFormat:@"EVENT pid=%d main=%d count=%ld %@\n", getpid(), on_main,
                                        (long)count, detail]);
}

@interface OpenFilesDelegate : NSObject <NSApplicationDelegate>
@end

@implementation OpenFilesDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    test_log([NSString stringWithFormat:@"LAUNCH pid=%d mode=normal\n", getpid()]);
}

- (void)application:(NSApplication *)app openURLs:(NSArray<NSURL *> *)urls {
    (void)app;
    NSMutableArray *paths = [NSMutableArray array];
    for (NSURL *u in urls) {
        if ([u isFileURL]) {
            NSString *p = [u path];
            [paths addObject:(p ? p : [u absoluteString]) ?: @""];
        } else {
            [paths addObject:[u absoluteString] ?: @""];
        }
    }
    test_log_event(paths);
}
@end

static OSErr bg_open_documents_handler(const AppleEvent *event, AppleEvent *reply, SRefCon refcon) {
    (void)reply;
    (void)refcon;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSMutableArray *paths = [NSMutableArray array];
    AEDesc listDesc = {typeNull, NULL};
    if (AEGetParamDesc(event, keyDirectObject, typeAEList, &listDesc) == noErr) {
        long count = 0;
        if (AECountItems(&listDesc, &count) == noErr) {
            for (long i = 1; i <= count; i++) {
                AEDesc item = {typeNull, NULL};
                if (AEGetNthDesc(&listDesc, i, typeWildCard, NULL, &item) != noErr)
                    continue;
                Size size = AEGetDescDataSize(&item);
                if (size > 0) {
                    char *buf = (char *)malloc((size_t)size + 1);
                    if (buf && AEGetDescData(&item, buf, size) == noErr) {
                        buf[size] = '\0';
                        NSString *value = [NSString stringWithUTF8String:buf];
                        NSURL *url = value ? [NSURL URLWithString:value] : nil;
                        NSString *entry = nil;
                        if (url && ![url isFileURL])
                            entry = [url absoluteString];
                        else if (url)
                            entry = [url path];
                        else
                            entry = value;
                        if (entry)
                            [paths addObject:entry];
                    }
                    free(buf);
                }
                AEDisposeDesc(&item);
            }
        }
        AEDisposeDesc(&listDesc);
    }
    test_log_event(paths);
    [pool release];
    return noErr;
}

static void *bg_install_handler(void *arg) {
    (void)arg;
    (void)AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
                                (AEEventHandlerUPP)bg_open_documents_handler, NULL, false);
    return NULL;
}

int main(int argc, const char **argv) {
    (void)argc;
    (void)argv;
    g_main_thread = pthread_self();
    const char *mode = getenv("OPEN_FILES_TEST_MODE");
    if (mode && strcmp(mode, "nohandler") == 0) {
        test_log([NSString stringWithFormat:@"LAUNCH pid=%d mode=nohandler\n", getpid()]);
        for (;;)
            sleep(60);
    }
    if (mode && strcmp(mode, "bg") == 0) {
        test_log([NSString stringWithFormat:@"LAUNCH pid=%d mode=bg\n", getpid()]);
        pthread_t installer;
        if (pthread_create(&installer, NULL, bg_install_handler, NULL) != 0)
            return 2;
        CFRunLoopRun();
        return 0;
    }
    @autoreleasepool {
        [NSApplication sharedApplication];
        OpenFilesDelegate *delegate = [OpenFilesDelegate new];
        [NSApp setDelegate:delegate];
        [NSApp run];
    }
    return 0;
}
