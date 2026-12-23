/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_iopm_test.c -- APP-SHARED-IOPM-1 differential parity probe
 *
 * Exercises IOKit power-assertion (IOPMAssertion*) and power-source (IOPS*)
 * APIs imported by unmodified Firefox, VSCodium, and iTerm2.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOReturn.h>
#include <IOKit/ps/IOPSKeys.h>
#include <IOKit/ps/IOPowerSources.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int got, int want) {
    g_checks++;
    printf("CHECK %s: %d\n", key, got);
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%d want=%d\n", key, got, want);
        g_fails++;
    }
}

static void check_ioreturn(const char *key, IOReturn got, IOReturn want) {
    g_checks++;
    printf("CHECK %s: 0x%08x\n", key, (unsigned int)got);
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=0x%08x want=0x%08x\n", key, (unsigned int)got,
                (unsigned int)want);
        g_fails++;
    }
}

static void dummy_ps_callback(void *context) {
    (void)context;
}

static int is_valid_power_source_type(CFStringRef s) {
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) {
        return 0;
    }
    return CFEqual(s, CFSTR(kIOPMACPowerKey)) || CFEqual(s, CFSTR(kIOPMBatteryPowerKey)) ||
           CFEqual(s, CFSTR(kIOPMUPSPowerKey));
}

