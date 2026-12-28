/*
 * EdenOS — derived from ravynOS (2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenXHCIMassStorageDisk: IOBlockStorageDevice nub for USB Mass Storage
 * (bulk-only transport / SCSI) devices behind EdenXHCIPort.
 *
 * Copyright (C) 2026 ravynOS Project. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <IOKit/IOLib.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include "EdenXHCIMassStorageDisk.h"

#define super IOBlockStorageDevice
OSDefineMetaClassAndStructors(EdenXHCIMassStorageDisk, IOBlockStorageDevice);

/* SCSI opcodes we need */
#define SCSI_TEST_UNIT_READY    0x00
#define SCSI_REQUEST_SENSE      0x03
#define SCSI_INQUIRY            0x12
#define SCSI_READ_CAPACITY10    0x25
#define SCSI_READ10             0x28
#define SCSI_WRITE10            0x2A
#define SCSI_SYNCHRONIZE_CACHE  0x35

/* Max bytes per single BOT READ(10)/WRITE(10) chunk to keep DMA buffers <= 64 KB. */
#define kMaxMSCChunkBytes       65536U

bool
EdenXHCIMassStorageDisk::initWithPort(EdenXHCIPort *parent, UInt32 mscIndex)
{
    if (!parent) return false;
    if (!init(NULL)) return false;
    fParent = parent;
    fMscIndex = mscIndex;
    fSlotId = parent->fMSC[mscIndex].slotId;
    fMscToken = parent->fMSC[mscIndex].token;
    fInvalidated = false;
    fCapacityBlocks = 0;
    fBlockSize = 512;
    strlcpy(fVendorStr, "USB", sizeof(fVendorStr));
    strlcpy(fProductStr, "Mass Storage", sizeof(fProductStr));
    strlcpy(fRevisionStr, "0000", sizeof(fRevisionStr));

    setProperty(kIOBlockStorageDeviceTypeKey, kIOBlockStorageDeviceTypeGeneric);
    char loc[8];
    snprintf(loc, sizeof(loc), "%u", mscIndex);
    setLocation(loc);
    char buf[32];
    snprintf(buf, sizeof(buf) - 1, "usbdisk%u", mscIndex);
    setName(buf);

    /* Wait for a slow stick to become ready: clear Unit Attention (common
     * on real USB sticks & QEMU usb-storage) and retry the SCSI readiness
     * commands for a few seconds before giving up on this enumeration. */
    bool ready = false;
    for (int tur = 0; tur < 60; tur++) {
        if (scsiTestUnitReady()) {
            ready = true;
            break;
        }
        scsiRequestSense();
        IOSleep(50);
    }
    if (!ready)
        XHCI_Log("usbdisk%u: TEST UNIT READY still failing after %d tries",
                mscIndex, 60);

    bool inquiryOk = false;
    for (int attempt = 0; attempt < 5; attempt++) {
        if (scsiInquiry()) {
            inquiryOk = true;
            break;
        }
        scsiRequestSense();
        IOSleep(100);
    }
    if (!inquiryOk)
        XHCI_Log("usbdisk%u: INQUIRY failed (continuing)", mscIndex);

    bool capacityOk = false;
    for (int attempt = 0; attempt < 60; attempt++) {
        if (scsiReadCapacity10() && fCapacityBlocks > 0) {
            capacityOk = true;
            break;
        }
        scsiRequestSense();
        IOSleep(100);
    }
    if (!capacityOk) {
        XHCI_Log("usbdisk%u: READ CAPACITY(10) failed; retrying enumeration", mscIndex);
        return false;
    }

    XHCI_Log("usbdisk%u init slot=%u vendor=%s product=%s blocks=%llu blksz=%u",
            mscIndex, fSlotId, fVendorStr, fProductStr, fCapacityBlocks, fBlockSize);
    return true;
}

void
EdenXHCIMassStorageDisk::invalidate(void)
{
    fInvalidated = true;
}

bool
EdenXHCIMassStorageDisk::start(IOService *provider)
{
    return super::start(provider);
}

void
EdenXHCIMassStorageDisk::stop(IOService *provider)
{
    super::stop(provider);
}

void
EdenXHCIMassStorageDisk::free()
{
    fParent = NULL;
    super::free();
}

bool
EdenXHCIMassStorageDisk::scsiTestUnitReady()
{
    UInt8 cdb[6] = { SCSI_TEST_UNIT_READY, 0, 0, 0, 0, 0 };
    return fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb), 0, true, NULL, 0) == kIOReturnSuccess;
}

bool
EdenXHCIMassStorageDisk::scsiRequestSense()
{
    UInt8 cdb[6] = { SCSI_REQUEST_SENSE, 0, 0, 0, 18, 0 };
    IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionInOut, 18);
    if (!buf) return false;
    bzero(buf->getBytesNoCopy(), 18);
    IOReturn ret = fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb), 18, true, buf, 0);
    buf->release();
    return ret == kIOReturnSuccess;
}

