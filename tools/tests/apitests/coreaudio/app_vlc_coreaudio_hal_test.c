/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_vlc_coreaudio_hal_test.c -- Differential host-vs-EdenOS HAL property
 * probe for APP-VLC-4 (kAudioHardwarePropertyRunLoop, kAudioDevicePropertyHogMode,
 * kAudioHardwarePropertyProcessIsAudible, kAudioHardwarePropertySleepingIsAllowed).
 */

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
}

static AudioDeviceID get_default_output_device(void) {
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev);
    if (st != kAudioHardwareNoError) {
        return kAudioObjectUnknown;
    }
    return dev;
}

static void test_run_loop_property(void) {
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyRunLoop,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};

    check_eq("rnlp_has", AudioObjectHasProperty(kAudioObjectSystemObject, &addr) != 0);

    Boolean settable = 0;
    OSStatus st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &addr, &settable);
    check_eq("rnlp_settable", st == kAudioHardwareNoError && settable != 0);

    UInt32 sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, &sz);
    check_eq("rnlp_size", st == kAudioHardwareNoError && sz == sizeof(CFRunLoopRef));

    UInt8 badBuf = 0;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(badBuf),
                                    &badBuf);
    check_eq("rnlp_bad_size", st == kAudioHardwareBadPropertySizeError);

    CFRunLoopRef nullRL = NULL;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(nullRL),
                                    &nullRL);
    check_eq("rnlp_set_null", st == kAudioHardwareNoError);

    CFRunLoopRef gotRL = (CFRunLoopRef)(uintptr_t)0x1;
    sz = sizeof(gotRL);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &gotRL);
    check_eq("rnlp_get_null",
             st == kAudioHardwareNoError && sz == sizeof(CFRunLoopRef) && gotRL == NULL);

    CFRunLoopRef curRL = CFRunLoopGetCurrent();
    st =
        AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(curRL), &curRL);
    check_eq("rnlp_set_current", st == kAudioHardwareNoError);

    gotRL = NULL;
    sz = sizeof(gotRL);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &gotRL);
    check_eq("rnlp_get_current",
             st == kAudioHardwareNoError && sz == sizeof(CFRunLoopRef) && gotRL == curRL);
    if (gotRL != NULL) {
        CFRelease(gotRL);
    }

    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(nullRL),
                                    &nullRL);
    check_eq("rnlp_restore_null", st == kAudioHardwareNoError);
}

static void test_hog_mode_property(AudioDeviceID defOut) {
    int has_ok = 1;
    int settable_ok = 1;
    int size_ok = 1;
    int bad_size_ok = 1;
    int initial_ok = 1;
    int acquire_ok = 1;
    int release_ok = 1;

    if (defOut != kAudioObjectUnknown) {
        AudioObjectPropertyAddress addr = {kAudioDevicePropertyHogMode,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};

        has_ok = AudioObjectHasProperty(defOut, &addr) != 0;

        Boolean settable = 0;
        OSStatus st = AudioObjectIsPropertySettable(defOut, &addr, &settable);
        settable_ok = (st == kAudioHardwareNoError && settable != 0);

        UInt32 sz = 0;
        st = AudioObjectGetPropertyDataSize(defOut, &addr, 0, NULL, &sz);
        size_ok = (st == kAudioHardwareNoError && sz == sizeof(pid_t));

        UInt8 badBuf = 0;
        st = AudioObjectSetPropertyData(defOut, &addr, 0, NULL, sizeof(badBuf), &badBuf);
        bad_size_ok = (st == kAudioHardwareBadPropertySizeError);

        pid_t hogPid = 0;
        sz = sizeof(hogPid);
        st = AudioObjectGetPropertyData(defOut, &addr, 0, NULL, &sz, &hogPid);
        initial_ok = (st == kAudioHardwareNoError && sz == sizeof(pid_t) && hogPid == (pid_t)-1);

        pid_t selfPid = getpid();
        pid_t reqPid = selfPid;
        st = AudioObjectSetPropertyData(defOut, &addr, 0, NULL, sizeof(reqPid), &reqPid);
        hogPid = (pid_t)-1;
        sz = sizeof(hogPid);
        OSStatus getSt = AudioObjectGetPropertyData(defOut, &addr, 0, NULL, &sz, &hogPid);
        acquire_ok = (st == kAudioHardwareNoError && getSt == kAudioHardwareNoError &&
                      sz == sizeof(pid_t) && hogPid == selfPid);

        pid_t relPid = (pid_t)-1;
        st = AudioObjectSetPropertyData(defOut, &addr, 0, NULL, sizeof(relPid), &relPid);
        hogPid = 0;
        sz = sizeof(hogPid);
        getSt = AudioObjectGetPropertyData(defOut, &addr, 0, NULL, &sz, &hogPid);
        release_ok = (st == kAudioHardwareNoError && getSt == kAudioHardwareNoError &&
                      sz == sizeof(pid_t) && hogPid == (pid_t)-1);
    }

    check_eq("hog_has", has_ok);
    check_eq("hog_settable", settable_ok);
    check_eq("hog_size", size_ok);
    check_eq("hog_bad_size", bad_size_ok);
    check_eq("hog_initial_unhogged", initial_ok);
    check_eq("hog_acquire_self", acquire_ok);
    check_eq("hog_release_unhogged", release_ok);
}

