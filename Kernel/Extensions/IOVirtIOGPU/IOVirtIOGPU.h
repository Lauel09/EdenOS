/*
 * IOVirtIOGPU.h - VirtIO-GPU 1.1/1.2 PCI framebuffer & 3D blob accelerator driver
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/graphics/IOFramebuffer.h>
#include <IOKit/graphics/IOAccelerator.h>

#include "IOVirtIOTransport.h"
#include "VirtIOGPUProtocol.h"
#include "EdenGPUBuffer.h"
#include "EdenSyncObj.h"

class IOVirtIOGPUAccelerator;

struct VirtIOGPUMode {
    uint32_t width;
    uint32_t height;
};

struct VirtIOGPUResourceEntry {
    bool                      inUse;
    uint32_t                  resId;
    uint32_t                  blobMem;
    uint32_t                  blobFlags;
    uint64_t                  blobId;
    uint64_t                  size;
    uint64_t                  shmOffset;
    bool                      mapped;
    uint32_t                  attachedCtxId;
    uint32_t                  refCount;
    EdenGPUBuffer            *gpuBuf;
    IOBufferMemoryDescriptor *backingMem;
    void                     *ownerClient;
};

struct VirtIOGPUSyncEntry {
    bool         inUse;
    uint32_t     syncId;
    uint32_t     refCount;
    EdenSyncObj *obj;
    void        *ownerClient;
};

struct VirtIOGPUCtxEntry {
    bool     inUse;
    uint32_t ctxId;
    void    *ownerClient;
};

class IOVirtIOGPU : public IOFramebuffer {
    OSDeclareDefaultStructors(IOVirtIOGPU);

public:
    virtual IOService *probe(IOService *provider, SInt32 *score) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type, OSDictionary *properties,
                                   IOUserClient **handler) APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type, IOUserClient **handler) APPLE_KEXT_OVERRIDE;

    // IOFramebuffer overrides
    virtual IOReturn enableController() APPLE_KEXT_OVERRIDE;
    virtual const char *getPixelFormats() APPLE_KEXT_OVERRIDE;
    virtual IOReturn getCurrentDisplayMode(IODisplayModeID *displayMode,
                                           IOIndex *depth) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setDisplayMode(IODisplayModeID displayMode,
                                    IOIndex depth) APPLE_KEXT_OVERRIDE;
    virtual IODeviceMemory *getApertureRange(IOPixelAperture aperture) APPLE_KEXT_OVERRIDE;
    virtual IOReturn getInformationForDisplayMode(
        IODisplayModeID displayMode,
        IODisplayModeInformation *info) APPLE_KEXT_OVERRIDE;
    virtual UInt64 getPixelFormatsForDisplayMode(
        IODisplayModeID displayMode,
        IOIndex depth) APPLE_KEXT_OVERRIDE;
    virtual IOReturn getPixelInformation(
        IODisplayModeID displayMode, IOIndex depth,
        IOPixelAperture aperture, IOPixelInformation *info) APPLE_KEXT_OVERRIDE;
    virtual IOReturn getDisplayModes(IODisplayModeID *allDisplayModes) APPLE_KEXT_OVERRIDE;
    virtual IOItemCount getDisplayModeCount() APPLE_KEXT_OVERRIDE;
    virtual bool isConsoleDevice() APPLE_KEXT_OVERRIDE;

    // User-client & accelerator API (selectors 0..9 + P8-GPU-1 extensions 10..21)
    IOReturn switchResolution(uint32_t width, uint32_t height);
    IOReturn flushRect(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
    IOReturn updateHardwareCursor(uint32_t x, uint32_t y,
                                  uint32_t hotX, uint32_t hotY, bool visible);
    IOReturn moveHardwareCursor(uint32_t x, uint32_t y);
    IOReturn setHardwareCursorImage(const void *pixels, uint32_t size,
                                    uint32_t width, uint32_t height);
    IOReturn setHardwareCursorImageDescriptor(IOMemoryDescriptor *desc,
                                              uint32_t width, uint32_t height);
    IOReturn getCapsetInfo(uint32_t capsetIndex, uint32_t *outId,
                           uint32_t *outMaxVersion, uint32_t *outMaxSize);
    IOReturn getCapset(uint32_t capsetId, uint32_t capsetVersion,
                       void *outBuf, uint32_t *inOutSize);
    IOReturn ctxCreate3D(void *ownerClient, uint32_t ctxId,
                         uint32_t contextInit, uint32_t *outCtxId);
    IOReturn ctxDestroy3D(void *ownerClient, uint32_t ctxId);
    IOReturn submit3D(uint32_t ctxId, const void *cmdData, uint32_t cmdSize,
                      uint64_t *outFenceId = NULL);
    IOReturn submit3DDescriptor(uint32_t ctxId, IOMemoryDescriptor *cmdDesc,
                                uint64_t *outFenceId = NULL);
    IOReturn createBlob(void *ownerClient, uint32_t blobMem, uint32_t blobFlags,
                        uint64_t blobId, uint64_t size,
                        uint32_t *outResId, uint64_t *outAlignedSize);
    IOReturn destroyResource(void *ownerClient, uint32_t resId);
    IOReturn mapBlob(uint32_t resId, uint64_t *inOutShmOffset, uint32_t *outMapInfo);
    IOReturn unmapBlob(uint32_t resId);
    IOReturn attachResource(uint32_t ctxId, uint32_t resId);
    IOReturn detachResource(uint32_t ctxId, uint32_t resId);
    IOReturn waitFence(uint64_t fenceId, uint32_t timeoutMs, uint64_t *outCompleted);
    IOReturn setScanoutBlob(uint32_t scanoutId, uint32_t resId,
                            uint32_t width, uint32_t height,
                            uint32_t format, uint32_t stride);
    IOReturn setRefreshSuppressed(void *ownerClient, bool suppress, bool *outPrev);
    IOReturn copyResourceMemory(uint32_t resId, IOMemoryDescriptor **outMemory);
    IOReturn importResource(uint32_t resId, uint64_t *outSize);
    IOReturn syncCreate(void *ownerClient, uint64_t initialValue, uint32_t *outSyncId);
    IOReturn syncImport(uint32_t syncId, uint64_t *outCompleted);
    IOReturn syncDestroy(uint32_t syncId);
    IOReturn syncSignal(uint32_t syncId, uint64_t value);
    IOReturn syncWait(uint32_t syncId, uint64_t targetValue, uint32_t timeoutMs,
                      uint64_t *outCompleted);
    IOReturn syncRead(uint32_t syncId, uint64_t *outCompleted);
    void     cleanupClient(void *ownerClient);

    uint32_t currentWidth() const { return fWidth; }
    uint32_t currentHeight() const { return fHeight; }
    uint32_t currentPitch() const { return fPitch; }
    uint32_t currentFormat() const { return VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM; }
    bool     hasVirgl3D() const { return fHasVirgl; }
    bool     hasEdid() const { return fHasEdid; }
    bool     hasResourceBlob() const { return fHasResourceBlob; }
    bool     hasContextInit() const { return fHasContextInit; }
    bool     hasShm() const { return fHasShm; }
    bool     hasInterrupts() const { return fUseInterrupts; }
    uint32_t offeredFeatures() const { return fOfferedFeatures; }
    uint32_t negotiatedFeatures() const { return fNegotiatedFeatures; }
    uint64_t shmPhys() const { return fShmPhys; }
    uint64_t shmSize() const { return fShmSize; }
    uint32_t edidLength() const { return fEdidLen; }
    uint32_t numCapsets() const { return fNumCapsets; }
    uint32_t numScanouts() const { return fNumScanouts; }
    uint32_t modeCount() const { return fModeCount; }
    uint64_t backingSize() const { return fBackingSize; }
    uint64_t completedFenceId() const;
    uint32_t activeResourceCount() const;

private:
    static const uint32_t kMaxModes            = 12;
    static const uint32_t kDefaultAllocWidth   = 2560;
    static const uint32_t kDefaultAllocHeight  = 1600;
    static const uint32_t kMaxRetiredBackings  = 8;
    static const uint32_t kMaxWidth            = 3840;
    static const uint32_t kMaxHeight           = 2160;
    static const uint32_t kCursorDim           = 64;
    static const uint32_t kFlushPeriodMs       = 50;
    static const uint32_t kMaxTrackedResources = 512;
    static const uint32_t kMaxTrackedContexts  = 64;
    static const uint32_t kMaxTrackedSyncs     = 256;
    static const uint64_t kMaxBlobSize         = 256ULL * 1024ULL * 1024ULL;
    static const uint32_t kTimeoutRecoveryThreshold = 2;
    static const uint32_t kMaxRecoveryAttempts      = 4;

    IOPCIDevice              *fPCIDevice;
    IOVirtIOTransport         fTransport;
    VirtQueue                 fControlQ;
    VirtQueue                 fCursorQ;
    bool                      fControlQReady;
    bool                      fCursorQReady;

    IOLock                   *fCmdLock;
    IOLock                   *fCursorLock;
    IOLock                   *fFenceLock;
    IOBufferMemoryDescriptor *fCmdMem;
    void                     *fCmdBuf;
    uint64_t                  fCmdPhys;

    IOBufferMemoryDescriptor *fCursorCmdMem;
    void                     *fCursorCmdBuf;
    uint64_t                  fCursorCmdPhys;

    IOBufferMemoryDescriptor *fBackingMem;
    void                     *fBackingPtr;
    uint64_t                  fBackingPhys;
    uint64_t                  fBackingSize;
    bool                      fBackingContiguous;
    IOBufferMemoryDescriptor *fRetiredBackings[kMaxRetiredBackings];
    uint32_t                  fRetiredBackingCount;

    IOBufferMemoryDescriptor *fCursorPixelsMem;
    void                     *fCursorPixelsPtr;
    uint64_t                  fCursorPixelsPhys;
    uint32_t                  fCursorResId;

    uint32_t                  fScanoutResId;
    uint32_t                  fNextResourceId;
    uint32_t                  fWidth;
    uint32_t                  fHeight;
    uint32_t                  fPitch;
    uint32_t                  fCurrentModeId;

    VirtIOGPUMode             fModes[kMaxModes];
    uint32_t                  fModeCount;

    uint32_t                  fOfferedFeatures;
    uint32_t                  fNegotiatedFeatures;
    bool                      fHasVirgl;
    bool                      fHasContextInit;
    bool                      fHasEdid;
    bool                      fHasResourceUuid;
    bool                      fHasResourceBlob;
    bool                      fHasShm;
    uint64_t                  fShmPhys;
    uint64_t                  fShmSize;

    uint32_t                  fNextCtxId;
    uint32_t                  fNumScanouts;
    uint32_t                  fNumCapsets;
    uint32_t                  fEdidLen;
    uint8_t                   fEdidData[1024];

    // Interrupt & fence tracking state
    IOWorkLoop               *fIntWorkLoop;
    IOInterruptEventSource   *fIntSource;
    bool                      fUseInterrupts;
    bool                      fUseMsix;
    volatile bool             fControlQDone;
    volatile bool             fCursorQDone;
    uint64_t                  fNextFenceId;
    uint64_t                  fCompletedFenceId;
    uint64_t                  fResetEpoch;

    // Timeout recovery state (protected by fCmdLock except fCursorTimeouts under fCursorLock)
    bool                      fRecovering;
    bool                      fDeviceFaulted;
    uint32_t                  fConsecutiveTimeouts;
    uint32_t                  fCursorTimeouts;
    uint32_t                  fTimeoutCount;
    uint32_t                  fRecoveryCount;
    uint32_t                  fRecoveryFailures;

    // Resource & 3D context tracking tables (protected by fCmdLock)
    VirtIOGPUResourceEntry   *fResources;
    VirtIOGPUCtxEntry        *fContexts;
    uint32_t                  fActiveResources;

    // Shared timeline sync objects (protected by fSyncLock)
    IOLock                   *fSyncLock;
    VirtIOGPUSyncEntry       *fSyncs;
    uint32_t                  fNextSyncId;

    IOWorkLoop               *fRefreshLoop;
    IOTimerEventSource       *fRefreshTimer;
    uint64_t                  fLastFrameHash;
    bool                      fRefreshSuppressed;
    bool                      fRefreshForceFlush;
    void                     *fRefreshOwner;    // client that suppressed it
    bool                      fStopping;

    IOVirtIOGPUAccelerator   *fAccelerator;

    // Interrupt setup & handler
    bool setupInterrupt();
    void teardownInterrupt();
    static void interruptHandler(OSObject *owner, IOInterruptEventSource *src, int count);
    void handleInterrupt();

    // VirtIO-GPU command helpers (caller holds fCmdLock unless noted)
    bool waitControlQCompletionLocked(uint32_t timeoutMs);
    bool waitCursorQCompletionLocked(uint32_t timeoutMs);
    bool submitControlChainLocked(const VirtIOChainEntry *chain, unsigned count,
                                  uint64_t fenceId, uint32_t timeoutMs);
    bool recoverFromTimeoutLocked(const char *reason);
    bool rebindCursorResourceLocked();
    bool sendControlCmdLocked(const void *req, uint32_t reqLen,
                              void *resp, uint32_t respLen,
                              uint64_t *outFenceId = NULL);
    bool sendCursorCmdLocked(const struct virtio_gpu_update_cursor *cmd); // caller holds fCursorLock
    bool cmdTransferAndFlush2DLocked(uint32_t resId, uint32_t x, uint32_t y,
                                     uint32_t w, uint32_t h, uint64_t offset);

    bool cmdGetDisplayInfoLocked(uint32_t *outWidth, uint32_t *outHeight);
    bool cmdGetEdidLocked(uint32_t scanout);
    bool cmdResourceCreate2DLocked(uint32_t resId, uint32_t fmt, uint32_t w, uint32_t h);
    bool cmdResourceUnrefLocked(uint32_t resId);
    bool cmdResourceAttachBackingLocked(uint32_t resId, uint64_t physAddr, uint32_t len);
    bool cmdResourceAttachBackingMemLocked(uint32_t resId, IOMemoryDescriptor *mem, uint64_t len);
    bool cmdResourceDetachBackingLocked(uint32_t resId);
    bool cmdSetScanoutLocked(uint32_t scanoutId, uint32_t resId, uint32_t w, uint32_t h);
    bool cmdTransferToHost2DLocked(uint32_t resId, uint32_t x, uint32_t y,
                                   uint32_t w, uint32_t h, uint64_t offset);
    bool cmdResourceFlushLocked(uint32_t resId, uint32_t x, uint32_t y,
                                uint32_t w, uint32_t h);

    bool allocateBackingBuffer(uint64_t sizeBytes,
                               IOBufferMemoryDescriptor **outMem,
                               void **outPtr, uint64_t *outPhys,
                               bool *outContiguous);
    bool setupScanoutLocked(uint32_t w, uint32_t h);
    bool setupCursorResourceLocked();
    void publishConsoleGeometry(uint32_t w, uint32_t h);
    void populateModeTable(uint32_t nativeW, uint32_t nativeH);
    uint64_t computeFrameHash() const;

    VirtIOGPUResourceEntry *findResourceLocked(uint32_t resId);
    VirtIOGPUResourceEntry *allocResourceSlotLocked();
    void destroyResourceEntryLocked(VirtIOGPUResourceEntry *entry);

    static void refreshTimerFired(OSObject *owner, IOTimerEventSource *sender);
    static IOReturn setRefreshSuppressedAction(OSObject *owner, void *arg0,
                                               void *arg1, void *arg2, void *arg3);
    static IOReturn syncFrameHashAction(OSObject *owner, void *arg0,
                                        void *arg1, void *arg2, void *arg3);
    static IOReturn stopRefreshTimerAction(OSObject *owner, void *arg0,
                                           void *arg1, void *arg2, void *arg3);
    void onRefreshTick();
};

class IOVirtIOGPUAccelerator : public IOAccelerator {
    OSDeclareDefaultStructors(IOVirtIOGPUAccelerator);

public:
    bool initWithGPU(IOVirtIOGPU *gpu);
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    IOVirtIOGPU *gpu() const { return fGPU; }

private:
    IOVirtIOGPU *fGPU;
};

class IOVirtIOGPUUserClient : public IOUserClient {
    OSDeclareDefaultStructors(IOVirtIOGPUUserClient);

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken,
                              UInt32 type, OSDictionary *properties) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options,
                                         IOMemoryDescriptor **memory) APPLE_KEXT_OVERRIDE;
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *args,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) APPLE_KEXT_OVERRIDE;

private:
    IOVirtIOGPU *fGPU;
};

class IOVirtIOGPUAccelUserClient : public IOUserClient {
    OSDeclareDefaultStructors(IOVirtIOGPUAccelUserClient);

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken,
                              UInt32 type, OSDictionary *properties) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options,
                                         IOMemoryDescriptor **memory) APPLE_KEXT_OVERRIDE;
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *args,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) APPLE_KEXT_OVERRIDE;

private:
    IOVirtIOGPUAccelerator *fAccel;
};
