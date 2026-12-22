/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudio_app_compat_test.m -- Differential host-vs-EdenOS compatibility
 * probe for FND-COREAUDIO-1 (AudioDeviceDuck, AudioObjectAdd/RemovePropertyListenerBlock,
 * and CATapDescription).
 */

#import <CoreAudio/CATapDescription.h>
#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>

extern OSStatus AudioDeviceDuck(AudioDeviceID inDevice, Float32 inDuckedLevel,
                                const AudioTimeStamp *inStartTime, Float32 inRampDuration);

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

static void test_audio_device_duck(AudioDeviceID defOut) {
    check_eq("duck_unknown_bad_dev", AudioDeviceDuck(kAudioObjectUnknown, 0.5f, NULL, 0.0f) ==
                                         kAudioHardwareBadDeviceError);
    check_eq("duck_bogus_bad_dev", AudioDeviceDuck((AudioDeviceID)0xDEAD, 0.5f, NULL, 0.0f) ==
                                       kAudioHardwareBadDeviceError);
    check_eq("duck_system_obj_bad_dev", AudioDeviceDuck(kAudioObjectSystemObject, 0.5f, NULL,
                                                        0.0f) == kAudioHardwareBadDeviceError);

    int valid_ok = 1;
    if (defOut != kAudioObjectUnknown) {
        AudioTimeStamp ts;
        memset(&ts, 0, sizeof(ts));
        if (AudioDeviceDuck(defOut, 0.5f, NULL, 0.1f) != kAudioHardwareNoError) {
            valid_ok = 0;
        }
        if (AudioDeviceDuck(defOut, -1.0f, NULL, -0.5f) != kAudioHardwareNoError) {
            valid_ok = 0;
        }
        if (AudioDeviceDuck(defOut, 2.5f, &ts, 0.0f) != kAudioHardwareNoError) {
            valid_ok = 0;
        }
        if (AudioDeviceDuck(defOut, 1.0f, NULL, 0.0f) != kAudioHardwareNoError) {
            valid_ok = 0;
        }
    }
    check_eq("duck_valid_or_absent", valid_ok);
}

static void test_property_listener_block(AudioDeviceID defOut) {
    AudioObjectPropertyAddress sysAddr = {kAudioHardwarePropertyDefaultOutputDevice,
                                          kAudioObjectPropertyScopeGlobal,
                                          kAudioObjectPropertyElementMain};

    AudioObjectPropertyListenerBlock dummyBlk =
        ^(UInt32 inNumberAddresses, const AudioObjectPropertyAddress *inAddresses) {
            (void)inNumberAddresses;
            (void)inAddresses;
        };

    const AudioObjectPropertyAddress *nullAddr = NULL;
    AudioObjectPropertyListenerBlock nullBlk = nil;

    check_eq("listener_block_null_addr",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, nullAddr, NULL,
                                                 dummyBlk) == kAudioHardwareIllegalOperationError);
    check_eq("listener_block_null_blk",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, NULL,
                                                 nullBlk) == kAudioHardwareIllegalOperationError);
    check_eq("listener_block_bad_obj",
             AudioObjectAddPropertyListenerBlock((AudioObjectID)0xDEAD, &sysAddr, NULL, dummyBlk) ==
                 kAudioHardwareBadObjectError);

    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.coreaudio.compat.test", DISPATCH_QUEUE_SERIAL);
    check_eq("listener_block_add_queue",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, q, dummyBlk) ==
                 kAudioHardwareNoError);
    check_eq("listener_block_add_dup",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, q, dummyBlk) ==
                 kAudioHardwareIllegalOperationError);
    check_eq("listener_block_remove_queue",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, q,
                                                    dummyBlk) == kAudioHardwareNoError);
    check_eq("listener_block_remove_idempotent",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, q,
                                                    dummyBlk) == kAudioHardwareNoError);

    check_eq("listener_block_add_null_queue",
             AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, NULL,
                                                 dummyBlk) == kAudioHardwareNoError);
    check_eq("listener_block_remove_null_queue",
             AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &sysAddr, NULL,
                                                    dummyBlk) == kAudioHardwareNoError);

    int live_ok = 1;
    if (defOut != kAudioObjectUnknown) {
        AudioObjectPropertyAddress bufAddr = {kAudioDevicePropertyBufferFrameSize,
                                              kAudioObjectPropertyScopeGlobal,
                                              kAudioObjectPropertyElementMain};
        UInt32 origFrames = 0;
        UInt32 sz = sizeof(origFrames);
        if (AudioObjectGetPropertyData(defOut, &bufAddr, 0, NULL, &sz, &origFrames) ==
                kAudioHardwareNoError &&
            origFrames > 0) {
            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            __block AudioObjectPropertySelector seenSel = 0;
            AudioObjectPropertyListenerBlock liveBlk =
                ^(UInt32 inNumberAddresses, const AudioObjectPropertyAddress *inAddresses) {
                    if (inNumberAddresses > 0 && inAddresses != NULL) {
                        seenSel = inAddresses[0].mSelector;
                    }
                    dispatch_semaphore_signal(sem);
                };

            OSStatus addSt = AudioObjectAddPropertyListenerBlock(defOut, &bufAddr, q, liveBlk);
            if (addSt != kAudioHardwareNoError) {
                live_ok = 0;
            } else {
                UInt32 nextFrames = (origFrames == 512U) ? 256U : 512U;
                OSStatus setSt = AudioObjectSetPropertyData(defOut, &bufAddr, 0, NULL,
                                                            sizeof(nextFrames), &nextFrames);
                if (setSt == kAudioHardwareNoError) {
                    long waited = dispatch_semaphore_wait(
                        sem, dispatch_time(DISPATCH_TIME_NOW, 2LL * NSEC_PER_SEC));
                    if (waited != 0 || seenSel != kAudioDevicePropertyBufferFrameSize) {
                        live_ok = 0;
                    }
                    (void)AudioObjectSetPropertyData(defOut, &bufAddr, 0, NULL, sizeof(origFrames),
                                                     &origFrames);
                }
                if (AudioObjectRemovePropertyListenerBlock(defOut, &bufAddr, q, liveBlk) !=
                    kAudioHardwareNoError) {
                    live_ok = 0;
                }
            }
        }
    }
    check_eq("listener_block_live_dispatch", live_ok);
}

