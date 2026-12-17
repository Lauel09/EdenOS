/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenVirtIONet: virtio-pci network adapter -> IONetworkingFamily.
 *
 * Subclasses IOEthernetController (Apple IONetworkingFamily, in-tree import
 * at Kernel/Extensions/IONetworkingFamily). The family creates the
 * IOEthernetInterface that the network stack attaches as BSD en0; this
 * driver only moves frames between mbufs and the virtio queues.
 *
 * Transport: virtio 1.0 modern PCI (spec s4.1.4 common/notify/device
 * capabilities), queue 0 = receive, queue 1 = transmit, one descriptor per
 * frame with a 10-byte virtio_net_hdr (no MRG_RXBUF, no checksum or GSO
 * offload negotiated). Discovery is PCI matching (IOPCIFamily enumerates
 * the ECAM ranges); BARs come from the vendor capability list at run time.
 * No machine address, IRQ or device layout is compiled in. Completion is
 * polled from an IOTimerEventSource and device interrupts are suppressed
 * via VRING_AVAIL_F_NO_INTERRUPT, so the same code runs on any virtio-net
 * PCI function (QEMU or real hardware, either architecture).
 *
 * Eden-original. Virtio constants from the virtio 1.0 specification;
 * transport pattern follows EdenVirtIOHID (same tree, Eden-original).
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IOEthernetInterface.h>
#include <IOKit/network/IONetworkMedium.h>
#include <IOKit/network/IOBasicOutputQueue.h>
#include <IOKit/network/IOOutputQueue.h>
#include <sys/mbuf.h>

#define VIRTIO_IN_VENDOR        0x1af4
#define PCI_CFG_COMMAND         0x04
#define PCI_CFG_CAP_PTR         0x34
#define PCI_CMD_MEM_BM          0x0006

#define PCI_CAP_ID_VNDR         0x09
#define VIRTIO_PCI_CAP_COMMON   1
#define VIRTIO_PCI_CAP_NOTIFY   2
#define VIRTIO_PCI_CAP_ISR      3
#define VIRTIO_PCI_CAP_DEVICE   4

/* virtio_pci_common_cfg (spec 1.0 s4.1.4.1) */
#define VC_DEVICE_STATUS        0x14
#define VC_QUEUE_SELECT         0x16
#define VC_QUEUE_SIZE           0x18
#define VC_QUEUE_ENABLE         0x1c
#define VC_QUEUE_DESC           0x20
#define VC_QUEUE_AVAIL          0x28
#define VC_QUEUE_USED           0x30

#define VIRTIO_STATUS_ACK               0x01
#define VIRTIO_STATUS_DRIVER            0x02
#define VIRTIO_STATUS_DRIVER_OK         0x04
#define VIRTIO_STATUS_FEATURES_OK       0x08
#define VIRTIO_STATUS_RESET             0x00

/* virtio-net features (spec 5.1.3) */
#define VIRTIO_NET_F_MAC                (1u << 5)
#define VIRTIO_NET_F_STATUS             (1u << 16)
#define VIRTIO_F_VERSION_1              32

#define VRING_DESC_F_WRITE      0x2
#define VRING_AVAIL_F_NO_INTERRUPT 0x1
#define VQ_MAX                  256
#define NET_HDR_LEN             10      /* virtio_net_hdr, no MRG_RXBUF */
#define SLOT_SIZE               2048    /* hdr + max frame (1518) */
#define POLL_FAST_US            200
#define POLL_IDLE_US            5000
#define POLL_IRQ_FALLBACK_US    50000

struct vring_desc {
    UInt64 addr;
    UInt32 len;
    UInt16 flags;
    UInt16 next;
} __attribute__((packed));

struct vring_used_elem {
    UInt32 id;
    UInt32 len;
} __attribute__((packed));

struct virtQueue {
    IOBufferMemoryDescriptor *ringMem;
    UInt8                    *ring;
    UInt16                    qnum;
    UInt16                    lastUsed;
    UInt16                    availIdx;
    IOBufferMemoryDescriptor **slotMem;
    UInt8                   **slotPtr;
    UInt64                   *slotPhys;
    bool                     *inUse;    /* tx only */
};

