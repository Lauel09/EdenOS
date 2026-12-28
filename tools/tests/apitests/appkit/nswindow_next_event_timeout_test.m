// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// nswindow_next_event_timeout_test.m -- -[NSWindow nextEventMatchingMask:
// untilDate:inMode:dequeue:] must return nil once its deadline passes.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

static int gFails = 0;
static sigjmp_buf gJump;

static double monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

static void on_alarm(int sig) {
    (void)sig;
    siglongjmp(gJump, 1);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [[NSApplication sharedApplication]
            setActivationPolicy:NSApplicationActivationPolicyAccessory];

        NSWindow *window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(80, 80, 240, 160)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];

        struct sigaction action;
        struct sigaction old_action;
        memset(&action, 0, sizeof(action));
        action.sa_handler = on_alarm;
        sigemptyset(&action.sa_mask);
        sigaction(SIGALRM, &action, &old_action);

        struct itimerval timer;
        memset(&timer, 0, sizeof(timer));
        timer.it_value.tv_sec = 2;
        timer.it_value.tv_usec = 0;

        volatile int timed_out = 0;
        NSEvent *event = nil;
        double elapsed = 0.0;
        double start = monotonic_seconds();
        setitimer(ITIMER_REAL, &timer, NULL);
        if (sigsetjmp(gJump, 1) == 0) {
            event = [window nextEventMatchingMask:NSEventMaskLeftMouseDown
                                        untilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES];
            elapsed = monotonic_seconds() - start;
        } else {
            timed_out = 1;
            elapsed = monotonic_seconds() - start;
        }
        memset(&timer, 0, sizeof(timer));
        setitimer(ITIMER_REAL, &timer, NULL);
        sigaction(SIGALRM, &old_action, NULL);

        check_cond("returned_before_watchdog", !timed_out);
        check_cond("timeout_returns_nil", event == nil);
        check_cond("timeout_respects_deadline", elapsed >= 0.05 && elapsed <= 1.5);
    }
    printf("FAILS=%d\n", gFails);
    printf("APPKIT-NSWINDOW-NEXT-EVENT-TIMEOUT-PROBE-DONE\n");
    return gFails == 0 ? 0 : 1;
}
