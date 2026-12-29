/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOKit host controller for the FreeBSD NVMe port.  PCI matching, BAR
 * mapping, DMA resources and the block storage nubs live here; the queueing,
 * timeout, abort and reset logic is the FreeBSD driver linked beside it.
 */
#include "IONVMEHost.h"
#include "IONVMEBlockDevice.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <IOKit/storage/IOStorageProtocolCharacteristics.h>
#include <kern/clock.h>
#include <libkern/OSByteOrder.h>

#define super IOService
OSDefineMetaClassAndStructors(IONVMEController, IOService);

static const UInt64 kDmaHighMask = 0xFFFFFFFFFFFFF000ULL;
static const UInt64 kDmaLowMask  = 0x00000000FFFFF000ULL;

struct IONVMEDsmRange {
    UInt32 attributes;
    UInt32 length;
    UInt64 startingLba;
} __attribute__((packed));

static void
ionvmeRequestComplete(void *arg, int status)
{
    IONVMERequest *req = (IONVMERequest *)arg;

    if (req != NULL && req->owner != NULL)
        req->owner->finishRequest(req, status);
}

static void
ionvmeTrimCopy(char *dst, size_t dstLen, const UInt8 *src, size_t srcLen)
{
    size_t i, n = srcLen;

    while (n > 0 && (src[0] == ' ' || src[0] == '\0')) {
        src++;
        n--;
    }
    while (n > 0 && (src[n - 1] == ' ' || src[n - 1] == '\0'))
        n--;
    for (i = 0; i < n && i + 1 < dstLen; i++)
        dst[i] = (char)src[i];
    dst[i] = '\0';
}

IOService *
IONVMEController::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);

    if (pci == NULL)
        return NULL;
    UInt32 classCode = pci->configRead32(kIOPCIConfigRevisionID) >> 8;
    if ((classCode & 0xffff00) != 0x010800)
        return NULL;
    if (score != NULL)
        *score = 4500;
    return super::probe(provider, score);
}

UInt32
IONVMEController::regRead32(UInt32 offset) const
{
    return *(volatile UInt32 *)(fRegs + offset);
}

UInt64
IONVMEController::regRead64(UInt32 offset) const
{
    UInt64 lo = regRead32(offset);
    UInt64 hi = regRead32(offset + 4);
    return lo | (hi << 32);
}

bool
IONVMEController::mapRegisters(void)
{
    IODeviceMemory *range;
    IOMemoryMap *map = NULL;
    IOMemoryDescriptor *desc = NULL;

    range = fProvider->getDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    if (range != NULL && range->getLength() != 0) {
        fRegSize = range->getLength();
        map = range->map(kIOMapAnywhere);
    }
    if (map == NULL) {
        UInt16 savedCmd = fProvider->configRead16(kIOPCIConfigCommand);
        UInt32 barLo = fProvider->configRead32(kIOPCIConfigBaseAddress0);
        UInt32 barHi = 0;
        bool is64 = (barLo & 0x6) == 0x4;

        if (is64)
            barHi = fProvider->configRead32(kIOPCIConfigBaseAddress0 + 4);
        fProvider->configWrite16(kIOPCIConfigCommand,
            savedCmd & ~(UInt16)0x3);
        fProvider->configWrite32(kIOPCIConfigBaseAddress0, 0xffffffffU);
        if (is64)
            fProvider->configWrite32(kIOPCIConfigBaseAddress0 + 4,
                0xffffffffU);
        UInt32 maskLo = fProvider->configRead32(kIOPCIConfigBaseAddress0);
        UInt32 maskHi = is64 ?
            fProvider->configRead32(kIOPCIConfigBaseAddress0 + 4) :
            0xffffffffU;
        fProvider->configWrite32(kIOPCIConfigBaseAddress0, barLo);
        if (is64)
            fProvider->configWrite32(kIOPCIConfigBaseAddress0 + 4, barHi);
        fProvider->configWrite16(kIOPCIConfigCommand, savedCmd);

        UInt64 base = (barLo & ~0xfU);
        UInt64 mask = (maskLo & ~0xfU);
        if (is64) {
            base |= (UInt64)barHi << 32;
            mask |= (UInt64)maskHi << 32;
        }
        if (base != 0 && mask != 0) {
            UInt64 size = (~mask) + 1;
            if (size >= 0x4000 && size <= 0x1000000ULL) {
                desc = IOMemoryDescriptor::withPhysicalAddress(
                    (IOPhysicalAddress)base, (IOByteCount)size,
                    kIODirectionNone | kIOMemoryMapperNone);
                if (desc != NULL) {
                    map = desc->map(kIOMapAnywhere);
                    if (map == NULL) {
                        desc->release();
                        desc = NULL;
                    } else {
                        fRegSize = size;
                    }
                }
            }
        }
    }
    if (map == NULL) {
        IOLog("IONVMEFamily: failed to map BAR0\n");
        return false;
    }
    fRegMap = map;
    fRegDesc = desc;
    fRegs = (volatile UInt8 *)map->getVirtualAddress();
    if (fRegs == NULL)
        return false;
    UInt64 cap = regRead64(0);
    if (cap == 0 || cap == ~0ULL) {
        IOLog("IONVMEFamily: invalid CAP=%016llx\n", cap);
        return false;
    }
    if (fRegSize < 0x4000)
        fRegSize = 0x4000;
    return true;
}

