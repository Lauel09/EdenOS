/* SPDX-License-Identifier: MPL-2.0
 * coregraphics_app_compat_test.c
 * Host-vs-EdenOS differential parity test for APP-VLC-COREGRAPHICS.
 * Strictly macOS-clean: runs identically on host macOS and EdenOS arm64.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

extern void CGContextSetBaseCTM(CGContextRef c, CGAffineTransform ctm);
extern CGAffineTransform CGContextGetBaseCTM(CGContextRef c);

typedef CGImageRef (*cg_wl_create_image_fn)(CGRect, CGWindowListOption, CGWindowID,
                                            CGWindowImageOption);
typedef CGImageRef (*cg_wl_create_image_arr_fn)(CGRect, CFArrayRef, CGWindowImageOption);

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

static void check_dbl(const char *key, double val, double expected) {
    g_checks++;
    printf("CHECK %s: %.2f\n", key, val);
    if (fabs(val - expected) > 1e-3) {
        fprintf(stderr, "FAIL %s: got=%.4f expected=%.4f\n", key, val, expected);
        g_fails++;
    }
}

static void test_scroll_wheel_event2(void) {
    CGEventRef e1 = CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitLine, 1, 3, 99, 88);
    check_i64("scroll_line1_nonnull", e1 != NULL ? 1 : 0, 1);
    if (e1 != NULL) {
        check_i64("scroll_line1_type", (int64_t)CGEventGetType(e1), (int64_t)kCGEventScrollWheel);
        check_i64("scroll_line1_d1", CGEventGetIntegerValueField(e1, kCGScrollWheelEventDeltaAxis1),
                  3);
        check_i64("scroll_line1_d2", CGEventGetIntegerValueField(e1, kCGScrollWheelEventDeltaAxis2),
                  0);
        check_i64("scroll_line1_d3", CGEventGetIntegerValueField(e1, kCGScrollWheelEventDeltaAxis3),
                  0);
        check_i64("scroll_line1_cont",
                  CGEventGetIntegerValueField(e1, kCGScrollWheelEventIsContinuous), 0);
        check_dbl("scroll_line1_pt1",
                  CGEventGetDoubleValueField(e1, kCGScrollWheelEventPointDeltaAxis1), 30.0);
        CFRelease(e1);
    }

    CGEventRef e2 = CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitLine, 2, -4, 7, 55);
    check_i64("scroll_line2_nonnull", e2 != NULL ? 1 : 0, 1);
    if (e2 != NULL) {
        check_i64("scroll_line2_d1", CGEventGetIntegerValueField(e2, kCGScrollWheelEventDeltaAxis1),
                  -4);
        check_i64("scroll_line2_d2", CGEventGetIntegerValueField(e2, kCGScrollWheelEventDeltaAxis2),
                  7);
        check_i64("scroll_line2_d3", CGEventGetIntegerValueField(e2, kCGScrollWheelEventDeltaAxis3),
                  0);
        check_i64("scroll_line2_cont",
                  CGEventGetIntegerValueField(e2, kCGScrollWheelEventIsContinuous), 0);
        CFRelease(e2);
    }

    CGEventRef e3 = CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitPixel, 3, 25, -10, 5);
    check_i64("scroll_pix3_nonnull", e3 != NULL ? 1 : 0, 1);
    if (e3 != NULL) {
        check_i64("scroll_pix3_type", (int64_t)CGEventGetType(e3), (int64_t)kCGEventScrollWheel);
        check_i64("scroll_pix3_d1", CGEventGetIntegerValueField(e3, kCGScrollWheelEventDeltaAxis1),
                  2);
        check_i64("scroll_pix3_d2", CGEventGetIntegerValueField(e3, kCGScrollWheelEventDeltaAxis2),
                  -1);
        check_i64("scroll_pix3_d3", CGEventGetIntegerValueField(e3, kCGScrollWheelEventDeltaAxis3),
                  1);
        check_i64("scroll_pix3_cont",
                  CGEventGetIntegerValueField(e3, kCGScrollWheelEventIsContinuous), 1);
        check_dbl("scroll_pix3_pt1",
                  CGEventGetDoubleValueField(e3, kCGScrollWheelEventPointDeltaAxis1), 25.0);
        check_dbl("scroll_pix3_pt2",
                  CGEventGetDoubleValueField(e3, kCGScrollWheelEventPointDeltaAxis2), -10.0);
        check_dbl("scroll_pix3_pt3",
                  CGEventGetDoubleValueField(e3, kCGScrollWheelEventPointDeltaAxis3), 5.0);
        CFRelease(e3);
    }

    CGEventRef e0 = CGEventCreateScrollWheelEvent2(NULL, kCGScrollEventUnitLine, 0, 7, 8, 9);
    check_i64("scroll_zero_is_null", e0 == NULL ? 1 : 0, 1);
    if (e0 != NULL)
        CFRelease(e0);
}

static void test_context_set_base_ctm(void) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate(NULL, 32, 32, 8, 32 * 4, cs, kCGImageAlphaPremultipliedLast);
    check_i64("base_ctm_ctx_nonnull", ctx != NULL ? 1 : 0, 1);
    if (ctx != NULL) {
        CGContextScaleCTM(ctx, 2.0, 3.0);
        CGContextTranslateCTM(ctx, 4.0, 5.0);
        CGAffineTransform before = CGContextGetCTM(ctx);
        CGAffineTransform base = CGAffineTransformMake(2.0, 0.0, 0.0, 2.0, 10.0, 20.0);
        CGContextSetBaseCTM(ctx, base);
        CGAffineTransform after = CGContextGetCTM(ctx);
        CGAffineTransform got_base = CGContextGetBaseCTM(ctx);

        check_dbl("base_ctm_ctm_a", after.a, before.a);
        check_dbl("base_ctm_ctm_d", after.d, before.d);
        check_dbl("base_ctm_ctm_tx", after.tx, before.tx);
        check_dbl("base_ctm_ctm_ty", after.ty, before.ty);
        check_dbl("base_ctm_stored_a", got_base.a, 2.0);
        check_dbl("base_ctm_stored_d", got_base.d, 2.0);
        check_dbl("base_ctm_stored_tx", got_base.tx, 10.0);
        check_dbl("base_ctm_stored_ty", got_base.ty, 20.0);

        CGContextSetBaseCTM(NULL, base);
        check_i64("base_ctm_null_safe", 1, 1);
        CGContextRelease(ctx);
    }
    if (cs != NULL)
        CGColorSpaceRelease(cs);
}

static void test_window_list_image_edges(void) {
    cg_wl_create_image_fn fn_img =
        (cg_wl_create_image_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    cg_wl_create_image_arr_fn fn_arr =
        (cg_wl_create_image_arr_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImageFromArray");

    check_i64("wl_img_sym", fn_img != NULL ? 1 : 0, 1);
    check_i64("wl_arr_sym", fn_arr != NULL ? 1 : 0, 1);

    if (fn_img != NULL) {
        CGImageRef im_empty = fn_img(CGRectZero, kCGWindowListOptionOnScreenOnly, kCGNullWindowID,
                                     kCGWindowImageDefault);
        check_i64("wl_img_empty_rect_null", im_empty == NULL ? 1 : 0, 1);
        if (im_empty != NULL)
            CGImageRelease(im_empty);
    }

    if (fn_arr != NULL) {
        CGImageRef im_null = fn_arr(CGRectMake(0, 0, 10, 10), NULL, kCGWindowImageDefault);
        check_i64("wl_arr_null_array_null", im_null == NULL ? 1 : 0, 1);
        if (im_null != NULL)
            CGImageRelease(im_null);

        CFArrayRef empty_arr = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
        CGImageRef im_empty_arr =
            fn_arr(CGRectMake(0, 0, 10, 10), empty_arr, kCGWindowImageDefault);
        check_i64("wl_arr_empty_array_null", im_empty_arr == NULL ? 1 : 0, 1);
        if (im_empty_arr != NULL)
            CGImageRelease(im_empty_arr);
        CFRelease(empty_arr);
    }
}

static void test_dlsym_all_11(void) {
    static const char *const kSymbols[11] = {
        "CGSCreateRegisteredCursorImage",    "CGContextSetBaseCTM",
        "CGSSetDenyWindowServerConnections", "CGSSetWindowTransform",
        "CGSShutdownServerConnections",      "CGWindowListCreateImage",
        "CGWindowListCreateImageFromArray",  "CGEventCreateScrollWheelEvent2",
        "CGPreflightListenEventAccess",      "CGPreflightScreenCaptureAccess",
        "CGRequestScreenCaptureAccess",
    };

    for (int i = 0; i < 11; i++) {
        void *sym = dlsym(RTLD_DEFAULT, kSymbols[i]);
        char key[96];
        snprintf(key, sizeof(key), "dlsym_%s", kSymbols[i]);
        check_i64(key, sym != NULL ? 1 : 0, 1);
    }
}

int main(void) {
    test_scroll_wheel_event2();
    test_context_set_base_ctm();
    test_window_list_image_edges();
    test_dlsym_all_11();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-COREGRAPHICS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
