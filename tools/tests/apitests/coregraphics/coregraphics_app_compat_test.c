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
        /* kCGWindowListOptionIncludingWindow with kCGNullWindowID (or a nonexistent
         * window ID) matches zero windows, so CGRectNull / CGRectZero / NaN bounds
         * resolve to empty and return NULL on both GUI and headless macOS sessions. */
        CGImageRef im_null_wid = fn_img(CGRectNull, kCGWindowListOptionIncludingWindow,
                                        kCGNullWindowID, kCGWindowImageDefault);
        check_i64("wl_img_null_rect_null_wid", im_null_wid == NULL ? 1 : 0, 1);
        if (im_null_wid != NULL)
            CGImageRelease(im_null_wid);

        CGImageRef im_zero_null_wid = fn_img(CGRectZero, kCGWindowListOptionIncludingWindow,
                                             kCGNullWindowID, kCGWindowImageDefault);
        check_i64("wl_img_zero_rect_null_wid", im_zero_null_wid == NULL ? 1 : 0, 1);
        if (im_zero_null_wid != NULL)
            CGImageRelease(im_zero_null_wid);

        CGImageRef im_bad_wid = fn_img(CGRectNull, kCGWindowListOptionIncludingWindow,
                                       (CGWindowID)0xFFFFFFFFu, kCGWindowImageDefault);
        check_i64("wl_img_null_rect_bad_wid", im_bad_wid == NULL ? 1 : 0, 1);
        if (im_bad_wid != NULL)
            CGImageRelease(im_bad_wid);

        CGImageRef im_nan_rect =
            fn_img(CGRectMake(NAN, 0.0, 10.0, 10.0), kCGWindowListOptionIncludingWindow,
                   kCGNullWindowID, kCGWindowImageDefault);
        check_i64("wl_img_nan_rect_null", im_nan_rect == NULL ? 1 : 0, 1);
        if (im_nan_rect != NULL)
            CGImageRelease(im_nan_rect);
    }

    if (fn_arr != NULL) {
        /* windowArray is nonnull in Apple's CGWindow.h (passing NULL SIGSEGVs on
         * host macOS in a GUI session). In a live WindowServer session (and EdenOS),
         * an empty array with CGRectNull / CGRectZero returns a valid 8-bpc CGImage
         * (or NULL when headless/sandboxed), while an array containing only
         * kCGNullWindowID returns NULL everywhere. */
        CFArrayRef empty_arr = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
        CGImageRef im_empty_null = fn_arr(CGRectNull, empty_arr, kCGWindowImageDefault);
        int empty_null_ok =
            (im_empty_null == NULL) ||
            (CGImageGetWidth(im_empty_null) >= 1 && CGImageGetHeight(im_empty_null) >= 1 &&
             CGImageGetBitsPerComponent(im_empty_null) == 8);
        check_i64("wl_arr_empty_null_rect", empty_null_ok ? 1 : 0, 1);

        CGImageRef im_empty_zero = fn_arr(CGRectZero, empty_arr, kCGWindowImageDefault);
        int empty_zero_ok =
            (im_empty_zero == NULL) ||
            (CGImageGetWidth(im_empty_zero) >= 1 && CGImageGetHeight(im_empty_zero) >= 1 &&
             CGImageGetBitsPerComponent(im_empty_zero) == 8);
        check_i64("wl_arr_empty_zero_rect", empty_zero_ok ? 1 : 0, 1);
        check_i64("wl_arr_empty_null_zero_consistent",
                  (im_empty_null != NULL) == (im_empty_zero != NULL) ? 1 : 0, 1);
        if (im_empty_null != NULL)
            CGImageRelease(im_empty_null);
        if (im_empty_zero != NULL)
            CGImageRelease(im_empty_zero);
        CFRelease(empty_arr);

        const void *null_wid_vals[1] = {(const void *)(uintptr_t)kCGNullWindowID};
        CFArrayRef null_wid_arr = CFArrayCreate(NULL, null_wid_vals, 1, NULL);
        CGImageRef im_null_wid_arr = fn_arr(CGRectNull, null_wid_arr, kCGWindowImageDefault);
        check_i64("wl_arr_null_wid_null_rect", im_null_wid_arr == NULL ? 1 : 0, 1);
        if (im_null_wid_arr != NULL)
            CGImageRelease(im_null_wid_arr);

        CGImageRef im_null_wid_zero = fn_arr(CGRectZero, null_wid_arr, kCGWindowImageDefault);
        check_i64("wl_arr_null_wid_zero_rect", im_null_wid_zero == NULL ? 1 : 0, 1);
        if (im_null_wid_zero != NULL)
            CGImageRelease(im_null_wid_zero);
        CFRelease(null_wid_arr);
    }
}

