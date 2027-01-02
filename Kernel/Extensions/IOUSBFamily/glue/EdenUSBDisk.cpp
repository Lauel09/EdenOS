/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * USB disks for IOStorageFamily, one nub per logical unit of umass.c.
 */
#include <IOKit/IOLib.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>

#include "EdenUSBController.h"
#include "eden_usb_scsi.h"

class EdenUSBDisk : public IOBlockStorageDevice
{
    OSDeclareDefaultStructors(EdenUSBDisk);

public:
    bool initWithDisk(eden_usb_disk *handle, const eden_usb_disk_info *info);
    void free() APPLE_KEXT_OVERRIDE;

    IOReturn doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block, UInt64 nblks,
        IOStorageAttributes *attributes, IOStorageCompletion *completion) APPLE_KEXT_OVERRIDE;
    IOReturn doSynchronize(UInt64 block, UInt64 nblks,
        IOStorageSynchronizeOptions options) APPLE_KEXT_OVERRIDE;
    IOReturn doEjectMedia(void) APPLE_KEXT_OVERRIDE;
    IOReturn doFormatMedia(UInt64 byteCapacity) APPLE_KEXT_OVERRIDE;
    UInt32 doGetFormatCapacities(UInt64 *capacities,
        UInt32 capacitiesMaxCount) const APPLE_KEXT_OVERRIDE;
    char *getVendorString(void) APPLE_KEXT_OVERRIDE;
    char *getProductString(void) APPLE_KEXT_OVERRIDE;
    char *getRevisionString(void) APPLE_KEXT_OVERRIDE;
    char *getAdditionalDeviceInfoString(void) APPLE_KEXT_OVERRIDE;
    IOReturn reportBlockSize(UInt64 *blockSize) APPLE_KEXT_OVERRIDE;
    IOReturn reportEjectability(bool *isEjectable) APPLE_KEXT_OVERRIDE;
    IOReturn reportMaxValidBlock(UInt64 *maxBlock) APPLE_KEXT_OVERRIDE;
    IOReturn reportMediaState(bool *mediaPresent, bool *changedState) APPLE_KEXT_OVERRIDE;
    IOReturn reportRemovability(bool *isRemovable) APPLE_KEXT_OVERRIDE;
    IOReturn reportWriteProtection(bool *isWriteProtected) APPLE_KEXT_OVERRIDE;

private:
    eden_usb_disk *disk;
    eden_usb_disk_info info;
    char empty[1];
};

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(EdenUSBDisk, IOBlockStorageDevice);

static IOReturn
diskResult(int error)
{
    switch (error) {
    case EDEN_DISK_OK:
        return kIOReturnSuccess;
    case EDEN_DISK_NODEV:
        return kIOReturnNoDevice;
    case EDEN_DISK_WRITE_PROTECTED:
        return kIOReturnNotWritable;
    case EDEN_DISK_NOMEM:
        return kIOReturnNoMemory;
    case EDEN_DISK_INVAL:
        return kIOReturnBadArgument;
    default:
        return kIOReturnIOError;
    }
}

static void
setString(OSDictionary *dictionary, const char *key, const char *value)
{
    OSString *string = OSString::withCString(value);

    if (string != NULL) {
        dictionary->setObject(key, string);
        string->release();
    }
}

bool
EdenUSBDisk::initWithDisk(eden_usb_disk *handle, const eden_usb_disk_info *source)
{
    OSDictionary *protocol, *device;

    if (!super::init(static_cast<OSDictionary *>(NULL)))
        return false;
    info = *source;
    eden_usb_disk_retain(handle);
    disk = handle;

    setProperty(kIOBlockStorageDeviceTypeKey, kIOBlockStorageDeviceTypeGeneric);
    protocol = OSDictionary::withCapacity(2);
    if (protocol != NULL) {
        setString(protocol, kIOPropertyPhysicalInterconnectTypeKey,
            kIOPropertyPhysicalInterconnectTypeUSB);
        setString(protocol, kIOPropertyPhysicalInterconnectLocationKey,
            kIOPropertyExternalKey);
        setProperty(kIOPropertyProtocolCharacteristicsKey, protocol);
        protocol->release();
    }
    device = OSDictionary::withCapacity(3);
    if (device != NULL) {
        setString(device, kIOPropertyVendorNameKey, info.vendor);
        setString(device, kIOPropertyProductNameKey, info.product);
        setString(device, kIOPropertyProductRevisionLevelKey, info.revision);
        setProperty(kIOPropertyDeviceCharacteristicsKey, device);
        device->release();
    }
    return true;
}

void
EdenUSBDisk::free()
{
    if (disk != NULL)
        eden_usb_disk_release(disk);
    super::free();
}

/* A request in flight; holds the nub and the buffer until it ends. */
struct EdenDiskIO {
    EdenUSBDisk *nub;
    IOMemoryDescriptor *buffer;
    IOStorageCompletion completion;
};

static int
diskCopy(void *context, uint64_t offset, void *data, size_t length, int toData)
{
    EdenDiskIO *io = static_cast<EdenDiskIO *>(context);
    IOByteCount copied = toData ? io->buffer->readBytes(offset, data, length)
        : io->buffer->writeBytes(offset, data, length);

    return copied == length ? 0 : -1;
}

