/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenIntelIwxIokit.cpp -- OpenBSD PCI, bus_dma, interrupt and firmware
 * interfaces for if_iwx(4), implemented over EdenOS IOKit. The compatibility
 * approach and several helpers are adapted from the MIT-licensed PureDarwin
 * PDQwx.cpp (Copyright 2026 The PureDarwin Project).
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <sys/vnode.h>
#include <sys/fcntl.h>

extern "C" {
#include "compat/pd80211_compat.h"
#include "compat/eden_iwx_compat.h"
}

#define EDEN_IWX_MAX_DEVICES 4
#define EDEN_IWX_MAX_INTRS 8

struct eden_iwx_dma {
    IOPCIDevice *pci;
};

struct eden_iwx_intr {
    IOInterruptEventSource *source;
    int (*fn)(void *);
    void *arg;
};

struct eden_iwx_iokit_dev {
    IOPCIDevice *pci;
    IOWorkLoop *loop;
    IOMemoryMap *bar;
    struct eden_iwx_dma dma;
    struct eden_iwx_intr intrs[EDEN_IWX_MAX_INTRS];
};

static struct eden_iwx_iokit_dev sIwxDevices[EDEN_IWX_MAX_DEVICES];

static struct eden_iwx_iokit_dev *
eden_iwx_dev_for_pci(IOPCIDevice *pci)
{
    for (int i = 0; i < EDEN_IWX_MAX_DEVICES; i++) {
        if (sIwxDevices[i].pci == pci)
            return &sIwxDevices[i];
    }
    return NULL;
}

extern "C" bus_dma_tag_t
eden_iwx_iokit_register(IOPCIDevice *pci, IOWorkLoop *loop)
{
    for (int i = 0; i < EDEN_IWX_MAX_DEVICES; i++) {
        struct eden_iwx_iokit_dev *d = &sIwxDevices[i];
        if (d->pci == pci)
            return &d->dma;
        if (d->pci == NULL) {
            bzero(d, sizeof(*d));
            d->pci = pci;
            d->loop = loop;
            d->dma.pci = pci;
            return &d->dma;
        }
    }
    return NULL;
}

extern "C" void
eden_iwx_iokit_unregister(IOPCIDevice *pci)
{
    struct eden_iwx_iokit_dev *d = eden_iwx_dev_for_pci(pci);

    if (d == NULL)
        return;
    for (int i = 0; i < EDEN_IWX_MAX_INTRS; i++) {
        if (d->intrs[i].source == NULL)
            continue;
        d->intrs[i].source->disable();
        if (d->loop != NULL)
            d->loop->removeEventSource(d->intrs[i].source);
        d->intrs[i].source->release();
        d->intrs[i].source = NULL;
    }
    OSSafeReleaseNULL(d->bar);
    bzero(d, sizeof(*d));
}

extern "C" bool
eden_iwx_wait_for_root(unsigned int seconds)
{
    for (unsigned int i = 0; i < seconds * 10; i++) {
        vnode_t root = vfs_rootvnode();

        if (root != NULLVP) {
            vnode_put(root);
            return true;
        }
        IOSleep(100);
    }
    return false;
}

