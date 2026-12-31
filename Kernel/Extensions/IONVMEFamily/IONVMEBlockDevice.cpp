/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOBlockStorageDevice for one FreeBSD NVMe namespace.
 */
#include "IONVMEBlockDevice.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(IONVMEDisk, IOBlockStorageDevice);

bool
IONVMEDisk::initWithController(IONVMEController *controller, void *ns,
    const struct nvme_eden_ns_info *info, const char *name)
{
    if (controller == NULL || ns == NULL || info == NULL || name == NULL)
        return false;
    if (!init(NULL))
        return false;

    fController = controller;
    fNamespace = ns;
    fNamespaceID = info->id;
    fBlockCount = info->nsze;
    fBlockSize = info->block_size;
    fMaxTransfer = info->max_xfer;
    if (fMaxTransfer != 0 &&
        fMaxTransfer > controller->maxTransferBytes())
        fMaxTransfer = controller->maxTransferBytes();
    if (fMaxTransfer == 0)
        fMaxTransfer = controller->maxTransferBytes();

    strlcpy(fVendor, "NVMe", sizeof(fVendor));
    strlcpy(fProduct, controller->modelString(), sizeof(fProduct));
    strlcpy(fRevision, controller->firmwareString(), sizeof(fRevision));
    strlcpy(fName, name, sizeof(fName));

    setProperty(kIOBlockStorageDeviceTypeKey,
        kIOBlockStorageDeviceTypeGeneric);
    setName(fName);
    setLocation("0");

    UInt64 maxBytes = fMaxTransfer;
    UInt64 maxBlocks = (fBlockSize > 0) ? (maxBytes / fBlockSize) : 1;
    if (maxBlocks > 65536)
        maxBlocks = 65536;
    UInt64 maxSegs = (maxBytes / 4096ULL) + 2;
    setProperty(kIOMaximumByteCountReadKey, maxBytes, 64);
    setProperty(kIOMaximumByteCountWriteKey, maxBytes, 64);
    setProperty(kIOMaximumBlockCountReadKey, maxBlocks, 64);
    setProperty(kIOMaximumBlockCountWriteKey, maxBlocks, 64);
    setProperty(kIOMaximumSegmentCountReadKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentCountWriteKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentByteCountReadKey, maxBytes, 64);
    setProperty(kIOMaximumSegmentByteCountWriteKey, maxBytes, 64);

    OSDictionary *devChars = OSDictionary::withCapacity(2);
    if (devChars != NULL) {
        OSString *med = OSString::withCString(
            kIOPropertyMediumTypeSolidStateKey);
        if (med != NULL) {
            devChars->setObject(kIOPropertyMediumTypeKey, med);
            med->release();
        }
        setProperty(kIOPropertyDeviceCharacteristicsKey, devChars);
        devChars->release();
    }

    OSDictionary *protoChars = OSDictionary::withCapacity(2);
    if (protoChars != NULL) {
        OSString *ic = OSString::withCString("PCI-Express");
        OSString *loc = OSString::withCString(kIOPropertyInternalKey);
        if (ic != NULL) {
            protoChars->setObject(kIOPropertyPhysicalInterconnectTypeKey, ic);
            ic->release();
        }
        if (loc != NULL) {
            protoChars->setObject(
                kIOPropertyPhysicalInterconnectLocationKey, loc);
            loc->release();
        }
        setProperty(kIOPropertyProtocolCharacteristicsKey, protoChars);
        protoChars->release();
    }

    if ((info->flags & 0x01) != 0) {
        OSDictionary *features = OSDictionary::withCapacity(1);
        if (features != NULL) {
            features->setObject(kIOStorageFeatureUnmap, kOSBooleanTrue);
            setProperty(kIOStorageFeaturesKey, features);
            features->release();
        }
    }
    return true;
}

bool
IONVMEDisk::start(IOService *provider)
{
    return super::start(provider);
}