static void
diskDone(void *context, int error, uint64_t bytes)
{
    EdenDiskIO *io = static_cast<EdenDiskIO *>(context);
    IOStorageCompletion completion = io->completion;
    EdenUSBDisk *nub = io->nub;

    io->buffer->complete();
    io->buffer->release();
    IODelete(io, EdenDiskIO, 1);
    IOStorage::complete(&completion, diskResult(error), bytes);
    nub->release();
}

IOReturn
EdenUSBDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block, UInt64 nblks,
    IOStorageAttributes *attributes, IOStorageCompletion *completion)
{
    EdenDiskIO *io;
    int error;

    (void)attributes;
    if (buffer == NULL || completion == NULL || nblks > buffer->getLength() / info.block_size)
        return kIOReturnBadArgument;
    io = IONew(EdenDiskIO, 1);
    if (io == NULL)
        return kIOReturnNoMemory;
    /* The copies to and from it need its pages wired. */
    error = buffer->prepare();
    if (error != kIOReturnSuccess) {
        IODelete(io, EdenDiskIO, 1);
        return error;
    }
    retain();
    buffer->retain();
    io->nub = this;
    io->buffer = buffer;
    io->completion = *completion;
    error = eden_usb_disk_submit(disk, buffer->getDirection() == kIODirectionOut, block, nblks,
        diskCopy, diskDone, io);
    if (error != EDEN_DISK_OK) {
        buffer->complete();
        buffer->release();
        IODelete(io, EdenDiskIO, 1);
        release();
    }
    return diskResult(error);
}

IOReturn
EdenUSBDisk::doSynchronize(UInt64 block, UInt64 nblks, IOStorageSynchronizeOptions options)
{
    (void)block;
    (void)nblks;
    (void)options;
    return diskResult(eden_usb_disk_sync(disk));
}

IOReturn
EdenUSBDisk::doEjectMedia(void)
{
    return info.write_protected ? kIOReturnSuccess : diskResult(eden_usb_disk_sync(disk));
}

IOReturn
EdenUSBDisk::doFormatMedia(UInt64 byteCapacity)
{
    (void)byteCapacity;
    return kIOReturnUnsupported;
}

UInt32
EdenUSBDisk::doGetFormatCapacities(UInt64 *capacities, UInt32 capacitiesMaxCount) const
{
    if (capacities != NULL && capacitiesMaxCount > 0)
        capacities[0] = info.blocks * info.block_size;
    return 1;
}

char *EdenUSBDisk::getVendorString(void) { return info.vendor; }
char *EdenUSBDisk::getProductString(void) { return info.product; }
char *EdenUSBDisk::getRevisionString(void) { return info.revision; }
char *EdenUSBDisk::getAdditionalDeviceInfoString(void) { return empty; }

IOReturn
EdenUSBDisk::reportBlockSize(UInt64 *blockSize)
{
    *blockSize = info.block_size;
    return kIOReturnSuccess;
}

IOReturn
EdenUSBDisk::reportEjectability(bool *isEjectable)
{
    *isEjectable = info.removable != 0;
    return kIOReturnSuccess;
}

IOReturn
EdenUSBDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    *maxBlock = info.blocks - 1;
    return kIOReturnSuccess;
}

IOReturn
EdenUSBDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    *mediaPresent = true;
    if (changedState != NULL)
        *changedState = false;
    return kIOReturnSuccess;
}

IOReturn
EdenUSBDisk::reportRemovability(bool *isRemovable)
{
    *isRemovable = info.removable != 0;
    return kIOReturnSuccess;
}

IOReturn
EdenUSBDisk::reportWriteProtection(bool *isWriteProtected)
{
    *isWriteProtected = info.write_protected != 0;
    return kIOReturnSuccess;
}

extern "C" void *
eden_usb_disk_added(eden_usb_disk *disk, const eden_usb_disk_info *info)
{
    IOService *bus = static_cast<EdenUSBController *>(info->controller)->usbBus();
    EdenUSBDisk *nub = OSTypeAlloc(EdenUSBDisk);
    char name[16];

    if (nub == NULL || !nub->initWithDisk(disk, info)) {
        OSSafeReleaseNULL(nub);
        return NULL;
    }
    snprintf(name, sizeof(name), "%x", info->location_id);
    if (info->lun != 0)
        snprintf(name, sizeof(name), "%x,%x", info->location_id, info->lun);
    nub->setLocation(name);
    nub->setName("usbdisk");
    if (!nub->attach(bus)) {
        nub->release();
        return NULL;
    }
    IOLog("IOUSBFamily: disk %s %s %04x:%04x: %llu blocks of %u bytes%s\n", info->vendor,
        info->product, info->vendor_id, info->product_id, info->blocks, info->block_size,
        info->write_protected ? ", read only" : "");
    nub->registerService();
    return nub;
}

extern "C" void
eden_usb_disk_removed(void *context)
{
    EdenUSBDisk *nub = static_cast<EdenUSBDisk *>(context);

    IOLog("IOUSBFamily: disk %s %s removed\n", nub->getVendorString(), nub->getProductString());
    nub->terminate();
    nub->release();
}
