/*
 * IOVirtIOBlock.cpp - interrupt-driven multi-request virtio-blk block storage
 * over IOVirtIOTransport (VIRTIO 1.1, section 5.2).
 *
 * Copyright (c) 2026 The PureDarwin Project
 *
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 */
#include "IOVirtIOBlock.h"
#include "IOVirtIOBlockDisk.h"

#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <kern/thread.h>

#define super IOService
OSDefineMetaClassAndStructors(IOVirtIOBlock, IOService);

// Offsets into struct virtio_blk_config (VIRTIO 1.1 section 5.2.4).
enum {
    kBlkCfgCapacity = 0,    // u64, in 512-byte sectors
    kBlkCfgSizeMax  = 8,    // u32
    kBlkCfgSegMax   = 12,   // u32
    kBlkCfgGeometry = 16,   // u16 cylinders, u8 heads, u8 sectors
    kBlkCfgBlkSize  = 20,   // u32
};

static uint32_t
cfgRead32(volatile uint8_t *cfg, unsigned off)
{
    return OSReadLittleInt32((void *)cfg, off);
}

static uint64_t
cfgRead64(volatile uint8_t *cfg, unsigned off)
{
    return (uint64_t)cfgRead32(cfg, off) |
           ((uint64_t)cfgRead32(cfg, off + 4) << 32);
}

static IOReturn
statusToIOReturn(uint8_t status)
{
    if (status == kVirtIOBlkStatusOK)
        return kIOReturnSuccess;
    if (status == kVirtIOBlkStatusUnsupp)
        return kIOReturnUnsupported;
    return kIOReturnIOError;
}

