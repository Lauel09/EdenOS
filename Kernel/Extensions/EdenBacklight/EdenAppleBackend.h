/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenAppleBackend.h -- Clean-room MacBook backlight discovery backend:
 *   - Intel MacBook APP000B gmux presence/safety check so iGPU PWM never
 *     mutates the wrong panel owner.
 *   - Apple Silicon DeviceTree ("apple,backlight", "apple,disp0", "apple,dcp")
 *     and SMC ("apple,smc") read-only property discovery and validation.
 * Zero GPL code; zero fake stubs when hardware nodes are absent (e.g. QEMU virt).
 */

#ifndef _EDEN_APPLE_BACKEND_H
#define _EDEN_APPLE_BACKEND_H

#include <IOKit/IOTypes.h>

#include "EdenBacklightLogic.h"

class IOService;

class EdenAppleBackend
{
public:
    EdenAppleBackend();
    ~EdenAppleBackend();

    /* Read-only DeviceTree + gmux discovery. Returns true only on valid Apple DT backlight. */
    bool probe();
    void stop();

    bool isReady() const { return fInfo.valid && fNode != nullptr; }
    bool gmuxBlocksIntel() const { return eb_gmux_blocks_intel_pwm(&fGmux, nullptr); }
    const eb_apple_dt_info_t *info() const { return &fInfo; }
    const eb_gmux_info_t *gmux() const { return &fGmux; }
    eb_reason_t reason() const { return fReason; }

    bool getLevel(UInt32 *level);
    bool setLevel(UInt32 level);

private:
    bool probeGmux();
    bool probeAppleDt();
    bool readU32Prop(IOService *svc, const char *name, UInt32 *outValue);

    IOService *fNode;
    eb_apple_dt_info_t fInfo;
    eb_gmux_info_t fGmux;
    eb_reason_t fReason;
};

#endif /* _EDEN_APPLE_BACKEND_H */
