// SPDX-License-Identifier: MPL-2.0
//
// Differential parity test for APP-VSCODIUM-FORCEFEEDBACK-1
// (ForceFeedback.framework). Compiles and runs identically against host
// macOS MacOSX.sdk and EdenOS ForceFeedback.framework.

#include <CoreFoundation/CoreFoundation.h>
#include <ForceFeedback/ForceFeedback.h>
#include <mach/mach.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_size(const char *key, size_t actual, size_t expected) {
    g_checks++;
    if (actual != expected) {
        g_fails++;
    }
    printf("CHECK %s: %zu\n", key, actual);
}

static void check_hr(const char *key, HRESULT actual, HRESULT expected) {
    g_checks++;
    if ((unsigned)actual != (unsigned)expected) {
        g_fails++;
    }
    printf("CHECK %s: 0x%08x\n", key, (unsigned)actual);
}

static void check_ptr_null(const char *key, const void *ptr) {
    g_checks++;
    if (ptr != NULL) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, ptr == NULL ? 1 : 0);
}

int main(void) {
    // 1. Struct layout sizes
    check_size("sizeof_FFCAPABILITIES", sizeof(FFCAPABILITIES), 72);
    check_size("sizeof_FFEFFECT", sizeof(FFEFFECT), 80);
    check_size("sizeof_FFCONSTANTFORCE", sizeof(FFCONSTANTFORCE), 4);
    check_size("sizeof_FFRAMPFORCE", sizeof(FFRAMPFORCE), 8);
    check_size("sizeof_FFPERIODIC", sizeof(FFPERIODIC), 16);
    check_size("sizeof_FFCONDITION", sizeof(FFCONDITION), 24);
    check_size("sizeof_FFCUSTOMFORCE", sizeof(FFCUSTOMFORCE), 24);
    check_size("sizeof_FFENVELOPE", sizeof(FFENVELOPE), 20);
    check_size("sizeof_FFEFFESCAPE", sizeof(FFEFFESCAPE), 40);

    // 2. Standard HRESULT error constants
    check_hr("const_FF_OK", FF_OK, (HRESULT)0x00000000);
    check_hr("const_FFERR_INVALIDPARAM", FFERR_INVALIDPARAM, (HRESULT)0x80000003);
    check_hr("const_FFERR_NOINTERFACE", FFERR_NOINTERFACE, (HRESULT)0x80000004);
    check_hr("const_FFERR_UNSUPPORTED", FFERR_UNSUPPORTED, (HRESULT)0x80000001);
    check_hr("const_FFERR_GENERIC", FFERR_GENERIC, (HRESULT)0x80000008);

    // 3. All 9 imported ForceFeedback C functions on MACH_PORT_NULL / NULL inputs
    check_hr("is_ff_null_port", FFIsForceFeedback(MACH_PORT_NULL), FFERR_INVALIDPARAM);

    FFDeviceObjectReference dev = NULL;
    check_hr("create_dev_null_port", FFCreateDevice(MACH_PORT_NULL, &dev), FFERR_INVALIDPARAM);
    check_ptr_null("create_dev_out_null", dev);
    check_hr("create_dev_null_out", FFCreateDevice(MACH_PORT_NULL, NULL), FFERR_INVALIDPARAM);

    check_hr("release_dev_null", FFReleaseDevice(NULL), FFERR_INVALIDPARAM);

    FFCAPABILITIES caps;
    check_hr("get_caps_null_dev", FFDeviceGetForceFeedbackCapabilities(NULL, &caps),
             FFERR_INVALIDPARAM);
    check_hr("get_caps_null_both", FFDeviceGetForceFeedbackCapabilities(NULL, NULL),
             FFERR_INVALIDPARAM);

    FFEffectObjectReference eff = NULL;
    FFEFFECT effDef = {0};
    effDef.dwSize = sizeof(FFEFFECT);
    check_hr("create_effect_null_dev",
             FFDeviceCreateEffect(NULL, kFFEffectType_ConstantForce_ID, &effDef, &eff),
             FFERR_INVALIDPARAM);
    check_ptr_null("create_effect_out_null", eff);

    check_hr("release_effect_null", FFDeviceReleaseEffect(NULL, NULL), FFERR_INVALIDPARAM);
    check_hr("set_params_null_eff", FFEffectSetParameters(NULL, &effDef, FFEP_ALLPARAMS),
             FFERR_INVALIDPARAM);
    check_hr("set_params_null_both", FFEffectSetParameters(NULL, NULL, 0), FFERR_INVALIDPARAM);
    check_hr("effect_start_null", FFEffectStart(NULL, 1, 0), FFERR_INVALIDPARAM);
    check_hr("effect_stop_null", FFEffectStop(NULL), FFERR_INVALIDPARAM);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-FORCEFEEDBACK-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