bool
IOVirtIOBlock::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fPCIDevice = OSDynamicCast(IOPCIDevice, provider);
    if (!fPCIDevice)
        return false;

    fPCIDevice->retain();
    if (!fPCIDevice->open(this)) {
        IOLog("IOVirtIOBlock: failed to open PCI device\n");
        return false;
    }

    if (!fTransport.attach(fPCIDevice)) {
        IOLog("IOVirtIOBlock: failed to find/map virtio-pci capabilities\n");
        fPCIDevice->close(this);
        return false;
    }

    // Negotiate only features we implement, plus VIRTIO_F_VERSION_1 (enforced by transport).
    uint32_t offered = fTransport.deviceFeaturesLow();
    uint32_t wanted  = offered & (kVirtIOBlkFBlkSize | kVirtIOBlkFFlush |
                                  kVirtIOBlkFRO | kVirtIOBlkFSegMax |
                                  kVirtIOBlkFSizeMax | kVirtIOBlkFGeometry);
    if (!fTransport.negotiateFeatures(wanted)) {
        IOLog("IOVirtIOBlock: device rejected feature negotiation\n");
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }
    fReadOnly = (wanted & kVirtIOBlkFRO) != 0;
    fHasFlush = (wanted & kVirtIOBlkFFlush) != 0;

    volatile uint8_t *cfg = fTransport.deviceConfig();
    if (!cfg) {
        IOLog("IOVirtIOBlock: no device config region\n");
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    // capacity is always in 512-byte sectors regardless of blk_size.
    uint64_t sectors = cfgRead64(cfg, kBlkCfgCapacity);

    fBlockSize = 512;
    if (wanted & kVirtIOBlkFBlkSize) {
        uint32_t bs = cfgRead32(cfg, kBlkCfgBlkSize);
        if (bs >= 512 && (bs % 512) == 0 && (bs & (bs - 1)) == 0)
            fBlockSize = bs;
    }
    fBlockCount = sectors / (fBlockSize / 512);

    if (fBlockCount == 0) {
        IOLog("IOVirtIOBlock: device reports zero capacity\n");
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    if (!fTransport.initQueue(&fQueue, 0, kQueueSize)) {
        IOLog("IOVirtIOBlock: failed to init request virtqueue\n");
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }
    if (fQueue.queueSize < 3 || fQueue.queueSize > kMaxQueueSize) {
        IOLog("IOVirtIOBlock: unsupported queue size %u\n", (unsigned)fQueue.queueSize);
        fTransport.freeQueue(&fQueue);
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    // Enable free-list descriptor management for concurrent out-of-order completions.
    fTransport.enableFreeList(&fQueue);

    // Honour device seg_max and size_max when offered.
    UInt32 maxData = kMaxDataDesc;
    if (fQueue.queueSize > 2 && maxData > (UInt32)(fQueue.queueSize - 2))
        maxData = (UInt32)(fQueue.queueSize - 2);
    if (wanted & kVirtIOBlkFSegMax) {
        uint32_t devSegMax = cfgRead32(cfg, kBlkCfgSegMax);
        if (devSegMax >= 1 && devSegMax < maxData)
            maxData = devSegMax;
    }
    fMaxDataDesc = maxData;

    fMaxSegBytes = 0xFFFFFFFFU;
    if (wanted & kVirtIOBlkFSizeMax) {
        uint32_t devSizeMax = cfgRead32(cfg, kBlkCfgSizeMax);
        if (devSizeMax >= 4096)
            fMaxSegBytes = devSizeMax;
    }

    fNumSlots = fQueue.queueSize / 3;
    if (fNumSlots == 0) fNumSlots = 1;
    if (fNumSlots > kMaxSlots) fNumSlots = kMaxSlots;
    fFlushSlotIdx = (fNumSlots >= 2) ? (int)(fNumSlots - 1) : -1;

    bzero(fSlots, sizeof(fSlots));
    for (unsigned i = 0; i < kMaxQueueSize; i++)
        fDescToSlot[i] = -1;
    fNextSlotHint  = 0;
    fInFlightCount = 0;
    fFlushWaiters  = 0;
    fFlushPending  = false;
    fFlushActive   = false;
    fUseMsix       = false;
    fStopping      = false;

    // Contiguous cacheline-isolated request header/status pool for all in-flight slots.
    size_t reqBytes = sizeof(VirtIOBlkSlotDMA) * fNumSlots;
    fReqBuf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        reqBytes, 0xFFFFFFFFULL);
    if (!fReqBuf) {
        fReqBuf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous,
            reqBytes, 0ULL);
    }
    if (!fReqBuf) {
        IOLog("IOVirtIOBlock: failed to allocate request buffer (%zu bytes)\n", reqBytes);
        fTransport.freeQueue(&fQueue);
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }
    fReqBuf->prepare();
    fReqDMA = (VirtIOBlkSlotDMA *)fReqBuf->getBytesNoCopy();
    bzero(fReqDMA, reqBytes);
    IOByteCount seglen = 0;
    fReqBufPhys = fReqBuf->getPhysicalSegment(0, &seglen, 0);
    if (!fReqBufPhys || seglen < reqBytes) {
        IOLog("IOVirtIOBlock: request buffer not physically contiguous\n");
        fTransport.freeQueue(&fQueue);
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    fEntriesPoolBytes = sizeof(VirtIOChainEntry) * fNumSlots * (kMaxDataDesc + 2);
    fEntriesPool = (VirtIOChainEntry *)IOMalloc(fEntriesPoolBytes);
    if (!fEntriesPool) {
        IOLog("IOVirtIOBlock: failed to allocate entries pool (%zu bytes)\n", fEntriesPoolBytes);
        fTransport.freeQueue(&fQueue);
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    fLock = IOLockAlloc();
    if (!fLock) {
        fTransport.freeQueue(&fQueue);
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    if (!setupInterrupt()) {
        IOLog("IOVirtIOBlock: no PCI interrupt route, starting async completion thread\n");
        fPollThreadRunning = true;
        if (kernel_thread_start(pollThreadEntry, this, &fPollThread) != KERN_SUCCESS) {
            fPollThreadRunning = false;
            fPollThread = NULL;
            IOLog("IOVirtIOBlock: failed to start completion thread, falling back to sync poll\n");
        }
    }

    fTransport.setInterruptsEnabled(&fQueue, fUseInterrupts);
    fTransport.setDriverOk();

    IOLog("IOVirtIOBlock: %llu blocks of %u bytes (%llu MB)%s%s%s, queue=%u slots=%u maxSegs=%u\n",
          fBlockCount, (unsigned)fBlockSize,
          (fBlockCount * fBlockSize) >> 20,
          fReadOnly ? ", read-only" : "",
          fHasFlush ? ", flush" : "",
          fUseInterrupts ? ", interrupt driven" : (fPollThreadRunning ? ", async-polled" : ", polling"),
          (unsigned)fQueue.queueSize, fNumSlots, (unsigned)fMaxDataDesc);

    fDisk = new IOVirtIOBlockDisk;
    if (!fDisk || !fDisk->initWithController(this)) {
        IOLog("IOVirtIOBlock: failed to create disk nub\n");
        if (fDisk) { fDisk->release(); fDisk = NULL; }
        stop(provider);
        return false;
    }
    if (!fDisk->attach(this) || !fDisk->start(this)) {
        IOLog("IOVirtIOBlock: failed to attach/start disk nub\n");
        fDisk->release();
        fDisk = NULL;
        stop(provider);
        return false;
    }
    fDisk->registerService();

    registerService();
    return true;
}

void
IOVirtIOBlock::stop(IOService *provider)
{
    if (fDisk) {
        fDisk->terminate();
        fDisk->release();
        fDisk = NULL;
    }
    if (fLock) {
        IOLockLock(fLock);
        fStopping = true;
        IOLockWakeup(fLock, &fSlots, false);
        IOLockWakeup(fLock, &fInFlightCount, false);
        IOLockWakeup(fLock, &fFlushActive, false);
        uint64_t deadline;
        clock_interval_to_deadline(2000, kMillisecondScale, &deadline);
        while (fInFlightCount > 0 || fPollThreadRunning) {
            if (IOLockSleepDeadline(fLock, &fInFlightCount, deadline, THREAD_UNINT) == THREAD_TIMED_OUT)
                break;
        }
        IOLockUnlock(fLock);
    }
    if (fPollThread) {
        thread_deallocate(fPollThread);
        fPollThread = NULL;
    }
    if (fInterruptSource) {
        fInterruptSource->disable();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fInterruptSource);
        fInterruptSource->release();
        fInterruptSource = NULL;
    }
    fUseInterrupts = false;
    fTransport.freeQueue(&fQueue);
    fTransport.detach();
    if (fPCIDevice)
        fPCIDevice->close(this);
    super::stop(provider);
}

void
IOVirtIOBlock::free()
{
    if (fInterruptSource) {
        fInterruptSource->release();
        fInterruptSource = NULL;
    }
    if (fWorkLoop) {
        fWorkLoop->release();
        fWorkLoop = NULL;
    }
    if (fLock) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    if (fEntriesPool) {
        IOFree(fEntriesPool, fEntriesPoolBytes);
        fEntriesPool = NULL;
        fEntriesPoolBytes = 0;
    }
    if (fReqBuf) {
        fReqBuf->complete();
        fReqBuf->release();
        fReqBuf = NULL;
    }
    if (fPCIDevice) {
        fPCIDevice->release();
        fPCIDevice = NULL;
    }
    super::free();
}

bool
IOVirtIOBlock::setupInterrupt()
{
    int chosenIdx = -1;
    bool chosenMsix = false;

    // Scan PCI interrupt indices: prefer legacy INTx when available; fall back
    // to MSI-X with explicit VirtIO queue vector routing.
    for (int idx = 0; idx < 8; idx++) {
        int type = 0;
        if (fPCIDevice->getInterruptType(idx, &type) != kIOReturnSuccess)
            continue;
        if (!(type & kIOInterruptTypePCIMessaged)) {
            chosenIdx = idx;
            chosenMsix = false;
            break;
        }
        if (chosenIdx < 0) {
            chosenIdx = idx;
            chosenMsix = true;
        }
    }
    if (chosenIdx < 0)
        return false;

    if (chosenMsix) {
        if (!fTransport.setMsixVectors(&fQueue, 0, IOVirtIOTransport::kNoVector))
            return false;
    }

    fWorkLoop = IOWorkLoop::workLoop();
    if (!fWorkLoop)
        return false;
    fInterruptSource = IOInterruptEventSource::interruptEventSource(this,
        OSMemberFunctionCast(IOInterruptEventAction, this, &IOVirtIOBlock::interruptOccurred),
        fPCIDevice, chosenIdx);
    if (!fInterruptSource || fWorkLoop->addEventSource(fInterruptSource) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fInterruptSource);
        return false;
    }
    fInterruptSource->enable();
    fUseInterrupts = true;
    fUseMsix = chosenMsix;
    return true;
}

void
IOVirtIOBlock::interruptOccurred(IOInterruptEventSource *, int)
{
    if (!fUseMsix) {
        // Reading ISR acknowledges and deasserts the level-triggered INTx line.
        uint8_t isr = fTransport.readIsr();
        if (!(isr & 1) && !fTransport.hasCompleted(&fQueue))
            return;
    } else if (!fTransport.hasCompleted(&fQueue)) {
        return;
    }
    drainCompletions();
}

void
IOVirtIOBlock::pollThreadEntry(void *param, wait_result_t)
{
    IOVirtIOBlock *self = (IOVirtIOBlock *)param;
    self->pollLoop();
    thread_terminate(current_thread());
}

void
IOVirtIOBlock::pollLoop()
{
    CompletedAsync batch[kCompleteBatch];
    unsigned backoffUs = 1;
    IOLockLock(fLock);
    while (!fStopping) {
        if (fInFlightCount == 0) {
            backoffUs = 1;
            IOLockSleep(fLock, &fInFlightCount, THREAD_UNINT);
            continue;
        }
        if (fTransport.hasCompleted(&fQueue)) {
            backoffUs = 1;
            unsigned doneCount = 0;
            drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
            if (doneCount > 0) {
                IOLockUnlock(fLock);
                finishAsyncList(batch, doneCount);
                IOLockLock(fLock);
            }
        } else if (backoffUs <= 32) {
            unsigned delayUs = backoffUs;
            backoffUs <<= 1;
            IOLockUnlock(fLock);
            IODelay(delayUs);
            IOLockLock(fLock);
        } else {
            uint64_t slice;
            clock_interval_to_deadline(1, kMillisecondScale, &slice);
            IOLockSleepDeadline(fLock, &fInFlightCount, slice, THREAD_UNINT);
        }
    }
    fPollThreadRunning = false;
    IOLockWakeup(fLock, &fInFlightCount, false);
    IOLockUnlock(fLock);
}

int
IOVirtIOBlock::allocSlotLocked(bool forFlush)
{
    if (forFlush && fFlushSlotIdx >= 0) {
        unsigned idx = (unsigned)fFlushSlotIdx;
        if (!fSlots[idx].inUse) {
            fSlots[idx].inUse    = true;
            fSlots[idx].done     = false;
            fSlots[idx].async    = false;
            fSlots[idx].timedOut = false;
            fSlots[idx].result   = kIOReturnIOError;
            fSlots[idx].buffer   = NULL;
            return (int)idx;
        }
        return -1;
    }

    unsigned ioSlots = (fFlushSlotIdx >= 0) ? (unsigned)fFlushSlotIdx : fNumSlots;
    if (ioSlots == 0)
        return -1;
    for (unsigned n = 0; n < ioSlots; n++) {
        unsigned idx = (fNextSlotHint + n) % ioSlots;
        if (!fSlots[idx].inUse) {
            fSlots[idx].inUse    = true;
            fSlots[idx].done     = false;
            fSlots[idx].async    = false;
            fSlots[idx].timedOut = false;
            fSlots[idx].result   = kIOReturnIOError;
            fSlots[idx].buffer   = NULL;
            fNextSlotHint = (idx + 1) % ioSlots;
            return (int)idx;
        }
    }
    return -1;
}

// Caller holds fLock. Collects async completions into doneList so they can be
// invoked after fLock is released (preventing lock inversion / reentrancy deadlocks).
void
IOVirtIOBlock::drainCompletionsLocked(CompletedAsync *doneList, unsigned maxDone,
                                      unsigned *doneCount)
{
    uint16_t descId = 0;
    uint32_t usedLen = 0;
    bool wokeSlots = false;

    while (*doneCount < maxDone && fTransport.popUsed(&fQueue, &descId, &usedLen)) {
        (void)usedLen;
        fTransport.freeDescChain(&fQueue, descId);

        if (descId >= kMaxQueueSize) {
            IOLog("IOVirtIOBlock: ignoring out-of-range used desc %u\n", (unsigned)descId);
            continue;
        }
        int16_t slotIdx = fDescToSlot[descId];
        fDescToSlot[descId] = -1;
        if (slotIdx < 0 || (unsigned)slotIdx >= fNumSlots) {
            IOLog("IOVirtIOBlock: completion for untracked desc %u\n", (unsigned)descId);
            continue;
        }

        ReqSlot *slot = &fSlots[slotIdx];
        uint8_t status = fReqDMA[slotIdx].status;
        IOReturn ret = statusToIOReturn(status);
        if (ret != kIOReturnSuccess) {
            IOLog("IOVirtIOBlock: request type %u sector %llu status %u\n",
                  slot->reqType, slot->sector, (unsigned)status);
        }

        if (fInFlightCount > 0)
            fInFlightCount--;

        if (slot->timedOut) {
            // Late completion of a timed-out synchronous request: reclaim slot safely.
            slot->inUse    = false;
            slot->timedOut = false;
            wokeSlots      = true;
        } else if (slot->async) {
            CompletedAsync *c = &doneList[(*doneCount)++];
            c->buffer     = slot->buffer;
            c->completion = slot->completion;
            c->byteCount  = slot->byteCount;
            c->status     = ret;
            slot->buffer = NULL;
            slot->async  = false;
            slot->inUse  = false;
            wokeSlots    = true;
        } else {
            slot->result = ret;
            slot->done   = true;
            IOLockWakeup(fLock, slot, false);
        }
    }

    if (wokeSlots)
        IOLockWakeup(fLock, &fSlots, false);
    if (fInFlightCount == 0 && (fFlushPending || fStopping))
        IOLockWakeup(fLock, &fInFlightCount, false);
}

void
IOVirtIOBlock::finishAsyncList(CompletedAsync *doneList, unsigned doneCount)
{
    for (unsigned i = 0; i < doneCount; i++) {
        CompletedAsync *c = &doneList[i];
        if (c->buffer)
            c->buffer->complete();
        IOStorage::complete(&c->completion, c->status,
            c->status == kIOReturnSuccess ? c->byteCount : 0);
    }
}

void
IOVirtIOBlock::drainCompletions()
{
    CompletedAsync batch[kCompleteBatch];
    unsigned doneCount;
    bool more;

    do {
        doneCount = 0;
        IOLockLock(fLock);
        drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
        more = fTransport.hasCompleted(&fQueue);
        IOLockUnlock(fLock);
        if (doneCount > 0)
            finishAsyncList(batch, doneCount);
    } while (doneCount == kCompleteBatch || more);
}

// Populates entries[1..1+nData-1] with physical scatter-gather segments for
// [offset, offset+length) of buffer. Returns number of data segments, or 0 on error.
unsigned
IOVirtIOBlock::buildDataEntries(IOMemoryDescriptor *buffer, UInt64 offset, UInt64 length,
                                bool deviceWrites, VirtIOChainEntry *entries,
                                unsigned maxData, bool *outTooMany)
{
    *outTooMany = false;
    if (length == 0)
        return 0;

    unsigned count = 0;
    UInt64 done = 0;
    while (done < length) {
        IOByteCount seglen = 0;
        addr64_t phys = buffer->getPhysicalSegment(offset + done, &seglen, 0);
        if (!phys || seglen == 0)
            return 0;
        if (seglen > length - done)
            seglen = length - done;

        UInt64 segDone = 0;
        while (segDone < seglen) {
            if (count >= maxData) {
                *outTooMany = true;
                return 0;
            }
            UInt64 piece = seglen - segDone;
            if (piece > fMaxSegBytes)
                piece = fMaxSegBytes;

            entries[1 + count].addr     = phys + segDone;
            entries[1 + count].len      = (uint32_t)piece;
            entries[1 + count].write    = deviceWrites;
            entries[1 + count].indirect = false;
            count++;
            segDone += piece;
        }
        done += seglen;
    }
    return count;
}

IOReturn
IOVirtIOBlock::asyncReadWrite(bool write, UInt64 block, UInt64 nblks,
                              IOMemoryDescriptor *buffer,
                              IOStorageCompletion *completion)
{
    if (!buffer || nblks == 0)
        return kIOReturnBadArgument;
    if (block > fBlockCount || nblks > fBlockCount - block)
        return kIOReturnBadArgument;
    if (write && fReadOnly)
        return kIOReturnNotWritable;

    const UInt64 sectorsPerBlock = fBlockSize / 512;
    const UInt64 length = nblks * fBlockSize;

    // Fast path: non-blocking multi-request async DMA (interrupt-driven or
    // dedicated completion thread), with zero stack-allocated descriptor arrays.
    if (fUseInterrupts || fPollThreadRunning) {
        IOLockLock(fLock);
        int slotIdx = -1;
        while (!fStopping) {
            if (!fFlushPending) {
                slotIdx = allocSlotLocked();
                if (slotIdx >= 0)
                    break;
            }
            IOLockSleep(fLock, &fSlots, THREAD_UNINT);
        }
        if (fStopping || slotIdx < 0) {
            IOLockUnlock(fLock);
            buffer->complete();
            IOStorage::complete(completion, kIOReturnNoDevice, 0);
            return kIOReturnSuccess;
        }
        IOLockUnlock(fLock);

        VirtIOChainEntry *entries = &fEntriesPool[(size_t)slotIdx * (kMaxDataDesc + 2)];
        bool tooMany = false;
        unsigned nData = buildDataEntries(buffer, 0, length, !write, entries,
                                          fMaxDataDesc, &tooMany);
        if (nData > 0) {
            unsigned totalDesc = nData + 2;
            uint32_t type = write ? kVirtIOBlkTypeOut : kVirtIOBlkTypeIn;
            uint64_t sector = block * sectorsPerBlock;

            IOLockLock(fLock);
            while (!fStopping && (fFlushPending || fQueue.numFree < totalDesc))
                IOLockSleep(fLock, &fSlots, THREAD_UNINT);
            if (fStopping) {
                fSlots[slotIdx].inUse = false;
                IOLockWakeup(fLock, &fSlots, false);
                IOLockUnlock(fLock);
                buffer->complete();
                IOStorage::complete(completion, kIOReturnNoDevice, 0);
                return kIOReturnSuccess;
            }

            VirtIOBlkSlotDMA *dma = &fReqDMA[slotIdx];
            uint64_t hdrPhys    = fReqBufPhys + (uint64_t)slotIdx * sizeof(VirtIOBlkSlotDMA);
            uint64_t statusPhys = hdrPhys + sizeof(VirtIOBlkReqHdr);

            dma->hdr.type     = OSSwapHostToLittleInt32(type);
            dma->hdr.reserved = 0;
            dma->hdr.sector   = OSSwapHostToLittleInt64(sector);
            dma->status       = 0xff;

            entries[0].addr     = hdrPhys;
            entries[0].len      = sizeof(VirtIOBlkReqHdr);
            entries[0].write    = false;
            entries[0].indirect = false;

            entries[totalDesc - 1].addr     = statusPhys;
            entries[totalDesc - 1].len      = 1;
            entries[totalDesc - 1].write    = true;
            entries[totalDesc - 1].indirect = false;

            int head = fTransport.addDescChainFree(&fQueue, entries, totalDesc);
            if (head < 0 || head >= (int)kMaxQueueSize) {
                fSlots[slotIdx].inUse = false;
                IOLockWakeup(fLock, &fSlots, false);
                IOLockUnlock(fLock);
                buffer->complete();
                IOStorage::complete(completion, kIOReturnNoResources, 0);
                return kIOReturnSuccess;
            }

            ReqSlot *slot = &fSlots[slotIdx];
            slot->headDesc   = (uint16_t)head;
            slot->reqType    = type;
            slot->sector     = sector;
            slot->async      = true;
            slot->buffer     = buffer;
            slot->completion = *completion;
            slot->byteCount  = length;
            fDescToSlot[head] = (int16_t)slotIdx;
            fInFlightCount++;
            if (!fUseInterrupts && fInFlightCount == 1)
                IOLockWakeup(fLock, &fInFlightCount, false);

            fTransport.notify(&fQueue);
            IOLockUnlock(fLock);
            return kIOReturnSuccess;
        }

        IOLockLock(fLock);
        fSlots[slotIdx].inUse = false;
        IOLockWakeup(fLock, &fSlots, false);
        IOLockUnlock(fLock);
        if (!tooMany) {
            buffer->complete();
            IOStorage::complete(completion, kIOReturnVMError, 0);
            return kIOReturnSuccess;
        }
    }

    // Fallback: fragmented multi-chunk request (>64 scatter-gather segments).
    IOReturn ret = readWrite(write, block, nblks, buffer);
    buffer->complete();
    IOStorage::complete(completion, ret,
        ret == kIOReturnSuccess ? length : 0);
    return kIOReturnSuccess;
}

// Caller holds fLock. Submits one request synchronously and waits for completion.
IOReturn
IOVirtIOBlock::submitSyncLocked(uint32_t type, uint64_t sector,
                                IOMemoryDescriptor *buffer, UInt64 offset, UInt64 length,
                                bool deviceWrites, bool isFlush)
{
    int slotIdx = -1;
    while (!fStopping) {
        if (isFlush || !fFlushPending) {
            slotIdx = allocSlotLocked(isFlush);
            if (slotIdx >= 0)
                break;
        }
        IOLockSleep(fLock, &fSlots, THREAD_UNINT);
    }
    if (fStopping || slotIdx < 0)
        return kIOReturnNoDevice;

    VirtIOChainEntry *entries = &fEntriesPool[(size_t)slotIdx * (kMaxDataDesc + 2)];
    unsigned nData = 0;
    if (length > 0) {
        bool tooMany = false;
        nData = buildDataEntries(buffer, offset, length, deviceWrites, entries,
                                 fMaxDataDesc, &tooMany);
        if (tooMany || nData == 0) {
            fSlots[slotIdx].inUse = false;
            IOLockWakeup(fLock, &fSlots, false);
            return tooMany ? kIOReturnNoResources : kIOReturnVMError;
        }
    }

    unsigned totalDesc = nData + 2;
    while (!fStopping && fQueue.numFree < totalDesc)
        IOLockSleep(fLock, &fSlots, THREAD_UNINT);
    if (fStopping) {
        fSlots[slotIdx].inUse = false;
        IOLockWakeup(fLock, &fSlots, false);
        return kIOReturnNoDevice;
    }

    VirtIOBlkSlotDMA *dma = &fReqDMA[slotIdx];
    uint64_t hdrPhys    = fReqBufPhys + (uint64_t)slotIdx * sizeof(VirtIOBlkSlotDMA);
    uint64_t statusPhys = hdrPhys + sizeof(VirtIOBlkReqHdr);

    dma->hdr.type     = OSSwapHostToLittleInt32(type);
    dma->hdr.reserved = 0;
    dma->hdr.sector   = OSSwapHostToLittleInt64(sector);
    dma->status       = 0xff;

    entries[0].addr     = hdrPhys;
    entries[0].len      = sizeof(VirtIOBlkReqHdr);
    entries[0].write    = false;
    entries[0].indirect = false;

    entries[totalDesc - 1].addr     = statusPhys;
    entries[totalDesc - 1].len      = 1;
    entries[totalDesc - 1].write    = true;
    entries[totalDesc - 1].indirect = false;

    int head = fTransport.addDescChainFree(&fQueue, entries, totalDesc);
    if (head < 0 || head >= (int)kMaxQueueSize) {
        fSlots[slotIdx].inUse = false;
        IOLockWakeup(fLock, &fSlots, false);
        return kIOReturnNoResources;
    }

    ReqSlot *slot = &fSlots[slotIdx];
    slot->headDesc = (uint16_t)head;
    slot->reqType  = type;
    slot->sector   = sector;
    slot->async    = false;
    slot->done     = false;
    fDescToSlot[head] = (int16_t)slotIdx;
    fInFlightCount++;
    if (!fUseInterrupts && fInFlightCount == 1)
        IOLockWakeup(fLock, &fInFlightCount, false);

    fTransport.notify(&fQueue);

    uint64_t deadline, now;
    clock_interval_to_deadline(kIOTimeoutMs, kMillisecondScale, &deadline);
    CompletedAsync batch[kCompleteBatch];
    unsigned fallbackBackoffUs = 1;

    while (!slot->done) {
        if (fUseInterrupts || fPollThreadRunning) {
            uint64_t slice;
            clock_interval_to_deadline(50, kMillisecondScale, &slice);
            if (slice > deadline)
                slice = deadline;
            IOLockSleepDeadline(fLock, slot, slice, THREAD_UNINT);
            if (slot->done)
                break;
            if (fTransport.hasCompleted(&fQueue)) {
                unsigned doneCount = 0;
                drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
                if (doneCount > 0) {
                    IOLockUnlock(fLock);
                    finishAsyncList(batch, doneCount);
                    IOLockLock(fLock);
                }
                if (slot->done)
                    break;
            }
        } else {
            if (fTransport.hasCompleted(&fQueue)) {
                fallbackBackoffUs = 1;
                unsigned doneCount = 0;
                drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
                if (doneCount > 0) {
                    IOLockUnlock(fLock);
                    finishAsyncList(batch, doneCount);
                    IOLockLock(fLock);
                }
                if (slot->done)
                    break;
            } else if (fallbackBackoffUs <= 64) {
                unsigned delayUs = fallbackBackoffUs;
                fallbackBackoffUs <<= 1;
                IOLockUnlock(fLock);
                IODelay(delayUs);
                IOLockLock(fLock);
            } else {
                IOLockUnlock(fLock);
                IOSleep(1);
                IOLockLock(fLock);
            }
        }

        clock_get_uptime(&now);
        if (now >= deadline) {
            IOLog("IOVirtIOBlock: request type %u sector %llu timed out\n", type, sector);
            slot->timedOut = true;
            return kIOReturnTimeout;
        }
    }

    IOReturn ret = slot->result;
    slot->inUse = false;
    IOLockWakeup(fLock, &fSlots, false);
    if (fInFlightCount == 0 && (fFlushPending || fStopping))
        IOLockWakeup(fLock, &fInFlightCount, false);
    return ret;
}

IOReturn
IOVirtIOBlock::readWrite(bool write, UInt64 block, UInt64 nblks,
                         IOMemoryDescriptor *buffer)
{
    if (!buffer || nblks == 0)
        return kIOReturnBadArgument;
    if (block > fBlockCount || nblks > fBlockCount - block)
        return kIOReturnBadArgument;
    if (write && fReadOnly)
        return kIOReturnNotWritable;

    const UInt64 sectorsPerBlock = fBlockSize / 512;
    IOReturn ret = kIOReturnSuccess;

    IOLockLock(fLock);

    UInt64 blockDone = 0;
    UInt64 chunkBlocks = nblks;
    while (blockDone < nblks) {
        UInt64 remain = nblks - blockDone;
        if (chunkBlocks > remain)
            chunkBlocks = remain;

        UInt64 offset = blockDone * fBlockSize;
        UInt64 length = chunkBlocks * fBlockSize;

        ret = submitSyncLocked(write ? kVirtIOBlkTypeOut : kVirtIOBlkTypeIn,
                               (block + blockDone) * sectorsPerBlock,
                               buffer, offset, length, !write, false);

        if (ret == kIOReturnNoResources && chunkBlocks > 1) {
            chunkBlocks /= 2;   // too fragmented; try a smaller piece
            continue;
        }
        if (ret != kIOReturnSuccess)
            break;

        blockDone += chunkBlocks;
    }

    IOLockUnlock(fLock);
    return ret;
}

IOReturn
IOVirtIOBlock::flush()
{
    IOLockLock(fLock);
    if (fStopping) {
        IOLockUnlock(fLock);
        return kIOReturnNoDevice;
    }

    // Hold new submissions behind this barrier and serialize concurrent
    // F_FULLFSYNC callers so each barrier drains in-flight I/Os and completes
    // VIRTIO_BLK_T_FLUSH in strict order (VIRTIO 1.1 sec 5.2.6.1).
    fFlushWaiters++;
    fFlushPending = true;
    while (!fStopping && fFlushActive)
        IOLockSleep(fLock, &fFlushActive, THREAD_UNINT);
    if (fStopping) {
        if (fFlushWaiters > 0)
            fFlushWaiters--;
        if (fFlushWaiters == 0) {
            fFlushPending = false;
            IOLockWakeup(fLock, &fSlots, false);
        }
        IOLockUnlock(fLock);
        return kIOReturnNoDevice;
    }
    fFlushActive = true;

    IOReturn ret = kIOReturnSuccess;
    uint64_t deadline, now;
    clock_interval_to_deadline(kIOTimeoutMs, kMillisecondScale, &deadline);

    CompletedAsync batch[kCompleteBatch];
    unsigned flushBackoffUs = 1;
    while (fInFlightCount > 0) {
        if (fUseInterrupts || fPollThreadRunning) {
            uint64_t slice;
            clock_interval_to_deadline(50, kMillisecondScale, &slice);
            if (slice > deadline)
                slice = deadline;
            IOLockSleepDeadline(fLock, &fInFlightCount, slice, THREAD_UNINT);
        } else if (flushBackoffUs <= 64) {
            unsigned delayUs = flushBackoffUs;
            flushBackoffUs <<= 1;
            IOLockUnlock(fLock);
            IODelay(delayUs);
            IOLockLock(fLock);
        } else {
            IOLockUnlock(fLock);
            IOSleep(1);
            IOLockLock(fLock);
        }
        if (fInFlightCount > 0 && fTransport.hasCompleted(&fQueue)) {
            unsigned doneCount = 0;
            drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
            if (doneCount > 0) {
                IOLockUnlock(fLock);
                finishAsyncList(batch, doneCount);
                IOLockLock(fLock);
            }
        }
        if (fInFlightCount == 0)
            break;
        clock_get_uptime(&now);
        if (now >= deadline) {
            IOLog("IOVirtIOBlock: flush timed out waiting for %u in-flight requests\n",
                  fInFlightCount);
            ret = kIOReturnTimeout;
            break;
        }
    }

    if (ret == kIOReturnSuccess && fHasFlush) {
        ret = submitSyncLocked(kVirtIOBlkTypeFlush, 0, NULL, 0, 0, false, true);
    }

    fFlushActive = false;
    IOLockWakeup(fLock, &fFlushActive, true);
    if (fFlushWaiters > 0)
        fFlushWaiters--;
    if (fFlushWaiters == 0) {
        fFlushPending = false;
        IOLockWakeup(fLock, &fSlots, false);
    }
    IOLockUnlock(fLock);
    return ret;
}
