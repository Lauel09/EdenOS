/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_cgwindow_test.c -- APP-SHARED-CGWINDOW-1
 * Differential parity probe for CoreGraphics CGWindowListCreate,
 * CGWindowListCopyWindowInfo, CGWindowListCreateDescriptionFromArray,
 * CGWindowListCreateImage, and CGWindowListCreateImageFromArray.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef CGImageRef (*cg_wl_create_image_fn)(CGRect, CGWindowListOption, CGWindowID,
                                            CGWindowImageOption);
typedef CGImageRef (*cg_wl_create_image_arr_fn)(CGRect, CFArrayRef, CGWindowImageOption);

typedef int (*sls_main_conn_fn)(void);
typedef int (*sls_new_region_rect_fn)(const CGRect *, const void **);
typedef int (*sls_release_region_fn)(const void *);
typedef int (*sls_new_window_fn)(int, int, float, float, const void *, uint32_t *);
typedef int (*sls_order_window_fn)(int, uint32_t, int, uint32_t);
typedef int (*sls_set_level_fn)(int, uint32_t, int);
typedef int (*sls_set_alpha_fn)(int, uint32_t, float);
typedef int (*sls_set_title_fn)(int, uint32_t, const void *);
typedef int (*sls_release_window_fn)(int, uint32_t);

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        fprintf(stderr, "FAIL %s\n", name);
    }
    printf("CHECK %s: %d\n", name, ok ? 1 : 0);
}

static bool cfstr_equals(CFStringRef s, const char *expected) {
    if (s == NULL || CFGetTypeID(s) != CFStringGetTypeID()) {
        return false;
    }
    char buf[128];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        return false;
    }
    return strcmp(buf, expected) == 0;
}

static bool array_contains_raw_wid(CFArrayRef arr, CGWindowID target) {
    if (arr == NULL) {
        return false;
    }
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        uintptr_t v = (uintptr_t)CFArrayGetValueAtIndex(arr, i);
        if (v == (uintptr_t)target) {
            return true;
        }
    }
    return false;
}

static int array_index_of_raw_wid(CFArrayRef arr, CGWindowID target) {
    if (arr == NULL) {
        return -1;
    }
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        uintptr_t v = (uintptr_t)CFArrayGetValueAtIndex(arr, i);
        if (v == (uintptr_t)target) {
            return (int)i;
        }
    }
    return -1;
}

static bool dict_get_i32(CFDictionaryRef d, CFStringRef key, int32_t *out) {
    if (d == NULL || key == NULL || out == NULL) {
        return false;
    }
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) {
        return false;
    }
    return CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, out);
}

static bool dict_get_i64(CFDictionaryRef d, CFStringRef key, int64_t *out) {
    if (d == NULL || key == NULL || out == NULL) {
        return false;
    }
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) {
        return false;
    }
    return CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, out);
}

static bool dict_get_double(CFDictionaryRef d, CFStringRef key, double *out) {
    if (d == NULL || key == NULL || out == NULL) {
        return false;
    }
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) {
        return false;
    }
    return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, out);
}

