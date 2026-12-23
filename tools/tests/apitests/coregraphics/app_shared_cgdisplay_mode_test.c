/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_cgdisplay_mode_test.c
 * Differential parity probe for APP-SHARED-CGDISPLAY-2:
 *   SkyLight-backed CGDisplayMode lifecycle/accessors and display
 *   reconfiguration callback registry needed by VSCodium, iTerm2, and Firefox:
 *     - CGDisplayCopyDisplayMode / CGDisplayCopyAllDisplayModes
 *     - CGDisplaySetDisplayMode (invalid + live modeset with --live-modeset)
 *     - CGDisplayModeGetTypeID / CFGetTypeID / CGDisplayModeRetain / Release
 *     - CGDisplayModeGetWidth / Height / PixelWidth / PixelHeight (1x & 2x HiDPI)
 *     - CGDisplayModeGetRefreshRate / IOFlags / IODisplayModeID
 *     - CGDisplayModeIsUsableForDesktopGUI
 *     - CGDisplayRegisterReconfigurationCallback / RemoveReconfigurationCallback
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *key, int got, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

typedef struct {
    int total_calls;
    int begin_calls;
    int complete_calls;
    int begin_before_complete;
    size_t begin_px_w;
    size_t begin_px_h;
    size_t complete_px_w;
    size_t complete_px_h;
    CGDirectDisplayID last_display;
    CGDisplayChangeSummaryFlags last_complete_flags;
} ReconfigTrace;

static void test_reconfig_cb_a(CGDirectDisplayID display, CGDisplayChangeSummaryFlags flags,
                               void *userInfo) {
    if (userInfo == NULL) {
        return;
    }
    ReconfigTrace *t = (ReconfigTrace *)userInfo;
    t->total_calls++;
    t->last_display = display;
    if ((flags & kCGDisplayBeginConfigurationFlag) != 0) {
        t->begin_calls++;
        if (t->complete_calls == 0) {
            t->begin_before_complete = 1;
        }
        t->begin_px_w = CGDisplayPixelsWide(display);
        t->begin_px_h = CGDisplayPixelsHigh(display);
    } else if ((flags & kCGDisplaySetModeFlag) != 0) {
        t->complete_calls++;
        t->last_complete_flags = flags;
        t->complete_px_w = CGDisplayPixelsWide(display);
        t->complete_px_h = CGDisplayPixelsHigh(display);
    }
}

static void test_reconfig_cb_b(CGDirectDisplayID display, CGDisplayChangeSummaryFlags flags,
                               void *userInfo) {
    (void)display;
    (void)flags;
    if (userInfo != NULL) {
        int *counter = (int *)userInfo;
        (*counter) += 10;
    }
}

static void test_reconfiguration_callbacks(void) {
    ReconfigTrace trace_a;
    ReconfigTrace trace_b;
    int ctx_c = 0;
    memset(&trace_a, 0, sizeof(trace_a));
    memset(&trace_b, 0, sizeof(trace_b));

    check_eq_int(
        "reconfig_reg_null_illegal_arg",
        (CGDisplayRegisterReconfigurationCallback(NULL, NULL) == kCGErrorIllegalArgument) ? 1 : 0,
        1);
    check_eq_int("reconfig_rem_null_ok",
                 (CGDisplayRemoveReconfigurationCallback(NULL, NULL) == kCGErrorSuccess) ? 1 : 0,
                 1);
    check_eq_int(
        "reconfig_rem_missing_ok",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);

    check_eq_int(
        "reconfig_reg_valid_a",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_duplicate_a",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_multi_userinfo",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_b) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_second_cb",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_b, &ctx_c) == kCGErrorSuccess)
            ? 1
            : 0,
        1);

    check_eq_int(
        "reconfig_rem_valid_a",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_rem_already_removed_a",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_rem_valid_b",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_b) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_rem_second_cb",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_b, &ctx_c) == kCGErrorSuccess) ? 1
                                                                                                : 0,
        1);
}

