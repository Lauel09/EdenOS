/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenGPUBuffer.h - 16 KiB-aligned physical GPU buffer shared across CPU
 * IOSurface, Vulkan, Metal, OpenGL, VideoToolbox, and display scanout.
 */
#pragma once

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLocks.h>
#include <libkern/c++/OSObject.h>
#include <stdint.h>

class EdenGPUBuffer : public OSObject {
    OSDeclareDefaultStructors(EdenGPUBuffer);

public:
    static EdenGPUBuffer *withSize(uint64_t sizeBytes, uint64_t surfaceId = 0);

    virtual void free() APPLE_KEXT_OVERRIDE;

    IOBufferMemoryDescriptor *memoryDescriptor() const { return fMem; }
    void                     *bytesNoCopy() const;
    uint64_t                  size() const { return fRequestedSize; }
    uint64_t                  alignedSize() const { return fAlignedSize; }
    uint64_t                  surfaceID() const { return fSurfaceId; }
    void                      setSurfaceID(uint64_t id) { fSurfaceId = id; }

    /* Fence-pinned lifetime: keep buffer pinned while GPU fences reference it. */
    void     pinFence();
    void     unpinFence();
    uint32_t activeFenceCount() const;
    IOReturn waitIdle(uint32_t timeoutMs);

private:
    bool initWithSize(uint64_t sizeBytes, uint64_t surfaceId);

    IOLock                   *fLock;
    IOBufferMemoryDescriptor *fMem;
    uint64_t                  fRequestedSize;
    uint64_t                  fAlignedSize;
    uint64_t                  fSurfaceId;
    uint32_t                  fActiveFences;
};
