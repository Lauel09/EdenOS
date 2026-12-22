/* SPDX-License-Identifier: MPL-2.0 */
/*
 * iokit_app_compat_test.c
 * Host-first differential parity probe for FND-IOKIT-1:
 *   1. kIOMainPortDefault
 *   2. IOHIDEventSystemClientCreate
 *   3. IOHIDServiceClientCopyEvent
 *   4. IOHIDEventGetFloatValue
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>

#ifdef __LP64__
typedef double IOHIDFloat;
#else
typedef float IOHIDFloat;
#endif

typedef uint32_t IOHIDEventType;
typedef uint32_t IOHIDEventField;
typedef struct __IOHIDEvent *IOHIDEventRef;

enum {
    kTestEventTypeNULL = 0,
    kTestEventTypeKeyboard = 3,
    kTestEventTypeScroll = 6,
    kTestEventTypePointer = 17
};

extern IOHIDEventSystemClientRef IOHIDEventSystemClientCreate(CFAllocatorRef allocator);
extern IOHIDEventRef IOHIDServiceClientCopyEvent(IOHIDServiceClientRef service, IOHIDEventType type,
                                                 IOHIDEventRef matching, IOOptionBits options);
extern IOHIDFloat IOHIDEventGetFloatValue(IOHIDEventRef event, IOHIDEventField field);
extern double IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField field);
extern IOHIDEventRef IOHIDEventCreateKeyboardEvent(CFAllocatorRef allocator, uint64_t timeStamp,
                                                   uint32_t usagePage, uint32_t usage, Boolean down,
                                                   IOOptionBits options);
extern IOHIDEventRef IOHIDEventCreateRelativePointerEvent(CFAllocatorRef allocator,
                                                          uint64_t timeStamp, IOHIDFloat x,
                                                          IOHIDFloat y, IOHIDFloat z,
                                                          uint32_t buttonState,
                                                          IOOptionBits options);
extern IOHIDEventRef IOHIDEventCreateScrollEvent(CFAllocatorRef allocator, uint64_t timeStamp,
                                                 IOHIDFloat x, IOHIDFloat y, IOHIDFloat z,
                                                 IOOptionBits options);

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long got, long want) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%ld want=%ld\n", key, got, want);
        g_fails++;
    }
}

static void check_double(const char *key, double got, double want, double tol) {
    g_checks++;
    if (fabs(got) < 1e-12) {
        got = 0.0;
    }
    printf("CHECK %s: %.4f\n", key, got);
    if (fabs(got - want) > tol) {
        fprintf(stderr, "FAIL %s: got=%.6f want=%.6f\n", key, got, want);
        g_fails++;
    }
}

int main(void) {
    /* 1. kIOMainPortDefault */
    check_int("main_port_default_val", (long)kIOMainPortDefault, (long)MACH_PORT_NULL);
    check_int("main_port_eq_master", (kIOMainPortDefault == kIOMasterPortDefault) ? 1 : 0, 1);
    check_int("main_port_size", (long)sizeof(kIOMainPortDefault), (long)sizeof(mach_port_t));

    /* 2. IOHIDEventSystemClientCreate (default & NULL allocator) */
    IOHIDEventSystemClientRef c_def = IOHIDEventSystemClientCreate(kCFAllocatorDefault);
    IOHIDEventSystemClientRef c_null = IOHIDEventSystemClientCreate(NULL);
    IOHIDEventSystemClientRef c_simple =
        IOHIDEventSystemClientCreateSimpleClient(kCFAllocatorDefault);
    CFTypeID expected_tid = IOHIDEventSystemClientGetTypeID();

    check_int("client_create_default_nonnull", c_def != NULL ? 1 : 0, 1);
    check_int("client_create_default_typeid",
              (c_def != NULL && CFGetTypeID(c_def) == expected_tid) ? 1 : 0, 1);
    check_int("client_create_null_alloc_nonnull", c_null != NULL ? 1 : 0, 1);
    check_int("client_create_null_alloc_typeid",
              (c_null != NULL && CFGetTypeID(c_null) == expected_tid) ? 1 : 0, 1);
    check_int(
        "client_create_matches_simple_typeid",
        (c_def != NULL && c_simple != NULL && CFGetTypeID(c_def) == CFGetTypeID(c_simple)) ? 1 : 0,
        1);

    /* 3. IOHIDServiceClientCopyEvent */
    volatile void *copy_event_sym = (void *)&IOHIDServiceClientCopyEvent;
    check_int("copy_event_symbol_nonnull", copy_event_sym != NULL ? 1 : 0, 1);

    int copy_event_null_type_ok = 1;
    if (c_def != NULL) {
        CFArrayRef svcs = IOHIDEventSystemClientCopyServices(c_def);
        if (svcs != NULL) {
            if (CFArrayGetCount(svcs) > 0) {
                IOHIDServiceClientRef s0 = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(svcs, 0);
                IOHIDEventRef ev0 = IOHIDServiceClientCopyEvent(s0, kTestEventTypeNULL, NULL, 0);
                if (ev0 != NULL) {
                    copy_event_null_type_ok = 0;
                    CFRelease(ev0);
                }
            }
            CFRelease(svcs);
        }
    }
    check_int("copy_event_null_type_is_null", copy_event_null_type_ok, 1);

    if (c_simple != NULL) {
        CFRelease(c_simple);
    }
    if (c_null != NULL) {
        CFRelease(c_null);
    }
    if (c_def != NULL) {
        CFRelease(c_def);
    }

    /* 4. IOHIDEventGetFloatValue vs IOHIDEventGetDoubleValue */
    check_int("iohid_float_size", (long)sizeof(IOHIDFloat), (long)sizeof(double));

    IOHIDEventRef ptr = IOHIDEventCreateRelativePointerEvent(kCFAllocatorDefault, 12345ULL, 12.5,
                                                             -3.25, 0.75, 3u, 0u);
    check_int("ptr_event_nonnull", ptr != NULL ? 1 : 0, 1);
    if (ptr != NULL) {
        double want_ptr[4] = {12.5, -3.25, 0.75, 3.0};
        const char *keys_ptr[4] = {"ptr_x_float", "ptr_y_float", "ptr_z_float", "ptr_btn_float"};
        int all_eq = 1;
        for (uint32_t i = 0; i < 4; i++) {
            IOHIDEventField fld = ((uint32_t)kTestEventTypePointer << 16) | i;
            IOHIDFloat fv = IOHIDEventGetFloatValue(ptr, fld);
            double dv = IOHIDEventGetDoubleValue(ptr, fld);
            check_double(keys_ptr[i], (double)fv, want_ptr[i], 1e-4);
            if (fabs((double)fv - dv) > 1e-9) {
                all_eq = 0;
            }
        }
        check_int("ptr_float_eq_double", all_eq, 1);
        CFRelease(ptr);
    }

    IOHIDEventRef scr =
        IOHIDEventCreateScrollEvent(kCFAllocatorDefault, 12346ULL, 1.5, -2.5, 0.25, 0u);
    check_int("scr_event_nonnull", scr != NULL ? 1 : 0, 1);
    if (scr != NULL) {
        double want_scr[3] = {1.5, -2.5, 0.25};
        const char *keys_scr[3] = {"scr_x_float", "scr_y_float", "scr_z_float"};
        int all_eq = 1;
        for (uint32_t i = 0; i < 3; i++) {
            IOHIDEventField fld = ((uint32_t)kTestEventTypeScroll << 16) | i;
            IOHIDFloat fv = IOHIDEventGetFloatValue(scr, fld);
            double dv = IOHIDEventGetDoubleValue(scr, fld);
            check_double(keys_scr[i], (double)fv, want_scr[i], 1e-4);
            if (fabs((double)fv - dv) > 1e-9) {
                all_eq = 0;
            }
        }
        check_int("scr_float_eq_double", all_eq, 1);
        CFRelease(scr);
    }

    IOHIDEventRef scr2 =
        IOHIDEventCreateScrollEvent(kCFAllocatorDefault, 12347ULL, 0.0, -0.5, 100.125, 0u);
    check_int("scr2_event_nonnull", scr2 != NULL ? 1 : 0, 1);
    if (scr2 != NULL) {
        check_double(
            "scr2_zero_float",
            (double)IOHIDEventGetFloatValue(scr2, ((uint32_t)kTestEventTypeScroll << 16) | 0u), 0.0,
            1e-4);
        check_double(
            "scr2_neghalf_float",
            (double)IOHIDEventGetFloatValue(scr2, ((uint32_t)kTestEventTypeScroll << 16) | 1u),
            -0.5, 1e-4);
        check_double(
            "scr2_frac_float",
            (double)IOHIDEventGetFloatValue(scr2, ((uint32_t)kTestEventTypeScroll << 16) | 2u),
            100.125, 1e-4);
        CFRelease(scr2);
    }

    IOHIDEventRef kbd = IOHIDEventCreateKeyboardEvent(kCFAllocatorDefault, 12348ULL, 7u, 4u, 1, 0u);
    check_int("kbd_event_nonnull", kbd != NULL ? 1 : 0, 1);
    if (kbd != NULL) {
        double want_kbd[3] = {7.0, 4.0, 1.0};
        const char *keys_kbd[3] = {"kbd_usage_page_float", "kbd_usage_float", "kbd_down_float"};
        int all_eq = 1;
        for (uint32_t i = 0; i < 3; i++) {
            IOHIDEventField fld = ((uint32_t)kTestEventTypeKeyboard << 16) | i;
            IOHIDFloat fv = IOHIDEventGetFloatValue(kbd, fld);
            double dv = IOHIDEventGetDoubleValue(kbd, fld);
            check_double(keys_kbd[i], (double)fv, want_kbd[i], 1e-4);
            if (fabs((double)fv - dv) > 1e-9) {
                all_eq = 0;
            }
        }
        check_int("kbd_float_eq_double", all_eq, 1);
        CFRelease(kbd);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-IOKIT-COMPAT-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
