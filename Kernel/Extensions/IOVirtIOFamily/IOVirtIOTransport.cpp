/*
 * IOVirtIOTransport.cpp - the virtio 1.0 modern PCI transport the virtio
 * drivers share (VIRTIO 1.1, section 4.1).
 *
 * Copyright (c) 2026 The PureDarwin Project
 *
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 */
#include "IOVirtIOTransport.h"
#include <IOKit/IOLib.h>
#include <kern/clock.h>

// struct virtio_pci_cap field offsets (generic vendor-capability header)
enum {
    PCI_CAP_ID_VNDR = 0x09,

    VIRTIO_PCI_CAP_COMMON_CFG = 1,
    VIRTIO_PCI_CAP_NOTIFY_CFG = 2,
    VIRTIO_PCI_CAP_ISR_CFG    = 3,
    VIRTIO_PCI_CAP_DEVICE_CFG = 4,
    VIRTIO_PCI_CAP_PCI_CFG    = 5,
    VIRTIO_PCI_CAP_SHARED_MEMORY_CFG = 8,

    kCapLen        = 2,
    kCapCfgType    = 3,
    kCapBar        = 4,
    kCapId         = 5,  // shmid of a shared memory cap
    kCapOffset     = 8,
    kCapLength     = 12,
    kCapNotifyMult = 16, // only present on VIRTIO_PCI_CAP_NOTIFY_CFG
    kCapOffsetHi   = 16, // struct virtio_pci_cap64, shared memory caps
    kCapLengthHi   = 20,
};

// struct virtio_pci_common_cfg field offsets
enum {
    kCommonDeviceFeatureSelect = 0,
    kCommonDeviceFeature       = 4,
    kCommonDriverFeatureSelect = 8,
    kCommonDriverFeature       = 12,
    kCommonMsixConfig          = 16,
    kCommonDeviceStatus        = 20,
    kCommonQueueSelect         = 22,
    kCommonQueueSize           = 24,
    kCommonQueueMsixVector     = 26,
    kCommonQueueEnable         = 28,
    kCommonQueueNotifyOff      = 30,
    kCommonQueueDesc           = 32,
    kCommonQueueDriver         = 40,
    kCommonQueueDevice         = 48,
};

static inline void w8(volatile uint8_t *p, uint8_t v)   { *p = v; }
static inline void w16(volatile uint8_t *p, uint16_t v) { *(volatile uint16_t *)p = v; }
static inline void w32(volatile uint8_t *p, uint32_t v) { *(volatile uint32_t *)p = v; }
// VIRTIO 1.1 sec 4.1.3.1: 64-bit common_cfg fields written as two 32-bit LE writes (lo then hi).
static inline void w64(volatile uint8_t *p, uint64_t v) {
    *(volatile uint32_t *)p = (uint32_t)(v & 0xffffffffULL);
    *(volatile uint32_t *)(p + 4) = (uint32_t)(v >> 32);
}
static inline uint8_t  r8(volatile uint8_t *p)  { return *p; }
static inline uint16_t r16(volatile uint8_t *p) { return *(volatile uint16_t *)p; }
static inline uint32_t r32(volatile uint8_t *p) { return *(volatile uint32_t *)p; }

// Standard PCI BAR sizing dance: disable decode, write all-ones, read
// back the size mask, restore. Needed because QEMU frequently mis-tags
// or omits IODeviceMemory ranges for these BARs.
static bool readMemoryBAR(IOPCIDevice *pci, UInt8 reg, uint64_t *outBase, uint64_t *outSize)
{
    if (!pci || !outBase || !outSize) return false;

    const uint16_t savedCmd = pci->configRead16(kIOPCIConfigCommand);
    const uint32_t savedLo  = pci->configRead32(reg);
    uint32_t savedHi = 0;

    if (savedLo & 0x1) return false; // I/O space BAR, not memory

    const bool is64 = ((savedLo & 0x6) == 0x4);
    if (is64) {
        if (reg > kIOPCIConfigBaseAddress4) return false;
        savedHi = pci->configRead32(reg + 4);
    }

    pci->configWrite16(kIOPCIConfigCommand, savedCmd & ~(uint16_t)0x3);
    pci->configWrite32(reg, 0xffffffffU);
    if (is64) pci->configWrite32(reg + 4, 0xffffffffU);

    const uint32_t maskLo = pci->configRead32(reg);
    const uint32_t maskHi = is64 ? pci->configRead32(reg + 4) : 0xffffffffU;

    pci->configWrite32(reg, savedLo);
    if (is64) pci->configWrite32(reg + 4, savedHi);
    pci->configWrite16(kIOPCIConfigCommand, savedCmd);

    uint64_t base = savedLo & ~0x0fULL;
    uint64_t sizeMask = maskLo & ~0x0fULL;
    if (is64) {
        base |= ((uint64_t)savedHi << 32);
        sizeMask |= ((uint64_t)maskHi << 32);
    }
    if (!base || !sizeMask) return false;

    uint64_t size = (~sizeMask) + 1;
    if (!is64) size &= 0xffffffffULL;
    if (size < 0x1000) size = 0x1000;
    if (size > 0x10000000ULL) return false;

    *outBase = base;
    *outSize = size;
    return true;
}

