/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_cgdisplay_mode_test.c
 * Differential parity probe for APP-SHARED-CGDISPLAY-2:
 *   SkyLight-backed CGDisplayMode lifecycle/accessors and display
 *   reconfiguration callback registry needed by VSCodium, iTerm2, and Firefox:
 *     - CGDisplayCopyDisplayMode / CGDisplayCopyAllDisplayModes
 *     - CGDisplaySetDisplayMode
 *     - CGDisplayModeGetTypeID / CFGetTypeID / CGDisplayModeRetain / Release
 *     - CGDisplayModeGetWidth / Height / PixelWidth / PixelHeight
 *     - CGDisplayModeGetRefreshRate / IOFlags / IODisplayModeID
 *     - CGDisplayModeIsUsableForDesktopGUI
 *     - CGDisplayRegisterReconfigurationCallback / RemoveReconfigurationCallback
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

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

static void test_reconfig_cb_a(CGDirectDisplayID display, CGDisplayChangeSummaryFlags flags,
                               void *userInfo) {
    (void)display;
    (void)flags;
    if (userInfo != NULL) {
        int *counter = (int *)userInfo;
        (*counter)++;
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
    int ctx_a = 0;
    int ctx_b = 0;

    check_eq_int(
        "reconfig_reg_null_illegal_arg",
        (CGDisplayRegisterReconfigurationCallback(NULL, NULL) == kCGErrorIllegalArgument) ? 1 : 0,
        1);
    check_eq_int("reconfig_rem_null_ok",
                 (CGDisplayRemoveReconfigurationCallback(NULL, NULL) == kCGErrorSuccess) ? 1 : 0,
                 1);
    check_eq_int(
        "reconfig_rem_missing_ok",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &ctx_a) == kCGErrorSuccess) ? 1
                                                                                                : 0,
        1);

    check_eq_int(
        "reconfig_reg_valid_a",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &ctx_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_duplicate_a",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &ctx_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_multi_userinfo",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_a, &ctx_b) == kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "reconfig_reg_second_cb",
        (CGDisplayRegisterReconfigurationCallback(test_reconfig_cb_b, &ctx_a) == kCGErrorSuccess)
            ? 1
            : 0,
        1);

    check_eq_int(
        "reconfig_rem_valid_a",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &ctx_a) == kCGErrorSuccess) ? 1
                                                                                                : 0,
        1);
    check_eq_int(
        "reconfig_rem_already_removed_a",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &ctx_a) == kCGErrorSuccess) ? 1
                                                                                                : 0,
        1);
    check_eq_int(
        "reconfig_rem_valid_b",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_a, &ctx_b) == kCGErrorSuccess) ? 1
                                                                                                : 0,
        1);
    check_eq_int(
        "reconfig_rem_second_cb",
        (CGDisplayRemoveReconfigurationCallback(test_reconfig_cb_b, &ctx_a) == kCGErrorSuccess) ? 1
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

static void test_live_display_modes(void) {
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

    check_eq_int("live_display_mode_suite_ok", 1, 1);
}

int main(void) {
    test_reconfiguration_callbacks();
    test_offline_and_null_mode_paths();
    test_live_display_modes();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-CGDISPLAY-MODE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
