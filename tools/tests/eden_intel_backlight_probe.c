/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Guest probe for issue #415: reports whether any IOGraphics display exposes
 * the standard brightness parameter and whether EdenBacklight attached.
 * On QEMU (no usable backlight hardware) both must be false/zero, which is
 * the exact condition under which System Settings hides the Displays
 * brightness slider.
 * It also injects a consumer brightness-key event through hidd and checks that
 * an application monitor still receives both brightness directions.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <mach/mach_time.h>

#include <stdbool.h>
#include <stdio.h>
#include <time.h>

extern IOReturn IODisplayGetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float *value);

#define KEY_SENDER_ID 0x415ULL
#define KEY_USAGE_PAGE 0x0C
#define KEY_BRIGHTNESS_UP 0x6F
#define KEY_BRIGHTNESS_DOWN 0x70

typedef struct {
    int up_down;
    int down_down;
    int other;
} BrightnessKeyState;

static void key_event_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target;
    (void)sender;
    BrightnessKeyState *state = (BrightnessKeyState *)refcon;

    if (!state || !event || IOHIDEventGetType(event) != kIOHIDEventTypeKeyboard)
        return;
    if (IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown) == 0)
        return;
    CFIndex page = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsagePage);
    CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
    if (page != KEY_USAGE_PAGE) {
        state->other++;
        return;
    }
    if (usage == KEY_BRIGHTNESS_UP)
        state->up_down++;
    else if (usage == KEY_BRIGHTNESS_DOWN)
        state->down_down++;
    else
        state->other++;
}

static bool probe_app_receives_brightness_keys(void)
{
    IOHIDEventSystemClientRef client = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (!client) {
        printf("EDEN_BRIGHTNESS_KEY_APP=FAIL reason=no_client\n");
        return false;
    }
    BrightnessKeyState state = {0, 0, 0};
    IOHIDEventSystemClientRegisterEventCallback(client, key_event_cb, NULL, &state);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(),
                                             kCFRunLoopDefaultMode);

    const uint32_t usages[2] = {KEY_BRIGHTNESS_UP, KEY_BRIGHTNESS_DOWN};
    for (unsigned i = 0; i < 2; i++) {
        uint64_t ts = mach_absolute_time();
        IOHIDEventRef event = IOHIDEventCreateKeyboardEvent(
            kCFAllocatorDefault, ts, KEY_USAGE_PAGE, usages[i], true, 0);
        if (!event) {
            printf("EDEN_BRIGHTNESS_KEY_APP=FAIL reason=no_event\n");
            IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(),
                                                       kCFRunLoopDefaultMode);
            CFRelease(client);
            return false;
        }
        IOHIDEventSetSenderID(event, KEY_SENDER_ID + i);
        Boolean dispatched = IOHIDEventSystemClientDispatchEvent(client, event);
        CFRelease(event);
        if (!dispatched) {
            printf("EDEN_BRIGHTNESS_KEY_APP=FAIL reason=dispatch_failed\n");
            IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(),
                                                       kCFRunLoopDefaultMode);
            CFRelease(client);
            return false;
        }
    }

    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (;;) {
        if (state.up_down > 0 && state.down_down > 0)
            break;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((now.tv_sec - start.tv_sec) * 1000 +
                (now.tv_nsec - start.tv_nsec) / 1000000 >= 5000)
            break;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    }

    IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(),
                                               kCFRunLoopDefaultMode);
    CFRelease(client);
    bool ok = state.up_down > 0 && state.down_down > 0;
    printf("EDEN_BRIGHTNESS_KEY_APP=%s up_down=%d down_down=%d other=%d\n",
           ok ? "PASS" : "FAIL", state.up_down, state.down_down, state.other);
    return ok;
}

static int count_matching(const char *class_name)
{
    io_iterator_t iter = IO_OBJECT_NULL;
    int count = 0;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
                                     IOServiceMatching(class_name), &iter) != KERN_SUCCESS)
        return -1;
    if (iter != IO_OBJECT_NULL) {
        io_service_t service;
        while ((service = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            count++;
            IOObjectRelease(service);
        }
        IOObjectRelease(iter);
    }
    return count;
}

int main(void)
{
    CFStringRef key = CFSTR("brightness");
    io_iterator_t iter = IO_OBJECT_NULL;
    int framebuffers = 0;
    int supported = 0;
    int attached = count_matching("EdenBacklight");

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
                                     IOServiceMatching("IOFramebuffer"), &iter) == KERN_SUCCESS &&
        iter != IO_OBJECT_NULL) {
        io_service_t fb;
        while ((fb = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            float value = 0.0f;
            IOReturn err = IODisplayGetFloatParameter(fb, 0, key, &value);
            printf("framebuffer[%d] brightness err=0x%08x supported=%d value=%.3f\n",
                   framebuffers, (unsigned)err, err == kIOReturnSuccess ? 1 : 0,
                   (double)value);
            framebuffers++;
            if (err == kIOReturnSuccess)
                supported++;
            IOObjectRelease(fb);
        }
        IOObjectRelease(iter);
    }

    printf("eden_backlight_probe: framebuffers=%d brightness_supported=%d attached=%d\n",
           framebuffers, supported, attached);
    bool keys_ok = probe_app_receives_brightness_keys();
    if (framebuffers > 0 && supported == 0 && attached == 0 && keys_ok) {
        printf("EDEN_BACKLIGHT_PROBE=PASS\n");
        return 0;
    }
    printf("EDEN_BACKLIGHT_PROBE=FAIL\n");
    return 1;
}
