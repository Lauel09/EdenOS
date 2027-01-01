/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOBlockStorageDevice for one FreeBSD NVMe namespace.
 */
#ifndef _IONVME_BLOCK_DEVICE_H
#define _IONVME_BLOCK_DEVICE_H

#include <IOKit/storage/IOBlockStorageDevice.h>
#include "IONVMEHost.h"

class IONVMEDisk : public IOBlockStorageDevice
{
    OSDeclareDefaultStructors(IONVMEDisk);

public:
    bool initWithController(IONVMEController *controller, void *ns,
                            const struct nvme_eden_ns_info *info,
                            const char *name);
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block,
                              UInt64 nblks, IOStorageAttributes *attributes,
                              IOStorageCompletion *completion) override;
    IOReturn doSynchronize(UInt64 block, UInt64 nblks,
                           IOStorageSynchronizeOptions options = 0) override;
    IOReturn doSynchronizeCache(void) override;
    IOReturn doUnmap(IOBlockStorageDeviceExtent *extents, UInt32 extentsCount,
                     IOStorageUnmapOptions options = 0) override;
    IOReturn doEjectMedia(void) override;
    IOReturn doFormatMedia(UInt64 byteCapacity) override;
    UInt32 doGetFormatCapacities(UInt64 *capacities,
                                 UInt32 capacitiesMaxCount) const override;

    char *getVendorString(void) override;
    char *getProductString(void) override;
    char *getRevisionString(void) override;
    char *getAdditionalDeviceInfoString(void) override;

    IOReturn reportBlockSize(UInt64 *blockSize) override;
    IOReturn reportEjectability(bool *isEjectable) override;
    IOReturn reportMaxValidBlock(UInt64 *maxBlock) override;
    IOReturn reportMediaState(bool *mediaPresent, bool *changedState) override;
    IOReturn reportRemovability(bool *isRemovable) override;
    IOReturn reportWriteProtection(bool *isWriteProtected) override;

private:
    IONVMEController *fController;
    void             *fNamespace;
    UInt32            fNamespaceID;
    UInt64            fBlockCount;
    UInt32            fBlockSize;
    UInt32            fMaxTransfer;
    char              fVendor[16];
    char              fProduct[41];
    char              fRevision[16];
    char              fName[32];
};

#endif