class EdenVirtIONet : public IOEthernetController
{
    OSDeclareDefaultStructors(EdenVirtIONet);
private:
    IOPCIDevice            *fProvider;
    IOMemoryMap            *fCommonMap;
    IOMemoryMap            *fNotifyMap;
    IOMemoryMap            *fIsrMap;
    IOMemoryMap            *fDeviceMap;
    volatile UInt8         *fCommon;
    volatile UInt8         *fNotify;
    volatile UInt8         *fIsr;
    volatile UInt8         *fDevice;
    UInt32                  fNotifyMult;
    UInt8                   fMac[kIOEthernetAddressSize];
    bool                    fLinkUp;
    struct virtQueue        fRxQ;
    struct virtQueue        fTxQ;
    IONetworkInterface     *fInterface;
    IONetworkMedium        *fMedium;
    IOWorkLoop             *fWorkLoop;
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource     *fTimer;
    IOLock                 *fLock;
    bool                    fStarted;
    bool                    fIrqEnabled;
    UInt32                  fNetHdrLen;
    UInt32                  fTxKicks;
    UInt32                  fRxDone;
    UInt32                  fTxDone;
    UInt32                  fPolls;

    bool mapCaps(IOPCIDevice *pci);
    IOMemoryMap *mapBar(IOPCIDevice *pci, UInt8 bar);
    bool setupQueue(struct virtQueue *q, UInt16 index, bool isRx);
    void freeQueue(struct virtQueue *q);
    void kick(UInt16 index);
    UInt32 pollRx(void);
    UInt32 pollTx(void);
    bool drainQueues(void);
    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count);
    static void timerFired(OSObject *owner, IOTimerEventSource *sender);
public:
    virtual bool init(OSDictionary *dict = 0) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;

    virtual IOReturn getHardwareAddress(IOEthernetAddress *addrP) APPLE_KEXT_OVERRIDE;
    virtual UInt32 outputPacket(mbuf_t m, void *param) APPLE_KEXT_OVERRIDE;
    virtual IOOutputQueue *createOutputQueue() APPLE_KEXT_OVERRIDE;
protected:
    virtual IOReturn enable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual IOReturn disable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setMulticastMode(bool active) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setPromiscuousMode(bool active) APPLE_KEXT_OVERRIDE;
};

#define super IOEthernetController
OSDefineMetaClassAndStructors(EdenVirtIONet, IOEthernetController);

bool EdenVirtIONet::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    fProvider = 0;
    fCommonMap = fNotifyMap = fIsrMap = fDeviceMap = 0;
    fCommon = fNotify = fIsr = fDevice = 0;
    fNotifyMult = 0;
    bzero(fMac, sizeof(fMac));
    fLinkUp = false;
    bzero(&fRxQ, sizeof(fRxQ));
    bzero(&fTxQ, sizeof(fTxQ));
    fInterface = 0;
    fMedium = 0;
    fWorkLoop = 0;
    fInterrupt = 0;
    fTimer = 0;
    fLock = 0;
    fStarted = false;
    fIrqEnabled = false;
    fNetHdrLen = NET_HDR_LEN;
    fTxKicks = 0;
    fRxDone = 0;
    fTxDone = 0;
    fPolls = 0;
    return true;
}

IOMemoryMap *
EdenVirtIONet::mapBar(IOPCIDevice *pci, UInt8 bar)
{
    UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + bar * 4);
    IOMemoryMap *map = pci->mapDeviceMemoryWithRegister(reg, 0);
    IODeviceMemory *mem;
    UInt32 lo, hi = 0, loMask, hiMask = 0;
    UInt64 addr, mask;

    if (map)
        return map;
    lo = pci->configRead32(reg);
    if (lo & 1)
        return 0;
    if (((lo >> 1) & 3) == 2) {
        hi = pci->configRead32(reg + 4);
        pci->configWrite32(reg, 0xffffffff);
        pci->configWrite32(reg + 4, 0xffffffff);
        loMask = pci->configRead32(reg);
        hiMask = pci->configRead32(reg + 4);
        pci->configWrite32(reg, lo);
        pci->configWrite32(reg + 4, hi);
        addr = ((UInt64)hi << 32) | (lo & ~0xfULL);
        mask = ((UInt64)hiMask << 32) | (loMask & ~0xfULL);
    } else {
        pci->configWrite32(reg, 0xffffffff);
        loMask = pci->configRead32(reg);
        pci->configWrite32(reg, lo);
        addr = lo & ~0xfULL;
        mask = loMask & ~0xfULL;
    }
    if (addr == 0 || mask == 0) {
        IOLog("EdenVirtIONet: BAR%u unusable addr=0x%llx mask=0x%llx\n",
            (unsigned)bar, (unsigned long long)addr,
            (unsigned long long)mask);
        return 0;
    }
    mem = IODeviceMemory::withRange((IOPhysicalAddress)addr,
        (IOPhysicalLength)(~mask + 1));
    if (!mem)
        return 0;
    map = mem->map();
    mem->release();
    if (map)
        IOLog("EdenVirtIONet: BAR%u mapped directly at 0x%llx\n",
            (unsigned)bar, (unsigned long long)addr);
    return map;
}

