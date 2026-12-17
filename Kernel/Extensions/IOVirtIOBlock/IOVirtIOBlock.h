/*
 * IOVirtIOBlock.h - virtio-blk block storage over IOVirtIOTransport (VIRTIO
 * 1.1, section 5.2).
 *
 * Copyright (c) 2026 The PureDarwin Project
 *
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 */
#ifndef _PD_IOVIRTIO_BLOCK_H
#define _PD_IOVIRTIO_BLOCK_H

#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/storage/IOStorage.h>

#include "IOVirtIOTransport.h"

class IOVirtIOBlockDisk;

// virtio-blk request types (VIRTIO 1.1 section 5.2.6).
enum {
    kVirtIOBlkTypeIn    = 0,    // device -> driver (read)
    kVirtIOBlkTypeOut   = 1,    // driver -> device (write)
    kVirtIOBlkTypeFlush = 4,
};

// Status byte the device writes into the tail of every request chain.
enum {
    kVirtIOBlkStatusOK     = 0,
    kVirtIOBlkStatusIOErr  = 1,
    kVirtIOBlkStatusUnsupp = 2,
};

// Feature bits we understand; anything else the device offers is not acked.
enum {
    kVirtIOBlkFSizeMax  = (1u << 1),
    kVirtIOBlkFSegMax   = (1u << 2),
    kVirtIOBlkFGeometry = (1u << 4),
    kVirtIOBlkFRO       = (1u << 5),
    kVirtIOBlkFBlkSize  = (1u << 6),
    kVirtIOBlkFFlush    = (1u << 9),
};

// Request header, device-readable, at the head of every chain.
struct VirtIOBlkReqHdr {
    uint32_t type;
    uint32_t reserved;
    uint64_t sector;    // ALWAYS in 512-byte units, independent of blk_size
} __attribute__((packed));

// Cacheline-isolated per-slot DMA header + status byte so concurrent
// completions never false-share across CPU/device cachelines.
struct VirtIOBlkSlotDMA {
    VirtIOBlkReqHdr  hdr;
    volatile uint8_t status;
    uint8_t          pad[64 - sizeof(VirtIOBlkReqHdr) - 1];
};

class IOVirtIOBlock : public IOService
{
    OSDeclareDefaultStructors(IOVirtIOBlock);

public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn asyncReadWrite(bool write, UInt64 block, UInt64 nblks,
                            IOMemoryDescriptor *buffer,
                            IOStorageCompletion *completion);
    IOReturn readWrite(bool write, UInt64 block, UInt64 nblks,
                       IOMemoryDescriptor *buffer);
    IOReturn flush();

    UInt64 blockCount()   const { return fBlockCount; }
    UInt32 blockSize()    const { return fBlockSize; }
    UInt32 maxDataDesc()  const { return fMaxDataDesc; }
    UInt32 maxSegBytes()  const { return fMaxSegBytes; }
    bool   isReadOnly()   const { return fReadOnly; }
    bool   hasFlush()     const { return fHasFlush; }

private:
    static const unsigned kMaxDataDesc   = 64;
    static const unsigned kQueueSize     = 256;
    static const unsigned kMaxQueueSize  = 512;
    static const unsigned kMaxSlots      = 64;
    static const unsigned kCompleteBatch = 8;
    static const unsigned kIOTimeoutMs   = 30000;

    struct ReqSlot {
        bool                inUse;
        bool                done;
        bool                async;
        bool                timedOut;
        uint16_t            headDesc;
        uint32_t            reqType;
        uint64_t            sector;
        IOReturn            result;
        IOMemoryDescriptor *buffer;
        IOStorageCompletion completion;
        UInt64              byteCount;
    };

    struct CompletedAsync {
        IOMemoryDescriptor *buffer;
        IOStorageCompletion completion;
        UInt64              byteCount;
        IOReturn            status;
    };

    int      allocSlotLocked(bool forFlush = false);
    unsigned buildDataEntries(IOMemoryDescriptor *buffer, UInt64 offset, UInt64 length,
                              bool deviceWrites, VirtIOChainEntry *entries,
                              unsigned maxData, bool *outTooMany);
    IOReturn submitSyncLocked(uint32_t type, uint64_t sector,
                              IOMemoryDescriptor *buffer, UInt64 offset, UInt64 length,
                              bool deviceWrites, bool isFlush);
    void     drainCompletionsLocked(CompletedAsync *doneList, unsigned maxDone,
                                    unsigned *doneCount);
    void     finishAsyncList(CompletedAsync *doneList, unsigned doneCount);
    void     drainCompletions();
    bool     setupInterrupt();
    void     interruptOccurred(IOInterruptEventSource *source, int count);
    static void pollThreadEntry(void *param, wait_result_t wr);
    void     pollLoop();

    IOPCIDevice        *fPCIDevice;
    IOVirtIOTransport   fTransport;
    VirtQueue           fQueue;
    IOLock             *fLock;

    IOWorkLoop             *fWorkLoop;
    IOInterruptEventSource *fInterruptSource;
    thread_t                fPollThread;
    bool                    fPollThreadRunning;
    bool                    fUseInterrupts;
    bool                    fUseMsix;
    bool                    fStopping;

    IOBufferMemoryDescriptor *fReqBuf;
    VirtIOBlkSlotDMA         *fReqDMA;
    uint64_t                  fReqBufPhys;
    VirtIOChainEntry         *fEntriesPool;
    size_t                    fEntriesPoolBytes;

    ReqSlot             fSlots[kMaxSlots];
    int16_t             fDescToSlot[kMaxQueueSize];
    unsigned            fNumSlots;
    int                 fFlushSlotIdx;
    unsigned            fNextSlotHint;
    uint32_t            fInFlightCount;
    uint32_t            fFlushWaiters;
    bool                fFlushPending;
    bool                fFlushActive;

    IOVirtIOBlockDisk  *fDisk;
    UInt64              fBlockCount;   // in fBlockSize units
    UInt32              fBlockSize;
    UInt32              fMaxDataDesc;
    UInt32              fMaxSegBytes;
    bool                fReadOnly;
    bool                fHasFlush;
};

#endif /* _PD_IOVIRTIO_BLOCK_H */