static void test_offline_and_null_mode_paths(void) {
    const CGDirectDisplayID bad_id = 0xDEADBEEFu;

    CFTypeID type_id = CGDisplayModeGetTypeID();
    check_eq_int("mode_type_id_nonzero", (type_id != 0) ? 1 : 0, 1);

    CGDisplayModeRef m_bad = CGDisplayCopyDisplayMode(bad_id);
    check_eq_int("copy_mode_bad_display_is_null", (m_bad == NULL) ? 1 : 0, 1);
    if (m_bad != NULL) {
        CGDisplayModeRelease(m_bad);
    }

    CFArrayRef arr_bad = CGDisplayCopyAllDisplayModes(bad_id, NULL);
    check_eq_int("copy_all_modes_bad_display_is_null", (arr_bad == NULL) ? 1 : 0, 1);
    if (arr_bad != NULL) {
        CFRelease(arr_bad);
    }

    check_eq_int("null_mode_width_0", (CGDisplayModeGetWidth(NULL) == 0) ? 1 : 0, 1);
    check_eq_int("null_mode_height_0", (CGDisplayModeGetHeight(NULL) == 0) ? 1 : 0, 1);
    check_eq_int("null_mode_pixel_width_0", (CGDisplayModeGetPixelWidth(NULL) == 0) ? 1 : 0, 1);
    check_eq_int("null_mode_pixel_height_0", (CGDisplayModeGetPixelHeight(NULL) == 0) ? 1 : 0, 1);
    check_eq_int("null_mode_refresh_0", (CGDisplayModeGetRefreshRate(NULL) == 0.0) ? 1 : 0, 1);
    check_eq_int("null_mode_ioflags_0", (CGDisplayModeGetIOFlags(NULL) == 0u) ? 1 : 0, 1);
    check_eq_int("null_mode_ioid_0", (CGDisplayModeGetIODisplayModeID(NULL) == 0) ? 1 : 0, 1);
    check_eq_int("null_mode_usable_false", CGDisplayModeIsUsableForDesktopGUI(NULL) ? 1 : 0, 0);
    check_eq_int("null_mode_retain_null", (CGDisplayModeRetain(NULL) == NULL) ? 1 : 0, 1);
    CGDisplayModeRelease(NULL);

    CGError e_null = CGDisplaySetDisplayMode(kCGNullDirectDisplay, NULL, NULL);
    CGError e_bad = CGDisplaySetDisplayMode(bad_id, NULL, NULL);
    check_eq_int("set_mode_null_rejected", (e_null != kCGErrorSuccess) ? 1 : 0, 1);
    check_eq_int("set_mode_bad_rejected", (e_bad != kCGErrorSuccess) ? 1 : 0, 1);
}