int main(int argc, char **argv) {
    int require_live = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--require-live") == 0) {
            require_live = 1;
        }
    }

    IOPMAssertionID id1 = kIOPMNullAssertionID;
    IOPMAssertionID id2 = kIOPMNullAssertionID;
    IOPMAssertionID id3 = kIOPMNullAssertionID;
    IOReturn ret;

    /* 1. IOPMAssertionCreateWithName: NULL argument validation */
    ret = IOPMAssertionCreateWithName(NULL, kIOPMAssertionLevelOn, CFSTR("null-type"), &id1);
    check_ioreturn("name_null_type", ret, kIOReturnBadArgument);

    ret = IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn, NULL,
                                      &id1);
    check_ioreturn("name_null_name", ret, kIOReturnBadArgument);

    ret = IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn,
                                      CFSTR("null-id"), NULL);
    check_ioreturn("name_null_id", ret, kIOReturnBadArgument);

    /* 2. IOPMAssertionRelease(0): invalid zero ID validation */
    ret = IOPMAssertionRelease(kIOPMNullAssertionID);
    check_ioreturn("release_zero_rc", ret, kIOReturnBadArgument);

    /* 3. IOPMAssertionCreateWithProperties: NULL / missing keys */
    ret = IOPMAssertionCreateWithProperties(NULL, &id3);
    check_ioreturn("props_null_dict", ret, kIOReturnBadArgument);

    CFMutableDictionaryRef prop_dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    ret = IOPMAssertionCreateWithProperties(prop_dict, &id3);
    check_ioreturn("props_empty_dict", ret, kIOReturnBadArgument);

    CFDictionarySetValue(prop_dict, kIOPMAssertionTypeKey, kIOPMAssertionTypeNoDisplaySleep);
    ret = IOPMAssertionCreateWithProperties(prop_dict, &id3);
    check_ioreturn("props_missing_name", ret, kIOReturnBadArgument);

    ret = IOPMAssertionCreateWithProperties(prop_dict, NULL);
    check_ioreturn("props_null_id", ret, kIOReturnBadArgument);

    /* 4. IOPS power source queries */
    CFTypeRef blob = IOPSCopyPowerSourcesInfo();
    check_int("iops_info_nonnull", blob != NULL ? 1 : 0, 1);

    CFArrayRef list = blob ? IOPSCopyPowerSourcesList(blob) : NULL;
    check_int("iops_list_nonnull", list != NULL ? 1 : 0, 1);
    check_int("iops_list_is_array", (list && CFGetTypeID(list) == CFArrayGetTypeID()) ? 1 : 0, 1);

    CFDictionaryRef null_desc = IOPSGetPowerSourceDescription(NULL, NULL);
    check_int("iops_desc_null_is_null", null_desc == NULL ? 1 : 0, 1);

    CFStringRef ps_type = blob ? IOPSGetProvidingPowerSourceType(blob) : NULL;
    check_int("iops_providing_type_valid", is_valid_power_source_type(ps_type), 1);

    if (list) {
        CFRelease(list);
    }
    if (blob) {
        CFRelease(blob);
    }

    /*
     * 5. Live assertion & notification checks.
     * On EdenOS guest (--require-live), all checks below are mandatory.
     * On a sandboxed host macOS runner where Seatbelt blocks Mach lookup to
     * com.apple.PowerManagement.control, probe first so the host oracle still
     * validates all non-sandboxed checks while an unsandboxed host validates all.
     */
    int run_live_pm = 1;
    ret = IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn,
                                      CFSTR("APP-SHARED-IOPM-1 Display"), &id1);
    if (!require_live && ret == kIOReturnInternalError) {
        run_live_pm = 0;
        printf("NOTE host_powerd_sandboxed=1\n");
    }

    if (run_live_pm) {
        check_ioreturn("name_nodisplay_rc", ret, kIOReturnSuccess);
        check_int("name_nodisplay_nonzero", id1 != kIOPMNullAssertionID ? 1 : 0, 1);

        ret = IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleSystemSleep,
                                          kIOPMAssertionLevelOn, CFSTR("APP-SHARED-IOPM-1 Idle"),
                                          &id2);
        check_ioreturn("name_preventidle_rc", ret, kIOReturnSuccess);
        check_int("name_preventidle_nonzero", id2 != kIOPMNullAssertionID ? 1 : 0, 1);
        check_int("name_ids_distinct", id1 != id2 ? 1 : 0, 1);

        ret = IOPMAssertionRelease(id1);
        check_ioreturn("release_id1_rc", ret, kIOReturnSuccess);

        ret = IOPMAssertionRelease(id1);
        check_ioreturn("release_id1_double_rc", ret, kIOReturnNotFound);

        ret = IOPMAssertionRelease(id2);
        check_ioreturn("release_id2_rc", ret, kIOReturnSuccess);

        ret = IOPMAssertionRelease((IOPMAssertionID)0x7ffffffeU);
        check_ioreturn("release_bogus_rc", ret, kIOReturnNotFound);

        CFDictionarySetValue(prop_dict, kIOPMAssertionNameKey, CFSTR("APP-SHARED-IOPM-1 Props"));
        int level = kIOPMAssertionLevelOn;
        CFNumberRef level_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &level);
        CFDictionarySetValue(prop_dict, kIOPMAssertionLevelKey, level_num);
        CFRelease(level_num);

        ret = IOPMAssertionCreateWithProperties(prop_dict, &id3);
        check_ioreturn("props_valid_rc", ret, kIOReturnSuccess);
        check_int("props_valid_nonzero", id3 != kIOPMNullAssertionID ? 1 : 0, 1);

        ret = IOPMAssertionRelease(id3);
        check_ioreturn("props_release_rc", ret, kIOReturnSuccess);

        ret = IOPMAssertionRelease(id3);
        check_ioreturn("props_double_release_rc", ret, kIOReturnNotFound);

        int ctx_val = 42;
        CFRunLoopSourceRef rls1 = IOPSNotificationCreateRunLoopSource(dummy_ps_callback, &ctx_val);
        check_int("iops_rls_nonnull", rls1 != NULL ? 1 : 0, 1);
        check_int("iops_rls_is_rls",
                  (rls1 && CFGetTypeID(rls1) == CFRunLoopSourceGetTypeID()) ? 1 : 0, 1);
        if (rls1) {
            CFRunLoopSourceInvalidate(rls1);
            check_int("iops_rls_invalidated", CFRunLoopSourceIsValid(rls1) ? 0 : 1, 1);
            CFRelease(rls1);
        } else {
            check_int("iops_rls_invalidated", 0, 1);
        }

        CFRunLoopSourceRef rls2 = IOPSCreateLimitedPowerNotification(dummy_ps_callback, &ctx_val);
        check_int("iops_limited_rls_nonnull", rls2 != NULL ? 1 : 0, 1);
        check_int("iops_limited_rls_is_rls",
                  (rls2 && CFGetTypeID(rls2) == CFRunLoopSourceGetTypeID()) ? 1 : 0, 1);
        if (rls2) {
            CFRunLoopSourceInvalidate(rls2);
            check_int("iops_limited_rls_invalidated", CFRunLoopSourceIsValid(rls2) ? 0 : 1, 1);
            CFRelease(rls2);
        } else {
            check_int("iops_limited_rls_invalidated", 0, 1);
        }
    }

    CFRelease(prop_dict);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-IOPM-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
