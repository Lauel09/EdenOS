/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenVirtIOConsole: virtio-console PCI adapter -> /dev/virtiocon0.
 *
 * Exposes the first virtio console port as a BSD character device so the
 * warm-VM agent can move bulk payloads to and from the host without the
 * typed-serial path. Receive and transmit are the two virtqueues of the
 * port (spec 5.3.2: receiveq0 = queue 0, transmitq0 = queue 1; MULTIPORT
 * is not negotiated so there is exactly one port and no control queues).
 *
 * Transport: virtio 1.0 modern PCI (spec 4.1.4 common/notify/device
 * capabilities), discovered through the PCI capability list at run time;
 * no BAR address, IRQ or device layout is compiled in. Completion is
 * polled from the device entry points (read, write, select) and interrupts
 * are suppressed via VRING_AVAIL_F_NO_INTERRUPT, so the same code runs on
 * any virtio console PCI function, QEMU or real hardware, either
 * architecture. No timer or work loop runs when the device is idle.
 *
 * Eden-original. Virtio constants from the virtio 1.0 specification;
 * transport pattern follows EdenVirtIONet (same tree, Eden-original).
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <miscfs/devfs/devfs.h>
#include <sys/conf.h>
#include <sys/uio.h>
#include <sys/select.h>
#include <sys/proc.h>
#include <sys/fcntl.h>
#include <sys/vnode.h>

#define VIRTIO_IN_VENDOR        0x1af4
#define PCI_CFG_COMMAND         0x04
#define PCI_CFG_CAP_PTR         0x34
#define PCI_CMD_MEM_BM          0x0006

#define PCI_CAP_ID_VNDR         0x09
#define VIRTIO_PCI_CAP_COMMON   1
#define VIRTIO_PCI_CAP_NOTIFY   2
#define VIRTIO_PCI_CAP_DEVICE   4

/* virtio_pci_common_cfg (spec 1.0 s4.1.4.1) */
#define VC_DEVICE_FEATURE_SELECT 0x00
#define VC_DEVICE_FEATURE       0x04
#define VC_DRIVER_FEATURE_SELECT 0x08
#define VC_DRIVER_FEATURE       0x0c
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

/* virtio-console feature bits are not taken; only VIRTIO_F_VERSION_1. */
#define VIRTIO_F_VERSION_1              32

#define VRING_DESC_F_WRITE      0x2
#define VRING_AVAIL_F_NO_INTERRUPT 0x1
#define VQ_MAX                  64
#define SLOT_SIZE               4096
#define RX_RING_SIZE            (512 * 1024)   /* power of two */
#define CONSOLE_NAME            "virtiocon0"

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
    bool                     *inUse;
};

class EdenVirtIOConsole : public IOService
{
    OSDeclareDefaultStructors(EdenVirtIOConsole);
private:
    IOPCIDevice            *fProvider;
    IOMemoryMap            *fCommonMap;
    IOMemoryMap            *fNotifyMap;
    IOMemoryMap            *fDeviceMap;
    volatile UInt8         *fCommon;
    volatile UInt8         *fNotify;
    volatile UInt8         *fDevice;
    UInt32                  fNotifyMult;
    struct virtQueue        fRxQ;
    struct virtQueue        fTxQ;
    IOLock                 *fLock;
    bool                    fStarted;
    bool                    fStopping;
    int                     fOpenCount;
    UInt8                  *fRxRing;
    UInt32                  fRxHead;
    UInt32                  fRxTail;
    UInt32                  fRxCount;
    UInt32                  fRxWaitChannel;
    UInt32                  fTxWaitChannel;
    struct selinfo          fSelR;
    struct selinfo          fSelW;
    int                     fMajor;
    void                   *fNode;
    UInt64                  fRxBytes;
    UInt64                  fTxBytes;

