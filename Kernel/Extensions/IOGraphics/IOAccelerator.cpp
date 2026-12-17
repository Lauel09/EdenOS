/*
 * IOAccelerator.cpp - Minimal IOAccelerator base class for EdenOS IOGraphics
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/graphics/IOAccelerator.h>

#define super IOService
OSDefineMetaClassAndStructors(IOAccelerator, IOService);

namespace {
static IOLock *gAccelIDLock = NULL;
static uint32_t gAccelRefCounts[256];
static bool gAccelInitialized = false;

static void ensureAccelInit(void)
{
    if (!gAccelInitialized) {
        gAccelIDLock = IOLockAlloc();
        bzero(gAccelRefCounts, sizeof(gAccelRefCounts));
        gAccelInitialized = true;
    }
}
} // namespace

IOReturn
IOAccelerator::createAccelID(IOOptionBits options, IOAccelID *identifier)
{
    (void)options;
    if (!identifier)
        return kIOReturnBadArgument;

    ensureAccelInit();
    if (!gAccelIDLock)
        return kIOReturnNoMemory;

    IOLockLock(gAccelIDLock);
    for (uint32_t i = 1; i < 256; i++) {
        if (gAccelRefCounts[i] == 0) {
            gAccelRefCounts[i] = 1;
            *identifier = (IOAccelID)i;
            IOLockUnlock(gAccelIDLock);
            return kIOReturnSuccess;
        }
    }
    IOLockUnlock(gAccelIDLock);
    return kIOReturnNoResources;
}

IOReturn
IOAccelerator::retainAccelID(IOOptionBits options, IOAccelID identifier)
{
    (void)options;
    ensureAccelInit();
    if (!gAccelIDLock || identifier <= 0 || identifier >= 256)
        return kIOReturnBadArgument;

    IOLockLock(gAccelIDLock);
    if (gAccelRefCounts[identifier] == 0) {
        IOLockUnlock(gAccelIDLock);
        return kIOReturnNotFound;
    }
    gAccelRefCounts[identifier]++;
    IOLockUnlock(gAccelIDLock);
    return kIOReturnSuccess;
}

IOReturn
IOAccelerator::releaseAccelID(IOOptionBits options, IOAccelID identifier)
{
    (void)options;
    ensureAccelInit();
    if (!gAccelIDLock || identifier <= 0 || identifier >= 256)
        return kIOReturnBadArgument;

    IOLockLock(gAccelIDLock);
    if (gAccelRefCounts[identifier] == 0) {
        IOLockUnlock(gAccelIDLock);
        return kIOReturnNotFound;
    }
    gAccelRefCounts[identifier]--;
    IOLockUnlock(gAccelIDLock);
    return kIOReturnSuccess;
}
