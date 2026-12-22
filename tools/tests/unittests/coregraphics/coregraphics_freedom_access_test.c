/* SPDX-License-Identifier: MPL-2.0
 * coregraphics_freedom_access_test.c
 * EdenOS FREEDOM unit test: verifies TCC-free event & screen capture access
 * plus CGS cursor/window-server SPIs and CGWindowListCreateImage bitmap capture.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;

typedef CGImageRef (*cg_wl_create_image_fn)(CGRect, CGWindowListOption, CGWindowID,
                                            CGWindowImageOption);
typedef CGImageRef (*cg_wl_create_image_arr_fn)(CGRect, CFArrayRef, CGWindowImageOption);
typedef CGError (*cgs_create_cursor_img_fn)(CGSConnectionID, const char *, CGImageRef *);
typedef CGError (*cgs_set_deny_ws_fn)(bool);
typedef CGError (*cgs_set_win_xform_fn)(CGSConnectionID, CGSWindowID, CGAffineTransform);
typedef CGError (*cgs_shutdown_ws_fn)(void);

static int g_checks = 0;
static int g_fails = 0;

static void check_i64(const char *key, int64_t val, int64_t expected) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, (long long)val);
    if (val != expected) {
        fprintf(stderr, "FAIL %s: got=%lld expected=%lld\n", key, (long long)val,
                (long long)expected);
        g_fails++;
    }
}

int main(void) {
    /* EdenOS FREEDOM: no TCC lockdown against the owner */
    check_i64("freedom_preflight_listen_event", CGPreflightListenEventAccess() ? 1 : 0, 1);
    check_i64("freedom_preflight_screen_capture", CGPreflightScreenCaptureAccess() ? 1 : 0, 1);
    check_i64("freedom_request_screen_capture", CGRequestScreenCaptureAccess() ? 1 : 0, 1);

    /* CGSCreateRegisteredCursorImage: invalid args -> kCGErrorIllegalArgument, valid -> image */
    cgs_create_cursor_img_fn fn_cursor =
        (cgs_create_cursor_img_fn)dlsym(RTLD_DEFAULT, "CGSCreateRegisteredCursorImage");
    check_i64("cgs_cursor_sym", fn_cursor != NULL ? 1 : 0, 1);
    if (fn_cursor != NULL) {
        CGImageRef img = NULL;
        check_i64("cgs_cursor_null_name", (int64_t)fn_cursor(0, NULL, &img),
                  (int64_t)kCGErrorIllegalArgument);
        check_i64("cgs_cursor_null_out",
                  (int64_t)fn_cursor(0, "com.apple.coregraphics.Arrow", NULL),
                  (int64_t)kCGErrorIllegalArgument);
        CGError err = fn_cursor(0, "com.apple.coregraphics.Arrow", &img);
        check_i64("cgs_cursor_ok_err", (int64_t)err, (int64_t)kCGErrorSuccess);
        check_i64("cgs_cursor_ok_img", img != NULL ? 1 : 0, 1);
        if (img != NULL) {
            check_i64("cgs_cursor_ok_w", (int64_t)CGImageGetWidth(img), 16);
            check_i64("cgs_cursor_ok_h", (int64_t)CGImageGetHeight(img), 16);
            CGImageRelease(img);
        }
    }

    /* Window server CGS SPIs: NULL-safe, returning kCGErrorSuccess */
    cgs_set_deny_ws_fn fn_deny =
        (cgs_set_deny_ws_fn)dlsym(RTLD_DEFAULT, "CGSSetDenyWindowServerConnections");
    cgs_set_win_xform_fn fn_xform =
        (cgs_set_win_xform_fn)dlsym(RTLD_DEFAULT, "CGSSetWindowTransform");
    cgs_shutdown_ws_fn fn_shut =
        (cgs_shutdown_ws_fn)dlsym(RTLD_DEFAULT, "CGSShutdownServerConnections");
    check_i64("cgs_deny_ws_rc", fn_deny ? (int64_t)fn_deny(false) : -1, (int64_t)kCGErrorSuccess);
    check_i64("cgs_win_xform_rc",
              fn_xform ? (int64_t)fn_xform(0, 1, CGAffineTransformIdentity) : -1,
              (int64_t)kCGErrorSuccess);
    check_i64("cgs_shutdown_ws_rc", fn_shut ? (int64_t)fn_shut() : -1, (int64_t)kCGErrorSuccess);

    /* CGWindowListCreateImage / FromArray return valid RGBA8 bitmap surface */
    cg_wl_create_image_fn fn_img =
        (cg_wl_create_image_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    cg_wl_create_image_arr_fn fn_arr =
        (cg_wl_create_image_arr_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImageFromArray");
    if (fn_img != NULL) {
        CGImageRef cap = fn_img(CGRectMake(0, 0, 24, 18), kCGWindowListOptionOnScreenOnly,
                                kCGNullWindowID, kCGWindowImageShouldBeOpaque);
        check_i64("wl_cap_nonnull", cap != NULL ? 1 : 0, 1);
        if (cap != NULL) {
            check_i64("wl_cap_w", (int64_t)CGImageGetWidth(cap), 24);
            check_i64("wl_cap_h", (int64_t)CGImageGetHeight(cap), 18);
            CGImageRelease(cap);
        }
    }
    if (fn_arr != NULL) {
        int32_t wid = 1;
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt32Type, &wid);
        const void *vals[1] = {n};
        CFArrayRef arr = CFArrayCreate(NULL, vals, 1, &kCFTypeArrayCallBacks);
        CGImageRef cap = fn_arr(CGRectMake(0, 0, 20, 12), arr, kCGWindowImageDefault);
        check_i64("wl_arr_cap_nonnull", cap != NULL ? 1 : 0, 1);
        if (cap != NULL) {
            check_i64("wl_arr_cap_w", (int64_t)CGImageGetWidth(cap), 20);
            check_i64("wl_arr_cap_h", (int64_t)CGImageGetHeight(cap), 12);
            CGImageRelease(cap);
        }
        CFRelease(arr);
        CFRelease(n);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-COREGRAPHICS-FREEDOM-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
