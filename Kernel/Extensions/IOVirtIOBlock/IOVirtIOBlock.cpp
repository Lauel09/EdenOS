/*
 * IOVirtIOBlock.cpp - IOKit bridge to the ported FreeBSD virtio_blk driver.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include "IOVirtIOBlock.h"
#include "IOVirtIOBlockDisk.h"
#include "IOVirtIOBlockCompat.h"
#include "IOVirtIOBridge.h"
#include "IOVirtIOFreeBSD.h"

#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include <kern/thread.h>

#define super IOService
OSDefineMetaClassAndStructors(IOVirtIOBlock, IOService);

extern "C" void eden_block_register_driver(void);

static const uint64_t kRequestTimeoutMs = 5000;
static const uint64_t kSyncWaitTimeoutMs = 30000;
// Without an interrupt, a completion is found by polling. The step stays small
// so that a finished request is not left waiting for the next look.
static const unsigned kPollStepMaxUs = 4;
static const unsigned kPollSpinUs = 128;

IOReturn
IOVirtIOBlock::errorToIOReturn(int error, bool timedOut)
{
    if (timedOut)
        return kIOReturnTimeout;
    if (error == 0)
        return kIOReturnSuccess;
    if (error == 45 || error == 95) /* EOPNOTSUPP / ENOTSUP */
        return kIOReturnUnsupported;
    if (error == 6 || error == 19) /* ENXIO */
        return kIOReturnNoDevice;
    if (error == 60) /* ETIMEDOUT */
        return kIOReturnTimeout;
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
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }

    fStopping = false;
    fResetting = false;
    fUsePolling = false;
    fCompletionSeq = 0;
    fDisk = NULL;
    fDiskPtr = NULL;
    fChild = NULL;
    fPciDev = NULL;
    fRequests = NULL;
    fWatchdogThread = NULL;
    fWatchdogRunning = false;
    fLock = IOLockAlloc();
    if (!fLock) {
        IOLog("IOVirtIOBlock: failed to allocate lock\n");
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }

    eden_block_register_driver();
    fPciDev = eden_vio_pci_attach(fPCIDevice);
    if (!fPciDev) {
        IOLog("IOVirtIOBlock: FreeBSD virtio_pci attach failed\n");
        goto fail;
    }
    fChild = eden_vio_child(fPciDev);
    if (!fChild) {
        IOLog("IOVirtIOBlock: no virtio child device\n");
        goto fail;
    }
    fUsePolling = eden_vio_irq_polling(fChild) != 0;
    fDiskPtr = eden_block_get_disk(fChild);
    if (!fDiskPtr) {
        IOLog("IOVirtIOBlock: FreeBSD virtio_blk did not create a disk\n");
        goto fail;
    }

    {
        UInt64 media = mediaSize();
        UInt32 sector = blockSize();
        UInt64 blocks = sector ? media / sector : 0;
        UInt32 flags = eden_block_disk_flags(fDiskPtr);
        UInt32 qsize = (UInt32)eden_block_queue_size(fChild);
        UInt32 slots = (UInt32)eden_block_slot_count(fChild);
        IOLog("IOVirtIOBlock: %llu blocks of %u bytes (%llu MB)%s%s%s, queue=%u slots=%u maxSegs=%u\n",
              (unsigned long long)blocks, (unsigned)sector,
              (unsigned long long)(media >> 20),
              (flags & 0x0004) ? ", read-only" : "",
              (flags & 0x0008) ? ", flush" : "",
              fUsePolling ? ", async-polled" : ", interrupt driven",
              (unsigned)qsize, (unsigned)slots,
              (unsigned)maxSegments());
    }

    fDisk = new IOVirtIOBlockDisk;
    if (!fDisk || !fDisk->initWithController(this)) {
        IOLog("IOVirtIOBlock: failed to create disk nub\n");
        if (fDisk) { fDisk->release(); fDisk = NULL; }
        goto fail;
    }
    if (!fDisk->attach(this) || !fDisk->start(this)) {
        IOLog("IOVirtIOBlock: failed to attach/start disk nub\n");
        fDisk->release();
        fDisk = NULL;
        goto fail;
    }
    fDisk->registerService();

    fWatchdogRunning = true;
    if (kernel_thread_start(watchdogEntry, this, &fWatchdogThread) != KERN_SUCCESS) {
        fWatchdogRunning = false;
        fWatchdogThread = NULL;
        IOLog("IOVirtIOBlock: failed to start timeout watchdog thread\n");
    }

    registerService();
    return true;

fail:
    if (fPciDev) {
        eden_vio_pci_detach(fPciDev);
        fPciDev = NULL;
        fChild = NULL;
        fDiskPtr = NULL;
    }
    if (fPCIDevice) {
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
    }
    if (fLock) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    return false;
}