static IOMemoryMap *mapBar(IOPCIDevice *pci, uint8_t bar)
{
    const uint8_t reg = kIOPCIConfigBaseAddress0 + (bar * 4);
    IODeviceMemory *dm = pci->getDeviceMemoryWithRegister(reg);
    IOMemoryMap *map = NULL;
    if (dm && dm->getLength())
        map = dm->map(kIOMapAnywhere);
    if (!map) {
        uint64_t base = 0, size = 0;
        if (readMemoryBAR(pci, reg, &base, &size)) {
            IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
                (IOPhysicalAddress)base, (IOByteCount)size,
                kIODirectionNone | kIOMemoryMapperNone);
            if (desc) {
                map = desc->map(kIOMapAnywhere | kIOMapInhibitCache);
                desc->release();
            }
        }
    }
    return map;
}

IOVirtIOTransport::IOVirtIOTransport()
    : fPCIDevice(0), fCommonCfgMap(0), fNotifyCfgMap(0), fIsrCfgMap(0), fDeviceCfgMap(0),
      fCommonCfg(0), fNotifyCfg(0), fIsrCfg(0), fDeviceCfg(0), fNotifyOffMultiplier(0),
      fShmCount(0)
{
}

bool
IOVirtIOTransport::attach(IOPCIDevice *pci)
{
    fPCIDevice = pci;

    // Enable decode before touching any BAR - mapping (and even the
    // fallback BAR-sizing dance's temporary command-register state) can
    // silently fail or read garbage with Memory Space Enable still off.
    pci->setBusMasterEnable(true);
    pci->setMemoryEnable(true);

    IOByteCount capOffset = 0;
    UInt32 found;
    unsigned nCaps = 0;
    while ((found = pci->extendedFindPCICapability(PCI_CAP_ID_VNDR, &capOffset)) != 0) {
        nCaps++;
        // capOffset is the capability's own start (cap_vndr byte), field
        // offsets below are relative to it, per struct virtio_pci_cap.
        UInt8 base = (UInt8)capOffset;
        UInt8 cfgType = pci->configRead8((UInt8)(base + kCapCfgType));
        UInt8 bar     = pci->configRead8((UInt8)(base + kCapBar));
        UInt32 off    = pci->configRead32((UInt8)(base + kCapOffset));
        UInt32 len    = pci->configRead32((UInt8)(base + kCapLength));
        IOLog("IOVirtIOTransport: vendor cap #%u at off=0x%x type=%u bar=%u regoff=0x%x len=0x%x\n",
              nCaps, (unsigned)capOffset, cfgType, bar, off, len);

        // shared memory windows can be gigabytes, only record them, the driver maps what it uses
        if (cfgType == VIRTIO_PCI_CAP_SHARED_MEMORY_CFG) {
            if (fShmCount < kMaxSharedMemoryCaps) {
                SharedMemoryCap *s = &fShm[fShmCount++];
                s->id = pci->configRead8((UInt8)(base + kCapId));
                s->bar = bar;
                s->offset = off | ((uint64_t)pci->configRead32((UInt8)(base + kCapOffsetHi)) << 32);
                s->length = pci->configRead32((UInt8)(base + kCapLength)) |
                    ((uint64_t)pci->configRead32((UInt8)(base + kCapLengthHi)) << 32);
                IOLog("IOVirtIOTransport: shared memory id=%u bar=%u offset=0x%llx length=0x%llx\n",
                      s->id, bar, s->offset, s->length);
            }
            continue;
        }

        // a window onto config space through a register pair, never a bar to map
        if (cfgType == VIRTIO_PCI_CAP_PCI_CFG) continue;

        IOMemoryMap *map = mapBar(pci, bar);
        if (!map) {
            IOLog("IOVirtIOTransport: failed to map BAR%u for cap type=%u\n", bar, cfgType);
            continue;
        }
        if (off >= map->getLength()) {
            IOLog("IOVirtIOTransport: cap type=%u offset 0x%x exceeds BAR%u length 0x%llx\n",
                  cfgType, off, bar, (unsigned long long)map->getLength());
            map->release();
            continue;
        }
        volatile uint8_t *base_va = (volatile uint8_t *)map->getVirtualAddress() + off;

        switch (cfgType) {
        case VIRTIO_PCI_CAP_COMMON_CFG:
            if (fCommonCfgMap) { map->release(); break; }
            fCommonCfgMap = map; fCommonCfg = base_va;
            break;
        case VIRTIO_PCI_CAP_NOTIFY_CFG:
            if (fNotifyCfgMap) { map->release(); break; }
            fNotifyCfgMap = map; fNotifyCfg = base_va;
            fNotifyOffMultiplier = pci->configRead32((UInt8)(base + kCapNotifyMult));
            break;
        case VIRTIO_PCI_CAP_ISR_CFG:
            if (fIsrCfgMap) { map->release(); break; }
            fIsrCfgMap = map; fIsrCfg = base_va;
            break;
        case VIRTIO_PCI_CAP_DEVICE_CFG:
            if (fDeviceCfgMap) { map->release(); break; }
            fDeviceCfgMap = map; fDeviceCfg = base_va;
            break;
        default:
            map->release();
            break;
        }
    }

    IOLog("IOVirtIOTransport: %u vendor caps, common=%d notify=%d isr=%d device=%d shm=%u\n",
          nCaps, fCommonCfg != 0, fNotifyCfg != 0, fIsrCfg != 0, fDeviceCfg != 0, fShmCount);

    if (!fCommonCfg || !fNotifyCfg) {
        IOLog("IOVirtIOTransport: attach failed (nCaps=%u commonCfg=%p notifyCfg=%p)\n",
              nCaps, (void *)fCommonCfg, (void *)fNotifyCfg);
        return false;
    }

    // VIRTIO 1.1 sec 3.1.1 & 4.1.4.3.2: reset and wait for status to read 0.
    // P8-PERF-1: Bounded exponential backoff (1..64 us) with scheduler yield
    // instead of fixed IODelay(100) busy-spin during early device init.
    w8(fCommonCfg + kCommonDeviceStatus, 0);
    OSSynchronizeIO();
    if (r8(fCommonCfg + kCommonDeviceStatus) != 0) {
        unsigned backoffUs = 1;
        unsigned totalUs = 0;
        while (r8(fCommonCfg + kCommonDeviceStatus) != 0 && totalUs < 256) {
            IODelay(backoffUs);
            totalUs += backoffUs;
            if (backoffUs < 64) backoffUs <<= 1;
        }
        for (unsigned ms = 0; ms < 100 && r8(fCommonCfg + kCommonDeviceStatus) != 0; ms++)
            IOSleep(1);
    }

    w8(fCommonCfg + kCommonDeviceStatus, VIRTIO_STATUS_ACKNOWLEDGE);
    OSSynchronizeIO();
    w8(fCommonCfg + kCommonDeviceStatus, VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);
    OSSynchronizeIO();
    return true;
}

