/*
 * IOVirtIOBlockDisk.cpp - the IOBlockStorageDevice IOVirtIOBlock publishes for
 * its disk.
 *
 * Copyright (c) 2026 The PureDarwin Project
 *
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 */
#include "IOVirtIOBlockDisk.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <libkern/OSAtomic.h>

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(IOVirtIOBlockDisk, IOBlockStorageDevice);

static SInt32 gVirtIOBlockUnit = 0;

bool
IOVirtIOBlockDisk::initWithController(IOVirtIOBlock *controller)
{
    if (!controller) return false;
    if (!init(NULL)) return false;

    // libodaccesstoken walks the storage parents looking for this dictionary
    // before creating a password verifier. Match the reference VirtIO disk.
    OSDictionary *protocol = OSDictionary::withCapacity(1);
    OSString *location = OSString::withCString(kIOPropertyInternalKey);
    bool configured = protocol != NULL && location != NULL &&
        protocol->setObject(kIOPropertyPhysicalInterconnectLocationKey, location) &&
        setProperty(kIOPropertyProtocolCharacteristicsKey, protocol);
    OSSafeReleaseNULL(location);
    OSSafeReleaseNULL(protocol);
    if (!configured) return false;

    fController = controller;
    setProperty(kIOBlockStorageDeviceTypeKey, kIOBlockStorageDeviceTypeGeneric);

    // Advertise barrier support when VIRTIO_BLK_F_FLUSH was negotiated.
    if (controller->hasFlush()) {
        OSDictionary *features = OSDictionary::withCapacity(1);
        if (features) {
            features->setObject(kIOStorageFeatureBarrier, kOSBooleanTrue);
            setProperty(kIOStorageFeaturesKey, features);
            features->release();
        }
    }

    // Advertise scatter-gather and DMA transfer limits to IOBlockStorageDriver / HFS+.
    UInt64 maxSegs = controller->maxDataDesc();
    UInt64 maxSegBytes = controller->maxSegBytes();
    UInt64 maxXferBytes = maxSegs * 4096ULL;
    if (maxXferBytes < 262144ULL)
        maxXferBytes = 262144ULL;
    setProperty(kIOMaximumSegmentCountReadKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentCountWriteKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentByteCountReadKey, maxSegBytes, 64);
    setProperty(kIOMaximumSegmentByteCountWriteKey, maxSegBytes, 64);
    setProperty(kIOMaximumByteCountReadKey, maxXferBytes, 64);
    setProperty(kIOMaximumByteCountWriteKey, maxXferBytes, 64);

    SInt32 unit = OSIncrementAtomic(&gVirtIOBlockUnit);
    char nameBuf[32];
    char locBuf[16];
    snprintf(nameBuf, sizeof(nameBuf), "virtio-blk%d", (int)unit);
    snprintf(locBuf, sizeof(locBuf), "%d", (int)unit);
    setName(nameBuf);
    setLocation(locBuf);
    return true;
}

bool IOVirtIOBlockDisk::start(IOService *provider)
{
    return super::start(provider);
}

void IOVirtIOBlockDisk::stop(IOService *provider)
{
    super::stop(provider);
}

void IOVirtIOBlockDisk::free()
{
    fController = NULL;
    super::free();
}

IOReturn
IOVirtIOBlockDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer,
                                    UInt64 block,
                                    UInt64 nblks,
                                    IOStorageAttributes *attributes,
                                    IOStorageCompletion *completion)
{
    (void)attributes;
    // An error return means not started and IOBlockStorageDriver completes the request itself.
    if (!fController || !buffer || nblks == 0)
        return kIOReturnBadArgument;

    bool write = (buffer->getDirection() & kIODirectionOut) != 0;
    if (write && fController->isReadOnly())
        return kIOReturnNotWritable;

    IOReturn prep = buffer->prepare();
    if (prep != kIOReturnSuccess)
        return prep;

    // asyncReadWrite takes ownership of buffer->complete() + IOStorage::complete().
    IOReturn ret = fController->asyncReadWrite(write, block, nblks, buffer, completion);
    if (ret != kIOReturnSuccess)
        buffer->complete();
    return ret;
}

IOReturn
IOVirtIOBlockDisk::doSynchronize(UInt64 block,
                                 UInt64 nblks,
                                 IOStorageSynchronizeOptions options)
{
    (void)block;
    (void)nblks;
    (void)options;
    return fController ? fController->flush() : kIOReturnNoDevice;
}

IOReturn
IOVirtIOBlockDisk::doSynchronizeCache(void)
{
    return doSynchronize(0, 0, 0);
}

IOReturn IOVirtIOBlockDisk::doEjectMedia(void) { return kIOReturnUnsupported; }

IOReturn IOVirtIOBlockDisk::doFormatMedia(UInt64 byteCapacity)
{
    (void)byteCapacity;
    return kIOReturnUnsupported;
}

UInt32
IOVirtIOBlockDisk::doGetFormatCapacities(UInt64 *capacities,
                                         UInt32 capacitiesMaxCount) const
{
    if (capacities && capacitiesMaxCount && fController)
        capacities[0] = fController->blockCount() * fController->blockSize();
    return 1;
}

char *IOVirtIOBlockDisk::getVendorString(void)   { return (char *)"VirtIO"; }
char *IOVirtIOBlockDisk::getProductString(void)  { return (char *)"Block Device"; }
char *IOVirtIOBlockDisk::getRevisionString(void) { return (char *)"1.0"; }
char *IOVirtIOBlockDisk::getAdditionalDeviceInfoString(void) { return (char *)""; }

IOReturn IOVirtIOBlockDisk::reportBlockSize(UInt64 *blockSize)
{
    if (!blockSize || !fController) return kIOReturnBadArgument;
    *blockSize = fController->blockSize();
    return kIOReturnSuccess;
}

IOReturn IOVirtIOBlockDisk::reportEjectability(bool *isEjectable)
{
    if (isEjectable) *isEjectable = false;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOBlockDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    if (!maxBlock || !fController) return kIOReturnBadArgument;
    UInt64 blocks = fController->blockCount();
    *maxBlock = blocks ? blocks - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOBlockDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (mediaPresent) *mediaPresent = fController != NULL;
    if (changedState) *changedState = false;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOBlockDisk::reportRemovability(bool *isRemovable)
{
    if (isRemovable) *isRemovable = false;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOBlockDisk::reportWriteProtection(bool *isWriteProtected)
{
    if (!isWriteProtected || !fController) return kIOReturnBadArgument;
    *isWriteProtected = fController->isReadOnly();
    return kIOReturnSuccess;
}
