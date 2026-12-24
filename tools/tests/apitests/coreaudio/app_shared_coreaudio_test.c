/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_coreaudio_test.c -- Differential host-vs-EdenOS CoreAudio HAL
 * parity probe for APP-SHARED-COREAUDIO-1 (firefox, vlc, vscodium).
 */

#include <Block.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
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

static _Atomic int g_listener_hits = 0;
static _Atomic uint32_t g_listener_last_sel = 0;

static OSStatus notify_proc(AudioObjectID inObjectID, UInt32 inNumberAddresses,
                            const AudioObjectPropertyAddress *inAddresses, void *inClientData) {
    (void)inObjectID;
    (void)inClientData;
    if (inNumberAddresses > 0 && inAddresses != NULL) {
        atomic_store(&g_listener_last_sel, inAddresses[0].mSelector);
    }
    atomic_fetch_add(&g_listener_hits, 1);
    return kAudioHardwareNoError;
}

static OSStatus dummy_proc(AudioObjectID inObjectID, UInt32 inNumberAddresses,
                           const AudioObjectPropertyAddress *inAddresses, void *inClientData) {
    (void)inObjectID;
    (void)inNumberAddresses;
    (void)inAddresses;
    (void)inClientData;
    return kAudioHardwareNoError;
}

static void test_error_paths(void) {
    AudioObjectPropertyAddress defOutAddr = {kAudioHardwarePropertyDefaultOutputDevice,
                                             kAudioObjectPropertyScopeGlobal,
                                             kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress pmutAddr = {kAudioHardwarePropertyProcessIsAudible,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress clasAddr = {kAudioObjectPropertyClass,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress badAddr = {'zzzz', kAudioObjectPropertyScopeGlobal,
                                          kAudioObjectPropertyElementMain};
    const AudioObjectPropertyAddress *nullAddr = NULL;
    Boolean *nullBool = NULL;
    UInt32 *nullSize = NULL;
    void *nullData = NULL;

    /* AudioObjectHasProperty */
    check_eq("has_unknown_obj", AudioObjectHasProperty(kAudioObjectUnknown, &defOutAddr) == 0);
    check_eq("has_invalid_obj", AudioObjectHasProperty((AudioObjectID)0xDEAD, &defOutAddr) == 0);
    check_eq("has_null_addr", AudioObjectHasProperty(kAudioObjectSystemObject, nullAddr) == 0);
    check_eq("has_unknown_prop", AudioObjectHasProperty(kAudioObjectSystemObject, &badAddr) == 0);

    /* AudioObjectIsPropertySettable */
    Boolean settable = 0;
    check_eq("settable_unknown_obj",
             AudioObjectIsPropertySettable(kAudioObjectUnknown, &defOutAddr, &settable) ==
                 kAudioHardwareBadObjectError);
    check_eq("settable_invalid_obj",
             AudioObjectIsPropertySettable((AudioObjectID)0xDEAD, &defOutAddr, &settable) ==
                 kAudioHardwareBadObjectError);
    check_eq("settable_null_out",
             AudioObjectIsPropertySettable(kAudioObjectSystemObject, &defOutAddr, nullBool) ==
                 kAudioHardwareIllegalOperationError);
    check_eq("settable_unknown_prop",
             AudioObjectIsPropertySettable(kAudioObjectSystemObject, &badAddr, &settable) ==
                 kAudioHardwareUnknownPropertyError);
    settable = 1;
    OSStatus st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &clasAddr, &settable);
    check_eq("settable_readonly_false", st == kAudioHardwareNoError && settable == 0);
    settable = 0;
    st = AudioObjectIsPropertySettable(kAudioObjectSystemObject, &pmutAddr, &settable);
    check_eq("settable_writable_true", st == kAudioHardwareNoError && settable != 0);

    /* AudioObjectGetPropertyDataSize */
    UInt32 sz = 0;
    check_eq("getsize_unknown_obj",
             AudioObjectGetPropertyDataSize(kAudioObjectUnknown, &defOutAddr, 0, NULL, &sz) ==
                 kAudioHardwareBadObjectError);
    check_eq("getsize_invalid_obj",
             AudioObjectGetPropertyDataSize((AudioObjectID)0xDEAD, &defOutAddr, 0, NULL, &sz) ==
                 kAudioHardwareBadObjectError);
    check_eq("getsize_null_out",
             AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &defOutAddr, 0, NULL,
                                            nullSize) == kAudioHardwareIllegalOperationError);
    check_eq("getsize_unknown_prop",
             AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &badAddr, 0, NULL, &sz) ==
                 kAudioHardwareUnknownPropertyError);

    /* AudioObjectGetPropertyData */
    AudioDeviceID tmp = 0;
    sz = sizeof(tmp);
    check_eq("getdata_unknown_obj",
             AudioObjectGetPropertyData(kAudioObjectUnknown, &defOutAddr, 0, NULL, &sz, &tmp) ==
                 kAudioHardwareBadObjectError);
    check_eq("getdata_null_size",
             AudioObjectGetPropertyData(kAudioObjectSystemObject, &defOutAddr, 0, NULL, nullSize,
                                        &tmp) == kAudioHardwareIllegalOperationError);
    sz = sizeof(tmp);
    check_eq("getdata_null_out",
             AudioObjectGetPropertyData(kAudioObjectSystemObject, &defOutAddr, 0, NULL, &sz,
                                        nullData) == kAudioHardwareIllegalOperationError);
    sz = 1;
    check_eq("getdata_undersized",
             AudioObjectGetPropertyData(kAudioObjectSystemObject, &defOutAddr, 0, NULL, &sz,
                                        &tmp) == kAudioHardwareBadPropertySizeError);

    /* AudioObjectSetPropertyData */
    UInt32 dummyVal = 1;
    check_eq("setdata_unknown_obj",
             AudioObjectSetPropertyData(kAudioObjectUnknown, &pmutAddr, 0, NULL, sizeof(dummyVal),
                                        &dummyVal) == kAudioHardwareBadObjectError);
    check_eq("setdata_invalid_obj",
             AudioObjectSetPropertyData((AudioObjectID)0xDEAD, &pmutAddr, 0, NULL, sizeof(dummyVal),
                                        &dummyVal) == kAudioHardwareBadObjectError);
    check_eq("setdata_null_in", AudioObjectSetPropertyData(kAudioObjectSystemObject, &pmutAddr, 0,
                                                           NULL, sizeof(dummyVal), nullData) ==
                                    kAudioHardwareIllegalOperationError);
    check_eq("setdata_undersized",
             AudioObjectSetPropertyData(kAudioObjectSystemObject, &pmutAddr, 0, NULL, 1,
                                        &dummyVal) == kAudioHardwareBadPropertySizeError);
    check_eq("setdata_readonly", AudioObjectSetPropertyData(kAudioObjectSystemObject, &clasAddr, 0,
                                                            NULL, sizeof(dummyVal), &dummyVal) ==
                                     kAudioHardwareIllegalOperationError);
    check_eq("setdata_unknown_prop",
             AudioObjectSetPropertyData(kAudioObjectSystemObject, &badAddr, 0, NULL,
                                        sizeof(dummyVal),
                                        &dummyVal) == kAudioHardwareUnknownPropertyError);
}