void
IOVirtIOTransport::detach()
{
    if (fCommonCfg) {
        w8(fCommonCfg + kCommonDeviceStatus, 0); // reset the device
        OSSynchronizeIO();
        if (r8(fCommonCfg + kCommonDeviceStatus) != 0) {
            unsigned backoffUs = 1;
            unsigned totalUs = 0;
            while (r8(fCommonCfg + kCommonDeviceStatus) != 0 && totalUs < 128) {
                IODelay(backoffUs);
                totalUs += backoffUs;
                if (backoffUs < 32) backoffUs <<= 1;
            }
            for (unsigned ms = 0; ms < 10 && r8(fCommonCfg + kCommonDeviceStatus) != 0; ms++)
                IOSleep(1);
        }
    }

    if (fCommonCfgMap) { fCommonCfgMap->release(); fCommonCfgMap = 0; }
    if (fNotifyCfgMap) { fNotifyCfgMap->release(); fNotifyCfgMap = 0; }
    if (fIsrCfgMap)    { fIsrCfgMap->release();    fIsrCfgMap = 0; }
    if (fDeviceCfgMap) { fDeviceCfgMap->release();  fDeviceCfgMap = 0; }
    fCommonCfg = fNotifyCfg = fIsrCfg = fDeviceCfg = 0;
    fPCIDevice = 0;
}