bool
EdenVirtIONet::mapCaps(IOPCIDevice *pci)
{
    UInt8 cap = pci->configRead8(PCI_CFG_CAP_PTR);
    int guard = 0;

    while (cap && guard++ < 32) {
        UInt8 next = pci->configRead8((UInt8)(cap + 1));
        UInt8 id = pci->configRead8((UInt8)(cap + 3));

        if (pci->configRead8(cap) == PCI_CAP_ID_VNDR &&
            (id == VIRTIO_PCI_CAP_COMMON || id == VIRTIO_PCI_CAP_NOTIFY ||
             id == VIRTIO_PCI_CAP_ISR || id == VIRTIO_PCI_CAP_DEVICE)) {
            UInt8 bar = pci->configRead8((UInt8)(cap + 4));
            UInt32 off = pci->configRead32((UInt8)(cap + 8));
            UInt32 mult = (id == VIRTIO_PCI_CAP_NOTIFY) ?
                pci->configRead32((UInt8)(cap + 16)) : 0;
            IOMemoryMap *map;

            if (bar >= 6)
                return false;
            map = mapBar(pci, bar);
            if (!map) {
                IOLog("EdenVirtIONet: BAR%u map failed\n", bar);
                return false;
            }
            if (id == VIRTIO_PCI_CAP_COMMON) {
                fCommonMap = map;
                fCommon = (volatile UInt8 *)map->getVirtualAddress() + off;
            } else if (id == VIRTIO_PCI_CAP_NOTIFY) {
                fNotifyMap = map;
                fNotify = (volatile UInt8 *)map->getVirtualAddress() + off;
                fNotifyMult = mult;
            } else if (id == VIRTIO_PCI_CAP_ISR) {
                fIsrMap = map;
                fIsr = (volatile UInt8 *)map->getVirtualAddress() + off;
            } else {
                fDeviceMap = map;
                fDevice = (volatile UInt8 *)map->getVirtualAddress() + off;
            }
        }
        cap = next;
    }
    return fCommon && fNotify && fDevice;
}

static UInt8 *
vringAvail(struct virtQueue *q)
{
    return q->ring + (UInt32)q->qnum * sizeof(struct vring_desc);
}

static UInt8 *
vringUsed(struct virtQueue *q)
{
    UInt8 *avail = vringAvail(q);
    return (UInt8 *)(((uintptr_t)(avail + 4 + (UInt32)q->qnum * 2 + 2) + 3) & ~(uintptr_t)3);
}