bool
EdenXHCIMassStorageDisk::scsiSynchronizeCache10()
{
    UInt8 cdb[10];
    bzero(cdb, sizeof(cdb));
    cdb[0] = SCSI_SYNCHRONIZE_CACHE;
    return fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb), 0, false, NULL, 0) == kIOReturnSuccess;
}

bool
EdenXHCIMassStorageDisk::scsiInquiry()
{
    UInt8 cdb[6] = { SCSI_INQUIRY, 0, 0, 0, 36, 0 };
    IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionInOut, 36);
    if (!buf) return false;
    bzero(buf->getBytesNoCopy(), 36);

    IOReturn ret = fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb), 36, true, buf, 0);
    bool ok = (ret == kIOReturnSuccess);
    if (ok) {
        const UInt8 *data = (const UInt8 *)buf->getBytesNoCopy();
        char vendor[9]; bcopy(data + 8, vendor, 8); vendor[8] = 0;
        char product[17]; bcopy(data + 16, product, 16); product[16] = 0;
        /* Trim trailing spaces SCSI pads with. */
        for (int i = 7; i >= 0 && vendor[i] == ' '; i--) vendor[i] = 0;
        for (int i = 15; i >= 0 && product[i] == ' '; i--) product[i] = 0;
        if (vendor[0]) strlcpy(fVendorStr, vendor, sizeof(fVendorStr));
        if (product[0]) strlcpy(fProductStr, product, sizeof(fProductStr));
    }
    buf->release();
    return ok;
}

bool
EdenXHCIMassStorageDisk::scsiReadCapacity10()
{
    UInt8 cdb[10];
    bzero(cdb, sizeof(cdb));
    cdb[0] = SCSI_READ_CAPACITY10;
    IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionInOut, 8);
    if (!buf) return false;
    bzero(buf->getBytesNoCopy(), 8);

    IOReturn ret = fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb), 8, true, buf, 0);
    bool ok = (ret == kIOReturnSuccess);
    if (ok) {
        const UInt8 *d = (const UInt8 *)buf->getBytesNoCopy();
        UInt32 lastLBA = ((UInt32)d[0] << 24) | ((UInt32)d[1] << 16) | ((UInt32)d[2] << 8) | d[3];
        UInt32 blkLen  = ((UInt32)d[4] << 24) | ((UInt32)d[5] << 16) | ((UInt32)d[6] << 8) | d[7];
        if (blkLen > 0) fBlockSize = blkLen;
        fCapacityBlocks = (UInt64)lastLBA + 1;
    }
    buf->release();
    return ok;
}

IOReturn
EdenXHCIMassStorageDisk::scsiReadWrite10(UInt64 block, UInt32 nblks,
                                          IOMemoryDescriptor *buffer, UInt64 bufOff, bool write)
{
    if (!fParent || fInvalidated || fMscToken == 0)
        return kIOReturnNoDevice;
    UInt8 cdb[10];
    bzero(cdb, sizeof(cdb));
    cdb[0] = write ? SCSI_WRITE10 : SCSI_READ10;
    cdb[2] = (UInt8)(block >> 24);
    cdb[3] = (UInt8)(block >> 16);
    cdb[4] = (UInt8)(block >> 8);
    cdb[5] = (UInt8)(block);
    cdb[7] = (UInt8)(nblks >> 8);
    cdb[8] = (UInt8)(nblks);

    UInt32 dataLen = nblks * fBlockSize;
    /* Real hardware intermittently strands a single BOT transfer (a lost
     * doorbell the periodic re-ring couldn't recover, or a transient NAK
     * storm). Retry the whole CBW/data/CSW command a few times before
     * surfacing an I/O error - one clean retry almost always succeeds, and
     * this keeps a single flaky block from failing the root mount. */
    IOReturn ret = kIOReturnIOError;
    for (int attempt = 0; attempt < 4; attempt++) {
        if (fInvalidated || fMscToken == 0)
            return kIOReturnNoDevice;
        ret = fParent->botTransfer(fMscIndex, fMscToken, cdb, sizeof(cdb),
                                   dataLen, !write, buffer, bufOff);
        if (ret == kIOReturnSuccess) return kIOReturnSuccess;
        if (ret == kIOReturnNoDevice || fInvalidated)
            return kIOReturnNoDevice;
        XHCI_Log("usbdisk%u BOT %s block=%llu nblks=%u attempt %d failed (0x%x), retrying",
                fMscIndex, write ? "write" : "read", block, nblks, attempt, ret);
    }
    return (ret == kIOReturnNoDevice) ? kIOReturnNoDevice : kIOReturnIOError;
}

