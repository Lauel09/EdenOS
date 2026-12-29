/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * pointer-mover -- moves the pointer through each public entry point for the
 * issue #358 live gate.
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOKit/IOKitLib.h>
#import <IOKit/hidsystem/IOHIDLib.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*sls_main_fn)(void);
typedef int (*sls_warp_fn)(int, float, float);
typedef int (*sls_assoc_fn)(int, int);

static void *sls_symbol(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym == NULL) {
        static void *handle;
        if (handle == NULL)
            handle = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
                            RTLD_LAZY | RTLD_GLOBAL);
        if (handle != NULL)
            sym = dlsym(handle, name);
    }
    return sym;
}

static int open_hid_system(io_connect_t *out) {
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault,
                                                   IOServiceMatching(kIOHIDSystemClass));
    if (svc == 0)
        return KERN_FAILURE;
    io_connect_t conn = MACH_PORT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), kIOHIDParamConnectType, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS)
        return kr;
    *out = conn;
    return KERN_SUCCESS;
}

static double mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int run_assoc(const char *api, int connected) {
    if (strcmp(api, "cg") == 0) {
        CGError err = CGAssociateMouseAndMouseCursorPosition(connected);
        printf("RC=%d\n", (int)err);
        return err == kCGErrorSuccess ? 0 : 1;
    }
    if (strcmp(api, "sls") == 0) {
        sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
        sls_assoc_fn assocfn = (sls_assoc_fn)sls_symbol("SLSAssociateMouseAndMouseCursorPosition");
        if (mainfn == NULL || assocfn == NULL)
            return 2;
        int err = assocfn(mainfn(), connected);
        printf("RC=%d\n", err);
        return err == 0 ? 0 : 1;
    }
    return 2;
}

static int run_listen(int busy_ms, int collect_ms, const char *ready_path, const char *out_path) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSScreen *screen = [NSScreen mainScreen];
        NSRect frame = (screen != nil) ? [screen frame] : NSMakeRect(0, 0, 1280, 800);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:NSWindowStyleMaskBorderless
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        if (win == nil)
            return 1;
        [win setReleasedWhenClosed:NO];
        [win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        /* Pump briefly so the window is registered before the ready marker. */
        double warm_end = mono_ms() + 60.0;
        while (mono_ms() < warm_end) {
            NSEvent *e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                            untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
            (void)e;
        }
        FILE *out = fopen(out_path, "w");
        if (out == NULL)
            return 1;
        FILE *ready = fopen(ready_path, "w");
        if (ready == NULL) {
            fclose(out);
            return 1;
        }
        fprintf(ready, "READY\n");
        fclose(ready);

        double start = mono_ms();
        double busy_end = start + (double)busy_ms;
        while (mono_ms() < busy_end) {
            /* Busy main thread: the mouse stream must keep per-event deltas. */
        }
        double deadline = mono_ms() + (double)collect_ms;
        int count = 0;
        double sumx = 0.0, sumy = 0.0;
        double screen_h = (double)frame.size.height;
        while (mono_ms() < deadline) {
            NSEvent *e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                            untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
            if (e == nil)
                continue;
            NSEventType type = [e type];
            if (type != NSMouseMoved && type != NSLeftMouseDragged &&
                type != NSRightMouseDragged && type != NSOtherMouseDragged)
                continue;
            double dx = (double)[e deltaX];
            double dy = (double)[e deltaY];
            NSPoint loc = [e locationInWindow];
            NSRect wf = [win frame];
            double sx = (double)wf.origin.x + (double)loc.x;
            double sy = screen_h - ((double)wf.origin.y + (double)loc.y);
            fprintf(out, "EV %d %.3f %.3f %.3f %.3f\n", (int)type, dx, dy, sx, sy);
            fflush(out);
            count++;
            sumx += dx;
            sumy += dy;
        }
        fprintf(out, "SUMMARY count=%d sumx=%.3f sumy=%.3f\n", count, sumx, sumy);
        fclose(out);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: pointer-mover warp <sls|cg|display|iohid> x y\n"
                        "       pointer-mover assoc <cg|sls> 0|1\n"
                        "       pointer-mover hold-assoc <cg|sls> 0|1 readyfile\n"
                        "       pointer-mover listen busy_ms collect_ms readyfile outfile\n");
        return 2;
    }
    if (strcmp(argv[1], "warp") == 0 && argc == 5) {
        const char *api = argv[2];
        double x = atof(argv[3]);
        double y = atof(argv[4]);
        if (strcmp(api, "cg") == 0) {
            CGError err = CGWarpMouseCursorPosition(CGPointMake(x, y));
            printf("RC=%d\n", (int)err);
            return err == kCGErrorSuccess ? 0 : 1;
        }
        if (strcmp(api, "display") == 0) {
            CGError err = CGDisplayMoveCursorToPoint(CGMainDisplayID(), CGPointMake(x, y));
            printf("RC=%d\n", (int)err);
            return err == kCGErrorSuccess ? 0 : 1;
        }
        if (strcmp(api, "sls") == 0) {
            sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
            sls_warp_fn warpfn = (sls_warp_fn)sls_symbol("SLSWarpCursorPosition");
            if (mainfn == NULL || warpfn == NULL)
                return 2;
            int err = warpfn(mainfn(), (float)x, (float)y);
            printf("RC=%d\n", err);
            return err == 0 ? 0 : 1;
        }
        if (strcmp(api, "iohid") == 0) {
            io_connect_t conn = MACH_PORT_NULL;
            kern_return_t open_kr = open_hid_system(&conn);
            if (open_kr != KERN_SUCCESS)
                conn = MACH_PORT_NULL;
            kern_return_t kr = IOHIDSetMouseLocation(conn, (int)x, (int)y);
            if (conn != MACH_PORT_NULL)
                IOServiceClose(conn);
            printf("OPEN=0x%x RC=0x%x\n", open_kr, kr);
            return kr == KERN_SUCCESS ? 0 : 1;
        }
        return 2;
    }
    if (strcmp(argv[1], "assoc") == 0 && argc == 4)
        return run_assoc(argv[2], atoi(argv[3]) ? 1 : 0);
    if (strcmp(argv[1], "hold-assoc") == 0 && argc == 5) {
        int rc = run_assoc(argv[2], atoi(argv[3]) ? 1 : 0);
        if (rc == 0) {
            FILE *ready = fopen(argv[4], "w");
            if (ready != NULL) {
                fprintf(ready, "READY\n");
                fclose(ready);
            }
            for (;;)
                sleep(60);
        }
        return rc;
    }
    if (strcmp(argv[1], "listen") == 0 && argc == 6)
        return run_listen(atoi(argv[2]), atoi(argv[3]), argv[4], argv[5]);
    return 2;
}
