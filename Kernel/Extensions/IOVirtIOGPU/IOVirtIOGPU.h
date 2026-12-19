/*
 * IOVirtIOGPU.h - VirtIO-GPU 1.0 PCI framebuffer & accelerator driver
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
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/graphics/IOFramebuffer.h>
#include <IOKit/graphics/IOAccelerator.h>

#include "IOVirtIOTransport.h"
#include "VirtIOGPUProtocol.h"

class IOVirtIOGPUAccelerator;

struct VirtIOGPUMode {
    uint32_t width;
    uint32_t height;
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

    // User-client & accelerator API
    IOReturn switchResolution(uint32_t width, uint32_t height);
    IOReturn flushRect(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
    IOReturn updateHardwareCursor(uint32_t x, uint32_t y,
                                  uint32_t hotX, uint32_t hotY, bool visible);
    IOReturn moveHardwareCursor(uint32_t x, uint32_t y);
    IOReturn getCapsetInfo(uint32_t capsetIndex, uint32_t *outId,
                           uint32_t *outMaxVersion, uint32_t *outMaxSize);
    IOReturn ctxCreate3D(uint32_t ctxId, uint32_t contextInit, uint32_t *outCtxId);
    IOReturn ctxDestroy3D(uint32_t ctxId);
    IOReturn submit3D(uint32_t ctxId, const void *cmdData, uint32_t cmdSize);

    uint32_t currentWidth() const { return fWidth; }
    uint32_t currentHeight() const { return fHeight; }
    uint32_t currentPitch() const { return fPitch; }
    uint32_t currentFormat() const { return VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM; }
    bool     hasVirgl3D() const { return fHasVirgl; }
    bool     hasEdid() const { return fHasEdid; }
    uint32_t edidLength() const { return fEdidLen; }
    uint32_t numCapsets() const { return fNumCapsets; }
    uint32_t numScanouts() const { return fNumScanouts; }
    uint32_t modeCount() const { return fModeCount; }
    uint64_t backingSize() const { return fBackingSize; }

private:
    static const uint32_t kMaxModes     = 8;
    static const uint32_t kMaxWidth     = 1920;
    static const uint32_t kMaxHeight    = 1080;
    static const uint32_t kCursorDim    = 64;
    static const uint32_t kFlushPeriodMs = 50;

    IOPCIDevice              *fPCIDevice;
    IOVirtIOTransport         fTransport;
    VirtQueue                 fControlQ;
    VirtQueue                 fCursorQ;
    bool                      fControlQReady;
    bool                      fCursorQReady;

    IOLock                   *fCmdLock;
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

    bool                      fHasVirgl;
    bool                      fHasContextInit;
    bool                      fHasEdid;
    uint32_t                  fNextCtxId;
    uint32_t                  fNumScanouts;
    uint32_t                  fNumCapsets;
    uint32_t                  fEdidLen;
    uint8_t                   fEdidData[1024];

    IOWorkLoop               *fRefreshLoop;
    IOTimerEventSource       *fRefreshTimer;
    uint64_t                  fLastFrameHash;
    bool                      fStopping;

    IOVirtIOGPUAccelerator   *fAccelerator;

    // VirtIO-GPU command helpers (caller holds fCmdLock)
    bool sendControlCmdLocked(const void *req, uint32_t reqLen,
                              void *resp, uint32_t respLen);
    bool sendCursorCmdLocked(const struct virtio_gpu_update_cursor *cmd);

    bool cmdGetDisplayInfoLocked(uint32_t *outWidth, uint32_t *outHeight);
    bool cmdGetEdidLocked(uint32_t scanout);
    bool cmdResourceCreate2DLocked(uint32_t resId, uint32_t fmt, uint32_t w, uint32_t h);
    bool cmdResourceUnrefLocked(uint32_t resId);
    bool cmdResourceAttachBackingLocked(uint32_t resId, uint64_t physAddr, uint32_t len);
    bool cmdResourceDetachBackingLocked(uint32_t resId);
    bool cmdSetScanoutLocked(uint32_t scanoutId, uint32_t resId, uint32_t w, uint32_t h);
    bool cmdTransferToHost2DLocked(uint32_t resId, uint32_t x, uint32_t y,
                                   uint32_t w, uint32_t h, uint64_t offset);
    bool cmdResourceFlushLocked(uint32_t resId, uint32_t x, uint32_t y,
                                uint32_t w, uint32_t h);

    bool setupScanoutLocked(uint32_t w, uint32_t h);
    bool setupCursorResourceLocked();
    void publishConsoleGeometry(uint32_t w, uint32_t h);
    void populateModeTable(uint32_t nativeW, uint32_t nativeH);
    uint64_t computeFrameHash() const;

    static void refreshTimerFired(OSObject *owner, IOTimerEventSource *sender);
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
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *args,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) APPLE_KEXT_OVERRIDE;

private:
    IOVirtIOGPUAccelerator *fAccel;
};