static void run_common_checks(cg_wl_create_image_fn fn_img, cg_wl_create_image_arr_fn fn_arr) {
    /* 1. Public key string constants */
    bool keys_ok = cfstr_equals(kCGWindowNumber, "kCGWindowNumber") &&
                   cfstr_equals(kCGWindowStoreType, "kCGWindowStoreType") &&
                   cfstr_equals(kCGWindowLayer, "kCGWindowLayer") &&
                   cfstr_equals(kCGWindowBounds, "kCGWindowBounds") &&
                   cfstr_equals(kCGWindowSharingState, "kCGWindowSharingState") &&
                   cfstr_equals(kCGWindowAlpha, "kCGWindowAlpha") &&
                   cfstr_equals(kCGWindowOwnerPID, "kCGWindowOwnerPID") &&
                   cfstr_equals(kCGWindowMemoryUsage, "kCGWindowMemoryUsage") &&
                   cfstr_equals(kCGWindowOwnerName, "kCGWindowOwnerName") &&
                   cfstr_equals(kCGWindowName, "kCGWindowName") &&
                   cfstr_equals(kCGWindowIsOnscreen, "kCGWindowIsOnscreen");
    check_bool("window_key_constants", keys_ok);

    /* 2. Symbol availability */
    check_bool("symbols_present",
               dlsym(RTLD_DEFAULT, "CGWindowListCreate") != NULL &&
                   dlsym(RTLD_DEFAULT, "CGWindowListCopyWindowInfo") != NULL &&
                   dlsym(RTLD_DEFAULT, "CGWindowListCreateDescriptionFromArray") != NULL &&
                   fn_img != NULL && fn_arr != NULL);

    /* 3. CGWindowListCreateDescriptionFromArray NULL / empty / invalid IDs */
    CFArrayRef d_null = CGWindowListCreateDescriptionFromArray(NULL);
    check_bool("desc_from_null_is_null", d_null == NULL);
    if (d_null != NULL) {
        CFRelease(d_null);
    }

    CFArrayRef empty_raw = CFArrayCreate(NULL, NULL, 0, NULL);
    CFArrayRef d_empty = CGWindowListCreateDescriptionFromArray(empty_raw);
    check_bool("desc_from_empty_is_empty", d_empty != NULL && CFArrayGetCount(d_empty) == 0);
    if (d_empty != NULL) {
        CFRelease(d_empty);
    }

    const void *bad_vals[2] = {(const void *)(uintptr_t)kCGNullWindowID,
                               (const void *)(uintptr_t)0x7FFFFFFEu};
    CFArrayRef bad_raw = CFArrayCreate(NULL, bad_vals, 2, NULL);
    CFArrayRef d_bad = CGWindowListCreateDescriptionFromArray(bad_raw);
    check_bool("desc_from_bad_raw_empty_or_null", d_bad == NULL || CFArrayGetCount(d_bad) == 0);
    if (d_bad != NULL) {
        CFRelease(d_bad);
    }
    CFRelease(bad_raw);

    /* 4. Image capture NULL / zero / invalid window edge cases */
    if (fn_img != NULL) {
        CGImageRef im1 = fn_img(CGRectNull, kCGWindowListOptionIncludingWindow, kCGNullWindowID,
                                kCGWindowImageDefault);
        check_bool("img_null_rect_null_wid_is_null", im1 == NULL);
        if (im1 != NULL) {
            CGImageRelease(im1);
        }

        CGImageRef im2 = fn_img(CGRectZero, kCGWindowListOptionIncludingWindow, kCGNullWindowID,
                                kCGWindowImageDefault);
        check_bool("img_zero_rect_null_wid_is_null", im2 == NULL);
        if (im2 != NULL) {
            CGImageRelease(im2);
        }

        CGImageRef im3 = fn_img(CGRectNull, kCGWindowListOptionIncludingWindow,
                                (CGWindowID)0x7FFFFFFEu, kCGWindowImageDefault);
        check_bool("img_null_rect_bad_wid_is_null", im3 == NULL);
        if (im3 != NULL) {
            CGImageRelease(im3);
        }

        CGImageRef im4 =
            fn_img(CGRectMake(NAN, 0.0, 10.0, 10.0), kCGWindowListOptionIncludingWindow,
                   kCGNullWindowID, kCGWindowImageDefault);
        check_bool("img_nan_rect_is_null", im4 == NULL);
        if (im4 != NULL) {
            CGImageRelease(im4);
        }
    }

    if (fn_arr != NULL) {
        const void *null_wid_vals[1] = {(const void *)(uintptr_t)kCGNullWindowID};
        CFArrayRef null_wid_arr = CFArrayCreate(NULL, null_wid_vals, 1, NULL);

        CGImageRef im_nw_null = fn_arr(CGRectNull, null_wid_arr, kCGWindowImageDefault);
        check_bool("img_arr_null_wid_null_rect_is_null", im_nw_null == NULL);
        if (im_nw_null != NULL) {
            CGImageRelease(im_nw_null);
        }

        CGImageRef im_nw_zero = fn_arr(CGRectZero, null_wid_arr, kCGWindowImageDefault);
        check_bool("img_arr_null_wid_zero_rect_is_null", im_nw_zero == NULL);
        if (im_nw_zero != NULL) {
            CGImageRelease(im_nw_zero);
        }
        CFRelease(null_wid_arr);

        CGImageRef im_e_null = fn_arr(CGRectNull, empty_raw, kCGWindowImageDefault);
        CGImageRef im_e_zero = fn_arr(CGRectZero, empty_raw, kCGWindowImageDefault);
        bool empty_consistent = ((im_e_null != NULL) == (im_e_zero != NULL));
        if (im_e_null != NULL) {
            empty_consistent = empty_consistent && CGImageGetWidth(im_e_null) >= 1 &&
                               CGImageGetHeight(im_e_null) >= 1 &&
                               CGImageGetBitsPerComponent(im_e_null) == 8;
            CGImageRelease(im_e_null);
        }
        if (im_e_zero != NULL) {
            CGImageRelease(im_e_zero);
        }
        check_bool("img_arr_empty_null_zero_consistent", empty_consistent);
    }

    CFRelease(empty_raw);
}