bool
EdenVirtIONet::setupQueue(struct virtQueue *q, UInt16 index, bool isRx)
{
    UInt16 qsize, i;
    UInt64 ringPhys;
    struct vring_desc *desc;
    UInt16 *availRing;
    UInt8 *avail, *used;

    *(volatile UInt16 *)(fCommon + VC_QUEUE_SELECT) = index;
    qsize = *(volatile UInt16 *)(fCommon + VC_QUEUE_SIZE);
    if (qsize == 0) {
        IOLog("EdenVirtIONet: queue %u size 0\n", (unsigned)index);
        return false;
    }
    if (qsize > VQ_MAX)
        qsize = VQ_MAX;
    q->qnum = qsize;

    q->ringMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        16384, 0x00000000FFFFF000ULL);
    if (!q->ringMem) {
        IOLog("EdenVirtIONet: queue %u ring alloc failed\n", (unsigned)index);
        return false;
    }
    q->ring = (UInt8 *)q->ringMem->getBytesNoCopy();
    bzero(q->ring, 16384);
    ringPhys = q->ringMem->getPhysicalAddress();

    q->slotMem = (IOBufferMemoryDescriptor **)IONew(IOBufferMemoryDescriptor *, qsize);
    q->slotPtr = (UInt8 **)IONew(UInt8 *, qsize);
    q->slotPhys = (UInt64 *)IONew(UInt64, qsize);
    if (!isRx)
        q->inUse = (bool *)IONew(bool, qsize);
    if (!q->slotMem || !q->slotPtr || !q->slotPhys || (!isRx && !q->inUse)) {
        IOLog("EdenVirtIONet: queue %u slot table alloc failed\n", (unsigned)index);
        return false;
    }
    for (i = 0; i < qsize; i++) {
        q->slotMem[i] = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task,
            kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            SLOT_SIZE, 0x00000000FFFFF000ULL);
        if (!q->slotMem[i]) {
            IOLog("EdenVirtIONet: queue %u slot %u alloc failed\n",
                (unsigned)index, (unsigned)i);
            return false;
        }
        q->slotPtr[i] = (UInt8 *)q->slotMem[i]->getBytesNoCopy();
        q->slotPhys[i] = q->slotMem[i]->getPhysicalAddress();
        bzero(q->slotPtr[i], SLOT_SIZE);
        if (q->inUse)
            q->inUse[i] = false;
    }

    desc = (struct vring_desc *)q->ring;
    avail = vringAvail(q);
    used = vringUsed(q);
    availRing = (UInt16 *)(avail + 4);
    *(volatile UInt16 *)avail = VRING_AVAIL_F_NO_INTERRUPT;

    for (i = 0; i < qsize; i++) {
        desc[i].addr = q->slotPhys[i];
        desc[i].len = SLOT_SIZE;
        desc[i].flags = isRx ? VRING_DESC_F_WRITE : 0;
        desc[i].next = 0;
        if (isRx) {
            availRing[i] = i;
            if (q->inUse)
                q->inUse[i] = true;
        }
    }
    if (isRx) {
        *(volatile UInt16 *)(avail + 2) = qsize;
        q->availIdx = qsize;
    }
    q->lastUsed = 0;

    *(volatile UInt16 *)(fCommon + VC_QUEUE_SELECT) = index;
    *(volatile UInt64 *)(fCommon + VC_QUEUE_DESC) = ringPhys;
    *(volatile UInt64 *)(fCommon + VC_QUEUE_AVAIL) =
        ringPhys + (UInt32)(avail - q->ring);
    *(volatile UInt64 *)(fCommon + VC_QUEUE_USED) =
        ringPhys + (UInt32)(used - q->ring);
    OSSynchronizeIO();
    *(volatile UInt8 *)(fCommon + VC_QUEUE_ENABLE) = 1;
    OSSynchronizeIO();
    IOLog("EdenVirtIONet: queue %u ready (size %u)\n",
        (unsigned)index, (unsigned)qsize);
    return true;
}

void
EdenVirtIONet::freeQueue(struct virtQueue *q)
{
    UInt16 i;

    if (q->slotMem) {
        for (i = 0; i < q->qnum; i++)
            if (q->slotMem[i])
                q->slotMem[i]->release();
        IODelete(q->slotMem, IOBufferMemoryDescriptor *, q->qnum);
        q->slotMem = 0;
    }
    if (q->slotPtr) {
        IODelete(q->slotPtr, UInt8 *, q->qnum);
        q->slotPtr = 0;
    }
    if (q->slotPhys) {
        IODelete(q->slotPhys, UInt64, q->qnum);
        q->slotPhys = 0;
    }
    if (q->inUse) {
        IODelete(q->inUse, bool, q->qnum);
        q->inUse = 0;
    }
    if (q->ringMem) {
        q->ringMem->release();
        q->ringMem = 0;
    }
    q->ring = 0;
    q->qnum = 0;
}

void
EdenVirtIONet::kick(UInt16 index)
{
    OSSynchronizeIO();
    *(volatile UInt16 *)(fNotify + (UInt32)index * fNotifyMult) = index;
}