static void test_system_properties(AudioDeviceID defOut) {
    AudioObjectPropertyAddress bclsAddr = {kAudioObjectPropertyBaseClass,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress clasAddr = {kAudioObjectPropertyClass,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress ownerAddr = {kAudioObjectPropertyOwner,
                                            kAudioObjectPropertyScopeGlobal,
                                            kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress devsAddr = {kAudioHardwarePropertyDevices,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress defOutAddr = {kAudioHardwarePropertyDefaultOutputDevice,
                                             kAudioObjectPropertyScopeGlobal,
                                             kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress uiddAddr = {kAudioHardwarePropertyTranslateUIDToDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};

    AudioClassID bc = 0;
    UInt32 sz = sizeof(bc);
    OSStatus st =
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &bclsAddr, 0, NULL, &sz, &bc);
    check_eq("sys_bcls",
             (st == kAudioHardwareNoError && sz == sizeof(bc) && bc == kAudioObjectClassID) ||
                 st == kAudioHardwareUnknownPropertyError);

    AudioClassID cls = 0;
    sz = sizeof(cls);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &clasAddr, 0, NULL, &sz, &cls);
    check_eq("sys_clas",
             st == kAudioHardwareNoError && sz == sizeof(cls) && cls == kAudioSystemObjectClassID);

    AudioObjectID owner = 999;
    sz = sizeof(owner);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &ownerAddr, 0, NULL, &sz, &owner);
    check_eq("sys_owner",
             st == kAudioHardwareNoError && sz == sizeof(owner) && owner == kAudioObjectUnknown);

    sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devsAddr, 0, NULL, &sz);
    int devs_ok = (st == kAudioHardwareNoError && (sz % sizeof(AudioDeviceID)) == 0);
    if (devs_ok && sz > 0) {
        AudioDeviceID *ids = (AudioDeviceID *)malloc(sz);
        if (ids != NULL) {
            UInt32 gsz = sz;
            OSStatus gst =
                AudioObjectGetPropertyData(kAudioObjectSystemObject, &devsAddr, 0, NULL, &gsz, ids);
            devs_ok = (gst == kAudioHardwareNoError && gsz == sz);
            free(ids);
        } else {
            devs_ok = 0;
        }
    }
    check_eq("sys_devices", devs_ok);

    sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &defOutAddr, 0, NULL, &sz);
    check_eq("sys_defout_size", st == kAudioHardwareNoError && sz == sizeof(AudioDeviceID));

    /* TranslateUIDToDevice */
    sz = 0;
    st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &uiddAddr, 0, NULL, &sz);
    check_eq("uidd_size", st == kAudioHardwareNoError && sz == sizeof(AudioDeviceID));

    AudioDeviceID outDev = 999;
    sz = sizeof(outDev);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &uiddAddr, 0, NULL, &sz, &outDev);
    check_eq("uidd_null_qual_bad_size", st == kAudioHardwareBadPropertySizeError);

    CFStringRef nullUid = NULL;
    outDev = 999;
    sz = sizeof(outDev);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &uiddAddr, sizeof(nullUid), &nullUid,
                                    &sz, &outDev);
    check_eq("uidd_null_cfstr", st == kAudioHardwareNoError && outDev == kAudioObjectUnknown);

    CFStringRef emptyUid = CFSTR("");
    outDev = 999;
    sz = sizeof(outDev);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &uiddAddr, sizeof(emptyUid),
                                    &emptyUid, &sz, &outDev);
    check_eq("uidd_empty_cfstr", st == kAudioHardwareNoError && outDev == kAudioObjectUnknown);

    CFStringRef unknownUid = CFSTR("NonExistentDeviceUID_APP_SHARED_1");
    outDev = 999;
    sz = sizeof(outDev);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &uiddAddr, sizeof(unknownUid),
                                    &unknownUid, &sz, &outDev);
    check_eq("uidd_unknown_uid", st == kAudioHardwareNoError && outDev == kAudioObjectUnknown);

    int valid_uid_ok = 1;
    if (defOut != kAudioObjectUnknown) {
        AudioObjectPropertyAddress devUidAddr = {kAudioDevicePropertyDeviceUID,
                                                 kAudioObjectPropertyScopeGlobal,
                                                 kAudioObjectPropertyElementMain};
        CFStringRef devUid = NULL;
        sz = sizeof(devUid);
        st = AudioObjectGetPropertyData(defOut, &devUidAddr, 0, NULL, &sz, &devUid);
        if (st == kAudioHardwareNoError && devUid != NULL) {
            outDev = kAudioObjectUnknown;
            sz = sizeof(outDev);
            OSStatus tst = AudioObjectGetPropertyData(kAudioObjectSystemObject, &uiddAddr,
                                                      sizeof(devUid), &devUid, &sz, &outDev);
            valid_uid_ok = (tst == kAudioHardwareNoError && outDev == defOut);
            CFRelease(devUid);
        } else {
            valid_uid_ok = 0;
        }
    }
    check_eq("uidd_valid_defout", valid_uid_ok);
}

