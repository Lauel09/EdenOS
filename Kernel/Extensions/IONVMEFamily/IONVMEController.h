// Copyright (c) 2026 The PureDarwin Project, SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
#ifndef _PD_IONVME_CONTROLLER_H
#define _PD_IONVME_CONTROLLER_H

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <IOKit/storage/IOStorage.h>
#include <kern/thread.h>

#define kNVMEAssignedAddrKey "assigned-addresses"

class IONVMEDisk;

class IONVMEController : public IOService
{
    OSDeclareDefaultStructors(IONVMEController);
    friend class IONVMEDisk;

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn asyncReadWrite(bool write, UInt64 block, UInt64 nblks,
                            IOMemoryDescriptor *buffer,
                            IOStorageCompletion *completion);
    IOReturn flush(void);
    IOReturn unmap(const IOBlockStorageDeviceExtent *extents, UInt32 extentsCount);

    UInt64 blockCount(void) const { return fBlockCount; }
    UInt32 blockSize(void) const { return fBlockSize; }
    UInt32 maxTransferBytes(void) const { return fMaxTransferBytes; }
    bool supportsDSM(void) const { return fSupportsDSM; }
    bool hasVolatileWriteCache(void) const { return fVolatileWriteCache; }
    const char *modelString(void) const { return fModel; }
    const char *serialString(void) const { return fSerial; }
    const char *firmwareString(void) const { return fFirmware; }

private:
    static const UInt32 kAdminQueueDepth   = 16;
    static const UInt32 kMaxIOQueueDepth   = 64;
    static const UInt32 kMaxIOSlots        = kMaxIOQueueDepth - 1;
    static const UInt32 kPageSize          = 4096;
    static const UInt32 kPRPsPerPage       = kPageSize / sizeof(UInt64);
    static const UInt32 kMaxTransferCap    = 512 * 1024;
    static const UInt32 kBounceBytes       = 64 * 1024;
    static const UInt32 kMaxDSMRanges      = 256;
    static const UInt32 kCompleteBatch     = 16;

    struct NVMeCommand {
        UInt8  opc;
        UInt8  fuse;
        UInt16 cid;
        UInt32 nsid;
        UInt64 rsvd2;
        UInt64 mptr;
        UInt64 prp1;
        UInt64 prp2;
        UInt32 cdw10;
        UInt32 cdw11;
        UInt32 cdw12;
        UInt32 cdw13;
        UInt32 cdw14;
        UInt32 cdw15;
    } __attribute__((packed));

    struct NVMeCompletion {
        UInt32 result;
        UInt32 rsvd;
        UInt16 sqHead;
        UInt16 sqId;
        UInt16 cid;
        UInt16 status;
    } __attribute__((packed));

    struct NVMeDSMRange {
        UInt32 contextAttr;
        UInt32 nlb;
        UInt64 slba;
    } __attribute__((packed));

    struct IOSlot {
        bool                      inUse;
        bool                      async;
        bool                      done;
        IOReturn                  status;
        UInt64                    byteCount;
        IOMemoryDescriptor       *buffer;
        IOStorageCompletion       completion;
        IOBufferMemoryDescriptor *prpMem;
        UInt64                   *prpVirt;
        IOPhysicalAddress         prpPhys;
    };

    struct CompletedAsync {
        IOMemoryDescriptor *buffer;
        IOStorageCompletion completion;
        IOReturn            status;
        UInt64              byteCount;
    };

    IOPCIDevice             *fProvider;
    bool                     fProviderOpen;
    IOMemoryMap             *fRegMap;
    IOMemoryDescriptor      *fRegDesc;
    volatile UInt8          *fRegs;
    UInt32                   fDoorbellStride;
    UInt32                   fTimeoutMs;

    IOWorkLoop              *fWorkLoop;
    IOInterruptEventSource  *fInterruptSource;
    bool                     fUseInterrupts;
    bool                     fUseMSI;
    int                      fInterruptIndex;
    thread_t                 fPollThread;
    bool                     fPollThreadRunning;
    bool                     fStopping;

    IOLock                  *fAdminLock;
    IOLock                  *fIOLock;
    IOLock                  *fBounceLock;
    IOLock                  *fDSMLock;
    IONVMEDisk              *fDisk;

