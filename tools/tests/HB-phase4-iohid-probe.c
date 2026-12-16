/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-phase4-iohid-probe: Phase 4 Pillar A end-to-end verification probe.
 *
 * Verifies:
 *   1. bootstrap_look_up("com.apple.iohideventsystem") succeeds and
 *      bootstrap_check_in hijack is rejected (proving launchd owns & handed
 *      off the Mach service to hidd).
 *   2. IOHIDEventSystemClient subscribes and enumerates kernel
 *      RavynVirtIOHID IOHIDEventService providers (keyboard, tablet, mouse).
 *   3. Synthetic IOHIDEvent injection (key down/up, pointer move + button)
 *      round-trips through com.apple.iohideventsystem with exact timestamps,
 *      senderIDs, usage pages/usages, coordinates, and button masks.
 *   4. (--hw mode) Real QEMU virtio-keyboard / virtio-tablet / virtio-mouse
 *      hardware events injected via QMP flow cleanly through RavynVirtIOHID
 *      -> IOHIDFamily -> IOSharedDataQueue -> hidd -> Mach IPC -> client.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include <mach/mach.h>
#include <mach/bootstrap.h>
#include <servers/bootstrap.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "IOHIDEvent.h"
#include "IOHIDEventSystemClientPrivate.h"
#include "W2HIDWire.h"

#define SYNTH_SENDER_KBD  0x00000000CAFE0001ULL
#define SYNTH_SENDER_PTR  0x00000000CAFE0002ULL
#define SYNTH_TS_KBD_DN   0x1122334455660001ULL
#define SYNTH_TS_KBD_UP   0x1122334455660002ULL
#define SYNTH_TS_PTR_DN   0x1122334455660003ULL
#define SYNTH_TS_PTR_UP   0x1122334455660004ULL

typedef struct {
    int synthKeyDown;
    int synthKeyUp;
    int synthPtrDown;
    int synthPtrUp;

    int hwKeyDown;
    int hwKeyUp;
    int hwTabMove;
    int hwBtnDown;
    int hwBtnUp;
    int hwMouseRel;
    uint64_t hwBtnSender;

    int totalEvents;
} ProbeState;

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static bool near_d(double a, double b, double eps)
{
    return fabs(a - b) <= eps;
}

static void on_hid_event(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target;
    (void)sender;
    ProbeState *st = (ProbeState *)refcon;
    if (!st || !event) return;

    IOHIDEventType type = IOHIDEventGetType(event);
    uint64_t ts = IOHIDEventGetTimeStamp(event);
    uint64_t sid = IOHIDEventGetSenderID(event);
    st->totalEvents++;

    if (type == kIOHIDEventTypeKeyboard) {
        CFIndex page = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsagePage);
        CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);

        printf("EV kbd sender=0x%llx ts=0x%llx page=0x%lx usage=0x%lx down=%ld\n",
            (unsigned long long)sid, (unsigned long long)ts,
            (unsigned long)page, (unsigned long)usage, (long)down);
        fflush(stdout);

        if (sid == SYNTH_SENDER_KBD) {
            if (ts == SYNTH_TS_KBD_DN && page == 0x07 && usage == 0x04 && down == 1)
                st->synthKeyDown++;
            else if (ts == SYNTH_TS_KBD_UP && page == 0x07 && usage == 0x04 && down == 0)
                st->synthKeyUp++;
        } else if (ts > 0 && page == 0x07 && usage == 0x04) {
            if (down == 1) st->hwKeyDown++;
            else if (down == 0) st->hwKeyUp++;
        }
    } else if (type == kIOHIDEventTypePointer) {
        double x = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
        double y = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
        CFIndex mask = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);

        printf("EV ptr sender=0x%llx ts=0x%llx x=%.4f y=%.4f btn=0x%lx\n",
            (unsigned long long)sid, (unsigned long long)ts,
            x, y, (unsigned long)mask);
        fflush(stdout);

        if (sid == SYNTH_SENDER_PTR) {
            if (ts == SYNTH_TS_PTR_DN && near_d(x, 123.5, 0.01) &&
                near_d(y, -45.25, 0.01) && mask == 1)
                st->synthPtrDown++;
            else if (ts == SYNTH_TS_PTR_UP && near_d(x, 0.0, 0.01) &&
                     near_d(y, 0.0, 0.01) && mask == 0)
                st->synthPtrUp++;
        } else if (ts > 0) {
            if (near_d(x, 0.5, 0.05) && near_d(y, 0.25, 0.05))
                st->hwTabMove++;
            if (mask & 1) {
                st->hwBtnDown++;
                st->hwBtnSender = sid;
            } else if (st->hwBtnDown > 0 && mask == 0 && sid == st->hwBtnSender && !near_d(x, 12.0, 0.2)) {
                st->hwBtnUp++;
            }
            if (near_d(x, 12.0, 0.2) && near_d(y, -8.0, 0.2))
                st->hwMouseRel++;
        }
    }
}

