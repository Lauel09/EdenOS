/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Project
 * Contributor email: dev@edenos.org
 * Year: 2026
 *
 * Guest probe for issue #415: reports whether any IOGraphics display exposes
 * the standard brightness parameter and whether EdenIntelBacklight attached.
 * On QEMU (no 8086:8A56 hardware) both must be false/zero, which is the exact
 * condition under which System Settings hides the Displays brightness slider.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#include <stdio.h>

extern IOReturn IODisplayGetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float *value);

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
    int attached = count_matching("EdenIntelBacklight");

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
    if (framebuffers > 0 && supported == 0 && attached == 0) {
        printf("EDEN_BACKLIGHT_PROBE=PASS\n");
        return 0;
    }
    printf("EDEN_BACKLIGHT_PROBE=FAIL\n");
    return 1;
}
