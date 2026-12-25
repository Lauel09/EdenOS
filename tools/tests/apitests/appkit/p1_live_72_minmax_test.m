/* SPDX-License-Identifier: MPL-2.0
 * p1_live_72_minmax_test.m -- macOS-clean AppKit + WindowServer oracle test for
 * P1-LIVE-72 (plumbing NSWindow minSize/maxSize/contentMinSize/contentMaxSize
 * to SkyLightServer and enforcing them there) + P1-LIVE-61 / P2-LIVE-41 parity.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int near_d(double a, double b) {
    return fabs(a - b) <= 1.5;
}

/* EdenOS SkyLight dynamic hooks (NULL on host macOS). */
typedef uint32_t (*sls_main_conn_fn)(void);
typedef int (*sls_get_bounds_fn)(uint32_t cid, uint32_t wid, CGRect *bounds);
typedef int (*sls_wm_action_fn)(uint32_t cid, uint32_t wid, uint32_t action, int32_t arg1,
                                int32_t arg2, const char *text);

/* CA_WM_ACT_RESIZE == 6 in CoreServices/SkyLightServer/CARenderProto.h */
#define EDEN_WM_ACT_RESIZE 6u

static int get_eden_sl_bounds(NSWindow *win, sls_main_conn_fn mainConn, sls_get_bounds_fn getBounds,
                              CGRect *outBounds) {
    NSInteger wnum = [win windowNumber];
    if (wnum <= 0 || mainConn == NULL || getBounds == NULL)
        return 0;
    uint32_t cid = mainConn();
    if (cid == 0)
        return 0;
    return getBounds(cid, (uint32_t)wnum, outBounds) == 0;
}

static void sync_eden_window(NSWindow *win) {
    SEL syncSel = NSSelectorFromString(@"_syncFrameFromSkyLight");
    if ([win respondsToSelector:syncSel]) {
        typedef BOOL (*sync_fn)(id, SEL);
        sync_fn fn = (sync_fn)[win methodForSelector:syncSel];
        (void)fn(win, syncSel);
    }
}

@interface P1MinMaxWindow : NSWindow
@end

