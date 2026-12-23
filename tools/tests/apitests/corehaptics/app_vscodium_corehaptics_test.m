// SPDX-License-Identifier: MPL-2.0
//
// Differential parity test for APP-VSCODIUM-COREHAPTICS-1
// (CoreHaptics.framework). Compiles and runs identically against host
// macOS MacOSX.sdk and EdenOS CoreHaptics.framework.

#import <CoreHaptics/CoreHaptics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    g_checks++;
    const char *act = actual ? [actual UTF8String] : "(nil)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, act);
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", key, actual);
}

static void check_bool(const char *key, BOOL actual, BOOL expected) {
    g_checks++;
    if ((actual ? 1 : 0) != (expected ? 1 : 0)) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, actual ? 1 : 0);
}

static void check_double(const char *key, double actual, double expected) {
    g_checks++;
    if (fabs(actual - expected) > 1e-4) {
        g_fails++;
    }
    printf("CHECK %s: %.2f\n", key, actual);
}

int main(void) {
    @autoreleasepool {
        // 1. Exported string constants (all 5 imported by vscodium + transient)
        check_str("dyn_intensity_control", CHHapticDynamicParameterIDHapticIntensityControl,
                  "HapticIntensityControl");
        check_str("dyn_sharpness_control", CHHapticDynamicParameterIDHapticSharpnessControl,
                  "HapticSharpnessControl");
        check_str("evt_intensity", CHHapticEventParameterIDHapticIntensity, "HapticIntensity");
        check_str("evt_sharpness", CHHapticEventParameterIDHapticSharpness, "HapticSharpness");
        check_str("evt_type_continuous", CHHapticEventTypeHapticContinuous, "HapticContinuous");
        check_str("evt_type_transient", CHHapticEventTypeHapticTransient, "HapticTransient");

        // 2. ObjC classes & superclass hierarchy
        check_bool("class_CHHapticEventParameter",
                   NSClassFromString(@"CHHapticEventParameter") == [CHHapticEventParameter class],
                   YES);
        check_bool("class_CHHapticDynamicParameter",
                   NSClassFromString(@"CHHapticDynamicParameter") ==
                       [CHHapticDynamicParameter class],
                   YES);
        check_bool("class_CHHapticEvent",
                   NSClassFromString(@"CHHapticEvent") == [CHHapticEvent class], YES);
        check_bool("class_CHHapticPattern",
                   NSClassFromString(@"CHHapticPattern") == [CHHapticPattern class], YES);
        check_bool("class_CHHapticEngine",
                   NSClassFromString(@"CHHapticEngine") == [CHHapticEngine class], YES);

        check_str("super_EventParam", NSStringFromClass([CHHapticEventParameter superclass]),
                  "NSObject");
        check_str("super_DynParam", NSStringFromClass([CHHapticDynamicParameter superclass]),
                  "NSObject");
        check_str("super_Event", NSStringFromClass([CHHapticEvent superclass]), "NSObject");
        check_str("super_Pattern", NSStringFromClass([CHHapticPattern superclass]), "NSObject");
        check_str("super_Engine", NSStringFromClass([CHHapticEngine superclass]), "NSObject");

        // 3. CHHapticEventParameter
        CHHapticEventParameter *pInt = [[CHHapticEventParameter alloc]
            initWithParameterID:CHHapticEventParameterIDHapticIntensity
                          value:0.75f];
        CHHapticEventParameter *pShp = [[CHHapticEventParameter alloc]
            initWithParameterID:CHHapticEventParameterIDHapticSharpness
                          value:0.50f];
        check_bool("evt_param_nonnil", pInt != nil, YES);
        check_str("evt_param_id", pInt.parameterID, "HapticIntensity");
        check_double("evt_param_val", (double)pInt.value, 0.75);
        pInt.value = 0.80f;
        check_double("evt_param_val_mutated", (double)pInt.value, 0.80);

        // 4. CHHapticDynamicParameter
        CHHapticDynamicParameter *dp = [[CHHapticDynamicParameter alloc]
            initWithParameterID:CHHapticDynamicParameterIDHapticIntensityControl
                          value:0.50f
                   relativeTime:1.25];
        check_bool("dyn_param_nonnil", dp != nil, YES);
        check_str("dyn_param_id", dp.parameterID, "HapticIntensityControl");
        check_double("dyn_param_val", (double)dp.value, 0.50);
        check_double("dyn_param_time", dp.relativeTime, 1.25);
        dp.value = 0.25f;
        dp.relativeTime = 1.50;
        check_double("dyn_param_val_mutated", (double)dp.value, 0.25);
        check_double("dyn_param_time_mutated", dp.relativeTime, 1.50);

        // 5. CHHapticEvent (continuous & transient)
        CHHapticEvent *evCont =
            [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                          parameters:@[ pInt, pShp ]
                                        relativeTime:0.50
                                            duration:2.00];
        check_bool("ev_cont_nonnil", evCont != nil, YES);
        check_str("ev_cont_type", evCont.type, "HapticContinuous");
        check_int("ev_cont_param_count", (long)[evCont.eventParameters count], 2);
        check_double("ev_cont_time", evCont.relativeTime, 0.50);
        check_double("ev_cont_dur", evCont.duration, 2.00);

        CHHapticEvent *evTrans =
            [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticTransient
                                          parameters:@[ pInt ]
                                        relativeTime:0.25];
        check_bool("ev_trans_nonnil", evTrans != nil, YES);
        check_str("ev_trans_type", evTrans.type, "HapticTransient");
        check_int("ev_trans_param_count", (long)[evTrans.eventParameters count], 1);
        check_double("ev_trans_time", evTrans.relativeTime, 0.25);
        check_double("ev_trans_dur", evTrans.duration, 0.00);

        // 6. CHHapticPattern init, duration, and exportDictionary
        NSError *err = nil;
        CHHapticPattern *pat = [[CHHapticPattern alloc] initWithEvents:@[ evCont ]
                                                            parameters:@[ dp ]
                                                                 error:&err];
        check_bool("pat_nonnil", pat != nil, YES);
        check_bool("pat_err_nil", err == nil, YES);
        check_double("pat_duration", pat.duration, 2.50);

        NSDictionary *exported = [pat exportDictionaryAndReturnError:&err];
        check_bool("export_nonnil", exported != nil, YES);
        check_bool("export_err_nil", err == nil, YES);
        NSArray *patEntries = [exported objectForKey:CHHapticPatternKeyPattern];
        check_bool("export_pattern_array", [patEntries isKindOfClass:[NSArray class]], YES);
        check_int("export_pattern_count", (long)[patEntries count], 2);

        // 7. CHHapticEngine capabilitiesForHardware
        id<CHHapticDeviceCapability> caps = [CHHapticEngine capabilitiesForHardware];
        check_bool("caps_nonnil", caps != nil, YES);
        check_bool("caps_supports_haptics", caps.supportsHaptics, NO);
        check_bool("caps_supports_audio", caps.supportsAudio, NO);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-COREHAPTICS-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