static void test_device_properties(AudioDeviceID defOut) {
    int uid_ok = 1;
    int cfstr_undersize_ok = 1;
    int transport_ok = 1;
    int nsr_ok = 1;
    int avail_nsr_ok = 1;
    int stream_cfg_ok = 1;
    int buf_frames_ok = 1;
    int buf_range_ok = 1;
    int latency_ok = 1;
    int safety_ok = 1;
    int alive_ok = 1;

    if (defOut != kAudioObjectUnknown) {
        UInt32 sz = 0;
        OSStatus st = kAudioHardwareNoError;

        /* DeviceUID */
        AudioObjectPropertyAddress uidAddr = {kAudioDevicePropertyDeviceUID,
                                              kAudioObjectPropertyScopeGlobal,
                                              kAudioObjectPropertyElementMain};
        CFStringRef uid = NULL;
        sz = sizeof(uid);
        st = AudioObjectGetPropertyData(defOut, &uidAddr, 0, NULL, &sz, &uid);
        uid_ok = (st == kAudioHardwareNoError && sz == sizeof(uid) && uid != NULL &&
                  CFStringGetLength(uid) > 0);
        if (uid != NULL) {
            CFRelease(uid);
        }

        /* Undersized CFStringRef getters (manufacturer, name, uid) must return BadPropertySize */
        AudioObjectPropertySelector strSels[3] = {kAudioObjectPropertyManufacturer,
                                                  kAudioObjectPropertyName,
                                                  kAudioDevicePropertyDeviceUID};
        for (int i = 0; i < 3; i++) {
            AudioObjectPropertyAddress sAddr = {strSels[i], kAudioObjectPropertyScopeGlobal,
                                                kAudioObjectPropertyElementMain};
            UInt8 tiny = 0;
            sz = sizeof(tiny);
            OSStatus ust = AudioObjectGetPropertyData(defOut, &sAddr, 0, NULL, &sz, &tiny);
            if (ust != kAudioHardwareBadPropertySizeError) {
                cfstr_undersize_ok = 0;
            }
        }

        /* TransportType */
        AudioObjectPropertyAddress tranAddr = {kAudioDevicePropertyTransportType,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain};
        UInt32 tran = 0;
        sz = sizeof(tran);
        st = AudioObjectGetPropertyData(defOut, &tranAddr, 0, NULL, &sz, &tran);
        transport_ok = (st == kAudioHardwareNoError && sz == sizeof(tran));

        /* NominalSampleRate */
        AudioObjectPropertyAddress nsrAddr = {kAudioDevicePropertyNominalSampleRate,
                                              kAudioObjectPropertyScopeGlobal,
                                              kAudioObjectPropertyElementMain};
        Float64 rate = 0.0;
        sz = sizeof(rate);
        st = AudioObjectGetPropertyData(defOut, &nsrAddr, 0, NULL, &sz, &rate);
        nsr_ok = (st == kAudioHardwareNoError && sz == sizeof(rate) && rate > 0.0);

        /* AvailableNominalSampleRates */
        AudioObjectPropertyAddress ansrAddr = {kAudioDevicePropertyAvailableNominalSampleRates,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain};
        sz = 0;
        st = AudioObjectGetPropertyDataSize(defOut, &ansrAddr, 0, NULL, &sz);
        avail_nsr_ok = (st == kAudioHardwareNoError && sz >= sizeof(AudioValueRange) &&
                        (sz % sizeof(AudioValueRange)) == 0);
        if (avail_nsr_ok) {
            AudioValueRange *ranges = (AudioValueRange *)malloc(sz);
            if (ranges != NULL) {
                UInt32 gsz = sz;
                OSStatus gst = AudioObjectGetPropertyData(defOut, &ansrAddr, 0, NULL, &gsz, ranges);
                avail_nsr_ok =
                    (gst == kAudioHardwareNoError && gsz == sz && ranges[0].mMinimum > 0.0 &&
                     ranges[0].mMaximum >= ranges[0].mMinimum);
                free(ranges);
            } else {
                avail_nsr_ok = 0;
            }
        }

        /* StreamConfiguration (Output) */
        AudioObjectPropertyAddress scfgAddr = {kAudioDevicePropertyStreamConfiguration,
                                               kAudioObjectPropertyScopeOutput,
                                               kAudioObjectPropertyElementMain};
        sz = 0;
        st = AudioObjectGetPropertyDataSize(defOut, &scfgAddr, 0, NULL, &sz);
        stream_cfg_ok = (st == kAudioHardwareNoError && sz >= offsetof(AudioBufferList, mBuffers));
        if (stream_cfg_ok) {
            AudioBufferList *abl = (AudioBufferList *)malloc(sz);
            if (abl != NULL) {
                UInt32 gsz = sz;
                OSStatus gst = AudioObjectGetPropertyData(defOut, &scfgAddr, 0, NULL, &gsz, abl);
                stream_cfg_ok = (gst == kAudioHardwareNoError && gsz == sz);
                free(abl);
            } else {
                stream_cfg_ok = 0;
            }
        }

        /* BufferFrameSize */
        AudioObjectPropertyAddress bfsAddr = {kAudioDevicePropertyBufferFrameSize,
                                              kAudioObjectPropertyScopeGlobal,
                                              kAudioObjectPropertyElementMain};
        UInt32 frames = 0;
        sz = sizeof(frames);
        st = AudioObjectGetPropertyData(defOut, &bfsAddr, 0, NULL, &sz, &frames);
        buf_frames_ok = (st == kAudioHardwareNoError && sz == sizeof(frames) && frames > 0);

        /* BufferFrameSizeRange */
        AudioObjectPropertyAddress bfsrAddr = {kAudioDevicePropertyBufferFrameSizeRange,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain};
        AudioValueRange brng = {0.0, 0.0};
        sz = sizeof(brng);
        st = AudioObjectGetPropertyData(defOut, &bfsrAddr, 0, NULL, &sz, &brng);
        buf_range_ok = (st == kAudioHardwareNoError && sz == sizeof(brng) && brng.mMinimum > 0.0 &&
                        brng.mMaximum >= brng.mMinimum);

        /* Latency */
        AudioObjectPropertyAddress latAddr = {kAudioDevicePropertyLatency,
                                              kAudioObjectPropertyScopeOutput,
                                              kAudioObjectPropertyElementMain};
        UInt32 lat = 0;
        sz = sizeof(lat);
        st = AudioObjectGetPropertyData(defOut, &latAddr, 0, NULL, &sz, &lat);
        latency_ok = (st == kAudioHardwareNoError && sz == sizeof(lat));

        /* SafetyOffset */
        AudioObjectPropertyAddress safAddr = {kAudioDevicePropertySafetyOffset,
                                              kAudioObjectPropertyScopeOutput,
                                              kAudioObjectPropertyElementMain};
        UInt32 saf = 0;
        sz = sizeof(saf);
        st = AudioObjectGetPropertyData(defOut, &safAddr, 0, NULL, &sz, &saf);
        safety_ok = (st == kAudioHardwareNoError && sz == sizeof(saf));

        /* DeviceIsAlive */
        AudioObjectPropertyAddress aliveAddr = {kAudioDevicePropertyDeviceIsAlive,
                                                kAudioObjectPropertyScopeGlobal,
                                                kAudioObjectPropertyElementMain};
        UInt32 alive = 0;
        sz = sizeof(alive);
        st = AudioObjectGetPropertyData(defOut, &aliveAddr, 0, NULL, &sz, &alive);
        alive_ok = (st == kAudioHardwareNoError && sz == sizeof(alive) && alive == 1U);
    }

    check_eq("dev_uid", uid_ok);
    check_eq("dev_cfstr_undersize", cfstr_undersize_ok);
    check_eq("dev_transport", transport_ok);
    check_eq("dev_nominal_sample_rate", nsr_ok);
    check_eq("dev_avail_sample_rates", avail_nsr_ok);
    check_eq("dev_stream_config", stream_cfg_ok);
    check_eq("dev_buffer_frame_size", buf_frames_ok);
    check_eq("dev_buffer_frame_size_range", buf_range_ok);
    check_eq("dev_latency", latency_ok);
    check_eq("dev_safety_offset", safety_ok);
    check_eq("dev_is_alive", alive_ok);
}