uint32_t
IOVirtIOTransport::deviceFeaturesLow()
{
    w32(fCommonCfg + kCommonDeviceFeatureSelect, 0);
    OSSynchronizeIO();
    return r32(fCommonCfg + kCommonDeviceFeature);
}

uint32_t
IOVirtIOTransport::deviceFeaturesHigh()
{
    w32(fCommonCfg + kCommonDeviceFeatureSelect, 1);
    OSSynchronizeIO();
    return r32(fCommonCfg + kCommonDeviceFeature);
}

bool
IOVirtIOTransport::negotiateFeatures(uint32_t driverFeatureBitsLow)
{
    return negotiateFeatures(driverFeatureBitsLow, 0);
}

bool
IOVirtIOTransport::negotiateFeatures(uint32_t driverFeatureBitsLow, uint32_t driverFeatureBitsHigh)
{
    // Modern VirtIO 1.0+ PCI transport requires VIRTIO_F_VERSION_1 (bit 32).
    uint32_t devHi = deviceFeaturesHigh();
    if (!(devHi & VIRTIO_F_VERSION_1_HI)) {
        IOLog("IOVirtIOTransport: device does not offer VIRTIO_F_VERSION_1 (hi=0x%x)\n", devHi);
        w8(fCommonCfg + kCommonDeviceStatus, VIRTIO_STATUS_FAILED);
        OSSynchronizeIO();
        return false;
    }

    w32(fCommonCfg + kCommonDriverFeatureSelect, 0);
    w32(fCommonCfg + kCommonDriverFeature, driverFeatureBitsLow);
    w32(fCommonCfg + kCommonDriverFeatureSelect, 1);
    w32(fCommonCfg + kCommonDriverFeature, (driverFeatureBitsHigh & devHi) | VIRTIO_F_VERSION_1_HI);
    OSSynchronizeIO();

    w8(fCommonCfg + kCommonDeviceStatus,
       VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK);
    OSSynchronizeIO();
    if ((r8(fCommonCfg + kCommonDeviceStatus) & VIRTIO_STATUS_FEATURES_OK) == 0) {
        w8(fCommonCfg + kCommonDeviceStatus, VIRTIO_STATUS_FAILED);
        OSSynchronizeIO();
        return false;
    }
    return true;
}

void
IOVirtIOTransport::setDriverOk()
{
    uint8_t status = r8(fCommonCfg + kCommonDeviceStatus);
    w8(fCommonCfg + kCommonDeviceStatus, status | VIRTIO_STATUS_DRIVER_OK);
    OSSynchronizeIO();
}

bool
IOVirtIOTransport::isDeviceOk()
{
    uint8_t status = r8(fCommonCfg + kCommonDeviceStatus);
    return (status & VIRTIO_STATUS_DRIVER_OK) && !(status & VIRTIO_STATUS_DEVICE_NEEDS_RESET);
}

uint8_t
IOVirtIOTransport::readIsr()
{
    return fIsrCfg ? r8(fIsrCfg) : 0;
}

// with msi-x enabled every interrupt source needs a table entry, else the device raises nothing for it.
// the device reads back NO_VECTOR when it refuses one
bool
IOVirtIOTransport::setMsixVectors(VirtQueue *vq, uint16_t queueVector, uint16_t configVector)
{
    if (!fCommonCfg)
        return false;
    w16(fCommonCfg + kCommonMsixConfig, configVector);
    if (r16(fCommonCfg + kCommonMsixConfig) != configVector)
        return false;
    w16(fCommonCfg + kCommonQueueSelect, vq->queueIndex);
    w16(fCommonCfg + kCommonQueueMsixVector, queueVector);
    return r16(fCommonCfg + kCommonQueueMsixVector) == queueVector;
}