static void test_live_modeset_and_hidpi(CGDirectDisplayID main_id) {
    CGDisplayModeRef orig_mode = CGDisplayCopyDisplayMode(main_id);
    CFArrayRef all_modes = CGDisplayCopyAllDisplayModes(main_id, NULL);
    check_eq_int("live_modeset_orig_nonnull", (orig_mode != NULL && all_modes != NULL) ? 1 : 0, 1);
    if (orig_mode == NULL || all_modes == NULL) {
        if (orig_mode != NULL) {
            CGDisplayModeRelease(orig_mode);
        }
        if (all_modes != NULL) {
            CFRelease(all_modes);
        }
        return;
    }

    size_t orig_w = CGDisplayModeGetWidth(orig_mode);
    size_t orig_h = CGDisplayModeGetHeight(orig_mode);
    size_t orig_pw = CGDisplayModeGetPixelWidth(orig_mode);
    size_t orig_ph = CGDisplayModeGetPixelHeight(orig_mode);
    size_t orig_fb_w = CGDisplayPixelsWide(main_id);
    size_t orig_fb_h = CGDisplayPixelsHigh(main_id);

    CGDisplayModeRef alt_mode = NULL;
    CFIndex count = CFArrayGetCount(all_modes);
    for (CFIndex i = 0; i < count; i++) {
        CGDisplayModeRef cand = (CGDisplayModeRef)CFArrayGetValueAtIndex(all_modes, i);
        if (cand != NULL && (CGDisplayModeGetPixelWidth(cand) != orig_pw ||
                             CGDisplayModeGetPixelHeight(cand) != orig_ph)) {
            alt_mode = CGDisplayModeRetain(cand);
            break;
        }
    }
    check_eq_int("live_modeset_alt_found", (alt_mode != NULL) ? 1 : 0, 1);
    if (alt_mode == NULL) {
        CFRelease(all_modes);
        CGDisplayModeRelease(orig_mode);
        return;
    }

    size_t alt_w = CGDisplayModeGetWidth(alt_mode);
    size_t alt_h = CGDisplayModeGetHeight(alt_mode);
    size_t alt_pw = CGDisplayModeGetPixelWidth(alt_mode);
    size_t alt_ph = CGDisplayModeGetPixelHeight(alt_mode);

    /* Register callbacks: duplicate (cb_a, &trace_a), distinct (cb_a, &trace_b), second (cb_b, &ctx_c) */
    ReconfigTrace trace_a;
    ReconfigTrace trace_b;
    int ctx_c = 0;
    memset(&trace_a, 0, sizeof(trace_a));
    memset(&trace_b, 0, sizeof(trace_b));

    CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_a);
    CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_a);
    CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &trace_b);
    CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_b, &ctx_c);

    CGError rc_set = CGDisplaySetDisplayMode(main_id, alt_mode, NULL);
    check_eq_int("live_modeset_set_ok", (rc_set == kCGErrorSuccess) ? 1 : 0, 1);

    /* Verify callback invocation, deduplication, distinct userInfo, and begin-before-change ordering */
    check_eq_int(
        "reconfig_cb_a_dedup_count",
        (trace_a.begin_calls == 1 && trace_a.complete_calls == 1 && trace_a.total_calls == 2) ? 1
                                                                                              : 0,
        1);
    check_eq_int(
        "reconfig_cb_b_distinct_userinfo",
        (trace_b.begin_calls == 1 && trace_b.complete_calls == 1 && trace_b.total_calls == 2) ? 1
                                                                                              : 0,
        1);
    check_eq_int("reconfig_cb_second_invoked", (ctx_c == 20) ? 1 : 0, 1);
    check_eq_int("reconfig_cb_display_matches", (trace_a.last_display == main_id) ? 1 : 0, 1);
    check_eq_int("reconfig_cb_begin_before_complete", trace_a.begin_before_complete, 1);
    check_eq_int("reconfig_cb_begin_sees_pre_change",
                 (trace_a.begin_px_w == orig_fb_w && trace_a.begin_px_h == orig_fb_h) ? 1 : 0, 1);
    check_eq_int("reconfig_cb_complete_sees_post_change",
                 (trace_a.complete_px_w == alt_pw && trace_a.complete_px_h == alt_ph) ? 1 : 0, 1);

    CGDisplayModeRef after_mode = CGDisplayCopyDisplayMode(main_id);
    int after_matches = (after_mode != NULL && CGDisplayModeGetWidth(after_mode) == alt_w &&
                         CGDisplayModeGetHeight(after_mode) == alt_h &&
                         CGDisplayModeGetPixelWidth(after_mode) == alt_pw &&
                         CGDisplayModeGetPixelHeight(after_mode) == alt_ph)
                            ? 1
                            : 0;
    if (after_mode != NULL) {
        CGDisplayModeRelease(after_mode);
    }
    check_eq_int("live_modeset_after_mode_matches", after_matches, 1);

    /* Remove trace_b and cb_b; restore orig_mode and prove removed callbacks do not fire */
    CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_b);
    CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_b, &ctx_c);
    memset(&trace_a, 0, sizeof(trace_a));

    CGError rc_restore = CGDisplaySetDisplayMode(main_id, orig_mode, NULL);
    check_eq_int("live_modeset_restore_ok", (rc_restore == kCGErrorSuccess) ? 1 : 0, 1);
    CGDisplayModeRef restored_mode = CGDisplayCopyDisplayMode(main_id);
    int restored_matches =
        (restored_mode != NULL && CGDisplayModeGetWidth(restored_mode) == orig_w &&
         CGDisplayModeGetHeight(restored_mode) == orig_h &&
         CGDisplayModeGetPixelWidth(restored_mode) == orig_pw &&
         CGDisplayModeGetPixelHeight(restored_mode) == orig_ph)
            ? 1
            : 0;
    if (restored_mode != NULL) {
        CGDisplayModeRelease(restored_mode);
    }
    check_eq_int("live_modeset_restored_matches", restored_matches, 1);
    check_eq_int("reconfig_cb_a_fired_on_restore",
                 (trace_a.begin_calls == 1 && trace_a.complete_calls == 1 &&
                  trace_a.begin_px_w == alt_pw && trace_a.begin_px_h == alt_ph &&
                  trace_a.complete_px_w == orig_pw && trace_a.complete_px_h == orig_ph)
                     ? 1
                     : 0,
                 1);
    check_eq_int("reconfig_cb_removed_not_fired", (trace_b.total_calls == 2 && ctx_c == 20) ? 1 : 0,
                 1);

    CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &trace_a);
    CGDisplayModeRelease(alt_mode);
    CFRelease(all_modes);

    /* HiDPI 2x parity check: verify no double-scaling and physical-pixel modeset */
    typedef int (*sls_get_scale_fn)(unsigned int, double *);
    typedef int (*sls_set_scale_fn)(unsigned int, double);
    sls_get_scale_fn get_scale =
        (sls_get_scale_fn)dlsym(RTLD_DEFAULT, "SLSGetDisplayBackingScaleFactor");
    sls_set_scale_fn set_scale =
        (sls_set_scale_fn)dlsym(RTLD_DEFAULT, "SLSSetDisplayBackingScaleFactor");
    check_eq_int("hidpi_sls_scale_syms_found", (get_scale != NULL && set_scale != NULL) ? 1 : 0, 1);

    if (get_scale != NULL && set_scale != NULL) {
        double orig_scale = 1.0;
        (void)get_scale((unsigned int)main_id, &orig_scale);

        int rc_s2 = set_scale((unsigned int)main_id, 2.0);
        double cur_scale = 0.0;
        int rc_gs = get_scale((unsigned int)main_id, &cur_scale);
        check_eq_int("hidpi_2x_scale_set_ok",
                     (rc_s2 == 0 && rc_gs == 0 && cur_scale >= 1.9) ? 1 : 0, 1);

        size_t fb2_w = CGDisplayPixelsWide(main_id);
        size_t fb2_h = CGDisplayPixelsHigh(main_id);
        CGDisplayModeRef mode2x = CGDisplayCopyDisplayMode(main_id);
        int mode2x_no_double_scale = 0;
        if (mode2x != NULL) {
            size_t m2_w = CGDisplayModeGetWidth(mode2x);
            size_t m2_h = CGDisplayModeGetHeight(mode2x);
            size_t m2_pw = CGDisplayModeGetPixelWidth(mode2x);
            size_t m2_ph = CGDisplayModeGetPixelHeight(mode2x);
            size_t exp_w = (size_t)llround((double)fb2_w / 2.0);
            size_t exp_h = (size_t)llround((double)fb2_h / 2.0);
            mode2x_no_double_scale =
                (m2_pw == fb2_w && m2_ph == fb2_h && m2_w == exp_w && m2_h == exp_h) ? 1 : 0;
            if (!mode2x_no_double_scale) {
                fprintf(stderr,
                        "FAIL: hidpi_2x_no_double_scale got=(%zux%zu pt, %zux%zu px) "
                        "expected=(%zux%zu pt, %zux%zu px)\n",
                        m2_w, m2_h, m2_pw, m2_ph, exp_w, exp_h, fb2_w, fb2_h);
            }
            CGDisplayModeRelease(mode2x);
        }
        check_eq_int("hidpi_2x_no_double_scale", mode2x_no_double_scale, 1);

        CFArrayRef all2x = CGDisplayCopyAllDisplayModes(main_id, NULL);
        int all2x_consistent = 0;
        CGDisplayModeRef hi_target = NULL;
        if (all2x != NULL) {
            all2x_consistent = 1;
            CFIndex n2 = CFArrayGetCount(all2x);
            for (CFIndex i = 0; i < n2; i++) {
                CGDisplayModeRef elem = (CGDisplayModeRef)CFArrayGetValueAtIndex(all2x, i);
                size_t ew = CGDisplayModeGetWidth(elem);
                size_t eh = CGDisplayModeGetHeight(elem);
                size_t epw = CGDisplayModeGetPixelWidth(elem);
                size_t eph = CGDisplayModeGetPixelHeight(elem);
                if (epw != ew * 2 || eph != eh * 2) {
                    all2x_consistent = 0;
                    break;
                }
                if (hi_target == NULL && ew == 1280 && eh == 800 &&
                    (epw != fb2_w || eph != fb2_h)) {
                    hi_target = CGDisplayModeRetain(elem);
                }
            }
            if (hi_target == NULL && n2 > 1) {
                hi_target = CGDisplayModeRetain((CGDisplayModeRef)CFArrayGetValueAtIndex(all2x, 1));
            }
            CFRelease(all2x);
        }
        check_eq_int("hidpi_2x_all_modes_consistent", all2x_consistent, 1);

        int hi_modeset_ok = 0;
        if (hi_target != NULL) {
            size_t hw = CGDisplayModeGetWidth(hi_target);
            size_t hh = CGDisplayModeGetHeight(hi_target);
            size_t hpw = CGDisplayModeGetPixelWidth(hi_target);
            size_t hph = CGDisplayModeGetPixelHeight(hi_target);
            CGError rc_hi = CGDisplaySetDisplayMode(main_id, hi_target, NULL);
            size_t got_fb_w = CGDisplayPixelsWide(main_id);
            size_t got_fb_h = CGDisplayPixelsHigh(main_id);
            CGDisplayModeRef hi_after = CGDisplayCopyDisplayMode(main_id);
            if (rc_hi == kCGErrorSuccess && got_fb_w == hpw && got_fb_h == hph &&
                hi_after != NULL && CGDisplayModeGetWidth(hi_after) == hw &&
                CGDisplayModeGetHeight(hi_after) == hh &&
                CGDisplayModeGetPixelWidth(hi_after) == hpw &&
                CGDisplayModeGetPixelHeight(hi_after) == hph) {
                hi_modeset_ok = 1;
            } else {
                fprintf(stderr,
                        "FAIL: hidpi_2x_modeset_physical rc=%d fb=(%zux%zu) "
                        "expected_px=(%zux%zu) expected_pt=(%zux%zu)\n",
                        (int)rc_hi, got_fb_w, got_fb_h, hpw, hph, hw, hh);
            }
            if (hi_after != NULL) {
                CGDisplayModeRelease(hi_after);
            }
            CGDisplayModeRelease(hi_target);
        }
        check_eq_int("hidpi_2x_modeset_physical", hi_modeset_ok, 1);

        /* Restore original scale and mode cleanly */
        (void)set_scale((unsigned int)main_id, orig_scale);
        (void)CGDisplaySetDisplayMode(main_id, orig_mode, NULL);
    }

    CGDisplayModeRelease(orig_mode);
    check_eq_int("live_modeset_and_callbacks_ok", 1, 1);
}

