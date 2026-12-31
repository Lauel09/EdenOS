/*
 * IOVirtIOGPU.cpp - VirtIO-GPU 1.1/1.2 PCI framebuffer & 3D blob accelerator driver
 *
 * Implements VirtIO 1.1/1.2 Section 5.7 (GPU Device) over IOVirtIOTransport:
 *   - controlq (queue 0) + cursorq (queue 1) with independent locks
 *   - Feature negotiation: VIRGL, EDID, RESOURCE_UUID, RESOURCE_BLOB, CONTEXT_INIT
 *     (gracefully tolerates 2D-only QEMU virtio-gpu-pci & amd64 TCG)
 *   - PCI Shared Memory Region discovery (VIRTIO_PCI_CAP_SHARED_MEMORY_CFG, shmid=0)
 *   - Interrupt-driven controlq completion & monotonic 64-bit fence tracking
 *     (INTx / MSI-X via IOInterruptEventSource with bounded timeout fallback)
 *   - Dynamic 2x Retina scanout backing buffer (up to 3840x2160@32, 33.18 MB)
 *     with scatter-gather RESOURCE_ATTACH_BACKING fallback & PE_Video updates
 *   - Compositor refresh timer suppression (disables 20 Hz dirty-hash polling
 *     when SkyLightServer owns presentation; preserves fallback for console)
 *   - Hardware cursor plane on cursorq (never contends on controlq)
 *   - 3D / Venus / Blob commands: GET_CAPSET, RESOURCE_CREATE_BLOB (16 KiB aligned),
 *     RESOURCE_MAP_BLOB / UNMAP_BLOB, CTX_ATTACH / DETACH_RESOURCE, SET_SCANOUT_BLOB,
 *     scatter-gather SUBMIT_3D (>= 1 MiB via IOMemoryDescriptor), WAIT_FENCE
 *   - Per-client resource & context tracking with zero-leak cleanup on clientClose
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "IOVirtIOGPU.h"
#include <eden/EdenGPUInterface.h>
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <libkern/c++/OSBoolean.h>
#include <pexpert/pexpert.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <string.h>

#define super IOFramebuffer
OSDefineMetaClassAndStructors(IOVirtIOGPU, IOFramebuffer);
OSDefineMetaClassAndStructors(IOVirtIOGPUAccelerator, IOAccelerator);
OSDefineMetaClassAndStructors(IOVirtIOGPUUserClient, IOUserClient);
OSDefineMetaClassAndStructors(IOVirtIOGPUAccelUserClient, IOUserClient);

namespace {

static const uint32_t kCmdBufBytes = 16384; // 16 KiB control DMA scratch buffer

static inline uint32_t cfgRead32(volatile uint8_t *base, uint32_t off)
{
    volatile uint32_t *p = (volatile uint32_t *)(base + off);
    return *p;
}

static inline uint64_t roundUpPage(uint64_t sz)
{
    const uint64_t pg = 16384; // ARM64 16 KiB granularity (also 4 KiB-aligned on amd64)
    return (sz + pg - 1) & ~(pg - 1);
}

static uint32_t countMemSegments(IOMemoryDescriptor *mem, uint64_t totalLen)
{
    uint32_t count = 0;
    uint64_t off = 0;
    uint64_t prevEnd = 0;
    while (off < totalLen) {
        IOByteCount segLen = 0;
        IOPhysicalAddress phys = mem->getPhysicalSegment((IOByteCount)off, &segLen);
        if (phys == 0 || segLen == 0)
            return 0;
        uint64_t take = (uint64_t)segLen;
        if (take > totalLen - off)
            take = totalLen - off;
        if (count == 0 || (uint64_t)phys != prevEnd) {
            count++;
        }
        prevEnd = (uint64_t)phys + take;
        off += take;
    }
    return count;
}

static uint32_t fillMemEntries(IOMemoryDescriptor *mem, uint64_t totalLen,
                               struct virtio_gpu_mem_entry *entries, uint32_t maxEntries)
{
    uint32_t count = 0;
    uint64_t off = 0;
    while (off < totalLen) {
        IOByteCount segLen = 0;
        IOPhysicalAddress phys = mem->getPhysicalSegment((IOByteCount)off, &segLen);
        if (phys == 0 || segLen == 0)
            return 0;
        uint64_t take = (uint64_t)segLen;
        if (take > totalLen - off)
            take = totalLen - off;

        // Coalesce physically contiguous segments (keep each entry <= 1 GiB)
        if (count > 0 &&
            entries[count - 1].addr + entries[count - 1].length == (uint64_t)phys &&
            (uint64_t)entries[count - 1].length + take <= 0x40000000ULL) {
            entries[count - 1].length += (uint32_t)take;
        } else {
            if (count >= maxEntries)
                return 0;
            entries[count].addr    = (uint64_t)phys;
            entries[count].length  = (uint32_t)take;
            entries[count].padding = 0;
            count++;
        }
        off += take;
    }
    return count;
}

} // namespace

// ============================================================================
// IOVirtIOGPU lifecycle
// ============================================================================

IOService *
IOVirtIOGPU::probe(IOService *provider, SInt32 *score)
{
    char gpuArg[16];
    bzero(gpuArg, sizeof(gpuArg));
    if (PE_parse_boot_argn("eden_gpu", gpuArg, sizeof(gpuArg)) &&
        (strcmp(gpuArg, "off") == 0 || strcmp(gpuArg, "0") == 0)) {
        IOLog("IOVirtIOGPU: disabled by eden_gpu=%s boot-arg\n", gpuArg);
        return NULL;
    }

    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci)
        return NULL;

    uint16_t vendor = pci->configRead16(kIOPCIConfigVendorID);
    uint16_t device = pci->configRead16(kIOPCIConfigDeviceID);
    if (vendor != 0x1af4 || device != 0x1050)
        return NULL;

    if (score)
        *score = 6000;
    return this;
}

bool
IOVirtIOGPU::start(IOService *provider)
{
    fPCIDevice          = OSDynamicCast(IOPCIDevice, provider);
    fControlQReady      = false;
    fCursorQReady       = false;
    fCmdLock            = NULL;
    fCursorLock         = NULL;
    fFenceLock          = NULL;
    fCmdMem             = NULL;
    fCmdBuf             = NULL;
    fCmdPhys            = 0;
    fCursorCmdMem       = NULL;
    fCursorCmdBuf       = NULL;
    fCursorCmdPhys      = 0;
    fBackingMem         = NULL;
    fBackingPtr         = NULL;
    fBackingPhys        = 0;
    fBackingSize        = 0;
    fBackingContiguous  = false;
    bzero(fRetiredBackings, sizeof(fRetiredBackings));
    fRetiredBackingCount = 0;
    fCursorPixelsMem    = NULL;
    fCursorPixelsPtr    = NULL;
    fCursorPixelsPhys   = 0;
    fCursorResId        = 0;
    fScanoutResId       = 0;
    fNextResourceId     = 1;
    fWidth              = 1280;
    fHeight             = 800;
    fPitch              = 1280 * 4;
    fCurrentModeId      = 1;
    fModeCount          = 0;
    fOfferedFeatures    = 0;
    fNegotiatedFeatures = 0;
    fHasVirgl           = false;
    fHasContextInit     = false;
    fHasEdid            = false;
    fHasResourceUuid    = false;
    fHasResourceBlob    = false;
    fHasShm             = false;
    fShmPhys            = 0;
    fShmSize            = 0;
    fNextCtxId          = 1;
    fNumScanouts        = 1;
    fNumCapsets         = 0;
    fEdidLen            = 0;
    fIntWorkLoop        = NULL;
    fIntSource          = NULL;
    fUseInterrupts      = false;
    fUseMsix            = false;
    fControlQDone       = false;
    fCursorQDone        = false;
    fNextFenceId        = 1;
    fCompletedFenceId   = 0;
    fResetEpoch         = 0;
    fRecovering         = false;
    fDeviceFaulted      = false;
    fConsecutiveTimeouts = 0;
    fCursorTimeouts     = 0;
    fTimeoutCount       = 0;
    fRecoveryCount      = 0;
    fRecoveryFailures   = 0;
    fResources          = NULL;
    fContexts           = NULL;
    fActiveResources    = 0;
    fRefreshLoop        = NULL;
    fRefreshTimer       = NULL;
    fLastFrameHash      = 0;
    fRefreshSuppressed  = false;
    fRefreshForceFlush  = false;
    fRefreshOwner       = NULL;
    fStopping           = false;
    fAccelerator        = NULL;

    if (!fPCIDevice) {
        IOLog("IOVirtIOGPU: provider is not IOPCIDevice\n");
        return false;
    }

    fPCIDevice->retain();
    if (!fPCIDevice->open(this)) {
        IOLog("IOVirtIOGPU: failed to open PCI device\n");
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }

    if (!fTransport.attach(fPCIDevice)) {
        IOLog("IOVirtIOGPU: failed to attach VirtIO 1.0 PCI transport\n");
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }

    // Negotiate VirtIO-GPU features cleanly (graceful fallback on 2D-only QEMU / TCG)
    const uint32_t kSupportedMask = VIRTIO_GPU_F_VIRGL |
                                    VIRTIO_GPU_F_EDID |
                                    VIRTIO_GPU_F_RESOURCE_UUID |
                                    VIRTIO_GPU_F_RESOURCE_BLOB |
                                    VIRTIO_GPU_F_CONTEXT_INIT;
    fOfferedFeatures    = fTransport.deviceFeaturesLow();
    fNegotiatedFeatures = fOfferedFeatures & kSupportedMask;
    if (!fTransport.negotiateFeatures(fNegotiatedFeatures)) {
        IOLog("IOVirtIOGPU: feature negotiation failed (offered=0x%x wanted=0x%x)\n",
              fOfferedFeatures, fNegotiatedFeatures);
        fTransport.detach();
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }
    fHasVirgl        = (fNegotiatedFeatures & VIRTIO_GPU_F_VIRGL) != 0;
    fHasEdid         = (fNegotiatedFeatures & VIRTIO_GPU_F_EDID) != 0;
    fHasResourceUuid = (fNegotiatedFeatures & VIRTIO_GPU_F_RESOURCE_UUID) != 0;
    fHasResourceBlob = (fNegotiatedFeatures & VIRTIO_GPU_F_RESOURCE_BLOB) != 0;
    fHasContextInit  = (fNegotiatedFeatures & VIRTIO_GPU_F_CONTEXT_INIT) != 0;

    // Discover optional VirtIO PCI Shared Memory Region (shmid=0, hostmem BAR)
    fHasShm = fTransport.sharedMemoryRegion(VIRTIO_GPU_SHM_ID_HOST_VISIBLE,
                                            &fShmPhys, &fShmSize);
    if (!fHasShm || fShmSize == 0) {
        fHasShm  = false;
        fShmPhys = 0;
        fShmSize = 0;
    }

    volatile uint8_t *cfg = fTransport.deviceConfig();
    if (cfg) {
        fNumScanouts = cfgRead32(cfg, VIRTIO_GPU_CFG_NUM_SCANOUTS);
        fNumCapsets  = cfgRead32(cfg, VIRTIO_GPU_CFG_NUM_CAPSETS);
        if (fNumScanouts == 0 || fNumScanouts > VIRTIO_GPU_MAX_SCANOUTS)
            fNumScanouts = 1;
    }

    // Initialize controlq (0) and cursorq (1)
    if (!fTransport.initQueue(&fControlQ, 0, 256)) {
        IOLog("IOVirtIOGPU: failed to init controlq\n");
        goto fail;
    }
    fControlQReady = true;

    if (!fTransport.initQueue(&fCursorQ, 1, 16)) {
        IOLog("IOVirtIOGPU: failed to init cursorq\n");
        goto fail;
    }
    fCursorQReady = true;

    fCmdLock    = IOLockAlloc();
    fCursorLock = IOLockAlloc();
    fFenceLock  = IOLockAlloc();
    fSyncLock   = IOLockAlloc();
    if (!fCmdLock || !fCursorLock || !fFenceLock || !fSyncLock)
        goto fail;

    fResources = new VirtIOGPUResourceEntry[kMaxTrackedResources];
    fContexts  = new VirtIOGPUCtxEntry[kMaxTrackedContexts];
    fSyncs     = new VirtIOGPUSyncEntry[kMaxTrackedSyncs];
    if (!fResources || !fContexts || !fSyncs)
        goto fail;
    bzero(fResources, sizeof(VirtIOGPUResourceEntry) * kMaxTrackedResources);
    bzero(fContexts, sizeof(VirtIOGPUCtxEntry) * kMaxTrackedContexts);
    bzero(fSyncs, sizeof(VirtIOGPUSyncEntry) * kMaxTrackedSyncs);
    fNextSyncId = 1;

    // Wire interrupt-driven completions (INTx preferred, MSI-X fallback, poll fallback)
    setupInterrupt();
    fTransport.setDriverOk();

    // Allocate DMA command/response buffers (16 KiB controlq, 4 KiB cursorq)
    fCmdMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, kCmdBufBytes, 4096);
    if (!fCmdMem || fCmdMem->prepare() != kIOReturnSuccess) {
        IOLog("IOVirtIOGPU: failed to alloc control cmd DMA buffer\n");
        goto fail;
    }
    fCmdBuf  = fCmdMem->getBytesNoCopy();
    fCmdPhys = (uint64_t)fCmdMem->getPhysicalAddress();

    fCursorCmdMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, 4096, 4096);
    if (!fCursorCmdMem || fCursorCmdMem->prepare() != kIOReturnSuccess) {
        IOLog("IOVirtIOGPU: failed to alloc cursor cmd DMA buffer\n");
        goto fail;
    }
    fCursorCmdBuf  = fCursorCmdMem->getBytesNoCopy();
    fCursorCmdPhys = (uint64_t)fCursorCmdMem->getPhysicalAddress();

    // Allocate initial scanout backing buffer (2560x1600x4 = 16.38 MB for zero-realloc 2x Retina,
    // falling back to 1920x1080x4 if low-RAM; dynamically grows up to 3840x2160x4 on demand)
    fBackingSize = roundUpPage((uint64_t)kDefaultAllocWidth * kDefaultAllocHeight * 4ULL);
    if (!allocateBackingBuffer(fBackingSize, &fBackingMem, &fBackingPtr,
                               &fBackingPhys, &fBackingContiguous)) {
        fBackingSize = roundUpPage(1920ULL * 1080ULL * 4ULL);
        if (!allocateBackingBuffer(fBackingSize, &fBackingMem, &fBackingPtr,
                                   &fBackingPhys, &fBackingContiguous)) {
            IOLog("IOVirtIOGPU: failed to alloc initial %llu-byte backing store\n",
                  (unsigned long long)fBackingSize);
            goto fail;
        }
    }

    // Query display info & optional EDID, then configure initial 2D scanout
    IOLockLock(fCmdLock);
    {
        uint32_t dispW = 1280, dispH = 800;
        if (cmdGetDisplayInfoLocked(&dispW, &dispH)) {
            IOLog("IOVirtIOGPU: GET_DISPLAY_INFO scanout0=%ux%u\n", dispW, dispH);
        } else {
            IOLog("IOVirtIOGPU: GET_DISPLAY_INFO fallback to %ux%u\n", dispW, dispH);
        }
        if (dispW < 320 || dispH < 200 || dispW > kMaxWidth || dispH > kMaxHeight) {
            dispW = 1280;
            dispH = 800;
        }
        uint64_t needed = roundUpPage((uint64_t)dispW * (uint64_t)dispH * 4ULL);
        if (needed > fBackingSize) {
            IOBufferMemoryDescriptor *newMem = NULL;
            void *newPtr = NULL;
            uint64_t newPhys = 0;
            bool newContig = false;
            if (allocateBackingBuffer(needed, &newMem, &newPtr, &newPhys, &newContig)) {
                fBackingMem->complete();
                fBackingMem->release();
                fBackingMem        = newMem;
                fBackingPtr        = newPtr;
                fBackingPhys       = newPhys;
                fBackingSize       = needed;
                fBackingContiguous = newContig;
            } else {
                dispW = 1280;
                dispH = 800;
            }
        }

        if (fHasEdid) {
            if (cmdGetEdidLocked(0)) {
                IOLog("IOVirtIOGPU: GET_EDID ok (%u bytes)\n", fEdidLen);
            }
        }

        populateModeTable(dispW, dispH);

        if (!setupScanoutLocked(dispW, dispH)) {
            IOLockUnlock(fCmdLock);
            IOLog("IOVirtIOGPU: initial scanout setup failed\n");
            goto fail;
        }

        // Initialize 64x64 hardware cursor resource on controlq + cursorq
        if (setupCursorResourceLocked()) {
            IOLog("IOVirtIOGPU: hardware cursor ready (res=%u, 64x64)\n", fCursorResId);
        }
    }
    IOLockUnlock(fCmdLock);

    // Publish geometry to PE_Video so /dev/fb (FBIOGTYPE / FBIO_GETLINEWIDTH / mmap) works immediately
    publishConsoleGeometry(fWidth, fHeight);

    // Register IOFramebuffer
    if (!super::start(provider)) {
        IOLog("IOVirtIOGPU: IOFramebuffer::start failed\n");
        goto fail;
    }

    setProperty("IOUserClientClass", "IOVirtIOGPUUserClient");
    setProperty("VirtIOGPUFeatures", (uint64_t)fNegotiatedFeatures, 32);
    setProperty("VirtIOGPUOfferedFeatures", (uint64_t)fOfferedFeatures, 32);
    setProperty("VirtIOGPUVirgl", fHasVirgl);
    setProperty("VirtIOGPUEdid", fHasEdid);
    setProperty("VirtIOGPUResourceBlob", fHasResourceBlob);
    setProperty("VirtIOGPUContextInit", fHasContextInit);
    setProperty("VirtIOGPUShmSize", fShmSize, 64);
    setProperty("VirtIOGPUShmPhys", fShmPhys, 64);
    setProperty("VirtIOGPUInterrupts", fUseInterrupts);
    setProperty("VirtIOGPUWidth", (uint64_t)fWidth, 32);
    setProperty("VirtIOGPUHeight", (uint64_t)fHeight, 32);
    setProperty("VirtIOGPUStride", (uint64_t)fPitch, 32);
    setProperty("VirtIOGPUBackingSize", fBackingSize, 64);
    setProperty("VirtIOGPUScanouts", (uint64_t)fNumScanouts, 32);
    setProperty("VirtIOGPUCapsets", (uint64_t)fNumCapsets, 32);
    setProperty("VirtIOGPUModeCount", (uint64_t)fModeCount, 32);
    setProperty("VirtIOGPUTimeoutCount", (uint64_t)0, 32);
    setProperty("VirtIOGPURecoveryCount", (uint64_t)0, 32);
    if (fEdidLen > 0) {
        OSData *edidObj = OSData::withBytes(fEdidData, fEdidLen);
        if (edidObj) {
            setProperty("IODisplayEDID", edidObj);
            edidObj->release();
        }
    }

    // Start periodic dirty-hash refresh timer before publishing service so
    // early user clients calling selector 21 always observe a live workloop.
    fLastFrameHash = computeFrameHash();
    fRefreshLoop = IOWorkLoop::workLoop();
    if (fRefreshLoop) {
        fRefreshTimer = IOTimerEventSource::timerEventSource(this, refreshTimerFired);
        if (fRefreshTimer &&
            fRefreshLoop->addEventSource(fRefreshTimer) == kIOReturnSuccess) {
            fRefreshTimer->setTimeoutMS(kFlushPeriodMs);
        }
    }
    setProperty("VirtIOGPURefreshSuppressed", false);
    {
        uint64_t edenCaps = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                            EDEN_GPU_CAP_HW_CURSOR;
        if (fHasResourceBlob)
            edenCaps |= EDEN_GPU_CAP_SCANOUT_BLOB;
        if (fHasVirgl)
            edenCaps |= EDEN_GPU_CAP_GEM_MEMORY | EDEN_GPU_CAP_EXECBUF |
                        EDEN_GPU_CAP_FENCE_SYNC;
        setProperty(EDEN_GPU_PROP_DISPLAY, kOSBooleanTrue);
        setProperty(EDEN_GPU_PROP_ABI_VERSION, (uint64_t)EDEN_GPU_ABI_VERSION, 32);
        setProperty(EDEN_GPU_PROP_PRIORITY, (uint64_t)EDEN_GPU_PRIORITY_VIRTIO, 32);
        setProperty(EDEN_GPU_PROP_VENDOR, (uint64_t)EDEN_GPU_VENDOR_VIRTIO, 32);
        setProperty(EDEN_GPU_PROP_CAPS, edenCaps, 64);
    }

    setupForCurrentConfig();
    registerService();

    // Attach and register IOAccelerator child service (Virgl/Venus 3D / Metal discovery)
    fAccelerator = new IOVirtIOGPUAccelerator;
    if (fAccelerator && fAccelerator->initWithGPU(this)) {
        if (fAccelerator->attach(this)) {
            if (!fAccelerator->start(this)) {
                fAccelerator->detach(this);
                fAccelerator->release();
                fAccelerator = NULL;
            }
        } else {
            fAccelerator->release();
            fAccelerator = NULL;
        }
    }

    IOLog("IOVirtIOGPU: started %ux%u@32 stride=%u phys=0x%llx features=0x%x(offered=0x%x) "
          "virgl=%d blob=%d ctx_init=%d edid=%d shm=%lluMB irq=%d(%s) scanouts=%u capsets=%u\n",
          fWidth, fHeight, fPitch,
          (unsigned long long)fBackingPhys,
          fNegotiatedFeatures, fOfferedFeatures,
          fHasVirgl ? 1 : 0, fHasResourceBlob ? 1 : 0,
          fHasContextInit ? 1 : 0, fHasEdid ? 1 : 0,
          (unsigned long long)(fShmSize >> 20),
          fUseInterrupts ? 1 : 0, fUseMsix ? "msix" : "intx",
          fNumScanouts, fNumCapsets);
    return true;

fail:
    stop(provider);
    return false;
}

void
IOVirtIOGPU::stop(IOService *provider)
{
    if (fRefreshLoop) {
        fRefreshLoop->runAction(stopRefreshTimerAction, this);
    } else {
        fStopping = true;
    }

    if (fRefreshTimer) {
        fRefreshTimer->cancelTimeout();
        if (fRefreshLoop)
            fRefreshLoop->removeEventSource(fRefreshTimer);
        fRefreshTimer->release();
        fRefreshTimer = NULL;
    }
    if (fRefreshLoop) {
        fRefreshLoop->release();
        fRefreshLoop = NULL;
    }

    if (fAccelerator) {
        fAccelerator->stop(this);
        fAccelerator->detach(this);
        fAccelerator->release();
        fAccelerator = NULL;
    }

    // Clean up any remaining tracked resources
    if (fCmdLock && fResources) {
        IOLockLock(fCmdLock);
        for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
            if (fResources[i].inUse)
                destroyResourceEntryLocked(&fResources[i]);
        }
        IOLockUnlock(fCmdLock);
    }

    teardownInterrupt();

    if (fControlQReady) {
        fTransport.freeQueue(&fControlQ);
        fControlQReady = false;
    }
    if (fCursorQReady) {
        fTransport.freeQueue(&fCursorQ);
        fCursorQReady = false;
    }
    fTransport.detach();

    if (fPCIDevice) {
        if (fPCIDevice->isOpen(this))
            fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
    }

    super::stop(provider);
}

void
IOVirtIOGPU::free()
{
    if (fResources) {
        for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
            if (fResources[i].backingMem) {
                fResources[i].backingMem->complete();
                fResources[i].backingMem->release();
                fResources[i].backingMem = NULL;
            }
            if (fResources[i].gpuBuf) {
                fResources[i].gpuBuf->release();
                fResources[i].gpuBuf = NULL;
            }
        }
        delete[] fResources;
        fResources = NULL;
    }
    if (fSyncs) {
        for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
            if (fSyncs[i].obj) {
                fSyncs[i].obj->release();
                fSyncs[i].obj = NULL;
            }
        }
        delete[] fSyncs;
        fSyncs = NULL;
    }
    if (fSyncLock) {
        IOLockFree(fSyncLock);
        fSyncLock = NULL;
    }
    if (fContexts) {
        delete[] fContexts;
        fContexts = NULL;
    }
    if (fCursorPixelsMem) {
        fCursorPixelsMem->complete();
        fCursorPixelsMem->release();
        fCursorPixelsMem = NULL;
    }
    for (uint32_t i = 0; i < fRetiredBackingCount && i < kMaxRetiredBackings; i++) {
        if (fRetiredBackings[i]) {
            fRetiredBackings[i]->complete();
            fRetiredBackings[i]->release();
            fRetiredBackings[i] = NULL;
        }
    }
    fRetiredBackingCount = 0;
    if (fBackingMem) {
        fBackingMem->complete();
        fBackingMem->release();
        fBackingMem = NULL;
    }
    if (fCursorCmdMem) {
        fCursorCmdMem->complete();
        fCursorCmdMem->release();
        fCursorCmdMem = NULL;
    }
    if (fCmdMem) {
        fCmdMem->complete();
        fCmdMem->release();
        fCmdMem = NULL;
    }
    if (fFenceLock) {
        IOLockFree(fFenceLock);
        fFenceLock = NULL;
    }
    if (fCursorLock) {
        IOLockFree(fCursorLock);
        fCursorLock = NULL;
    }
    if (fCmdLock) {
        IOLockFree(fCmdLock);
        fCmdLock = NULL;
    }
    super::free();
}

// ============================================================================
// Interrupt setup & fence wakeups
// ============================================================================

bool
IOVirtIOGPU::setupInterrupt()
{
    if (!fPCIDevice)
        return false;

    int chosenIdx = -1;
    bool chosenMsix = false;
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
    if (chosenIdx < 0) {
        fTransport.setInterruptsEnabled(&fControlQ, false);
        return false;
    }

    if (chosenMsix) {
        if (!fTransport.setMsixVectors(&fControlQ, 0, IOVirtIOTransport::kNoVector)) {
            fTransport.setInterruptsEnabled(&fControlQ, false);
            return false;
        }
    }

    fIntWorkLoop = IOWorkLoop::workLoop();
    if (!fIntWorkLoop)
        return false;

    fIntSource = IOInterruptEventSource::interruptEventSource(
        this,
        OSMemberFunctionCast(IOInterruptEventSource::Action,
                             this, &IOVirtIOGPU::handleInterrupt),
        fPCIDevice, chosenIdx);
    if (!fIntSource) {
        fIntWorkLoop->release();
        fIntWorkLoop = NULL;
        return false;
    }

    if (fIntWorkLoop->addEventSource(fIntSource) != kIOReturnSuccess) {
        fIntSource->release();
        fIntSource = NULL;
        fIntWorkLoop->release();
        fIntWorkLoop = NULL;
        return false;
    }

    fUseMsix       = chosenMsix;
    fUseInterrupts = true;
    fTransport.setInterruptsEnabled(&fControlQ, true);
    fIntSource->enable();
    return true;
}

void
IOVirtIOGPU::teardownInterrupt()
{
    fUseInterrupts = false;
    if (fControlQReady)
        fTransport.setInterruptsEnabled(&fControlQ, false);
    if (fIntSource) {
        fIntSource->disable();
        if (fIntWorkLoop)
            fIntWorkLoop->removeEventSource(fIntSource);
        fIntSource->release();
        fIntSource = NULL;
    }
    if (fIntWorkLoop) {
        fIntWorkLoop->release();
        fIntWorkLoop = NULL;
    }
    if (fFenceLock) {
        IOLockLock(fFenceLock);
        fControlQDone = true;
        fCursorQDone = true;
        IOLockWakeup(fFenceLock, (void *)&fControlQDone, false);
        IOLockWakeup(fFenceLock, (void *)&fCursorQDone, false);
        IOLockWakeup(fFenceLock, (void *)&fCompletedFenceId, false);
        IOLockUnlock(fFenceLock);
    }
}

void
IOVirtIOGPU::interruptHandler(OSObject *owner, IOInterruptEventSource *src, int count)
{
    (void)src;
    (void)count;
    IOVirtIOGPU *self = OSDynamicCast(IOVirtIOGPU, owner);
    if (self)
        self->handleInterrupt();
}

void
IOVirtIOGPU::handleInterrupt()
{
    if (!fUseMsix) {
        uint8_t isr = fTransport.readIsr();
        if (isr == 0)
            return;
    }
    bool wakeCtrl = (fControlQReady && fTransport.hasCompleted(&fControlQ));
    bool wakeCur  = (fCursorQReady && fTransport.hasCompleted(&fCursorQ));
    if ((wakeCtrl || wakeCur) && fFenceLock) {
        IOLockLock(fFenceLock);
        if (wakeCtrl) {
            fControlQDone = true;
            IOLockWakeup(fFenceLock, (void *)&fControlQDone, false);
        }
        if (wakeCur) {
            fCursorQDone = true;
            IOLockWakeup(fFenceLock, (void *)&fCursorQDone, false);
        }
        IOLockUnlock(fFenceLock);
    }
}

uint64_t
IOVirtIOGPU::completedFenceId() const
{
    if (!fFenceLock)
        return fCompletedFenceId;
    IOLockLock(fFenceLock);
    uint64_t v = fCompletedFenceId;
    IOLockUnlock(fFenceLock);
    return v;
}

uint32_t
IOVirtIOGPU::activeResourceCount() const
{
    if (!fCmdLock)
        return fActiveResources;
    IOLockLock(fCmdLock);
    uint32_t v = fActiveResources;
    IOLockUnlock(fCmdLock);
    return v;
}

// ============================================================================
// VirtIO-GPU 1.1/1.2 protocol helpers (caller holds fCmdLock unless noted)
// ============================================================================

bool
IOVirtIOGPU::waitControlQCompletionLocked(uint32_t timeoutMs)
{
    if (!fControlQReady)
        return false;

    if (!fUseInterrupts || !fFenceLock)
        return fTransport.pollForCompletion(&fControlQ, timeoutMs);

    uint64_t deadline = 0;
    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);

    while (true) {
        if (fTransport.hasCompleted(&fControlQ)) {
            uint16_t usedId = 0;
            uint32_t usedLen = 0;
            fTransport.popUsed(&fControlQ, &usedId, &usedLen);
            return true;
        }
        if (fStopping || mach_absolute_time() >= deadline)
            break;

        IOLockLock(fFenceLock);
        if (!fTransport.hasCompleted(&fControlQ)) {
            fControlQDone = false;
            uint64_t slice = 0;
            clock_interval_to_deadline(20, kMillisecondScale, &slice);
            if (slice > deadline)
                slice = deadline;
            IOLockSleepDeadline(fFenceLock, (void *)&fControlQDone, slice, THREAD_UNINT);
        }
        IOLockUnlock(fFenceLock);
    }

    if (fTransport.hasCompleted(&fControlQ)) {
        uint16_t usedId = 0;
        uint32_t usedLen = 0;
        fTransport.popUsed(&fControlQ, &usedId, &usedLen);
        return true;
    }
    fControlQ.stalled = true;
    return false;
}

bool
IOVirtIOGPU::rebindCursorResourceLocked()
{
    if (!fCursorPixelsMem || fCursorPixelsPhys == 0)
        return false;

    const uint32_t cursorBytes = kCursorDim * kCursorDim * 4;
    uint32_t resId = fNextResourceId++;
    if (!cmdResourceCreate2DLocked(resId, VIRTIO_GPU_FORMAT_B8G8R8A8_UNORM,
                                   kCursorDim, kCursorDim))
        return false;
    if (!cmdResourceAttachBackingLocked(resId, fCursorPixelsPhys, cursorBytes)) {
        cmdResourceUnrefLocked(resId);
        return false;
    }
    if (!cmdTransferToHost2DLocked(resId, 0, 0, kCursorDim, kCursorDim, 0)) {
        cmdResourceDetachBackingLocked(resId);
        cmdResourceUnrefLocked(resId);
        return false;
    }

    fCursorResId = resId;
    return true;
}

bool
IOVirtIOGPU::recoverFromTimeoutLocked(const char *reason)
{
    if (fStopping || fRecovering || fDeviceFaulted || !fPCIDevice)
        return false;

    if (fRecoveryCount >= kMaxRecoveryAttempts) {
        __atomic_store_n(&fDeviceFaulted, true, __ATOMIC_RELEASE);
        if (fFenceLock) {
            IOLockLock(fFenceLock);
            fResetEpoch++;
            IOLockWakeup(fFenceLock, (void *)&fCompletedFenceId, false);
            IOLockUnlock(fFenceLock);
        }
        IOLog("IOVirtIOGPU: recovery cap reached (%u/%u, reason=%s), marking device faulted\n",
              fRecoveryCount, kMaxRecoveryAttempts, reason ? reason : "unknown");
        return false;
    }

    fRecovering = true;
    fRecoveryCount++;
    uint32_t attempt = fRecoveryCount;
    IOLog("IOVirtIOGPU: starting timeout recovery #%u/%u (reason=%s timeouts=%u)\n",
          attempt, kMaxRecoveryAttempts, reason ? reason : "unknown", fTimeoutCount);

    // Unblock any concurrent waitFence() waiters immediately with aborted status.
    if (fFenceLock) {
        IOLockLock(fFenceLock);
        fResetEpoch++;
        IOLockWakeup(fFenceLock, (void *)&fCompletedFenceId, false);
        IOLockUnlock(fFenceLock);
    }

    // Lock hierarchy: fCmdLock (held by caller) -> fCursorLock -> fFenceLock.
    if (fCursorLock)
        IOLockLock(fCursorLock);

    teardownInterrupt();
    if (fControlQReady) {
        fTransport.freeQueue(&fControlQ);
        fControlQReady = false;
    }
    if (fCursorQReady) {
        fTransport.freeQueue(&fCursorQ);
        fCursorQReady = false;
    }
    fTransport.detach();

    bool transportOk = false;
    if (fTransport.attach(fPCIDevice) &&
        fTransport.negotiateFeatures(fNegotiatedFeatures) &&
        fTransport.initQueue(&fControlQ, 0, 256)) {
        fControlQReady = true;
        if (fTransport.initQueue(&fCursorQ, 1, 16)) {
            fCursorQReady = true;
            setupInterrupt();
            fTransport.setDriverOk();
            transportOk = true;
        }
    }

    fCursorTimeouts = 0;
    if (fCursorLock)
        IOLockUnlock(fCursorLock);

    if (!transportOk) {
        fRecoveryFailures++;
        if (fRecoveryCount >= kMaxRecoveryAttempts)
            __atomic_store_n(&fDeviceFaulted, true, __ATOMIC_RELEASE);
        fRecovering = false;
        setProperty("VirtIOGPUTimeoutCount", (uint64_t)fTimeoutCount, 32);
        setProperty("VirtIOGPURecoveryCount", (uint64_t)fRecoveryCount, 32);
        IOLog("IOVirtIOGPU: recovery #%u failed during transport re-init (faulted=%d)\n",
              attempt, fDeviceFaulted ? 1 : 0);
        return false;
    }

    // Device reset dropped all host-side 3D contexts and resources; clear local tracking.
    if (fContexts)
        bzero(fContexts, sizeof(VirtIOGPUCtxEntry) * kMaxTrackedContexts);
    if (fResources) {
        for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
            if (fResources[i].backingMem) {
                fResources[i].backingMem->complete();
                fResources[i].backingMem->release();
                fResources[i].backingMem = NULL;
            }
            bzero(&fResources[i], sizeof(fResources[i]));
        }
    }
    fActiveResources = 0;
    fScanoutResId    = 0;
    fCursorResId     = 0;

    // Restore 2D scanout and hardware cursor; fRecovering==true prevents re-entry on timeout.
    uint32_t restoreW = fWidth ? fWidth : 1280;
    uint32_t restoreH = fHeight ? fHeight : 800;
    bool scanoutOk = setupScanoutLocked(restoreW, restoreH);
    bool cursorOk  = scanoutOk && rebindCursorResourceLocked();

    fRecovering = false;
    setProperty("VirtIOGPUTimeoutCount", (uint64_t)fTimeoutCount, 32);
    setProperty("VirtIOGPURecoveryCount", (uint64_t)fRecoveryCount, 32);

    if (!scanoutOk) {
        fRecoveryFailures++;
        if (fRecoveryCount >= kMaxRecoveryAttempts)
            __atomic_store_n(&fDeviceFaulted, true, __ATOMIC_RELEASE);
        IOLog("IOVirtIOGPU: recovery #%u failed restoring scanout (faulted=%d)\n",
              attempt, __atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE) ? 1 : 0);
        return false;
    }

    fConsecutiveTimeouts = 0;
    IOLog("IOVirtIOGPU: recovery #%u succeeded (scanout=%ux%u res=%u cursor=%u cursorOk=%d)\n",
          attempt, fWidth, fHeight, fScanoutResId, fCursorResId, cursorOk ? 1 : 0);
    return true;
}

bool
IOVirtIOGPU::submitControlChainLocked(const VirtIOChainEntry *chain, unsigned count,
                                      uint64_t fenceId, uint32_t timeoutMs)
{
    if (__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE) || fStopping ||
        !fControlQReady || !chain || count == 0 || count > fControlQ.queueSize)
        return false;

    fTransport.addDescChain(&fControlQ, chain, count);
    fTransport.notify(&fControlQ);

    if (!waitControlQCompletionLocked(timeoutMs)) {
        fTimeoutCount++;
        fConsecutiveTimeouts++;
        bool devOk = fTransport.isDeviceOk();
        IOLog("IOVirtIOGPU: controlq timeout (count=%u fence=%llu consec=%u devOk=%d recovering=%d)\n",
              count, (unsigned long long)fenceId, fConsecutiveTimeouts,
              devOk ? 1 : 0, fRecovering ? 1 : 0);
        if (!fRecovering && (!devOk || fConsecutiveTimeouts >= kTimeoutRecoveryThreshold))
            recoverFromTimeoutLocked(!devOk ? "device_needs_reset" : "controlq_timeout");
        return false;
    }

    fConsecutiveTimeouts = 0;
    if (fenceId != 0 && fFenceLock) {
        IOLockLock(fFenceLock);
        if (fenceId > fCompletedFenceId)
            fCompletedFenceId = fenceId;
        IOLockWakeup(fFenceLock, (void *)&fCompletedFenceId, false);
        IOLockUnlock(fFenceLock);
    }
    return true;
}

bool
IOVirtIOGPU::sendControlCmdLocked(const void *req, uint32_t reqLen,
                                  void *resp, uint32_t respLen,
                                  uint64_t *outFenceId)
{
    if (!fControlQReady || !fCmdBuf || reqLen < sizeof(struct virtio_gpu_ctrl_hdr))
        return false;

    uint32_t respOff = (reqLen + 63u) & ~63u;
    if (respOff + respLen > kCmdBufBytes)
        return false;

    memcpy(fCmdBuf, req, reqLen);
    bzero((uint8_t *)fCmdBuf + respOff, respLen);

    uint64_t fenceId = 0;
    struct virtio_gpu_ctrl_hdr *hdr = (struct virtio_gpu_ctrl_hdr *)fCmdBuf;
    if (outFenceId || (hdr->flags & VIRTIO_GPU_FLAG_FENCE)) {
        fenceId = fNextFenceId++;
        hdr->flags   |= VIRTIO_GPU_FLAG_FENCE;
        hdr->fence_id = fenceId;
    }

    VirtIOChainEntry chain[2];
    chain[0].addr     = fCmdPhys;
    chain[0].len      = reqLen;
    chain[0].write    = false;
    chain[0].indirect = false;

    chain[1].addr     = fCmdPhys + respOff;
    chain[1].len      = respLen;
    chain[1].write    = true;
    chain[1].indirect = false;

    if (!submitControlChainLocked(chain, 2, fenceId, 2000)) {
        IOLog("IOVirtIOGPU: controlq cmd failed (cmd=0x%x)\n", hdr->type);
        return false;
    }

    if (resp && respLen > 0)
        memcpy(resp, (uint8_t *)fCmdBuf + respOff, respLen);
    if (outFenceId)
        *outFenceId = fenceId;
    return true;
}

bool
IOVirtIOGPU::waitCursorQCompletionLocked(uint32_t timeoutMs)
{
    if (!fCursorQReady)
        return false;

    if (!fUseInterrupts || !fFenceLock)
        return fTransport.pollForCompletion(&fCursorQ, timeoutMs);

    uint64_t deadline = 0;
    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);

    while (true) {
        if (fTransport.hasCompleted(&fCursorQ)) {
            uint16_t usedId = 0;
            uint32_t usedLen = 0;
            fTransport.popUsed(&fCursorQ, &usedId, &usedLen);
            return true;
        }
        if (fStopping || mach_absolute_time() >= deadline)
            break;

        IOLockLock(fFenceLock);
        if (!fTransport.hasCompleted(&fCursorQ)) {
            fCursorQDone = false;
            uint64_t slice = 0;
            clock_interval_to_deadline(20, kMillisecondScale, &slice);
            if (slice > deadline)
                slice = deadline;
            IOLockSleepDeadline(fFenceLock, (void *)&fCursorQDone, slice, THREAD_UNINT);
        }
        IOLockUnlock(fFenceLock);
    }

    if (fTransport.hasCompleted(&fCursorQ)) {
        uint16_t usedId = 0;
        uint32_t usedLen = 0;
        fTransport.popUsed(&fCursorQ, &usedId, &usedLen);
        return true;
    }
    fCursorQ.stalled = true;
    return false;
}

bool
IOVirtIOGPU::sendCursorCmdLocked(const struct virtio_gpu_update_cursor *cmd)
{
    if (__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE) || fStopping ||
        !fCursorQReady || !fCursorCmdBuf)
        return false;

    memcpy(fCursorCmdBuf, cmd, sizeof(*cmd));

    VirtIOChainEntry entry;
    entry.addr     = fCursorCmdPhys;
    entry.len      = sizeof(*cmd);
    entry.write    = false;
    entry.indirect = false;

    fTransport.addDescChain(&fCursorQ, &entry, 1);
    fTransport.notify(&fCursorQ);

    if (!waitCursorQCompletionLocked(500)) {
        IOLog("IOVirtIOGPU: cursorq timeout (cmd=0x%x)\n", cmd->hdr.type);
        return false;
    }
    return true;
}

bool
IOVirtIOGPU::cmdGetDisplayInfoLocked(uint32_t *outWidth, uint32_t *outHeight)
{
    struct virtio_gpu_ctrl_hdr req;
    struct virtio_gpu_resp_display_info resp;
    bzero(&req, sizeof(req));
    req.type = VIRTIO_GPU_CMD_GET_DISPLAY_INFO;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    if (resp.hdr.type != VIRTIO_GPU_RESP_OK_DISPLAY_INFO)
        return false;

    for (uint32_t i = 0; i < fNumScanouts && i < VIRTIO_GPU_MAX_SCANOUTS; i++) {
        if (resp.pmodes[i].enabled &&
            resp.pmodes[i].r.width > 0 && resp.pmodes[i].r.height > 0) {
            if (outWidth)  *outWidth  = resp.pmodes[i].r.width;
            if (outHeight) *outHeight = resp.pmodes[i].r.height;
            return true;
        }
    }
    return false;
}

bool
IOVirtIOGPU::cmdGetEdidLocked(uint32_t scanout)
{
    struct virtio_gpu_get_edid req;
    struct virtio_gpu_resp_edid resp;
    bzero(&req, sizeof(req));
    req.hdr.type = VIRTIO_GPU_CMD_GET_EDID;
    req.scanout  = scanout;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    if (resp.hdr.type != VIRTIO_GPU_RESP_OK_EDID)
        return false;

    uint32_t len = resp.size;
    if (len > sizeof(fEdidData))
        len = sizeof(fEdidData);
    fEdidLen = len;
    if (len > 0)
        memcpy(fEdidData, resp.edid, len);
    return true;
}

bool
IOVirtIOGPU::cmdResourceCreate2DLocked(uint32_t resId, uint32_t fmt, uint32_t w, uint32_t h)
{
    struct virtio_gpu_resource_create_2d req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_CREATE_2D;
    req.resource_id = resId;
    req.format      = fmt;
    req.width       = w;
    req.height      = h;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdResourceUnrefLocked(uint32_t resId)
{
    struct virtio_gpu_resource_unref req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_UNREF;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.resource_id = resId;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdResourceAttachBackingLocked(uint32_t resId, uint64_t physAddr, uint32_t len)
{
    struct virtio_gpu_resource_attach_backing req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type     = VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING;
    req.resource_id  = resId;
    req.nr_entries   = 1;
    req.entry.addr   = physAddr;
    req.entry.length = len;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdResourceAttachBackingMemLocked(uint32_t resId, IOMemoryDescriptor *mem, uint64_t len)
{
    if (!mem || len == 0)
        return false;

    uint32_t segCount = countMemSegments(mem, len);
    if (segCount == 0)
        return false;

    if (segCount == 1) {
        IOByteCount segLen = 0;
        IOPhysicalAddress phys = mem->getPhysicalSegment(0, &segLen);
        if (phys == 0 || (uint64_t)segLen < len)
            return false;
        return cmdResourceAttachBackingLocked(resId, (uint64_t)phys, (uint32_t)len);
    }

    uint32_t entriesBytes = segCount * (uint32_t)sizeof(struct virtio_gpu_mem_entry);
    uint32_t reqLen = (uint32_t)sizeof(struct virtio_gpu_resource_attach_backing_hdr) + entriesBytes;

    // Fast path: fits in pre-allocated 16 KiB fCmdBuf
    uint32_t respOff = (reqLen + 63u) & ~63u;
    if (respOff + sizeof(struct virtio_gpu_ctrl_hdr) <= kCmdBufBytes) {
        struct virtio_gpu_resource_attach_backing_hdr *hdr =
            (struct virtio_gpu_resource_attach_backing_hdr *)fCmdBuf;
        bzero(hdr, sizeof(*hdr));
        hdr->hdr.type    = VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING;
        hdr->resource_id = resId;
        struct virtio_gpu_mem_entry *entries =
            (struct virtio_gpu_mem_entry *)((uint8_t *)fCmdBuf + sizeof(*hdr));
        uint32_t filled = fillMemEntries(mem, len, entries, segCount);
        if (filled == 0)
            return false;
        hdr->nr_entries = filled;
        uint32_t actualReqLen = (uint32_t)sizeof(*hdr) + filled * (uint32_t)sizeof(*entries);
        bzero((uint8_t *)fCmdBuf + respOff, sizeof(struct virtio_gpu_ctrl_hdr));

        VirtIOChainEntry chain[2];
        chain[0].addr     = fCmdPhys;
        chain[0].len      = actualReqLen;
        chain[0].write    = false;
        chain[0].indirect = false;
        chain[1].addr     = fCmdPhys + respOff;
        chain[1].len      = sizeof(struct virtio_gpu_ctrl_hdr);
        chain[1].write    = true;
        chain[1].indirect = false;

        if (!submitControlChainLocked(chain, 2, 0, 2000))
            return false;
        struct virtio_gpu_ctrl_hdr *resp = (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + respOff);
        return resp->type == VIRTIO_GPU_RESP_OK_NODATA;
    }

    // Large scatter-gather list: allocate temporary contiguous DMA buffer for mem entries
    uint64_t tmpBytes = roundUpPage((uint64_t)entriesBytes);
    IOBufferMemoryDescriptor *tmpMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionOut | kIOMemoryPhysicallyContiguous, (vm_size_t)tmpBytes, 4096);
    if (!tmpMem || tmpMem->prepare() != kIOReturnSuccess) {
        if (tmpMem) tmpMem->release();
        return false;
    }

    struct virtio_gpu_mem_entry *entries = (struct virtio_gpu_mem_entry *)tmpMem->getBytesNoCopy();
    uint32_t filled = fillMemEntries(mem, len, entries, segCount);
    if (filled == 0) {
        tmpMem->complete();
        tmpMem->release();
        return false;
    }

    struct virtio_gpu_resource_attach_backing_hdr *hdr =
        (struct virtio_gpu_resource_attach_backing_hdr *)fCmdBuf;
    bzero(hdr, sizeof(*hdr));
    hdr->hdr.type    = VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING;
    hdr->resource_id = resId;
    hdr->nr_entries  = filled;
    bzero((uint8_t *)fCmdBuf + 64, sizeof(struct virtio_gpu_ctrl_hdr));

    VirtIOChainEntry chain[3];
    chain[0].addr     = fCmdPhys;
    chain[0].len      = sizeof(*hdr);
    chain[0].write    = false;
    chain[0].indirect = false;
    chain[1].addr     = (uint64_t)tmpMem->getPhysicalAddress();
    chain[1].len      = filled * (uint32_t)sizeof(struct virtio_gpu_mem_entry);
    chain[1].write    = false;
    chain[1].indirect = false;
    chain[2].addr     = fCmdPhys + 64;
    chain[2].len      = sizeof(struct virtio_gpu_ctrl_hdr);
    chain[2].write    = true;
    chain[2].indirect = false;

    bool ok = submitControlChainLocked(chain, 3, 0, 2000);
    struct virtio_gpu_ctrl_hdr *resp = (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + 64);
    bool respOk = ok && (resp->type == VIRTIO_GPU_RESP_OK_NODATA);

    tmpMem->complete();
    tmpMem->release();
    return respOk;
}

bool
IOVirtIOGPU::cmdResourceDetachBackingLocked(uint32_t resId)
{
    struct virtio_gpu_resource_detach_backing req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_DETACH_BACKING;
    req.resource_id = resId;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdSetScanoutLocked(uint32_t scanoutId, uint32_t resId, uint32_t w, uint32_t h)
{
    struct virtio_gpu_set_scanout req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_SET_SCANOUT;
    req.r.x         = 0;
    req.r.y         = 0;
    req.r.width     = w;
    req.r.height    = h;
    req.scanout_id  = scanoutId;
    req.resource_id = resId;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdTransferToHost2DLocked(uint32_t resId, uint32_t x, uint32_t y,
                                       uint32_t w, uint32_t h, uint64_t offset)
{
    struct virtio_gpu_transfer_to_host_2d req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D;
    req.r.x         = x;
    req.r.y         = y;
    req.r.width     = w;
    req.r.height    = h;
    req.offset      = offset;
    req.resource_id = resId;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdResourceFlushLocked(uint32_t resId, uint32_t x, uint32_t y,
                                    uint32_t w, uint32_t h)
{
    struct virtio_gpu_resource_flush req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_FLUSH;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.r.x         = x;
    req.r.y         = y;
    req.r.width     = w;
    req.r.height    = h;
    req.resource_id = resId;

    if (!sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return resp.type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::cmdTransferAndFlush2DLocked(uint32_t resId, uint32_t x, uint32_t y,
                                         uint32_t w, uint32_t h, uint64_t offset)
{
    if (!fControlQReady || !fCmdBuf || fControlQ.queueSize < 4) {
        return cmdTransferToHost2DLocked(resId, x, y, w, h, offset) &&
               cmdResourceFlushLocked(resId, x, y, w, h);
    }

    // Batch TRANSFER_TO_HOST_2D + RESOURCE_FLUSH into one controlq kick so
    // each dirty-rect flush takes a single VM-exit / IRQ round-trip.
    static const uint32_t kSlot1ReqOff  = 0;
    static const uint32_t kSlot1RespOff = 64;
    static const uint32_t kSlot2ReqOff  = 128;
    static const uint32_t kSlot2RespOff = 192;

    uint8_t *buf = static_cast<uint8_t *>(fCmdBuf);
    struct virtio_gpu_transfer_to_host_2d *xfer =
        reinterpret_cast<struct virtio_gpu_transfer_to_host_2d *>(buf + kSlot1ReqOff);
    struct virtio_gpu_ctrl_hdr *xferResp =
        reinterpret_cast<struct virtio_gpu_ctrl_hdr *>(buf + kSlot1RespOff);
    struct virtio_gpu_resource_flush *flush =
        reinterpret_cast<struct virtio_gpu_resource_flush *>(buf + kSlot2ReqOff);
    struct virtio_gpu_ctrl_hdr *flushResp =
        reinterpret_cast<struct virtio_gpu_ctrl_hdr *>(buf + kSlot2RespOff);

    bzero(buf, 256);
    xfer->hdr.type    = VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D;
    xfer->r.x         = x;
    xfer->r.y         = y;
    xfer->r.width     = w;
    xfer->r.height    = h;
    xfer->offset      = offset;
    xfer->resource_id = resId;

    uint64_t fenceId = fNextFenceId++;
    flush->hdr.type     = VIRTIO_GPU_CMD_RESOURCE_FLUSH;
    flush->hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
    flush->hdr.fence_id = fenceId;
    flush->r.x          = x;
    flush->r.y          = y;
    flush->r.width      = w;
    flush->r.height     = h;
    flush->resource_id  = resId;

    VirtIOChainEntry chain1[2] = {
        { fCmdPhys + kSlot1ReqOff,  sizeof(*xfer),      false, false },
        { fCmdPhys + kSlot1RespOff, sizeof(*xferResp),  true,  false },
    };
    VirtIOChainEntry chain2[2] = {
        { fCmdPhys + kSlot2ReqOff,  sizeof(*flush),     false, false },
        { fCmdPhys + kSlot2RespOff, sizeof(*flushResp), true,  false },
    };

    if (__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE) || fStopping)
        return false;

    fTransport.addDescChain(&fControlQ, chain1, 2);
    fTransport.addDescChain(&fControlQ, chain2, 2);
    fTransport.notify(&fControlQ);

    if (!waitControlQCompletionLocked(2000) || !waitControlQCompletionLocked(2000)) {
        fTimeoutCount++;
        fConsecutiveTimeouts++;
        bool devOk = fTransport.isDeviceOk();
        IOLog("IOVirtIOGPU: batched flush timeout (fence=%llu consec=%u devOk=%d recovering=%d)\n",
              (unsigned long long)fenceId, fConsecutiveTimeouts,
              devOk ? 1 : 0, fRecovering ? 1 : 0);
        if (!fRecovering && (!devOk || fConsecutiveTimeouts >= kTimeoutRecoveryThreshold))
            recoverFromTimeoutLocked(!devOk ? "device_needs_reset" : "batched_flush_timeout");
        return false;
    }

    fConsecutiveTimeouts = 0;

    if (fFenceLock) {
        IOLockLock(fFenceLock);
        if (fenceId > fCompletedFenceId)
            fCompletedFenceId = fenceId;
        IOLockWakeup(fFenceLock, (void *)&fCompletedFenceId, false);
        IOLockUnlock(fFenceLock);
    }

    return xferResp->type == VIRTIO_GPU_RESP_OK_NODATA &&
           flushResp->type == VIRTIO_GPU_RESP_OK_NODATA;
}

bool
IOVirtIOGPU::allocateBackingBuffer(uint64_t sizeBytes,
                                   IOBufferMemoryDescriptor **outMem,
                                   void **outPtr, uint64_t *outPhys,
                                   bool *outContiguous)
{
    uint64_t aligned = roundUpPage(sizeBytes);
    IOBufferMemoryDescriptor *mem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        (vm_size_t)aligned, 16384);
    bool contig = false;
    uint64_t phys = 0;

    if (mem && mem->prepare() == kIOReturnSuccess) {
        IOByteCount segLen = 0;
        phys = (uint64_t)mem->getPhysicalSegment(0, &segLen);
        if (phys != 0 && (uint64_t)segLen >= aligned) {
            contig = true;
        } else {
            mem->complete();
            mem->release();
            mem = NULL;
        }
    } else if (mem) {
        mem->release();
        mem = NULL;
    }

    if (!mem) {
        // Fallback to non-contiguous kernel-user-shared buffer (attached via SG mem_entries)
        mem = IOBufferMemoryDescriptor::inTaskWithOptions(
            kernel_task, kIOMemoryKernelUserShared | kIODirectionOutIn,
            (vm_size_t)aligned);
        if (!mem || mem->prepare() != kIOReturnSuccess) {
            if (mem) mem->release();
            return false;
        }
        IOByteCount segLen = 0;
        phys = (uint64_t)mem->getPhysicalSegment(0, &segLen);
        contig = (phys != 0 && (uint64_t)segLen >= aligned);
    }

    void *ptr = mem->getBytesNoCopy();
    if (!ptr) {
        mem->complete();
        mem->release();
        return false;
    }
    bzero(ptr, (size_t)aligned);

    *outMem        = mem;
    *outPtr        = ptr;
    *outPhys       = phys;
    *outContiguous = contig;
    return true;
}

bool
IOVirtIOGPU::setupScanoutLocked(uint32_t w, uint32_t h)
{
    uint64_t bytes = (uint64_t)w * (uint64_t)h * 4ULL;
    if (w < 320 || h < 200 || w > kMaxWidth || h > kMaxHeight || bytes > fBackingSize || !fBackingMem)
        return false;

    uint32_t newId = fNextResourceId++;
    if (!cmdResourceCreate2DLocked(newId, VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM, w, h))
        return false;

    bool attached = false;
    if (fBackingContiguous && fBackingPhys != 0) {
        attached = cmdResourceAttachBackingLocked(newId, fBackingPhys, (uint32_t)bytes);
    } else {
        attached = cmdResourceAttachBackingMemLocked(newId, fBackingMem, bytes);
    }
    if (!attached) {
        cmdResourceUnrefLocked(newId);
        return false;
    }

    if (!cmdSetScanoutLocked(0, newId, w, h)) {
        cmdResourceDetachBackingLocked(newId);
        cmdResourceUnrefLocked(newId);
        return false;
    }

    uint32_t oldId = fScanoutResId;
    fScanoutResId  = newId;
    fWidth         = w;
    fHeight        = h;
    fPitch         = w * 4;

    if (oldId != 0) {
        cmdResourceDetachBackingLocked(oldId);
        cmdResourceUnrefLocked(oldId);
    }

    cmdTransferToHost2DLocked(newId, 0, 0, w, h, 0);
    cmdResourceFlushLocked(newId, 0, 0, w, h);
    return true;
}

static inline bool
pointInCursorArrowPoly(int32_t px, int32_t py)
{
    /* Classic Harmony pointer arrow polygon scaled x16 (fits in 24x32 box, tip at (2,2)).
     * Vertices in 16x subpixel coordinates:
     *   (32, 32) -> (32, 416) -> (120, 328) -> (192, 464) -> (248, 436)
     *   -> (176, 304) -> (288, 304) -> close
     */
    static const int32_t vx[7] = {  32,  32, 120, 192, 248, 176, 288 };
    static const int32_t vy[7] = {  32, 416, 328, 464, 436, 304, 304 };
    bool inside = false;
    for (int i = 0, j = 6; i < 7; j = i++) {
        int32_t yi = vy[i], yj = vy[j];
        int32_t xi = vx[i], xj = vx[j];
        if (((yi > py) != (yj > py))) {
            int64_t lhs = (int64_t)(px - xi) * (int64_t)(yj - yi);
            int64_t rhs = (int64_t)(xj - xi) * (int64_t)(py - yi);
            bool cond = (yj > yi) ? (lhs < rhs) : (lhs > rhs);
            if (cond)
                inside = !inside;
        }
    }
    return inside;
}