static int
eden_iwx_read_fw_path(const char *path, u_char **bufp, size_t *sizep)
{
    vfs_context_t ctx;
    vnode_t vp = NULLVP;
    struct vnode_attr va;
    u_char *buf = NULL;
    size_t len = 0;
    int error, resid = 0;

    ctx = vfs_context_create(NULL);
    error = vnode_open(path, FREAD, 0, 0, &vp, ctx);
    if (error != 0) {
        vfs_context_rele(ctx);
        return error;
    }

    VATTR_INIT(&va);
    VATTR_WANTED(&va, va_data_size);
    error = vnode_getattr(vp, &va, ctx);
    if (error == 0 && (va.va_data_size == 0 || va.va_data_size > 32 * 1024 * 1024))
        error = EFBIG;
    if (error == 0) {
        len = (size_t)va.va_data_size;
        buf = (u_char *)pd80211_malloc(len, M_DEVBUF, 0);
        if (buf == NULL)
            error = ENOMEM;
    }
    if (error == 0) {
        error = vn_rdwr(UIO_READ, vp, (caddr_t)buf, (int)len, 0, UIO_SYSSPACE, 0,
            vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
        if (error == 0 && resid != 0)
            error = EIO;
    }

    vnode_close(vp, FREAD, ctx);
    vfs_context_rele(ctx);
    if (error != 0) {
        if (buf != NULL)
            pd80211_free(buf, M_DEVBUF, len);
        return error;
    }
    *bufp = buf;
    *sizep = len;
    return 0;
}

extern "C" int
loadfirmware(const char *name, u_char **bufp, size_t *sizep)
{
    char path[MAXPATHLEN];
    char mapped[MAXPATHLEN];
    int error;

    if (name == NULL || bufp == NULL || sizep == NULL)
        return EINVAL;
    snprintf(path, sizeof(path), "%s/%s", EDEN_IWX_FIRMWARE_DIR, name);
    error = eden_iwx_read_fw_path(path, bufp, sizep);
    if (error == 0)
        return 0;

    /*
     * OpenBSD names its firmware iwx-<name> while linux-firmware ships the
     * same unmodified Intel binary as iwlwifi-<name>.ucode.  Prefer the
     * original OpenBSD name if installed, then fall back to the upstream
     * linux-firmware name.
     */
    if (strncmp(name, "iwx-", 4) == 0) {
        size_t len = strlen(name);
        int is_pnvm = (len > 5 && strcmp(name + len - 5, ".pnvm") == 0);

        if (is_pnvm)
            snprintf(mapped, sizeof(mapped), "%s/iwlwifi-%s",
                     EDEN_IWX_FIRMWARE_DIR, name + 4);
        else
            snprintf(mapped, sizeof(mapped), "%s/iwlwifi-%s.ucode",
                     EDEN_IWX_FIRMWARE_DIR, name + 4);
        error = eden_iwx_read_fw_path(mapped, bufp, sizep);
    }
    return error;
}

/* PCI configuration and bar mapping. */

extern "C" pcireg_t
pci_conf_read(pci_chipset_tag_t pc, pcitag_t tag, int reg)
{
    (void)pc;
    return ((IOPCIDevice *)tag)->configRead32((UInt8)reg);
}

extern "C" void
pci_conf_write(pci_chipset_tag_t pc, pcitag_t tag, int reg, pcireg_t val)
{
    (void)pc;
    ((IOPCIDevice *)tag)->configWrite32((UInt8)reg, val);
}

extern "C" int
pci_get_capability(pci_chipset_tag_t pc, pcitag_t tag, int capid, int *offp,
    pcireg_t *valp)
{
    (void)pc;
    IOPCIDevice *pci = (IOPCIDevice *)tag;
    UInt8 off = 0;

    if (pci->findPCICapability((UInt8)capid, &off) == 0 || off == 0)
        return 0;
    if (offp != NULL)
        *offp = off;
    if (valp != NULL)
        *valp = pci->configRead32(off);
    return 1;
}

extern "C" pcireg_t
pci_mapreg_type(pci_chipset_tag_t pc, pcitag_t tag, int reg)
{
    (void)pc;
    return ((IOPCIDevice *)tag)->configRead32((UInt8)reg) & PCI_MAPREG_MEM_TYPE_64BIT;
}

extern "C" int
pci_mapreg_map(struct pci_attach_args *pa, int reg, pcireg_t type, int flags,
    bus_space_tag_t *tagp, bus_space_handle_t *handlep, bus_addr_t *basep,
    bus_size_t *sizep, bus_size_t maxsize)
{
    (void)type;
    (void)flags;
    (void)maxsize;
    IOPCIDevice *pci = (IOPCIDevice *)pa->pa_tag;
    struct eden_iwx_iokit_dev *d = eden_iwx_dev_for_pci(pci);
    IOMemoryMap *map;

    if (d == NULL)
        return ENXIO;
    map = pci->mapDeviceMemoryWithRegister((UInt8)reg, kIOMapInhibitCache);
    if (map == NULL)
        return ENOMEM;
    OSSafeReleaseNULL(d->bar);
    d->bar = map;
    pci->setMemoryEnable(true);
    if (tagp != NULL)
        *tagp = 0;
    if (handlep != NULL)
        *handlep = (bus_space_handle_t)map->getVirtualAddress();
    if (basep != NULL)
        *basep = map->getPhysicalAddress();
    if (sizep != NULL)
        *sizep = map->getLength();
    return 0;
}

extern "C" int
pci_matchbyid(struct pci_attach_args *pa, const struct pci_matchid *ids, int n)
{
    for (int i = 0; i < n; i++) {
        if (PCI_VENDOR(pa->pa_id) == ids[i].pm_vid &&
            PCI_PRODUCT(pa->pa_id) == ids[i].pm_pid)
            return 1;
    }
    return 0;
}

extern "C" int
pci_set_powerstate(pci_chipset_tag_t pc, pcitag_t tag, int state)
{
    (void)pc;
    IOPCIDevice *pci = (IOPCIDevice *)tag;
    UInt8 off = 0;

    if (pci->findPCICapability(0x01, &off) == 0 || off == 0)
        return 0;
    pci->configWrite16(off + 4,
        (pci->configRead16(off + 4) & ~3) | (state & 3));
    IODelay(10000);
    return 0;
}

/* Interrupts. */

static void
eden_iwx_intr_action(OSObject *target, IOInterruptEventSource *src, int count)
{
    (void)target;
    (void)count;
    for (int d = 0; d < EDEN_IWX_MAX_DEVICES; d++) {
        struct eden_iwx_iokit_dev *dev = &sIwxDevices[d];
        for (int i = 0; i < EDEN_IWX_MAX_INTRS; i++) {
            struct eden_iwx_intr *in = &dev->intrs[i];
            if (in->source != src || in->fn == NULL)
                continue;
            pd80211_lock();
            in->fn(in->arg);
            pd80211_unlock();
            return;
        }
    }
}

extern "C" int
pci_intr_map_msix(struct pci_attach_args *pa, int vec, pci_intr_handle_t *ih)
{
    (void)pa;
    (void)vec;
    (void)ih;
    /* Single-vector MSI or legacy interrupt is sufficient for iwx. */
    return ENOTSUP;
}

extern "C" int
pci_intr_map_msi(struct pci_attach_args *pa, pci_intr_handle_t *ih)
{
    IOPCIDevice *pci = (IOPCIDevice *)pa->pa_tag;

    for (int i = 0; ; i++) {
        int type = 0;
        if (pci->getInterruptType(i, &type) != kIOReturnSuccess)
            break;
        if (type & kIOInterruptTypePCIMessaged) {
            ih->ih_index = i;
            return 0;
        }
    }
    return 1;
}

extern "C" int
pci_intr_map(struct pci_attach_args *pa, pci_intr_handle_t *ih)
{
    (void)pa;
    ih->ih_index = 0;
    return 0;
}

extern "C" const char *
pci_intr_string(pci_chipset_tag_t pc, pci_intr_handle_t ih)
{
    (void)pc;
    (void)ih;
    return "pci interrupt";
}

extern "C" void *
pci_intr_establish(pci_chipset_tag_t pc, pci_intr_handle_t ih, int level,
    int (*fn)(void *), void *arg, const char *name)
{
    (void)level;
    (void)name;
    IOPCIDevice *pci = (IOPCIDevice *)pc;
    struct eden_iwx_iokit_dev *d = eden_iwx_dev_for_pci(pci);
    struct eden_iwx_intr *in = NULL;

    if (d == NULL || d->loop == NULL)
        return NULL;
    for (int i = 0; i < EDEN_IWX_MAX_INTRS; i++) {
        if (d->intrs[i].source == NULL) {
            in = &d->intrs[i];
            break;
        }
    }
    if (in == NULL)
        return NULL;
    in->fn = fn;
    in->arg = arg;
    in->source = IOInterruptEventSource::interruptEventSource(
        (OSObject *)pci, eden_iwx_intr_action, pci, ih.ih_index);
    if (in->source == NULL ||
        d->loop->addEventSource(in->source) != kIOReturnSuccess) {
        OSSafeReleaseNULL(in->source);
        in->fn = NULL;
        in->arg = NULL;
        return NULL;
    }
    pci->setBusMasterEnable(true);
    in->source->enable();
    return in;
}

extern "C" void
pci_intr_disestablish(pci_chipset_tag_t pc, void *cookie)
{
    (void)pc;
    struct eden_iwx_intr *in = (struct eden_iwx_intr *)cookie;
    struct eden_iwx_iokit_dev *d = NULL;

    if (in == NULL)
        return;
    for (int i = 0; i < EDEN_IWX_MAX_DEVICES; i++) {
        for (int j = 0; j < EDEN_IWX_MAX_INTRS; j++) {
            if (&sIwxDevices[i].intrs[j] == in)
                d = &sIwxDevices[i];
        }
    }
    if (in->source != NULL) {
        in->source->disable();
        if (d != NULL && d->loop != NULL)
            d->loop->removeEventSource(in->source);
        in->source->release();
    }
    in->source = NULL;
    in->fn = NULL;
    in->arg = NULL;
}

/* DMA. */

extern "C" int
bus_dmamap_create(bus_dma_tag_t t, bus_size_t size, int nsegs,
    bus_size_t maxsegsz, bus_size_t boundary, int flags, bus_dmamap_t *mapp)
{
    (void)t;
    (void)maxsegsz;
    (void)boundary;
    (void)flags;
    if (nsegs < 1)
        nsegs = 1;
    size_t len = sizeof(struct bus_dmamap) +
        (size_t)(nsegs - 1) * sizeof(bus_dma_segment_t);
    bus_dmamap_t map = (bus_dmamap_t)IOMallocZero(len);

    if (map == NULL)
        return ENOMEM;
    map->_dm_maxsegs = nsegs;
    map->_dm_size = size;
    *mapp = map;
    return 0;
}

extern "C" void
bus_dmamap_unload(bus_dma_tag_t t, bus_dmamap_t map)
{
    (void)t;
    IODMACommand *cmd = (IODMACommand *)map->_dm_cmd;
    IOMemoryDescriptor *md = (IOMemoryDescriptor *)map->_dm_md;

    if (cmd != NULL) {
        cmd->clearMemoryDescriptor(true);
        cmd->release();
    }
    if (md != NULL)
        md->release();
    map->_dm_cmd = NULL;
    map->_dm_md = NULL;
    map->_dm_buf = NULL;
    map->_dm_mbuf = NULL;
    map->_dm_flags = 0;
    map->dm_nsegs = 0;
    map->dm_mapsize = 0;
}

extern "C" void
bus_dmamap_destroy(bus_dma_tag_t t, bus_dmamap_t map)
{
    size_t len = sizeof(struct bus_dmamap) +
        (size_t)(map->_dm_maxsegs - 1) * sizeof(bus_dma_segment_t);
    bus_dmamap_unload(t, map);
    IOFree(map, len);
}

static int
eden_iwx_load_descriptor(bus_dmamap_t map, IOMemoryDescriptor *md,
    bus_size_t len)
{
    IODMACommand::Segment64 segs[32];
    UInt32 nsegs;
    UInt64 offset = 0;
    IODMACommand *cmd;

    if (len > map->_dm_size || map->_dm_maxsegs <= 0) {
        md->release();
        return EFBIG;
    }
    nsegs = (UInt32)map->_dm_maxsegs;
    if (nsegs > nitems(segs))
        nsegs = (UInt32)nitems(segs);
    cmd = IODMACommand::withSpecification(
        kIODMACommandOutputHost64, 64, 0, IODMACommand::kMapped, 0, 1);

    if (cmd == NULL) {
        md->release();
        return ENOMEM;
    }
    if (cmd->setMemoryDescriptor(md, true) != kIOReturnSuccess ||
        cmd->gen64IOVMSegments(&offset, segs, &nsegs) != kIOReturnSuccess) {
        cmd->clearMemoryDescriptor(true);
        cmd->release();
        md->release();
        return ENOMEM;
    }
    if (offset < len || nsegs > (UInt32)map->_dm_maxsegs) {
        cmd->clearMemoryDescriptor(true);
        cmd->release();
        md->release();
        return EFBIG;
    }
    for (UInt32 i = 0; i < nsegs; i++) {
        map->dm_segs[i].ds_addr = segs[i].fIOVMAddr;
        map->dm_segs[i].ds_len = segs[i].fLength;
    }
    map->dm_nsegs = (int)nsegs;
    map->dm_mapsize = len;
    map->_dm_cmd = cmd;
    map->_dm_md = md;
    return 0;
}

extern "C" int
bus_dmamap_load(bus_dma_tag_t t, bus_dmamap_t map, void *buf, bus_size_t len,
    void *p, int flags)
{
    (void)t;
    (void)p;
    (void)flags;
    IOMemoryDescriptor *md;

    if (len > map->_dm_size)
        return EFBIG;
    md = IOMemoryDescriptor::withAddressRange(
        (mach_vm_address_t)buf, len, kIODirectionInOut, kernel_task);
    if (md == NULL)
        return ENOMEM;
    return eden_iwx_load_descriptor(map, md, len);
}

extern "C" int
bus_dmamap_load_mbuf(bus_dma_tag_t t, bus_dmamap_t map, struct mbuf *m,
    int flags)
{
    (void)flags;
    mbuf_t mb = (mbuf_t)m;

    if (mb == NULL || mbuf_next(mb) != NULL)
        return EFBIG;
    if (mbuf_len(mb) > map->_dm_size)
        return EFBIG;
    return bus_dmamap_load(t, map, mbuf_data(mb), mbuf_len(mb), NULL,
        BUS_DMA_NOWAIT);
}

extern "C" void
bus_dmamap_sync(bus_dma_tag_t t, bus_dmamap_t map, bus_addr_t off,
    bus_size_t len, int ops)
{
    (void)t;
    (void)off;
    (void)len;
    IODMACommand *cmd = (IODMACommand *)map->_dm_cmd;

    if (cmd != NULL) {
        if (ops & (BUS_DMASYNC_PREWRITE | BUS_DMASYNC_PREREAD))
            cmd->synchronize(kIODirectionOut);
        if (ops & BUS_DMASYNC_POSTREAD)
            cmd->synchronize(kIODirectionIn);
    }
    OSSynchronizeIO();
}

extern "C" int
bus_dmamem_alloc(bus_dma_tag_t t, bus_size_t size, bus_size_t align,
    bus_size_t boundary, bus_dma_segment_t *segs, int nsegs, int *rsegs,
    int flags)
{
    (void)t;
    (void)boundary;
    (void)nsegs;
    (void)flags;
    if (align < 4096)
        align = 4096;
    mach_vm_address_t mask = 0xFFFFFFFFFFFFF000ULL;
    if (align > 1)
        mask &= ~(mach_vm_address_t)(align - 1);
    IOBufferMemoryDescriptor *bmd =
        IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            kIODirectionInOut | kIOMemoryPhysicallyContiguous, size, mask);
    if (bmd == NULL)
        return ENOMEM;
    if (bmd->prepare() != kIOReturnSuccess) {
        bmd->release();
        return ENOMEM;
    }
    bzero(bmd->getBytesNoCopy(), size);
    segs[0].ds_addr = bmd->getPhysicalAddress();
    segs[0].ds_len = size;
    segs[0]._ds_mem = bmd;
    segs[0]._ds_va = NULL;
    *rsegs = 1;
    return 0;
}

extern "C" void
bus_dmamem_free(bus_dma_tag_t t, bus_dma_segment_t *segs, int nsegs)
{
    (void)t;
    (void)nsegs;
    IOBufferMemoryDescriptor *bmd = (IOBufferMemoryDescriptor *)segs[0]._ds_mem;

    if (bmd != NULL) {
        bmd->complete();
        bmd->release();
    }
    segs[0]._ds_mem = NULL;
    segs[0]._ds_va = NULL;
}

extern "C" int
bus_dmamem_map(bus_dma_tag_t t, bus_dma_segment_t *segs, int nsegs,
    size_t size, caddr_t *kvap, int flags)
{
    (void)t;
    (void)nsegs;
    (void)size;
    (void)flags;
    IOBufferMemoryDescriptor *bmd = (IOBufferMemoryDescriptor *)segs[0]._ds_mem;

    if (bmd == NULL)
        return EINVAL;
    *kvap = (caddr_t)bmd->getBytesNoCopy();
    return 0;
}

extern "C" void
bus_dmamem_unmap(bus_dma_tag_t t, caddr_t kva, size_t size)
{
    (void)t;
    (void)kva;
    (void)size;
}