static bool synth_done(const ProbeState *st)
{
    return st->synthKeyDown >= 1 && st->synthKeyUp >= 1 &&
           st->synthPtrDown >= 1 && st->synthPtrUp >= 1;
}

static bool hw_done(const ProbeState *st)
{
    return st->hwKeyDown >= 1 && st->hwKeyUp >= 1 &&
           st->hwTabMove >= 1 && st->hwBtnDown >= 1 &&
           st->hwBtnUp >= 1 && st->hwMouseRel >= 1;
}

int main(int argc, char *argv[])
{
    bool runHW = false;
    int failures = 0;

    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hw") == 0)
            runHW = true;
    }

    printf("HB-PHASE4-IOHID-START hw=%d\n", runHW ? 1 : 0);

    /* 1. Verify launchd bootstrap service lookup & ownership */
    mach_port_t bs = MACH_PORT_NULL;
    mach_port_t svcPort = MACH_PORT_NULL;
    kern_return_t kr = task_get_bootstrap_port(mach_task_self(), &bs);
    if (kr != KERN_SUCCESS || bs == MACH_PORT_NULL) {
        printf("FAIL: task_get_bootstrap_port kr=0x%x\n", kr);
        return 1;
    }
    kr = bootstrap_look_up(bs, W2_HID_SERVICE_NAME, &svcPort);
    if (kr != BOOTSTRAP_SUCCESS || svcPort == MACH_PORT_NULL) {
        printf("FAIL: bootstrap_look_up(%s) kr=0x%x\n", W2_HID_SERVICE_NAME, kr);
        return 1;
    }
    printf("PASS: bootstrap_look_up(%s) port=0x%x\n", W2_HID_SERVICE_NAME, svcPort);
    mach_port_deallocate(mach_task_self(), svcPort);

    mach_port_t hijackPort = MACH_PORT_NULL;
    kr = bootstrap_check_in(bs, W2_HID_SERVICE_NAME, &hijackPort);
    if (kr == BOOTSTRAP_SUCCESS) {
        printf("FAIL: bootstrap_check_in unexpectedly succeeded (service not owned by hidd)\n");
        failures++;
    } else {
        printf("PASS: bootstrap_check_in hijack rejected kr=0x%x\n", kr);
    }

    /* 2. Subscribe via IOHIDEventSystemClient and inspect kernel HID services */
    IOHIDEventSystemClientRef client = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (!client) {
        printf("FAIL: IOHIDEventSystemClientCreateWithType returned NULL\n");
        return 1;
    }

    ProbeState st;
    memset(&st, 0, sizeof(st));
    IOHIDEventSystemClientRegisterEventCallback(client, on_hid_event, NULL, &st);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    CFArrayRef services = IOHIDEventSystemClientCopyServices(client);
    CFIndex svcCount = services ? CFArrayGetCount(services) : 0;
    int kbdCount = 0, ptrCount = 0, tabletCount = 0, mouseCount = 0;

    for (CFIndex i = 0; i < svcCount; i++) {
        IOHIDServiceClientRef s = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(services, i);
        CFTypeRef pPage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsagePage"));
        CFTypeRef pUsage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsage"));
        CFTypeRef pProd = IOHIDServiceClientCopyProperty(s, CFSTR("Product"));
        CFTypeRef pReg = IOHIDServiceClientCopyProperty(s, CFSTR("RegistryID"));
        int page = 0, usage = 0;
        int64_t reg = 0;
        char prod[64] = "";
        if (pPage) { CFNumberGetValue(pPage, kCFNumberIntType, &page); CFRelease(pPage); }
        if (pUsage) { CFNumberGetValue(pUsage, kCFNumberIntType, &usage); CFRelease(pUsage); }
        if (pReg) { CFNumberGetValue(pReg, kCFNumberSInt64Type, &reg); CFRelease(pReg); }
        if (pProd) { CFStringGetCString(pProd, prod, sizeof(prod), kCFStringEncodingUTF8); CFRelease(pProd); }
        printf("SVC[%ld] reg=%lld page=%d usage=%d product=%s\n",
            (long)i, (long long)reg, page, usage, prod);
        if (page == 1 && usage == 6) kbdCount++;
        if (page == 1 && usage == 2) ptrCount++;
        if (strstr(prod, "Tablet")) tabletCount++;
        if (strstr(prod, "Mouse")) mouseCount++;
    }
    if (services) CFRelease(services);

    if (runHW) {
        if (kbdCount >= 1 && tabletCount >= 1 && mouseCount >= 1) {
            printf("PASS: hardware services enumerated total=%ld kbd=%d tablet=%d mouse=%d\n",
                (long)svcCount, kbdCount, tabletCount, mouseCount);
        } else {
            printf("FAIL: expected kbd+tablet+mouse services, got total=%ld kbd=%d ptr=%d tablet=%d mouse=%d\n",
                (long)svcCount, kbdCount, ptrCount, tabletCount, mouseCount);
            failures++;
        }
    } else {
        printf("PASS: CopyServices returned %ld services (kbd=%d ptr=%d)\n",
            (long)svcCount, kbdCount, ptrCount);
    }

    /* 3. Synthetic event injection round-trip */
    IOHIDEventRef ev1 = IOHIDEventCreateKeyboardEvent(
        kCFAllocatorDefault, SYNTH_TS_KBD_DN, 0x07, 0x04, true, 0);
    IOHIDEventSetSenderID(ev1, SYNTH_SENDER_KBD);

    IOHIDEventRef ev2 = IOHIDEventCreateKeyboardEvent(
        kCFAllocatorDefault, SYNTH_TS_KBD_UP, 0x07, 0x04, false, 0);
    IOHIDEventSetSenderID(ev2, SYNTH_SENDER_KBD);

    IOHIDEventRef ev3 = IOHIDEventCreateRelativePointerEvent(
        kCFAllocatorDefault, SYNTH_TS_PTR_DN, 123.5, -45.25, 0.0, 1, 0);
    IOHIDEventSetSenderID(ev3, SYNTH_SENDER_PTR);

    IOHIDEventRef ev4 = IOHIDEventCreateRelativePointerEvent(
        kCFAllocatorDefault, SYNTH_TS_PTR_UP, 0.0, 0.0, 0.0, 0, 0);
    IOHIDEventSetSenderID(ev4, SYNTH_SENDER_PTR);

    bool d1 = IOHIDEventSystemClientDispatchEvent(client, ev1);
    bool d2 = IOHIDEventSystemClientDispatchEvent(client, ev2);
    bool d3 = IOHIDEventSystemClientDispatchEvent(client, ev3);
    bool d4 = IOHIDEventSystemClientDispatchEvent(client, ev4);
    CFRelease(ev1); CFRelease(ev2); CFRelease(ev3); CFRelease(ev4);

    if (!(d1 && d2 && d3 && d4)) {
        printf("FAIL: synthetic DispatchEvent returned %d %d %d %d\n", d1, d2, d3, d4);
        failures++;
    }

    double deadline = now_sec() + 5.0;
    while (!synth_done(&st) && now_sec() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    }

    if (synth_done(&st)) {
        printf("PASS: synthetic round-trip keyDown=%d keyUp=%d ptrDown=%d ptrUp=%d\n",
            st.synthKeyDown, st.synthKeyUp, st.synthPtrDown, st.synthPtrUp);
    } else {
        printf("FAIL: synthetic round-trip incomplete keyDown=%d keyUp=%d ptrDown=%d ptrUp=%d\n",
            st.synthKeyDown, st.synthKeyUp, st.synthPtrDown, st.synthPtrUp);
        failures++;
    }

    /* 4. Real hardware virtio-input round-trip via QMP */
    if (runHW) {
        printf("HB-IOHID-HW-READY\n");
        fflush(stdout);

        double hwDeadline = now_sec() + 20.0;
        while (!hw_done(&st) && now_sec() < hwDeadline) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        }

        if (hw_done(&st)) {
            printf("PASS: hardware virtio-input round-trip keyDown=%d keyUp=%d tabMove=%d btnDown=%d btnUp=%d mouseRel=%d\n",
                st.hwKeyDown, st.hwKeyUp, st.hwTabMove, st.hwBtnDown, st.hwBtnUp, st.hwMouseRel);
        } else {
            printf("FAIL: hardware virtio-input incomplete keyDown=%d keyUp=%d tabMove=%d btnDown=%d btnUp=%d mouseRel=%d\n",
                st.hwKeyDown, st.hwKeyUp, st.hwTabMove, st.hwBtnDown, st.hwBtnUp, st.hwMouseRel);
            failures++;
        }
    }

    IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(client);

    if (failures == 0) {
        printf("HB-PHASE4-IOHID-PASS totalEvents=%d\n", st.totalEvents);
        return 0;
    }
    printf("HB-PHASE4-IOHID-FAIL failures=%d totalEvents=%d\n", failures, st.totalEvents);
    return 1;
}