IOReturn
EdenVirtIONet::getHardwareAddress(IOEthernetAddress *addrP)
{
    if (!addrP)
        return kIOReturnBadArgument;
    bcopy(fMac, addrP->bytes, kIOEthernetAddressSize);
    return kIOReturnSuccess;
}

IOOutputQueue *
EdenVirtIONet::createOutputQueue()
{
    return IOBasicOutputQueue::withTarget(this, VQ_MAX);
}

IOReturn
EdenVirtIONet::enable(IONetworkInterface *interface)
{
    IOOutputQueue *oq;

    (void)interface;
    oq = getOutputQueue();
    if (oq)
        oq->start();
    IOLog("EdenVirtIONet: enable (output queue %s)\n", oq ? "started" : "absent");
    return kIOReturnSuccess;
}

IOReturn
EdenVirtIONet::disable(IONetworkInterface *interface)
{
    (void)interface;
    IOLog("EdenVirtIONet: disable\n");
    return kIOReturnSuccess;
}

/* No control virtqueue is negotiated (VIRTIO_NET_F_CTRL_* off), so the
 * device cannot be programmed with multicast or promiscuous filters. The
 * backend delivers unicast-to-MAC, broadcast and multicast frames to this
 * function regardless; accept the requests and receive what arrives. */
IOReturn
EdenVirtIONet::setMulticastMode(bool active)
{
    IOLog("EdenVirtIONet: setMulticastMode %d (no ctrlq, accepted)\n", active);
    return kIOReturnSuccess;
}

IOReturn
EdenVirtIONet::setPromiscuousMode(bool active)
{
    IOLog("EdenVirtIONet: setPromiscuousMode %d (no ctrlq, accepted)\n", active);
    return kIOReturnSuccess;
}

UInt32
EdenVirtIONet::outputPacket(mbuf_t m, void *param)
{
    struct virtQueue *q = &fTxQ;
    mbuf_t cur;
    size_t len = 0;
    UInt16 i, slot = 0;
    UInt8 *avail, *used;
    struct vring_desc *desc;
    UInt16 *availRing;
    volatile UInt16 *availIdxp;

    (void)param;
    if (!fStarted || !q->ring) {
        IOLog("EdenVirtIONet: output while stopped, dropped\n");
        return kIOReturnOutputDropped;
    }
    for (cur = m; cur; cur = mbuf_next(cur))
        len += mbuf_len(cur);
    if (len == 0 || len > SLOT_SIZE - fNetHdrLen) {
        if (len > SLOT_SIZE - fNetHdrLen)
            IOLog("EdenVirtIONet: oversize %zu dropped\n", len);
        return kIOReturnOutputDropped;
    }

    IOLockLock(fLock);
    pollTx();
    for (i = 0; i < q->qnum; i++) {
        slot = (UInt16)((q->availIdx + i) % q->qnum);
        if (!q->inUse[slot])
            break;
    }
    if (i == q->qnum) {
        IOLockUnlock(fLock);
        return kIOReturnOutputStall;
    }
    bzero(q->slotPtr[slot], fNetHdrLen);
    if (mbuf_copydata(m, 0, len, q->slotPtr[slot] + fNetHdrLen) != 0) {
        IOLockUnlock(fLock);
        return kIOReturnOutputDropped;
    }
    q->inUse[slot] = true;

    desc = (struct vring_desc *)q->ring;
    desc[slot].addr = q->slotPhys[slot];
    desc[slot].len = (UInt32)(fNetHdrLen + len);
    desc[slot].flags = 0;
    desc[slot].next = 0;
    avail = vringAvail(q);
    used = vringUsed(q);
    (void)used;
    availRing = (UInt16 *)(avail + 4);
    availIdxp = (volatile UInt16 *)(avail + 2);
    availRing[q->availIdx % q->qnum] = slot;
    q->availIdx++;
    OSSynchronizeIO();
    *availIdxp = q->availIdx;
    kick(1);
    if (fTxKicks < 4)
        IOLog("EdenVirtIONet: tx #%u slot=%u len=%zu avail=%u\n",
            (unsigned)fTxKicks, (unsigned)slot, len, (unsigned)q->availIdx);
    fTxKicks++;
    IOLockUnlock(fLock);
    return kIOReturnOutputSuccess;
}

