/* SPDX-License-Identifier: MPL-2.0 */
/*
 * hiservices_proc_ax_test.c
 * Host macOS + EdenOS differential oracle for FND-HISERVICES:
 *   - Process Manager (GetCurrentProcess, GetNextProcess, GetProcessInformation,
 *     ProcessInformationCopyDictionary, TransformProcessType, SetFrontProcess,
 *     SetApplicationIsDaemon)
 *   - Universal Access Zoom (UAZoomEnabled, UAZoomChangeFocus)
 *   - AXTextMarker & AXTextMarkerRange CFRuntime types + Copy Rule refcounting
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* SPI declarations exported by ApplicationServices / HIServices on macOS & EdenOS */
typedef const struct __AXTextMarker *AXTextMarkerRef;
typedef const struct __AXTextMarkerRange *AXTextMarkerRangeRef;

extern CFTypeID AXTextMarkerGetTypeID(void);
extern AXTextMarkerRef AXTextMarkerCreate(CFAllocatorRef allocator, const UInt8 *bytes,
                                          CFIndex length);
extern CFIndex AXTextMarkerGetLength(AXTextMarkerRef marker);
extern const UInt8 *AXTextMarkerGetBytePtr(AXTextMarkerRef marker);

extern CFTypeID AXTextMarkerRangeGetTypeID(void);
extern AXTextMarkerRangeRef AXTextMarkerRangeCreate(CFAllocatorRef allocator,
                                                    AXTextMarkerRef startMarker,
                                                    AXTextMarkerRef endMarker);
extern AXTextMarkerRef AXTextMarkerRangeCopyStartMarker(AXTextMarkerRangeRef textMarkerRange);
extern AXTextMarkerRef AXTextMarkerRangeCopyEndMarker(AXTextMarkerRangeRef textMarkerRange);

extern OSStatus SetApplicationIsDaemon(Boolean isDaemon);

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static void test_abi_layout(void) {
    check_bool("abi.psn_size_8", sizeof(ProcessSerialNumber) == 8);
    check_bool("abi.procinfo_size_72", sizeof(ProcessInfoRec) == 72);
    check_bool("abi.procinfo_name_off_4", offsetof(ProcessInfoRec, processName) == 4);
    check_bool("abi.procinfo_num_off_12", offsetof(ProcessInfoRec, processNumber) == 12);
    check_bool("abi.procinfo_mode_off_28", offsetof(ProcessInfoRec, processMode) == 28);
    check_bool("abi.procinfo_ref_off_64", offsetof(ProcessInfoRec, processAppRef) == 64);
}

