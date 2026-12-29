/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * pointer-reader -- reads the pointer through every API for issue #358 and
 * benchmarks the server read path.
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef int (*sls_main_fn)(void);
typedef int (*sls_get_fn)(int, CGPoint *);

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

static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc == 3 && strcmp(argv[1], "bench") == 0) {
            int n = atoi(argv[2]);
            if (n <= 0)
                n = 1000;
            sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
            sls_get_fn getfn = (sls_get_fn)sls_symbol("SLSGetCurrentCursorLocation");
            if (mainfn == NULL || getfn == NULL)
                return 1;
            int cid = mainfn();
            volatile double sink = 0.0;
            double t0 = now_ns();
            for (int i = 0; i < n; i++) {
                CGPoint p = {0, 0};
                if (getfn(cid, &p) == 0)
                    sink += p.x + p.y;
            }
            double t1 = now_ns();
            for (int i = 0; i < n; i++) {
                CGEventRef ev = CGEventCreate(NULL);
                if (ev != NULL) {
                    CGPoint p = CGEventGetLocation(ev);
                    sink += p.x + p.y;
                    CFRelease(ev);
                }
            }
            double t2 = now_ns();
            printf("BENCH_SLS_NS=%.1f\n", (t1 - t0) / (double)n);
            printf("BENCH_CGEVENT_NS=%.1f\n", (t2 - t1) / (double)n);
            (void)sink;
            return 0;
        }

        NSScreen *screen = [NSScreen mainScreen];
        NSRect frame = (screen != nil) ? [screen frame] : NSMakeRect(0, 0, 1280, 800);
        double scale = (screen != nil) ? (double)[screen backingScaleFactor] : 1.0;
        printf("DISPLAY w=%.3f h=%.3f scale=%.3f\n", frame.size.width, frame.size.height, scale);

        sls_main_fn mainfn = (sls_main_fn)sls_symbol("SLSMainConnectionID");
        sls_get_fn getfn = (sls_get_fn)sls_symbol("SLSGetCurrentCursorLocation");
        CGPoint sls = {-1, -1};
        int slsrc = -999;
        if (mainfn != NULL && getfn != NULL)
            slsrc = getfn(mainfn(), &sls);
        printf("SLS rc=%d x=%.3f y=%.3f\n", slsrc, sls.x, sls.y);

        CGEventRef ev = CGEventCreate(NULL);
        CGPoint cg = (ev != NULL) ? CGEventGetLocation(ev) : CGPointZero;
        if (ev != NULL)
            CFRelease(ev);
        printf("CGEVENT x=%.3f y=%.3f\n", cg.x, cg.y);

        NSPoint ns = [NSEvent mouseLocation];
        printf("NSEVENT x=%.3f y=%.3f\n", ns.x, ns.y);

        int32_t dx = 0, dy = 0;
        CGGetLastMouseDelta(&dx, &dy);
        printf("LASTDELTA x=%d y=%d\n", dx, dy);
    }
    return 0;
}