static void
renderDefaultHarmonyCursor(uint32_t *px, uint32_t stridePx)
{
    /* Pure-integer 4x4 supersampled default pointer arrow with crisp white halo
     * outline (#FFFFFF), deep basalt-obsidian fill (#141716), and subtle soft drop
     * shadow in premultiplied/straight B8G8R8A8_UNORM. SkyLightServer overrides this
     * with scale-matched 1x (32x32) or 2x (64x64) Harmony cursors on startup. */
    uint8_t fillCov[40][40];
    bzero(fillCov, sizeof(fillCov));

    for (int y = 0; y < 36; y++) {
        for (int x = 0; x < 30; x++) {
            int hits = 0;
            for (int sy = 0; sy < 4; sy++) {
                int32_t py = y * 16 + sy * 4 + 2;
                for (int sx = 0; sx < 4; sx++) {
                    int32_t px16 = x * 16 + sx * 4 + 2;
                    if (pointInCursorArrowPoly(px16, py))
                        hits++;
                }
            }
            fillCov[y][x] = (uint8_t)((hits * 255 + 8) / 16);
        }
    }

    for (int y = 0; y < 38; y++) {
        for (int x = 0; x < 32; x++) {
            int maxNb = 0;
            for (int dy = -1; dy <= 1; dy++) {
                int ny = y + dy;
                if (ny < 0 || ny >= 36) continue;
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = x + dx;
                    if (nx < 0 || nx >= 30) continue;
                    int c = fillCov[ny][nx];
                    if (dx != 0 && dy != 0)
                        c = (c * 180) / 255;
                    if (c > maxNb)
                        maxNb = c;
                }
            }

            /* Subtle offset drop shadow (+1, +2) */
            int sh = 0;
            if (y >= 2 && x >= 1 && y - 2 < 36 && x - 1 < 30)
                sh = (fillCov[y - 2][x - 1] * 85) / 255;

            int fc = (y < 36 && x < 30) ? fillCov[y][x] : 0;
            int outAlpha = maxNb;
            if (fc > outAlpha) outAlpha = fc;

            /* Composite shadow -> white outline (#F8F8F6) -> dark fill (#141716) */
            int r = 0, g = 0, b = 0, a = sh;
            if (outAlpha > 0) {
                int inv = 255 - outAlpha;
                r = (248 * outAlpha + r * inv) / 255;
                g = (248 * outAlpha + g * inv) / 255;
                b = (246 * outAlpha + b * inv) / 255;
                a = outAlpha + (a * inv) / 255;
            }
            if (fc > 0) {
                int inv = 255 - fc;
                r = (20 * fc + r * inv) / 255;
                g = (23 * fc + g * inv) / 255;
                b = (22 * fc + b * inv) / 255;
                a = fc + (a * inv) / 255;
            }
            if (a > 255) a = 255;
            if (a > 0) {
                px[(uint32_t)y * stridePx + (uint32_t)x] =
                    ((uint32_t)a << 24) | ((uint32_t)r << 16) |
                    ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
}

bool
IOVirtIOGPU::setupCursorResourceLocked()
{
    const uint32_t cursorBytes = kCursorDim * kCursorDim * 4;
    fCursorPixelsMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, cursorBytes, 4096);
    if (!fCursorPixelsMem || fCursorPixelsMem->prepare() != kIOReturnSuccess)
        return false;

    fCursorPixelsPtr  = fCursorPixelsMem->getBytesNoCopy();
    fCursorPixelsPhys = (uint64_t)fCursorPixelsMem->getPhysicalAddress();
    bzero(fCursorPixelsPtr, cursorBytes);

    renderDefaultHarmonyCursor((uint32_t *)fCursorPixelsPtr, kCursorDim);

    uint32_t resId = fNextResourceId++;
    if (!cmdResourceCreate2DLocked(resId, VIRTIO_GPU_FORMAT_B8G8R8A8_UNORM,
                                   kCursorDim, kCursorDim))
        return false;
    if (!cmdResourceAttachBackingLocked(resId, fCursorPixelsPhys, cursorBytes)) {
        cmdResourceUnrefLocked(resId);
        return false;
    }
    if (!cmdTransferToHost2DLocked(resId, 0, 0, kCursorDim, kCursorDim, 0)) {
        cmdResourceDetachBackingLocked(resId);
        cmdResourceUnrefLocked(resId);
        return false;
    }

    fCursorResId = resId;
    return true;
}

void
IOVirtIOGPU::publishConsoleGeometry(uint32_t w, uint32_t h)
{
    IOPlatformExpert *pe = getPlatform();
    if (!pe || fBackingPhys == 0)
        return;

    PE_Video consoleInfo;
    bzero(&consoleInfo, sizeof(consoleInfo));
    consoleInfo.v_baseAddr = (unsigned long)(fBackingPhys | 1ULL);
    consoleInfo.v_width    = w;
    consoleInfo.v_height   = h;
    consoleInfo.v_depth    = 32;
    consoleInfo.v_rowBytes = w * 4;
    consoleInfo.v_display  = GRAPHICS_MODE;
    consoleInfo.v_offset   = 0;
    consoleInfo.v_length   = 0;
    consoleInfo.v_rotate   = 0;
    consoleInfo.v_scale    = (w >= 2560 && h >= 1600) ? kPEScaleFactor2x : kPEScaleFactor1x;

    pe->setConsoleInfo(&consoleInfo, kPEAcquireScreen);
    pe->setConsoleInfo(&consoleInfo, kPEGraphicsMode);
    pe->setConsoleInfo(&consoleInfo, kPEEnableScreen);
}

void
IOVirtIOGPU::populateModeTable(uint32_t nativeW, uint32_t nativeH)
{
    static const VirtIOGPUMode kStandardModes[] = {
        { 1280,  800 },
        { 1920, 1080 },
        { 2560, 1600 },
        { 3840, 2160 },
        { 1024,  768 },
        {  800,  600 },
    };

    fModeCount = 0;
    fModes[fModeCount].width  = nativeW;
    fModes[fModeCount].height = nativeH;
    fModeCount++;

    for (unsigned i = 0; i < sizeof(kStandardModes) / sizeof(kStandardModes[0]); i++) {
        if (fModeCount >= kMaxModes)
            break;
        bool dup = false;
        for (uint32_t j = 0; j < fModeCount; j++) {
            if (fModes[j].width == kStandardModes[i].width &&
                fModes[j].height == kStandardModes[i].height) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            fModes[fModeCount++] = kStandardModes[i];
        }
    }
    fCurrentModeId = 1;
}

uint64_t
IOVirtIOGPU::computeFrameHash() const
{
    if (!fBackingPtr || fWidth == 0 || fHeight == 0)
        return 0;

    const uint64_t *p = (const uint64_t *)fBackingPtr;
    uint64_t totalQwords = ((uint64_t)fWidth * (uint64_t)fHeight * 4ULL) / 8ULL;
    // Sample every 16th qword (128 bytes) for fast, low-overhead dirty detection
    uint64_t h = 0xcbf29ce484222325ULL;
    for (uint64_t i = 0; i < totalQwords; i += 16) {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    if (totalQwords > 0) {
        h ^= p[totalQwords - 1];
        h *= 0x100000001b3ULL;
    }
    return h;
}

void
IOVirtIOGPU::refreshTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    (void)sender;
    IOVirtIOGPU *self = OSDynamicCast(IOVirtIOGPU, owner);
    if (self)
        self->onRefreshTick();
}

IOReturn
IOVirtIOGPU::setRefreshSuppressedAction(OSObject *owner, void *arg0,
                                        void *arg1, void *arg2, void *arg3)
{
    (void)arg3;
    IOVirtIOGPU *self = OSDynamicCast(IOVirtIOGPU, owner);
    if (!self || self->fStopping)
        return kIOReturnNotReady;

    void *ownerClient = arg0;
    bool suppress = (arg1 != NULL);
    bool *outPrev = static_cast<bool *>(arg2);
    bool prev = self->fRefreshSuppressed;

    if (outPrev)
        *outPrev = prev;

    if (prev && self->fRefreshOwner != NULL && self->fRefreshOwner != ownerClient)
        return kIOReturnExclusiveAccess;

    __atomic_store_n(&self->fRefreshSuppressed, suppress, __ATOMIC_RELEASE);
    self->fRefreshOwner = suppress ? ownerClient : NULL;

    if (self->fRefreshTimer && !self->fStopping) {
        if (suppress) {
            self->fRefreshForceFlush = false;
            self->fRefreshTimer->cancelTimeout();
        } else if (prev) {
            // Force one immediate publish on the next tick so any /dev/fb
            // writes made during or right after suppression become visible.
            self->fRefreshForceFlush = true;
            self->fRefreshTimer->setTimeoutMS(kFlushPeriodMs);
        }
    }
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::syncFrameHashAction(OSObject *owner, void *arg0,
                                 void *arg1, void *arg2, void *arg3)
{
    (void)arg0;
    (void)arg1;
    (void)arg2;
    (void)arg3;
    IOVirtIOGPU *self = OSDynamicCast(IOVirtIOGPU, owner);
    if (!self || self->fStopping || self->fRefreshSuppressed)
        return kIOReturnSuccess;
    self->fLastFrameHash = self->computeFrameHash();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::stopRefreshTimerAction(OSObject *owner, void *arg0,
                                    void *arg1, void *arg2, void *arg3)
{
    (void)arg0;
    (void)arg1;
    (void)arg2;
    (void)arg3;
    IOVirtIOGPU *self = OSDynamicCast(IOVirtIOGPU, owner);
    if (!self)
        return kIOReturnBadArgument;
    self->fStopping = true;
    __atomic_store_n(&self->fRefreshSuppressed, false, __ATOMIC_RELEASE);
    self->fRefreshForceFlush = false;
    self->fRefreshOwner = NULL;
    if (self->fRefreshTimer)
        self->fRefreshTimer->cancelTimeout();
    return kIOReturnSuccess;
}

void
IOVirtIOGPU::onRefreshTick()
{
    if (fStopping || fRefreshSuppressed)
        return;

    uint64_t h = computeFrameHash();
    if (fRefreshForceFlush || h != fLastFrameHash) {
        fRefreshForceFlush = false;
        fLastFrameHash = h;
        flushRect(0, 0, fWidth, fHeight);
    }

    if (fRefreshTimer && !fStopping && !fRefreshSuppressed)
        fRefreshTimer->setTimeoutMS(kFlushPeriodMs);
}

// ============================================================================
// Resource tracking helpers (caller holds fCmdLock)
// ============================================================================

VirtIOGPUResourceEntry *
IOVirtIOGPU::findResourceLocked(uint32_t resId)
{
    if (!fResources || resId == 0)
        return NULL;
    for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
        if (fResources[i].inUse && fResources[i].resId == resId)
            return &fResources[i];
    }
    return NULL;
}

VirtIOGPUResourceEntry *
IOVirtIOGPU::allocResourceSlotLocked()
{
    if (!fResources)
        return NULL;
    for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
        if (!fResources[i].inUse)
            return &fResources[i];
    }
    return NULL;
}

void
IOVirtIOGPU::destroyResourceEntryLocked(VirtIOGPUResourceEntry *entry)
{
    if (!entry || !entry->inUse)
        return;

    if (entry->mapped && fHasResourceBlob && fHasShm) {
        struct virtio_gpu_resource_unmap_blob req;
        struct virtio_gpu_ctrl_hdr resp;
        bzero(&req, sizeof(req));
        req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_UNMAP_BLOB;
        /* Do not set VIRTIO_GPU_FLAG_FENCE: QEMU suspends UNMAP_BLOB on cmdq
         * while RCU unmaps hostmem, and FENCE moves it to fenceq without a
         * virglrenderer fence, causing an unconditional 2000ms timeout. */
        req.hdr.flags   = 0;
        req.resource_id = entry->resId;
        sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
        entry->mapped    = false;
        entry->shmOffset = 0;
    }

    if (entry->attachedCtxId != 0 && fHasVirgl) {
        struct virtio_gpu_ctx_resource req;
        struct virtio_gpu_ctrl_hdr resp;
        bzero(&req, sizeof(req));
        req.hdr.type    = VIRTIO_GPU_CMD_CTX_DETACH_RESOURCE;
        req.hdr.ctx_id  = entry->attachedCtxId;
        req.resource_id = entry->resId;
        sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
        entry->attachedCtxId = 0;
    }

    cmdResourceUnrefLocked(entry->resId);

    if (entry->backingMem) {
        entry->backingMem->complete();
        entry->backingMem->release();
        entry->backingMem = NULL;
    }
    if (entry->gpuBuf) {
        entry->gpuBuf->release();
        entry->gpuBuf = NULL;
    }

    bzero(entry, sizeof(*entry));
    if (fActiveResources > 0)
        fActiveResources--;
}

// ============================================================================
// Public driver operations (mode switch, flush, cursor, 3D/blob/fence)
// ============================================================================

IOReturn
IOVirtIOGPU::switchResolution(uint32_t width, uint32_t height)
{
    if (!fCmdLock || width < 320 || height < 200 || width > kMaxWidth || height > kMaxHeight)
        return kIOReturnBadArgument;

    uint64_t needed = roundUpPage((uint64_t)width * (uint64_t)height * 4ULL);
    IOBufferMemoryDescriptor *oldMemToRelease = NULL;

    IOLockLock(fCmdLock);
    if (needed > fBackingSize) {
        IOBufferMemoryDescriptor *newMem = NULL;
        void *newPtr = NULL;
        uint64_t newPhys = 0;
        bool newContig = false;
        if (!allocateBackingBuffer(needed, &newMem, &newPtr, &newPhys, &newContig)) {
            IOLockUnlock(fCmdLock);
            IOLog("IOVirtIOGPU: dynamic backing alloc failed for %ux%u (%llu bytes)\n",
                  width, height, (unsigned long long)needed);
            return kIOReturnNoMemory;
        }

        // Preserve old backing until setupScanoutLocked succeeds
        IOBufferMemoryDescriptor *savedMem = fBackingMem;
        void     *savedPtr    = fBackingPtr;
        uint64_t  savedPhys   = fBackingPhys;
        uint64_t  savedSize   = fBackingSize;
        bool      savedContig = fBackingContiguous;

        fBackingMem        = newMem;
        fBackingPtr        = newPtr;
        fBackingPhys       = newPhys;
        fBackingSize       = needed;
        fBackingContiguous = newContig;

        if (!setupScanoutLocked(width, height)) {
            fBackingMem        = savedMem;
            fBackingPtr        = savedPtr;
            fBackingPhys       = savedPhys;
            fBackingSize       = savedSize;
            fBackingContiguous = savedContig;
            IOLockUnlock(fCmdLock);
            newMem->complete();
            newMem->release();
            return kIOReturnIOError;
        }
        oldMemToRelease = savedMem;
    } else {
        if (!setupScanoutLocked(width, height)) {
            IOLockUnlock(fCmdLock);
            return kIOReturnIOError;
        }
    }
    IOLockUnlock(fCmdLock);

    if (oldMemToRelease) {
        // Retain retired backing buffers until driver free() so existing /dev/fb
        // userspace mappings (e.g. SkyLightServer) never hit freed physical pages.
        IOLockLock(fCmdLock);
        if (fRetiredBackingCount < kMaxRetiredBackings) {
            fRetiredBackings[fRetiredBackingCount++] = oldMemToRelease;
        }
        IOLockUnlock(fCmdLock);
    }

    // Update current mode ID if it matches a table entry
    for (uint32_t i = 0; i < fModeCount; i++) {
        if (fModes[i].width == width && fModes[i].height == height) {
            fCurrentModeId = i + 1;
            break;
        }
    }

    publishConsoleGeometry(width, height);
    setProperty("VirtIOGPUWidth", (uint64_t)fWidth, 32);
    setProperty("VirtIOGPUHeight", (uint64_t)fHeight, 32);
    setProperty("VirtIOGPUStride", (uint64_t)fPitch, 32);
    setProperty("VirtIOGPUBackingSize", fBackingSize, 64);
    if (!fStopping && fRefreshLoop && !fRefreshLoop->inGate())
        fRefreshLoop->runAction(syncFrameHashAction, this);

    IOLog("IOVirtIOGPU: switched resolution to %ux%u@32 (res=%u backing=%lluB contig=%d)\n",
          fWidth, fHeight, fScanoutResId,
          (unsigned long long)fBackingSize, fBackingContiguous ? 1 : 0);
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::flushRect(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    if (!fCmdLock || fScanoutResId == 0)
        return kIOReturnNotReady;

    if (width == 0 || height == 0) {
        x = 0;
        y = 0;
        width = fWidth;
        height = fHeight;
    }
    if (x >= fWidth || y >= fHeight)
        return kIOReturnBadArgument;
    if (x + width > fWidth)
        width = fWidth - x;
    if (y + height > fHeight)
        height = fHeight - y;

    uint64_t offset = ((uint64_t)y * (uint64_t)fWidth + (uint64_t)x) * 4ULL;

    IOLockLock(fCmdLock);
    bool ok = cmdTransferAndFlush2DLocked(fScanoutResId, x, y, width, height, offset);
    IOLockUnlock(fCmdLock);

    if (ok && !fStopping &&
        !__atomic_load_n(&fRefreshSuppressed, __ATOMIC_ACQUIRE) &&
        fRefreshLoop && !fRefreshLoop->inGate())
        fRefreshLoop->runAction(syncFrameHashAction, this);
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::updateHardwareCursor(uint32_t x, uint32_t y,
                                  uint32_t hotX, uint32_t hotY, bool visible)
{
    if (!fCursorLock || !fCursorQReady)
        return kIOReturnNotReady;

    struct virtio_gpu_update_cursor cmd;
    bzero(&cmd, sizeof(cmd));
    cmd.hdr.type       = VIRTIO_GPU_CMD_UPDATE_CURSOR;
    cmd.pos.scanout_id = 0;
    cmd.pos.x          = x;
    cmd.pos.y          = y;
    cmd.resource_id    = visible ? fCursorResId : 0;
    cmd.hot_x          = hotX;
    cmd.hot_y          = hotY;

    // Uses dedicated fCursorLock & fCursorQ: never touches controlq or triggers 2D flushes
    IOLockLock(fCursorLock);
    bool ok = sendCursorCmdLocked(&cmd);
    bool needRecover = false;
    if (ok) {
        fCursorTimeouts = 0;
    } else if (!fStopping && !__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE)) {
        fCursorTimeouts++;
        if (!fTransport.isDeviceOk() || fCursorTimeouts >= kTimeoutRecoveryThreshold) {
            fCursorTimeouts = 0;
            needRecover = true;
        }
    }
    IOLockUnlock(fCursorLock);
    if (needRecover && fCmdLock) {
        IOLockLock(fCmdLock);
        recoverFromTimeoutLocked("cursorq_timeout");
        IOLockUnlock(fCmdLock);
    }
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::moveHardwareCursor(uint32_t x, uint32_t y)
{
    if (!fCursorLock || !fCursorQReady)
        return kIOReturnNotReady;

    struct virtio_gpu_update_cursor cmd;
    bzero(&cmd, sizeof(cmd));
    cmd.hdr.type       = VIRTIO_GPU_CMD_MOVE_CURSOR;
    cmd.pos.scanout_id = 0;
    cmd.pos.x          = x;
    cmd.pos.y          = y;
    cmd.resource_id    = fCursorResId;

    IOLockLock(fCursorLock);
    bool ok = sendCursorCmdLocked(&cmd);
    bool needRecover = false;
    if (ok) {
        fCursorTimeouts = 0;
    } else if (!fStopping && !__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE)) {
        fCursorTimeouts++;
        if (!fTransport.isDeviceOk() || fCursorTimeouts >= kTimeoutRecoveryThreshold) {
            fCursorTimeouts = 0;
            needRecover = true;
        }
    }
    IOLockUnlock(fCursorLock);
    if (needRecover && fCmdLock) {
        IOLockLock(fCmdLock);
        recoverFromTimeoutLocked("cursorq_move_timeout");
        IOLockUnlock(fCmdLock);
    }
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::setHardwareCursorImage(const void *pixels, uint32_t size,
                                    uint32_t width, uint32_t height)
{
    if (!fCmdLock || !fCursorPixelsPtr || fCursorResId == 0)
        return kIOReturnNotReady;
    if (!pixels || width == 0 || height == 0 || width > kCursorDim || height > kCursorDim)
        return kIOReturnBadArgument;
    uint32_t need = width * height * 4u;
    if (size < need)
        return kIOReturnBadArgument;

    const uint32_t cursorBytes = kCursorDim * kCursorDim * 4u;
    IOLockLock(fCmdLock);
    bzero(fCursorPixelsPtr, cursorBytes);
    const uint8_t *src = (const uint8_t *)pixels;
    uint8_t *dst = (uint8_t *)fCursorPixelsPtr;
    for (uint32_t row = 0; row < height; row++) {
        memcpy(dst + row * (kCursorDim * 4u), src + row * (width * 4u), width * 4u);
    }
    bool ok = cmdTransferToHost2DLocked(fCursorResId, 0, 0, kCursorDim, kCursorDim, 0);
    IOLockUnlock(fCmdLock);
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::setHardwareCursorImageDescriptor(IOMemoryDescriptor *desc,
                                              uint32_t width, uint32_t height)
{
    if (!fCmdLock || !fCursorPixelsPtr || fCursorResId == 0)
        return kIOReturnNotReady;
    if (!desc || width == 0 || height == 0 || width > kCursorDim || height > kCursorDim)
        return kIOReturnBadArgument;
    uint32_t need = width * height * 4u;
    if ((uint64_t)desc->getLength() < (uint64_t)need)
        return kIOReturnBadArgument;

    if (desc->prepare(kIODirectionOut) != kIOReturnSuccess)
        return kIOReturnVMError;

    const uint32_t cursorBytes = kCursorDim * kCursorDim * 4u;
    IOLockLock(fCmdLock);
    bzero(fCursorPixelsPtr, cursorBytes);
    uint8_t *dst = (uint8_t *)fCursorPixelsPtr;
    bool readOk = true;
    if (width == kCursorDim && height == kCursorDim) {
        readOk = (desc->readBytes(0, dst, need) == need);
    } else {
        for (uint32_t row = 0; row < height; row++) {
            if (desc->readBytes((IOByteCount)(row * width * 4u),
                                dst + row * (kCursorDim * 4u),
                                (IOByteCount)(width * 4u)) != (IOByteCount)(width * 4u)) {
                readOk = false;
                break;
            }
        }
    }
    bool ok = readOk && cmdTransferToHost2DLocked(fCursorResId, 0, 0, kCursorDim, kCursorDim, 0);
    IOLockUnlock(fCmdLock);
    desc->complete(kIODirectionOut);
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::getCapsetInfo(uint32_t capsetIndex, uint32_t *outId,
                           uint32_t *outMaxVersion, uint32_t *outMaxSize)
{
    if (!fHasVirgl || !fCmdLock || capsetIndex >= fNumCapsets)
        return kIOReturnUnsupported;

    struct virtio_gpu_get_capset_info req;
    struct virtio_gpu_resp_capset_info resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type     = VIRTIO_GPU_CMD_GET_CAPSET_INFO;
    req.capset_index = capsetIndex;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    IOLockUnlock(fCmdLock);
    if (!ok || resp.hdr.type != VIRTIO_GPU_RESP_OK_CAPSET_INFO)
        return kIOReturnIOError;

    if (outId)         *outId         = resp.capset_id;
    if (outMaxVersion) *outMaxVersion = resp.capset_max_version;
    if (outMaxSize)    *outMaxSize    = resp.capset_max_size;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::getCapset(uint32_t capsetId, uint32_t capsetVersion,
                       void *outBuf, uint32_t *inOutSize)
{
    if (!fHasVirgl || !fCmdLock || fNumCapsets == 0)
        return kIOReturnUnsupported;
    if (!outBuf || !inOutSize || *inOutSize == 0)
        return kIOReturnBadArgument;

    uint32_t payloadCap = *inOutSize;
    if (payloadCap > 8192)
        payloadCap = 8192;
    uint32_t respTotal = (uint32_t)sizeof(struct virtio_gpu_resp_capset) + payloadCap;

    struct virtio_gpu_get_capset req;
    bzero(&req, sizeof(req));
    req.hdr.type       = VIRTIO_GPU_CMD_GET_CAPSET;
    req.capset_id      = capsetId;
    req.capset_version = capsetVersion;

    IOLockLock(fCmdLock);
    uint32_t respOff = 64;
    if (respOff + respTotal > kCmdBufBytes) {
        IOLockUnlock(fCmdLock);
        return kIOReturnBadArgument;
    }

    memcpy(fCmdBuf, &req, sizeof(req));
    bzero((uint8_t *)fCmdBuf + respOff, respTotal);

    VirtIOChainEntry chain[2];
    chain[0].addr     = fCmdPhys;
    chain[0].len      = sizeof(req);
    chain[0].write    = false;
    chain[0].indirect = false;
    chain[1].addr     = fCmdPhys + respOff;
    chain[1].len      = respTotal;
    chain[1].write    = true;
    chain[1].indirect = false;

    bool ok = submitControlChainLocked(chain, 2, 0, 2000);
    struct virtio_gpu_resp_capset *resp =
        (struct virtio_gpu_resp_capset *)((uint8_t *)fCmdBuf + respOff);
    bool respOk = ok && (resp->hdr.type == VIRTIO_GPU_RESP_OK_CAPSET);
    if (respOk) {
        memcpy(outBuf, (uint8_t *)resp + sizeof(*resp), payloadCap);
        *inOutSize = payloadCap;
    }
    IOLockUnlock(fCmdLock);

    return respOk ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::ctxCreate3D(void *ownerClient, uint32_t ctxId,
                         uint32_t contextInit, uint32_t *outCtxId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;

    IOLockLock(fCmdLock);
    VirtIOGPUCtxEntry *slot = NULL;
    if (fContexts) {
        for (uint32_t i = 0; i < kMaxTrackedContexts; i++) {
            if (!fContexts[i].inUse) {
                slot = &fContexts[i];
                break;
            }
        }
    }
    if (!slot) {
        IOLockUnlock(fCmdLock);
        return kIOReturnNoResources;
    }

    uint32_t id = (ctxId != 0) ? ctxId : fNextCtxId++;
    struct virtio_gpu_ctx_create req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type     = VIRTIO_GPU_CMD_CTX_CREATE;
    req.hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
    req.hdr.ctx_id   = id;
    req.context_init = fHasContextInit ? contextInit : 0;
    strlcpy(req.debug_name, "eden-venus", sizeof(req.debug_name));
    req.nlen         = (uint32_t)strlen(req.debug_name);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    if (ok && resp.type == VIRTIO_GPU_RESP_OK_NODATA) {
        slot->inUse       = true;
        slot->ctxId       = id;
        slot->ownerClient = ownerClient;
    }
    IOLockUnlock(fCmdLock);

    if (!ok || resp.type != VIRTIO_GPU_RESP_OK_NODATA)
        return kIOReturnIOError;
    if (outCtxId) *outCtxId = id;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::ctxDestroy3D(void *ownerClient, uint32_t ctxId)
{
    (void)ownerClient;
    if (!fHasVirgl || !fCmdLock || ctxId == 0)
        return kIOReturnUnsupported;

    struct virtio_gpu_ctx_destroy req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type   = VIRTIO_GPU_CMD_CTX_DESTROY;
    req.hdr.flags  = VIRTIO_GPU_FLAG_FENCE;
    req.hdr.ctx_id = ctxId;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    if (fContexts) {
        for (uint32_t i = 0; i < kMaxTrackedContexts; i++) {
            if (fContexts[i].inUse && fContexts[i].ctxId == ctxId) {
                fContexts[i].inUse       = false;
                fContexts[i].ctxId       = 0;
                fContexts[i].ownerClient = NULL;
                break;
            }
        }
    }
    IOLockUnlock(fCmdLock);
    return (ok && resp.type == VIRTIO_GPU_RESP_OK_NODATA) ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::submit3D(uint32_t ctxId, const void *cmdData, uint32_t cmdSize,
                      uint64_t *outFenceId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;
    if (ctxId == 0 || !cmdData || cmdSize == 0 || cmdSize > VIRTIO_GPU_MAX_SUBMIT_3D_SIZE)
        return kIOReturnBadArgument;

    // Fast path for small command streams that fit in fCmdBuf
    uint32_t totalReq = (uint32_t)sizeof(struct virtio_gpu_cmd_submit) + cmdSize;
    uint32_t respOff  = (totalReq + 63u) & ~63u;
    if (respOff + sizeof(struct virtio_gpu_ctrl_hdr) <= kCmdBufBytes) {
        IOLockLock(fCmdLock);
        struct virtio_gpu_cmd_submit *hdr = (struct virtio_gpu_cmd_submit *)fCmdBuf;
        bzero(hdr, sizeof(*hdr));
        uint64_t fenceId = fNextFenceId++;
        hdr->hdr.type     = VIRTIO_GPU_CMD_SUBMIT_3D;
        hdr->hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
        hdr->hdr.fence_id = fenceId;
        hdr->hdr.ctx_id   = ctxId;
        hdr->size         = cmdSize;
        memcpy((uint8_t *)fCmdBuf + sizeof(*hdr), cmdData, cmdSize);
        bzero((uint8_t *)fCmdBuf + respOff, sizeof(struct virtio_gpu_ctrl_hdr));

        VirtIOChainEntry chain[2];
        chain[0].addr     = fCmdPhys;
        chain[0].len      = totalReq;
        chain[0].write    = false;
        chain[0].indirect = false;
        chain[1].addr     = fCmdPhys + respOff;
        chain[1].len      = sizeof(struct virtio_gpu_ctrl_hdr);
        chain[1].write    = true;
        chain[1].indirect = false;

        bool ok = submitControlChainLocked(chain, 2, fenceId, 5000);
        struct virtio_gpu_ctrl_hdr *resp =
            (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + respOff);
        bool respOk = ok && (resp->type == VIRTIO_GPU_RESP_OK_NODATA);
        IOLockUnlock(fCmdLock);

        if (respOk && outFenceId)
            *outFenceId = fenceId;
        return respOk ? kIOReturnSuccess : kIOReturnIOError;
    }

    // Large command stream (>= 16 KiB, up to 4 MiB): wrap in IOMemoryDescriptor & SG submit
    IOBufferMemoryDescriptor *tmp = IOBufferMemoryDescriptor::withOptions(
        kIODirectionOut, (vm_size_t)roundUpPage(cmdSize), 4096);
    if (!tmp)
        return kIOReturnNoMemory;
    memcpy(tmp->getBytesNoCopy(), cmdData, cmdSize);
    IOReturn kr = submit3DDescriptor(ctxId, tmp, outFenceId);
    tmp->release();
    return kr;
}

IOReturn
IOVirtIOGPU::submit3DDescriptor(uint32_t ctxId, IOMemoryDescriptor *cmdDesc,
                                uint64_t *outFenceId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;
    if (ctxId == 0 || !cmdDesc)
        return kIOReturnBadArgument;

    uint64_t cmdSize = (uint64_t)cmdDesc->getLength();
    if (cmdSize == 0 || cmdSize > VIRTIO_GPU_MAX_SUBMIT_3D_SIZE)
        return kIOReturnBadArgument;

    if (cmdDesc->prepare(kIODirectionOut) != kIOReturnSuccess)
        return kIOReturnVMError;

    uint32_t segCount = countMemSegments(cmdDesc, cmdSize);
    if (segCount == 0) {
        cmdDesc->complete(kIODirectionOut);
        return kIOReturnVMError;
    }

    // If segments exceed VirtQueue capacity (e.g. fragmented 4 KiB pages on amd64),
    // bounce-copy into a contiguous DMA buffer so the chain always fits in controlq.
    IOBufferMemoryDescriptor *bounce = NULL;
    IOMemoryDescriptor *activeDesc = cmdDesc;
    if (segCount + 2 > fControlQ.queueSize) {
        bounce = IOBufferMemoryDescriptor::withOptions(
            kIODirectionOut | kIOMemoryPhysicallyContiguous,
            (vm_size_t)roundUpPage(cmdSize), 4096);
        if (!bounce || bounce->prepare(kIODirectionOut) != kIOReturnSuccess) {
            if (bounce) bounce->release();
            cmdDesc->complete(kIODirectionOut);
            return kIOReturnNoMemory;
        }
        cmdDesc->readBytes(0, bounce->getBytesNoCopy(), (IOByteCount)cmdSize);
        activeDesc = bounce;
        segCount = countMemSegments(activeDesc, cmdSize);
        if (segCount == 0 || segCount + 2 > fControlQ.queueSize) {
            bounce->complete(kIODirectionOut);
            bounce->release();
            cmdDesc->complete(kIODirectionOut);
            return kIOReturnNoMemory;
        }
    }

    VirtIOChainEntry *chain = new VirtIOChainEntry[segCount + 2];
    if (!chain) {
        if (bounce) { bounce->complete(kIODirectionOut); bounce->release(); }
        cmdDesc->complete(kIODirectionOut);
        return kIOReturnNoMemory;
    }

    IOLockLock(fCmdLock);
    uint64_t fenceId = fNextFenceId++;
    struct virtio_gpu_cmd_submit *hdr = (struct virtio_gpu_cmd_submit *)fCmdBuf;
    bzero(hdr, sizeof(*hdr));
    hdr->hdr.type     = VIRTIO_GPU_CMD_SUBMIT_3D;
    hdr->hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
    hdr->hdr.fence_id = fenceId;
    hdr->hdr.ctx_id   = ctxId;
    hdr->size         = (uint32_t)cmdSize;
    bzero((uint8_t *)fCmdBuf + 64, sizeof(struct virtio_gpu_ctrl_hdr));

    chain[0].addr     = fCmdPhys;
    chain[0].len      = sizeof(*hdr);
    chain[0].write    = false;
    chain[0].indirect = false;

    uint32_t idx = 1;
    uint64_t off = 0;
    while (off < cmdSize && idx <= segCount) {
        IOByteCount segLen = 0;
        IOPhysicalAddress phys = activeDesc->getPhysicalSegment((IOByteCount)off, &segLen);
        if (phys == 0 || segLen == 0)
            break;
        uint64_t take = (uint64_t)segLen;
        if (take > cmdSize - off)
            take = cmdSize - off;
        if (idx > 1 &&
            chain[idx - 1].addr + chain[idx - 1].len == (uint64_t)phys &&
            (uint64_t)chain[idx - 1].len + take <= 0x40000000ULL) {
            chain[idx - 1].len += (uint32_t)take;
        } else {
            chain[idx].addr     = (uint64_t)phys;
            chain[idx].len      = (uint32_t)take;
            chain[idx].write    = false;
            chain[idx].indirect = false;
            idx++;
        }
        off += take;
    }

    chain[idx].addr     = fCmdPhys + 64;
    chain[idx].len      = sizeof(struct virtio_gpu_ctrl_hdr);
    chain[idx].write    = true;
    chain[idx].indirect = false;
    idx++;

    bool ok = (off == cmdSize) && submitControlChainLocked(chain, idx, fenceId, 5000);
    struct virtio_gpu_ctrl_hdr *resp = (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + 64);
    bool respOk = ok && (resp->type == VIRTIO_GPU_RESP_OK_NODATA);
    IOLockUnlock(fCmdLock);

    delete[] chain;
    if (bounce) {
        bounce->complete(kIODirectionOut);
        bounce->release();
    }
    cmdDesc->complete(kIODirectionOut);

    if (respOk && outFenceId)
        *outFenceId = fenceId;
    return respOk ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::createBlob(void *ownerClient, uint32_t blobMem, uint32_t blobFlags,
                        uint64_t blobId, uint64_t size,
                        uint32_t *outResId, uint64_t *outAlignedSize)
{
    if (!fHasResourceBlob || !fCmdLock)
        return kIOReturnUnsupported;
    if (size == 0 || size > kMaxBlobSize)
        return kIOReturnBadArgument;
    if (blobMem != VIRTIO_GPU_BLOB_MEM_GUEST &&
        blobMem != VIRTIO_GPU_BLOB_MEM_HOST3D &&
        blobMem != VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST)
        return kIOReturnBadArgument;
    if ((blobMem == VIRTIO_GPU_BLOB_MEM_HOST3D ||
         blobMem == VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST) && !fHasVirgl)
        return kIOReturnUnsupported;

    uint64_t alignedSize = roundUpPage(size);
    bool needGuestBacking = (blobMem == VIRTIO_GPU_BLOB_MEM_GUEST ||
                             blobMem == VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST);

    EdenGPUBuffer *gpuBuf = NULL;
    IOBufferMemoryDescriptor *backing = NULL;
    uint32_t segCount = 0;
    if (needGuestBacking) {
        gpuBuf = EdenGPUBuffer::withSize(alignedSize, 0);
        if (!gpuBuf)
            return kIOReturnNoMemory;
        backing = gpuBuf->memoryDescriptor();
        if (!backing || backing->prepare() != kIOReturnSuccess) {
            gpuBuf->release();
            return kIOReturnNoMemory;
        }
        backing->retain();
        segCount = countMemSegments(backing, alignedSize);
        if (segCount == 0) {
            backing->complete();
            backing->release();
            gpuBuf->release();
            return kIOReturnVMError;
        }
    }

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *slot = allocResourceSlotLocked();
    if (!slot) {
        IOLockUnlock(fCmdLock);
        if (backing) { backing->complete(); backing->release(); }
        if (gpuBuf) gpuBuf->release();
        return kIOReturnNoResources;
    }

    uint32_t resId = fNextResourceId++;
    uint64_t fenceId = fNextFenceId++;
    uint32_t ctxId = 0;
    if (fContexts && ownerClient) {
        for (uint32_t i = 0; i < kMaxTrackedContexts; i++) {
            if (fContexts[i].inUse && fContexts[i].ownerClient == ownerClient) {
                ctxId = fContexts[i].ctxId;
                break;
            }
        }
    }
    bool ok = false;

    uint32_t entriesBytes = segCount * (uint32_t)sizeof(struct virtio_gpu_mem_entry);
    uint32_t reqLen = (uint32_t)sizeof(struct virtio_gpu_resource_create_blob) + entriesBytes;
    uint32_t respOff = (reqLen + 63u) & ~63u;

    if (respOff + sizeof(struct virtio_gpu_ctrl_hdr) <= kCmdBufBytes) {
        struct virtio_gpu_resource_create_blob *req =
            (struct virtio_gpu_resource_create_blob *)fCmdBuf;
        bzero(req, sizeof(*req));
        req->hdr.type     = VIRTIO_GPU_CMD_RESOURCE_CREATE_BLOB;
        req->hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
        req->hdr.fence_id = fenceId;
        req->hdr.ctx_id   = ctxId;
        req->resource_id  = resId;
        req->blob_mem     = blobMem;
        req->blob_flags   = blobFlags;
        req->blob_id      = blobId;
        req->size         = alignedSize;

        uint32_t filled = 0;
        if (needGuestBacking) {
            struct virtio_gpu_mem_entry *entries =
                (struct virtio_gpu_mem_entry *)((uint8_t *)fCmdBuf + sizeof(*req));
            filled = fillMemEntries(backing, alignedSize, entries, segCount);
            if (filled == 0) {
                IOLockUnlock(fCmdLock);
                backing->complete();
                backing->release();
                if (gpuBuf) gpuBuf->release();
                return kIOReturnVMError;
            }
        }
        req->nr_entries = filled;
        uint32_t actualReqLen = (uint32_t)sizeof(*req) +
                                filled * (uint32_t)sizeof(struct virtio_gpu_mem_entry);
        bzero((uint8_t *)fCmdBuf + respOff, sizeof(struct virtio_gpu_ctrl_hdr));

        VirtIOChainEntry chain[2];
        chain[0].addr     = fCmdPhys;
        chain[0].len      = actualReqLen;
        chain[0].write    = false;
        chain[0].indirect = false;
        chain[1].addr     = fCmdPhys + respOff;
        chain[1].len      = sizeof(struct virtio_gpu_ctrl_hdr);
        chain[1].write    = true;
        chain[1].indirect = false;

        if (submitControlChainLocked(chain, 2, fenceId, 2000)) {
            struct virtio_gpu_ctrl_hdr *resp =
                (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + respOff);
            ok = (resp->type == VIRTIO_GPU_RESP_OK_NODATA);
        }
    } else {
        // Large guest blob SG table: stage mem_entries in a temporary contiguous DMA buffer
        uint64_t tmpBytes = roundUpPage((uint64_t)entriesBytes);
        IOBufferMemoryDescriptor *tmpMem = IOBufferMemoryDescriptor::withOptions(
            kIODirectionOut | kIOMemoryPhysicallyContiguous, (vm_size_t)tmpBytes, 4096);
        if (tmpMem && tmpMem->prepare() == kIOReturnSuccess) {
            struct virtio_gpu_mem_entry *entries =
                (struct virtio_gpu_mem_entry *)tmpMem->getBytesNoCopy();
            uint32_t filled = fillMemEntries(backing, alignedSize, entries, segCount);
            if (filled > 0) {
                struct virtio_gpu_resource_create_blob *req =
                    (struct virtio_gpu_resource_create_blob *)fCmdBuf;
                bzero(req, sizeof(*req));
                req->hdr.type     = VIRTIO_GPU_CMD_RESOURCE_CREATE_BLOB;
                req->hdr.flags    = VIRTIO_GPU_FLAG_FENCE;
                req->hdr.fence_id = fenceId;
                req->hdr.ctx_id   = ctxId;
                req->resource_id  = resId;
                req->blob_mem     = blobMem;
                req->blob_flags   = blobFlags;
                req->nr_entries   = filled;
                req->blob_id      = blobId;
                req->size         = alignedSize;
                bzero((uint8_t *)fCmdBuf + 64, sizeof(struct virtio_gpu_ctrl_hdr));

                VirtIOChainEntry chain[3];
                chain[0].addr     = fCmdPhys;
                chain[0].len      = sizeof(*req);
                chain[0].write    = false;
                chain[0].indirect = false;
                chain[1].addr     = (uint64_t)tmpMem->getPhysicalAddress();
                chain[1].len      = filled * (uint32_t)sizeof(struct virtio_gpu_mem_entry);
                chain[1].write    = false;
                chain[1].indirect = false;
                chain[2].addr     = fCmdPhys + 64;
                chain[2].len      = sizeof(struct virtio_gpu_ctrl_hdr);
                chain[2].write    = true;
                chain[2].indirect = false;

                if (submitControlChainLocked(chain, 3, fenceId, 2000)) {
                    struct virtio_gpu_ctrl_hdr *resp =
                        (struct virtio_gpu_ctrl_hdr *)((uint8_t *)fCmdBuf + 64);
                    ok = (resp->type == VIRTIO_GPU_RESP_OK_NODATA);
                }
            }
            tmpMem->complete();
            tmpMem->release();
        } else if (tmpMem) {
            tmpMem->release();
        }
    }

    if (ok) {
        slot->inUse         = true;
        slot->resId         = resId;
        slot->blobMem       = blobMem;
        slot->blobFlags     = blobFlags;
        slot->blobId        = blobId;
        slot->size          = alignedSize;
        slot->shmOffset     = 0;
        slot->mapped        = false;
        slot->attachedCtxId = 0;
        slot->refCount      = 1;
        slot->gpuBuf        = gpuBuf;
        slot->backingMem    = backing;
        slot->ownerClient   = ownerClient;
        fActiveResources++;
    }
    IOLockUnlock(fCmdLock);

    if (!ok) {
        if (backing) { backing->complete(); backing->release(); }
        if (gpuBuf) gpuBuf->release();
        return kIOReturnIOError;
    }

    if (outResId)       *outResId       = resId;
    if (outAlignedSize) *outAlignedSize = alignedSize;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::destroyResource(void *ownerClient, uint32_t resId)
{
    if (!fCmdLock || resId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
    if (entry) {
        if (entry->refCount > 1) {
            entry->refCount--;
            if (entry->ownerClient == ownerClient)
                entry->ownerClient = NULL;
        } else {
            destroyResourceEntryLocked(entry);
        }
        IOLockUnlock(fCmdLock);
        return kIOReturnSuccess;
    }
    IOLockUnlock(fCmdLock);
    return kIOReturnNotFound;
}

IOReturn
IOVirtIOGPU::mapBlob(uint32_t resId, uint64_t *inOutShmOffset, uint32_t *outMapInfo)
{
    if (!fHasResourceBlob || !fHasShm || fShmSize == 0 || !fCmdLock || !inOutShmOffset)
        return kIOReturnUnsupported;
    uint64_t shmOffset = *inOutShmOffset;
    if (resId == 0 || (shmOffset & 4095ULL) != 0 || shmOffset >= fShmSize)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
    if (!entry) {
        IOLockUnlock(fCmdLock);
        return kIOReturnNotFound;
    }
    if (entry->size == 0 || entry->size > fShmSize) {
        IOLockUnlock(fCmdLock);
        return kIOReturnBadArgument;
    }
    if (entry->mapped) {
        *inOutShmOffset = entry->shmOffset;
        IOLockUnlock(fCmdLock);
        if (outMapInfo) *outMapInfo = VIRTIO_GPU_MAP_CACHE_CACHED;
        return kIOReturnSuccess;
    }

    /* Ensure non-overlapping BAR4 hostmem placement across concurrent clients */
    const uint64_t kAlign16K = 16384ULL;
    shmOffset = (shmOffset + kAlign16K - 1ULL) & ~(kAlign16K - 1ULL);
    for (uint32_t pass = 0; pass < kMaxTrackedResources + 1; pass++) {
        if (shmOffset > fShmSize || entry->size > fShmSize - shmOffset) {
            IOLockUnlock(fCmdLock);
            return kIOReturnNoMemory;
        }
        uint64_t end = shmOffset + entry->size;
        bool conflict = false;
        for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
            if (!fResources[i].inUse || !fResources[i].mapped || fResources[i].resId == resId)
                continue;
            uint64_t oStart = fResources[i].shmOffset;
            uint64_t oEnd   = oStart + fResources[i].size;
            if (shmOffset < oEnd && oStart < end) {
                shmOffset = (oEnd + kAlign16K - 1ULL) & ~(kAlign16K - 1ULL);
                conflict = true;
                break;
            }
        }
        if (!conflict)
            break;
    }
    if (shmOffset > fShmSize || entry->size > fShmSize - shmOffset) {
        IOLockUnlock(fCmdLock);
        return kIOReturnNoMemory;
    }
    *inOutShmOffset = shmOffset;

    struct virtio_gpu_resource_map_blob req;
    struct virtio_gpu_resp_map_info resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_MAP_BLOB;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.resource_id = resId;
    req.offset      = shmOffset;

    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    bool respOk = ok && (resp.hdr.type == VIRTIO_GPU_RESP_OK_MAP_INFO);
    if (respOk) {
        entry->mapped    = true;
        entry->shmOffset = shmOffset;
    }
    IOLockUnlock(fCmdLock);

    if (!respOk)
        return kIOReturnIOError;
    if (outMapInfo) *outMapInfo = resp.map_info;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::unmapBlob(uint32_t resId)
{
    if (!fHasResourceBlob || !fHasShm || fShmSize == 0 || !fCmdLock)
        return kIOReturnUnsupported;
    if (resId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
    if (!entry) {
        IOLockUnlock(fCmdLock);
        return kIOReturnNotFound;
    }
    if (!entry->mapped) {
        IOLockUnlock(fCmdLock);
        return kIOReturnSuccess;
    }

    struct virtio_gpu_resource_unmap_blob req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type    = VIRTIO_GPU_CMD_RESOURCE_UNMAP_BLOB;
    /* Do not set VIRTIO_GPU_FLAG_FENCE: QEMU suspends UNMAP_BLOB on cmdq
     * while RCU finalizes hostmem MR; FENCE routes it to fenceq with no
     * virglrenderer fence and stalls until controlq timeout. */
    req.hdr.flags   = 0;
    req.resource_id = resId;

    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    bool respOk = ok && (resp.type == VIRTIO_GPU_RESP_OK_NODATA);
    if (respOk) {
        entry->mapped    = false;
        entry->shmOffset = 0;
    }
    IOLockUnlock(fCmdLock);
    return respOk ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::attachResource(uint32_t ctxId, uint32_t resId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;
    if (ctxId == 0 || resId == 0)
        return kIOReturnBadArgument;

    struct virtio_gpu_ctx_resource req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type    = VIRTIO_GPU_CMD_CTX_ATTACH_RESOURCE;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.hdr.ctx_id  = ctxId;
    req.resource_id = resId;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    bool respOk = ok && (resp.type == VIRTIO_GPU_RESP_OK_NODATA);
    if (respOk) {
        VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
        if (entry)
            entry->attachedCtxId = ctxId;
    }
    IOLockUnlock(fCmdLock);
    return respOk ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::detachResource(uint32_t ctxId, uint32_t resId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;
    if (ctxId == 0 || resId == 0)
        return kIOReturnBadArgument;

    struct virtio_gpu_ctx_resource req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type    = VIRTIO_GPU_CMD_CTX_DETACH_RESOURCE;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.hdr.ctx_id  = ctxId;
    req.resource_id = resId;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    bool respOk = ok && (resp.type == VIRTIO_GPU_RESP_OK_NODATA);
    if (respOk) {
        VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
        if (entry && entry->attachedCtxId == ctxId)
            entry->attachedCtxId = 0;
    }
    IOLockUnlock(fCmdLock);
    return respOk ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::waitFence(uint64_t fenceId, uint32_t timeoutMs, uint64_t *outCompleted)
{
    if (!fFenceLock)
        return kIOReturnNotReady;

    if (timeoutMs == 0)
        timeoutMs = 1000;
    if (timeoutMs > 10000)
        timeoutMs = 10000;

    uint64_t deadline = 0;
    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);

    IOLockLock(fFenceLock);
    uint64_t startEpoch = fResetEpoch;
    while (fenceId != 0 && fCompletedFenceId < fenceId &&
           !fStopping && !__atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE) &&
           fResetEpoch == startEpoch) {
        if (mach_absolute_time() >= deadline)
            break;
        if (IOLockSleepDeadline(fFenceLock, (void *)&fCompletedFenceId,
                                deadline, THREAD_UNINT) == THREAD_TIMED_OUT)
            break;
    }
    uint64_t completed = fCompletedFenceId;
    bool resetOccurred = (fResetEpoch != startEpoch) ||
                         __atomic_load_n(&fDeviceFaulted, __ATOMIC_ACQUIRE);
    IOLockUnlock(fFenceLock);

    if (outCompleted)
        *outCompleted = completed;
    if (resetOccurred)
        return kIOReturnAborted;
    if (fenceId != 0 && completed < fenceId)
        return kIOReturnTimeout;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::setScanoutBlob(uint32_t scanoutId, uint32_t resId,
                            uint32_t width, uint32_t height,
                            uint32_t format, uint32_t stride)
{
    if (!fHasResourceBlob || !fCmdLock)
        return kIOReturnUnsupported;
    if (scanoutId >= fNumScanouts || width == 0 || height == 0 || stride == 0)
        return kIOReturnBadArgument;

    struct virtio_gpu_set_scanout_blob req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type    = VIRTIO_GPU_CMD_SET_SCANOUT_BLOB;
    req.hdr.flags   = VIRTIO_GPU_FLAG_FENCE;
    req.r.x         = 0;
    req.r.y         = 0;
    req.r.width     = width;
    req.r.height    = height;
    req.scanout_id  = scanoutId;
    req.resource_id = resId;
    req.width       = width;
    req.height      = height;
    req.format      = format ? format : VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM;
    req.strides[0]  = stride;
    req.offsets[0]  = 0;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    IOLockUnlock(fCmdLock);
    return (ok && resp.type == VIRTIO_GPU_RESP_OK_NODATA) ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::setRefreshSuppressed(void *ownerClient, bool suppress, bool *outPrev)
{
    if (!ownerClient)
        return kIOReturnBadArgument;
    if (!fRefreshLoop || fStopping)
        return kIOReturnNotReady;

    IOReturn ret = fRefreshLoop->runAction(
        setRefreshSuppressedAction, this, ownerClient,
        (void *)(uintptr_t)(suppress ? 1 : 0), outPrev, NULL);
    if (ret == kIOReturnSuccess)
        setProperty("VirtIOGPURefreshSuppressed", suppress);
    return ret;
}

IOReturn
IOVirtIOGPU::copyResourceMemory(uint32_t resId, IOMemoryDescriptor **outMemory)
{
    if (!fCmdLock || !outMemory || resId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
    if (entry && entry->mapped && fHasShm && fShmPhys != 0 &&
        entry->size > 0 &&
        entry->shmOffset <= fShmSize &&
        entry->size <= fShmSize - entry->shmOffset &&
        fShmPhys <= UINT64_MAX - entry->shmOffset) {
        uint64_t phys = fShmPhys + entry->shmOffset;
        uint64_t sz   = entry->size;
        IOLockUnlock(fCmdLock);
        IOMemoryDescriptor *shmDesc = IOMemoryDescriptor::withPhysicalAddress(
            (IOPhysicalAddress)phys, (IOByteCount)sz, kIODirectionInOut);
        if (!shmDesc)
            return kIOReturnNoMemory;
        *outMemory = shmDesc;
        return kIOReturnSuccess;
    }
    IOBufferMemoryDescriptor *mem = (entry && entry->backingMem) ? entry->backingMem : NULL;
    if (mem)
        mem->retain();
    IOLockUnlock(fCmdLock);

    if (!mem)
        return kIOReturnNotFound;
    *outMemory = mem;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::importResource(uint32_t resId, uint64_t *outSize)
{
    if (!fCmdLock || resId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    VirtIOGPUResourceEntry *entry = findResourceLocked(resId);
    if (!entry) {
        IOLockUnlock(fCmdLock);
        return kIOReturnNotFound;
    }
    entry->refCount++;
    uint64_t sz = entry->size;
    IOLockUnlock(fCmdLock);

    if (outSize)
        *outSize = sz;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::syncCreate(void *ownerClient, uint64_t initialValue, uint32_t *outSyncId)
{
    if (!fSyncLock || !fSyncs || !outSyncId)
        return kIOReturnNotReady;

    EdenSyncObj *obj = EdenSyncObj::withInitialValue(initialValue);
    if (!obj)
        return kIOReturnNoMemory;

    IOLockLock(fSyncLock);
    VirtIOGPUSyncEntry *slot = NULL;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (!fSyncs[i].inUse) {
            slot = &fSyncs[i];
            break;
        }
    }
    if (!slot) {
        IOLockUnlock(fSyncLock);
        obj->release();
        return kIOReturnNoResources;
    }
    uint32_t id = fNextSyncId++;
    if (id == 0)
        id = fNextSyncId++;
    slot->inUse       = true;
    slot->syncId      = id;
    slot->refCount    = 1;
    slot->obj         = obj;
    slot->ownerClient = ownerClient;
    IOLockUnlock(fSyncLock);

    *outSyncId = id;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::syncImport(uint32_t syncId, uint64_t *outCompleted)
{
    if (!fSyncLock || !fSyncs || syncId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fSyncLock);
    EdenSyncObj *obj = NULL;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (fSyncs[i].inUse && fSyncs[i].syncId == syncId && fSyncs[i].obj) {
            fSyncs[i].refCount++;
            obj = fSyncs[i].obj;
            obj->retain();
            break;
        }
    }
    IOLockUnlock(fSyncLock);

    if (!obj)
        return kIOReturnNotFound;
    if (outCompleted)
        *outCompleted = obj->completedValue();
    obj->release();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::syncDestroy(uint32_t syncId)
{
    if (!fSyncLock || !fSyncs || syncId == 0)
        return kIOReturnBadArgument;

    EdenSyncObj *toRelease = NULL;
    IOLockLock(fSyncLock);
    bool found = false;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (fSyncs[i].inUse && fSyncs[i].syncId == syncId) {
            found = true;
            if (fSyncs[i].refCount > 1) {
                fSyncs[i].refCount--;
            } else {
                toRelease = fSyncs[i].obj;
                fSyncs[i].inUse       = false;
                fSyncs[i].syncId      = 0;
                fSyncs[i].refCount    = 0;
                fSyncs[i].obj         = NULL;
                fSyncs[i].ownerClient = NULL;
            }
            break;
        }
    }
    IOLockUnlock(fSyncLock);

    if (toRelease)
        toRelease->release();
    return found ? kIOReturnSuccess : kIOReturnNotFound;
}

IOReturn
IOVirtIOGPU::syncSignal(uint32_t syncId, uint64_t value)
{
    if (!fSyncLock || !fSyncs || syncId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fSyncLock);
    EdenSyncObj *obj = NULL;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (fSyncs[i].inUse && fSyncs[i].syncId == syncId && fSyncs[i].obj) {
            obj = fSyncs[i].obj;
            obj->retain();
            break;
        }
    }
    IOLockUnlock(fSyncLock);

    if (!obj)
        return kIOReturnNotFound;
    obj->signal(value);
    obj->release();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::syncWait(uint32_t syncId, uint64_t targetValue, uint32_t timeoutMs,
                      uint64_t *outCompleted)
{
    if (!fSyncLock || !fSyncs || syncId == 0)
        return kIOReturnBadArgument;

    IOLockLock(fSyncLock);
    EdenSyncObj *obj = NULL;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (fSyncs[i].inUse && fSyncs[i].syncId == syncId && fSyncs[i].obj) {
            obj = fSyncs[i].obj;
            obj->retain();
            break;
        }
    }
    IOLockUnlock(fSyncLock);

    if (!obj)
        return kIOReturnNotFound;
    IOReturn kr = obj->wait(targetValue, timeoutMs);
    if (outCompleted)
        *outCompleted = obj->completedValue();
    obj->release();
    return kr;
}

IOReturn
IOVirtIOGPU::syncRead(uint32_t syncId, uint64_t *outCompleted)
{
    if (!fSyncLock || !fSyncs || syncId == 0 || !outCompleted)
        return kIOReturnBadArgument;

    IOLockLock(fSyncLock);
    EdenSyncObj *obj = NULL;
    for (uint32_t i = 0; i < kMaxTrackedSyncs; i++) {
        if (fSyncs[i].inUse && fSyncs[i].syncId == syncId && fSyncs[i].obj) {
            obj = fSyncs[i].obj;
            obj->retain();
            break;
        }
    }
    IOLockUnlock(fSyncLock);

    if (!obj)
        return kIOReturnNotFound;
    *outCompleted = obj->completedValue();
    obj->release();
    return kIOReturnSuccess;
}

void
IOVirtIOGPU::cleanupClient(void *ownerClient)
{
    if (!ownerClient)
        return;

    // A compositor that dies must not leave the screen frozen. Non-owners are
    // safely rejected under the refresh workloop gate without disturbing the
    // active owner.
    if (fRefreshLoop && !fStopping)
        (void)setRefreshSuppressed(ownerClient, false, NULL);

    if (!fCmdLock)
        return;

    IOLockLock(fCmdLock);
    if (fResources) {
        for (uint32_t i = 0; i < kMaxTrackedResources; i++) {
            if (fResources[i].inUse && fResources[i].ownerClient == ownerClient) {
                if (fResources[i].refCount > 1) {
                    fResources[i].refCount--;
                    fResources[i].ownerClient = NULL;
                } else {
                    destroyResourceEntryLocked(&fResources[i]);
                }
            }
        }
    }
    if (fContexts && fHasVirgl) {
        for (uint32_t i = 0; i < kMaxTrackedContexts; i++) {
            if (fContexts[i].inUse && fContexts[i].ownerClient == ownerClient) {
                struct virtio_gpu_ctx_destroy req;
                struct virtio_gpu_ctrl_hdr resp;
                bzero(&req, sizeof(req));
                req.hdr.type   = VIRTIO_GPU_CMD_CTX_DESTROY;
                req.hdr.flags  = VIRTIO_GPU_FLAG_FENCE;
                req.hdr.ctx_id = fContexts[i].ctxId;
                sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
                fContexts[i].inUse       = false;
                fContexts[i].ctxId       = 0;
                fContexts[i].ownerClient = NULL;
            }
        }
    }
    IOLockUnlock(fCmdLock);
}

// ============================================================================
// IOFramebuffer overrides
// ============================================================================

IOReturn
IOVirtIOGPU::enableController()
{
    return kIOReturnSuccess;
}

const char *
IOVirtIOGPU::getPixelFormats()
{
    return IO32BitDirectPixels;
}

IOReturn
IOVirtIOGPU::getCurrentDisplayMode(IODisplayModeID *displayMode, IOIndex *depth)
{
    if (displayMode) *displayMode = (IODisplayModeID)fCurrentModeId;
    if (depth)       *depth       = 0;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::setDisplayMode(IODisplayModeID displayMode, IOIndex depth)
{
    (void)depth;
    if (displayMode < 1 || (uint32_t)displayMode > fModeCount)
        return kIOReturnBadArgument;
    const VirtIOGPUMode &m = fModes[displayMode - 1];
    return switchResolution(m.width, m.height);
}

IODeviceMemory *
IOVirtIOGPU::getApertureRange(IOPixelAperture aperture)
{
    (void)aperture;
    if (fBackingPhys == 0 || fBackingSize == 0)
        return NULL;
    return IODeviceMemory::withRange((IOPhysicalAddress)fBackingPhys,
                                     (IOByteCount)fBackingSize);
}

IOReturn
IOVirtIOGPU::getInformationForDisplayMode(IODisplayModeID displayMode,
                                          IODisplayModeInformation *info)
{
    if (!info || displayMode < 1 || (uint32_t)displayMode > fModeCount)
        return kIOReturnBadArgument;

    bzero(info, sizeof(*info));
    info->maxDepthIndex = 0;
    info->nominalWidth  = fModes[displayMode - 1].width;
    info->nominalHeight = fModes[displayMode - 1].height;
    info->refreshRate   = 60 << 16;
    return kIOReturnSuccess;
}

UInt64
IOVirtIOGPU::getPixelFormatsForDisplayMode(IODisplayModeID displayMode, IOIndex depth)
{
    (void)displayMode;
    (void)depth;
    return 0;
}

IOItemCount
IOVirtIOGPU::getDisplayModeCount()
{
    return (IOItemCount)fModeCount;
}

IOReturn
IOVirtIOGPU::getDisplayModes(IODisplayModeID *allDisplayModes)
{
    if (!allDisplayModes)
        return kIOReturnBadArgument;
    for (uint32_t i = 0; i < fModeCount; i++)
        allDisplayModes[i] = (IODisplayModeID)(i + 1);
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::getPixelInformation(IODisplayModeID displayMode, IOIndex depth,
                                 IOPixelAperture aperture, IOPixelInformation *info)
{
    (void)depth;
    (void)aperture;
    if (!info || displayMode < 1 || (uint32_t)displayMode > fModeCount)
        return kIOReturnBadArgument;

    const VirtIOGPUMode &m = fModes[displayMode - 1];
    bzero(info, sizeof(*info));
    info->activeWidth         = m.width;
    info->activeHeight        = m.height;
    info->bytesPerRow         = m.width * 4;
    info->bytesPerPlane       = 0;
    info->bitsPerPixel        = 32;
    info->pixelType           = kIORGBDirectPixels;
    info->componentCount      = 3;
    info->bitsPerComponent    = 8;
    info->componentMasks[0]   = 0x00FF0000;
    info->componentMasks[1]   = 0x0000FF00;
    info->componentMasks[2]   = 0x000000FF;
    strlcpy(info->pixelFormat, IO32BitDirectPixels, sizeof(info->pixelFormat));
    return kIOReturnSuccess;
}

bool
IOVirtIOGPU::isConsoleDevice()
{
    return true;
}

// ============================================================================
// IOVirtIOGPUAccelerator (IOAccelerator registration for Virgl/Venus 3D / Metal)
// ============================================================================

bool
IOVirtIOGPUAccelerator::initWithGPU(IOVirtIOGPU *gpu)
{
    if (!IOAccelerator::init(NULL))
        return false;
    fGPU = gpu;
    return true;
}

bool
IOVirtIOGPUAccelerator::start(IOService *provider)
{
    if (!IOAccelerator::start(provider))
        return false;

    setProperty("IOUserClientClass", "IOVirtIOGPUAccelUserClient");
    setProperty("MetalPluginName", "EdenOSVirtIOGPU");
    setProperty("Virgl3D", fGPU ? fGPU->hasVirgl3D() : false);
    setProperty("ResourceBlob", fGPU ? fGPU->hasResourceBlob() : false);
    setProperty("ContextInit", fGPU ? fGPU->hasContextInit() : false);
    setProperty("VirtIOGPUFeatures", (uint64_t)(fGPU ? fGPU->negotiatedFeatures() : 0), 32);
    setProperty("ShmSize", (uint64_t)(fGPU ? fGPU->shmSize() : 0), 64);
    setProperty("NumCapsets", (uint64_t)(fGPU ? fGPU->numCapsets() : 0), 32);
    setProperty("VRAMBytes", (uint64_t)(fGPU ? fGPU->backingSize() : 0), 64);
    {
        bool venusReady = false;
        if (fGPU && fGPU->hasResourceBlob() && fGPU->hasContextInit() &&
            fGPU->numCapsets() > 0) {
            uint32_t nCap = fGPU->numCapsets();
            if (nCap > 16) nCap = 16;
            for (uint32_t idx = 0; idx < nCap; idx++) {
                uint32_t cid = 0, cver = 0, csz = 0;
                if (fGPU->getCapsetInfo(idx, &cid, &cver, &csz) == kIOReturnSuccess &&
                    cid == 4u) {
                    venusReady = true;
                    break;
                }
            }
        }
        setProperty(EDEN_GPU_PROP_ACCEL, kOSBooleanTrue);
        setProperty(EDEN_GPU_PROP_PRIORITY, (uint64_t)EDEN_GPU_PRIORITY_VIRTIO, 32);
        setProperty(EDEN_GPU_PROP_IS_HARDWARE, venusReady ? kOSBooleanTrue : kOSBooleanFalse);
        if (venusReady) {
            setProperty(EDEN_GPU_PROP_VK_ICD_PATH, "/usr/lib/libvulkan_virtio.dylib");
            setProperty(EDEN_GPU_PROP_VK_ICD_NAME, "venus");
        }
    }
    registerService();

    IOLog("IOVirtIOGPUAccelerator: registered (virgl3d=%d blob=%d capsets=%u shm=%lluMB)\n",
          (fGPU && fGPU->hasVirgl3D()) ? 1 : 0,
          (fGPU && fGPU->hasResourceBlob()) ? 1 : 0,
          fGPU ? fGPU->numCapsets() : 0,
          (unsigned long long)(fGPU ? (fGPU->shmSize() >> 20) : 0));
    return true;
}

void
IOVirtIOGPUAccelerator::stop(IOService *provider)
{
    IOAccelerator::stop(provider);
}

// ============================================================================
// IOVirtIOGPUUserClient & IOVirtIOGPUAccelUserClient
// ============================================================================

static IOReturn
dispatchGPUSelector(IOVirtIOGPU *gpu, void *ownerClient, uint32_t selector,
                    IOExternalMethodArguments *args)
{
    if (!gpu || !args)
        return kIOReturnBadArgument;

    switch (selector) {
    case kVirtIOGPUSelectorGetDisplayInfo: {
        if (args->scalarOutputCount < 7)
            return kIOReturnBadArgument;
        args->scalarOutput[0] = gpu->currentWidth();
        args->scalarOutput[1] = gpu->currentHeight();
        args->scalarOutput[2] = gpu->currentPitch();
        args->scalarOutput[3] = gpu->currentFormat();
        args->scalarOutput[4] = gpu->hasVirgl3D() ? 1 : 0;
        args->scalarOutput[5] = gpu->edidLength();
        args->scalarOutput[6] = gpu->modeCount();
        args->scalarOutputCount = 7;
        return kIOReturnSuccess;
    }
    case kVirtIOGPUSelectorSetMode: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        uint32_t w = (uint32_t)args->scalarInput[0];
        uint32_t h = (uint32_t)args->scalarInput[1];
        IOReturn kr = gpu->switchResolution(w, h);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 3) {
            args->scalarOutput[0] = gpu->currentWidth();
            args->scalarOutput[1] = gpu->currentHeight();
            args->scalarOutput[2] = gpu->currentPitch();
            args->scalarOutputCount = 3;
        }
        return kr;
    }
    case kVirtIOGPUSelectorFlush: {
        uint32_t x = (args->scalarInputCount >= 1) ? (uint32_t)args->scalarInput[0] : 0;
        uint32_t y = (args->scalarInputCount >= 2) ? (uint32_t)args->scalarInput[1] : 0;
        uint32_t w = (args->scalarInputCount >= 3) ? (uint32_t)args->scalarInput[2] : 0;
        uint32_t h = (args->scalarInputCount >= 4) ? (uint32_t)args->scalarInput[3] : 0;
        return gpu->flushRect(x, y, w, h);
    }
    case kVirtIOGPUSelectorUpdateCursor: {
        if (args->scalarInputCount < 5)
            return kIOReturnBadArgument;
        return gpu->updateHardwareCursor(
            (uint32_t)args->scalarInput[0],
            (uint32_t)args->scalarInput[1],
            (uint32_t)args->scalarInput[2],
            (uint32_t)args->scalarInput[3],
            args->scalarInput[4] != 0);
    }
    case kVirtIOGPUSelectorMoveCursor: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        return gpu->moveHardwareCursor(
            (uint32_t)args->scalarInput[0],
            (uint32_t)args->scalarInput[1]);
    }
    case kVirtIOGPUSelectorAccelInfo: {
        if (args->scalarOutputCount < 4)
            return kIOReturnBadArgument;
        args->scalarOutput[0] = gpu->hasVirgl3D() ? 1 : 0;
        args->scalarOutput[1] = gpu->numCapsets();
        args->scalarOutput[2] = gpu->backingSize();
        args->scalarOutput[3] = gpu->numScanouts();
        args->scalarOutputCount = 4;
        return kIOReturnSuccess;
    }
    case kVirtIOGPUSelectorGetCapsetInfo: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 3)
            return kIOReturnBadArgument;
        uint32_t cid = 0, maxVer = 0, maxSz = 0;
        IOReturn kr = gpu->getCapsetInfo((uint32_t)args->scalarInput[0], &cid, &maxVer, &maxSz);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = cid;
            args->scalarOutput[1] = maxVer;
            args->scalarOutput[2] = maxSz;
            args->scalarOutputCount = 3;
        }
        return kr;
    }
    case kVirtIOGPUSelectorCtxCreate3D: {
        uint32_t reqId   = (args->scalarInputCount >= 1) ? (uint32_t)args->scalarInput[0] : 0;
        uint32_t ctxInit = (args->scalarInputCount >= 2) ? (uint32_t)args->scalarInput[1] : 0;
        uint32_t outId   = 0;
        IOReturn kr = gpu->ctxCreate3D(ownerClient, reqId, ctxInit, &outId);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 1) {
            args->scalarOutput[0] = outId;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorCtxDestroy3D: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return gpu->ctxDestroy3D(ownerClient, (uint32_t)args->scalarInput[0]);
    }
    case kVirtIOGPUSelectorSubmit3D:
    case kVirtIOGPUSelectorSubmit3DEx: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        uint32_t ctxId = (uint32_t)args->scalarInput[0];
        uint64_t fenceId = 0;
        IOReturn kr = kIOReturnBadArgument;
        if (args->structureInputDescriptor) {
            kr = gpu->submit3DDescriptor(ctxId, args->structureInputDescriptor, &fenceId);
        } else if (args->structureInput && args->structureInputSize > 0) {
            kr = gpu->submit3D(ctxId, args->structureInput,
                               (uint32_t)args->structureInputSize, &fenceId);
        }
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 1) {
            args->scalarOutput[0] = fenceId;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorGetFeatures: {
        if (args->scalarOutputCount < 6)
            return kIOReturnBadArgument;
        args->scalarOutput[0] = gpu->negotiatedFeatures();
        args->scalarOutput[1] = gpu->offeredFeatures();
        args->scalarOutput[2] = gpu->shmSize();
        args->scalarOutput[3] = gpu->completedFenceId();
        args->scalarOutput[4] = gpu->activeResourceCount();
        args->scalarOutput[5] = kVirtIOGPUProtocolVersion;
        args->scalarOutputCount = 6;
        return kIOReturnSuccess;
    }
    case kVirtIOGPUSelectorGetCapset: {
        if (args->scalarInputCount < 2 || !args->structureOutput || args->structureOutputSize == 0)
            return kIOReturnBadArgument;
        uint32_t sz = (uint32_t)args->structureOutputSize;
        IOReturn kr = gpu->getCapset((uint32_t)args->scalarInput[0],
                                     (uint32_t)args->scalarInput[1],
                                     args->structureOutput, &sz);
        if (kr == kIOReturnSuccess)
            args->structureOutputSize = sz;
        return kr;
    }
    case kVirtIOGPUSelectorCreateBlob: {
        if (args->scalarInputCount < 4 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        uint32_t resId = 0;
        uint64_t alignedSize = 0;
        IOReturn kr = gpu->createBlob(ownerClient,
                                      (uint32_t)args->scalarInput[0],
                                      (uint32_t)args->scalarInput[1],
                                      args->scalarInput[2],
                                      args->scalarInput[3],
                                      &resId, &alignedSize);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = resId;
            args->scalarOutput[1] = alignedSize;
            args->scalarOutputCount = 2;
        }
        return kr;
    }
    case kVirtIOGPUSelectorDestroyResource: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return gpu->destroyResource(ownerClient, (uint32_t)args->scalarInput[0]);
    }
    case kVirtIOGPUSelectorMapBlob: {
        if (args->scalarInputCount < 2 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        uint32_t mapInfo = 0;
        uint64_t off = args->scalarInput[1];
        IOReturn kr = gpu->mapBlob((uint32_t)args->scalarInput[0], &off, &mapInfo);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = mapInfo;
            args->scalarOutput[1] = off;
            args->scalarOutputCount = 2;
        }
        return kr;
    }
    case kVirtIOGPUSelectorUnmapBlob: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return gpu->unmapBlob((uint32_t)args->scalarInput[0]);
    }
    case kVirtIOGPUSelectorAttachResource: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        return gpu->attachResource((uint32_t)args->scalarInput[0],
                                   (uint32_t)args->scalarInput[1]);
    }
    case kVirtIOGPUSelectorDetachResource: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        return gpu->detachResource((uint32_t)args->scalarInput[0],
                                   (uint32_t)args->scalarInput[1]);
    }
    case kVirtIOGPUSelectorWaitFence: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint64_t fenceId = args->scalarInput[0];
        uint32_t timeoutMs = (args->scalarInputCount >= 2) ? (uint32_t)args->scalarInput[1] : 1000;
        uint64_t completed = 0;
        IOReturn kr = gpu->waitFence(fenceId, timeoutMs, &completed);
        args->scalarOutput[0] = completed;
        args->scalarOutputCount = 1;
        return kr;
    }
    case kVirtIOGPUSelectorSetScanoutBlob: {
        if (args->scalarInputCount < 6)
            return kIOReturnBadArgument;
        return gpu->setScanoutBlob((uint32_t)args->scalarInput[0],
                                   (uint32_t)args->scalarInput[1],
                                   (uint32_t)args->scalarInput[2],
                                   (uint32_t)args->scalarInput[3],
                                   (uint32_t)args->scalarInput[4],
                                   (uint32_t)args->scalarInput[5]);
    }
    case kVirtIOGPUSelectorSetRefreshSuppression: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        bool prev = false;
        IOReturn kr = gpu->setRefreshSuppressed(ownerClient, args->scalarInput[0] != 0, &prev);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 1) {
            args->scalarOutput[0] = prev ? 1 : 0;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorSetCursorImage: {
        uint32_t cw = (args->scalarInputCount >= 1 && args->scalarInput[0] > 0)
                          ? (uint32_t)args->scalarInput[0] : 64u;
        uint32_t ch = (args->scalarInputCount >= 2 && args->scalarInput[1] > 0)
                          ? (uint32_t)args->scalarInput[1] : 64u;
        if (args->structureInputDescriptor)
            return gpu->setHardwareCursorImageDescriptor(args->structureInputDescriptor, cw, ch);
        if (args->structureInput && args->structureInputSize > 0)
            return gpu->setHardwareCursorImage(args->structureInput,
                                               (uint32_t)args->structureInputSize, cw, ch);
        return kIOReturnBadArgument;
    }
    case kEdenGPUSelectorGetCapabilities: {
        uint64_t edenCaps = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                            EDEN_GPU_CAP_HW_CURSOR;
        if (gpu->hasResourceBlob())
            edenCaps |= EDEN_GPU_CAP_SCANOUT_BLOB;
        if (gpu->hasVirgl3D())
            edenCaps |= EDEN_GPU_CAP_GEM_MEMORY | EDEN_GPU_CAP_EXECBUF |
                        EDEN_GPU_CAP_FENCE_SYNC;
        eden_gpu_capabilities_t caps;
        bzero(&caps, sizeof(caps));
        caps.abi_version   = EDEN_GPU_ABI_VERSION;
        caps.vendor        = EDEN_GPU_VENDOR_VIRTIO;
        caps.priority      = EDEN_GPU_PRIORITY_VIRTIO;
        caps.pci_vendor_id = 0x1AF4u;
        caps.pci_device_id = 0x1050u;
        caps.active_width  = gpu->currentWidth();
        caps.active_height = gpu->currentHeight();
        caps.active_stride = gpu->currentPitch();
        caps.caps          = edenCaps;
        if (args->structureOutput && args->structureOutputSize >= sizeof(caps)) {
            memcpy(args->structureOutput, &caps, sizeof(caps));
            args->structureOutputSize = sizeof(caps);
        }
        if (args->scalarOutput && args->scalarOutputCount >= 6) {
            args->scalarOutput[0] = caps.vendor;
            args->scalarOutput[1] = caps.priority;
            args->scalarOutput[2] = caps.caps;
            args->scalarOutput[3] = caps.active_width;
            args->scalarOutput[4] = caps.active_height;
            args->scalarOutput[5] = caps.active_stride;
            args->scalarOutputCount = 6;
        }
        return kIOReturnSuccess;
    }
    case kVirtIOGPUSelectorSyncCreate: {
        if (args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint64_t initVal = (args->scalarInputCount >= 1) ? args->scalarInput[0] : 0;
        uint32_t syncId = 0;
        IOReturn kr = gpu->syncCreate(ownerClient, initVal, &syncId);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = syncId;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorSyncDestroy: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return gpu->syncDestroy((uint32_t)args->scalarInput[0]);
    }
    case kVirtIOGPUSelectorSyncSignal: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        return gpu->syncSignal((uint32_t)args->scalarInput[0], args->scalarInput[1]);
    }
    case kVirtIOGPUSelectorSyncWait: {
        if (args->scalarInputCount < 3 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint64_t completed = 0;
        IOReturn kr = gpu->syncWait((uint32_t)args->scalarInput[0],
                                    args->scalarInput[1],
                                    (uint32_t)args->scalarInput[2],
                                    &completed);
        args->scalarOutput[0] = completed;
        args->scalarOutputCount = 1;
        return kr;
    }
    case kVirtIOGPUSelectorSyncRead: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint64_t completed = 0;
        IOReturn kr = gpu->syncRead((uint32_t)args->scalarInput[0], &completed);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = completed;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorImportResource: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        uint32_t resId = (uint32_t)args->scalarInput[0];
        uint64_t sz = 0;
        IOReturn kr = gpu->importResource(resId, &sz);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = resId;
            args->scalarOutput[1] = sz;
            args->scalarOutputCount = 2;
        }
        return kr;
    }
    case kVirtIOGPUSelectorSyncImport: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint64_t completed = 0;
        IOReturn kr = gpu->syncImport((uint32_t)args->scalarInput[0], &completed);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = completed;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    default:
        return kIOReturnUnsupported;
    }
}

IOReturn
IOVirtIOGPU::newUserClient(task_t owningTask, void *securityID,
                           UInt32 type, OSDictionary *properties,
                           IOUserClient **handler)
{
    if (type == 2) {
        IOVirtIOGPUUserClient *client = OSTypeAlloc(IOVirtIOGPUUserClient);
        if (!client)
            return kIOReturnNoMemory;
        if (!client->initWithTask(owningTask, securityID, type, properties)) {
            client->release();
            return kIOReturnBadArgument;
        }
        if (!client->attach(this)) {
            client->release();
            return kIOReturnError;
        }
        if (!client->start(this)) {
            client->detach(this);
            client->release();
            return kIOReturnError;
        }
        *handler = client;
        return kIOReturnSuccess;
    }
    return IOFramebuffer::newUserClient(owningTask, securityID, type, handler);
}

IOReturn
IOVirtIOGPU::newUserClient(task_t owningTask, void *securityID,
                           UInt32 type, IOUserClient **handler)
{
    return newUserClient(owningTask, securityID, type, NULL, handler);
}

bool
IOVirtIOGPUUserClient::initWithTask(task_t owningTask, void *securityToken,
                                    UInt32 type, OSDictionary *properties)
{
    fGPU = NULL;
    return IOUserClient::initWithTask(owningTask, securityToken, type, properties);
}

bool
IOVirtIOGPUUserClient::start(IOService *provider)
{
    fGPU = OSDynamicCast(IOVirtIOGPU, provider);
    if (!fGPU)
        return false;
    return IOUserClient::start(provider);
}

IOReturn
IOVirtIOGPUUserClient::clientClose()
{
    if (fGPU)
        fGPU->cleanupClient(this);
    terminate();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPUUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options,
                                           IOMemoryDescriptor **memory)
{
    (void)options;
    if (!fGPU || type == 0)
        return kIOReturnNotFound;
    return fGPU->copyResourceMemory(type, memory);
}

IOReturn
IOVirtIOGPUUserClient::externalMethod(uint32_t selector,
                                      IOExternalMethodArguments *args,
                                      IOExternalMethodDispatch *dispatch,
                                      OSObject *target,
                                      void *reference)
{
    (void)dispatch;
    (void)target;
    (void)reference;
    return dispatchGPUSelector(fGPU, this, selector, args);
}

bool
IOVirtIOGPUAccelUserClient::initWithTask(task_t owningTask, void *securityToken,
                                         UInt32 type, OSDictionary *properties)
{
    fAccel = NULL;
    return IOUserClient::initWithTask(owningTask, securityToken, type, properties);
}

bool
IOVirtIOGPUAccelUserClient::start(IOService *provider)
{
    fAccel = OSDynamicCast(IOVirtIOGPUAccelerator, provider);
    if (!fAccel)
        return false;
    return IOUserClient::start(provider);
}

IOReturn
IOVirtIOGPUAccelUserClient::clientClose()
{
    if (fAccel && fAccel->gpu())
        fAccel->gpu()->cleanupClient(this);
    terminate();
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPUAccelUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options,
                                                IOMemoryDescriptor **memory)
{
    if (options)
        *options = kIOMapCopybackCache;
    IOVirtIOGPU *gpu = fAccel ? fAccel->gpu() : NULL;
    if (!gpu || type == 0)
        return kIOReturnNotFound;
    return gpu->copyResourceMemory(type, memory);
}

IOReturn
IOVirtIOGPUAccelUserClient::externalMethod(uint32_t selector,
                                           IOExternalMethodArguments *args,
                                           IOExternalMethodDispatch *dispatch,
                                           OSObject *target,
                                           void *reference)
{
    (void)dispatch;
    (void)target;
    (void)reference;
    return dispatchGPUSelector(fAccel ? fAccel->gpu() : NULL, this, selector, args);
}