static void test_listener_parity(void) {
    AudioObjectPropertyAddress pmutGlobal = {kAudioHardwarePropertyProcessIsAudible,
                                             kAudioObjectPropertyScopeGlobal,
                                             kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress pmutOutput = {kAudioHardwarePropertyProcessIsAudible,
                                             kAudioObjectPropertyScopeOutput,
                                             kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress pmutElem1 = {kAudioHardwarePropertyProcessIsAudible,
                                            kAudioObjectPropertyScopeGlobal, 1};
    const AudioObjectPropertyAddress *nullAddr = NULL;
    AudioObjectPropertyListenerProc nullProc = NULL;
    AudioObjectPropertyListenerBlock nullBlk = NULL;
    int ctx1 = 1;
    int ctx2 = 2;

    /* Function-pointer listener error paths */
    check_eq("add_listener_unknown_obj",
             AudioObjectAddPropertyListener(kAudioObjectUnknown, &pmutGlobal, dummy_proc, NULL) ==
                 kAudioHardwareBadObjectError);
    check_eq("add_listener_invalid_obj",
             AudioObjectAddPropertyListener((AudioObjectID)0xDEAD, &pmutGlobal, dummy_proc, NULL) ==
                 kAudioHardwareBadObjectError);
    check_eq("add_listener_null_addr",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, nullAddr, dummy_proc, NULL) ==
                 kAudioHardwareIllegalOperationError);
    check_eq("add_listener_null_proc",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, nullProc,
                                            NULL) == kAudioHardwareIllegalOperationError);

    check_eq("rem_listener_unknown_obj",
             AudioObjectRemovePropertyListener(kAudioObjectUnknown, &pmutGlobal, dummy_proc,
                                               NULL) == kAudioHardwareBadObjectError);
    check_eq("rem_listener_invalid_obj",
             AudioObjectRemovePropertyListener((AudioObjectID)0xDEAD, &pmutGlobal, dummy_proc,
                                               NULL) == kAudioHardwareBadObjectError);
    check_eq("rem_listener_null_addr",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, nullAddr, dummy_proc,
                                               NULL) == kAudioHardwareIllegalOperationError);
    check_eq("rem_listener_null_proc",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutGlobal, nullProc,
                                               NULL) == kAudioHardwareIllegalOperationError);

    /* Tuple matching (mScope, mElement, client_data) and duplicate rejection */
    check_eq("add_listener_first",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                            &ctx1) == kAudioHardwareNoError);
    check_eq("add_listener_dup_rejected",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                            &ctx1) == kAudioHardwareIllegalOperationError);
    check_eq("add_listener_diff_ctx",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                            &ctx2) == kAudioHardwareNoError);
    check_eq("add_listener_diff_scope",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutOutput, dummy_proc,
                                            &ctx1) == kAudioHardwareNoError);
    check_eq("add_listener_diff_elem",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutElem1, dummy_proc,
                                            &ctx1) == kAudioHardwareNoError);

    /* Removing different scope/element must NOT remove the original Global/Main entry */
    check_eq("rem_listener_diff_scope",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutOutput, dummy_proc,
                                               &ctx1) == kAudioHardwareNoError);
    check_eq("rem_listener_diff_elem",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutElem1, dummy_proc,
                                               &ctx1) == kAudioHardwareNoError);
    check_eq("orig_still_registered_after_scope_elem_remove",
             AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                            &ctx1) == kAudioHardwareIllegalOperationError);

    check_eq("rem_listener_orig",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                               &ctx1) == kAudioHardwareNoError);
    check_eq("rem_listener_unregistered",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                               &ctx1) == kAudioHardwareNoError);
    check_eq("rem_listener_diff_ctx",
             AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutGlobal, dummy_proc,
                                               &ctx2) == kAudioHardwareNoError);

    /* Block listener error paths & duplicate rejection */
    dispatch_queue_t q =
        dispatch_queue_create("com.eden.coreaudio.shared.test", DISPATCH_QUEUE_SERIAL);
    __block _Atomic int blkHits = 0;
    AudioObjectPropertyListenerBlock heapBlk =
        Block_copy(^(UInt32 inNumberAddresses, const AudioObjectPropertyAddress *inAddresses) {
            (void)inNumberAddresses;
            (void)inAddresses;
            atomic_fetch_add(&blkHits, 1);
        });

    check_eq("add_block_unknown_obj",
             AudioObjectAddPropertyListenerBlock(kAudioObjectUnknown, &pmutGlobal, q, heapBlk) ==
                 kAudioHardwareBadObjectError);
    check_eq("add_block_null_addr",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, nullAddr, q, heapBlk) ==
                 kAudioHardwareIllegalOperationError);
    check_eq("add_block_null_blk",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q,
                                                 nullBlk) == kAudioHardwareIllegalOperationError);
    check_eq("rem_block_unknown_obj",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectUnknown, &pmutGlobal, q, heapBlk) ==
                 kAudioHardwareBadObjectError);
    check_eq("rem_block_null_addr", AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject,
                                                                           nullAddr, q, heapBlk) ==
                                        kAudioHardwareIllegalOperationError);
    check_eq("rem_block_null_blk", AudioObjectRemovePropertyListenerBlock(
                                       kAudioObjectSystemObject, &pmutGlobal, q, nullBlk) ==
                                       kAudioHardwareIllegalOperationError);

    check_eq("add_block_first",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q,
                                                 heapBlk) == kAudioHardwareNoError);
    check_eq("add_block_dup_rejected",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q,
                                                 heapBlk) == kAudioHardwareIllegalOperationError);
    check_eq("rem_block_first",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q,
                                                    heapBlk) == kAudioHardwareNoError);
    check_eq("rem_block_unregistered",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q,
                                                    heapBlk) == kAudioHardwareNoError);

    /* Live notification delivery & silence after removal */
    CFRunLoopRef nullRL = NULL;
    AudioObjectPropertyAddress rnlpAddr = {kAudioHardwarePropertyRunLoop,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    (void)AudioObjectSetPropertyData(kAudioObjectSystemObject, &rnlpAddr, 0, NULL, sizeof(nullRL),
                                     &nullRL);

    UInt32 valOne = 1U;
    UInt32 valZero = 0U;
    (void)AudioObjectSetPropertyData(kAudioObjectSystemObject, &pmutGlobal, 0, NULL, sizeof(valOne),
                                     &valOne);
    usleep(50000);

    atomic_store(&g_listener_hits, 0);
    atomic_store(&g_listener_last_sel, 0);
    atomic_store(&blkHits, 0);

    OSStatus addP =
        AudioObjectAddPropertyListener(kAudioObjectSystemObject, &pmutGlobal, notify_proc, NULL);
    OSStatus addB =
        AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q, heapBlk);
    OSStatus set0 = AudioObjectSetPropertyData(kAudioObjectSystemObject, &pmutGlobal, 0, NULL,
                                               sizeof(valZero), &valZero);

    for (int i = 0; i < 40; i++) {
        if (atomic_load(&g_listener_hits) > 0 && atomic_load(&blkHits) > 0) {
            break;
        }
        usleep(10000);
    }
    dispatch_sync(q, ^{
                  });

    int pBefore = atomic_load(&g_listener_hits);
    int bBefore = atomic_load(&blkHits);
    check_eq("notify_proc_delivered",
             addP == kAudioHardwareNoError && set0 == kAudioHardwareNoError && pBefore >= 1 &&
                 atomic_load(&g_listener_last_sel) == kAudioHardwarePropertyProcessIsAudible);
    check_eq("notify_block_delivered",
             addB == kAudioHardwareNoError && set0 == kAudioHardwareNoError && bBefore >= 1);

    OSStatus remP =
        AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &pmutGlobal, notify_proc, NULL);
    OSStatus remB =
        AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &pmutGlobal, q, heapBlk);
    dispatch_sync(q, ^{
                  });
    pBefore = atomic_load(&g_listener_hits);
    bBefore = atomic_load(&blkHits);

    OSStatus set1 = AudioObjectSetPropertyData(kAudioObjectSystemObject, &pmutGlobal, 0, NULL,
                                               sizeof(valOne), &valOne);
    usleep(120000);
    dispatch_sync(q, ^{
                  });

    check_eq("notify_proc_silent_after_remove", remP == kAudioHardwareNoError &&
                                                    set1 == kAudioHardwareNoError &&
                                                    atomic_load(&g_listener_hits) == pBefore);
    check_eq("notify_block_silent_after_remove", remB == kAudioHardwareNoError &&
                                                     set1 == kAudioHardwareNoError &&
                                                     atomic_load(&blkHits) == bBefore);

    Block_release(heapBlk);
    dispatch_release(q);
}

int main(void) {
    AudioDeviceID defOut = get_default_output_device();
    test_error_paths();
    test_system_properties(defOut);
    test_device_properties(defOut);
    test_listener_parity();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-COREAUDIO-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