void
IOVirtIOBlock::stop(IOService *provider)
{
    IOLockLock(fLock);
    fStopping = true;
    IOLockWakeup(fLock, &fRequests, false);
    IOLockUnlock(fLock);

    if (fWatchdogThread) {
        IOLockLock(fLock);
        while (fWatchdogRunning)
            IOLockSleep(fLock, &fRequests, THREAD_UNINT);
        IOLockUnlock(fLock);
        thread_deallocate(fWatchdogThread);
        fWatchdogThread = NULL;
    }

    if (fPciDev) {
        eden_vio_pci_detach(fPciDev);
        fPciDev = NULL;
        fChild = NULL;
        fDiskPtr = NULL;
    }
    if (fDisk) {
        fDisk->terminate();
        fDisk->release();
        fDisk = NULL;
    }
    if (fPCIDevice) {
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
    }
    if (fLock) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    super::stop(provider);
}

void
IOVirtIOBlock::free()
{
    super::free();
}

void
IOVirtIOBlock::registerRequest(IOVirtIOBlockRequest *req)
{
    IOLockLock(fLock);
    req->controller = this;
    req->startMs = eden_io_now_ms();
    req->next = fRequests;
    fRequests = req;
    IOLockWakeup(fLock, &fRequests, false);
    IOLockUnlock(fLock);
}

bool
IOVirtIOBlock::noteRequestDone(IOVirtIOBlockRequest *req, int error)
{
    IOLockLock(fLock);
    IOVirtIOBlockRequest **pp = &fRequests;
    while (*pp && *pp != req)
        pp = &(*pp)->next;
    if (*pp == req) {
        *pp = req->next;
        fCompletionSeq++;
    }
    req->error = error;
    bool timedOut = req->timedOut;
    IOLockUnlock(fLock);
    return timedOut;
}

void
IOVirtIOBlock::completeSyncRequest(IOVirtIOBlockRequest *req, int error)
{
    IOLockLock(fLock);
    req->error = error;
    req->done = true;
    IOLockWakeup(fLock, req, false);
    IOLockUnlock(fLock);
}

void
IOVirtIOBlock::requestCompletion(void *ctx, int error,
    struct eden_block_io *io)
{
    IOVirtIOBlockRequest *req = (IOVirtIOBlockRequest *)ctx;
    if (!req)
        return;
    IOVirtIOBlock *controller = req->controller;
    bool timedOut = controller ? controller->noteRequestDone(req, error) :
        req->timedOut;
    if (req->async) {
        IOReturn st = errorToIOReturn(error, timedOut);
        if (req->buffer)
            req->buffer->complete();
        IOStorage::complete(&req->completion, st,
            error == 0 ? req->byteCount : 0);
        if (io)
            eden_block_io_free(io);
        delete req;
    } else if (controller) {
        controller->completeSyncRequest(req, error);
    }
}

IOReturn
IOVirtIOBlock::asyncReadWrite(bool write, UInt64 block, UInt64 nblks,
    IOMemoryDescriptor *buffer, IOStorageCompletion *completion)
{
    if (fStopping || !fDiskPtr || !buffer || nblks == 0)
        return kIOReturnNoDevice;
    UInt32 bs = blockSize();
    UInt64 total = blockCount();
    if (bs == 0 || block > total || nblks > total - block)
        return kIOReturnBadArgument;
    if (write && isReadOnly())
        return kIOReturnNotWritable;

    IOVirtIOBlockRequest *req = new IOVirtIOBlockRequest;
    if (!req)
        return kIOReturnNoMemory;
    req->controller = this;
    req->buffer = buffer;
    req->completion = *completion;
    req->byteCount = nblks * bs;
    req->async = true;
    req->done = false;
    req->timedOut = false;
    req->error = 0;
    req->io = NULL;
    req->next = NULL;
    registerRequest(req);

    struct eden_block_io *io = eden_block_io_alloc();
    if (!io) {
        noteRequestDone(req, 12);
        delete req;
        return kIOReturnNoMemory;
    }
    req->io = io;
    eden_block_io_submit(io, fDiskPtr,
        write ? EDEN_BLOCK_WRITE : EDEN_BLOCK_READ,
        block * bs, nblks * bs, buffer, requestCompletion, req);
    return kIOReturnSuccess;
}

int
IOVirtIOBlock::submitSync(int cmd, uint64_t byteOffset, uint64_t byteLen)
{
    if (fStopping || !fDiskPtr)
        return 6;
    IOVirtIOBlockRequest *req = new IOVirtIOBlockRequest;
    if (!req)
        return 12;
    req->controller = this;
    req->buffer = NULL;
    req->byteCount = byteLen;
    req->async = false;
    req->done = false;
    req->timedOut = false;
    req->error = 0;
    req->io = NULL;
    req->next = NULL;
    registerRequest(req);

    struct eden_block_io *io = eden_block_io_alloc();
    if (!io) {
        noteRequestDone(req, 12);
        delete req;
        return 12;
    }
    req->io = io;
    eden_block_io_submit(io, fDiskPtr, cmd, byteOffset, byteLen, NULL,
        requestCompletion, req);

    IOLockLock(fLock);
    uint64_t deadline;
    clock_interval_to_deadline((uint32_t)kSyncWaitTimeoutMs,
        kMillisecondScale, &deadline);
    while (!req->done && !fStopping) {
        if (IOLockSleepDeadline(fLock, req, deadline, THREAD_UNINT) ==
            THREAD_TIMED_OUT)
            break;
    }
    bool done = req->done;
    int error = done ? req->error : 60;
    IOLockUnlock(fLock);
    if (!done)
        return error;
    eden_block_io_free(io);
    delete req;
    return error;
}

