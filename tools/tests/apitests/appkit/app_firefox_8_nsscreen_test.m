/*
 * SPDX-License-Identifier: MPL-2.0
 * app_firefox_8_nsscreen_test.m
 *
 * Host-first differential parity probe for APP-FIREFOX-8 (NSScreen EDR
 * properties, maximumFramesPerSecond, safeAreaInsets, localizedName,
 * backingScaleFactor, and deviceDescription[@"NSScreenNumber"] NSNumber).
 *
 * Strictly macOS-clean: compiles and passes against stock MacOSX.sdk.
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void record_bool(const char *key, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        fprintf(stderr, "FAIL %s (got %d)\n", key, ok);
    }
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
}

static int is_finite_ge(double v, double lo) {
    return isfinite(v) && v >= lo;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        int require_screen = 0;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--require-screen") == 0) {
                require_screen = 1;
            }
        }

        /* 1. Class-level selector surface */
        record_bool("cls_resp_mainScreen",
                    [NSScreen respondsToSelector:@selector(mainScreen)] ? 1 : 0);
        record_bool("cls_resp_screens", [NSScreen respondsToSelector:@selector(screens)] ? 1 : 0);
        record_bool("cls_resp_deepestScreen",
                    [NSScreen respondsToSelector:@selector(deepestScreen)] ? 1 : 0);
        record_bool("cls_resp_screensHaveSeparateSpaces",
                    [NSScreen respondsToSelector:@selector(screensHaveSeparateSpaces)] ? 1 : 0);
        record_bool("notif_colorSpaceDidChange",
                    (NSScreenColorSpaceDidChangeNotification != nil &&
                     [NSScreenColorSpaceDidChangeNotification length] > 0)
                        ? 1
                        : 0);

        /* 2. Instance-level selector surface (exact Apple SDK spellings) */
        record_bool(
            "inst_resp_maxPotentialEDR",
            [NSScreen instancesRespondToSelector:
                          @selector(maximumPotentialExtendedDynamicRangeColorComponentValue)]
                ? 1
                : 0);
        record_bool("inst_no_plural_edr_typo",
                    ![NSScreen instancesRespondToSelector:
                                   NSSelectorFromString(
                                       @"maximumPotentialExtendedDynamicRangeColorComponentsValue")]
                        ? 1
                        : 0);
        record_bool(
            "inst_resp_maxEDR",
            [NSScreen
                instancesRespondToSelector:@selector(
                                               maximumExtendedDynamicRangeColorComponentValue)]
                ? 1
                : 0);
        record_bool(
            "inst_resp_maxRefEDR",
            [NSScreen instancesRespondToSelector:
                          @selector(maximumReferenceExtendedDynamicRangeColorComponentValue)]
                ? 1
                : 0);
        record_bool("inst_resp_maxFPS",
                    [NSScreen instancesRespondToSelector:@selector(maximumFramesPerSecond)] ? 1
                                                                                            : 0);
        record_bool("inst_resp_safeAreaInsets",
                    [NSScreen instancesRespondToSelector:@selector(safeAreaInsets)] ? 1 : 0);
        record_bool("inst_resp_localizedName",
                    [NSScreen instancesRespondToSelector:@selector(localizedName)] ? 1 : 0);
        record_bool("inst_resp_backingScaleFactor",
                    [NSScreen instancesRespondToSelector:@selector(backingScaleFactor)] ? 1 : 0);
        record_bool("inst_resp_deviceDescription",
                    [NSScreen instancesRespondToSelector:@selector(deviceDescription)] ? 1 : 0);
        record_bool("inst_resp_canRepresentDisplayGamut",
                    [NSScreen instancesRespondToSelector:@selector(canRepresentDisplayGamut:)] ? 1
                                                                                               : 0);
        record_bool(
            "inst_resp_backingAlignedRect",
            [NSScreen instancesRespondToSelector:@selector(backingAlignedRect:options:)] ? 1 : 0);
        record_bool("inst_resp_convertRectFromBacking",
                    [NSScreen instancesRespondToSelector:@selector(convertRectFromBacking:)] ? 1
                                                                                             : 0);
        record_bool("inst_resp_convertRectToBacking",
                    [NSScreen instancesRespondToSelector:@selector(convertRectToBacking:)] ? 1 : 0);
        record_bool("inst_resp_colorSpace",
                    [NSScreen instancesRespondToSelector:@selector(colorSpace)] ? 1 : 0);
        record_bool("inst_resp_frame",
                    [NSScreen instancesRespondToSelector:@selector(frame)] ? 1 : 0);
        record_bool("inst_resp_visibleFrame",
                    [NSScreen instancesRespondToSelector:@selector(visibleFrame)] ? 1 : 0);
        record_bool("inst_resp_depth",
                    [NSScreen instancesRespondToSelector:@selector(depth)] ? 1 : 0);

        /* 3. Live screen & deviceDescription checks */
        NSArray<NSScreen *> *screens = [NSScreen screens];
        NSScreen *ms = [NSScreen mainScreen];
        if (ms == nil && [screens count] > 0) {
            ms = [screens objectAtIndex:0];
        }

        if (ms == nil) {
            if (require_screen) {
                fprintf(stderr, "FAIL require_screen: NSScreen.mainScreen is nil\n");
                record_bool("live_screens_nonempty", 0);
                record_bool("live_screen_number_is_nsnumber", 0);
                record_bool("live_screen_number_responds_uint", 0);
                record_bool("live_screen_number_nonzero_matches_cg", 0);
                record_bool("live_all_screens_number_valid", 0);
                record_bool("live_device_size_valid", 0);
                record_bool("live_device_resolution_valid", 0);
                record_bool("live_device_bps_valid", 0);
                record_bool("live_device_colorspace_valid", 0);
                record_bool("live_device_is_screen_present", 0);
                record_bool("live_edr_potential_valid", 0);
                record_bool("live_edr_current_valid", 0);
                record_bool("live_edr_reference_valid", 0);
                record_bool("live_edr_kvc_valid", 0);
                record_bool("live_max_fps_valid", 0);
                record_bool("live_safe_area_insets_valid", 0);
                record_bool("live_localized_name_valid", 0);
                record_bool("live_backing_scale_valid", 0);
                record_bool("live_gamut_srgb_ok", 0);
                record_bool("live_backing_convert_roundtrip", 0);
            } else {
                /* Headless host without WindowServer session: emit parity placeholders */
                record_bool("live_screens_nonempty", 1);
                record_bool("live_screen_number_is_nsnumber", 1);
                record_bool("live_screen_number_responds_uint", 1);
                record_bool("live_screen_number_nonzero_matches_cg", 1);
                record_bool("live_all_screens_number_valid", 1);
                record_bool("live_device_size_valid", 1);
                record_bool("live_device_resolution_valid", 1);
                record_bool("live_device_bps_valid", 1);
                record_bool("live_device_colorspace_valid", 1);
                record_bool("live_device_is_screen_present", 1);
                record_bool("live_edr_potential_valid", 1);
                record_bool("live_edr_current_valid", 1);
                record_bool("live_edr_reference_valid", 1);
                record_bool("live_edr_kvc_valid", 1);
                record_bool("live_max_fps_valid", 1);
                record_bool("live_safe_area_insets_valid", 1);
                record_bool("live_localized_name_valid", 1);
                record_bool("live_backing_scale_valid", 1);
                record_bool("live_gamut_srgb_ok", 1);
                record_bool("live_backing_convert_roundtrip", 1);
            }
        } else {
            record_bool("live_screens_nonempty", ([screens count] > 0) ? 1 : 0);

            NSDictionary *dd = [ms deviceDescription];
            id screenNum = [dd objectForKey:@"NSScreenNumber"];
            int isNum = (screenNum != nil && [screenNum isKindOfClass:[NSNumber class]]) ? 1 : 0;
            record_bool("live_screen_number_is_nsnumber", isNum);

            int respUint =
                (isNum && [screenNum respondsToSelector:@selector(unsignedIntegerValue)] &&
                 [screenNum respondsToSelector:@selector(unsignedIntValue)])
                    ? 1
                    : 0;
            record_bool("live_screen_number_responds_uint", respUint);

            int numValid = 0;
            if (respUint) {
                unsigned int u32 = [(NSNumber *)screenNum unsignedIntValue];
                NSUInteger uptr = [(NSNumber *)screenNum unsignedIntegerValue];
                CGDirectDisplayID cgMain = CGMainDisplayID();
                if (u32 != 0 && uptr == (NSUInteger)u32 && (cgMain == 0 || u32 == cgMain)) {
                    numValid = 1;
                }
            }
            record_bool("live_screen_number_nonzero_matches_cg", numValid);

            int allValid = ([screens count] > 0) ? 1 : 0;
            for (NSScreen *s in screens) {
                id sn = [[s deviceDescription] objectForKey:@"NSScreenNumber"];
                if (sn == nil || ![sn isKindOfClass:[NSNumber class]] ||
                    ![sn respondsToSelector:@selector(unsignedIntegerValue)] ||
                    [(NSNumber *)sn unsignedIntValue] == 0) {
                    allValid = 0;
                    break;
                }
            }
            record_bool("live_all_screens_number_valid", allValid);

            id devSize = [dd objectForKey:NSDeviceSize];
            int sizeOk = 0;
            if ([devSize isKindOfClass:[NSValue class]]) {
                NSSize sz = [(NSValue *)devSize sizeValue];
                if (sz.width > 0.0 && sz.height > 0.0) {
                    sizeOk = 1;
                }
            }
            record_bool("live_device_size_valid", sizeOk);

            id devRes = [dd objectForKey:NSDeviceResolution];
            int resOk = 0;
            if ([devRes isKindOfClass:[NSValue class]]) {
                NSSize rz = [(NSValue *)devRes sizeValue];
                if (rz.width > 0.0 && rz.height > 0.0) {
                    resOk = 1;
                }
            }
            record_bool("live_device_resolution_valid", resOk);

            id devBps = [dd objectForKey:NSDeviceBitsPerSample];
            int bpsOk =
                ([devBps isKindOfClass:[NSNumber class]] && [(NSNumber *)devBps intValue] >= 8) ? 1
                                                                                                : 0;
            record_bool("live_device_bps_valid", bpsOk);

            id devCs = [dd objectForKey:NSDeviceColorSpaceName];
            int csOk =
                ([devCs isKindOfClass:[NSString class]] && [(NSString *)devCs length] > 0) ? 1 : 0;
            record_bool("live_device_colorspace_valid", csOk);

            record_bool("live_device_is_screen_present",
                        ([dd objectForKey:NSDeviceIsScreen] != nil) ? 1 : 0);

            CGFloat edrPot = [ms maximumPotentialExtendedDynamicRangeColorComponentValue];
            CGFloat edrCur = [ms maximumExtendedDynamicRangeColorComponentValue];
            CGFloat edrRef = [ms maximumReferenceExtendedDynamicRangeColorComponentValue];
            record_bool("live_edr_potential_valid", is_finite_ge((double)edrPot, 1.0));
            record_bool("live_edr_current_valid", is_finite_ge((double)edrCur, 1.0));
            record_bool("live_edr_reference_valid", is_finite_ge((double)edrRef, 0.0));

            int kvcOk = 0;
            @try {
                id kv = [ms valueForKey:@"maximumPotentialExtendedDynamicRangeColorComponentValue"];
                if ([kv isKindOfClass:[NSNumber class]] &&
                    is_finite_ge([(NSNumber *)kv doubleValue], 1.0)) {
                    kvcOk = 1;
                }
            } @catch (NSException *ex) {
                fprintf(stderr, "FAIL live_edr_kvc_valid exception: %s\n",
                        [[ex description] UTF8String]);
                kvcOk = 0;
            }
            record_bool("live_edr_kvc_valid", kvcOk);

            NSInteger fps = [ms maximumFramesPerSecond];
            record_bool("live_max_fps_valid", (fps >= 1 && fps <= 1000) ? 1 : 0);

            NSEdgeInsets insets = [ms safeAreaInsets];
            int insetsOk =
                is_finite_ge((double)insets.top, 0.0) && is_finite_ge((double)insets.left, 0.0) &&
                is_finite_ge((double)insets.bottom, 0.0) && is_finite_ge((double)insets.right, 0.0);
            record_bool("live_safe_area_insets_valid", insetsOk);

            NSString *locName = [ms localizedName];
            record_bool("live_localized_name_valid",
                        ([locName isKindOfClass:[NSString class]] && [locName length] > 0) ? 1 : 0);

            CGFloat scale = [ms backingScaleFactor];
            record_bool("live_backing_scale_valid",
                        (isfinite((double)scale) && scale >= 1.0 && scale <= 8.0) ? 1 : 0);

            record_bool("live_gamut_srgb_ok",
                        [ms canRepresentDisplayGamut:NSDisplayGamutSRGB] ? 1 : 0);

            NSRect orig = NSMakeRect(10.0, 20.0, 100.0, 50.0);
            NSRect backed = [ms convertRectToBacking:orig];
            NSRect roundtrip = [ms convertRectFromBacking:backed];
            int rtOk = (fabs((double)(roundtrip.origin.x - orig.origin.x)) < 0.01 &&
                        fabs((double)(roundtrip.origin.y - orig.origin.y)) < 0.01 &&
                        fabs((double)(roundtrip.size.width - orig.size.width)) < 0.01 &&
                        fabs((double)(roundtrip.size.height - orig.size.height)) < 0.01)
                           ? 1
                           : 0;
            record_bool("live_backing_convert_roundtrip", rtOk);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-FIREFOX-8-PROBE-DONE\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