UInt32
EdenVirtIONet::pollRx(void)
{
    struct virtQueue *q = &fRxQ;
    UInt8 *avail, *used;
    volatile UInt16 *usedIdxp, *availIdxp;
    struct vring_used_elem *usedRing;
    UInt16 usedIdx, reposted = 0;
    UInt32 queued = 0;

    if (!q->ring || !fInterface)
        return 0;
    avail = vringAvail(q);
    used = vringUsed(q);
    usedIdxp = (volatile UInt16 *)(used + 2);
    availIdxp = (volatile UInt16 *)(avail + 2);
    usedRing = (struct vring_used_elem *)(used + 4);

    OSSynchronizeIO();
    usedIdx = *usedIdxp;
    if (usedIdx == q->lastUsed)
        return 0;

    while (q->lastUsed != usedIdx) {
        struct vring_used_elem *e = &usedRing[q->lastUsed % q->qnum];
        UInt32 id = e->id;
        UInt32 total = e->len;
        q->lastUsed++;

        if (id < q->qnum && total > fNetHdrLen &&
            total <= SLOT_SIZE) {
            UInt32 frameLen = total - fNetHdrLen;
            mbuf_t m = allocatePacket(frameLen);
            if (fRxDone < 4)
                IOLog("EdenVirtIONet: rx #%u id=%u total=%u mbuf=%d\n",
                    (unsigned)fRxDone, (unsigned)id, (unsigned)total, m != 0);
            fRxDone++;
            if (m) {
                if (mbuf_copyback(m, 0, frameLen,
                        q->slotPtr[id] + fNetHdrLen, MBUF_WAITOK) == 0) {
                    fInterface->inputPacket(m, frameLen,
                        IONetworkInterface::kInputOptionQueuePacket, 0);
                    queued++;
                } else {
                    freePacket(m);
                }
            }
        }
        if (id < q->qnum) {
            UInt16 *availRing = (UInt16 *)(avail + 4);
            availRing[q->availIdx % q->qnum] = (UInt16)id;
            q->availIdx++;
            reposted++;
        }
    }
    if (reposted) {
        OSSynchronizeIO();
        *availIdxp = q->availIdx;
        kick(0);
    }
    return queued;
}

UInt32
EdenVirtIONet::pollTx(void)
{
    struct virtQueue *q = &fTxQ;
    UInt8 *used;
    volatile UInt16 *usedIdxp;
    struct vring_used_elem *usedRing;
    UInt16 usedIdx;
    UInt32 freed = 0;

    if (!q->ring)
        return 0;
    used = vringUsed(q);
    usedIdxp = (volatile UInt16 *)(used + 2);
    usedRing = (struct vring_used_elem *)(used + 4);

    OSSynchronizeIO();
    usedIdx = *usedIdxp;
    while (q->lastUsed != usedIdx) {
        struct vring_used_elem *e = &usedRing[q->lastUsed % q->qnum];
        q->lastUsed++;
        if (e->id < q->qnum && q->inUse && q->inUse[e->id]) {
            q->inUse[e->id] = false;
            if (fTxDone < 4)
                IOLog("EdenVirtIONet: tx done #%u id=%u\n",
                    (unsigned)fTxDone, (unsigned)e->id);
            fTxDone++;
            freed++;
        }
    }
    return freed;
}

bool
EdenVirtIONet::drainQueues(void)
{
    UInt32 rxQueued = 0, txFreed = 0;

    if (!fStarted)
        return false;
    IOLockLock(fLock);
    rxQueued = pollRx();
    txFreed = pollTx();
    IOLockUnlock(fLock);

    /* Flush RX and service TX outside fLock so TCP ACKs can re-enter outputPacket. */
    if (rxQueued && fInterface)
        fInterface->flushInputQueue();
    if (txFreed) {
        IOOutputQueue *oq = getOutputQueue();
        if (oq)
            oq->service();
    }
    return (rxQueued != 0 || txFreed != 0);
}

void
EdenVirtIONet::interruptOccurred(OSObject *owner,
    IOInterruptEventSource *sender, int count)
{
    EdenVirtIONet *me = OSDynamicCast(EdenVirtIONet, owner);
    (void)sender;
    (void)count;
    if (!me || !me->fStarted)
        return;
    if (me->fIsr) {
        volatile UInt8 isr = *me->fIsr;
        (void)isr;
    }
    while (me->drainQueues())
        ;
}

