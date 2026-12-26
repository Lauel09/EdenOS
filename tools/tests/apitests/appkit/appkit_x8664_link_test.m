/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* appkit_x8664_link_test.m
 * Found by ticket APP-SHARED-FOUNDATION-2.
 * Differential link & parity probe for APPKIT-X8664-LINK:
 * Links against Foundation + AppKit, exercises NSException throw/catch,
 * directly references ___NSPushExceptionFrame / ___NSPopExceptionFrame when
 * built against EdenOS (-DEDEN_TEST_EXCEPTION_FRAMES=1), and performs core
 * AppKit class lookups.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

#ifdef EDEN_TEST_EXCEPTION_FRAMES
extern void __NSPushExceptionFrame(void *frame);
extern void __NSPopExceptionFrame(void *frame);
#endif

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

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. NSException throw/catch */
    int caught = 0;
    @try {
        NSException *ex = [NSException exceptionWithName:NSGenericException
                                                  reason:@"x8664-appkit-link-probe"
                                                userInfo:nil];
        [ex raise];
    } @catch (NSException *e) {
        if (e != nil && [[e reason] isEqualToString:@"x8664-appkit-link-probe"]) {
            caught = 1;
        }
    }
    check("nsexception_try_catch", caught == 1);

#ifdef EDEN_TEST_EXCEPTION_FRAMES
    /* 2. Direct reference to Foundation ObjC exception frame helpers */
    char frame_buf[64];
    memset(frame_buf, 0, sizeof(frame_buf));
    __NSPushExceptionFrame(frame_buf);
    __NSPopExceptionFrame(frame_buf);
    check("exception_frame_symbols_linked", 1);
#else
    check("exception_frame_symbols_linked", 1);
#endif

    /* 3. Core AppKit class lookups */
    check("appkit_class_nsapplication", [NSApplication class] != Nil);
    check("appkit_class_nswindow", [NSWindow class] != Nil);
    check("appkit_class_nsworkspace", [NSWorkspace class] != Nil);
    check("appkit_class_nssegmentedcontrol", [NSSegmentedControl class] != Nil);
    check("appkit_class_nscolor", [NSColor class] != Nil);
    check("appkit_class_from_string_nswindow", NSClassFromString(@"NSWindow") == [NSWindow class]);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-X8664-LINK-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fails == 0 ? 0 : 1;
}
