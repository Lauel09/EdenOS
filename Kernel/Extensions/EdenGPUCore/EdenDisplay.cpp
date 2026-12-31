/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenDisplay.cpp - Driver-neutral kernel display KPI helpers & defaults.
 */
#include "EdenDisplay.h"

#include <IOKit/IOLib.h>
#include <libkern/c++/OSBoolean.h>
#include <pexpert/pexpert.h>
#include <string.h>

#define super IOService
OSDefineMetaClassAndAbstractStructors(EdenDisplay, IOService);

bool
EdenDisplay::isGPUDisabledByBootArgs()
{
    char val[16];
    bzero(val, sizeof(val));
    if (PE_parse_boot_argn("eden_gpu", val, sizeof(val))) {
        if (strcmp(val, "off") == 0 || strcmp(val, "0") == 0)
            return true;
    }
    return false;
}

void
EdenDisplay::publishDisplayProperties(IOService *service,
                                      uint32_t vendor,
                                      uint32_t priority,
                                      uint64_t caps)
{
    if (!service)
        return;
    service->setProperty(EDEN_GPU_PROP_DISPLAY, kOSBooleanTrue);
    service->setProperty(EDEN_GPU_PROP_ABI_VERSION, (uint64_t)EDEN_GPU_ABI_VERSION, 32);
    service->setProperty(EDEN_GPU_PROP_VENDOR, (uint64_t)vendor, 32);
    service->setProperty(EDEN_GPU_PROP_PRIORITY, (uint64_t)priority, 32);
    service->setProperty(EDEN_GPU_PROP_CAPS, caps, 64);
}

void
EdenDisplay::publishAcceleratorProperties(IOService *service,
                                          const char *vulkanICDPath,
                                          const char *vulkanICDName,
                                          bool isHardware,
                                          uint32_t priority)
{
    if (!service)
        return;
    service->setProperty(EDEN_GPU_PROP_ACCEL, kOSBooleanTrue);
    service->setProperty(EDEN_GPU_PROP_IS_HARDWARE,
                         isHardware ? kOSBooleanTrue : kOSBooleanFalse);
    service->setProperty(EDEN_GPU_PROP_PRIORITY, (uint64_t)priority, 32);
    if (vulkanICDPath && vulkanICDPath[0])
        service->setProperty(EDEN_GPU_PROP_VK_ICD_PATH, vulkanICDPath);
    if (vulkanICDName && vulkanICDName[0])
        service->setProperty(EDEN_GPU_PROP_VK_ICD_NAME, vulkanICDName);
}

IOReturn
EdenDisplay::pageFlip(const eden_gpu_page_flip_req_t *req,
                      eden_gpu_vblank_info_t *outVBlank)
{
    (void)req;
    (void)outVBlank;
    return kIOReturnUnsupported;
}

IOReturn
EdenDisplay::waitVBlank(uint32_t scanoutId, uint32_t timeoutMs,
                        eden_gpu_vblank_info_t *outVBlank)
{
    (void)scanoutId;
    (void)timeoutMs;
    (void)outVBlank;
    return kIOReturnUnsupported;
}

IOReturn
EdenDisplay::updateCursor(uint32_t x, uint32_t y,
                          uint32_t hotX, uint32_t hotY, bool visible)
{
    (void)x; (void)y; (void)hotX; (void)hotY; (void)visible;
    return kIOReturnUnsupported;
}

IOReturn
EdenDisplay::moveCursor(uint32_t x, uint32_t y)
{
    (void)x; (void)y;
    return kIOReturnUnsupported;
}

IOReturn
EdenDisplay::setCursorImage(const void *bgraPixels, uint32_t sizeBytes,
                            uint32_t width, uint32_t height)
{
    (void)bgraPixels; (void)sizeBytes; (void)width; (void)height;
    return kIOReturnUnsupported;
}