bool
IONVMEController::setupInterrupt(void)
{
    int chosen = -1;
    bool messaged = false;

    for (int i = 0; i < 8; i++) {
        int type = 0;
        if (fProvider->getInterruptType(i, &type) != kIOReturnSuccess)
            continue;
        if (type & kIOInterruptTypePCIMessaged) {
            chosen = i;
            messaged = true;
            break;
        }
        if (chosen < 0)
            chosen = i;
    }
    if (chosen < 0)
        return false;

    fWorkLoop = IOWorkLoop::workLoop();
    if (fWorkLoop == NULL)
        return false;
    fInterruptSource = IOInterruptEventSource::interruptEventSource(this,
        OSMemberFunctionCast(IOInterruptEventAction, this,
            &IONVMEController::interruptAction), fProvider, chosen);
    if (fInterruptSource == NULL ||
        fWorkLoop->addEventSource(fInterruptSource) != kIOReturnSuccess) {
        if (fInterruptSource != NULL) {
            fInterruptSource->release();
            fInterruptSource = NULL;
        }
        fWorkLoop->release();
        fWorkLoop = NULL;
        return false;
    }
    fInterruptIndex = chosen;
    fUseInterrupts = true;
    return true;
}

int
IONVMEController::irqRegisterBridge(void *owner, void (*handler)(void *),
    void *arg, void **cookie)
{
    return ((IONVMEController *)owner)->registerIrq(handler, arg, cookie);
}

void
IONVMEController::irqUnregisterBridge(void *owner, void *cookie)
{
    ((IONVMEController *)owner)->unregisterIrq(cookie);
}

void
IONVMEController::quiesceBridge(void *owner)
{
    IONVMEController *self = (IONVMEController *)owner;

    if (self != NULL && self->fProvider != NULL) {
        self->fProvider->setBusMasterEnable(false);
        IOLog("IONVMEFamily: PCI bus mastering disabled\n");
    }
}

int
IONVMEController::registerIrq(void (*handler)(void *), void *arg,
    void **cookie)
{
    if (fIrqLock == NULL)
        return 0;
    IOLockLock(fIrqLock);
    fDriverHandler = handler;
    fDriverArg = arg;
    IOLockUnlock(fIrqLock);
    if (fInterruptSource != NULL)
        fInterruptSource->enable();
    if (cookie != NULL)
        *cookie = (void *)1;
    return 0;
}

void
IONVMEController::unregisterIrq(void *cookie)
{
    (void)cookie;
    if (fInterruptSource != NULL)
        fInterruptSource->disable();
    if (fIrqLock != NULL) {
        IOLockLock(fIrqLock);
        fDriverHandler = NULL;
        fDriverArg = NULL;
        IOLockUnlock(fIrqLock);
    }
}

void
IONVMEController::interruptAction(IOInterruptEventSource *source, int count)
{
    (void)source;
    (void)count;
    void (*handler)(void *) = NULL;
    void *arg = NULL;

    if (fIrqLock != NULL) {
        IOLockLock(fIrqLock);
        handler = fDriverHandler;
        arg = fDriverArg;
        IOLockUnlock(fIrqLock);
    }
    if (handler != NULL)
        handler(arg);
}

void
IONVMEController::pollEntry(void *param, wait_result_t wr)
{
    IONVMEController *self = (IONVMEController *)param;

    (void)wr;
    self->pollLoop();
    thread_terminate(current_thread());
}