void
IONVMEDisk::stop(IOService *provider)
{
    super::stop(provider);
}

void
IONVMEDisk::free(void)
{
    fController = NULL;
    fNamespace = NULL;
    super::free();
}

IOReturn
IONVMEDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block,
    UInt64 nblks, IOStorageAttributes *attributes,
    IOStorageCompletion *completion)
{
    (void)attributes;
    if (fController == NULL || buffer == NULL || completion == NULL ||
        nblks == 0)
        return kIOReturnBadArgument;
    if (block >= fBlockCount || nblks > (fBlockCount - block))
        return kIOReturnBadArgument;

    bool write = (buffer->getDirection() & kIODirectionOut) != 0;
    IOReturn prep = buffer->prepare();
    if (prep != kIOReturnSuccess)
        return prep;

    IOReturn ret = fController->asyncReadWrite(fNamespace, write, block,
        nblks, buffer, completion);
    if (ret != kIOReturnSuccess)
        buffer->complete();
    return ret;
}

IOReturn
IONVMEDisk::doSynchronize(UInt64 block, UInt64 nblks,
    IOStorageSynchronizeOptions options)
{
    (void)block;
    (void)nblks;
    (void)options;
    if (fController == NULL)
        return kIOReturnNoDevice;
    return fController->flush(fNamespace);
}

IOReturn
IONVMEDisk::doSynchronizeCache(void)
{
    return doSynchronize(0, 0, 0);
}

IOReturn
IONVMEDisk::doUnmap(IOBlockStorageDeviceExtent *extents, UInt32 extentsCount,
    IOStorageUnmapOptions options)
{
    (void)options;
    if (fController == NULL)
        return kIOReturnNoDevice;
    return fController->unmap(fNamespace, extents, extentsCount);
}

IOReturn
IONVMEDisk::doEjectMedia(void)
{
    return kIOReturnUnsupported;
}

IOReturn
IONVMEDisk::doFormatMedia(UInt64 byteCapacity)
{
    (void)byteCapacity;
    return kIOReturnUnsupported;
}

UInt32
IONVMEDisk::doGetFormatCapacities(UInt64 *capacities,
    UInt32 capacitiesMaxCount) const
{
    if (capacities != NULL && capacitiesMaxCount != 0)
        capacities[0] = fBlockCount * (UInt64)fBlockSize;
    return 1;
}

char *
IONVMEDisk::getVendorString(void)
{
    return fVendor;
}

char *
IONVMEDisk::getProductString(void)
{
    return fProduct;
}

char *
IONVMEDisk::getRevisionString(void)
{
    return fRevision;
}

char *
IONVMEDisk::getAdditionalDeviceInfoString(void)
{
    return (char *)"";
}

IOReturn
IONVMEDisk::reportBlockSize(UInt64 *blockSize)
{
    if (blockSize == NULL)
        return kIOReturnBadArgument;
    *blockSize = fBlockSize;
    return kIOReturnSuccess;
}

IOReturn
IONVMEDisk::reportEjectability(bool *isEjectable)
{
    if (isEjectable != NULL)
        *isEjectable = false;
    return kIOReturnSuccess;
}

IOReturn
IONVMEDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    if (maxBlock == NULL)
        return kIOReturnBadArgument;
    *maxBlock = fBlockCount > 0 ? fBlockCount - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn
IONVMEDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (mediaPresent != NULL)
        *mediaPresent = fController != NULL;
    if (changedState != NULL)
        *changedState = false;
    return kIOReturnSuccess;
}

IOReturn
IONVMEDisk::reportRemovability(bool *isRemovable)
{
    if (isRemovable != NULL)
        *isRemovable = false;
    return kIOReturnSuccess;
}

IOReturn
IONVMEDisk::reportWriteProtection(bool *isWriteProtected)
{
    if (isWriteProtected != NULL)
        *isWriteProtected = false;
    return kIOReturnSuccess;
}