static void test_color_match_to_space(void) {
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef gray = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
    CGColorSpaceRef dev_rgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef dev_gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef dev_cmyk = CGColorSpaceCreateDeviceCMYK();

    CGFloat red_comps[4] = {1.0, 0.0, 0.0, 0.5};
    CGColorRef red_srgb = CGColorCreate(srgb, red_comps);

    check_i64(
        "color_match_null_both",
        CGColorCreateCopyByMatchingToColorSpace(NULL, kCGRenderingIntentDefault, NULL, NULL) == NULL
            ? 1
            : 0,
        1);
    check_i64("color_match_null_space",
              CGColorCreateCopyByMatchingToColorSpace(NULL, kCGRenderingIntentDefault, red_srgb,
                                                      NULL) == NULL
                  ? 1
                  : 0,
              1);
    check_i64(
        "color_match_null_color",
        CGColorCreateCopyByMatchingToColorSpace(srgb, kCGRenderingIntentDefault, NULL, NULL) == NULL
            ? 1
            : 0,
        1);

    CGFloat sample_comps[4] = {1.0, 0.25, 0.5, 0.75};
    CGColorRef sample_srgb = CGColorCreate(srgb, sample_comps);
    CGColorRef same =
        CGColorCreateCopyByMatchingToColorSpace(srgb, kCGRenderingIntentDefault, sample_srgb, NULL);
    check_i64("color_match_same_nonnull", same != NULL ? 1 : 0, 1);
    if (same != NULL) {
        const CGFloat *c = CGColorGetComponents(same);
        check_i64("color_match_same_n", (int64_t)CGColorGetNumberOfComponents(same), 4);
        check_dbl("color_match_same_r", c[0], 1.0);
        check_dbl("color_match_same_g", c[1], 0.25);
        check_dbl("color_match_same_b", c[2], 0.5);
        check_dbl("color_match_same_a", c[3], 0.75);
        CGColorRelease(same);
    }
    CGColorRelease(sample_srgb);

    CGFloat gray_comps[2] = {0.5, 0.75};
    CGColorRef mid_gray = CGColorCreate(gray, gray_comps);
    CGColorRef gray_to_srgb =
        CGColorCreateCopyByMatchingToColorSpace(srgb, kCGRenderingIntentDefault, mid_gray, NULL);
    check_i64("color_match_gray_srgb_nonnull", gray_to_srgb != NULL ? 1 : 0, 1);
    if (gray_to_srgb != NULL) {
        const CGFloat *c = CGColorGetComponents(gray_to_srgb);
        check_i64("color_match_gray_srgb_n", (int64_t)CGColorGetNumberOfComponents(gray_to_srgb),
                  4);
        check_dbl("color_match_gray_srgb_r", c[0], 0.5);
        check_dbl("color_match_gray_srgb_g", c[1], 0.5);
        check_dbl("color_match_gray_srgb_b", c[2], 0.5);
        check_dbl("color_match_gray_srgb_a", c[3], 0.75);
        CGColorRelease(gray_to_srgb);
    }
    CGColorRelease(mid_gray);

    CGColorRef red_to_gray =
        CGColorCreateCopyByMatchingToColorSpace(gray, kCGRenderingIntentDefault, red_srgb, NULL);
    check_i64("color_match_red_gray_nonnull", red_to_gray != NULL ? 1 : 0, 1);
    if (red_to_gray != NULL) {
        const CGFloat *c = CGColorGetComponents(red_to_gray);
        check_i64("color_match_red_gray_n", (int64_t)CGColorGetNumberOfComponents(red_to_gray), 2);
        check_i64("color_match_red_gray_range", (c[0] > 0.2 && c[0] < 0.8) ? 1 : 0, 1);
        check_dbl("color_match_red_gray_a", c[1], 0.5);
        CGColorRelease(red_to_gray);
    }

    CGColorRef dev_red = CGColorCreate(dev_rgb, red_comps);
    CGColorRef dev_to_gray =
        CGColorCreateCopyByMatchingToColorSpace(dev_gray, kCGRenderingIntentDefault, dev_red, NULL);
    check_i64("color_match_dev_gray_nonnull", dev_to_gray != NULL ? 1 : 0, 1);
    if (dev_to_gray != NULL) {
        const CGFloat *c = CGColorGetComponents(dev_to_gray);
        check_i64("color_match_dev_gray_n", (int64_t)CGColorGetNumberOfComponents(dev_to_gray), 2);
        check_i64("color_match_dev_gray_range", (c[0] > 0.2 && c[0] < 0.8) ? 1 : 0, 1);
        check_dbl("color_match_dev_gray_a", c[1], 0.5);
        CGColorRelease(dev_to_gray);
    }
    CGColorRelease(dev_red);

    CGFloat white_comps[4] = {1.0, 1.0, 1.0, 0.6};
    CGColorRef dev_white = CGColorCreate(dev_rgb, white_comps);
    CGColorRef white_to_cmyk = CGColorCreateCopyByMatchingToColorSpace(
        dev_cmyk, kCGRenderingIntentDefault, dev_white, NULL);
    check_i64("color_match_cmyk_nonnull", white_to_cmyk != NULL ? 1 : 0, 1);
    if (white_to_cmyk != NULL) {
        const CGFloat *c = CGColorGetComponents(white_to_cmyk);
        check_i64("color_match_cmyk_n", (int64_t)CGColorGetNumberOfComponents(white_to_cmyk), 5);
        check_i64("color_match_cmyk_white_ok", (c[0] < 0.05 && c[3] < 0.05) ? 1 : 0, 1);
        check_dbl("color_match_cmyk_a", c[4], 0.6);
        CGColorRelease(white_to_cmyk);
    }
    CGColorRelease(dev_white);

    CGColorRelease(red_srgb);
    CGColorSpaceRelease(srgb);
    CGColorSpaceRelease(gray);
    CGColorSpaceRelease(dev_rgb);
    CGColorSpaceRelease(dev_gray);
    CGColorSpaceRelease(dev_cmyk);
}