static uint32_t make_window(int cid, sls_new_region_rect_fn fn_reg, sls_release_region_fn fn_rrel,
                            sls_new_window_fn fn_win, CGRect r) {
    const void *reg = NULL;
    CGRect local = CGRectMake(0.0, 0.0, r.size.width, r.size.height);
    if (fn_reg(&local, &reg) != 0 || reg == NULL) {
        return 0;
    }
    uint32_t wid = 0;
    int rc = fn_win(cid, 2, (float)r.origin.x, (float)r.origin.y, reg, &wid);
    fn_rrel(reg);
    return (rc == 0) ? wid : 0;
}

static void run_live_window_checks(cg_wl_create_image_fn fn_img, cg_wl_create_image_arr_fn fn_arr) {
    void *sl = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight",
                      RTLD_LAZY);
    void *sym_handle = (sl != NULL) ? sl : RTLD_DEFAULT;

    sls_main_conn_fn fn_conn = (sls_main_conn_fn)dlsym(sym_handle, "SLSMainConnectionID");
    sls_new_region_rect_fn fn_reg =
        (sls_new_region_rect_fn)dlsym(sym_handle, "SLSNewRegionWithRect");
    sls_release_region_fn fn_rrel = (sls_release_region_fn)dlsym(sym_handle, "SLSReleaseRegion");
    sls_new_window_fn fn_win = (sls_new_window_fn)dlsym(sym_handle, "SLSNewWindow");
    sls_order_window_fn fn_order = (sls_order_window_fn)dlsym(sym_handle, "SLSOrderWindow");
    sls_set_level_fn fn_level = (sls_set_level_fn)dlsym(sym_handle, "SLSSetWindowLevel");
    sls_set_alpha_fn fn_alpha = (sls_set_alpha_fn)dlsym(sym_handle, "SLSSetWindowAlpha");
    sls_set_title_fn fn_title = (sls_set_title_fn)dlsym(sym_handle, "SLSSetWindowTitle");
    sls_release_window_fn fn_wrel = (sls_release_window_fn)dlsym(sym_handle, "SLSReleaseWindow");

    bool spi_ok = fn_conn != NULL && fn_reg != NULL && fn_rrel != NULL && fn_win != NULL &&
                  fn_order != NULL && fn_level != NULL && fn_alpha != NULL && fn_title != NULL &&
                  fn_wrel != NULL;
    check_bool("live_cgs_spi_available", spi_ok);
    if (!spi_ok) {
        return;
    }

    int cid = fn_conn();
    uint32_t w1_tmp = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(10, 10, 50, 50));
    uint32_t w2 = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(150, 150, 240, 180));
    uint32_t w3 = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(200, 200, 160, 120));
    uint32_t w_desk = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(0, 0, 1280, 800));
    uint32_t w_off = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(50, 50, 100, 100));

    /* Release w1_tmp and create w1_hi so slot 0 holds a window with w1_hi > w2 numerically. */
    if (w1_tmp != 0) {
        fn_wrel(cid, w1_tmp);
    }
    uint32_t w1 = make_window(cid, fn_reg, fn_rrel, fn_win, CGRectMake(100, 100, 200, 150));

    bool created_ok = (w1 != 0 && w2 != 0 && w3 != 0 && w_desk != 0 && w_off != 0);
    check_bool("live_windows_created", created_ok);
    if (!created_ok) {
        return;
    }

    fn_level(cid, w_desk, CGWindowLevelForKey(kCGDesktopWindowLevelKey));
    fn_alpha(cid, w1, 0.85f);
    fn_title(cid, w1, CFSTR("WinOne"));
    fn_title(cid, w2, CFSTR("WinTwo"));

    fn_order(cid, w1, 1 /* kCGSOrderAbove */, 0);
    fn_order(cid, w2, 1, 0);
    fn_order(cid, w3, 1, 0);
    fn_order(cid, w_desk, 1, 0);
    /* w_off intentionally remains off-screen */

    /* 1. CGWindowListCreate returns raw (void *)(uintptr_t)wid values (not CFNumberRef) */
    CFArrayRef onscreen = CGWindowListCreate(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
    bool raw_types_ok = (onscreen != NULL && CFArrayGetCount(onscreen) >= 4);
    if (raw_types_ok) {
        for (CFIndex i = 0; i < CFArrayGetCount(onscreen); i++) {
            uintptr_t raw = (uintptr_t)CFArrayGetValueAtIndex(onscreen, i);
            if (raw == 0 || raw > 0xFFFFFFFFu) {
                raw_types_ok = false;
                break;
            }
        }
    }
    check_bool("live_create_returns_raw_wids", raw_types_ok);
    check_bool("live_onscreen_contains_expected", array_contains_raw_wid(onscreen, w1) &&
                                                      array_contains_raw_wid(onscreen, w2) &&
                                                      array_contains_raw_wid(onscreen, w3) &&
                                                      array_contains_raw_wid(onscreen, w_desk) &&
                                                      !array_contains_raw_wid(onscreen, w_off));

    /* 2. OptionAll includes off-screen window */
    CFArrayRef all_ids = CGWindowListCreate(kCGWindowListOptionAll, kCGNullWindowID);
    check_bool("live_option_all_includes_offscreen",
               array_contains_raw_wid(all_ids, w1) && array_contains_raw_wid(all_ids, w_off));

    /* 3. ExcludeDesktopElements filters out desktop-level window */
    CFArrayRef no_desk = CGWindowListCreate(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
    check_bool("live_exclude_desktop_elements",
               array_contains_raw_wid(no_desk, w1) && array_contains_raw_wid(no_desk, w2) &&
                   array_contains_raw_wid(no_desk, w3) && !array_contains_raw_wid(no_desk, w_desk));

    /* 4. Z-order Above/Below/Including relative to w2 (index-based, NOT numeric wid!) */
    int idx_w1 = array_index_of_raw_wid(onscreen, w1);
    int idx_w2 = array_index_of_raw_wid(onscreen, w2);
    int idx_w3 = array_index_of_raw_wid(onscreen, w3);
    check_bool("live_zorder_indices_valid",
               idx_w1 >= 0 && idx_w2 >= 0 && idx_w3 >= 0 && idx_w1 < idx_w2 && idx_w2 < idx_w3);

    CFArrayRef above = CGWindowListCreate(kCGWindowListOptionOnScreenAboveWindow, w2);
    CFArrayRef above_inc = CGWindowListCreate(
        kCGWindowListOptionOnScreenAboveWindow | kCGWindowListOptionIncludingWindow, w2);
    CFArrayRef below = CGWindowListCreate(kCGWindowListOptionOnScreenBelowWindow, w2);
    CFArrayRef below_inc = CGWindowListCreate(
        kCGWindowListOptionOnScreenBelowWindow | kCGWindowListOptionIncludingWindow, w2);
    CFArrayRef only_w2 = CGWindowListCreate(kCGWindowListOptionIncludingWindow, w2);
    CFArrayRef only_null = CGWindowListCreate(kCGWindowListOptionIncludingWindow, kCGNullWindowID);

    check_bool("live_above_zorder", array_contains_raw_wid(above, w1) &&
                                        !array_contains_raw_wid(above, w2) &&
                                        !array_contains_raw_wid(above, w3));
    check_bool("live_above_including_zorder", array_contains_raw_wid(above_inc, w1) &&
                                                  array_contains_raw_wid(above_inc, w2) &&
                                                  !array_contains_raw_wid(above_inc, w3));
    check_bool("live_below_zorder", !array_contains_raw_wid(below, w1) &&
                                        !array_contains_raw_wid(below, w2) &&
                                        array_contains_raw_wid(below, w3));
    check_bool("live_below_including_zorder", !array_contains_raw_wid(below_inc, w1) &&
                                                  array_contains_raw_wid(below_inc, w2) &&
                                                  array_contains_raw_wid(below_inc, w3));
    check_bool("live_only_including_window",
               only_w2 != NULL && CFArrayGetCount(only_w2) == 1 &&
                   (CGWindowID)(uintptr_t)CFArrayGetValueAtIndex(only_w2, 0) == w2);
    check_bool("live_only_including_null_empty",
               only_null != NULL && CFArrayGetCount(only_null) == 0);

    /* 5. CGWindowListCreateDescriptionFromArray accepts raw array from CGWindowListCreate */
    CFArrayRef descs_from_raw = CGWindowListCreateDescriptionFromArray(onscreen);
    check_bool("live_desc_from_raw_array_ok",
               descs_from_raw != NULL &&
                   CFArrayGetCount(descs_from_raw) == CFArrayGetCount(onscreen));

    /* Mixed valid + invalid raw IDs skips invalid IDs */
    const void *mixed_vals[3] = {(const void *)(uintptr_t)kCGNullWindowID,
                                 (const void *)(uintptr_t)w1, (const void *)(uintptr_t)0x7FFFFFFEu};
    CFArrayRef mixed_raw = CFArrayCreate(NULL, mixed_vals, 3, NULL);
    CFArrayRef descs_mixed = CGWindowListCreateDescriptionFromArray(mixed_raw);
    check_bool("live_desc_from_mixed_skips_invalid",
               descs_mixed != NULL && CFArrayGetCount(descs_mixed) == 1);

    /* Inspect metadata dictionary for w1 */
    bool meta_ok = false;
    bool bounds_ok = false;
    bool pid_owner_ok = false;
    if (descs_mixed != NULL && CFArrayGetCount(descs_mixed) == 1) {
        CFDictionaryRef d1 = (CFDictionaryRef)CFArrayGetValueAtIndex(descs_mixed, 0);
        int32_t wnum = 0, store = 0, layer = -1, share = 0, owner_pid = -1;
        int64_t mem = -1;
        double alpha = -1.0;
        bool nums_ok = dict_get_i32(d1, kCGWindowNumber, &wnum) &&
                       dict_get_i32(d1, kCGWindowStoreType, &store) &&
                       dict_get_i32(d1, kCGWindowLayer, &layer) &&
                       dict_get_i32(d1, kCGWindowSharingState, &share) &&
                       dict_get_i32(d1, kCGWindowOwnerPID, &owner_pid) &&
                       dict_get_i64(d1, kCGWindowMemoryUsage, &mem) &&
                       dict_get_double(d1, kCGWindowAlpha, &alpha);

        CFTypeRef is_on = CFDictionaryGetValue(d1, kCGWindowIsOnscreen);
        bool onscreen_bool_ok = (is_on != NULL && CFGetTypeID(is_on) == CFBooleanGetTypeID() &&
                                 CFBooleanGetValue((CFBooleanRef)is_on));

        CFTypeRef wname = CFDictionaryGetValue(d1, kCGWindowName);
        bool title_ok = cfstr_equals((CFStringRef)wname, "WinOne");

        meta_ok = nums_ok && wnum == (int32_t)w1 && store == 2 && layer == 0 && share >= 1 &&
                  mem > 0 && fabs(alpha - 0.85) < 0.02 && onscreen_bool_ok && title_ok;

        CFTypeRef bdict = CFDictionaryGetValue(d1, kCGWindowBounds);
        CGRect parsed = CGRectNull;
        if (bdict != NULL && CFGetTypeID(bdict) == CFDictionaryGetTypeID() &&
            CGRectMakeWithDictionaryRepresentation((CFDictionaryRef)bdict, &parsed)) {
            bounds_ok =
                fabs(parsed.origin.x - 100.0) < 0.5 && fabs(parsed.origin.y - 100.0) < 0.5 &&
                fabs(parsed.size.width - 200.0) < 0.5 && fabs(parsed.size.height - 150.0) < 0.5;
        }

        CFTypeRef oname = CFDictionaryGetValue(d1, kCGWindowOwnerName);
        bool owner_name_ok = (oname != NULL && CFGetTypeID(oname) == CFStringGetTypeID() &&
                              CFStringGetLength((CFStringRef)oname) > 0);
        pid_owner_ok = (owner_pid == (int32_t)getpid() && owner_name_ok);
    }
    check_bool("live_window_metadata_ok", meta_ok);
    check_bool("live_window_bounds_dict_ok", bounds_ok);
    check_bool("live_window_owner_pid_and_name_ok", pid_owner_ok);

    /* Off-screen window should not have kCGWindowIsOnscreen == true */
    CFArrayRef off_info = CGWindowListCopyWindowInfo(kCGWindowListOptionIncludingWindow, w_off);
    bool offscreen_flag_ok = false;
    if (off_info != NULL && CFArrayGetCount(off_info) == 1) {
        CFDictionaryRef doff = (CFDictionaryRef)CFArrayGetValueAtIndex(off_info, 0);
        CFTypeRef is_on = CFDictionaryGetValue(doff, kCGWindowIsOnscreen);
        offscreen_flag_ok = (is_on == NULL) || (CFGetTypeID(is_on) == CFBooleanGetTypeID() &&
                                                !CFBooleanGetValue((CFBooleanRef)is_on));
    }
    check_bool("live_offscreen_not_marked_onscreen", offscreen_flag_ok);

    /* 6. Live image capture checks */
    if (fn_img != NULL && fn_arr != NULL) {
        CGImageRef im_w1 =
            fn_img(CGRectNull, kCGWindowListOptionIncludingWindow, w1, kCGWindowImageDefault);
        check_bool("live_img_single_window_bounds",
                   im_w1 != NULL && CGImageGetWidth(im_w1) == 200 &&
                       CGImageGetHeight(im_w1) == 150 && CGImageGetBitsPerComponent(im_w1) == 8);
        if (im_w1 != NULL) {
            CGImageRelease(im_w1);
        }

        CGImageRef im_rect = fn_img(CGRectMake(0, 0, 32, 24), kCGWindowListOptionOnScreenOnly,
                                    kCGNullWindowID, kCGWindowImageShouldBeOpaque);
        check_bool("live_img_explicit_rect", im_rect != NULL && CGImageGetWidth(im_rect) == 32 &&
                                                 CGImageGetHeight(im_rect) == 24);
        if (im_rect != NULL) {
            CGImageRelease(im_rect);
        }

        CGImageRef im_inf = fn_img(CGRectInfinite, kCGWindowListOptionOnScreenOnly, kCGNullWindowID,
                                   kCGWindowImageDefault);
        check_bool("live_img_infinite_rect", im_inf != NULL && CGImageGetWidth(im_inf) >= 320 &&
                                                 CGImageGetHeight(im_inf) >= 200);
        if (im_inf != NULL) {
            CGImageRelease(im_inf);
        }

        const void *pair_vals[2] = {(const void *)(uintptr_t)w1, (const void *)(uintptr_t)w2};
        CFArrayRef pair_arr = CFArrayCreate(NULL, pair_vals, 2, NULL);
        CGImageRef im_union = fn_arr(CGRectNull, pair_arr, kCGWindowImageDefault);
        /* Union of (100,100,200,150) and (150,150,240,180) = (100,100,290,230) */
        check_bool("live_img_from_array_union_bounds", im_union != NULL &&
                                                           CGImageGetWidth(im_union) == 290 &&
                                                           CGImageGetHeight(im_union) == 230);
        if (im_union != NULL) {
            CGImageRelease(im_union);
        }
        CFRelease(pair_arr);

        CGImageRef im_null_arr = fn_arr(CGRectMake(0, 0, 16, 16), NULL, kCGWindowImageDefault);
        check_bool("live_img_from_null_array_is_null", im_null_arr == NULL);
        if (im_null_arr != NULL) {
            CGImageRelease(im_null_arr);
        }
    }

    /* 7. Repeated description allocation/release stress (leak hygiene) */
    bool stress_ok = true;
    for (int iter = 0; iter < 200; iter++) {
        CFArrayRef info =
            CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
        if (info == NULL || CFArrayGetCount(info) < 4) {
            stress_ok = false;
        }
        if (info != NULL) {
            CFRelease(info);
        }
    }
    check_bool("live_copy_window_info_200x_ok", stress_ok);

    /* Cleanup */
    if (off_info != NULL)
        CFRelease(off_info);
    if (descs_mixed != NULL)
        CFRelease(descs_mixed);
    if (mixed_raw != NULL)
        CFRelease(mixed_raw);
    if (descs_from_raw != NULL)
        CFRelease(descs_from_raw);
    if (only_null != NULL)
        CFRelease(only_null);
    if (only_w2 != NULL)
        CFRelease(only_w2);
    if (below_inc != NULL)
        CFRelease(below_inc);
    if (below != NULL)
        CFRelease(below);
    if (above_inc != NULL)
        CFRelease(above_inc);
    if (above != NULL)
        CFRelease(above);
    if (no_desk != NULL)
        CFRelease(no_desk);
    if (all_ids != NULL)
        CFRelease(all_ids);
    if (onscreen != NULL)
        CFRelease(onscreen);

    fn_wrel(cid, w1);
    fn_wrel(cid, w2);
    fn_wrel(cid, w3);
    fn_wrel(cid, w_desk);
    fn_wrel(cid, w_off);
}

int main(int argc, char **argv) {
    bool live_windows = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--live-windows") == 0) {
            live_windows = true;
        }
    }

    setvbuf(stdout, NULL, _IONBF, 0);

    cg_wl_create_image_fn fn_img =
        (cg_wl_create_image_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    cg_wl_create_image_arr_fn fn_arr =
        (cg_wl_create_image_arr_fn)dlsym(RTLD_DEFAULT, "CGWindowListCreateImageFromArray");

    run_common_checks(fn_img, fn_arr);
    if (live_windows) {
        run_live_window_checks(fn_img, fn_arr);
    }

    printf("CHECKS=%d\nFAILS=%d\nAPP-SHARED-CGWINDOW-PROBE-DONE\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