    bool mapCaps(IOPCIDevice *pci);
    IOMemoryMap *mapBar(IOPCIDevice *pci, UInt8 bar);
    bool setupQueue(struct virtQueue *q, UInt16 index, bool isRx);
    void freeQueue(struct virtQueue *q);
    void kick(UInt16 index);
    void processRxLocked(bool *gotData);
    void processTxLocked(bool *freed);
    void pollLocked(bool *gotData, bool *freed);
public:
    virtual bool init(OSDictionary *dict = 0) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;

    int  devOpen(int flags);
    int  devClose(int flags);
    int  devRead(uio_t uio, int ioflag);
    int  devWrite(uio_t uio, int ioflag);
    int  devSelect(int which, void *wql, proc_t p);
};

#define super IOService
OSDefineMetaClassAndStructors(EdenVirtIOConsole, IOService);

static EdenVirtIOConsole *gConsole;

static int
vconOpen(dev_t dev, int flags, int devtype, proc_t p)
{
    (void)dev; (void)devtype; (void)p;
    return gConsole ? gConsole->devOpen(flags) : ENXIO;
}

static int
vconClose(dev_t dev, int flags, int devtype, proc_t p)
{
    (void)dev; (void)devtype; (void)p;
    return gConsole ? gConsole->devClose(flags) : 0;
}

static int
vconRead(dev_t dev, uio_t uio, int ioflag)
{
    (void)dev;
    return gConsole ? gConsole->devRead(uio, ioflag) : ENXIO;
}

static int
vconWrite(dev_t dev, uio_t uio, int ioflag)
{
    (void)dev;
    return gConsole ? gConsole->devWrite(uio, ioflag) : ENXIO;
}

static int
vconSelect(dev_t dev, int which, void *wql, proc_t p)
{
    (void)dev;
    return gConsole ? gConsole->devSelect(which, wql, p) : 0;
}

static struct cdevsw fCdevsw = {
    /* d_open     */ vconOpen,
    /* d_close    */ vconClose,
    /* d_read     */ vconRead,
    /* d_write    */ vconWrite,
    /* d_ioctl    */ 0,
    /* d_stop     */ 0,
    /* d_reset    */ 0,
    /* d_ttys     */ 0,
    /* d_select   */ vconSelect,
    /* d_mmap     */ 0,
    /* d_strategy */ 0,
    /* d_reserved_1 */ 0,
    /* d_reserved_2 */ 0,
    /* d_type     */ 0,
};

bool EdenVirtIOConsole::init(OSDictionary *dict)
{
    if (!super::init(dict))
        return false;
    fProvider = 0;
    fCommonMap = fNotifyMap = fDeviceMap = 0;
    fCommon = fNotify = fDevice = 0;
    fNotifyMult = 0;
    bzero(&fRxQ, sizeof(fRxQ));
    bzero(&fTxQ, sizeof(fTxQ));
    fLock = 0;
    fStarted = false;
    fStopping = false;
    fOpenCount = 0;
    fRxRing = 0;
    fRxHead = fRxTail = fRxCount = 0;
    fRxWaitChannel = 0;
    fTxWaitChannel = 0;
    bzero(&fSelR, sizeof(fSelR));
    bzero(&fSelW, sizeof(fSelW));
    fMajor = -1;
    fNode = 0;
    fRxBytes = 0;
    fTxBytes = 0;
    return true;
}

IOMemoryMap *
EdenVirtIOConsole::mapBar(IOPCIDevice *pci, UInt8 bar)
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
        IOLog("EdenVirtIOConsole: BAR%u unusable addr=0x%llx mask=0x%llx\n",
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
        IOLog("EdenVirtIOConsole: BAR%u mapped directly at 0x%llx\n",
            (unsigned)bar, (unsigned long long)addr);
    return map;
}