    IOBufferMemoryDescriptor *fAdminSQMem;
    IOBufferMemoryDescriptor *fAdminCQMem;
    IOBufferMemoryDescriptor *fIOSQMem;
    IOBufferMemoryDescriptor *fIOCQMem;
    IOBufferMemoryDescriptor *fAdminDMAMem;
    IOBufferMemoryDescriptor *fBounceMem;
    IOBufferMemoryDescriptor *fDSMMem;

    volatile NVMeCommand    *fAdminSQ;
    volatile NVMeCompletion *fAdminCQ;
    volatile NVMeCommand    *fIOSQ;
    volatile NVMeCompletion *fIOCQ;
    void                    *fAdminDMABuf;
    IOPhysicalAddress        fAdminDMAPhys;
    void                    *fBounceBuf;
    IOPhysicalAddress        fBouncePhys;
    NVMeDSMRange            *fDSMBuf;
    IOPhysicalAddress        fDSMPhys;

    IOSlot                   fSlots[kMaxIOSlots];
    UInt32                   fNumSlots;
    UInt32                   fNextSlotHint;
    UInt32                   fInFlightCount;
    UInt32                   fBarrierWaiters;

    UInt16                   fAdminNextCID;
    UInt16                   fAdminSQTail;
    UInt16                   fAdminCQHead;
    UInt16                   fIOSQTail;
    UInt16                   fIOCQHead;
    bool                     fAdminCQPhase;
    bool                     fIOCQPhase;

    UInt32                   fAdminQueueDepth;
    UInt32                   fIOQueueDepth;
    UInt32                   fNamespaceID;
    UInt64                   fBlockCount;
    UInt32                   fBlockSize;
    UInt32                   fMaxTransferBytes;
    UInt32                   fPageSizeMin;
    bool                     fSupportsDSM;
    bool                     fVolatileWriteCache;
    char                     fModel[41];
    char                     fSerial[21];
    char                     fFirmware[9];

    bool mapRegisters(void);
    bool allocQueues(void);
    void freeQueues(void);
    bool resetController(void);
    bool enableController(void);
    bool identifyController(void);
    bool identifyNamespace(UInt32 nsid);
    bool setNumberOfQueues(UInt16 sqCount, UInt16 cqCount);
    bool setupInterrupt(void);
    bool createIOQueues(void);
    void shutdownController(void);

    void interruptOccurred(IOInterruptEventSource *source, int count);
    static void pollThreadEntry(void *param, wait_result_t wr);
    void pollLoop(void);

    bool hasIOCompletionLocked(void) const;
    void drainCompletionsLocked(CompletedAsync *batch, UInt32 maxBatch, UInt32 *outCount);
    void drainCompletions(void);
    static void finishAsyncList(CompletedAsync *batch, UInt32 count);

    int  allocSlotLocked(void);
    bool buildPRP(IOMemoryDescriptor *buffer, UInt64 bufferOffset, UInt64 length,
                  IOSlot *slot, UInt64 *outPRP1, UInt64 *outPRP2);
    void buildContiguousPRP(IOPhysicalAddress phys, UInt64 length,
                            IOSlot *slot, UInt64 *outPRP1, UInt64 *outPRP2);

    IOReturn submitAdmin(NVMeCommand *cmd, UInt32 timeoutMs, UInt32 *resultOut = NULL);
    IOReturn submitIOSync(NVMeCommand *cmd, UInt32 timeoutMs);
    IOReturn readWriteBounce(bool write, UInt64 block, UInt64 nblks,
                             IOMemoryDescriptor *buffer);

    UInt32 regRead32(UInt32 offset) const;
    UInt64 regRead64(UInt32 offset) const;
    void   regWrite32(UInt32 offset, UInt32 value) const;
    void   regWrite64(UInt32 offset, UInt64 value) const;
    void   ringAdminSQDoorbell(void);
    void   ringAdminCQDoorbell(void);
    void   ringIOSQDoorbell(void);
    void   ringIOCQDoorbell(void);

    static void trimCopy(char *dst, size_t dstLen, const UInt8 *src, size_t srcLen);
};

#endif
