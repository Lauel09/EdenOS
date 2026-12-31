/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenSyncObj.h - Timeline fence synchronization primitive shared across
 * MTLEvent/MTLSharedEvent, Vulkan timeline semaphores, CAMetalLayer, and
 * SkyLightServer.
 */
#pragma once

#include <IOKit/IOLocks.h>
#include <IOKit/IOReturn.h>
#include <libkern/c++/OSObject.h>
#include <stdint.h>

class EdenSyncObj : public OSObject {
    OSDeclareDefaultStructors(EdenSyncObj);

public:
    static EdenSyncObj *withInitialValue(uint64_t initialValue = 0);

    virtual void free() APPLE_KEXT_OVERRIDE;

    void     signal(uint64_t value);
    void     signalError(IOReturn error);
    IOReturn wait(uint64_t targetValue, uint32_t timeoutMs);

    uint64_t completedValue() const;
    IOReturn errorStatus() const;
    bool     isSignaled(uint64_t value) const;

private:
    bool initWithValue(uint64_t initialValue);

    IOLock  *fLock;
    uint64_t fCompletedValue;
    IOReturn fErrorStatus;
};
