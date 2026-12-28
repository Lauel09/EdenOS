// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// issue407_sigterm_busy_test.m -- EdenOS regression test for #407:
// SIGTERM sent while the main thread is busy must ask applicationShouldTerminate:
// once, and a later SIGTERM after NSTerminateCancel must ask once more.

#import <AppKit/NSApplication.h>
#import <Foundation/Foundation.h>

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int gCalls = 0;
static int gCallsAfterFirst = -1;
static int gScheduled = 0;

@interface Issue407Delegate : NSObject <NSApplicationDelegate>
@end

@implementation Issue407Delegate

- (void)snapshotFirst {
    gCallsAfterFirst = gCalls;
}

- (void)finish {
    int fails = 0;
    printf("CHECK calls_after_first_sigterm: %d\n", gCallsAfterFirst);
    printf("CHECK calls_after_second_sigterm: %d\n", gCalls);
    if (gCallsAfterFirst != 1 || gCalls != 2)
        fails++;
    printf("CHECK issue407_fails: %d\n", fails);
    fflush(stdout);
    [NSApp stop:nil];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    (void)sender;
    gCalls++;
    printf("EVENT shouldTerminate %d\n", gCalls);
    fflush(stdout);
    if (!gScheduled) {
        gScheduled = 1;
        [self performSelector:@selector(snapshotFirst) withObject:nil afterDelay:0.5];
        [self performSelector:@selector(finish) withObject:nil afterDelay:2.8];
    }
    return NSTerminateCancel;
}

@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        Issue407Delegate *delegate = [[Issue407Delegate alloc] init];
        [app setDelegate:delegate];

        pid_t child = fork();
        if (child == 0) {
            usleep(200000);
            kill(getppid(), SIGTERM);
            usleep(2000000);
            kill(getppid(), SIGTERM);
            _exit(0);
        }

        printf("READY pid=%d\n", (int)getpid());
        fflush(stdout);
        usleep(600000);
        [app run];
    }
    return gCallsAfterFirst == 1 && gCalls == 2 ? 0 : 1;
}