static void test_display_font_region_cgs(void) {
    typedef void *(*cg_metal_fn)(CGDirectDisplayID);
    typedef bool (*cg_bool_void_fn)(void);
    typedef const void *(*cg_reg_rect_fn)(CGRect);
    typedef CGError (*cgs_reg_bounds_fn)(const void *, CGRect *);
    typedef CGError (*cgs_reg_rel_fn)(const void *);
    typedef CGError (*cgs_excl_fn)(int32_t, uint32_t, const void *);
    typedef CGError (*cgs_warp_fn)(int32_t, uint32_t, int, int, const void *);

    cg_metal_fn fn_metal =
        (cg_metal_fn)dlsym(RTLD_DEFAULT, "CGDirectDisplayCopyCurrentMetalDevice");
    if (fn_metal != NULL) {
        /* On macOS, kCGNullDirectDisplay (0) resolves to the main/default display's
         * Metal device, whereas an invalid non-zero display ID returns NULL. */
        void *dev_main = fn_metal(CGMainDisplayID());
        void *dev_null = fn_metal(kCGNullDirectDisplay);
        check_i64("metal_null_disp_matches_main", (dev_null != NULL) == (dev_main != NULL) ? 1 : 0,
                  1);
        check_i64("metal_bad_disp_is_null", fn_metal(0xFFFFFFFFu) == NULL ? 1 : 0, 1);
    }

    cg_bool_void_fn fn_gray = (cg_bool_void_fn)dlsym(RTLD_DEFAULT, "CGDisplayUsesForceToGray");
    if (fn_gray != NULL) {
        check_i64("display_force_gray", fn_gray() ? 1 : 0, 0);
    }

    cg_bool_void_fn fn_smooth =
        (cg_bool_void_fn)dlsym(RTLD_DEFAULT, "CGFontRenderingGetFontSmoothingDisabled");
    if (fn_smooth != NULL) {
        check_i64("font_smoothing_disabled", fn_smooth() ? 1 : 0, 1);
    }

    cg_reg_rect_fn fn_reg = (cg_reg_rect_fn)dlsym(RTLD_DEFAULT, "CGRegionCreateWithRect");
    cgs_reg_bounds_fn fn_bounds = (cgs_reg_bounds_fn)dlsym(RTLD_DEFAULT, "CGSGetRegionBounds");
    cgs_reg_rel_fn fn_rel = (cgs_reg_rel_fn)dlsym(RTLD_DEFAULT, "CGSReleaseRegion");
    if (fn_reg != NULL && fn_bounds != NULL && fn_rel != NULL) {
        const void *r = fn_reg(CGRectMake(10.0, 20.0, 100.0, 50.0));
        check_i64("region_rect_nonnull", r != NULL ? 1 : 0, 1);
        if (r != NULL) {
            CGRect b = CGRectZero;
            CGError berr = fn_bounds(r, &b);
            check_i64("region_bounds_err", (int64_t)berr, (int64_t)kCGErrorSuccess);
            check_dbl("region_bounds_x", b.origin.x, 10.0);
            check_dbl("region_bounds_y", b.origin.y, 20.0);
            check_dbl("region_bounds_w", b.size.width, 100.0);
            check_dbl("region_bounds_h", b.size.height, 50.0);
            fn_rel(r);
        }
        const void *r_zero = fn_reg(CGRectZero);
        check_i64("region_zero_nonnull", r_zero != NULL ? 1 : 0, 1);
        if (r_zero != NULL)
            fn_rel(r_zero);
        const void *r_null = fn_reg(CGRectNull);
        check_i64("region_null_nonnull", r_null != NULL ? 1 : 0, 1);
        if (r_null != NULL)
            fn_rel(r_null);
    }

    cgs_excl_fn fn_excl = (cgs_excl_fn)dlsym(RTLD_DEFAULT, "CGSSetWindowCaptureExcludeShape");
    if (fn_excl != NULL) {
        check_i64("cgs_excl_zero_cid", (int64_t)fn_excl(0, 0, NULL),
                  (int64_t)kCGErrorInvalidConnection);
    }

    cgs_warp_fn fn_warp = (cgs_warp_fn)dlsym(RTLD_DEFAULT, "CGSSetWindowWarp");
    if (fn_warp != NULL) {
        check_i64("cgs_warp_clear_ok", (int64_t)fn_warp(0, 0, 0, 0, NULL),
                  (int64_t)kCGErrorSuccess);
    }
}

static void test_dlsym_all_18(void) {
    static const char *const kSymbols[18] = {
        "CGSCreateRegisteredCursorImage",
        "CGContextSetBaseCTM",
        "CGSSetDenyWindowServerConnections",
        "CGSSetWindowTransform",
        "CGSShutdownServerConnections",
        "CGWindowListCreateImage",
        "CGWindowListCreateImageFromArray",
        "CGEventCreateScrollWheelEvent2",
        "CGPreflightListenEventAccess",
        "CGPreflightScreenCaptureAccess",
        "CGRequestScreenCaptureAccess",
        "CGColorCreateCopyByMatchingToColorSpace",
        "CGDirectDisplayCopyCurrentMetalDevice",
        "CGDisplayUsesForceToGray",
        "CGFontRenderingGetFontSmoothingDisabled",
        "CGRegionCreateWithRect",
        "CGSSetWindowCaptureExcludeShape",
        "CGSSetWindowWarp",
    };

    for (int i = 0; i < 18; i++) {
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
    test_color_match_to_space();
    test_display_font_region_cgs();
    test_dlsym_all_18();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-COREGRAPHICS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