static IOBufferMemoryDescriptor *allocQueueRing(size_t bytes)
{
    IOBufferMemoryDescriptor *m = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous, bytes, 0xFFFFFFFFULL);
    if (!m) {
        // VirtIO 1.0 natively supports 64-bit physical addresses.
        m = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous, bytes, 0ULL);
    }
    return m;
}

bool
IOVirtIOTransport::initQueue(VirtQueue *vq, uint16_t index, uint16_t size)
{
    bzero(vq, sizeof(*vq));
    vq->queueIndex = index;

    w16(fCommonCfg + kCommonQueueSelect, index);
    OSSynchronizeIO();
    uint16_t maxSize = r16(fCommonCfg + kCommonQueueSize);
    if (maxSize == 0)
        return false;
    if (size > maxSize) size = maxSize;
    vq->queueSize = size;

    // Include trailing used_event / avail_event slot per VIRTIO 1.1 sec 2.6.
    size_t descBytes  = sizeof(VRingDesc) * size;
    size_t availBytes = sizeof(VRingAvailHdr) + sizeof(uint16_t) * size + sizeof(uint16_t);
    size_t usedBytes  = sizeof(VRingUsedHdr) + sizeof(VRingUsedElem) * size + sizeof(uint16_t);

    vq->descMem  = allocQueueRing(descBytes);
    vq->availMem = allocQueueRing(availBytes);
    vq->usedMem  = allocQueueRing(usedBytes);
    if (!vq->descMem || !vq->availMem || !vq->usedMem) {
        freeQueue(vq);
        return false;
    }

    vq->descMem->prepare();
    vq->availMem->prepare();
    vq->usedMem->prepare();

    vq->desc  = vq->descMem->getBytesNoCopy();
    vq->avail = vq->availMem->getBytesNoCopy();
    vq->used  = vq->usedMem->getBytesNoCopy();
    bzero(vq->desc, descBytes);
    bzero(vq->avail, availBytes);
    bzero(vq->used, usedBytes);
    __sync_synchronize();

    IOByteCount descSegLen = 0, availSegLen = 0, usedSegLen = 0;
    uint64_t descPhys  = vq->descMem->getPhysicalSegment(0, &descSegLen, 0);
    uint64_t availPhys = vq->availMem->getPhysicalSegment(0, &availSegLen, 0);
    uint64_t usedPhys  = vq->usedMem->getPhysicalSegment(0, &usedSegLen, 0);
    if (!descPhys || descSegLen < descBytes ||
        !availPhys || availSegLen < availBytes ||
        !usedPhys || usedSegLen < usedBytes) {
        freeQueue(vq);
        return false;
    }

    w64(fCommonCfg + kCommonQueueDesc, descPhys);
    w64(fCommonCfg + kCommonQueueDriver, availPhys);
    w64(fCommonCfg + kCommonQueueDevice, usedPhys);
    w16(fCommonCfg + kCommonQueueSize, vq->queueSize);
    OSSynchronizeIO();
    w16(fCommonCfg + kCommonQueueEnable, 1);
    OSSynchronizeIO();

    vq->notifyAddr = fNotifyCfg +
        (size_t)r16(fCommonCfg + kCommonQueueNotifyOff) * fNotifyOffMultiplier;
    return true;
}

void
IOVirtIOTransport::freeQueue(VirtQueue *vq)
{
    if (fCommonCfg && vq->queueSize) {
        w16(fCommonCfg + kCommonQueueSelect, vq->queueIndex);
        w16(fCommonCfg + kCommonQueueEnable, 0);
        OSSynchronizeIO();
    }
    if (vq->descMem)  { vq->descMem->complete();  vq->descMem->release();  vq->descMem = 0; }
    if (vq->availMem) { vq->availMem->complete(); vq->availMem->release(); vq->availMem = 0; }
    if (vq->usedMem)  { vq->usedMem->complete();  vq->usedMem->release();  vq->usedMem = 0; }
    vq->desc = vq->avail = vq->used = 0;
    vq->queueSize = 0;
}

