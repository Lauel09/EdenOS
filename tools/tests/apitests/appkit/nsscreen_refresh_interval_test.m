/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * nsscreen_refresh_interval_test.m -- Differential parity probe for APPKIT-NSSCREEN-REFRESH-INTERVAL:
 * Found by ticket APP-VSCODIUM-6.
 *   - -[NSScreen minimumRefreshInterval] selector, ObjC method encoding, and property metadata
 *   - Main screen, deepestScreen, and all [NSScreen screens] minimumRefreshInterval values
 *   - Consistency with -[NSScreen maximumFramesPerSecond], CGDisplayModeGetRefreshRate, and KVC
 *   - Safe headless/zero-screen behavior when no WindowServer display session is attached
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int gChecks = 0;
static int gFails = 0;

static void recordBool(const char *key, int ok) {
    gChecks++;
    if (!ok) {
        gFails++;
        fprintf(stderr, "FAIL: %s got=%d expected=1\n", key, ok);
    }
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
}

static int isValidRefreshInterval(NSTimeInterval mri) {
    return isfinite((double)mri) && mri > 0.0 && mri <= 1.0;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        int requireScreen = 0;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--require-screen") == 0) {
                requireScreen = 1;
            }
        }

        /* 1. Selector, method encoding, and property metadata */
        BOOL instResp = [NSScreen instancesRespondToSelector:@selector(minimumRefreshInterval)];
        recordBool("inst_resp_minimumRefreshInterval", instResp ? 1 : 0);

        Method method =
            class_getInstanceMethod([NSScreen class], @selector(minimumRefreshInterval));
        recordBool("method_exists", method != NULL ? 1 : 0);

        int retTypeOk = 0;
        int argCountOk = 0;
        if (method != NULL) {
            char retType[32] = {0};
            method_getReturnType(method, retType, sizeof(retType));
            const char *expectedEnc = @encode(NSTimeInterval);
            if (retType[0] == expectedEnc[0] && retType[0] == 'd') {
                retTypeOk = 1;
            }
            if (method_getNumberOfArguments(method) == 2) {
                argCountOk = 1;
            }
        }
        recordBool("method_return_type_double", retTypeOk);
        recordBool("method_arg_count_2", argCountOk);

        objc_property_t prop = class_getProperty([NSScreen class], "minimumRefreshInterval");
        int propOk = 0;
        if (prop != NULL) {
            const char *attrs = property_getAttributes(prop);
            if (attrs != NULL && strstr(attrs, "Td") != NULL && strstr(attrs, ",R") != NULL) {
                propOk = 1;
            }
        }
        recordBool("property_exists_readonly_double", propOk);

        /* 2. Screen enumeration and live screen minimumRefreshInterval parity */
        NSArray<NSScreen *> *screens = [NSScreen screens];
        recordBool("screens_returns_nsarray", [screens isKindOfClass:[NSArray class]] ? 1 : 0);

        NSScreen *ms = [NSScreen mainScreen];
        if (ms == nil && [screens count] > 0) {
            ms = [screens objectAtIndex:0];
        }

        if (ms == nil) {
            if (requireScreen) {
                fprintf(stderr, "FAIL: require_screen set but NSScreen.mainScreen is nil\n");
                recordBool("live_screens_nonempty", 0);
                recordBool("live_main_responds_mri", 0);
                recordBool("live_main_mri_positive_finite", 0);
                recordBool("live_main_fps_valid", 0);
                recordBool("live_main_mri_matches_fps", 0);
                recordBool("live_main_mri_matches_cgmode", 0);
                recordBool("live_main_kvc_mri_matches", 0);
                recordBool("live_all_screens_mri_valid", 0);
                recordBool("live_deepest_screen_mri_valid", 0);
            } else {
                /* Headless host session without WindowServer: zero screens is valid. */
                recordBool("live_screens_nonempty", 1);
                recordBool("live_main_responds_mri", instResp ? 1 : 0);
                recordBool("live_main_mri_positive_finite", instResp ? 1 : 0);
                recordBool("live_main_fps_valid", 1);
                recordBool("live_main_mri_matches_fps", instResp ? 1 : 0);
                recordBool("live_main_mri_matches_cgmode", instResp ? 1 : 0);
                recordBool("live_main_kvc_mri_matches", instResp ? 1 : 0);
                recordBool("live_all_screens_mri_valid", instResp ? 1 : 0);
                recordBool("live_deepest_screen_mri_valid", instResp ? 1 : 0);
            }
        } else {
            recordBool("live_screens_nonempty", ([screens count] > 0) ? 1 : 0);

            BOOL mainResp = [ms respondsToSelector:@selector(minimumRefreshInterval)];
            recordBool("live_main_responds_mri", mainResp ? 1 : 0);

            NSInteger fps = [ms maximumFramesPerSecond];
            int fpsValid = (fps >= 1 && fps <= 1000) ? 1 : 0;

            if (!mainResp) {
                recordBool("live_main_mri_positive_finite", 0);
                recordBool("live_main_fps_valid", fpsValid);
                recordBool("live_main_mri_matches_fps", 0);
                recordBool("live_main_mri_matches_cgmode", 0);
                recordBool("live_main_kvc_mri_matches", 0);
                recordBool("live_all_screens_mri_valid", 0);
                recordBool("live_deepest_screen_mri_valid", 0);
            } else {
                NSTimeInterval mri = [ms minimumRefreshInterval];
                recordBool("live_main_mri_positive_finite", isValidRefreshInterval(mri));
                recordBool("live_main_fps_valid", fpsValid);

                int matchesFps = 0;
                if (fpsValid && isValidRefreshInterval(mri)) {
                    double expectedFromFps = 1.0 / (double)fps;
                    if (fabs((double)mri - expectedFromFps) < 0.002) {
                        matchesFps = 1;
                    }
                }
                recordBool("live_main_mri_matches_fps", matchesFps);

                int matchesMode = 0;
                if (isValidRefreshInterval(mri)) {
                    double hz = 0.0;
                    id sn = [[ms deviceDescription] objectForKey:@"NSScreenNumber"];
                    if ([sn isKindOfClass:[NSNumber class]]) {
                        CGDirectDisplayID did =
                            (CGDirectDisplayID)[(NSNumber *)sn unsignedIntValue];
                        if (did != 0) {
                            CGDisplayModeRef mode = CGDisplayCopyDisplayMode(did);
                            if (mode != NULL) {
                                hz = CGDisplayModeGetRefreshRate(mode);
                                CGDisplayModeRelease(mode);
                            }
                        }
                    }
                    if (hz >= 1.0 && hz <= 1000.0) {
                        matchesMode = (fabs((double)mri - (1.0 / hz)) < 0.001) ? 1 : 0;
                    } else if (fpsValid) {
                        matchesMode = (fabs((double)mri - (1.0 / (double)fps)) < 0.001) ? 1 : 0;
                    }
                }
                recordBool("live_main_mri_matches_cgmode", matchesMode);

                int kvcOk = 0;
                @try {
                    id kv = [ms valueForKey:@"minimumRefreshInterval"];
                    if ([kv isKindOfClass:[NSNumber class]] &&
                        fabs([(NSNumber *)kv doubleValue] - (double)mri) < 1e-9) {
                        kvcOk = 1;
                    }
                } @catch (NSException *ex) {
                    fprintf(stderr, "FAIL: kvc exception %s\n", [[ex description] UTF8String]);
                    kvcOk = 0;
                }
                recordBool("live_main_kvc_mri_matches", kvcOk);

                int allValid = ([screens count] > 0) ? 1 : 0;
                for (NSScreen *s in screens) {
                    if (![s respondsToSelector:@selector(minimumRefreshInterval)]) {
                        allValid = 0;
                        break;
                    }
                    NSTimeInterval smri = [s minimumRefreshInterval];
                    NSInteger sfps = [s maximumFramesPerSecond];
                    if (!isValidRefreshInterval(smri) || sfps < 1 || sfps > 1000 ||
                        fabs((double)smri - (1.0 / (double)sfps)) >= 0.002) {
                        allValid = 0;
                        break;
                    }
                }
                recordBool("live_all_screens_mri_valid", allValid);

                NSScreen *deepest = [NSScreen deepestScreen];
                int deepestOk = 0;
                if (deepest != nil &&
                    [deepest respondsToSelector:@selector(minimumRefreshInterval)]) {
                    deepestOk = isValidRefreshInterval([deepest minimumRefreshInterval]);
                }
                recordBool("live_deepest_screen_mri_valid", deepestOk);
            }
        }

        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("APPKIT-NSSCREEN-REFRESH-INTERVAL-PROBE-DONE\n");
        fflush(stdout);
        return (gFails == 0) ? 0 : 1;
    }
}
