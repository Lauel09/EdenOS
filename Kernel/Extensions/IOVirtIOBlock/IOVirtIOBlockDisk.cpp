/*
 * IOVirtIOBlockDisk.cpp - the IOBlockStorageDevice published for the ported
 * FreeBSD virtio_blk disk.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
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
    if (!controller)
        return false;
    if (!init(NULL))
        return false;

    OSDictionary *protocol = OSDictionary::withCapacity(2);
    OSString *interconnect = OSString::withCString("Virtual Interface");
    OSString *location = OSString::withCString(kIOPropertyInternalKey);
    bool configured = protocol != NULL && interconnect != NULL &&
        location != NULL &&
        protocol->setObject(kIOPropertyPhysicalInterconnectTypeKey,
            interconnect) &&
        protocol->setObject(kIOPropertyPhysicalInterconnectLocationKey,
            location) &&
        setProperty(kIOPropertyProtocolCharacteristicsKey, protocol);
    OSSafeReleaseNULL(interconnect);
    OSSafeReleaseNULL(location);
    OSSafeReleaseNULL(protocol);
    if (!configured)
        return false;

    if (OSDictionary *devChars = OSDictionary::withCapacity(1)) {
        if (OSString *med = OSString::withCString(
            kIOPropertyMediumTypeSolidStateKey)) {
            devChars->setObject(kIOPropertyMediumTypeKey, med);
            med->release();
        }
        setProperty(kIOPropertyDeviceCharacteristicsKey, devChars);
        devChars->release();
    }

    fController = controller;
    setProperty(kIOBlockStorageDeviceTypeKey,
        kIOBlockStorageDeviceTypeGeneric);

    if (controller->hasFlush() || controller->hasDiscard()) {
        OSDictionary *features = OSDictionary::withCapacity(2);
        if (features) {
            if (controller->hasFlush())
                features->setObject(kIOStorageFeatureBarrier,
                    kOSBooleanTrue);
            if (controller->hasDiscard())
                features->setObject(kIOStorageFeatureUnmap,
                    kOSBooleanTrue);
            setProperty(kIOStorageFeaturesKey, features);
            features->release();
        }
    }

    UInt64 maxSegs = controller->maxSegments();
    if (maxSegs == 0)
        maxSegs = 64;
    UInt64 maxXfer = controller->maxTransferSize();
    if (maxXfer == 0)
        maxXfer = 256 * 1024;
    UInt64 maxSegBytes = maxXfer;
    UInt32 bs = controller->blockSize();
    UInt64 maxBlocks = bs ? (maxXfer / bs) : 1;
    if (maxBlocks == 0)
        maxBlocks = 1;
    setProperty(kIOMaximumSegmentCountReadKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentCountWriteKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentByteCountReadKey, maxSegBytes, 64);
    setProperty(kIOMaximumSegmentByteCountWriteKey, maxSegBytes, 64);
    setProperty(kIOMaximumByteCountReadKey, maxXfer, 64);
    setProperty(kIOMaximumByteCountWriteKey, maxXfer, 64);
    setProperty(kIOMaximumBlockCountReadKey, maxBlocks, 64);
    setProperty(kIOMaximumBlockCountWriteKey, maxBlocks, 64);

    SInt32 unit = OSIncrementAtomic(&gVirtIOBlockUnit);
    char nameBuf[32];
    char locBuf[16];
    snprintf(nameBuf, sizeof(nameBuf), "virtio-blk%d", (int)unit);
    snprintf(locBuf, sizeof(locBuf), "%d", (int)unit);
    setName(nameBuf);
    setLocation(locBuf);
    return true;
}

bool
IOVirtIOBlockDisk::start(IOService *provider)
{
    return super::start(provider);
}

void
IOVirtIOBlockDisk::stop(IOService *provider)
{
    super::stop(provider);
}

void
IOVirtIOBlockDisk::free()
{
    fController = NULL;
    super::free();
}

IOReturn
IOVirtIOBlockDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer,
    UInt64 block, UInt64 nblks, IOStorageAttributes *attributes,
    IOStorageCompletion *completion)
{
    (void)attributes;
    if (!fController || !buffer || nblks == 0 || !completion)
        return kIOReturnBadArgument;
    bool write = (buffer->getDirection() & kIODirectionOut) != 0;
    if (write && fController->isReadOnly())
        return kIOReturnNotWritable;
    IOReturn prep = buffer->prepare();
    if (prep != kIOReturnSuccess)
        return prep;
    IOReturn ret = fController->asyncReadWrite(write, block, nblks,
        buffer, completion);
    if (ret != kIOReturnSuccess)
        buffer->complete();
    return ret;
}

IOReturn
IOVirtIOBlockDisk::doSynchronize(UInt64 block, UInt64 nblks,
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

IOReturn
IOVirtIOBlockDisk::doUnmap(IOBlockStorageDeviceExtent *extents,
    UInt32 extentsCount, IOStorageUnmapOptions options)
{
    (void)options;
    if (!fController || !extents)
        return kIOReturnBadArgument;
    if (!fController->hasDiscard())
        return kIOReturnUnsupported;
    IOReturn ret = kIOReturnSuccess;
    for (UInt32 i = 0; i < extentsCount; i++) {
        if (extents[i].blockCount == 0)
            continue;
        ret = fController->discard(extents[i].blockStart,
            extents[i].blockCount);
        if (ret != kIOReturnSuccess)
            break;
    }
    return ret;
}

IOReturn IOVirtIOBlockDisk::doEjectMedia(void) { return kIOReturnUnsupported; }

IOReturn
IOVirtIOBlockDisk::doFormatMedia(UInt64 byteCapacity)
{
    (void)byteCapacity;
    return kIOReturnUnsupported;
}

UInt32
IOVirtIOBlockDisk::doGetFormatCapacities(UInt64 *capacities,
    UInt32 capacitiesMaxCount) const
{
    if (capacities && capacitiesMaxCount && fController)
        capacities[0] = fController->mediaSize();
    return 1;
}

char *IOVirtIOBlockDisk::getVendorString(void)   { return (char *)"VirtIO"; }
char *IOVirtIOBlockDisk::getProductString(void)  { return (char *)"Block Device"; }
char *IOVirtIOBlockDisk::getRevisionString(void) { return (char *)"1.0"; }
char *IOVirtIOBlockDisk::getAdditionalDeviceInfoString(void) { return (char *)""; }

IOReturn
IOVirtIOBlockDisk::reportBlockSize(UInt64 *blockSize)
{
    if (!blockSize || !fController)
        return kIOReturnBadArgument;
    *blockSize = fController->blockSize();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportEjectability(bool *isEjectable)
{
    if (isEjectable)
        *isEjectable = false;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    if (!maxBlock || !fController)
        return kIOReturnBadArgument;
    UInt64 blocks = fController->blockCount();
    *maxBlock = blocks ? blocks - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (mediaPresent)
        *mediaPresent = fController != NULL;
    if (changedState)
        *changedState = false;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportRemovability(bool *isRemovable)
{
    if (isRemovable)
        *isRemovable = false;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportWriteProtection(bool *isWriteProtected)
{
    if (!isWriteProtected || !fController)
        return kIOReturnBadArgument;
    *isWriteProtected = fController->isReadOnly();
    return kIOReturnSuccess;
}