static void test_process_manager(void) {
    check_bool("pm.get_current_null", GetCurrentProcess(NULL) == paramErr);

    ProcessSerialNumber psn1 = {0, 0};
    ProcessSerialNumber psn2 = {0, 0};
    OSErr e1 = GetCurrentProcess(&psn1);
    OSErr e2 = GetCurrentProcess(&psn2);
    check_bool("pm.get_current_ok", e1 == noErr && e2 == noErr);
    check_bool("pm.get_current_nonzero",
               psn1.highLongOfPSN != 0 || psn1.lowLongOfPSN != kNoProcess);
    check_bool("pm.get_current_stable",
               psn1.highLongOfPSN == psn2.highLongOfPSN && psn1.lowLongOfPSN == psn2.lowLongOfPSN);

    check_bool("pm.get_next_null", GetNextProcess(NULL) == paramErr);
    ProcessSerialNumber iter = {0, kNoProcess};
    int count = 0;
    OSErr nextErr = noErr;
    while (count < 4096) {
        nextErr = GetNextProcess(&iter);
        if (nextErr != noErr) {
            break;
        }
        count++;
    }
    check_bool("pm.get_next_found_any", count >= 1);
    check_bool("pm.get_next_ends_procNotFound", nextErr == procNotFound);

    ProcessSerialNumber cur = {0, kCurrentProcess};
    ProcessInfoRec info;
    memset(&info, 0, sizeof(info));

    unsigned char pname[256];
    memset(pname, 0, sizeof(pname));
    info.processInfoLength = (UInt32)sizeof(ProcessInfoRec);
    info.processName = pname;
    OSErr ie = GetProcessInformation(&cur, &info);
    check_bool("pm.get_info_cur_ok", ie == noErr);
    check_bool("pm.get_info_len_matches", info.processInfoLength == sizeof(ProcessInfoRec));
    check_bool("pm.get_info_psn_matches", info.processNumber.highLongOfPSN == psn1.highLongOfPSN &&
                                              info.processNumber.lowLongOfPSN == psn1.lowLongOfPSN);
    check_bool("pm.get_info_name_nonempty", pname[0] > 0);

    ProcessInfoRec infoNoName;
    memset(&infoNoName, 0, sizeof(infoNoName));
    infoNoName.processInfoLength = (UInt32)sizeof(ProcessInfoRec);
    infoNoName.processName = NULL;
    check_bool("pm.get_info_null_name_ok", GetProcessInformation(&cur, &infoNoName) == noErr);

    ProcessSerialNumber bogus = {0xdeadbeefU, 0xdeadbeefU};
    check_bool("pm.get_info_bogus_err", GetProcessInformation(&bogus, &infoNoName) != noErr);

    check_bool("pm.copy_dict_null", ProcessInformationCopyDictionary(
                                        NULL, kProcessDictionaryIncludeAllInformationMask) == NULL);
    CFDictionaryRef dict =
        ProcessInformationCopyDictionary(&cur, kProcessDictionaryIncludeAllInformationMask);
    check_bool("pm.copy_dict_nonnull",
               dict != NULL && CFGetTypeID(dict) == CFDictionaryGetTypeID());
    int pidMatch = 0;
    int hasName = 0;
    if (dict) {
        CFTypeRef pidVal = CFDictionaryGetValue(dict, CFSTR("pid"));
        if (pidVal && CFGetTypeID(pidVal) == CFNumberGetTypeID()) {
            int32_t pid32 = -1;
            if (CFNumberGetValue((CFNumberRef)pidVal, kCFNumberSInt32Type, &pid32)) {
                pidMatch = (pid32 == (int32_t)getpid());
            }
        }
        CFTypeRef nameVal = CFDictionaryGetValue(dict, kCFBundleNameKey);
        if (nameVal && CFGetTypeID(nameVal) == CFStringGetTypeID() &&
            CFStringGetLength((CFStringRef)nameVal) > 0) {
            hasName = 1;
        }
        CFRelease(dict);
    }
    check_bool("pm.copy_dict_pid_matches", pidMatch);
    check_bool("pm.copy_dict_has_bundle_name", hasName);

    check_bool("pm.transform_null",
               TransformProcessType(NULL, kProcessTransformToForegroundApplication) == paramErr);
    check_bool("pm.transform_bad_state", TransformProcessType(&cur, 99) == paramErr);
    check_bool("pm.transform_uielement_ok",
               TransformProcessType(&cur, kProcessTransformToUIElementApplication) == noErr);
    check_bool("pm.transform_foreground_ok",
               TransformProcessType(&cur, kProcessTransformToForegroundApplication) == noErr);

    check_bool("pm.set_front_null", SetFrontProcess(NULL) == paramErr);
    OSErr sfCur = SetFrontProcess(&cur);
    check_bool("pm.set_front_cur_valid",
               sfCur == noErr || sfCur == paramErr || sfCur == procNotFound);
    check_bool("pm.set_front_bogus_err", SetFrontProcess(&bogus) != noErr);

    check_bool("pm.set_daemon_false_ok", SetApplicationIsDaemon(false) == noErr);
}

static void test_uazoom(void) {
    check_bool("ua.zoom_enabled_default_false", UAZoomEnabled() == false);

    CGRect rect = CGRectMake(10.0, 20.0, 200.0, 100.0);
    CGRect hl = CGRectMake(15.0, 25.0, 40.0, 20.0);
    check_bool("ua.zoom_focus_null_rect",
               UAZoomChangeFocus(NULL, NULL, kUAZoomFocusTypeOther) == paramErr);
    check_bool("ua.zoom_focus_bad_type", UAZoomChangeFocus(&rect, NULL, 99) == paramErr);
    check_bool("ua.zoom_focus_other_ok",
               UAZoomChangeFocus(&rect, NULL, kUAZoomFocusTypeOther) == noErr);
    check_bool("ua.zoom_focus_insertion_ok",
               UAZoomChangeFocus(&rect, &hl, kUAZoomFocusTypeInsertionPoint) == noErr);
}

