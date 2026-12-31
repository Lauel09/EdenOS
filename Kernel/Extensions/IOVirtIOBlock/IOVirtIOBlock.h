/*
 * IOVirtIOBlock.h - IOKit bridge to the ported FreeBSD virtio_blk driver.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _EDEN_IOVIRTIO_BLOCK_H
#define _EDEN_IOVIRTIO_BLOCK_H

#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/storage/IOStorage.h>

class IOVirtIOBlock;
class IOVirtIOBlockDisk;
struct eden_block_io;

struct IOVirtIOBlockRequest {
    IOVirtIOBlock *controller;
    IOMemoryDescriptor *buffer;
    IOStorageCompletion completion;
    UInt64 byteCount;
    UInt64 startMs;
    bool async;
    bool done;
    bool timedOut;
    int error;
    struct eden_block_io *io;
    IOVirtIOBlockRequest *next;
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
    IOReturn flush();
    IOReturn discard(UInt64 block, UInt64 nblks);

    UInt64 blockCount() const;
    UInt32 blockSize() const;
    UInt64 mediaSize() const;
    UInt64 maxTransferSize() const;
    UInt32 maxSegments() const;
    bool isReadOnly() const;
    bool hasFlush() const;
    bool hasDiscard() const;
    UInt64 discardMaxBytes() const;

    bool noteRequestDone(IOVirtIOBlockRequest *req, int error);
    void completeSyncRequest(IOVirtIOBlockRequest *req, int error);
    static void requestCompletion(void *ctx, int error, struct eden_block_io *io);
    static IOReturn errorToIOReturn(int error, bool timedOut);
    bool isStopping() const { return fStopping; }

private:
    static void watchdogEntry(void *param, wait_result_t wr);
    void watchdogLoop();
    void registerRequest(IOVirtIOBlockRequest *req);
    int submitSync(int cmd, uint64_t byteOffset, uint64_t byteLen);

    IOPCIDevice        *fPCIDevice;
    void               *fPciDev;
    void               *fChild;
    void               *fDiskPtr;
    IOVirtIOBlockDisk  *fDisk;
    IOLock             *fLock;
    IOVirtIOBlockRequest *fRequests;
    bool                fStopping;
    bool                fResetting;
    bool                fUsePolling;
    uint64_t            fCompletionSeq;
    thread_t            fWatchdogThread;
    volatile bool       fWatchdogRunning;
};

#endif /* _EDEN_IOVIRTIO_BLOCK_H */
