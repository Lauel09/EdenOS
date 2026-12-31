/*
 * IOVirtIOTransport.cpp - thin C++ wrapper over the ported FreeBSD VirtIO
 * transport and virtqueue implementation.
 *
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include "IOVirtIOTransport.h"
#include "IOVirtIOBridge.h"
#include "IOVirtIOFreeBSD.h"

#include <IOKit/IOLib.h>

IOVirtIOTransport::IOVirtIOTransport()
    : fPCIDevice(0), fPciDev(0), fChild(0), fAttached(false),
      fHaveFeatures(false), fHaveFeatureHigh(false), fDriverOk(false),
      fDevFeatLo(0), fDevFeatHi(0), fComCfgMap(0), fCommonCfg(0),
      fDevCfgMap(0), fDeviceCfg(0),
      fMaxQueueIndex(0), fCookieSeq(0)
{
    for (unsigned i = 0; i < 8; i++)
        fQueues[i] = 0;
}

// Offsets from the VirtIO 1.x PCI capability and common configuration layout.
static const UInt8    kCapIdVendor = 0x09;
static const UInt8    kCfgCommon = 1;
static const UInt8    kCfgDevice = 4;
static const unsigned kCommonStatus = 20;

// The device status and device-specific registers the drivers read directly.
void
IOVirtIOTransport::mapConfig(IOPCIDevice *pci)
{
    IOByteCount capOffset = 0;
    while (pci->extendedFindPCICapability(kCapIdVendor, &capOffset) != 0) {
        UInt8 base = (UInt8)capOffset;
        UInt8 type = pci->configRead8((UInt8)(base + 3));
        if (!(type == kCfgCommon && !fComCfgMap) &&
            !(type == kCfgDevice && !fDevCfgMap))
            continue;
        UInt8 bar  = pci->configRead8((UInt8)(base + 4));
        UInt32 off = pci->configRead32((UInt8)(base + 8));
        uint8_t *barBase = 0;
        uint64_t barLen = 0, barPhys = 0;
        void *map = eden_io_barmap_create(pci, bar, &barBase, &barLen,
            &barPhys);
        if (!map)
            continue;
        if ((uint64_t)off >= barLen) {
            eden_io_barmap_destroy(map);
            continue;
        }
        if (type == kCfgCommon) {
            fComCfgMap = map;
            fCommonCfg = barBase + off;
        } else {
            fDevCfgMap = map;
            fDeviceCfg = barBase + off;
        }
    }
}

bool
IOVirtIOTransport::attach(IOPCIDevice *pci)
{
    if (!pci)
        return false;
    fPCIDevice = pci;
    for (unsigned i = 0; i < 8; i++)
        fQueues[i] = 0;
    fMaxQueueIndex = 0;
    fHaveFeatures = false;
    fHaveFeatureHigh = false;
    fDriverOk = false;
    fPciDev = eden_vio_pci_attach(pci);
    if (!fPciDev) {
        IOLog("IOVirtIOTransport: FreeBSD virtio_pci attach failed\n");
        return false;
    }
    fChild = eden_vio_child(fPciDev);
    if (!fChild) {
        IOLog("IOVirtIOTransport: no virtio child device\n");
        eden_vio_pci_detach(fPciDev);
        fPciDev = 0;
        return false;
    }
    mapConfig(pci);
    fAttached = true;
    return true;
}

void
IOVirtIOTransport::detach()
{
    if (fAttached && fPciDev)
        eden_vio_pci_detach(fPciDev);
    if (fDevCfgMap) {
        eden_io_barmap_destroy(fDevCfgMap);
        fDevCfgMap = 0;
    }
    fDeviceCfg = 0;
    if (fComCfgMap) {
        eden_io_barmap_destroy(fComCfgMap);
        fComCfgMap = 0;
    }
    fCommonCfg = 0;
    fPciDev = 0;
    fChild = 0;
    fAttached = false;
    fDriverOk = false;
    for (unsigned i = 0; i < 8; i++)
        fQueues[i] = 0;
    fMaxQueueIndex = 0;
    fPCIDevice = 0;
}

uint32_t
IOVirtIOTransport::deviceFeaturesLow()
{
    if (!fChild)
        return 0;
    if (!fHaveFeatures) {
        uint32_t lo = 0, hi = 0;
        if (eden_vio_device_features(fChild, &lo, &hi) != 0)
            return 0;
        fDevFeatLo = lo;
        fDevFeatHi = hi;
        fHaveFeatures = true;
    }
    return fDevFeatLo;
}

uint32_t
IOVirtIOTransport::deviceFeaturesHigh()
{
    (void)deviceFeaturesLow();
    fHaveFeatureHigh = true;
    return fDevFeatHi;
}

bool
IOVirtIOTransport::negotiateFeatures(uint32_t driverFeatureBitsLow)
{
    return negotiateFeatures(driverFeatureBitsLow, 0);
}

bool
IOVirtIOTransport::negotiateFeatures(uint32_t driverFeatureBitsLow,
    uint32_t driverFeatureBitsHigh)
{
    if (!fChild)
        return false;
    uint32_t devHi = deviceFeaturesHigh();
    if (!(devHi & VIRTIO_F_VERSION_1_HI)) {
        IOLog("IOVirtIOTransport: device does not offer VIRTIO_F_VERSION_1\n");
        return false;
    }
    if (eden_vio_negotiate(fChild, driverFeatureBitsLow,
        driverFeatureBitsHigh) != 0) {
        IOLog("IOVirtIOTransport: feature negotiation failed\n");
        return false;
    }
    return true;
}

bool
IOVirtIOTransport::initQueue(VirtQueue *vq, uint16_t index, uint16_t size)
{
    if (!vq || !fChild)
        return false;
    uint16_t maxSize = eden_vio_max_vq_size(fChild, index);
    if (maxSize == 0)
        return false;
    if (size > maxSize)
        size = maxSize;
    bzero(vq, sizeof(*vq));
    vq->queueIndex = index;
    vq->requestedSize = size;
    vq->queueSize = size;
    vq->initialized = 1;
    if (index < 8) {
        fQueues[index] = vq;
        if (index > fMaxQueueIndex)
            fMaxQueueIndex = index;
    }
    return true;
}

void
IOVirtIOTransport::freeQueue(VirtQueue *vq)
{
    if (!vq)
        return;
    if (vq->queueIndex < 8 && fQueues[vq->queueIndex] == vq)
        fQueues[vq->queueIndex] = 0;
    vq->vq = 0;
    vq->allocated = 0;
    vq->initialized = 0;
}

void
IOVirtIOTransport::allocateQueuesLocked()
{
    if (!fChild || fMaxQueueIndex >= 8)
        return;
    unsigned nvqs = fMaxQueueIndex + 1;
    for (unsigned i = 0; i < nvqs; i++) {
        if (!fQueues[i] || !fQueues[i]->initialized) {
            IOLog("IOVirtIOTransport: queue index %u missing\n", i);
            return;
        }
        if (fQueues[i]->allocated)
            return;
    }
    void *vqs[8];
    uint16_t sizes[8];
    for (unsigned i = 0; i < 8; i++) {
        vqs[i] = 0;
        sizes[i] = 0;
    }
    int err = eden_vio_alloc_virtqueues(fChild, (int)nvqs, vqs, sizes);
    if (err != 0) {
        IOLog("IOVirtIOTransport: virtqueue allocation failed: %d\n", err);
        return;
    }
    for (unsigned i = 0; i < nvqs; i++) {
        VirtQueue *vq = fQueues[i];
        vq->vq = vqs[i];
        vq->queueSize = sizes[i] ? sizes[i] : vq->requestedSize;
        vq->allocated = (vq->vq != 0);
        if (vq->allocated && vq->intrStateSet) {
            if (vq->intrDisabled)
                eden_vio_vq_disable_intr(vq->vq);
            else
                (void)eden_vio_vq_enable_intr(vq->vq);
        }
    }
}

void
IOVirtIOTransport::setDriverOk()
{
    if (!fChild || fDriverOk)
        return;
    allocateQueuesLocked();
    for (unsigned i = 0; i <= fMaxQueueIndex && i < 8; i++) {
        if (fQueues[i] && fQueues[i]->initialized && !fQueues[i]->allocated) {
            IOLog("IOVirtIOTransport: not setting DRIVER_OK, queue %u missing\n",
                i);
            return;
        }
    }
    eden_vio_set_driver_ok(fChild);
    fDriverOk = true;
}

bool
IOVirtIOTransport::isDeviceOk()
{
    if (!fAttached || !fDriverOk || !fCommonCfg)
        return false;
    uint8_t status = eden_io_mmio_read1(fCommonCfg + kCommonStatus);
    return (status & VIRTIO_STATUS_DRIVER_OK) &&
        !(status & VIRTIO_STATUS_DEVICE_NEEDS_RESET);
}

uint8_t
IOVirtIOTransport::readIsr()
{
    if (!fChild)
        return 0;
    return eden_vio_read_isr(fChild);
}

bool
IOVirtIOTransport::setMsixVectors(VirtQueue *vq, uint16_t queueVector,
    uint16_t configVector)
{
    if (!fChild || !vq)
        return false;
    return eden_vio_register_msix(fChild, vq->queueIndex, queueVector,
        configVector) == 0;
}

int
IOVirtIOTransport::enqueueChain(VirtQueue *vq, const VirtIOChainEntry *entries,
    unsigned count, bool wantFree)
{
    if (!vq || !vq->vq || !entries || count == 0 || count > 4096)
        return -1;
    (void)wantFree;
    uint64_t addrs[64];
    uint32_t lens[64];
    uint8_t writes[64];
    uint64_t *a = addrs;
    uint32_t *l = lens;
    uint8_t *w = writes;
    if (count > 64) {
        a = (uint64_t *)IOMalloc(sizeof(uint64_t) * count);
        l = (uint32_t *)IOMalloc(sizeof(uint32_t) * count);
        w = (uint8_t *)IOMalloc(sizeof(uint8_t) * count);
        if (!a || !l || !w) {
            if (a) IOFree(a, sizeof(uint64_t) * count);
            if (l) IOFree(l, sizeof(uint32_t) * count);
            if (w) IOFree(w, sizeof(uint8_t) * count);
            return -1;
        }
    }
    for (unsigned i = 0; i < count; i++) {
        a[i] = entries[i].addr;
        l[i] = entries[i].len;
        w[i] = entries[i].write ? 1 : 0;
    }
    uint32_t seq = __sync_fetch_and_add(&fCookieSeq, 1) + 1;
    if (seq == 0)
        seq = __sync_fetch_and_add(&fCookieSeq, 1) + 1;
    int err = eden_vio_enqueue_chain(vq->vq, a, l, w, count,
        (void *)(uintptr_t)seq);
    if (count > 64) {
        IOFree(a, sizeof(uint64_t) * count);
        IOFree(l, sizeof(uint32_t) * count);
        IOFree(w, sizeof(uint8_t) * count);
    }
    return err == 0 ? (int)(seq & 0x7fff) : -1;
}

uint16_t
IOVirtIOTransport::addDescChain(VirtQueue *vq, const VirtIOChainEntry *entries,
    unsigned count)
{
    if (vq && vq->vq && vq->stalled) {
        // Late answers to abandoned requests must not satisfy the next wait.
        while (eden_vio_vq_dequeue(vq->vq, 0))
            ;
        vq->stalled = 0;
    }
    int r = enqueueChain(vq, entries, count, false);
    return r < 0 ? 0xffff : (uint16_t)r;
}

int
IOVirtIOTransport::addDescChainFree(VirtQueue *vq,
    const VirtIOChainEntry *entries, unsigned count)
{
    return enqueueChain(vq, entries, count, true);
}

void
IOVirtIOTransport::notify(VirtQueue *vq)
{
    if (vq && vq->vq)
        eden_vio_vq_notify(vq->vq);
}

bool
IOVirtIOTransport::hasCompleted(const VirtQueue *vq) const
{
    if (!vq || !vq->vq)
        return false;
    return eden_vio_vq_nused(vq->vq) > 0;
}

bool
IOVirtIOTransport::popUsed(VirtQueue *vq, uint16_t *outId, uint32_t *outLen)
{
    if (!vq || !vq->vq)
        return false;
    uint32_t len = 0;
    void *cookie = eden_vio_vq_dequeue(vq->vq, &len);
    if (!cookie)
        return false;
    if (outId)
        *outId = (uint16_t)((uintptr_t)cookie & 0x7fff);
    if (outLen)
        *outLen = len;
    return true;
}

bool
IOVirtIOTransport::pollForCompletion(VirtQueue *vq, unsigned timeoutMs,
    uint32_t *outLen, uint16_t *outId)
{
    if (!vq || !vq->vq)
        return false;
    uint64_t start = eden_io_now_ms();
    unsigned spins = 0;
    for (;;) {
        uint32_t len = 0;
        void *cookie = eden_vio_vq_dequeue(vq->vq, &len);
        if (cookie) {
            if (outId)
                *outId = (uint16_t)((uintptr_t)cookie & 0x7fff);
            if (outLen)
                *outLen = len;
            return true;
        }
        if (timeoutMs == 0)
            return false;
        if (eden_io_now_ms() - start >= timeoutMs) {
            vq->stalled = 1;
            return false;
        }
        if (++spins < 8)
            eden_io_delay_us(50);
        else
            eden_io_sleep_ms(1);
    }
}

void
IOVirtIOTransport::setInterruptsEnabled(VirtQueue *vq, bool enabled)
{
    if (!vq)
        return;
    vq->intrStateSet = 1;
    vq->intrDisabled = enabled ? 0 : 1;
    if (vq->vq) {
        if (enabled)
            (void)eden_vio_vq_enable_intr(vq->vq);
        else
            eden_vio_vq_disable_intr(vq->vq);
    }
}

void
IOVirtIOTransport::enableFreeList(VirtQueue *vq)
{
    if (vq)
        vq->useFreeList = 1;
}

void
IOVirtIOTransport::freeDescChain(VirtQueue *vq, uint16_t head)
{
    (void)vq;
    (void)head;
    /* The FreeBSD virtqueue frees the descriptors during dequeue. */
}

bool
IOVirtIOTransport::sharedMemoryRegion(uint8_t shmid, uint64_t *outPhys,
    uint64_t *outLength)
{
    if (!fPCIDevice)
        return false;
    return eden_io_pci_shm_lookup(fPCIDevice, shmid, outPhys,
        outLength) != 0;
}