void
IONVMEController::pollLoop(void)
{
    UInt32 pollTicks = 0;

    while (!fStopping) {
        if (fDevice != NULL && nvme_eden_device_pending(fDevice)) {
            bool fullPoll = ((++pollTicks & 63) == 0);
            bool done = fullPoll ?
                nvme_eden_device_poll(fDevice) :
                nvme_eden_device_poll_active(fDevice);
            if (!done)
                IODelay(15);
        } else {
            AbsoluteTime deadline;
            bool busy = false;

            clock_interval_to_deadline(1, kMillisecondScale, &deadline);
            IOLockLock(fPendingLock);
            if (!fStopping && fPending == 0) {
                IOLockSleepDeadline(fPendingLock, &fPending, deadline,
                    THREAD_UNINT);
            } else {
                busy = true;
            }
            IOLockUnlock(fPendingLock);
            if (busy)
                IODelay(15);
            else if (fDevice != NULL)
                (void)nvme_eden_device_poll(fDevice);
        }
    }
    if (fThreadLock != NULL) {
        IOLockLock(fThreadLock);
        fPollExited = true;
        IOLockWakeup(fThreadLock, &fPollExited, false);
        IOLockUnlock(fThreadLock);
    }
}

bool
IONVMEController::canMapDirect(IOMemoryDescriptor *buffer, UInt64 length)
{
    UInt64 done = 0;
    UInt32 nseg = 0;
    UInt32 maxseg = (UInt32)((fMaxTransferBytes + 4095ULL) / 4096ULL) + 1;

    if (length == 0 || length > fMaxTransferBytes)
        return false;
    {
        IOByteCount segLen = 0;
        addr64_t phys = buffer->getPhysicalSegment(0, &segLen,
            kIOMemoryMapperNone);

        if (phys == 0 || segLen == 0)
            return false;
        if (((UInt64)phys & 3ULL) != 0)
            return false;
        if (((UInt64)phys & 4095ULL) == 0 &&
            (segLen >= length || (segLen & 4095ULL) == 0))
            return true;
    }
    while (done < length) {
        IOByteCount segLen = 0;
        addr64_t phys = buffer->getPhysicalSegment((IOByteCount)done,
            &segLen, kIOMemoryMapperNone);
        UInt64 off, take, pages, first;

        if (phys == 0 || segLen == 0)
            return false;
        if (((UInt64)phys & 3ULL) != 0)
            return false;
        off = (UInt64)phys & 4095ULL;
        if (done > 0 && off != 0)
            return false;
        take = (UInt64)segLen;
        if (take > length - done)
            take = length - done;
        first = take < 4096ULL - off ? take : 4096ULL - off;
        pages = 1;
        if (take > first)
            pages += (take - first + 4095ULL) / 4096ULL;
        if (nseg + pages > maxseg)
            return false;
        nseg += (UInt32)pages;
        done += take;
    }
    return true;
}

IOReturn
IONVMEController::submitBounce(IONVMERequest *req, void *ns, bool write,
    UInt64 block, UInt64 nblks, IOMemoryDescriptor *buffer, UInt64 length)
{
    IOBufferMemoryDescriptor *bmd;
    vm_size_t bounceSize = (vm_size_t)((length + 4095ULL) & ~4095ULL);
    void *bounce;

    bmd = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, bounceSize,
        kDmaHighMask);
    if (bmd == NULL) {
        bmd = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            kIODirectionInOut | kIOMemoryPhysicallyContiguous, bounceSize,
            kDmaLowMask);
    }
    if (bmd == NULL)
        return kIOReturnNoMemory;
    if (bmd->prepare(kIODirectionInOut) != kIOReturnSuccess) {
        bmd->release();
        return kIOReturnNoMemory;
    }
    bounce = bmd->getBytesNoCopy();
    if (bounce == NULL) {
        bmd->complete();
        bmd->release();
        return kIOReturnNoMemory;
    }
    if (write) {
        if (buffer->readBytes(0, bounce, (IOByteCount)length) != length) {
            bmd->complete();
            bmd->release();
            return kIOReturnIOError;
        }
    }
    req->bounce = bmd;
    req->readBounce = !write;
#ifdef NVME_EDEN_TEST_HOOK
    IOLog("IONVMEFamily: nvme_test: bounce request len=%llu\n",
        (unsigned long long)length);
