/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenDisplay.h - Driver-neutral kernel display KPI contract (modeset,
 * atomic page-flip, VBlank delivery, and hardware cursor; brightness is
 * owned exclusively by IODisplay).
 */
#pragma once

#include <IOKit/IOService.h>
#include <eden/EdenGPUInterface.h>
#include <stdint.h>

class EdenDisplay : public IOService {
    OSDeclareAbstractStructors(EdenDisplay);

public:
    /* Returns true if boot-args contain eden_gpu=off or eden_gpu=0. */
    static bool isGPUDisabledByBootArgs();

    /* Publish standard IORegistry discovery properties on any IOService. */
    static void publishDisplayProperties(IOService *service,
                                         uint32_t vendor,
                                         uint32_t priority,
                                         uint64_t caps);
    static void publishAcceleratorProperties(IOService *service,
                                             const char *vulkanICDPath,
                                             const char *vulkanICDName,
                                             bool isHardware,
                                             uint32_t priority);

    virtual IOReturn setDisplayMode(uint32_t width, uint32_t height,
                                    uint32_t *outWidth, uint32_t *outHeight,
                                    uint32_t *outStride) = 0;
    virtual IOReturn flushRect(uint32_t x, uint32_t y,
                               uint32_t width, uint32_t height) = 0;
    virtual IOReturn pageFlip(const eden_gpu_page_flip_req_t *req,
                              eden_gpu_vblank_info_t *outVBlank);
    virtual IOReturn waitVBlank(uint32_t scanoutId, uint32_t timeoutMs,
                                eden_gpu_vblank_info_t *outVBlank);
    virtual IOReturn updateCursor(uint32_t x, uint32_t y,
                                  uint32_t hotX, uint32_t hotY, bool visible);
    virtual IOReturn moveCursor(uint32_t x, uint32_t y);
    virtual IOReturn setCursorImage(const void *bgraPixels, uint32_t sizeBytes,
                                    uint32_t width, uint32_t height);
    virtual IOReturn getDisplayCapabilities(eden_gpu_capabilities_t *outCaps) = 0;
};