static void test_tap_description(void) {
    CATapDescription *defTap = [[CATapDescription alloc] init];
    CATapDescription *defTap2 = [[CATapDescription alloc] init];
    check_eq("tap_init_nonnull", defTap != nil);
    check_eq("tap_init_defaults", defTap.name == nil && defTap.UUID != nil && defTap2.UUID != nil &&
                                      ![defTap.UUID isEqual:defTap2.UUID] &&
                                      defTap.processes.count == 0 && !defTap.isMono &&
                                      !defTap.isExclusive && !defTap.isMixdown &&
                                      defTap.isPrivate && defTap.muteBehavior == CATapUnmuted &&
                                      defTap.deviceUID == nil && defTap.stream == nil);

    CATapDescription *stereoMix =
        [[CATapDescription alloc] initStereoMixdownOfProcesses:@[ @10, @20 ]];
    check_eq("tap_stereo_mixdown", [stereoMix.processes isEqualToArray:@[ @10, @20 ]] &&
                                       !stereoMix.isMono && !stereoMix.isExclusive &&
                                       stereoMix.isMixdown && stereoMix.isPrivate &&
                                       stereoMix.UUID != nil);

    CATapDescription *stereoGlobal =
        [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:@[ @30 ]];
    check_eq("tap_stereo_global_exclude", [stereoGlobal.processes isEqualToArray:@[ @30 ]] &&
                                              !stereoGlobal.isMono && stereoGlobal.isExclusive &&
                                              stereoGlobal.isMixdown && stereoGlobal.isPrivate);

    CATapDescription *monoMix = [[CATapDescription alloc] initMonoMixdownOfProcesses:@[ @40 ]];
    check_eq("tap_mono_mixdown", [monoMix.processes isEqualToArray:@[ @40 ]] && monoMix.isMono &&
                                     !monoMix.isExclusive && monoMix.isMixdown &&
                                     monoMix.isPrivate);

    CATapDescription *monoGlobal =
        [[CATapDescription alloc] initMonoGlobalTapButExcludeProcesses:@[ @50 ]];
    check_eq("tap_mono_global_exclude", [monoGlobal.processes isEqualToArray:@[ @50 ]] &&
                                            monoGlobal.isMono && monoGlobal.isExclusive &&
                                            monoGlobal.isMixdown && monoGlobal.isPrivate);

    CATapDescription *devTap = [[CATapDescription alloc] initWithProcesses:@[ @60 ]
                                                              andDeviceUID:@"EdenAudioVirtual:0"
                                                                withStream:2];
    check_eq("tap_with_device_uid", [devTap.processes isEqualToArray:@[ @60 ]] && !devTap.isMono &&
                                        !devTap.isExclusive && !devTap.isMixdown &&
                                        [devTap.deviceUID isEqualToString:@"EdenAudioVirtual:0"] &&
                                        [devTap.stream integerValue] == 2);

    CATapDescription *exclDevTap =
        [[CATapDescription alloc] initExcludingProcesses:@[ @70 ]
                                            andDeviceUID:@"EdenAudioVirtual:0"
                                              withStream:3];
    check_eq("tap_excluding_device_uid",
             [exclDevTap.processes isEqualToArray:@[ @70 ]] && !exclDevTap.isMono &&
                 exclDevTap.isExclusive && !exclDevTap.isMixdown &&
                 [exclDevTap.deviceUID isEqualToString:@"EdenAudioVirtual:0"] &&
                 [exclDevTap.stream integerValue] == 3);

    NSUUID *customUUID = [NSUUID UUID];
    defTap.name = @"Browser Capture";
    defTap.UUID = customUUID;
    defTap.processes = @[ @101, @202 ];
    defTap.mono = YES;
    defTap.exclusive = YES;
    defTap.mixdown = YES;
    [defTap setPrivate:NO];
    defTap.muteBehavior = CATapMutedWhenTapped;
    defTap.deviceUID = @"CustomDev:1";
    defTap.stream = @4;
    check_eq("tap_property_mutators",
             [defTap.name isEqualToString:@"Browser Capture"] && [defTap.UUID isEqual:customUUID] &&
                 [defTap.processes isEqualToArray:@[ @101, @202 ]] && defTap.isMono &&
                 defTap.isExclusive && defTap.isMixdown && !defTap.isPrivate &&
                 defTap.muteBehavior == CATapMutedWhenTapped &&
                 [defTap isMuted] == CATapMutedWhenTapped &&
                 [defTap.deviceUID isEqualToString:@"CustomDev:1"] &&
                 [defTap.stream integerValue] == 4);
}

int main(void) {
    @autoreleasepool {
        AudioDeviceID defOut = get_default_output_device();
        test_audio_device_duck(defOut);
        test_property_listener_block(defOut);
        test_tap_description();
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-COREAUDIO-COMPAT-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