#endif

    IOLockLock(fPendingLock);
    if (fStopping) {
        IOLockUnlock(fPendingLock);
        req->bounce = NULL;
        req->readBounce = false;
        bmd->complete();
        bmd->release();
        return kIOReturnNoDevice;
    }
    fPending++;
    req->counted = true;
    if (fPending == 1)
        IOLockWakeup(fPendingLock, &fPending, false);
    IOLockUnlock(fPendingLock);

    int rc = nvme_eden_ns_submit_rw(ns, bmd, 0, length, write ? 1 : 0,
        block, (unsigned)nblks, &req->cb);
    if (rc != 0) {
        IOLockLock(fPendingLock);
        if (req->counted) {
            fPending--;
            req->counted = false;
        }
        IOLockWakeup(fPendingLock, &fPending, false);
        IOLockUnlock(fPendingLock);
        req->bounce = NULL;
        req->readBounce = false;
        bmd->complete();
        bmd->release();
        return kIOReturnNoMemory;
    }
    return kIOReturnSuccess;
}

IOReturn
IONVMEController::asyncReadWrite(void *ns, bool write, UInt64 block,
    UInt64 nblks, IOMemoryDescriptor *buffer, IOStorageCompletion *completion)
{
    IONVMERequest *req;
    struct nvme_eden_ns_info ni;
    UInt64 length;
    UInt32 maxXfer;

    if (fDevice == NULL || fStopping || ns == NULL || buffer == NULL ||
        completion == NULL || nblks == 0)
        return kIOReturnBadArgument;
    nvme_eden_ns_info_query(ns, &ni);
    if (!ni.alive || ni.block_size == 0 || ni.nsze == 0)
        return kIOReturnNoDevice;
    if (block >= ni.nsze || nblks > (ni.nsze - block))
        return kIOReturnBadArgument;
    if (nblks > 65536ULL)
        return kIOReturnBadArgument;
    maxXfer = fMaxTransferBytes;
    if (ni.max_xfer != 0 && ni.max_xfer < maxXfer)
        maxXfer = ni.max_xfer;
    length = nblks * (UInt64)ni.block_size;
    if (length > maxXfer || length == 0)
        return kIOReturnBadArgument;

    req = new IONVMERequest();
    if (req == NULL)
        return kIOReturnNoMemory;
    req->owner = this;
    req->buffer = buffer;
    req->write = write;
    req->byteCount = length;
    req->completion = *completion;
    req->cb.fn = ionvmeRequestComplete;
    req->cb.arg = req;
    buffer->retain();

    if (canMapDirect(buffer, length)) {
        IOLockLock(fPendingLock);
        if (fStopping) {
            IOLockUnlock(fPendingLock);
            buffer->release();
            delete req;
            return kIOReturnNoDevice;
        }
        fPending++;
        req->counted = true;
        if (fPending == 1)
            IOLockWakeup(fPendingLock, &fPending, false);
        IOLockUnlock(fPendingLock);
        int rc = nvme_eden_ns_submit_rw(ns, buffer, 0, length,
            write ? 1 : 0, block, (unsigned)nblks, &req->cb);
        if (rc != 0) {
            IOLockLock(fPendingLock);
            fPending--;
            req->counted = false;
            IOLockWakeup(fPendingLock, &fPending, false);
            IOLockUnlock(fPendingLock);
            buffer->release();
            delete req;
            return kIOReturnNoMemory;
        }
        return kIOReturnSuccess;
    }

    IOReturn ret = submitBounce(req, ns, write, block, nblks, buffer,
        length);
    if (ret != kIOReturnSuccess) {
        buffer->release();
        delete req;
        return ret;
    }
    return kIOReturnSuccess;
}

void
IONVMEController::finishRequest(IONVMERequest *req, int status)
{
    bool syncWait;
    bool abandoned;
    bool copyBounce;
    bool wakePending = false;

    if (req == NULL)
        return;

    IOLockLock(fPendingLock);
    req->done = true;
    req->status = status;
    if (req->counted) {
        fPending--;
        req->counted = false;
        wakePending = (fPending == 0);
    }
    syncWait = req->syncWait;
    abandoned = req->abandoned;
    if (syncWait && !abandoned)
        IOLockWakeup(fPendingLock, req, false);
    if (wakePending)
        IOLockWakeup(fPendingLock, &fPending, false);
    IOLockUnlock(fPendingLock);

    if (syncWait) {
        if (abandoned) {
            if (req->bounce != NULL) {
                req->bounce->complete();
                req->bounce->release();
            }
            if (req->dsmMem != NULL) {
                req->dsmMem->complete();
                req->dsmMem->release();
            }
            delete req;
        }
        return;
    }

    copyBounce = req->readBounce && status == 0 && req->buffer != NULL &&
        req->bounce != NULL;
    if (copyBounce) {
        void *src = req->bounce->getBytesNoCopy();
        if (src == NULL ||
            req->buffer->writeBytes(0, src, (IOByteCount)req->byteCount) !=
                (IOByteCount)req->byteCount)
            status = 1;
    }
    if (req->bounce != NULL) {
        req->bounce->complete();
        req->bounce->release();
        req->bounce = NULL;
    }
    if (req->dsmMem != NULL) {
        req->dsmMem->complete();
        req->dsmMem->release();
        req->dsmMem = NULL;
    }
    if (req->buffer != NULL) {
        req->buffer->complete();
        IOStorage::complete(&req->completion,
            status == 0 ? kIOReturnSuccess : kIOReturnIOError,
            status == 0 ? (UInt64)req->byteCount : 0);
        req->buffer->release();
    } else {
        IOStorage::complete(&req->completion,
            status == 0 ? kIOReturnSuccess : kIOReturnIOError, 0);
    }
    delete req;
}