void
EdenVirtIONet::timerFired(OSObject *owner, IOTimerEventSource *sender)
{
    EdenVirtIONet *me = OSDynamicCast(EdenVirtIONet, owner);
    bool active;

    if (!me)
        return;
    if (me->fPolls < 3)
        IOLog("EdenVirtIONet: poll #%u\n", (unsigned)me->fPolls);
    me->fPolls++;
    active = me->drainQueues();
    if (me->fIrqEnabled)
        sender->setTimeoutUS(POLL_IRQ_FALLBACK_US);
    else
        sender->setTimeoutUS(active ? POLL_FAST_US : POLL_IDLE_US);
}

bool
EdenVirtIONet::start(IOService *provider)
{
    UInt16 vendor, device, i;
    UInt32 featuresLo, featuresHi;
    OSDictionary *mediumDict;
    IONetworkMedium *medium;

    if (!super::start(provider))
        return false;
    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) {
        IOLog("EdenVirtIONet: provider is not IOPCIDevice\n");
        return false;
    }
    vendor = fProvider->configRead16(kIOPCIConfigVendorID);
    device = fProvider->configRead16(kIOPCIConfigDeviceID);
    IOLog("EdenVirtIONet: start %04x:%04x\n", vendor, device);
    if (vendor != VIRTIO_IN_VENDOR) {
        IOLog("EdenVirtIONet: unexpected vendor, refusing\n");
        return false;
    }

    fLock = IOLockAlloc();
    if (!fLock) {
        IOLog("EdenVirtIONet: IOLockAlloc failed\n");
        return false;
    }
    fProvider->configWrite16(PCI_CFG_COMMAND,
        fProvider->configRead16(PCI_CFG_COMMAND) | PCI_CMD_MEM_BM);
    if (!mapCaps(fProvider)) {
        IOLog("EdenVirtIONet: transport setup failed\n");
        return false;
    }

    /* Device init (spec 2.1.2). */
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    for (i = 0; i < 10000; i++)
        if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_ACK) == 0)
            break;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    /* Offer only what the device supports (spec 2.1.2 step 3). */
    *(volatile UInt32 *)(fCommon + 0x00) = 0;
    OSSynchronizeIO();
    featuresLo = *(volatile UInt32 *)(fCommon + 0x04) &
        (VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS);
    *(volatile UInt32 *)(fCommon + 0x00) = 1;
    OSSynchronizeIO();
    featuresHi = *(volatile UInt32 *)(fCommon + 0x04) &
        (1u << (VIRTIO_F_VERSION_1 - 32));
    *(volatile UInt32 *)(fCommon + 0x08) = 0;
    *(volatile UInt32 *)(fCommon + 0x0c) = featuresLo;
    *(volatile UInt32 *)(fCommon + 0x08) = 1;
    *(volatile UInt32 *)(fCommon + 0x0c) = featuresHi;
    fNetHdrLen = (featuresHi & (1u << (VIRTIO_F_VERSION_1 - 32))) ? 12 : NET_HDR_LEN;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK;
    if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_FEATURES_OK) == 0) {
        IOLog("EdenVirtIONet: FEATURES_OK rejected\n");
        return false;
    }

    /* virtio_net_config (spec 5.1.5): mac[6], then le16 status. Fields
     * are valid only when their feature was negotiated. */
    OSSynchronizeIO();
    if (featuresLo & VIRTIO_NET_F_MAC) {
        for (i = 0; i < kIOEthernetAddressSize; i++)
            fMac[i] = fDevice[i];
    } else {
        fMac[0] = 0x52; fMac[1] = 0x54; fMac[2] = 0x00;
        fMac[3] = 0x12; fMac[4] = 0x34; fMac[5] = 0x56;
    }
    fLinkUp = !(featuresLo & VIRTIO_NET_F_STATUS) ||
        (fDevice[6] & 0x01) != 0;
    OSSynchronizeIO();

    if (!setupQueue(&fRxQ, 0, true) || !setupQueue(&fTxQ, 1, false)) {
        IOLog("EdenVirtIONet: queue setup failed\n");
        return false;
    }
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    OSSynchronizeIO();
    kick(0);

    /* Publish one full-duplex 1000BaseTX medium; the virtio link itself is
     * abstract (backend-defined), the medium only labels the interface. */
    medium = IONetworkMedium::medium(kIOMediumEthernet1000BaseTX,
        1000000000ULL, kIOMediumOptionFullDuplex);
    if (!medium) {
        IOLog("EdenVirtIONet: medium alloc failed\n");
        return false;
    }
    fMedium = medium;
    mediumDict = OSDictionary::withCapacity(1);
    if (!mediumDict ||
        !IONetworkMedium::addMedium(mediumDict, medium) ||
        !publishMediumDictionary(mediumDict)) {
        IOLog("EdenVirtIONet: medium publish failed\n");
        if (mediumDict)
            mediumDict->release();
        return false;
    }
    mediumDict->release();

    if (!attachInterface(&fInterface)) {
        IOLog("EdenVirtIONet: attachInterface failed\n");
        return false;
    }

    fWorkLoop = IOWorkLoop::workLoop();
    fTimer = IOTimerEventSource::timerEventSource(this,
        (IOTimerEventSource::Action)EdenVirtIONet::timerFired);
    if (!fWorkLoop || !fTimer || fWorkLoop->addEventSource(fTimer) !=
        kIOReturnSuccess) {
        IOLog("EdenVirtIONet: timer setup failed\n");
        return false;
    }

    /* Enable PCI interrupts on RX when ISR capability is available; fall
     * back to adaptive polling if the platform cannot register an IRQ. */
    if (fIsr) {
        fInterrupt = IOInterruptEventSource::interruptEventSource(
            this, EdenVirtIONet::interruptOccurred, fProvider, 0);
        if (fInterrupt && fWorkLoop->addEventSource(fInterrupt) == kIOReturnSuccess) {
            *(volatile UInt16 *)vringAvail(&fRxQ) = 0;
            OSSynchronizeIO();
            fInterrupt->enable();
            fIrqEnabled = true;
        } else if (fInterrupt) {
            fInterrupt->release();
            fInterrupt = 0;
        }
    }

    setLinkStatus(kIONetworkLinkValid | kIONetworkLinkActive, fMedium, 0);
    fStarted = true;
    if (getOutputQueue())
        getOutputQueue()->start();
    fTimer->setTimeoutUS(fIrqEnabled ? POLL_IRQ_FALLBACK_US : POLL_IDLE_US);
    IOLog("EdenVirtIONet: ready mac=%02x:%02x:%02x:%02x:%02x:%02x "
        "link=%d rxq=%u txq=%u irq=%d\n",
        fMac[0], fMac[1], fMac[2], fMac[3], fMac[4], fMac[5],
        (int)fLinkUp, (unsigned)fRxQ.qnum, (unsigned)fTxQ.qnum,
        (int)fIrqEnabled);
    return true;
}

