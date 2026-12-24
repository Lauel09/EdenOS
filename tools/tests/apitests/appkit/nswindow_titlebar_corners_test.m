// SPDX-License-Identifier: MPL-2.0
// nswindow_titlebar_corners_test.m
// Found by ticket APP-SUBLIME-TEXT-12.
// Stock-SDK AppKit probe for APPKIT-TITLEBAR-CORNERS:
//   Creates ONE plain titled, non-borderless NSWindow (400x300, standard titlebar)
//   at a known screen position, pumps the runloop, emits CHECK lines, and holds
//   briefly so the tier1 gate can capture a framebuffer screenshot of its corners.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface CornersProbeWindow : NSWindow
@end

@implementation CornersProbeWindow
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    if (screen == nil || NSIsEmptyRect([screen frame])) {
        return frameRect;
    }
    return [super constrainFrameRect:frameRect toScreen:screen];
}
@end

static volatile sig_atomic_t g_stop = 0;

static void handle_stop_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    if (detail != NULL && detail[0] != '\0') {
        printf("CHECK %s %s (%s)\n", name, ok ? "PASS" : "FAIL", detail);
    } else {
        printf("CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    }
    fflush(stdout);
}

int main(int argc, const char *argv[]) {
    double hold_s = 0.25;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            hold_s = strtod(argv[++i], NULL);
            if (hold_s < 0.0) {
                hold_s = 0.0;
            }
            if (hold_s > 60.0) {
                hold_s = 60.0;
            }
        }
    }

    signal(SIGTERM, handle_stop_signal);
    signal(SIGINT, handle_stop_signal);

    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];

        const NSRect reqFrame = NSMakeRect(200.0, 260.0, 400.0, 300.0);
        const NSWindowStyleMask reqMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                          NSWindowStyleMaskMiniaturizable |
                                          NSWindowStyleMaskResizable;

        NSRect contentRect = [NSWindow contentRectForFrameRect:reqFrame styleMask:reqMask];
        NSWindow *win = [[CornersProbeWindow alloc] initWithContentRect:contentRect
                                                              styleMask:reqMask
                                                                backing:NSBackingStoreBuffered
                                                                  defer:NO];
        if (win != nil) {
            [win setTitle:@"APPKIT-TITLEBAR-CORNERS Corners Probe"];
            [win setReleasedWhenClosed:NO];
            [win setBackgroundColor:[NSColor colorWithSRGBRed:0.94 green:0.94 blue:0.94 alpha:1.0]];
            [win setFrame:reqFrame display:YES];
            [win makeKeyAndOrderFront:nil];
            [app activateIgnoringOtherApps:YES];
            [win display];
        }

        // Pump runloop briefly so initial layout and backing store commit.
        NSDate *settleEnd = [NSDate dateWithTimeIntervalSinceNow:0.25];
        while (!g_stop && [settleEnd timeIntervalSinceNow] > 0.0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }

        int created_ok = (win != nil);
        emit_check("window_created", created_ok, created_ok ? "NSWindow!=nil" : "NSWindow==nil");

        NSWindowStyleMask gotMask = created_ok ? [win styleMask] : 0;
        int titled_ok = created_ok && ((gotMask & NSWindowStyleMaskTitled) != 0) &&
                        ((gotMask & NSWindowStyleMaskBorderless) == 0);
        char mask_detail[64];
        snprintf(mask_detail, sizeof(mask_detail), "styleMask=0x%lx", (unsigned long)gotMask);
        emit_check("window_titled_not_borderless", titled_ok, mask_detail);

        NSRect gotFrame = created_ok ? [win frame] : NSZeroRect;
        int frame_ok = created_ok && (fabs(gotFrame.size.width - reqFrame.size.width) <= 2.0) &&
                       (fabs(gotFrame.size.height - reqFrame.size.height) <= 2.0) &&
                       (fabs(gotFrame.origin.x - reqFrame.origin.x) <= 2.0) &&
                       (fabs(gotFrame.origin.y - reqFrame.origin.y) <= 2.0);
        char frame_detail[128];
        snprintf(frame_detail, sizeof(frame_detail),
                 "got=%.0f,%.0f,%.0fx%.0f req=%.0f,%.0f,%.0fx%.0f", gotFrame.origin.x,
                 gotFrame.origin.y, gotFrame.size.width, gotFrame.size.height, reqFrame.origin.x,
                 reqFrame.origin.y, reqFrame.size.width, reqFrame.size.height);
        emit_check("frame_matches_request", frame_ok, frame_detail);

        NSScreen *scr = [win screen];
        if (scr == nil) {
            scr = [NSScreen mainScreen];
        }
        NSRect scrFrame = (scr != nil) ? [scr frame] : NSMakeRect(0.0, 0.0, 1280.0, 800.0);
        printf("PROBE_FRAME x=%.0f y=%.0f w=%.0f h=%.0f screen_w=%.0f screen_h=%.0f\n",
               gotFrame.origin.x, gotFrame.origin.y, gotFrame.size.width, gotFrame.size.height,
               scrFrame.size.width, scrFrame.size.height);
        printf("PROBE_READY\n");
        fflush(stdout);

        if (hold_s > 0.25) {
            NSDate *holdEnd = [NSDate dateWithTimeIntervalSinceNow:(hold_s - 0.25)];
            while (!g_stop && [holdEnd timeIntervalSinceNow] > 0.0) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.10]];
            }
        }

        if (win != nil) {
            [win orderOut:nil];
            [win close];
        }
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-TITLEBAR-CORNERS-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
