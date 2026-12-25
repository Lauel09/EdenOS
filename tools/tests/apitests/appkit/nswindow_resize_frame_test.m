/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * nswindow_resize_frame_test.m
 * Host-vs-EdenOS AppKit differential test for P1-LIVE-83:
 *   Verifies that resizing an NSWindow preserves the fixed edge and never
 *   jumps the window origin to (0, top) across programmatic resizes.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>

typedef int sls_conn_t;
typedef uint32_t sls_win_t;
typedef sls_conn_t (*fn_sls_main_conn)(void);
typedef int (*fn_sls_get_bounds)(sls_conn_t cid, sls_win_t wid, CGRect *outBounds);

static int gPass = 0;
static int gFail = 0;

static void check_cond(const char *name, int cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (cond) {
        gPass++;
    } else {
        fprintf(stderr, "FAIL: %s\n", name);
        gFail++;
    }
}

static int query_sls_bounds(NSWindow *win, CGRect *outBounds) {
    static int resolved = 0;
    static fn_sls_main_conn pMainConn = NULL;
    static fn_sls_get_bounds pGetBounds = NULL;
    if (!resolved) {
        resolved = 1;
        void *h =
            dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
        if (h != NULL) {
            pMainConn = (fn_sls_main_conn)dlsym(h, "SLSMainConnectionID");
            pGetBounds = (fn_sls_get_bounds)dlsym(h, "SLSGetWindowBounds");
        }
    }
    if (pMainConn == NULL || pGetBounds == NULL) {
        return 0;
    }
    sls_conn_t cid = pMainConn();
    sls_win_t wid = (sls_win_t)[win windowNumber];
    if (cid == 0 || wid == 0) {
        return 0;
    }
    CGRect b = CGRectZero;
    if (pGetBounds(cid, wid, &b) != 0) {
        return 0;
    }
    if (!isfinite(b.origin.x) || !isfinite(b.origin.y) || b.size.width <= 0.0 ||
        b.size.height <= 0.0) {
        return 0;
    }
    *outBounds = b;
    return 1;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSRect initContent = NSMakeRect(220.0, 220.0, 360.0, 260.0);
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:initContent
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setReleasedWhenClosed:NO];
        [win setMinSize:NSMakeSize(280.0, 200.0)];

        NSRect f0 = [win frame];
        CGFloat fixedLeft = NSMinX(f0);
        CGFloat fixedTop = NSMaxY(f0);

        check_cond("initial_frame_positioned", fixedLeft >= 200.0 && f0.size.width >= 360.0);

        /* 1. Bottom-right resize: top-left corner stays fixed across 20 steps */
        int brOk = 1;
        int slsNoJump = 1;
        for (int i = 1; i <= 20; i++) {
            CGFloat nw = 360.0 + (CGFloat)(i * 8);
            CGFloat nh = 260.0 + (CGFloat)(i * 6);
            NSRect target = NSMakeRect(fixedLeft, fixedTop - nh, nw, nh);
            [win setFrame:target display:YES];
            NSRect got = [win frame];
            if (fabs(NSMinX(got) - fixedLeft) > 1.0 || fabs(NSMaxY(got) - fixedTop) > 1.0 ||
                fabs(NSWidth(got) - nw) > 1.0 || fabs(NSHeight(got) - nh) > 1.0) {
                brOk = 0;
            }
            CGRect slsB = CGRectZero;
            if (query_sls_bounds(win, &slsB)) {
                if (slsB.origin.x < 10.0) {
                    slsNoJump = 0;
                }
            }
        }
        check_cond("resize_br_fixed_topleft", brOk);
        check_cond("resize_br_no_origin_zero_jump", slsNoJump);

        /* 2. Shrink down to and below minSize: fixed left edge must hold */
        int minOk = 1;
        for (int i = 0; i < 10; i++) {
            CGFloat nw = 340.0 - (CGFloat)(i * 15);
            CGFloat nh = 260.0 - (CGFloat)(i * 12);
            NSRect target = NSMakeRect(fixedLeft, fixedTop - nh, nw, nh);
            [win setFrame:target display:YES];
            NSRect got = [win frame];
            if (fabs(NSMinX(got) - fixedLeft) > 1.0) {
                minOk = 0;
            }
            CGRect slsB = CGRectZero;
            if (query_sls_bounds(win, &slsB)) {
                if (slsB.origin.x < 10.0) {
                    minOk = 0;
                }
            }
        }
        check_cond("resize_minsize_clamp_fixed_left", minOk);

        /* 3. Top-left resize: bottom-right corner stays fixed */
        NSRect base = NSMakeRect(220.0, 200.0, 420.0, 300.0);
        [win setFrame:base display:YES];
        NSRect b0 = [win frame];
        CGFloat fixedRight = NSMaxX(b0);
        CGFloat fixedBottom = NSMinY(b0);
        int tlOk = 1;
        for (int i = 1; i <= 10; i++) {
            CGFloat dw = (CGFloat)(i * 10);
            CGFloat dh = (CGFloat)(i * 8);
            NSRect target =
                NSMakeRect(b0.origin.x + dw, fixedBottom, b0.size.width - dw, b0.size.height + dh);
            [win setFrame:target display:YES];
            NSRect got = [win frame];
            if (fabs(NSMaxX(got) - fixedRight) > 1.0 || fabs(NSMinY(got) - fixedBottom) > 1.0) {
                tlOk = 0;
            }
        }
        check_cond("resize_tl_fixed_bottomright", tlOk);

        /* 4. setContentSize: preserves origin.x */
        [win setFrame:NSMakeRect(240.0, 210.0, 380.0, 280.0) display:YES];
        NSRect preCS = [win frame];
        [win setContentSize:NSMakeSize(460.0, 310.0)];
        NSRect postCS = [win frame];
        check_cond("set_content_size_preserves_left",
                   fabs(NSMinX(postCS) - NSMinX(preCS)) <= 1.0 && NSWidth(postCS) >= 459.0);

        [win close];
        printf("SUMMARY: PASS=%d FAIL=%d\n", gPass, gFail);
    }
    return gFail == 0 ? 0 : 1;
}