uint16_t
IOVirtIOTransport::addDescChain(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count)
{
    VRingDesc *desc = (VRingDesc *)vq->desc;
    uint16_t head = 0, prev = 0;

    if (vq->stalled) {
        volatile VRingUsedHdr *uh = (volatile VRingUsedHdr *)vq->used;
        OSSynchronizeIO();
        vq->lastUsedIdx = uh->idx;
        vq->stalled = false;
    }

    for (unsigned i = 0; i < count; i++) {
        uint16_t d = (uint16_t)((vq->nextFreeDesc + i) % vq->queueSize);
        if (i == 0) head = d;

        desc[d].addr  = entries[i].addr;
        desc[d].len   = entries[i].len;
        desc[d].flags = entries[i].write ? VRING_DESC_F_WRITE : 0;
        if (entries[i].indirect)
            desc[d].flags |= VRING_DESC_F_INDIRECT;
        if (i + 1 < count) {
            desc[d].flags |= VRING_DESC_F_NEXT;
            desc[d].next = (uint16_t)((vq->nextFreeDesc + i + 1) % vq->queueSize);
        } else {
            desc[d].next = 0;
        }
        prev = d;
    }
    (void)prev;
    vq->nextFreeDesc = (uint16_t)(vq->nextFreeDesc + count);

    volatile VRingAvailHdr *ah = (volatile VRingAvailHdr *)vq->avail;
    volatile uint16_t *ring = (volatile uint16_t *)((uint8_t *)vq->avail + sizeof(VRingAvailHdr));
    ring[ah->idx % vq->queueSize] = head;
    __sync_synchronize();
    ah->idx = (uint16_t)(ah->idx + 1);
    __sync_synchronize();

    return head;
}

void
IOVirtIOTransport::notify(VirtQueue *vq)
{
    __sync_synchronize();
    OSSynchronizeIO();
    w16(vq->notifyAddr, vq->queueIndex);
    OSSynchronizeIO();
}

bool
IOVirtIOTransport::hasCompleted(const VirtQueue *vq) const
{
    if (!vq || !vq->used)
        return false;
    volatile VRingUsedHdr *uh = (volatile VRingUsedHdr *)vq->used;
    return uh->idx != vq->lastUsedIdx;
}

bool
IOVirtIOTransport::popUsed(VirtQueue *vq, uint16_t *outId, uint32_t *outLen)
{
    if (!vq || !vq->used)
        return false;
    volatile VRingUsedHdr *uh = (volatile VRingUsedHdr *)vq->used;
    if (uh->idx == vq->lastUsedIdx)
        return false;
    __sync_synchronize();
    volatile VRingUsedElem *ring = (volatile VRingUsedElem *)((uint8_t *)vq->used + sizeof(VRingUsedHdr));
    volatile VRingUsedElem *elem = &ring[vq->lastUsedIdx % vq->queueSize];
    uint32_t id  = elem->id;
    uint32_t len = elem->len;
    __sync_synchronize();
    vq->lastUsedIdx = (uint16_t)(vq->lastUsedIdx + 1);
    if (outId)  *outId  = (uint16_t)id;
    if (outLen) *outLen = len;
    return true;
}

void
IOVirtIOTransport::setInterruptsEnabled(VirtQueue *vq, bool enabled)
{
    if (!vq || !vq->avail)
        return;
    volatile VRingAvailHdr *ah = (volatile VRingAvailHdr *)vq->avail;
    ah->flags = enabled ? 0 : VRING_AVAIL_F_NO_INTERRUPT;
    __sync_synchronize();
}

static const unsigned kMaxBackoffUsecs = 64;

bool
IOVirtIOTransport::pollForCompletion(VirtQueue *vq, unsigned timeoutMs, uint32_t *outLen, uint16_t *outId)
{
    volatile VRingUsedHdr *uh = (volatile VRingUsedHdr *)vq->used;

    if (uh->idx == vq->lastUsedIdx) {
        if (timeoutMs == 0)
            return false; // non-blocking: nothing ready yet

        // P8-PERF-1: Short bounded exponential backoff (1..32 us, <= 64 us total)
        // for cache-hot completions, then yield via IOSleep(1) against a monotonic
        // uptime deadline so we never busy-spin during boot or under emulation.
        unsigned backoffUs = 1;
        unsigned spunUs = 0;
        while (uh->idx == vq->lastUsedIdx && spunUs < kMaxBackoffUsecs) {
            IODelay(backoffUs);
            spunUs += backoffUs;
            if (backoffUs < 32) backoffUs <<= 1;
        }

        if (uh->idx == vq->lastUsedIdx) {
            uint64_t deadline, now;
            clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);
            while (uh->idx == vq->lastUsedIdx) {
                IOSleep(1);
                clock_get_uptime(&now);
                if (now >= deadline) {
                    vq->stalled = true; // resynced by the next addDescChain
                    return false;
                }
            }
        }
    }

    OSSynchronizeIO();

    if (outLen || outId) {
        VRingUsedElem *ring = (VRingUsedElem *)((uint8_t *)vq->used + sizeof(VRingUsedHdr));
        VRingUsedElem *elem = &ring[vq->lastUsedIdx % vq->queueSize];
        if (outLen) *outLen = elem->len;
        if (outId)  *outId  = (uint16_t)elem->id;
    }
    vq->lastUsedIdx = (uint16_t)(vq->lastUsedIdx + 1);
    return true;
}