bool
EdenVirtIOConsole::mapCaps(IOPCIDevice *pci)
{
    UInt8 cap = pci->configRead8(PCI_CFG_CAP_PTR);
    int guard = 0;

    while (cap && guard++ < 32) {
        UInt8 next = pci->configRead8((UInt8)(cap + 1));
        UInt8 id = pci->configRead8((UInt8)(cap + 3));

        if (pci->configRead8(cap) == PCI_CAP_ID_VNDR &&
            (id == VIRTIO_PCI_CAP_COMMON || id == VIRTIO_PCI_CAP_NOTIFY ||
             id == VIRTIO_PCI_CAP_DEVICE)) {
            UInt8 bar = pci->configRead8((UInt8)(cap + 4));
            UInt32 off = pci->configRead32((UInt8)(cap + 8));
            UInt32 mult = (id == VIRTIO_PCI_CAP_NOTIFY) ?
                pci->configRead32((UInt8)(cap + 16)) : 0;
            IOMemoryMap *map;

            if (bar >= 6)
                return false;
            map = mapBar(pci, bar);
            if (!map) {
                IOLog("EdenVirtIOConsole: BAR%u map failed\n", bar);
                return false;
            }
            if (id == VIRTIO_PCI_CAP_COMMON) {
                fCommonMap = map;
                fCommon = (volatile UInt8 *)map->getVirtualAddress() + off;
            } else if (id == VIRTIO_PCI_CAP_NOTIFY) {
                fNotifyMap = map;
                fNotify = (volatile UInt8 *)map->getVirtualAddress() + off;
                fNotifyMult = mult;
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
EdenVirtIOConsole::setupQueue(struct virtQueue *q, UInt16 index, bool isRx)
{
    UInt16 qsize, i;
    UInt64 ringPhys;
    struct vring_desc *desc;
    UInt16 *availRing;
    UInt8 *avail, *used;

    *(volatile UInt16 *)(fCommon + VC_QUEUE_SELECT) = index;
    qsize = *(volatile UInt16 *)(fCommon + VC_QUEUE_SIZE);
    if (qsize == 0) {
        IOLog("EdenVirtIOConsole: queue %u size 0\n", (unsigned)index);
        return false;
    }
    if (qsize > VQ_MAX) {
        qsize = VQ_MAX;
        *(volatile UInt16 *)(fCommon + VC_QUEUE_SIZE) = qsize;
    }
    q->qnum = qsize;

    q->ringMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        16384, 0x00000000FFFFF000ULL);
    if (!q->ringMem) {
        IOLog("EdenVirtIOConsole: queue %u ring alloc failed\n", (unsigned)index);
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
        IOLog("EdenVirtIOConsole: queue %u slot table alloc failed\n", (unsigned)index);
        return false;
    }
    for (i = 0; i < qsize; i++) {
        q->slotMem[i] = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task,
            kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            SLOT_SIZE, 0x00000000FFFFF000ULL);
        if (!q->slotMem[i]) {
            IOLog("EdenVirtIOConsole: queue %u slot %u alloc failed\n",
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
    IOLog("EdenVirtIOConsole: queue %u ready (size %u)\n",
        (unsigned)index, (unsigned)qsize);
    return true;
}

void
EdenVirtIOConsole::freeQueue(struct virtQueue *q)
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
EdenVirtIOConsole::kick(UInt16 index)
{
    OSSynchronizeIO();
    *(volatile UInt16 *)(fNotify + (UInt32)index * fNotifyMult) = index;
}

static void
rxRingPut(EdenVirtIOConsole *me, UInt8 *ring, UInt32 *tailp, UInt32 *countp,
    const UInt8 *p, UInt32 n)
{
    UInt32 tail = *tailp;
    UInt32 first = n;

    (void)me;
    if (first > RX_RING_SIZE - tail)
        first = RX_RING_SIZE - tail;
    memcpy(ring + tail, p, first);
    if (n > first)
        memcpy(ring, p + first, n - first);
    *tailp = (tail + n) & (RX_RING_SIZE - 1);
    *countp += n;
}

void
EdenVirtIOConsole::processRxLocked(bool *gotData)
{
    struct virtQueue *q = &fRxQ;
    UInt8 *avail, *used;
    volatile UInt16 *usedIdxp, *availIdxp;
    struct vring_used_elem *usedRing;
    UInt16 usedIdx, reposted = 0;

    if (!q->ring)
        return;
    avail = vringAvail(q);
    used = vringUsed(q);
    usedIdxp = (volatile UInt16 *)(used + 2);
    availIdxp = (volatile UInt16 *)(avail + 2);
    usedRing = (struct vring_used_elem *)(used + 4);

    OSSynchronizeIO();
    usedIdx = *usedIdxp;
    while (q->lastUsed != usedIdx) {
        struct vring_used_elem *e = &usedRing[q->lastUsed % q->qnum];
        UInt32 id = e->id;
        UInt32 len = e->len;

        if (id < q->qnum && len > 0) {
            if (len > SLOT_SIZE)
                len = SLOT_SIZE;
            /* No room: leave the entry for the next poll so the reader
             * draining the ring re-runs this and nothing is dropped. */
            if (fRxCount + len > RX_RING_SIZE)
                break;
            rxRingPut(this, fRxRing, &fRxTail, &fRxCount, q->slotPtr[id], len);
            fRxBytes += len;
            *gotData = true;
        }
        q->lastUsed++;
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
}

void
EdenVirtIOConsole::processTxLocked(bool *freed)
{
    struct virtQueue *q = &fTxQ;
    UInt8 *used;
    volatile UInt16 *usedIdxp;
    struct vring_used_elem *usedRing;
    UInt16 usedIdx;

    if (!q->ring)
        return;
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
            *freed = true;
        }
    }
}

void
EdenVirtIOConsole::pollLocked(bool *gotData, bool *freed)
{
    if (!fStarted)
        return;
    processRxLocked(gotData);
    processTxLocked(freed);
}

bool
EdenVirtIOConsole::start(IOService *provider)
{
    UInt16 vendor, i;
    UInt32 featuresHi;

    if (!super::start(provider))
        return false;
    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) {
        IOLog("EdenVirtIOConsole: provider is not IOPCIDevice\n");
        return false;
    }
    if (gConsole) {
        IOLog("EdenVirtIOConsole: only one console port is supported\n");
        return false;
    }
    vendor = fProvider->configRead16(kIOPCIConfigVendorID);
    IOLog("EdenVirtIOConsole: start %04x:%04x\n", vendor,
        fProvider->configRead16(kIOPCIConfigDeviceID));
    if (vendor != VIRTIO_IN_VENDOR) {
        IOLog("EdenVirtIOConsole: unexpected vendor, refusing\n");
        return false;
    }

    fLock = IOLockAlloc();
    fRxRing = (UInt8 *)IOMalloc(RX_RING_SIZE);
    if (!fLock || !fRxRing) {
        IOLog("EdenVirtIOConsole: lock/ring alloc failed\n");
        return false;
    }
    fProvider->configWrite16(PCI_CFG_COMMAND,
        fProvider->configRead16(PCI_CFG_COMMAND) | PCI_CMD_MEM_BM);
    if (!mapCaps(fProvider)) {
        IOLog("EdenVirtIOConsole: transport setup failed\n");
        return false;
    }

    /* Device init (spec 2.1.2). */
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    for (i = 0; i < 10000; i++)
        if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_ACK) == 0)
            break;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    /* Take only VIRTIO_F_VERSION_1: one port, no multiport, no control
     * queues, no emergency write (spec 5.3.3). */
    *(volatile UInt32 *)(fCommon + VC_DEVICE_FEATURE_SELECT) = 1;
    featuresHi = *(volatile UInt32 *)(fCommon + VC_DEVICE_FEATURE) &
        (1u << (VIRTIO_F_VERSION_1 - 32));
    *(volatile UInt32 *)(fCommon + VC_DRIVER_FEATURE_SELECT) = 0;
    *(volatile UInt32 *)(fCommon + VC_DRIVER_FEATURE) = 0;
    *(volatile UInt32 *)(fCommon + VC_DRIVER_FEATURE_SELECT) = 1;
    *(volatile UInt32 *)(fCommon + VC_DRIVER_FEATURE) = featuresHi;
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK;
    if ((fCommon[VC_DEVICE_STATUS] & VIRTIO_STATUS_FEATURES_OK) == 0) {
        IOLog("EdenVirtIOConsole: FEATURES_OK rejected\n");
        return false;
    }

    if (!setupQueue(&fRxQ, 0, true) || !setupQueue(&fTxQ, 1, false)) {
        IOLog("EdenVirtIOConsole: queue setup failed\n");
        return false;
    }
    fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
        VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    OSSynchronizeIO();
    kick(0);

    fMajor = cdevsw_add(-1, &fCdevsw);
    if (fMajor < 0) {
        IOLog("EdenVirtIOConsole: cdevsw_add failed: %d\n", fMajor);
        return false;
    }
    fNode = devfs_make_node(makedev(fMajor, 0), DEVFS_CHAR,
        UID_ROOT, GID_WHEEL, 0666, CONSOLE_NAME);
    if (!fNode) {
        IOLog("EdenVirtIOConsole: devfs_make_node failed\n");
        return false;
    }

    gConsole = this;
    fStarted = true;
    registerService();
    IOLog("EdenVirtIOConsole: /dev/%s ready (major %d, rxq %u, txq %u)\n",
        CONSOLE_NAME, fMajor, (unsigned)fRxQ.qnum, (unsigned)fTxQ.qnum);
    return true;
}

void
EdenVirtIOConsole::stop(IOService *provider)
{
    fStarted = false;
    fStopping = true;
    if (fLock) {
        IOLockLock(fLock);
        IOLockWakeup(fLock, &fRxWaitChannel, false);
        IOLockWakeup(fLock, &fTxWaitChannel, false);
        IOLockUnlock(fLock);
    }
    if (fNode) {
        devfs_remove(fNode);
        fNode = 0;
    }
    if (fCommon)
        fCommon[VC_DEVICE_STATUS] = VIRTIO_STATUS_RESET;
    freeQueue(&fRxQ);
    freeQueue(&fTxQ);
    if (fCommonMap) { fCommonMap->release(); fCommonMap = 0; }
    if (fNotifyMap) { fNotifyMap->release(); fNotifyMap = 0; }
    if (fDeviceMap) { fDeviceMap->release(); fDeviceMap = 0; }
    gConsole = 0;
    super::stop(provider);
}

void
EdenVirtIOConsole::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = 0;
    }
    if (fRxRing) {
        IOFree(fRxRing, RX_RING_SIZE);
        fRxRing = 0;
    }
    super::free();
}