static void test_ax_text_marker(void) {
    CFTypeID markerTid = AXTextMarkerGetTypeID();
    CFTypeID rangeTid = AXTextMarkerRangeGetTypeID();
    check_bool("ax.marker_typeid_valid", markerTid != 0);
    check_bool("ax.range_typeid_valid", rangeTid != 0);
    check_bool("ax.typeids_distinct", markerTid != rangeTid);

    UInt8 buf1[8] = {0x10, 0x20, 0x30, 0x40, 0x55, 0x66, 0x77, 0x88};
    const UInt8 buf2[8] = {0x10, 0x20, 0x30, 0x40, 0x55, 0x66, 0x77, 0x88};
    const UInt8 buf3[4] = {0xAA, 0xBB, 0xCC, 0xDD};

    AXTextMarkerRef m1 = AXTextMarkerCreate(kCFAllocatorDefault, buf1, 8);
    AXTextMarkerRef m2 = AXTextMarkerCreate(kCFAllocatorDefault, buf2, 8);
    AXTextMarkerRef m3 = AXTextMarkerCreate(kCFAllocatorDefault, buf3, 4);

    /* Mutate source buffer to verify AXTextMarkerCreate copied the bytes */
    memset(buf1, 0, sizeof(buf1));

    check_bool("ax.marker_created", m1 != NULL && m2 != NULL && m3 != NULL);
    check_bool("ax.marker_cftypeid", m1 != NULL && CFGetTypeID(m1) == markerTid);
    check_bool("ax.marker_length",
               AXTextMarkerGetLength(m1) == 8 && AXTextMarkerGetLength(m3) == 4);
    check_bool("ax.marker_bytes_copied", AXTextMarkerGetBytePtr(m1) != NULL &&
                                             memcmp(AXTextMarkerGetBytePtr(m1), buf2, 8) == 0);
    check_bool("ax.marker_equal_same", CFEqual(m1, m2) == true);
    check_bool("ax.marker_equal_diff", CFEqual(m1, m3) == false);
    check_bool("ax.marker_hash_equal", CFHash(m1) == CFHash(m2));

    AXTextMarkerRangeRef r1 = AXTextMarkerRangeCreate(kCFAllocatorDefault, m1, m3);
    AXTextMarkerRangeRef r2 = AXTextMarkerRangeCreate(kCFAllocatorDefault, m2, m3);
    AXTextMarkerRangeRef r3 = AXTextMarkerRangeCreate(kCFAllocatorDefault, m3, m1);

    check_bool("ax.range_created", r1 != NULL && r2 != NULL && r3 != NULL);
    check_bool("ax.range_cftypeid", r1 != NULL && CFGetTypeID(r1) == rangeTid);
    check_bool("ax.range_equal_same", CFEqual(r1, r2) == true);
    check_bool("ax.range_equal_diff", CFEqual(r1, r3) == false);
    check_bool("ax.range_hash_equal", CFHash(r1) == CFHash(r2));

    AXTextMarkerRef copiedStart = AXTextMarkerRangeCopyStartMarker(r1);
    AXTextMarkerRef copiedEnd = AXTextMarkerRangeCopyEndMarker(r1);
    check_bool("ax.range_copy_nonnull", copiedStart != NULL && copiedEnd != NULL);
    check_bool("ax.range_copy_start_eq", copiedStart != NULL && CFEqual(copiedStart, m1) == true);
    check_bool("ax.range_copy_end_eq", copiedEnd != NULL && CFEqual(copiedEnd, m3) == true);

    /* Release range & originals before copied markers to verify Copy Rule retain */
    CFRelease(r1);
    CFRelease(r2);
    CFRelease(r3);
    CFRelease(m1);
    CFRelease(m2);
    CFRelease(m3);

    check_bool("ax.range_copy_survives_release",
               AXTextMarkerGetLength(copiedStart) == 8 &&
                   memcmp(AXTextMarkerGetBytePtr(copiedStart), buf2, 8) == 0 &&
                   AXTextMarkerGetLength(copiedEnd) == 4 &&
                   memcmp(AXTextMarkerGetBytePtr(copiedEnd), buf3, 4) == 0);

    CFRelease(copiedStart);
    CFRelease(copiedEnd);
}

int main(void) {
    test_abi_layout();
    test_process_manager();
    test_uazoom();
    test_ax_text_marker();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-HISERVICES-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
