/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_cgevent_test.c -- APP-SHARED-CGEVENT-1
 * Differential parity probe for CoreGraphics CGEvent and CGEventSource
 * CFRuntime registration, lifecycle, Unicode string round-trip, standard
 * integer/double fields, NULL guards, data serialization, and idle queries.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, ok ? 1 : 0);
}

static bool double_near(double a, double b, double eps) {
    return isfinite(a) && isfinite(b) && fabs(a - b) <= eps;
}

int main(int argc, char **argv) {
    bool live_idle = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--live-idle") == 0) {
            live_idle = true;
        }
    }

    setvbuf(stdout, NULL, _IONBF, 0);

    /* 1. Real CFRuntime registration & type IDs */
    CFTypeID ev_tid = CGEventGetTypeID();
    CFTypeID src_tid = CGEventSourceGetTypeID();
    CFTypeID str_tid = CFStringGetTypeID();
    CFTypeID data_tid = CFDataGetTypeID();

    check_bool("cfruntime_typeids_valid", ev_tid != 0 && src_tid != 0 && ev_tid != src_tid &&
                                              ev_tid != str_tid && ev_tid != data_tid &&
                                              src_tid != str_tid && src_tid != data_tid);

    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState);
    check_bool("source_create_nonnull", src != NULL);
    check_bool("source_cfgettypeid_match", src != NULL && CFGetTypeID(src) == src_tid);
    check_bool("source_state_id_match", src != NULL && CGEventSourceGetSourceStateID(src) ==
                                                           kCGEventSourceStateCombinedSessionState);

    if (src != NULL) {
        CFRetain(src);
        CFRelease(src);
        CGEventSourceSetKeyboardType(src, 42);
        CGEventSourceSetUserData(src, 0x123456789LL);
        CGEventSourceSetPixelsPerLine(src, 15.0);
    }
    check_bool("source_props_roundtrip",
               src != NULL && CGEventSourceGetKeyboardType(src) == 42 &&
                   CGEventSourceGetUserData(src) == 0x123456789LL &&
                   double_near(CGEventSourceGetPixelsPerLine(src), 15.0, 0.01));

    CGEventRef base_ev = CGEventCreate(src);
    check_bool("event_create_nonnull", base_ev != NULL);
    check_bool("event_cfgettypeid_match", base_ev != NULL && CFGetTypeID(base_ev) == ev_tid);
    if (base_ev != NULL) {
        CFRetain(base_ev);
        CFRelease(base_ev);
    }

    CGEventSourceRef from_ev = CGEventCreateSourceFromEvent(base_ev);
    check_bool("source_from_event_ok", from_ev != NULL && CFGetTypeID(from_ev) == src_tid &&
                                           CGEventSourceGetUserData(from_ev) == 0x123456789LL);
    check_bool("source_from_null_event", CGEventCreateSourceFromEvent(NULL) == NULL);
    if (from_ev != NULL) {
        CFRelease(from_ev);
    }
    if (base_ev != NULL) {
        CFRelease(base_ev);
    }

    /* 2. Keyboard event creation + Unicode string round-trip */
    CGEventRef kev = CGEventCreateKeyboardEvent(src, 0x0B, true);
    check_bool("kbd_create_ok",
               kev != NULL && CFGetTypeID(kev) == ev_tid && CGEventGetType(kev) == kCGEventKeyDown);
    check_bool("kbd_initial_fields",
               kev != NULL && CGEventGetIntegerValueField(kev, kCGKeyboardEventKeycode) == 0x0B &&
                   CGEventGetIntegerValueField(kev, kCGKeyboardEventKeyboardType) == 42 &&
                   CGEventGetIntegerValueField(kev, kCGEventSourceUserData) == 0x123456789LL &&
                   CGEventGetIntegerValueField(kev, kCGEventSourceStateID) ==
                       kCGEventSourceStateCombinedSessionState);

    const UniChar sample_u16[8] = {'H', 'e', 'l', 'l', 'o', 0x00E9, 0xD83D, 0xDE00};
    if (kev != NULL) {
        CGEventKeyboardSetUnicodeString(kev, 8, sample_u16);
    }

    UniCharCount actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev, 0, &actual_len, NULL);
    check_bool("unicode_length_query_max0", actual_len == 8);

    UniChar buf[32];
    for (size_t i = 0; i < 32; i++) {
        buf[i] = 0xAAAA;
    }
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev, 3, &actual_len, buf);
    check_bool("unicode_truncation_max3", actual_len == 3 && buf[0] == 'H' && buf[1] == 'e' &&
                                              buf[2] == 'l' && buf[3] == 0xAAAA);

    for (size_t i = 0; i < 32; i++) {
        buf[i] = 0xBBBB;
    }
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev, 16, &actual_len, buf);
    bool full_match = (actual_len == 8 && buf[8] == 0xBBBB);
    for (size_t i = 0; i < 8 && full_match; i++) {
        if (buf[i] != sample_u16[i]) {
            full_match = false;
        }
    }
    check_bool("unicode_full_roundtrip", full_match);

    /* Copy preserves Unicode string and is independent */
    CGEventRef kev_copy = CGEventCreateCopy(kev);
    check_bool("event_copy_nonnull_typeid",
               kev_copy != NULL && kev_copy != kev && CFGetTypeID(kev_copy) == ev_tid);
    check_bool("event_copy_null_returns_null", CGEventCreateCopy(NULL) == NULL);

    UniChar long_u16[26];
    for (size_t i = 0; i < 26; i++) {
        long_u16[i] = (UniChar)('A' + i);
    }
    if (kev != NULL) {
        CGEventKeyboardSetUnicodeString(kev, 26, long_u16);
    }
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev, 32, &actual_len, buf);
    bool long_match = (actual_len == 26);
    for (size_t i = 0; i < 26 && long_match; i++) {
        if (buf[i] != long_u16[i]) {
            long_match = false;
        }
    }
    check_bool("unicode_long_26_roundtrip", long_match);

    /* Ensure copy still has original 8-char Unicode string */
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev_copy, 16, &actual_len, buf);
    bool copy_u_match = (actual_len == 8);
    for (size_t i = 0; i < 8 && copy_u_match; i++) {
        if (buf[i] != sample_u16[i]) {
            copy_u_match = false;
        }
    }
    check_bool("unicode_copy_independent", copy_u_match);

    /* Clear Unicode string with length 0 and non-NULL pointer */
    UniChar empty_u16[1] = {0};
    if (kev != NULL) {
        CGEventKeyboardSetUnicodeString(kev, 0, empty_u16);
    }
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(kev, 16, &actual_len, buf);
    check_bool("unicode_clear_empty", actual_len == 0);

    /* NULL Unicode guards */
    actual_len = 0;
    CGEventKeyboardGetUnicodeString(NULL, 8, &actual_len, buf);
    CGEventKeyboardGetUnicodeString(NULL, 0, NULL, NULL);
    CGEventKeyboardSetUnicodeString(NULL, 8, sample_u16);
    CGEventKeyboardSetUnicodeString(kev, 8, NULL);
    check_bool("unicode_null_guards", actual_len == 0);

    if (kev != NULL) {
        CGEventKeyboardSetUnicodeString(kev, 8, sample_u16);
    }

    /* 3. Standard integer/double fields & NULL guards */
    CGEventRef mev = CGEventCreateMouseEvent(src, kCGEventRightMouseDown,
                                             CGPointMake(123.5, 456.25), kCGMouseButtonRight);
    check_bool("mouse_create_initial_fields",
               mev != NULL && CGEventGetType(mev) == kCGEventRightMouseDown &&
                   double_near(CGEventGetLocation(mev).x, 123.5, 0.01) &&
                   double_near(CGEventGetLocation(mev).y, 456.25, 0.01) &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventButtonNumber) ==
                       kCGMouseButtonRight &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventClickState) == 1);

    if (mev != NULL) {
        CGEventSetIntegerValueField(mev, kCGMouseEventNumber, 77);
        CGEventSetIntegerValueField(mev, kCGMouseEventClickState, 3);
        CGEventSetIntegerValueField(mev, kCGMouseEventButtonNumber, 2);
        CGEventSetIntegerValueField(mev, kCGMouseEventDeltaX, -17);
        CGEventSetIntegerValueField(mev, kCGMouseEventDeltaY, 24);
        CGEventSetIntegerValueField(mev, kCGMouseEventInstantMouser, 1);
        CGEventSetIntegerValueField(mev, kCGMouseEventSubtype, kCGEventMouseSubtypeTabletPoint);
        CGEventSetIntegerValueField(mev, kCGEventTargetUnixProcessID, 4321);
        CGEventSetIntegerValueField(mev, kCGEventSourceUnixProcessID, 8765);
        CGEventSetIntegerValueField(mev, kCGEventSourceUserData, 0x55AA33LL);
        CGEventSetIntegerValueField(mev, kCGEventSourceStateID, kCGEventSourceStateHIDSystemState);
        CGEventSetDoubleValueField(mev, kCGMouseEventPressure, 0.75);
    }

    check_bool("mouse_int_fields_roundtrip",
               mev != NULL && CGEventGetIntegerValueField(mev, kCGMouseEventNumber) == 77 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventClickState) == 3 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventButtonNumber) == 2 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventDeltaX) == -17 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventDeltaY) == 24 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventInstantMouser) == 1 &&
                   CGEventGetIntegerValueField(mev, kCGMouseEventSubtype) ==
                       kCGEventMouseSubtypeTabletPoint &&
                   CGEventGetIntegerValueField(mev, kCGEventTargetUnixProcessID) == 4321 &&
                   CGEventGetIntegerValueField(mev, kCGEventSourceUnixProcessID) == 8765 &&
                   CGEventGetIntegerValueField(mev, kCGEventSourceUserData) == 0x55AA33LL &&
                   CGEventGetIntegerValueField(mev, kCGEventSourceStateID) ==
                       kCGEventSourceStateHIDSystemState);

    check_bool("mouse_double_fields_roundtrip",
               mev != NULL &&
                   double_near(CGEventGetDoubleValueField(mev, kCGMouseEventDeltaX), -17.0, 0.01) &&
                   double_near(CGEventGetDoubleValueField(mev, kCGMouseEventDeltaY), 24.0, 0.01) &&
                   double_near(CGEventGetDoubleValueField(mev, kCGMouseEventPressure), 0.75, 0.02));

    if (kev != NULL) {
        CGEventSetIntegerValueField(kev, kCGKeyboardEventAutorepeat, 1);
        CGEventSetIntegerValueField(kev, kCGKeyboardEventKeycode, 0x24);
        CGEventSetIntegerValueField(kev, kCGKeyboardEventKeyboardType, 45);
    }
    check_bool("kbd_int_fields_roundtrip",
               kev != NULL && CGEventGetIntegerValueField(kev, kCGKeyboardEventAutorepeat) == 1 &&
                   CGEventGetIntegerValueField(kev, kCGKeyboardEventKeycode) == 0x24 &&
                   CGEventGetIntegerValueField(kev, kCGKeyboardEventKeyboardType) == 45);

    /* Scroll fields continue to work */
    CGEventRef sev = CGEventCreateScrollWheelEvent2(src, kCGScrollEventUnitLine, 2, 3, -2, 0);
    check_bool("scroll_fields_ok",
               sev != NULL && CGEventGetType(sev) == kCGEventScrollWheel &&
                   CGEventGetIntegerValueField(sev, kCGScrollWheelEventDeltaAxis1) == 3 &&
                   CGEventGetIntegerValueField(sev, kCGScrollWheelEventDeltaAxis2) == -2);

    /* NULL guards on getters and setters */
    CGPoint null_loc = CGEventGetLocation(NULL);
    CGPoint null_unflipped = CGEventGetUnflippedLocation(NULL);
    CGEventSetType(NULL, kCGEventKeyDown);
    CGEventSetTimestamp(NULL, 999);
    CGEventSetLocation(NULL, CGPointMake(1.0, 2.0));
    CGEventSetFlags(NULL, kCGEventFlagMaskShift);
    CGEventSourceSetKeyboardType(NULL, 42);
    CGEventSourceSetUserData(NULL, 99);
    CGEventSourceSetPixelsPerLine(NULL, 20.0);
    check_bool("null_guards_ok",
               CGEventGetType(NULL) == kCGEventNull && CGEventGetTimestamp(NULL) == 0 &&
                   double_near(null_loc.x, 0.0, 0.01) && double_near(null_loc.y, 0.0, 0.01) &&
                   double_near(null_unflipped.x, 0.0, 0.01) &&
                   double_near(null_unflipped.y, 0.0, 0.01) && CGEventGetFlags(NULL) == 0 &&
                   CGEventSourceGetKeyboardType(NULL) > 0 && CGEventSourceGetUserData(NULL) == 0 &&
                   double_near(CGEventSourceGetPixelsPerLine(NULL), 10.0, 0.01));

    /* 4. Data serialization round-trip */
    if (kev != NULL) {
        CGEventSetTimestamp(kev, 9876543210ULL);
        CGEventSetLocation(kev, CGPointMake(321.5, 654.5));
        CGEventSetFlags(kev, kCGEventFlagMaskShift | kCGEventFlagMaskCommand);
    }
    CFDataRef kdata = CGEventCreateData(kCFAllocatorDefault, kev);
    check_bool("kbd_create_data_nonnull", kdata != NULL && CFDataGetLength(kdata) > 0);
    CGEventRef krev = CGEventCreateFromData(kCFAllocatorDefault, kdata);
    actual_len = 999;
    CGEventKeyboardGetUnicodeString(krev, 16, &actual_len, buf);
    bool krev_u_match = (actual_len == 8);
    for (size_t i = 0; i < 8 && krev_u_match; i++) {
        if (buf[i] != sample_u16[i]) {
            krev_u_match = false;
        }
    }
    check_bool(
        "kbd_data_roundtrip",
        krev != NULL && CFGetTypeID(krev) == ev_tid && CGEventGetType(krev) == kCGEventKeyDown &&
            CGEventGetTimestamp(krev) == 9876543210ULL &&
            double_near(CGEventGetLocation(krev).x, 321.5, 0.01) &&
            double_near(CGEventGetLocation(krev).y, 654.5, 0.01) &&
            (CGEventGetFlags(krev) & (kCGEventFlagMaskShift | kCGEventFlagMaskCommand)) ==
                (kCGEventFlagMaskShift | kCGEventFlagMaskCommand) &&
            CGEventGetIntegerValueField(krev, kCGKeyboardEventKeycode) == 0x24 &&
            CGEventGetIntegerValueField(krev, kCGKeyboardEventAutorepeat) == 1 &&
            CGEventGetIntegerValueField(krev, kCGKeyboardEventKeyboardType) == 45 && krev_u_match);

    CFDataRef mdata = CGEventCreateData(kCFAllocatorDefault, mev);
    CGEventRef mrev = CGEventCreateFromData(kCFAllocatorDefault, mdata);
    check_bool("mouse_data_roundtrip",
               mrev != NULL && CFGetTypeID(mrev) == ev_tid &&
                   CGEventGetType(mrev) == kCGEventRightMouseDown &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventNumber) == 77 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventClickState) == 3 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventButtonNumber) == 2 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventDeltaX) == -17 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventDeltaY) == 24 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventInstantMouser) == 1 &&
                   CGEventGetIntegerValueField(mrev, kCGMouseEventSubtype) ==
                       kCGEventMouseSubtypeTabletPoint);

    const uint8_t bad_bytes[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    CFDataRef bad_data = CFDataCreate(kCFAllocatorDefault, bad_bytes, 4);
    check_bool("data_invalid_null_guards",
               CGEventCreateData(kCFAllocatorDefault, NULL) == NULL &&
                   CGEventCreateFromData(kCFAllocatorDefault, NULL) == NULL &&
                   CGEventCreateFromData(kCFAllocatorDefault, bad_data) == NULL);

    if (live_idle) {
        CFTimeInterval idle_comb_any = CGEventSourceSecondsSinceLastEventType(
            kCGEventSourceStateCombinedSessionState, kCGAnyInputEventType);
        CFTimeInterval idle_hid_any = CGEventSourceSecondsSinceLastEventType(
            kCGEventSourceStateHIDSystemState, kCGAnyInputEventType);
        CFTimeInterval idle_comb_key = CGEventSourceSecondsSinceLastEventType(
            kCGEventSourceStateCombinedSessionState, kCGEventKeyDown);
        CFTimeInterval idle_comb_mouse = CGEventSourceSecondsSinceLastEventType(
            kCGEventSourceStateCombinedSessionState, kCGEventMouseMoved);
        check_bool("live_idle_seconds_nonneg",
                   isfinite(idle_comb_any) && idle_comb_any >= 0.0 && isfinite(idle_hid_any) &&
                       idle_hid_any >= 0.0 && isfinite(idle_comb_key) && idle_comb_key >= 0.0 &&
                       isfinite(idle_comb_mouse) && idle_comb_mouse >= 0.0);
    }

    if (bad_data != NULL) {
        CFRelease(bad_data);
    }
    if (mrev != NULL) {
        CFRelease(mrev);
    }
    if (mdata != NULL) {
        CFRelease(mdata);
    }
    if (krev != NULL) {
        CFRelease(krev);
    }
    if (kdata != NULL) {
        CFRelease(kdata);
    }
    if (sev != NULL) {
        CFRelease(sev);
    }
    if (mev != NULL) {
        CFRelease(mev);
    }
    if (kev_copy != NULL) {
        CFRelease(kev_copy);
    }
    if (kev != NULL) {
        CFRelease(kev);
    }
    if (src != NULL) {
        CFRelease(src);
    }

    printf("CHECKS=%d\nFAILS=%d\nAPP-SHARED-CGEVENT-PROBE-DONE\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