int
EdenVirtIOConsole::devOpen(int flags)
{
    (void)flags;
    if (!fStarted)
        return ENXIO;
    if (fOpenCount++ == 0) {
        fStopping = false;
    }
    return 0;
}

int
EdenVirtIOConsole::devClose(int flags)
{
    (void)flags;
    if (fOpenCount > 0)
        fOpenCount--;
    return 0;
}

int
EdenVirtIOConsole::devRead(uio_t uio, int ioflag)
{
    size_t want = (size_t)uio_resid(uio);
    size_t total = want;

    if (!fStarted)
        return ENXIO;
    while (want > 0) {
        UInt8 tmp[SLOT_SIZE];
        size_t n;
        UInt32 head;
        bool gotData = false, freed = false;

        IOLockLock(fLock);
        pollLocked(&gotData, &freed);
        while (fRxCount == 0) {
            if (fStopping) {
                IOLockUnlock(fLock);
                return 0;
            }
            if (ioflag & IO_NDELAY) {
                IOLockUnlock(fLock);
                return want == total ? EAGAIN : 0;
            }
            {
                AbsoluteTime dl;
                clock_interval_to_deadline(10, kMillisecondScale, &dl);
                IOLockSleepDeadline(fLock, &fRxWaitChannel, dl, THREAD_UNINT);
            }
            pollLocked(&gotData, &freed);
        }
        n = want;
        if (n > sizeof(tmp))
            n = sizeof(tmp);
        if (n > fRxCount)
            n = fRxCount;
        head = fRxHead;
        for (size_t i = 0; i < n; i++) {
            tmp[i] = fRxRing[head];
            head = (head + 1) & (RX_RING_SIZE - 1);
        }
        fRxHead = head;
        fRxCount -= (UInt32)n;
        IOLockUnlock(fLock);
        if (gotData)
            selwakeup(&fSelR);
        int uerr = uiomove((const char *)tmp, (int)n, uio);
        if (uerr != 0)
            return uerr;
        want -= n;
    }
    return 0;
}