void
EdenVirtIONet::stop(IOService *provider)
{
    fStarted = false;
    if (fInterrupt) {
        fInterrupt->disable();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fInterrupt);
        fInterrupt->release();
        fInterrupt = 0;
    }
    if (fTimer) {
        fTimer->cancelTimeout();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fTimer);
        fTimer->release();
        fTimer = 0;
    }
    if (fWorkLoop) {
        fWorkLoop->release();
        fWorkLoop = 0;
    }
    if (fInterface) {
        setLinkStatus(kIONetworkLinkValid, 0, 0);
        detachInterface(fInterface);
        fInterface->release();
        fInterface = 0;
    }
    if (fMedium) {
        fMedium->release();
        fMedium = 0;
    }
    if (fCommon)
        fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    freeQueue(&fRxQ);
    freeQueue(&fTxQ);
    if (fCommonMap) { fCommonMap->release(); fCommonMap = 0; }
    if (fNotifyMap) { fNotifyMap->release(); fNotifyMap = 0; }
    if (fIsrMap) { fIsrMap->release(); fIsrMap = 0; }
    if (fDeviceMap) { fDeviceMap->release(); fDeviceMap = 0; }
    super::stop(provider);
}

void
EdenVirtIONet::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = 0;
    }
    super::free();
}

#undef super
