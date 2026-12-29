/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * IOKit host controller for the FreeBSD NVMe port.
 */
#ifndef _IONVME_HOST_H
#define _IONVME_HOST_H

#include <IOKit/IOService.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/storage/IOStorage.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <kern/thread.h>

#include "nvme_os_api.h"

class IONVMEDisk;
class IONVMEController;

struct IONVMERequest {
    IONVMEController       *owner;
    IOMemoryDescriptor     *buffer;
    IOBufferMemoryDescriptor *bounce;
    IOBufferMemoryDescriptor *dsmMem;
    void                   *dsmPayload;
    IOStorageCompletion     completion;
    UInt64                  byteCount;
    bool                    write;
    bool                    readBounce;
    bool                    syncWait;
    bool                    counted;
    bool                    done;
    bool                    abandoned;
    int                     status;
    struct nvme_eden_cb     cb;
};

class IONVMEController : public IOService
{
    OSDeclareDefaultStructors(IONVMEController);

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn asyncReadWrite(void *ns, bool write, UInt64 block, UInt64 nblks,
                            IOMemoryDescriptor *buffer,
                            IOStorageCompletion *completion);
    IOReturn flush(void *ns);
    IOReturn unmap(void *ns, const IOBlockStorageDeviceExtent *extents,
                   UInt32 extentsCount);

    UInt64 blockCount(void) const { return fBlockCount; }
    UInt32 blockSize(void) const { return fBlockSize; }
    UInt32 maxTransferBytes(void) const { return fMaxTransferBytes; }
    bool supportsDSM(void) const { return fSupportsDSM; }
    bool hasVolatileWriteCache(void) const { return fVolatileWriteCache; }
    const char *modelString(void) const { return fModel; }
    const char *serialString(void) const { return fSerial; }
    const char *firmwareString(void) const { return fFirmware; }

    void finishRequest(IONVMERequest *req, int status);

private:
    IOPCIDevice             *fProvider;
    bool                     fProviderOpen;
    IOMemoryMap             *fRegMap;
    IOMemoryDescriptor      *fRegDesc;
    volatile UInt8          *fRegs;
    UInt64                   fRegSize;
    bool                     fStopping;

    IOWorkLoop              *fWorkLoop;
    IOInterruptEventSource  *fInterruptSource;
    bool                     fUseInterrupts;
    int                      fInterruptIndex;
    IOLock                  *fIrqLock;
    void                   (*fDriverHandler)(void *);
    void                    *fDriverArg;

    thread_t                 fPollThread;
    IOLock                  *fThreadLock;
    bool                     fPollExited;

    void                    *fDevice;
    void                    *fNamespace;
    UInt32                   fNamespaceID;
    UInt64                   fBlockCount;
    UInt32                   fBlockSize;
    UInt32                   fMaxTransferBytes;
    bool                     fSupportsDSM;
    bool                     fVolatileWriteCache;
    char                     fModel[41];
    char                     fSerial[21];
    char                     fFirmware[9];
    IOOptionBits             fDmaMask;

    IOLock                  *fPendingLock;
    IOLock                  *fDsmLock;
    UInt32                   fPending;

    IONVMEDisk              *fDisks[16];
    UInt32                   fNumDisks;

    bool mapRegisters(void);
    bool setupInterrupt(void);
    bool createDisks(void);
    bool canMapDirect(IOMemoryDescriptor *buffer, UInt64 length);
    IOReturn submitBounce(IONVMERequest *req, void *ns, bool write,
                          UInt64 block, UInt64 nblks,
                          IOMemoryDescriptor *buffer, UInt64 length);
    UInt32 regRead32(UInt32 offset) const;
    UInt64 regRead64(UInt32 offset) const;

    void interruptAction(IOInterruptEventSource *source, int count);
    static void pollEntry(void *param, wait_result_t wr);
    void pollLoop(void);

    int registerIrq(void (*handler)(void *), void *arg, void **cookie);
    void unregisterIrq(void *cookie);
    static int irqRegisterBridge(void *owner, void (*handler)(void *),
        void *arg, void **cookie);
    static void irqUnregisterBridge(void *owner, void *cookie);
    static void quiesceBridge(void *owner);

    void reapRequest(IONVMERequest *req, int status, bool complete);
    IOReturn waitRequest(IONVMERequest *req, UInt32 timeoutMs);
    IOReturn waitPendingZero(UInt32 timeoutMs);
    IOReturn unmapBatch(void *ns, IOBufferMemoryDescriptor *mem,
                        UInt32 count);
};

#endif