@implementation P1MinMaxWindow
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    (void)screen;
    return frameRect;
}
@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];

        void *slHandle =
            dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
        sls_main_conn_fn slsMainConn =
            (sls_main_conn_fn)dlsym(slHandle ? slHandle : RTLD_DEFAULT, "SLSMainConnectionID");
        sls_get_bounds_fn slsGetBounds =
            (sls_get_bounds_fn)dlsym(slHandle ? slHandle : RTLD_DEFAULT, "SLSGetWindowBounds");
        sls_wm_action_fn slsWMAction =
            (sls_wm_action_fn)dlsym(slHandle ? slHandle : RTLD_DEFAULT, "SLSWindowPerformWMAction");
        int isEdenWS = (slsMainConn != NULL && slsGetBounds != NULL && slsWMAction != NULL);

        NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                           NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;

        /* 1. Frame minSize / maxSize matching System Settings (780x540 min). */
        NSWindow *win = [[P1MinMaxWindow alloc] initWithContentRect:NSMakeRect(120, 100, 860, 600)
                                                          styleMask:style
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO];
        [win setReleasedWhenClosed:NO];
        [win setMinSize:NSMakeSize(780, 540)];
        [win setMaxSize:NSMakeSize(1100, 760)];
        [win orderFront:nil];

        NSSize gotMin = [win minSize];
        NSSize gotMax = [win maxSize];
        check_cond("min_size_getter", near_d(gotMin.width, 780.0) && near_d(gotMin.height, 540.0));
        check_cond("max_size_getter", near_d(gotMax.width, 1100.0) && near_d(gotMax.height, 760.0));

        /* 2. Ask the window server to resize below minSize (623x515) and above maxSize (1180x820).
         *    On EdenOS, SkyLightServer must enforce the app's limits and keep server == app frame.
         *    On host macOS, WindowServer enforces min/max natively; verify getters and frame API. */
        int serverClampMinOk = 1;
        int appServerMatchMinOk = 1;
        int serverClampMaxOk = 1;
        int appServerMatchMaxOk = 1;

        if (isEdenWS) {
            uint32_t cid = slsMainConn();
            uint32_t wid = (uint32_t)[win windowNumber];
            double scale = (double)[win backingScaleFactor];
            if (scale < 1.0)
                scale = 1.0;

            int32_t smallW = (int32_t)lround(623.0 * scale);
            int32_t smallH = (int32_t)lround(515.0 * scale);
            (void)slsWMAction(cid, wid, EDEN_WM_ACT_RESIZE, smallW, smallH, NULL);
            sync_eden_window(win);

            CGRect slMin = CGRectZero;
            int gotBMin = get_eden_sl_bounds(win, slsMainConn, slsGetBounds, &slMin);
            NSRect appMin = [win frame];
            double slMinW = slMin.size.width / scale;
            double slMinH = slMin.size.height / scale;
            serverClampMinOk = gotBMin && slMinW >= 780.0 - 1.5 && slMinH >= 540.0 - 1.5;
            appServerMatchMinOk =
                gotBMin && near_d(slMinW, appMin.size.width) && near_d(slMinH, appMin.size.height);

            int32_t bigW = (int32_t)lround(1180.0 * scale);
            int32_t bigH = (int32_t)lround(820.0 * scale);
            (void)slsWMAction(cid, wid, EDEN_WM_ACT_RESIZE, bigW, bigH, NULL);
            sync_eden_window(win);

            CGRect slMax = CGRectZero;
            int gotBMax = get_eden_sl_bounds(win, slsMainConn, slsGetBounds, &slMax);
            NSRect appMax = [win frame];
            double slMaxW = slMax.size.width / scale;
            double slMaxH = slMax.size.height / scale;
            serverClampMaxOk = gotBMax && slMaxW <= 1100.0 + 1.5 && slMaxH <= 760.0 + 1.5;
            appServerMatchMaxOk =
                gotBMax && near_d(slMaxW, appMax.size.width) && near_d(slMaxH, appMax.size.height);
        }

        check_cond("server_clamps_below_min", serverClampMinOk);
        check_cond("app_server_frame_match_min", appServerMatchMinOk);
        check_cond("server_clamps_above_max", serverClampMaxOk);
        check_cond("app_server_frame_match_max", appServerMatchMaxOk);

        /* 3. Valid in-range resize works cleanly. */
        [win setFrame:NSMakeRect(140, 120, 860, 600) display:NO];
        NSRect inRange = [win frame];
        check_cond("in_range_size",
                   near_d(inRange.size.width, 860.0) && near_d(inRange.size.height, 600.0));

        /* 4. contentMinSize / contentMaxSize getters and server enforcement. */
        NSWindow *w2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(160, 140, 520, 380)
                                                   styleMask:style
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
        [w2 setReleasedWhenClosed:NO];
        [w2 setContentMinSize:NSMakeSize(400, 300)];
        [w2 setContentMaxSize:NSMakeSize(700, 500)];
        [w2 orderFront:nil];

        NSSize gotCMin = [w2 contentMinSize];
        NSSize gotCMax = [w2 contentMaxSize];
        check_cond("content_min_getter",
                   near_d(gotCMin.width, 400.0) && near_d(gotCMin.height, 300.0));
        check_cond("content_max_getter",
                   near_d(gotCMax.width, 700.0) && near_d(gotCMax.height, 500.0));

        int contentServerClampOk = 1;
        if (isEdenWS) {
            uint32_t cid = slsMainConn();
            uint32_t wid2 = (uint32_t)[w2 windowNumber];
            double scale2 = (double)[w2 backingScaleFactor];
            if (scale2 < 1.0)
                scale2 = 1.0;
            NSRect expectedMinFrame = [w2 frameRectForContentRect:NSMakeRect(0, 0, 400, 300)];
            (void)slsWMAction(cid, wid2, EDEN_WM_ACT_RESIZE, (int32_t)lround(220.0 * scale2),
                              (int32_t)lround(180.0 * scale2), NULL);
            sync_eden_window(w2);
            CGRect slCMin = CGRectZero;
            int gotC = get_eden_sl_bounds(w2, slsMainConn, slsGetBounds, &slCMin);
            double cw = slCMin.size.width / scale2;
            double ch = slCMin.size.height / scale2;
            contentServerClampOk = gotC && cw >= expectedMinFrame.size.width - 1.5 &&
                                   ch >= expectedMinFrame.size.height - 1.5 &&
                                   near_d(cw, [w2 frame].size.width) &&
                                   near_d(ch, [w2 frame].size.height);
        }
        check_cond("server_clamps_content_min", contentServerClampOk);

        /* 5. P2-LIVE-41: zoom and un-zoom restore pre-zoom position and size. */
        int zoomMinOk = 1;
        int unzoomOriginOk = 1;
        int unzoomSizeOk = 1;
        if ([[NSScreen screens] count] > 0) {
            [win setMaxSize:NSMakeSize(FLT_MAX, FLT_MAX)];
            [win setFrame:NSMakeRect(140, 120, 860, 600) display:YES];
            NSRect preZoom = [win frame];
            [win zoom:nil];
            NSRect zoomed = [win frame];
            zoomMinOk = zoomed.size.width >= 780.0 - 1.5 && zoomed.size.height >= 540.0 - 1.5;
            [win zoom:nil];
            NSRect postZoom = [win frame];
            unzoomOriginOk = near_d(postZoom.origin.x, preZoom.origin.x) &&
                             near_d(postZoom.origin.y, preZoom.origin.y);
            unzoomSizeOk = near_d(postZoom.size.width, preZoom.size.width) &&
                           near_d(postZoom.size.height, preZoom.size.height);
        }
        check_cond("zoom_obeys_min", zoomMinOk);
        check_cond("unzoom_restores_origin", unzoomOriginOk);
        check_cond("unzoom_restores_size", unzoomSizeOk);

        [w2 close];
        [w2 release];
        [win close];
        [win release];

        printf("SUMMARY: FAILS=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