IOReturn
IONVMEController::waitPendingZero(UInt32 timeoutMs)
{
    AbsoluteTime deadline;
    bool empty;
    bool stopping;

    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);
    IOLockLock(fPendingLock);
    while (fPending > 0 && !fStopping) {
        if (IOLockSleepDeadline(fPendingLock, &fPending, deadline,
                THREAD_UNINT) == THREAD_TIMED_OUT)
            break;
    }
    empty = (fPending == 0);
    stopping = fStopping;
    IOLockUnlock(fPendingLock);
    if (empty)
        return kIOReturnSuccess;
    return stopping ? kIOReturnNoDevice : kIOReturnTimeout;
}

IOReturn
IONVMEController::waitRequest(IONVMERequest *req, UInt32 timeoutMs)
{
    AbsoluteTime deadline;
    bool done;
    bool stopping;
    int status;

    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);
    IOLockLock(fPendingLock);
    while (!req->done && !fStopping) {
        if (IOLockSleepDeadline(fPendingLock, req, deadline,
                THREAD_UNINT) == THREAD_TIMED_OUT)
            break;
    }
    done = req->done;
    stopping = fStopping;
    status = req->status;
    if (!done) {
        req->abandoned = true;
        IOLockUnlock(fPendingLock);
        return stopping ? kIOReturnNoDevice : kIOReturnTimeout;
    }
    IOLockUnlock(fPendingLock);
    if (req->bounce != NULL) {
        req->bounce->complete();
        req->bounce->release();
    }
    if (req->dsmMem != NULL) {
        req->dsmMem->complete();
        req->dsmMem->release();
    }
    delete req;
    return status == 0 ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IONVMEController::flush(void *ns)
{
    IONVMERequest *req;
    IOReturn waitRet;

    if (fDevice == NULL || fStopping || ns == NULL)
        return kIOReturnNoDevice;

    waitRet = waitPendingZero(30000);
    if (waitRet != kIOReturnSuccess)
        return waitRet;
    if (fStopping)
        return kIOReturnNoDevice;

    req = new IONVMERequest();
    if (req == NULL)
        return kIOReturnNoMemory;
    req->owner = this;
    req->syncWait = true;
    req->cb.fn = ionvmeRequestComplete;
    req->cb.arg = req;

    IOLockLock(fPendingLock);
    if (fStopping) {
        IOLockUnlock(fPendingLock);
        delete req;
        return kIOReturnNoDevice;
    }
    fPending++;
    req->counted = true;
    if (fPending == 1)
        IOLockWakeup(fPendingLock, &fPending, false);
    IOLockUnlock(fPendingLock);

    int rc = nvme_eden_ns_submit_flush(ns, &req->cb);
    if (rc != 0) {
        IOLockLock(fPendingLock);
        fPending--;
        req->counted = false;
        IOLockWakeup(fPendingLock, &fPending, false);
        IOLockUnlock(fPendingLock);
        delete req;
        return kIOReturnNoMemory;
    }
    return waitRequest(req, 30000);
}

