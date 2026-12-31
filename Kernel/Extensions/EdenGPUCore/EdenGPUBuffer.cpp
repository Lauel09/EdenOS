/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenGPUBuffer.cpp - 16 KiB-aligned physical GPU buffer implementation.
 */
#include "EdenGPUBuffer.h"

#include <IOKit/IOLib.h>
#include <eden/EdenGPUInterface.h>
#include <kern/clock.h>
#include <string.h>

#define EDEN_GPU_MAX_BUFFER_SIZE (512ULL * 1024ULL * 1024ULL)

#define super OSObject
OSDefineMetaClassAndStructors(EdenGPUBuffer, OSObject);

static inline uint64_t
alignUp16K(uint64_t n)
{
    const uint64_t mask = (uint64_t)EDEN_GPU_PAGE_SIZE - 1ULL;
    return (n + mask) & ~mask;
}

EdenGPUBuffer *
EdenGPUBuffer::withSize(uint64_t sizeBytes, uint64_t surfaceId)
{
    EdenGPUBuffer *buf = new EdenGPUBuffer;
    if (!buf)
        return NULL;
    if (!buf->initWithSize(sizeBytes, surfaceId)) {
        buf->release();
        return NULL;
    }
    return buf;
}

bool
EdenGPUBuffer::initWithSize(uint64_t sizeBytes, uint64_t surfaceId)
{
    if (!super::init())
        return false;

    fLock          = NULL;
    fMem           = NULL;
    fRequestedSize = 0;
    fAlignedSize   = 0;
    fSurfaceId     = surfaceId;
    fActiveFences  = 0;

    if (sizeBytes == 0 || sizeBytes > EDEN_GPU_MAX_BUFFER_SIZE)
        return false;

    uint64_t aligned = alignUp16K(sizeBytes);
    if (aligned < sizeBytes || aligned > EDEN_GPU_MAX_BUFFER_SIZE)
        return false;

    fLock = IOLockAlloc();
    if (!fLock)
        return false;

    fMem = IOBufferMemoryDescriptor::withOptions(
        kIOMemoryKernelUserShared | kIODirectionInOut,
        (vm_size_t)aligned,
        (vm_size_t)EDEN_GPU_PAGE_SIZE);
    if (!fMem)
        return false;

    void *va = fMem->getBytesNoCopy();
    if (va)
        bzero(va, (size_t)aligned);

    fRequestedSize = sizeBytes;
    fAlignedSize   = aligned;
    return true;
}

void
EdenGPUBuffer::free()
{
    if (fMem) {
        fMem->release();
        fMem = NULL;
    }
    if (fLock) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    super::free();
}

void *
EdenGPUBuffer::bytesNoCopy() const
{
    return fMem ? fMem->getBytesNoCopy() : NULL;
}

void
EdenGPUBuffer::pinFence()
{
    if (!fLock)
        return;
    retain();
    IOLockLock(fLock);
    fActiveFences++;
    IOLockUnlock(fLock);
}

void
EdenGPUBuffer::unpinFence()
{
    if (!fLock)
        return;
    bool decremented = false;
    bool wake = false;
    IOLockLock(fLock);
    if (fActiveFences > 0) {
        fActiveFences--;
        decremented = true;
        if (fActiveFences == 0)
            wake = true;
    }
    if (wake)
        IOLockWakeup(fLock, (void *)&fActiveFences, false);
    IOLockUnlock(fLock);
    if (decremented)
        release();
}

uint32_t
EdenGPUBuffer::activeFenceCount() const
{
    if (!fLock)
        return 0;
    IOLockLock(fLock);
    uint32_t c = fActiveFences;
    IOLockUnlock(fLock);
    return c;
}

IOReturn
EdenGPUBuffer::waitIdle(uint32_t timeoutMs)
{
    if (!fLock)
        return kIOReturnNotReady;

    uint64_t deadline = 0;
    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);

    IOLockLock(fLock);
    while (fActiveFences > 0) {
        if (mach_absolute_time() >= deadline)
            break;
        if (IOLockSleepDeadline(fLock, (void *)&fActiveFences,
                                deadline, THREAD_UNINT) == THREAD_TIMED_OUT)
            break;
    }
    bool idle = (fActiveFences == 0);
    IOLockUnlock(fLock);
    return idle ? kIOReturnSuccess : kIOReturnTimeout;
}
