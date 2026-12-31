/*
 * IOVirtIOBlockDisk.h - the IOKit disk in front of the virtio_blk bridge.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _EDEN_IOVIRTIO_BLOCK_DISK_H
#define _EDEN_IOVIRTIO_BLOCK_DISK_H

#include <IOKit/storage/IOBlockStorageDevice.h>
#include "IOVirtIOBlock.h"

class IOVirtIOBlockDisk : public IOBlockStorageDevice
{
    OSDeclareDefaultStructors(IOVirtIOBlockDisk);

public:
    bool initWithController(IOVirtIOBlock *controller);
    void free() override;

    // Input and output
    IOReturn doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block,
        UInt64 nblks, IOStorageAttributes *attributes,
        IOStorageCompletion *completion) override;
    IOReturn doSynchronize(UInt64 block, UInt64 nblks,
        IOStorageSynchronizeOptions options = 0) override;
    IOReturn doSynchronizeCache(void) override;
    IOReturn doUnmap(IOBlockStorageDeviceExtent *extents, UInt32 extentsCount,
        IOStorageUnmapOptions options = 0) override;

    // Geometry and media
    IOReturn reportBlockSize(UInt64 *blockSize) override;
    IOReturn reportMaxValidBlock(UInt64 *maxBlock) override;
    IOReturn reportMediaState(bool *mediaPresent,
        bool *changedState = 0) override;
    IOReturn reportWriteProtection(bool *isWriteProtected) override;
    IOReturn reportRemovability(bool *isRemovable) override;
    IOReturn reportEjectability(bool *isEjectable) override;
    UInt32 doGetFormatCapacities(UInt64 *capacities,
        UInt32 capacitiesMaxCount) const override;
    IOReturn doFormatMedia(UInt64 byteCapacity) override;
    IOReturn doEjectMedia(void) override;

    // Identification
    char *getVendorString(void) override;
    char *getProductString(void) override;
    char *getRevisionString(void) override;
    char *getAdditionalDeviceInfoString(void) override;

private:
    bool publishProtocol(void);
    void publishFeatures(void);
    void publishLimits(void);

    IOVirtIOBlock *fController;
};

#endif