IOReturn
IONVMEController::unmapBatch(void *ns, IOBufferMemoryDescriptor *mem,
    UInt32 count)
{
    IONVMERequest *req;

    if (fStopping) {
        mem->complete();
        mem->release();
        return kIOReturnNoDevice;
    }
    req = new IONVMERequest();
    if (req == NULL) {
        mem->complete();
        mem->release();
        return kIOReturnNoMemory;
    }
    req->owner = this;
    req->syncWait = true;
    req->dsmMem = mem;
    req->dsmPayload = mem->getBytesNoCopy();
    req->cb.fn = ionvmeRequestComplete;
    req->cb.arg = req;

    IOLockLock(fPendingLock);
    if (fStopping) {
        IOLockUnlock(fPendingLock);
        mem->complete();
        mem->release();
        delete req;
        return kIOReturnNoDevice;
    }
    fPending++;
    req->counted = true;
    if (fPending == 1)
        IOLockWakeup(fPendingLock, &fPending, false);
    IOLockUnlock(fPendingLock);

    int rc = nvme_eden_ns_submit_dsm(ns, req->dsmPayload, count, 0,
        &req->cb);
    if (rc != 0) {
        IOLockLock(fPendingLock);
        fPending--;
        req->counted = false;
        IOLockWakeup(fPendingLock, &fPending, false);
        IOLockUnlock(fPendingLock);
        mem->complete();
        mem->release();
        delete req;
        return kIOReturnNoMemory;
    }
    /*
     * waitRequest frees the request and its DSM buffer when the command
     * completes.  If it times out, finishRequest owns both until the HBA
     * can no longer DMA from the buffer.
     */
    return waitRequest(req, 60000);
}

IOReturn
IONVMEController::unmap(void *ns, const IOBlockStorageDeviceExtent *extents,
    UInt32 extentsCount)
{
    struct nvme_eden_ns_info ni;

    if (fDevice == NULL || fStopping || ns == NULL)
        return kIOReturnNoDevice;
    nvme_eden_ns_info_query(ns, &ni);
    if (!ni.alive)
        return kIOReturnNoDevice;
    if ((ni.flags & 0x01) == 0)
        return kIOReturnUnsupported;
    if (extents == NULL || extentsCount == 0)
        return kIOReturnSuccess;

    IOLockLock(fDsmLock);
    IOReturn result = kIOReturnSuccess;
    const UInt32 maxRanges = 256;
    const UInt64 memSize =
        ((UInt64)maxRanges * sizeof(IONVMEDsmRange) + 4095ULL) & ~4095ULL;

    for (UInt32 i = 0; i < extentsCount && result == kIOReturnSuccess; i++) {
        UInt64 slba = extents[i].blockStart;
        UInt64 rem = extents[i].blockCount;
        if (slba >= ni.nsze || rem > (ni.nsze - slba)) {
            result = kIOReturnBadArgument;
            break;
        }
        while (rem > 0) {
            IOBufferMemoryDescriptor *mem =
                IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
                    kIODirectionInOut | kIOMemoryPhysicallyContiguous,
                    (vm_size_t)memSize, kDmaHighMask);
            if (mem == NULL) {
                mem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
                    kernel_task,
                    kIODirectionInOut | kIOMemoryPhysicallyContiguous,
                    (vm_size_t)memSize, kDmaLowMask);
            }
            if (mem == NULL) {
                result = kIOReturnNoMemory;
                break;
            }
            if (mem->prepare(kIODirectionInOut) != kIOReturnSuccess) {
                mem->release();
                result = kIOReturnNoMemory;
                break;
            }
            IONVMEDsmRange *ranges =
                (IONVMEDsmRange *)mem->getBytesNoCopy();
            UInt32 batch = 0;
            while (rem > 0 && batch < maxRanges) {
                UInt32 nlb = (rem > 0xffffffffULL) ? 0xffffffffU :
                    (UInt32)rem;
                ranges[batch].attributes = 0;
                ranges[batch].length = OSSwapHostToLittleInt32(nlb);
                ranges[batch].startingLba = OSSwapHostToLittleInt64(slba);
                batch++;
                slba += nlb;
                rem -= nlb;
            }
            result = unmapBatch(ns, mem, batch);
            if (result != kIOReturnSuccess)
                break;
        }
    }
    IOLockUnlock(fDsmLock);
    return result;
}