void
IOVirtIOTransport::enableFreeList(VirtQueue *vq)
{
    VRingDesc *desc = (VRingDesc *)vq->desc;

    for (uint16_t i = 0; i < vq->queueSize; i++) {
        desc[i].flags = 0;
        desc[i].next = (uint16_t)(i + 1);
    }
    vq->freeHead = 0;
    vq->numFree = vq->queueSize;
    vq->useFreeList = true;
}

int
IOVirtIOTransport::addDescChainFree(VirtQueue *vq, const VirtIOChainEntry *entries, unsigned count)
{
    VRingDesc *desc = (VRingDesc *)vq->desc;

    if (!vq->useFreeList || count == 0 || count > vq->numFree)
        return -1;

    uint16_t head = vq->freeHead, d = head;
    for (unsigned i = 0; i < count; i++) {
        uint16_t next = desc[d].next;
        desc[d].addr  = entries[i].addr;
        desc[d].len   = entries[i].len;
        desc[d].flags = entries[i].write ? VRING_DESC_F_WRITE : 0;
        if (entries[i].indirect)
            desc[d].flags |= VRING_DESC_F_INDIRECT;
        if (i + 1 < count)
            desc[d].flags |= VRING_DESC_F_NEXT;
        else
            vq->freeHead = next;
        d = next;
    }
    vq->numFree = (uint16_t)(vq->numFree - count);

    volatile VRingAvailHdr *ah = (volatile VRingAvailHdr *)vq->avail;
    volatile uint16_t *ring = (volatile uint16_t *)((uint8_t *)vq->avail + sizeof(VRingAvailHdr));
    ring[ah->idx % vq->queueSize] = head;
    __sync_synchronize();
    ah->idx = (uint16_t)(ah->idx + 1);
    __sync_synchronize();

    return head;
}

void
IOVirtIOTransport::freeDescChain(VirtQueue *vq, uint16_t head)
{
    if (!vq || !vq->desc || head >= vq->queueSize)
        return;
    VRingDesc *desc = (VRingDesc *)vq->desc;
    uint16_t d = head, n = 1;

    while ((desc[d].flags & VRING_DESC_F_NEXT) && n < vq->queueSize) {
        uint16_t next = desc[d].next;
        if (next >= vq->queueSize)
            break;
        d = next;
        n++;
    }
    desc[d].flags = 0;
    desc[d].next = vq->freeHead;
    vq->freeHead = head;
    if ((unsigned)vq->numFree + n <= vq->queueSize)
        vq->numFree = (uint16_t)(vq->numFree + n);
    else
        vq->numFree = vq->queueSize;
}

bool
IOVirtIOTransport::sharedMemoryRegion(uint8_t shmid, uint64_t *outPhys, uint64_t *outLength)
{
    for (unsigned i = 0; i < fShmCount; i++) {
        if (fShm[i].id != shmid || !fPCIDevice)
            continue;

        UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + fShm[i].bar * 4);
        uint32_t lo = fPCIDevice->configRead32(reg);
        if (lo & 0x1)
            return false;
        uint64_t base = lo & ~0x0fULL;
        if ((lo & 0x6) == 0x4)
            base |= (uint64_t)fPCIDevice->configRead32((UInt8)(reg + 4)) << 32;
        if (!base)
            return false;

        *outPhys = base + fShm[i].offset;
        *outLength = fShm[i].length;
        return true;
    }
    return false;
}