int
EdenVirtIOConsole::devWrite(uio_t uio, int ioflag)
{
    struct virtQueue *q = &fTxQ;

    (void)ioflag;
    if (!fStarted || !q->ring)
        return ENXIO;
    while (uio_resid(uio) > 0) {
        UInt8 tmp[SLOT_SIZE];
        size_t n = (size_t)uio_resid(uio);
        size_t off = 0;

        if (n > sizeof(tmp))
            n = sizeof(tmp);
        int uerr = uiomove((const char *)tmp, (int)n, uio);
        if (uerr != 0)
            return uerr;
        while (off < n) {
            UInt16 slot;
            UInt32 chunk;
            bool gotData = false, freed = false;
            struct vring_desc *desc;
            UInt8 *avail;
            UInt16 *availRing;

            IOLockLock(fLock);
            pollLocked(&gotData, &freed);
            for (;;) {
                for (slot = 0; slot < q->qnum; slot++)
                    if (!q->inUse[slot])
                        break;
                if (slot < q->qnum)
                    break;
                if (fStopping) {
                    IOLockUnlock(fLock);
                    return EPIPE;
                }
                /* The uio bytes are already consumed: never give up on a
                 * full queue or the framed stream loses bytes. */
                {
                    AbsoluteTime dl;
                    clock_interval_to_deadline(10, kMillisecondScale, &dl);
                    IOLockSleepDeadline(fLock, &fTxWaitChannel, dl, THREAD_UNINT);
                }
                pollLocked(&gotData, &freed);
            }
            chunk = (UInt32)(n - off);
            if (chunk > SLOT_SIZE)
                chunk = SLOT_SIZE;
            bcopy(tmp + off, q->slotPtr[slot], chunk);
            q->inUse[slot] = true;
            desc = (struct vring_desc *)q->ring;
            desc[slot].addr = q->slotPhys[slot];
            desc[slot].len = chunk;
            desc[slot].flags = 0;
            desc[slot].next = 0;
            avail = vringAvail(q);
            availRing = (UInt16 *)(avail + 4);
            availRing[q->availIdx % q->qnum] = slot;
            q->availIdx++;
            OSSynchronizeIO();
            *(volatile UInt16 *)(avail + 2) = q->availIdx;
            kick(1);
            fTxBytes += chunk;
            IOLockUnlock(fLock);
            if (freed)
                selwakeup(&fSelW);
            off += chunk;
        }
    }
    return 0;
}

int
EdenVirtIOConsole::devSelect(int which, void *wql, proc_t p)
{
    bool ready = false;

    if (!fStarted)
        return 1;
    IOLockLock(fLock);
    if (which == FREAD) {
        bool gotData = false, freed = false;
        pollLocked(&gotData, &freed);
        ready = fRxCount > 0;
    } else if (which == FWRITE) {
        UInt16 slot;
        bool gotData = false, freed = false;
        pollLocked(&gotData, &freed);
        for (slot = 0; slot < fTxQ.qnum; slot++)
            if (!fTxQ.inUse[slot])
                break;
        ready = slot < fTxQ.qnum;
    }
    IOLockUnlock(fLock);
    if (ready)
        return 1;
    if (which == FREAD)
        selrecord(p, &fSelR, wql);
    else if (which == FWRITE)
        selrecord(p, &fSelW, wql);
    return 0;
}