bool
IONVMEController::createDisks(void)
{
    int count;
    UInt32 index = 0;

    count = nvme_eden_ns_count(fDevice);
    for (int i = 0; i < count && fNumDisks < 16; i++) {
        void *ns = nvme_eden_ns_at(fDevice, i);
        struct nvme_eden_ns_info ni;
        char name[32];

        if (ns == NULL)
            continue;
        nvme_eden_ns_info_query(ns, &ni);
        if (!ni.alive || ni.nsze == 0 || ni.block_size == 0)
            continue;
        IOLog("IONVMEFamily: identify ns=%u nsze=%llu ncap=%llu "
            "blockSize=%u\n", ni.id, ni.nsze, ni.ncap, ni.block_size);
        if (fNumDisks == 0) {
            fNamespace = ns;
            fNamespaceID = ni.id;
            fBlockCount = ni.nsze;
            fBlockSize = ni.block_size;
            UInt32 nsMax = ni.max_xfer;
            if (nsMax != 0 && nsMax < fMaxTransferBytes)
                fMaxTransferBytes = nsMax;
            fSupportsDSM = (ni.flags & 0x01) != 0;
            fVolatileWriteCache = (ni.flags & 0x02) != 0;
        }
        snprintf(name, sizeof(name), "nvme%u", index);
        IONVMEDisk *disk = new IONVMEDisk();
        if (disk == NULL)
            continue;
        if (!disk->initWithController(this, ns, &ni, name)) {
            disk->release();
            continue;
        }
        if (!disk->attach(this) || !disk->start(this)) {
            disk->release();
            continue;
        }
        disk->registerService();
        fDisks[fNumDisks++] = disk;
        IOLog("IONVMEFamily: published %s nsid=%u blocks=%llu (%llu MB) "
            "blockSize=%u maxXfer=%u %s model='%s' serial='%s'\n",
            name, ni.id, ni.nsze,
            (ni.nsze * (UInt64)ni.block_size) >> 20, ni.block_size,
            ni.max_xfer, fUseInterrupts ? "interrupt" : "async-polled",
            fModel, fSerial);
        index++;
    }
    return fNumDisks > 0;
}

bool
IONVMEController::start(IOService *provider)
{
    struct eden_platform *plat;
    struct nvme_eden_info info;
    UInt64 cap;
    UInt32 vs;
    UInt32 mqes, dstrd, toMs;
    int err;

    if (!super::start(provider))
        return false;
    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (fProvider == NULL)
        return false;
    fProvider->retain();
    if (!fProvider->open(this)) {
        fProvider->release();
        fProvider = NULL;
        return false;
    }
    fProviderOpen = true;
    fProvider->setMemoryEnable(true);
    fProvider->setBusMasterEnable(true);

    fIrqLock = IOLockAlloc();
    fPendingLock = IOLockAlloc();
    fDsmLock = IOLockAlloc();
    fThreadLock = IOLockAlloc();
    if (fIrqLock == NULL || fPendingLock == NULL || fDsmLock == NULL ||
        fThreadLock == NULL)
        goto fail;

    if (!mapRegisters())
        goto fail;

    cap = regRead64(0);
    vs = regRead32(8);
    mqes = (UInt32)(cap & 0xffffULL) + 1;
    dstrd = 4U << (UInt32)((cap >> 32) & 0xfULL);
    toMs = (UInt32)((cap >> 24) & 0xffULL) * 500U;
    if (toMs < 5000)
        toMs = 5000;
    IOLog("IONVMEFamily: CAP=%016llx VS=%u.%u.%u MQES=%u DSTRD=%u "
        "TO=%ums\n", cap, (vs >> 16) & 0xffffU, (vs >> 8) & 0xffU,
        vs & 0xffU, mqes, dstrd, toMs);

    if (!setupInterrupt()) {
        IOLog("IONVMEFamily: no PCI interrupt route, using async polling\n");
        fUseInterrupts = false;
    }

    fDevice = nvme_eden_device_create(this, "nvme", 0, fRegs, fRegSize);
    if (fDevice == NULL)
        goto fail;
    plat = nvme_eden_device_platform(fDevice);
    if (plat != NULL) {
        plat->irq_register = IONVMEController::irqRegisterBridge;
        plat->irq_unregister = IONVMEController::irqUnregisterBridge;
        plat->quiesce = IONVMEController::quiesceBridge;
    }

    nvme_os_set_poll_device(fDevice);
    err = nvme_eden_device_attach(fDevice);
    nvme_os_set_poll_device(NULL);
    if (err != 0) {
        IOLog("IONVMEFamily: attach failed (%d)\n", err);
        goto fail;
    }

    memset(&info, 0, sizeof(info));
    nvme_eden_info_query(fDevice, &info);
    if (!info.initialized || info.failed) {
        IOLog("IONVMEFamily: controller failed initialisation "
            "(failed=%d failed_admin=%d)\n", info.failed,
            info.failed_admin);
        goto fail;
    }
    ionvmeTrimCopy(fSerial, sizeof(fSerial),
        (const UInt8 *)info.serial, strlen(info.serial));
    ionvmeTrimCopy(fModel, sizeof(fModel),
        (const UInt8 *)info.model, strlen(info.model));
    ionvmeTrimCopy(fFirmware, sizeof(fFirmware),
        (const UInt8 *)info.firmware, strlen(info.firmware));
    fMaxTransferBytes = (UInt32)info.max_xfer_size;
    if (fMaxTransferBytes < 4096)
        fMaxTransferBytes = 4096;
    IOLog("IONVMEFamily: identify ctrl serial='%s' model='%s' fw='%s' "
        "maxXfer=%llu queues=%u adminTO=%u ioTO=%u aborts=%u\n",
        fSerial, fModel, fFirmware, info.max_xfer_size,
        info.num_io_queues, info.admin_timeout, info.io_timeout,
        info.enable_aborts);
    IOLog("IONVMEFamily: Set Features queues allocated: sq=%u cq=%u\n",
        info.num_io_queues, info.num_io_queues);

    fStopping = false;
    fPollExited = false;
    if (kernel_thread_start(IONVMEController::pollEntry, this,
            &fPollThread) != KERN_SUCCESS) {
        fPollThread = NULL;
        if (!fUseInterrupts)
            goto fail;
    }

    if (!createDisks()) {
        IOLog("IONVMEFamily: no usable namespace found\n");
        goto fail;
    }
    registerService();
    return true;

fail:
    stop(provider);
    return false;
}

