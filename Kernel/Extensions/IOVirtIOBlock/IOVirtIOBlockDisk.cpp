/*
 * IOVirtIOBlockDisk.cpp - the IOKit disk in front of the virtio_blk bridge.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include "IOVirtIOBlockDisk.h"

#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>
#include <libkern/OSAtomic.h>

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(IOVirtIOBlockDisk, IOBlockStorageDevice);

// Numbers disks in the order they appear, for names such as virtio-blk0.
static SInt32 gDiskCount = 0;

static void
setString(OSDictionary *dict, const char *key, const char *value)
{
    OSString *string = OSString::withCString(value);
    if (string) {
        dict->setObject(key, string);
        string->release();
    }
}

bool
IOVirtIOBlockDisk::initWithController(IOVirtIOBlock *controller)
{
    if (!controller || !super::init(NULL))
        return false;
    fController = controller;
    if (!publishProtocol())
        return false;
    setProperty(kIOBlockStorageDeviceTypeKey, kIOBlockStorageDeviceTypeGeneric);
    publishFeatures();
    publishLimits();

    int unit = (int)OSIncrementAtomic(&gDiskCount);
    char text[24];
    snprintf(text, sizeof(text), "virtio-blk%d", unit);
    setName(text);
    snprintf(text, sizeof(text), "%d", unit);
    setLocation(text);
    return true;
}

// Without protocol characteristics Disk Arbitration and password tools cannot
// tell that this is an internal disk, so failing to publish them is fatal.
bool
IOVirtIOBlockDisk::publishProtocol(void)
{
    OSDictionary *protocol = OSDictionary::withCapacity(2);
    OSDictionary *device = OSDictionary::withCapacity(1);
    bool published = false;
    if (protocol && device) {
        setString(protocol, kIOPropertyPhysicalInterconnectTypeKey,
            "Virtual Interface");
        setString(protocol, kIOPropertyPhysicalInterconnectLocationKey,
            kIOPropertyInternalKey);
        setString(device, kIOPropertyMediumTypeKey,
            kIOPropertyMediumTypeSolidStateKey);
        published = protocol->getCount() == 2 &&
            setProperty(kIOPropertyProtocolCharacteristicsKey, protocol);
        setProperty(kIOPropertyDeviceCharacteristicsKey, device);
    }
    OSSafeReleaseNULL(protocol);
    OSSafeReleaseNULL(device);
    return published;
}

void
IOVirtIOBlockDisk::publishFeatures(void)
{
    OSDictionary *features = OSDictionary::withCapacity(2);
    if (!features)
        return;
    if (fController->hasFlush())
        features->setObject(kIOStorageFeatureBarrier, kOSBooleanTrue);
    if (fController->hasDiscard())
        features->setObject(kIOStorageFeatureUnmap, kOSBooleanTrue);
    if (features->getCount())
        setProperty(kIOStorageFeaturesKey, features);
    features->release();
}

// Transfer limits come from what the FreeBSD driver put on its disk.
void
IOVirtIOBlockDisk::publishLimits(void)
{
    UInt64 bytes = fController->maxTransferSize();
    if (!bytes)
        bytes = 256 * 1024;
    UInt64 segments = fController->maxSegments();
    if (!segments)
        segments = 64;
    UInt32 sector = fController->blockSize();
    UInt64 blocks = sector && bytes >= sector ? bytes / sector : 1;

    const struct {
        const char *key;
        UInt64 value;
    } limits[] = {
        { kIOMaximumByteCountReadKey, bytes },
        { kIOMaximumByteCountWriteKey, bytes },
        { kIOMaximumBlockCountReadKey, blocks },
        { kIOMaximumBlockCountWriteKey, blocks },
        { kIOMaximumSegmentCountReadKey, segments },
        { kIOMaximumSegmentCountWriteKey, segments },
        { kIOMaximumSegmentByteCountReadKey, bytes },
        { kIOMaximumSegmentByteCountWriteKey, bytes },
    };
    for (unsigned i = 0; i < sizeof(limits) / sizeof(limits[0]); i++)
        setProperty(limits[i].key, limits[i].value, 64);
}

void
IOVirtIOBlockDisk::free()
{
    fController = NULL;
    super::free();
}

// The buffer stays wired until the request completes. On an error return the
// request never started, so it is unwired here and the caller completes it.
IOReturn
IOVirtIOBlockDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block,
    UInt64 nblks, IOStorageAttributes *, IOStorageCompletion *completion)
{
    if (!fController || !buffer || !completion || !nblks)
        return kIOReturnBadArgument;
    bool write = buffer->getDirection() == kIODirectionOut;
    if (write && fController->isReadOnly())
        return kIOReturnNotWritable;

    IOReturn status = buffer->prepare();
    if (status == kIOReturnSuccess) {
        status = fController->asyncReadWrite(write, block, nblks, buffer,
            completion);
        if (status != kIOReturnSuccess)
            buffer->complete();
    }
    return status;
}

// VirtIO can only flush the whole cache, so the range is not used.
IOReturn
IOVirtIOBlockDisk::doSynchronize(UInt64, UInt64, IOStorageSynchronizeOptions)
{
    return fController ? fController->flush() : kIOReturnNoDevice;
}

IOReturn
IOVirtIOBlockDisk::doSynchronizeCache(void)
{
    return doSynchronize(0, 0);
}

IOReturn
IOVirtIOBlockDisk::doUnmap(IOBlockStorageDeviceExtent *extents,
    UInt32 extentsCount, IOStorageUnmapOptions)
{
    if (!fController || !extents)
        return kIOReturnBadArgument;
    if (!fController->hasDiscard())
        return kIOReturnUnsupported;
    for (UInt32 i = 0; i < extentsCount; i++) {
        if (!extents[i].blockCount)
            continue;
        IOReturn status = fController->discard(extents[i].blockStart,
            extents[i].blockCount);
        if (status != kIOReturnSuccess)
            return status;
    }
    return kIOReturnSuccess;
}

static IOReturn
answer(bool *out, bool value)
{
    if (!out)
        return kIOReturnBadArgument;
    *out = value;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportBlockSize(UInt64 *blockSize)
{
    if (!fController || !blockSize)
        return kIOReturnBadArgument;
    *blockSize = fController->blockSize();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    if (!fController || !maxBlock)
        return kIOReturnBadArgument;
    UInt64 count = fController->blockCount();
    *maxBlock = count ? count - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOBlockDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (changedState)
        *changedState = false;
    return answer(mediaPresent, fController != NULL);
}

IOReturn
IOVirtIOBlockDisk::reportWriteProtection(bool *isWriteProtected)
{
    if (!fController)
        return kIOReturnBadArgument;
    return answer(isWriteProtected, fController->isReadOnly());
}

IOReturn
IOVirtIOBlockDisk::reportRemovability(bool *isRemovable)
{
    return answer(isRemovable, false);
}

IOReturn
IOVirtIOBlockDisk::reportEjectability(bool *isEjectable)
{
    return answer(isEjectable, false);
}

UInt32
IOVirtIOBlockDisk::doGetFormatCapacities(UInt64 *capacities,
    UInt32 capacitiesMaxCount) const
{
    if (fController && capacities && capacitiesMaxCount)
        capacities[0] = fController->mediaSize();
    return 1;
}

IOReturn
IOVirtIOBlockDisk::doFormatMedia(UInt64)
{
    return kIOReturnUnsupported;
}

IOReturn
IOVirtIOBlockDisk::doEjectMedia(void)
{
    return kIOReturnUnsupported;
}

char *
IOVirtIOBlockDisk::getVendorString(void)
{
    return const_cast<char *>("VirtIO");
}

char *
IOVirtIOBlockDisk::getProductString(void)
{
    return const_cast<char *>("Block Device");
}

char *
IOVirtIOBlockDisk::getRevisionString(void)
{
    return const_cast<char *>("1.0");
}

char *
IOVirtIOBlockDisk::getAdditionalDeviceInfoString(void)
{
    return const_cast<char *>("");
}
