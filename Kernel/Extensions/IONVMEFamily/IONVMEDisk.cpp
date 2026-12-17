// Copyright (c) 2026 The PureDarwin Project, SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
#include "IONVMEDisk.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(IONVMEDisk, IOBlockStorageDevice);

bool
IONVMEDisk::initWithController(IONVMEController *controller)
{
    if (!controller) return false;
    if (!init(NULL)) return false;

    fController = controller;
    strlcpy(fVendor, "NVMe", sizeof(fVendor));
    strlcpy(fProduct, controller->modelString(), sizeof(fProduct));
    strlcpy(fRevision, controller->firmwareString(), sizeof(fRevision));

    setProperty(kIOBlockStorageDeviceTypeKey, kIOBlockStorageDeviceTypeGeneric);
    setName("nvme0");
    setLocation("0");

    UInt64 maxBytes = controller->maxTransferBytes();
    UInt64 maxBlocks = (controller->blockSize() > 0) ? (maxBytes / controller->blockSize()) : 1;
    UInt64 maxSegs = 513;
    setProperty(kIOMaximumByteCountReadKey, maxBytes, 64);
    setProperty(kIOMaximumByteCountWriteKey, maxBytes, 64);
    setProperty(kIOMaximumBlockCountReadKey, maxBlocks, 64);
    setProperty(kIOMaximumBlockCountWriteKey, maxBlocks, 64);
    setProperty(kIOMaximumSegmentCountReadKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentCountWriteKey, maxSegs, 64);
    setProperty(kIOMaximumSegmentByteCountReadKey, maxBytes, 64);
    setProperty(kIOMaximumSegmentByteCountWriteKey, maxBytes, 64);

    if (OSDictionary *devChars = OSDictionary::withCapacity(2)) {
        if (OSString *med = OSString::withCString(kIOPropertyMediumTypeSolidStateKey)) {
            devChars->setObject(kIOPropertyMediumTypeKey, med);
            med->release();
        }
        setProperty(kIOPropertyDeviceCharacteristicsKey, devChars);
        devChars->release();
    }

    if (OSDictionary *protoChars = OSDictionary::withCapacity(2)) {
        if (OSString *ic = OSString::withCString("PCI-Express")) {
            protoChars->setObject(kIOPropertyPhysicalInterconnectTypeKey, ic);
            ic->release();
        }
        if (OSString *loc = OSString::withCString(kIOPropertyInternalKey)) {
            protoChars->setObject(kIOPropertyPhysicalInterconnectLocationKey, loc);
            loc->release();
        }
        setProperty(kIOPropertyProtocolCharacteristicsKey, protoChars);
        protoChars->release();
    }

    if (controller->supportsDSM()) {
        if (OSDictionary *features = OSDictionary::withCapacity(1)) {
            features->setObject(kIOStorageFeatureUnmap, kOSBooleanTrue);
            setProperty(kIOStorageFeaturesKey, features);
            features->release();
        }
    }

    return true;
}

bool IONVMEDisk::start(IOService *provider)
{
    return super::start(provider);
}

void IONVMEDisk::stop(IOService *provider)
{
    super::stop(provider);
}

void IONVMEDisk::free()
{
    fController = NULL;
    super::free();
}

IOReturn
IONVMEDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer,
                             UInt64 block,
                             UInt64 nblks,
                             IOStorageAttributes *attributes,
                             IOStorageCompletion *completion)
{
    (void)attributes;
    // An error return means not started and IOBlockStorageDriver completes the request itself.
    if (!fController || !buffer)
        return kIOReturnBadArgument;

    bool write = (buffer->getDirection() & kIODirectionOut) != 0;
    IOReturn prep = buffer->prepare();
    if (prep != kIOReturnSuccess)
        return prep;

    // asyncReadWrite takes ownership of buffer->complete() + IOStorage::complete() on kIOReturnSuccess.
    IOReturn ret = fController->asyncReadWrite(write, block, nblks, buffer, completion);
    if (ret != kIOReturnSuccess)
        buffer->complete();
    return ret;
}

IOReturn
IONVMEDisk::doSynchronize(UInt64 block,
                          UInt64 nblks,
                          IOStorageSynchronizeOptions options)
{
    (void)block;
    (void)nblks;
    (void)options;
    return fController ? fController->flush() : kIOReturnNoDevice;
}

IOReturn
IONVMEDisk::doSynchronizeCache(void)
{
    return doSynchronize(0, 0, 0);
}

IOReturn
IONVMEDisk::doUnmap(IOBlockStorageDeviceExtent *extents,
                    UInt32 extentsCount,
                    IOStorageUnmapOptions options)
{
    (void)options;
    if (!fController)
        return kIOReturnNoDevice;
    return fController->unmap(extents, extentsCount);
}

IOReturn IONVMEDisk::doEjectMedia(void) { return kIOReturnUnsupported; }

IOReturn IONVMEDisk::doFormatMedia(UInt64 byteCapacity)
{
    (void)byteCapacity;
    return kIOReturnUnsupported;
}

UInt32
IONVMEDisk::doGetFormatCapacities(UInt64 *capacities, UInt32 capacitiesMaxCount) const
{
    if (capacities && capacitiesMaxCount && fController)
        capacities[0] = fController->blockCount() * fController->blockSize();
    return 1;
}

char *IONVMEDisk::getVendorString(void) { return fVendor; }
char *IONVMEDisk::getProductString(void) { return fProduct; }
char *IONVMEDisk::getRevisionString(void) { return fRevision; }
char *IONVMEDisk::getAdditionalDeviceInfoString(void) { return (char *)""; }

IOReturn IONVMEDisk::reportBlockSize(UInt64 *blockSize)
{
    if (!blockSize || !fController) return kIOReturnBadArgument;
    *blockSize = fController->blockSize();
    return kIOReturnSuccess;
}

IOReturn IONVMEDisk::reportEjectability(bool *isEjectable)
{
    if (isEjectable) *isEjectable = false;
    return kIOReturnSuccess;
}

IOReturn IONVMEDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    if (!maxBlock || !fController) return kIOReturnBadArgument;
    UInt64 blocks = fController->blockCount();
    *maxBlock = blocks ? blocks - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn IONVMEDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (mediaPresent) *mediaPresent = fController != NULL;
    if (changedState) *changedState = false;
    return kIOReturnSuccess;
}

IOReturn IONVMEDisk::reportRemovability(bool *isRemovable)
{
    if (isRemovable) *isRemovable = false;
    return kIOReturnSuccess;
}

IOReturn IONVMEDisk::reportWriteProtection(bool *isWriteProtected)
{
    if (isWriteProtected) *isWriteProtected = false;
    return kIOReturnSuccess;
}