IOReturn
IOVirtIOBlock::flush()
{
    int error = submitSync(EDEN_BLOCK_FLUSH, 0, 0);
    return errorToIOReturn(error, false);
}

IOReturn
IOVirtIOBlock::discard(UInt64 block, UInt64 nblks)
{
    if (!hasDiscard())
        return kIOReturnUnsupported;
    UInt32 bs = blockSize();
    if (bs == 0 || nblks == 0)
        return kIOReturnBadArgument;
    int error = submitSync(EDEN_BLOCK_DELETE, block * bs, nblks * bs);
    return errorToIOReturn(error, false);
}

void
IOVirtIOBlock::watchdogEntry(void *param, wait_result_t)
{
    IOVirtIOBlock *self = (IOVirtIOBlock *)param;
    self->watchdogLoop();
    thread_terminate(current_thread());
}

void
IOVirtIOBlock::watchdogLoop()
{
    unsigned pollDelayUs = 1;
    unsigned pollSpunUs = 0;

    for (;;) {
        IOLockLock(fLock);
        if (fStopping) {
            fWatchdogRunning = false;
            IOLockWakeup(fLock, &fRequests, false);
            IOLockUnlock(fLock);
            return;
        }
        if (fRequests == NULL && !fResetting) {
            pollDelayUs = 1;
            pollSpunUs = 0;
            IOLockSleep(fLock, &fRequests, THREAD_UNINT);
            IOLockUnlock(fLock);
            continue;
        }

        uint64_t now = eden_io_now_ms();
        bool trigger = false;
        for (IOVirtIOBlockRequest *req = fRequests; req; req = req->next) {
            if (!req->timedOut && now - req->startMs >= kRequestTimeoutMs) {
                req->timedOut = true;
                trigger = true;
            }
        }
        if (trigger && !fResetting) {
            fResetting = true;
            IOLockUnlock(fLock);
            IOLog("IOVirtIOBlock: request timed out, resetting device\n");
            int err = eden_block_reset_device(fChild);
            if (err != 0)
                IOLog("IOVirtIOBlock: device reset failed: %d\n", err);
            IOLockLock(fLock);
            fResetting = false;
            fCompletionSeq++;
            IOLockWakeup(fLock, &fRequests, false);
            IOLockUnlock(fLock);
            continue;
        }

        if (fUsePolling) {
            uint64_t seqBefore = fCompletionSeq;
            IOLockUnlock(fLock);
            eden_block_poll(fChild);
            IOLockLock(fLock);
            if (fCompletionSeq != seqBefore || fRequests == NULL) {
                pollDelayUs = 1;
                pollSpunUs = 0;
                IOLockUnlock(fLock);
                continue;
            }
            if (pollSpunUs < kPollSpinUs) {
                unsigned delayUs = pollDelayUs;
                pollSpunUs += delayUs;
                if (pollDelayUs < kPollStepMaxUs)
                    pollDelayUs <<= 1;
                IOLockUnlock(fLock);
                IODelay(delayUs);
                continue;
            }
            pollDelayUs = 1;
            pollSpunUs = 0;
        }

        uint64_t deadline;
        clock_interval_to_deadline(fUsePolling ? 1 : 50,
            kMillisecondScale, &deadline);
        IOLockSleepDeadline(fLock, &fRequests, deadline, THREAD_UNINT);
        IOLockUnlock(fLock);
    }
}

UInt64
IOVirtIOBlock::mediaSize() const
{
    return fDiskPtr ? eden_block_disk_media_size(fDiskPtr) : 0;
}

UInt32
IOVirtIOBlock::blockSize() const
{
    return fDiskPtr ? eden_block_disk_sector_size(fDiskPtr) : 0;
}

UInt64
IOVirtIOBlock::blockCount() const
{
    UInt32 bs = blockSize();
    return bs ? mediaSize() / bs : 0;
}

UInt64
IOVirtIOBlock::maxTransferSize() const
{
    return fDiskPtr ? eden_block_disk_max_size(fDiskPtr) : 0;
}

UInt32
IOVirtIOBlock::maxSegments() const
{
    return fDiskPtr ? eden_block_disk_max_segs(fDiskPtr) : 0;
}

bool
IOVirtIOBlock::isReadOnly() const
{
    return fDiskPtr && (eden_block_disk_flags(fDiskPtr) & 0x0004) != 0;
}

bool
IOVirtIOBlock::hasFlush() const
{
    return fDiskPtr && (eden_block_disk_flags(fDiskPtr) & 0x0008) != 0;
}

bool
IOVirtIOBlock::hasDiscard() const
{
    return fDiskPtr && (eden_block_disk_flags(fDiskPtr) & 0x0010) != 0;
}

UInt64
IOVirtIOBlock::discardMaxBytes() const
{
    return fDiskPtr ? eden_block_disk_delmax_size(fDiskPtr) : 0;
}
