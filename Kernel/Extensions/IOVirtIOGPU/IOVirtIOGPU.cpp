/*
 * IOVirtIOGPU.cpp - VirtIO-GPU 1.0 PCI framebuffer & accelerator driver
 *
 * Implements VirtIO 1.1 Section 5.7 (GPU Device) over IOVirtIOTransport:
 *   - controlq (queue 0) + cursorq (queue 1)
 *   - GET_DISPLAY_INFO, GET_EDID (when VIRTIO_GPU_F_EDID offered)
 *   - RESOURCE_CREATE_2D, RESOURCE_ATTACH_BACKING, RESOURCE_DETACH_BACKING,
 *     RESOURCE_UNREF, SET_SCANOUT, TRANSFER_TO_HOST_2D, RESOURCE_FLUSH
 *   - Hardware cursor via UPDATE_CURSOR / MOVE_CURSOR on cursorq
 *   - Dynamic resolution switching (1280x800, 1920x1080, 1024x768, 800x600)
 *     updating both VirtIO scanout and PE_Video (/dev/fb ioctl + mmap)
 *   - Periodic dirty-hash refresh timer so direct /dev/fb mmap writes render
 *     to the VirtIO-GPU display automatically
 *   - VIRTIO_GPU_F_VIRGL probing + IOVirtIOGPUAccelerator / IOUserClient
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "IOVirtIOGPU.h"
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <string.h>

#define super IOFramebuffer
OSDefineMetaClassAndStructors(IOVirtIOGPU, IOFramebuffer);
OSDefineMetaClassAndStructors(IOVirtIOGPUAccelerator, IOAccelerator);
OSDefineMetaClassAndStructors(IOVirtIOGPUUserClient, IOUserClient);
OSDefineMetaClassAndStructors(IOVirtIOGPUAccelUserClient, IOUserClient);

namespace {

static inline uint32_t cfgRead32(volatile uint8_t *base, uint32_t off)
{
    volatile uint32_t *p = (volatile uint32_t *)(base + off);
    return *p;
}

static inline uint64_t roundUpPage(uint64_t sz)
{
    const uint64_t pg = 16384; // ARM64 page granularity (safe multiple of 4096 too)
    return (sz + pg - 1) & ~(pg - 1);
}

} // namespace

// ============================================================================
// IOVirtIOGPU lifecycle
// ============================================================================

IOService *
IOVirtIOGPU::probe(IOService *provider, SInt32 *score)
{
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
    fPCIDevice        = OSDynamicCast(IOPCIDevice, provider);
    fControlQReady    = false;
    fCursorQReady     = false;
    fCmdLock          = NULL;
    fCmdMem           = NULL;
    fCmdBuf           = NULL;
    fCmdPhys          = 0;
    fCursorCmdMem     = NULL;
    fCursorCmdBuf     = NULL;
    fCursorCmdPhys    = 0;
    fBackingMem       = NULL;
    fBackingPtr       = NULL;
    fBackingPhys      = 0;
    fBackingSize      = 0;
    fCursorPixelsMem  = NULL;
    fCursorPixelsPtr  = NULL;
    fCursorPixelsPhys = 0;
    fCursorResId      = 0;
    fScanoutResId     = 0;
    fNextResourceId   = 1;
    fWidth            = 1280;
    fHeight           = 800;
    fPitch            = 1280 * 4;
    fCurrentModeId    = 1;
    fModeCount        = 0;
    fHasVirgl         = false;
    fHasContextInit   = false;
    fHasEdid          = false;
    fNextCtxId        = 1;
    fNumScanouts      = 1;
    fNumCapsets       = 0;
    fEdidLen          = 0;
    fRefreshLoop      = NULL;
    fRefreshTimer     = NULL;
    fLastFrameHash    = 0;
    fStopping         = false;
    fAccelerator      = NULL;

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

    // Negotiate VirtIO-GPU features: probe VIRGL (bit 0), EDID (bit 1), CONTEXT_INIT (bit 4)
    uint32_t offered = fTransport.deviceFeaturesLow();
    uint32_t wanted  = offered & (VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_EDID | VIRTIO_GPU_F_CONTEXT_INIT);
    if (!fTransport.negotiateFeatures(wanted)) {
        IOLog("IOVirtIOGPU: feature negotiation failed (offered=0x%x)\n", offered);
        fTransport.detach();
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = NULL;
        return false;
    }
    fHasVirgl       = (wanted & VIRTIO_GPU_F_VIRGL) != 0;
    fHasEdid        = (wanted & VIRTIO_GPU_F_EDID)  != 0;
    fHasContextInit = (wanted & VIRTIO_GPU_F_CONTEXT_INIT) != 0;

    volatile uint8_t *cfg = fTransport.deviceConfig();
    if (cfg) {
        fNumScanouts = cfgRead32(cfg, VIRTIO_GPU_CFG_NUM_SCANOUTS);
        fNumCapsets  = cfgRead32(cfg, VIRTIO_GPU_CFG_NUM_CAPSETS);
        if (fNumScanouts == 0 || fNumScanouts > VIRTIO_GPU_MAX_SCANOUTS)
            fNumScanouts = 1;
    }

    // Initialize controlq (0) and cursorq (1)
    if (!fTransport.initQueue(&fControlQ, 0, 64)) {
        IOLog("IOVirtIOGPU: failed to init controlq\n");
        goto fail;
    }
    fControlQReady = true;

    if (!fTransport.initQueue(&fCursorQ, 1, 16)) {
        IOLog("IOVirtIOGPU: failed to init cursorq\n");
        goto fail;
    }
    fCursorQReady = true;

    fTransport.setDriverOk();

    fCmdLock = IOLockAlloc();
    if (!fCmdLock)
        goto fail;

    // Allocate DMA command/response buffers (4KB each, physically contiguous)
    fCmdMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, 4096, 4096);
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

    // Pre-allocate physically contiguous backing store for up to 1920x1080x4 (~8.3 MB)
    fBackingSize = roundUpPage((uint64_t)kMaxWidth * kMaxHeight * 4ULL);
    fBackingMem = IOBufferMemoryDescriptor::withOptions(
        kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        (vm_size_t)fBackingSize, 16384);
    if (!fBackingMem || fBackingMem->prepare() != kIOReturnSuccess) {
        IOLog("IOVirtIOGPU: failed to alloc %llu-byte contiguous backing store\n",
              (unsigned long long)fBackingSize);
        goto fail;
    }
    {
        IOByteCount segLen = 0;
        fBackingPhys = (uint64_t)fBackingMem->getPhysicalSegment(0, &segLen);
        if (fBackingPhys == 0 || segLen < fBackingSize) {
            IOLog("IOVirtIOGPU: backing store not contiguous (phys=0x%llx seg=%llu need=%llu)\n",
                  (unsigned long long)fBackingPhys,
                  (unsigned long long)segLen,
                  (unsigned long long)fBackingSize);
            goto fail;
        }
    }
    fBackingPtr = fBackingMem->getBytesNoCopy();
    bzero(fBackingPtr, (size_t)fBackingSize);

    // Query display info & optional EDID, then configure initial 2D scanout
    IOLockLock(fCmdLock);
    {
        uint32_t dispW = 1280, dispH = 800;
        if (cmdGetDisplayInfoLocked(&dispW, &dispH)) {
            IOLog("IOVirtIOGPU: GET_DISPLAY_INFO scanout0=%ux%u\n", dispW, dispH);
        } else {
            IOLog("IOVirtIOGPU: GET_DISPLAY_INFO fallback to %ux%u\n", dispW, dispH);
        }
        if (dispW == 0 || dispH == 0 ||
            (uint64_t)dispW * dispH * 4ULL > fBackingSize) {
            dispW = 1280;
            dispH = 800;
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
    setProperty("VirtIOGPUVirgl", fHasVirgl);
    setProperty("VirtIOGPUEdid", fHasEdid);
    setProperty("VirtIOGPUWidth", (uint64_t)fWidth, 32);
    setProperty("VirtIOGPUHeight", (uint64_t)fHeight, 32);
    setProperty("VirtIOGPUStride", (uint64_t)fPitch, 32);
    setProperty("VirtIOGPUScanouts", (uint64_t)fNumScanouts, 32);
    setProperty("VirtIOGPUCapsets", (uint64_t)fNumCapsets, 32);
    setProperty("VirtIOGPUModeCount", (uint64_t)fModeCount, 32);
    if (fEdidLen > 0) {
        OSData *edidObj = OSData::withBytes(fEdidData, fEdidLen);
        if (edidObj) {
            setProperty("IODisplayEDID", edidObj);
            edidObj->release();
        }
    }

    setupForCurrentConfig();
    registerService();

    // Attach and register IOAccelerator child service (Virgl 3D / Metal discovery)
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

    // Start periodic dirty-hash refresh timer for direct /dev/fb mmap writes
    fLastFrameHash = computeFrameHash();
    fRefreshLoop = IOWorkLoop::workLoop();
    if (fRefreshLoop) {
        fRefreshTimer = IOTimerEventSource::timerEventSource(this, refreshTimerFired);
        if (fRefreshTimer &&
            fRefreshLoop->addEventSource(fRefreshTimer) == kIOReturnSuccess) {
            fRefreshTimer->setTimeoutMS(kFlushPeriodMs);
        }
    }

    IOLog("IOVirtIOGPU: started %ux%u@32 stride=%u phys=0x%llx virgl=%d edid=%d scanouts=%u capsets=%u\n",
          fWidth, fHeight, fPitch,
          (unsigned long long)fBackingPhys,
          fHasVirgl ? 1 : 0, fHasEdid ? 1 : 0, fNumScanouts, fNumCapsets);
    return true;

fail:
    stop(provider);
    return false;
}

void
IOVirtIOGPU::stop(IOService *provider)
{
    fStopping = true;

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
    if (fCursorPixelsMem) {
        fCursorPixelsMem->complete();
        fCursorPixelsMem->release();
        fCursorPixelsMem = NULL;
    }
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
    if (fCmdLock) {
        IOLockFree(fCmdLock);
        fCmdLock = NULL;
    }
    super::free();
}

// ============================================================================
// VirtIO-GPU 1.0 protocol helpers (caller holds fCmdLock)
// ============================================================================

bool
IOVirtIOGPU::sendControlCmdLocked(const void *req, uint32_t reqLen,
                                  void *resp, uint32_t respLen)
{
    if (!fControlQReady || !fCmdBuf || reqLen + respLen > 4096)
        return false;

    uint32_t respOff = (reqLen + 63u) & ~63u;
    if (respOff + respLen > 4096)
        return false;

    memcpy(fCmdBuf, req, reqLen);
    bzero((uint8_t *)fCmdBuf + respOff, respLen);

    VirtIOChainEntry chain[2];
    chain[0].addr     = fCmdPhys;
    chain[0].len      = reqLen;
    chain[0].write    = false;
    chain[0].indirect = false;

    chain[1].addr     = fCmdPhys + respOff;
    chain[1].len      = respLen;
    chain[1].write    = true;
    chain[1].indirect = false;

    fTransport.addDescChain(&fControlQ, chain, 2);
    fTransport.notify(&fControlQ);

    if (!fTransport.pollForCompletion(&fControlQ, 2000)) {
        IOLog("IOVirtIOGPU: controlq timeout (cmd=0x%x)\n",
              ((const struct virtio_gpu_ctrl_hdr *)req)->type);
        return false;
    }

    if (resp && respLen > 0)
        memcpy(resp, (uint8_t *)fCmdBuf + respOff, respLen);
    return true;
}

bool
IOVirtIOGPU::sendCursorCmdLocked(const struct virtio_gpu_update_cursor *cmd)
{
    if (!fCursorQReady || !fCursorCmdBuf)
        return false;

    memcpy(fCursorCmdBuf, cmd, sizeof(*cmd));

    VirtIOChainEntry entry;
    entry.addr     = fCursorCmdPhys;
    entry.len      = sizeof(*cmd);
    entry.write    = false;
    entry.indirect = false;

    fTransport.addDescChain(&fCursorQ, &entry, 1);
    fTransport.notify(&fCursorQ);

    if (!fTransport.pollForCompletion(&fCursorQ, 500)) {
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
IOVirtIOGPU::setupScanoutLocked(uint32_t w, uint32_t h)
{
    uint64_t bytes = (uint64_t)w * (uint64_t)h * 4ULL;
    if (w < 320 || h < 200 || bytes > fBackingSize)
        return false;

    uint32_t newId = fNextResourceId++;
    if (!cmdResourceCreate2DLocked(newId, VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM, w, h))
        return false;

    if (!cmdResourceAttachBackingLocked(newId, fBackingPhys, (uint32_t)bytes)) {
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

    // Draw a crisp 16x16 white arrow with black border in B8G8R8A8_UNORM
    uint32_t *px = (uint32_t *)fCursorPixelsPtr;
    for (uint32_t y = 0; y < 16; y++) {
        for (uint32_t x = 0; x <= y && x < 16; x++) {
            bool edge = (x == 0 || x == y || y == 15);
            px[y * kCursorDim + x] = edge ? 0xFF000000u : 0xFFFFFFFFu;
        }
    }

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
    if (!pe)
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
    consoleInfo.v_scale    = kPEScaleFactor1x;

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

void
IOVirtIOGPU::onRefreshTick()
{
    if (fStopping)
        return;

    uint64_t h = computeFrameHash();
    if (h != fLastFrameHash) {
        fLastFrameHash = h;
        flushRect(0, 0, fWidth, fHeight);
    }

    if (fRefreshTimer && !fStopping)
        fRefreshTimer->setTimeoutMS(kFlushPeriodMs);
}

// ============================================================================
// Public driver operations (mode switch, flush, cursor)
// ============================================================================

IOReturn
IOVirtIOGPU::switchResolution(uint32_t width, uint32_t height)
{
    if (!fCmdLock || width < 320 || height < 200 ||
        (uint64_t)width * (uint64_t)height * 4ULL > fBackingSize)
        return kIOReturnBadArgument;

    IOLockLock(fCmdLock);
    bool ok = setupScanoutLocked(width, height);
    IOLockUnlock(fCmdLock);
    if (!ok)
        return kIOReturnIOError;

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
    fLastFrameHash = computeFrameHash();

    IOLog("IOVirtIOGPU: switched resolution to %ux%u@32 (res=%u)\n",
          fWidth, fHeight, fScanoutResId);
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
    bool ok = cmdTransferToHost2DLocked(fScanoutResId, x, y, width, height, offset) &&
              cmdResourceFlushLocked(fScanoutResId, x, y, width, height);
    IOLockUnlock(fCmdLock);

    if (ok)
        fLastFrameHash = computeFrameHash();
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::updateHardwareCursor(uint32_t x, uint32_t y,
                                  uint32_t hotX, uint32_t hotY, bool visible)
{
    if (!fCmdLock || !fCursorQReady)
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

    IOLockLock(fCmdLock);
    bool ok = sendCursorCmdLocked(&cmd);
    IOLockUnlock(fCmdLock);
    return ok ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::moveHardwareCursor(uint32_t x, uint32_t y)
{
    if (!fCmdLock || !fCursorQReady)
        return kIOReturnNotReady;

    struct virtio_gpu_update_cursor cmd;
    bzero(&cmd, sizeof(cmd));
    cmd.hdr.type       = VIRTIO_GPU_CMD_MOVE_CURSOR;
    cmd.pos.scanout_id = 0;
    cmd.pos.x          = x;
    cmd.pos.y          = y;
    cmd.resource_id    = fCursorResId;

    IOLockLock(fCmdLock);
    bool ok = sendCursorCmdLocked(&cmd);
    IOLockUnlock(fCmdLock);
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
IOVirtIOGPU::ctxCreate3D(uint32_t ctxId, uint32_t contextInit, uint32_t *outCtxId)
{
    if (!fHasVirgl || !fCmdLock)
        return kIOReturnUnsupported;

    IOLockLock(fCmdLock);
    uint32_t id = (ctxId != 0) ? ctxId : fNextCtxId++;
    struct virtio_gpu_ctx_create req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type     = VIRTIO_GPU_CMD_CTX_CREATE;
    req.hdr.ctx_id   = id;
    req.context_init = fHasContextInit ? contextInit : 0;
    strlcpy(req.debug_name, "eden-metal", sizeof(req.debug_name));
    req.nlen         = (uint32_t)strlen(req.debug_name);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    IOLockUnlock(fCmdLock);

    if (!ok || resp.type != VIRTIO_GPU_RESP_OK_NODATA)
        return kIOReturnIOError;
    if (outCtxId) *outCtxId = id;
    return kIOReturnSuccess;
}

IOReturn
IOVirtIOGPU::ctxDestroy3D(uint32_t ctxId)
{
    if (!fHasVirgl || !fCmdLock || ctxId == 0)
        return kIOReturnUnsupported;

    struct virtio_gpu_ctx_destroy req;
    struct virtio_gpu_ctrl_hdr resp;
    bzero(&req, sizeof(req));
    bzero(&resp, sizeof(resp));
    req.hdr.type   = VIRTIO_GPU_CMD_CTX_DESTROY;
    req.hdr.ctx_id = ctxId;

    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(&req, sizeof(req), &resp, sizeof(resp));
    IOLockUnlock(fCmdLock);
    return (ok && resp.type == VIRTIO_GPU_RESP_OK_NODATA) ? kIOReturnSuccess : kIOReturnIOError;
}

IOReturn
IOVirtIOGPU::submit3D(uint32_t ctxId, const void *cmdData, uint32_t cmdSize)
{
    if (!fHasVirgl || !fCmdLock || ctxId == 0 || !cmdData || cmdSize == 0)
        return kIOReturnUnsupported;
    if (sizeof(struct virtio_gpu_cmd_submit) + cmdSize + 64 + sizeof(struct virtio_gpu_ctrl_hdr) > 4096)
        return kIOReturnBadArgument;

    uint8_t packet[3968];
    struct virtio_gpu_cmd_submit *hdr = (struct virtio_gpu_cmd_submit *)packet;
    bzero(hdr, sizeof(*hdr));
    hdr->hdr.type   = VIRTIO_GPU_CMD_SUBMIT_3D;
    hdr->hdr.ctx_id = ctxId;
    hdr->size       = cmdSize;
    memcpy(packet + sizeof(*hdr), cmdData, cmdSize);

    struct virtio_gpu_ctrl_hdr resp;
    bzero(&resp, sizeof(resp));
    IOLockLock(fCmdLock);
    bool ok = sendControlCmdLocked(packet, (uint32_t)(sizeof(*hdr) + cmdSize), &resp, sizeof(resp));
    IOLockUnlock(fCmdLock);
    return (ok && resp.type == VIRTIO_GPU_RESP_OK_NODATA) ? kIOReturnSuccess : kIOReturnIOError;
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
// IOVirtIOGPUAccelerator (IOAccelerator registration for Virgl 3D / Metal)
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
    setProperty("NumCapsets", (uint64_t)(fGPU ? fGPU->numCapsets() : 0), 32);
    setProperty("VRAMBytes", (uint64_t)(fGPU ? fGPU->backingSize() : 0), 64);
    registerService();

    IOLog("IOVirtIOGPUAccelerator: registered (virgl3d=%d capsets=%u)\n",
          (fGPU && fGPU->hasVirgl3D()) ? 1 : 0,
          fGPU ? fGPU->numCapsets() : 0);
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
dispatchGPUSelector(IOVirtIOGPU *gpu, uint32_t selector,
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
        IOReturn kr = gpu->ctxCreate3D(reqId, ctxInit, &outId);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 1) {
            args->scalarOutput[0] = outId;
            args->scalarOutputCount = 1;
        }
        return kr;
    }
    case kVirtIOGPUSelectorCtxDestroy3D: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return gpu->ctxDestroy3D((uint32_t)args->scalarInput[0]);
    }
    case kVirtIOGPUSelectorSubmit3D: {
        if (args->scalarInputCount < 1 || !args->structureInput || args->structureInputSize == 0)
            return kIOReturnBadArgument;
        return gpu->submit3D((uint32_t)args->scalarInput[0],
                             args->structureInput,
                             (uint32_t)args->structureInputSize);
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
    terminate();
    return kIOReturnSuccess;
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
    return dispatchGPUSelector(fGPU, selector, args);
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
    terminate();
    return kIOReturnSuccess;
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
    return dispatchGPUSelector(fAccel ? fAccel->gpu() : NULL, selector, args);
}