static void test_system_bool_property(AudioObjectPropertySelector selector, const char *prefix) {
    char name[64];
    AudioObjectPropertyAddress addr = {selector, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};

    snprintf(name, sizeof(name), "%s_has", prefix);
    check_eq(name, AudioObjectHasProperty(kAudioObjectSystemObject, &addr) != 0);

    Boolean settable = 0;
    OSStatus st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &addr, &settable);
    snprintf(name, sizeof(name), "%s_settable", prefix);
    check_eq(name, st == kAudioHardwareNoError && settable != 0);

    UInt32 sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, &sz);
    snprintf(name, sizeof(name), "%s_size", prefix);
    check_eq(name, st == kAudioHardwareNoError && sz == sizeof(UInt32));

    UInt32 val = 99U;
    sz = sizeof(val);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &val);
    snprintf(name, sizeof(name), "%s_default_1", prefix);
    check_eq(name, st == kAudioHardwareNoError && sz == sizeof(UInt32) && val == 1U);

    UInt8 badBuf = 0;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(badBuf),
                                    &badBuf);
    snprintf(name, sizeof(name), "%s_bad_size", prefix);
    check_eq(name, st == kAudioHardwareBadPropertySizeError);

    UInt32 zero = 0U;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(zero), &zero);
    val = 99U;
    sz = sizeof(val);
    OSStatus getSt =
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &val);
    snprintf(name, sizeof(name), "%s_set_0", prefix);
    check_eq(name, st == kAudioHardwareNoError && getSt == kAudioHardwareNoError && val == 0U);

    UInt32 one = 1U;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(one), &one);
    val = 99U;
    sz = sizeof(val);
    getSt = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &val);
    snprintf(name, sizeof(name), "%s_set_1", prefix);
    check_eq(name, st == kAudioHardwareNoError && getSt == kAudioHardwareNoError && val == 1U);
}

static void test_sleeping_is_allowed(void) {
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertySleepingIsAllowed,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};

    check_eq("slep_has", AudioObjectHasProperty(kAudioObjectSystemObject, &addr) != 0);

    Boolean settable = 0;
    OSStatus st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &addr, &settable);
    check_eq("slep_settable", st == kAudioHardwareNoError && settable != 0);

    UInt32 sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, &sz);
    check_eq("slep_size", st == kAudioHardwareNoError && sz == sizeof(UInt32));

    UInt32 origVal = 99U;
    sz = sizeof(origVal);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &origVal);
    check_eq("slep_get_bool", st == kAudioHardwareNoError && sz == sizeof(UInt32) &&
                                  (origVal == 0U || origVal == 1U));

    UInt8 badBuf = 0;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(badBuf),
                                    &badBuf);
    check_eq("slep_bad_size", st == kAudioHardwareBadPropertySizeError);

    UInt32 zero = 0U;
    st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, sizeof(zero), &zero);
    int set_ok = 0;
    if (st == kAudioHardwareNoError) {
        UInt32 val = 99U;
        sz = sizeof(val);
        OSStatus getSt =
            AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &val);
        UInt32 restore = origVal;
        OSStatus restSt = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL,
                                                     sizeof(restore), &restore);
        UInt32 val2 = 99U;
        sz = sizeof(val2);
        OSStatus getSt2 =
            AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &val2);
        set_ok = (getSt == kAudioHardwareNoError && val == 0U && restSt == kAudioHardwareNoError &&
                  getSt2 == kAudioHardwareNoError && val2 == origVal);
    } else if (st == kAudioHardwareBadObjectError) {
        set_ok = 1;
    }
    check_eq("slep_set_roundtrip", set_ok);
}

int main(void) {
    AudioDeviceID defOut = get_default_output_device();
    test_run_loop_property();
    test_hog_mode_property(defOut);
    test_system_bool_property(kAudioHardwarePropertyProcessIsAudible, "pmut");
    test_sleeping_is_allowed();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-COREAUDIO-HAL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