IOReturn
EdenXHCIMassStorageDisk::doAsyncReadWrite(IOMemoryDescriptor  * buffer,
                                           UInt64                block,
                                           UInt64                nblks,
                                           IOStorageAttributes * attributes,
                                           IOStorageCompletion * completion)
{
    /* IOBlockStorageDevice contract: the return value reports only whether
     * the request was *accepted for asynchronous completion*. The actual I/O
     * result is delivered through IOStorage::complete(). Once we've called
     * complete() (which wakes and lets the synchronous caller tear down its
     * completion/synchronizer context), returning a non-success code makes
     * the caller believe the completion will never fire and touch that
     * already-freed context - the null deref (CR2=0x28) seen panicking in
     * IOGUIDPartitionScheme::scan on the first failed read. So every path
     * that calls complete() must return kIOReturnSuccess. */
    if (fInvalidated || !fParent || fMscToken == 0) {
        IOStorage::complete(completion, kIOReturnNoDevice, 0);
        return kIOReturnSuccess;
    }
    if (nblks == 0 || !buffer) {
        IOStorage::complete(completion, kIOReturnBadArgument, 0);
        return kIOReturnSuccess;
    }

    if (fCapacityBlocks == 0 || block >= fCapacityBlocks || nblks > (fCapacityBlocks - block)) {
        XHCI_Log("usbdisk%u rejecting I/O block=%llu nblks=%llu max=%llu",
                fMscIndex, block, nblks, fCapacityBlocks);
        IOStorage::complete(completion, kIOReturnBadArgument, 0);
        return kIOReturnSuccess;
    }

    IOReturn ioret = buffer->prepare();
    if (ioret != kIOReturnSuccess) {
        IOStorage::complete(completion, ioret, 0);
        return kIOReturnSuccess;
    }

    const bool isWrite = ((buffer->getDirection() & kIODirectionOut) != 0);
    UInt64 totBytes = nblks * (UInt64)fBlockSize;
    UInt32 maxBlks = (fBlockSize > 0 && fBlockSize <= kMaxMSCChunkBytes)
        ? (kMaxMSCChunkBytes / fBlockSize) : 128U;
    if (maxBlks == 0) maxBlks = 1;

    bool ok = true;
    UInt64 doneBlks = 0;
    IOReturn ioerr = kIOReturnSuccess;
    while (doneBlks < nblks) {
        UInt32 chunkBlks = (UInt32)((nblks - doneBlks > maxBlks) ? maxBlks : (nblks - doneBlks));
        UInt64 bufOff = doneBlks * (UInt64)fBlockSize;
        ioerr = scsiReadWrite10(block + doneBlks, chunkBlks, buffer, bufOff, isWrite);
        if (ioerr != kIOReturnSuccess) {
            ok = false;
            break;
        }
        doneBlks += chunkBlks;
    }
    buffer->complete();

    IOReturn ret = ok ? kIOReturnSuccess
                      : ((ioerr == kIOReturnNoDevice) ? kIOReturnNoDevice : kIOReturnIOError);
    IOStorage::complete(completion, ret, ok ? totBytes : 0);
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::doSynchronize(UInt64 block, UInt64 nblks,
                                        IOStorageSynchronizeOptions options)
{
    if (fInvalidated || !fParent || fMscToken == 0) return kIOReturnNoDevice;
    /* Issue SCSI SYNCHRONIZE CACHE(10); if a stick rejects it (e.g. Illegal
     * Request), clear sense and return success since BOT writes complete
     * synchronously before CSW. */
    if (!scsiSynchronizeCache10()) {
        if (fInvalidated) return kIOReturnNoDevice;
        scsiRequestSense();
        if (fInvalidated) return kIOReturnNoDevice;
    }
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::doEjectMedia(void) { return kIOReturnUnsupported; }

IOReturn
EdenXHCIMassStorageDisk::doFormatMedia(UInt64 byteCapacity) { return kIOReturnUnsupported; }

UInt32
EdenXHCIMassStorageDisk::doGetFormatCapacities(UInt64 *capacities, UInt32 capacitiesMaxCount) const
{
    if (capacities && capacitiesMaxCount >= 1)
        capacities[0] = fCapacityBlocks * (UInt64)fBlockSize;
    return 1;
}

char *EdenXHCIMassStorageDisk::getVendorString(void)               { return fVendorStr; }
char *EdenXHCIMassStorageDisk::getProductString(void)              { return fProductStr; }
char *EdenXHCIMassStorageDisk::getRevisionString(void)             { return fRevisionStr; }
char *EdenXHCIMassStorageDisk::getAdditionalDeviceInfoString(void) { return (char *)""; }

IOReturn
EdenXHCIMassStorageDisk::reportBlockSize(UInt64 *blockSize)
{
    *blockSize = fBlockSize;
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::reportEjectability(bool *isEjectable)
{
    *isEjectable = false;
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::reportMaxValidBlock(UInt64 *maxBlock)
{
    *maxBlock = fCapacityBlocks > 0 ? fCapacityBlocks - 1 : 0;
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::reportMediaState(bool *mediaPresent, bool *changedState)
{
    if (mediaPresent) *mediaPresent = (!fInvalidated && fParent != NULL && fCapacityBlocks > 0);
    if (changedState) *changedState = false;
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::reportRemovability(bool *isRemovable)
{
    *isRemovable = true;
    return kIOReturnSuccess;
}

IOReturn
EdenXHCIMassStorageDisk::reportWriteProtection(bool *isWriteProtected)
{
    *isWriteProtected = false;
    return kIOReturnSuccess;
}
