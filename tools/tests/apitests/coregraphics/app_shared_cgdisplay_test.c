/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_cgdisplay_test.c
 * Differential parity probe for APP-SHARED-CGDISPLAY-1:
 *   SkyLight-backed CGDirectDisplay query APIs needed by Firefox, VSCodium,
 *   and iTerm2:
 *     - CGGetDisplaysWithPoint / CGGetDisplaysWithRect
 *     - CGGetDisplaysWithOpenGLDisplayMask / CGOpenGLDisplayMaskToDisplayID
 *       / CGDisplayIDToOpenGLDisplayMask
 *     - CGDisplayMirrorsDisplay / CGDisplayPrimaryDisplay / CGDisplayRotation
 *     - CGDisplayScreenSize / CGDisplayCopyColorSpace / CGDisplayIsBuiltin
 *     - CGDisplayVendorNumber / CGDisplayModelNumber / CGDisplaySerialNumber
 *       / CGDisplayUnitNumber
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

static bool list_contains(const CGDirectDisplayID *list, uint32_t count, CGDirectDisplayID target) {
    for (uint32_t i = 0; i < count; i++) {
        if (list[i] == target) {
            return true;
        }
    }
    return false;
}

static void test_offline_and_error_paths(void) {
    const CGDirectDisplayID bad_id = 0xDEADBEEFu;

    check_eq_int("mask_bad_display_is_0", (CGDisplayIDToOpenGLDisplayMask(bad_id) == 0u) ? 1 : 0,
                 1);
    check_eq_int("mask_to_id_zero_is_null",
                 (CGOpenGLDisplayMaskToDisplayID(0u) == kCGNullDirectDisplay) ? 1 : 0, 1);
    check_eq_int("mask_to_id_highbit_is_null",
                 (CGOpenGLDisplayMaskToDisplayID(0x80000000u) == kCGNullDirectDisplay) ? 1 : 0, 1);

    CGSize sz_bad = CGDisplayScreenSize(bad_id);
    check_eq_int("screen_size_bad_is_zero", (sz_bad.width == 0.0 && sz_bad.height == 0.0) ? 1 : 0,
                 1);

    double rot_bad = CGDisplayRotation(bad_id);
    check_eq_int("rotation_bad_is_zero", (rot_bad == 0.0) ? 1 : 0, 1);

    uint32_t cnt = 99u;
    CGDirectDisplayID out[8];
    CGError err = CGGetDisplaysWithOpenGLDisplayMask(0u, 8u, out, &cnt);
    check_eq_int("with_mask_zero_ok", (err == kCGErrorSuccess && cnt == 0u) ? 1 : 0, 1);

    cnt = 99u;
    err = CGGetDisplaysWithRect(CGRectNull, 8u, out, &cnt);
    check_eq_int("with_rect_null_ok", (err == kCGErrorSuccess && cnt == 0u) ? 1 : 0, 1);

    /* Host macOS returns kCGErrorSuccess (0) when matchingDisplayCount == NULL. */
    CGError e_pt = CGGetDisplaysWithPoint(CGPointMake(0.0, 0.0), 8u, out, NULL);
    CGError e_rc = CGGetDisplaysWithRect(CGRectMake(0.0, 0.0, 10.0, 10.0), 8u, out, NULL);
    CGError e_mk = CGGetDisplaysWithOpenGLDisplayMask(1u, 8u, out, NULL);
    check_eq_int("with_point_null_count_err", (int)e_pt, (int)kCGErrorSuccess);
    check_eq_int("with_rect_null_count_err", (int)e_rc, (int)kCGErrorSuccess);
    check_eq_int("with_mask_null_count_err", (int)e_mk, (int)kCGErrorSuccess);

    /* Host macOS returns 0xFFFFFFFFu (UINT32_MAX) for invalid/offline display IDs. */
    check_eq_int("vendor_bad_is_sentinel", (CGDisplayVendorNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0,
                 1);
    check_eq_int("model_bad_is_sentinel", (CGDisplayModelNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("serial_bad_is_sentinel", (CGDisplaySerialNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0,
                 1);
    check_eq_int("unit_bad_is_sentinel", (CGDisplayUnitNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("primary_display_bad_is_sentinel",
                 (CGDisplayPrimaryDisplay(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);

    CGColorSpaceRef cs_bad = CGDisplayCopyColorSpace(bad_id);
    int cs_bad_rgb = (cs_bad != NULL && CGColorSpaceGetModel(cs_bad) == kCGColorSpaceModelRGB &&
                      CGColorSpaceGetNumberOfComponents(cs_bad) == 3)
                         ? 1
                         : 0;
    if (cs_bad != NULL) {
        CFRelease(cs_bad);
    }
    check_eq_int("colorspace_bad_rgb", cs_bad_rgb, 1);
}

static void test_live_display_queries(void) {
    CGDirectDisplayID main_id = CGMainDisplayID();
    if (main_id == kCGNullDirectDisplay) {
        /* Headless/sandboxed macOS host without WindowServer access returns 0.
         * EdenOS guest gate asserts live_display_suite_ok=1 so guest never skips. */
        printf("NOTE: CGMainDisplayID returned kCGNullDirectDisplay (no WindowServer session)\n");
        return;
    }

    const CGDirectDisplayID bad_id = 0xDEADBEEFu;

    check_eq_int("main_display_online", CGDisplayIsOnline(main_id) ? 1 : 0, 1);
    check_eq_int("main_display_active", CGDisplayIsActive(main_id) ? 1 : 0, 1);
    check_eq_int("main_display_is_main", CGDisplayIsMain(main_id) ? 1 : 0, 1);

    CGRect bounds = CGDisplayBounds(main_id);
    int bounds_ok = (bounds.size.width > 0.0 && bounds.size.height > 0.0) ? 1 : 0;
    check_eq_int("main_display_bounds_positive", bounds_ok, 1);

    /* OpenGL display mask round-trip, kCGNullDirectDisplay aliasing & multibit mask */
    CGOpenGLDisplayMask mask = CGDisplayIDToOpenGLDisplayMask(main_id);
    int mask_single_bit = (mask != 0u && (mask & (mask - 1u)) == 0u) ? 1 : 0;
    check_eq_int("main_opengl_mask_single_bit", mask_single_bit, 1);
    check_eq_int("opengl_mask_roundtrip", (CGOpenGLDisplayMaskToDisplayID(mask) == main_id) ? 1 : 0,
                 1);
    check_eq_int("mask_null_aliases_main",
                 (CGDisplayIDToOpenGLDisplayMask(kCGNullDirectDisplay) == mask) ? 1 : 0, 1);
    check_eq_int("mask_to_id_multibit_matches_main",
                 (CGOpenGLDisplayMaskToDisplayID(0x3u) == main_id) ? 1 : 0, 1);

    uint32_t cnt = 0u;
    CGDirectDisplayID list[16];
    CGError err = CGGetDisplaysWithOpenGLDisplayMask(mask, 0u, NULL, &cnt);
    check_eq_int("with_mask_max0_count", (err == kCGErrorSuccess && cnt == 1u) ? 1 : 0, 1);

    cnt = 0u;
    err = CGGetDisplaysWithOpenGLDisplayMask(mask, 16u, list, &cnt);
    check_eq_int("with_mask_matches_main",
                 (err == kCGErrorSuccess && cnt == 1u && list[0] == main_id) ? 1 : 0, 1);

    cnt = 0u;
    err = CGGetDisplaysWithOpenGLDisplayMask(0xFFFFFFFFu, 16u, list, &cnt);
    check_eq_int("with_mask_all_contains_main",
                 (err == kCGErrorSuccess && cnt >= 1u && list_contains(list, cnt, main_id)) ? 1 : 0,
                 1);

    /* CGGetDisplaysWithPoint */
    CGPoint inside_pt = CGPointMake(bounds.origin.x + bounds.size.width * 0.5,
                                    bounds.origin.y + bounds.size.height * 0.5);
    CGPoint outside_pt = CGPointMake(bounds.origin.x - 100000.0, bounds.origin.y - 100000.0);

    cnt = 0u;
    err = CGGetDisplaysWithPoint(inside_pt, 0u, NULL, &cnt);
    check_eq_int("with_point_inside_max0", (err == kCGErrorSuccess && cnt >= 1u) ? 1 : 0, 1);

    cnt = 0u;
    err = CGGetDisplaysWithPoint(inside_pt, 16u, list, &cnt);
    check_eq_int("with_point_inside_matches_main",
                 (err == kCGErrorSuccess && cnt >= 1u && list_contains(list, cnt, main_id)) ? 1 : 0,
                 1);

    cnt = 99u;
    err = CGGetDisplaysWithPoint(outside_pt, 16u, list, &cnt);
    check_eq_int("with_point_outside_zero", (err == kCGErrorSuccess && cnt == 0u) ? 1 : 0, 1);

    /* CGGetDisplaysWithRect */
    CGRect inside_rect = CGRectMake(bounds.origin.x + 1.0, bounds.origin.y + 1.0, 16.0, 16.0);
    CGRect outside_rect =
        CGRectMake(bounds.origin.x - 100000.0, bounds.origin.y - 100000.0, 16.0, 16.0);
    CGRect zero_rect = CGRectMake(bounds.origin.x + 1.0, bounds.origin.y + 1.0, 0.0, 0.0);

    cnt = 0u;
    err = CGGetDisplaysWithRect(inside_rect, 0u, NULL, &cnt);
    check_eq_int("with_rect_inside_max0", (err == kCGErrorSuccess && cnt >= 1u) ? 1 : 0, 1);

    cnt = 0u;
    err = CGGetDisplaysWithRect(inside_rect, 16u, list, &cnt);
    check_eq_int("with_rect_inside_matches_main",
                 (err == kCGErrorSuccess && cnt >= 1u && list_contains(list, cnt, main_id)) ? 1 : 0,
                 1);

    cnt = 99u;
    err = CGGetDisplaysWithRect(outside_rect, 16u, list, &cnt);
    check_eq_int("with_rect_outside_zero", (err == kCGErrorSuccess && cnt == 0u) ? 1 : 0, 1);

    cnt = 0u;
    err = CGGetDisplaysWithRect(zero_rect, 16u, list, &cnt);
    check_eq_int("with_rect_zero_size_matches_main",
                 (err == kCGErrorSuccess && cnt >= 1u && list_contains(list, cnt, main_id)) ? 1 : 0,
                 1);

    /* Physical screen size in mm (kCGNullDirectDisplay aliases main_id when live) */
    CGSize screen_mm = CGDisplayScreenSize(main_id);
    int screen_mm_ok =
        (isfinite(screen_mm.width) && isfinite(screen_mm.height) && screen_mm.width > 10.0 &&
         screen_mm.height > 10.0 && screen_mm.width < 10000.0 && screen_mm.height < 10000.0)
            ? 1
            : 0;
    check_eq_int("screen_size_main_valid_mm", screen_mm_ok, 1);

    CGSize screen_null = CGDisplayScreenSize(kCGNullDirectDisplay);
    int screen_null_ok =
        (screen_null.width == screen_mm.width && screen_null.height == screen_mm.height) ? 1 : 0;
    check_eq_int("screen_size_null_aliases_main", screen_null_ok, 1);

    /* Mirror / primary / rotation / state */
    check_eq_int("mirrors_display_main_null",
                 (CGDisplayMirrorsDisplay(main_id) == kCGNullDirectDisplay) ? 1 : 0, 1);
    check_eq_int("primary_display_main_self", (CGDisplayPrimaryDisplay(main_id) == main_id) ? 1 : 0,
                 1);
    check_eq_int("primary_display_null_is_null",
                 (CGDisplayPrimaryDisplay(kCGNullDirectDisplay) == kCGNullDirectDisplay) ? 1 : 0,
                 1);
    check_eq_int("live_primary_display_bad_is_sentinel",
                 (CGDisplayPrimaryDisplay(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);

    double rot = CGDisplayRotation(main_id);
    check_eq_int("rotation_main_finite", (isfinite(rot) && rot >= 0.0 && rot < 360.0) ? 1 : 0, 1);

    boolean_t builtin = CGDisplayIsBuiltin(main_id);
    check_eq_int("builtin_bool_valid", (builtin == 0 || builtin == 1) ? 1 : 0, 1);
    check_eq_int("asleep_main_false", CGDisplayIsAsleep(main_id) ? 1 : 0, 0);

    /* Vendor / Model / Serial / Unit numbers (0 aliases main_id when live; bad_id -> 0xFFFFFFFFu) */
    uint32_t vendor = CGDisplayVendorNumber(main_id);
    uint32_t model = CGDisplayModelNumber(main_id);
    uint32_t serial = CGDisplaySerialNumber(main_id);
    uint32_t unit = CGDisplayUnitNumber(main_id);
    check_eq_int("vendor_main_not_sentinel", (vendor != 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("model_main_not_sentinel", (model != 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("serial_main_not_sentinel", (serial != 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("unit_main_not_sentinel", (unit != 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("vendor_null_aliases_main",
                 (CGDisplayVendorNumber(kCGNullDirectDisplay) == vendor) ? 1 : 0, 1);
    check_eq_int("model_null_aliases_main",
                 (CGDisplayModelNumber(kCGNullDirectDisplay) == model) ? 1 : 0, 1);
    check_eq_int("serial_null_aliases_main",
                 (CGDisplaySerialNumber(kCGNullDirectDisplay) == serial) ? 1 : 0, 1);
    check_eq_int("unit_null_aliases_main",
                 (CGDisplayUnitNumber(kCGNullDirectDisplay) == unit) ? 1 : 0, 1);
    check_eq_int("live_vendor_bad_is_sentinel",
                 (CGDisplayVendorNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("live_model_bad_is_sentinel",
                 (CGDisplayModelNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("live_serial_bad_is_sentinel",
                 (CGDisplaySerialNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0, 1);
    check_eq_int("live_unit_bad_is_sentinel", (CGDisplayUnitNumber(bad_id) == 0xFFFFFFFFu) ? 1 : 0,
                 1);

    /* ColorSpace: valid RGB for both online display and invalid display fallback */
    CGColorSpaceRef cs = CGDisplayCopyColorSpace(main_id);
    int cs_ok = (cs != NULL && CGColorSpaceGetModel(cs) == kCGColorSpaceModelRGB &&
                 CGColorSpaceGetNumberOfComponents(cs) == 3)
                    ? 1
                    : 0;
    if (cs != NULL) {
        CFRelease(cs);
    }
    check_eq_int("colorspace_main_rgb", cs_ok, 1);

    CGColorSpaceRef cs_bad = CGDisplayCopyColorSpace(bad_id);
    int cs_bad_rgb = (cs_bad != NULL && CGColorSpaceGetModel(cs_bad) == kCGColorSpaceModelRGB &&
                      CGColorSpaceGetNumberOfComponents(cs_bad) == 3)
                         ? 1
                         : 0;
    if (cs_bad != NULL) {
        CFRelease(cs_bad);
    }
    check_eq_int("live_colorspace_bad_rgb", cs_bad_rgb, 1);

    check_eq_int("live_display_suite_ok", 1, 1);
}

int main(void) {
    test_offline_and_error_paths();
    test_live_display_queries();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-CGDISPLAY-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