void
IONVMEController::stop(IOService *provider)
{
    fStopping = true;

    if (fPendingLock != NULL) {
        IOLockLock(fPendingLock);
        IOLockWakeup(fPendingLock, &fPending, false);
        IOLockUnlock(fPendingLock);
    }
    if (fPollThread != NULL) {
        for (int i = 0; i < 1000; i++) {
            bool exited;
            if (fThreadLock != NULL) {
                IOLockLock(fThreadLock);
                exited = fPollExited;
                if (!exited)
                    IOLockSleep(fThreadLock, &fPollExited,
                        THREAD_UNINT);
                exited = fPollExited;
                IOLockUnlock(fThreadLock);
            } else {
                exited = true;
            }
            if (exited)
                break;
            IOSleep(1);
        }
        thread_deallocate(fPollThread);
        fPollThread = NULL;
    }

    if (fInterruptSource != NULL) {
        fInterruptSource->disable();
        if (fWorkLoop != NULL)
            fWorkLoop->removeEventSource(fInterruptSource);
        fInterruptSource->release();
        fInterruptSource = NULL;
    }
    if (fWorkLoop != NULL) {
        fWorkLoop->release();
        fWorkLoop = NULL;
    }

    for (UInt32 i = 0; i < fNumDisks; i++) {
        if (fDisks[i] != NULL) {
            fDisks[i]->terminate();
            fDisks[i]->release();
            fDisks[i] = NULL;
        }
    }
    fNumDisks = 0;

    if (fDevice != NULL) {
        nvme_eden_device_detach(fDevice);
        nvme_eden_device_destroy(fDevice);
        fDevice = NULL;
    }
    if (fRegMap != NULL) {
        fRegMap->release();
        fRegMap = NULL;
        fRegs = NULL;
    }
    if (fRegDesc != NULL) {
        fRegDesc->release();
        fRegDesc = NULL;
    }
    if (fProvider != NULL) {
        if (fProviderOpen) {
            fProvider->close(this);
            fProviderOpen = false;
        }
        fProvider->release();
        fProvider = NULL;
    }
    if (fThreadLock != NULL) { IOLockFree(fThreadLock); fThreadLock = NULL; }
    if (fDsmLock != NULL) { IOLockFree(fDsmLock); fDsmLock = NULL; }
    if (fPendingLock != NULL) { IOLockFree(fPendingLock); fPendingLock = NULL; }
    if (fIrqLock != NULL) { IOLockFree(fIrqLock); fIrqLock = NULL; }
    super::stop(provider);
}

void
IONVMEController::free(void)
{
    fProvider = NULL;
    fRegMap = NULL;
    fRegDesc = NULL;
    fRegs = NULL;
    fWorkLoop = NULL;
    fInterruptSource = NULL;
    fPollThread = NULL;
    fDevice = NULL;
    fNamespace = NULL;
    fIrqLock = NULL;
    fPendingLock = NULL;
    fDsmLock = NULL;
    fThreadLock = NULL;
    for (UInt32 i = 0; i < 16; i++)
        fDisks[i] = NULL;
    fNumDisks = 0;
    super::free();
}