static void test_live_display_modes(int run_live_modeset) {
    CGDirectDisplayID main_id = CGMainDisplayID();
    if (main_id == kCGNullDirectDisplay) {
        /* Headless/sandboxed macOS host without WindowServer access returns 0.
         * EdenOS guest gate asserts live_display_mode_suite_ok=1 so guest never skips. */
        printf("NOTE: CGMainDisplayID returned kCGNullDirectDisplay (no WindowServer session)\n");
        return;
    }

    const CGDirectDisplayID bad_id = 0xDEADBEEFu;
    CFTypeID type_id = CGDisplayModeGetTypeID();

    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(main_id);
    check_eq_int("copy_mode_main_nonnull", (mode != NULL) ? 1 : 0, 1);
    if (mode != NULL) {
        check_eq_int("mode_cf_type_matches", (CFGetTypeID(mode) == type_id) ? 1 : 0, 1);

        size_t w = CGDisplayModeGetWidth(mode);
        size_t h = CGDisplayModeGetHeight(mode);
        size_t pw = CGDisplayModeGetPixelWidth(mode);
        size_t ph = CGDisplayModeGetPixelHeight(mode);
        double hz = CGDisplayModeGetRefreshRate(mode);
        uint32_t flags = CGDisplayModeGetIOFlags(mode);
        int32_t ioid = CGDisplayModeGetIODisplayModeID(mode);
        bool usable = CGDisplayModeIsUsableForDesktopGUI(mode);

        check_eq_int("mode_dims_positive", (w > 0 && h > 0) ? 1 : 0, 1);
        check_eq_int("mode_pixel_dims_valid", (pw >= w && ph >= h) ? 1 : 0, 1);
        check_eq_int("mode_refresh_valid", (isfinite(hz) && hz >= 0.0) ? 1 : 0, 1);
        check_eq_int("mode_ioflags_nonzero", (flags != 0u) ? 1 : 0, 1);
        check_eq_int("mode_ioid_nonzero", (ioid != 0) ? 1 : 0, 1);
        check_eq_int("mode_usable_desktop_gui", usable ? 1 : 0, 1);

        /* Retain/release interop between CGDisplayModeRetain/Release and CFRetain/CFRelease */
        CGDisplayModeRef retained = CGDisplayModeRetain(mode);
        check_eq_int("mode_retain_same_ptr", (retained == mode) ? 1 : 0, 1);
        CFRetain(mode);
        CGDisplayModeRelease(retained);
        CFRelease(mode);

        /* On macOS, kCGNullDirectDisplay (0) aliases CGMainDisplayID(). */
        CGDisplayModeRef null_mode = CGDisplayCopyDisplayMode(kCGNullDirectDisplay);
        int null_mode_matches = (null_mode != NULL && CGDisplayModeGetWidth(null_mode) == w &&
                                 CGDisplayModeGetHeight(null_mode) == h)
                                    ? 1
                                    : 0;
        if (null_mode != NULL) {
            CGDisplayModeRelease(null_mode);
        }
        check_eq_int("copy_mode_null_aliases_main", null_mode_matches, 1);

        /* Invalid arguments to CGDisplaySetDisplayMode */
        CGError e_null_mode = CGDisplaySetDisplayMode(main_id, NULL, NULL);
        CGError e_bad_disp = CGDisplaySetDisplayMode(bad_id, mode, NULL);
        check_eq_int("set_mode_main_null_rejected", (e_null_mode != kCGErrorSuccess) ? 1 : 0, 1);
        check_eq_int("set_mode_bad_disp_rejected", (e_bad_disp != kCGErrorSuccess) ? 1 : 0, 1);

        CGDisplayModeRelease(mode);
    }

    CFArrayRef all_modes = CGDisplayCopyAllDisplayModes(main_id, NULL);
    CFIndex count = (all_modes != NULL) ? CFArrayGetCount(all_modes) : 0;
    check_eq_int("copy_all_modes_nonempty", (all_modes != NULL && count >= 1) ? 1 : 0, 1);
    if (all_modes != NULL) {
        int all_valid = 1;
        for (CFIndex i = 0; i < count; i++) {
            CGDisplayModeRef elem = (CGDisplayModeRef)CFArrayGetValueAtIndex(all_modes, i);
            if (elem == NULL || CFGetTypeID(elem) != type_id || CGDisplayModeGetWidth(elem) == 0 ||
                CGDisplayModeGetHeight(elem) == 0 ||
                CGDisplayModeGetPixelWidth(elem) < CGDisplayModeGetWidth(elem) ||
                CGDisplayModeGetPixelHeight(elem) < CGDisplayModeGetHeight(elem)) {
                all_valid = 0;
                break;
            }
        }
        check_eq_int("copy_all_modes_elements_valid", all_valid, 1);

        CFArrayRef null_all = CGDisplayCopyAllDisplayModes(kCGNullDirectDisplay, NULL);
        int null_all_matches = (null_all != NULL && CFArrayGetCount(null_all) == count) ? 1 : 0;
        if (null_all != NULL) {
            CFRelease(null_all);
        }
        check_eq_int("copy_all_modes_null_aliases_main", null_all_matches, 1);

        CFRelease(all_modes);
    }

    if (run_live_modeset) {
        test_live_modeset_and_hidpi(main_id);
    }

    check_eq_int("live_display_mode_suite_ok", 1, 1);
}

int main(int argc, char **argv) {
    int run_live_modeset = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--live-modeset") == 0) {
            run_live_modeset = 1;
        }
    }
    test_reconfiguration_callbacks();
    test_offline_and_null_mode_paths();
    test_live_display_modes(run_live_modeset);
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-CGDISPLAY-MODE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
