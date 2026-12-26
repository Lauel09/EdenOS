// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_STORAGE_IOBLOCKSTORAGEDEVICE_H
#define _HOST_IOKIT_STORAGE_IOBLOCKSTORAGEDEVICE_H
#include <IOKit/storage/IOMedia.h>
#include <IOKit/IOMemoryDescriptor.h>
#define kIOBlockStorageDeviceTypeKey "device-type"
#define kIOBlockStorageDeviceTypeGeneric "Generic"
class IOBlockStorageDevice : public IOService {
  OSDeclareDefaultStructors(IOBlockStorageDevice) public
      : virtual IOReturn
        doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block, UInt64 nblks,
                         IOStorageAttributes *attributes, IOStorageCompletion *completion) = 0;
    virtual IOReturn doSynchronize(UInt64 block, UInt64 nblks,
                                   IOStorageSynchronizeOptions options = 0) = 0;
    virtual IOReturn doEjectMedia(void) = 0;
    virtual IOReturn doFormatMedia(UInt64 byteCapacity) = 0;
    virtual UInt32 doGetFormatCapacities(UInt64 *capacities, UInt32 capacitiesMaxCount) const = 0;
    virtual char *getVendorString(void) = 0;
    virtual char *getProductString(void) = 0;
    virtual char *getRevisionString(void) = 0;
    virtual char *getAdditionalDeviceInfoString(void) = 0;
    virtual IOReturn reportBlockSize(UInt64 *blockSize) = 0;
    virtual IOReturn reportEjectability(bool *isEjectable) = 0;
    virtual IOReturn reportMaxValidBlock(UInt64 *maxBlock) = 0;
    virtual IOReturn reportMediaState(bool *mediaPresent, bool *changedState = 0) = 0;
    virtual IOReturn reportRemovability(bool *isRemovable) = 0;
    virtual IOReturn reportWriteProtection(bool *isWriteProtected) = 0;
};
#endif
