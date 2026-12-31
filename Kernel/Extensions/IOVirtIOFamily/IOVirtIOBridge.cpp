/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Thin IOKit layer used by the FreeBSD VirtIO compatibility code.
 */
#include "IOVirtIOBridge.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOTypes.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <kern/clock.h>
#include <kern/debug.h>
#include <kern/thread.h>
#include <mach/kern_return.h>
#include <string.h>
#include <sys/errno.h>

/* ------------------------------------------------------------------ */
/* Logging, panic and time                                            */
/* ------------------------------------------------------------------ */

void
eden_io_puts(const char *s)
{
	if (s != NULL)
		IOLog("%s", s);
}

void
eden_io_panic(const char *s)
{
	panic("%s", s != NULL ? s : "virtio panic");
}

void
eden_io_delay_us(uint32_t us)
{
	if (us == 0)
		us = 1;
	IODelay(us);
}

void
eden_io_sleep_ms(uint32_t ms)
{
	if (ms == 0)
		ms = 1;
	IOSleep(ms);
}

uint64_t
eden_io_now_ms(void)
{
	uint64_t t = 0, ns = 0;
	clock_get_uptime(&t);
	absolutetime_to_nanoseconds(t, &ns);
	return ns / 1000000ULL;
}

/* ------------------------------------------------------------------ */
/* Ordinary memory                                                    */
/* ------------------------------------------------------------------ */

void *
eden_io_alloc(size_t size, int zero)
{
	if (size == 0)
		size = 1;
	void *p = IOMalloc(size);
	if (p != NULL && zero)
		memset(p, 0, size);
	return p;
}

void
eden_io_free_mem(void *ptr, size_t size)
{
	if (ptr != NULL)
		IOFree(ptr, size);
}

/* ------------------------------------------------------------------ */
/* Locks and sleep                                                    */
/* ------------------------------------------------------------------ */

void *
eden_io_lock_alloc(void)
{
	return IOLockAlloc();
}

void
eden_io_lock_free(void *lock)
{
	if (lock != NULL)
		IOLockFree((IOLock *)lock);
}

void
eden_io_lock_lock(void *lock)
{
	if (lock != NULL)
		IOLockLock((IOLock *)lock);
}

void
eden_io_lock_unlock(void *lock)
{
	if (lock != NULL)
		IOLockUnlock((IOLock *)lock);
}

void *
eden_io_global_lock(void)
{
	static IOLock *gLock = NULL;
	if (gLock == NULL)
		gLock = IOLockAlloc();
	return gLock;
}

int
eden_io_lock_sleep_ms(void *lock, void *chan, uint64_t timeout_ms)
{
	if (lock == NULL)
		return EINVAL;
	if (timeout_ms == ~0ULL) {
		(void)IOLockSleep((IOLock *)lock, chan, THREAD_UNINT);
		return 0;
	}
	uint64_t deadline;
	clock_interval_to_deadline((uint32_t)(timeout_ms > 0x7fffffffULL ?
	    0x7fffffffU : timeout_ms), kMillisecondScale, &deadline);
	int r = IOLockSleepDeadline((IOLock *)lock, chan,
	    (AbsoluteTime)deadline, THREAD_UNINT);
	return (r == THREAD_TIMED_OUT ? EWOULDBLOCK : 0);
}

void
eden_io_lock_wakeup(void *lock, void *chan)
{
	if (lock != NULL)
		IOLockWakeup((IOLock *)lock, chan, false);
}

/* ------------------------------------------------------------------ */
/* PCI config, capabilities, BAR mapping                              */
/* ------------------------------------------------------------------ */

static inline IOPCIDevice *
eden_pci(void *pci)
{
	return (IOPCIDevice *)pci;
}

uint8_t
eden_io_pci_read8(void *pci, uint32_t off)
{
	return eden_pci(pci) != NULL ? eden_pci(pci)->configRead8(off) : 0xff;
}

uint16_t
eden_io_pci_read16(void *pci, uint32_t off)
{
	return eden_pci(pci) != NULL ? eden_pci(pci)->configRead16(off) : 0xffff;
}

uint32_t
eden_io_pci_read32(void *pci, uint32_t off)
{
	return eden_pci(pci) != NULL ? eden_pci(pci)->configRead32(off) :
	    0xffffffffU;
}

void
eden_io_pci_write8(void *pci, uint32_t off, uint8_t val)
{
	if (eden_pci(pci) != NULL)
		eden_pci(pci)->configWrite8(off, val);
}

void
eden_io_pci_write16(void *pci, uint32_t off, uint16_t val)
{
	if (eden_pci(pci) != NULL)
		eden_pci(pci)->configWrite16(off, val);
}

void
eden_io_pci_write32(void *pci, uint32_t off, uint32_t val)
{
	if (eden_pci(pci) != NULL)
		eden_pci(pci)->configWrite32(off, val);
}

void
eden_io_pci_enable(void *pci)
{
	IOPCIDevice *p = eden_pci(pci);
	if (p == NULL)
		return;
	p->setBusMasterEnable(true);
	p->setMemoryEnable(true);
}

int
eden_io_pci_msix_table_bar(void *pci)
{
	IOPCIDevice *p = eden_pci(pci);
	if (p == NULL)
		return -1;
	UInt8 cap = 0;
	if (p->findPCICapability(kIOPCIMSIXCapability, &cap) == 0)
		return -1;
	uint32_t table = p->configRead32((UInt32)cap + 4);
	int bir = (int)(table & 0x7);
	return bir;
}

struct eden_one_bar {
	IOMemoryMap *map;
	uint8_t *base;
	uint64_t len;
	uint64_t paddr;
};

static bool
eden_read_bar(IOPCIDevice *pci, UInt8 reg, uint64_t *outBase, uint64_t *outSize)
{
	if (pci == NULL || outBase == NULL || outSize == NULL)
		return false;
	const uint16_t savedCmd = pci->configRead16(kIOPCIConfigCommand);
	const uint32_t savedLo = pci->configRead32(reg);
	uint32_t savedHi = 0;
	if (savedLo & 0x1)
		return false;
	const bool is64 = ((savedLo & 0x6) == 0x4);
	if (is64) {
		if (reg > kIOPCIConfigBaseAddress4)
			return false;
		savedHi = pci->configRead32(reg + 4);
	}
	pci->configWrite16(kIOPCIConfigCommand, savedCmd & ~(uint16_t)0x3);
	pci->configWrite32(reg, 0xffffffffU);
	if (is64)
		pci->configWrite32(reg + 4, 0xffffffffU);
	const uint32_t maskLo = pci->configRead32(reg);
	const uint32_t maskHi = is64 ? pci->configRead32(reg + 4) :
	    0xffffffffU;
	pci->configWrite32(reg, savedLo);
	if (is64)
		pci->configWrite32(reg + 4, savedHi);
	pci->configWrite16(kIOPCIConfigCommand, savedCmd);

	uint64_t base = savedLo & ~0x0fULL;
	uint64_t sizeMask = maskLo & ~0x0fULL;
	if (is64) {
		base |= ((uint64_t)savedHi << 32);
		sizeMask |= ((uint64_t)maskHi << 32);
	}
	if (!base || !sizeMask)
		return false;
	uint64_t size = (~sizeMask) + 1;
	if (!is64)
		size &= 0xffffffffULL;
	if (size < 0x1000)
		size = 0x1000;
	if (size > 0x10000000ULL)
		return false;
	*outBase = base;
	*outSize = size;
	return true;
}

void *
eden_io_barmap_create(void *pci, int bar, uint8_t **out_base,
    uint64_t *out_len, uint64_t *out_paddr)
{
	IOPCIDevice *p = eden_pci(pci);
	if (p == NULL || bar < 0 || bar >= 6)
		return NULL;
	const UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + bar * 4);
	uint64_t base = 0, size = 0;
	const uint32_t lo = p->configRead32(reg);
	if (!(lo & 0x1)) {
		base = lo & ~0x0fULL;
		if ((lo & 0x6) == 0x4)
			base |= (uint64_t)p->configRead32((UInt8)(reg + 4))
			    << 32;
	}
	IODeviceMemory *dm = p->getDeviceMemoryWithRegister(reg);
	IOMemoryMap *map = NULL;
	if (dm != NULL && dm->getLength() != 0)
		map = dm->map(kIOMapAnywhere);
	if (map == NULL) {
		if (!eden_read_bar(p, reg, &base, &size))
			return NULL;
		IOMemoryDescriptor *desc =
		    IOMemoryDescriptor::withPhysicalAddress(
			(IOPhysicalAddress)base, (IOByteCount)size,
			kIODirectionNone | kIOMemoryMapperNone);
		if (desc == NULL)
			return NULL;
		map = desc->map(kIOMapAnywhere | kIOMapInhibitCache);
		desc->release();
		if (map == NULL)
			return NULL;
	}
	struct eden_one_bar *h = (struct eden_one_bar *)IOMalloc(
	    sizeof(*h));
	if (h == NULL) {
		map->release();
		return NULL;
	}
	if (size == 0)
		size = map->getLength();
	h->map = map;
	h->base = (uint8_t *)map->getVirtualAddress();
	h->len = map->getLength();
	h->paddr = base;
	if (out_base != NULL)
		*out_base = h->base;
	if (out_len != NULL)
		*out_len = h->len;
	if (out_paddr != NULL)
		*out_paddr = h->paddr;
	return h;
}

void
eden_io_barmap_destroy(void *handle)
{
	struct eden_one_bar *h = (struct eden_one_bar *)handle;
	if (h == NULL)
		return;
	if (h->map != NULL)
		h->map->release();
	IOFree(h, sizeof(*h));
}

int
eden_io_pci_shm_lookup(void *pci, uint8_t shmid, uint64_t *out_phys,
    uint64_t *out_len)
{
	IOPCIDevice *p = eden_pci(pci);
	if (p == NULL)
		return 0;
	IOByteCount capOffset = 0;
	UInt32 found;
	while ((found = p->extendedFindPCICapability(0x09, &capOffset)) != 0) {
		UInt8 base = (UInt8)capOffset;
		UInt8 type = p->configRead8((UInt8)(base + 3));
		if (type != 8)
			continue;
		UInt8 id = p->configRead8((UInt8)(base + 5));
		if (id != shmid)
			continue;
		UInt8 bar = p->configRead8((UInt8)(base + 4));
		if (bar >= 6)
			continue;
		UInt8 reg = (UInt8)(kIOPCIConfigBaseAddress0 + bar * 4);
		uint32_t lo = p->configRead32(reg);
		if (lo & 0x1)
			continue;
		uint64_t baddr = lo & ~0x0fULL;
		if ((lo & 0x6) == 0x4)
			baddr |= (uint64_t)p->configRead32((UInt8)(reg + 4))
			    << 32;
		if (!baddr)
			continue;
		uint64_t off = p->configRead32((UInt8)(base + 8));
		if (p->configRead8((UInt8)(base + 2)) >= 24)
			off |= (uint64_t)p->configRead32(
			    (UInt8)(base + 16)) << 32;
		uint64_t len = p->configRead32((UInt8)(base + 12));
		if (p->configRead8((UInt8)(base + 2)) >= 28)
			len |= (uint64_t)p->configRead32(
			    (UInt8)(base + 20)) << 32;
		if (out_phys != NULL)
			*out_phys = baddr + off;
		if (out_len != NULL)
			*out_len = len;
		return 1;
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* MMIO                                                               */
/* ------------------------------------------------------------------ */

uint8_t
eden_io_mmio_read1(volatile const void *p)
{
	return *(volatile const uint8_t *)p;
}

uint16_t
eden_io_mmio_read2(volatile const void *p)
{
	uint16_t v = *(volatile const uint16_t *)p;
	__sync_synchronize();
	return v;
}

uint32_t
eden_io_mmio_read4(volatile const void *p)
{
	uint32_t v = *(volatile const uint32_t *)p;
	__sync_synchronize();
	return v;
}

void
eden_io_mmio_write1(volatile void *p, uint8_t v)
{
	__sync_synchronize();
	*(volatile uint8_t *)p = v;
}

void
eden_io_mmio_write2(volatile void *p, uint16_t v)
{
	__sync_synchronize();
	*(volatile uint16_t *)p = v;
}

void
eden_io_mmio_write4(volatile void *p, uint32_t v)
{
	__sync_synchronize();
	*(volatile uint32_t *)p = v;
}

void
eden_io_barrier(void)
{
	__sync_synchronize();
}

/* ------------------------------------------------------------------ */
/* DMA memory                                                         */
/* ------------------------------------------------------------------ */

struct eden_dma_mem {
	IOBufferMemoryDescriptor *md;
	void *va;
	uint64_t paddr;
	size_t len;
};

void *
eden_io_dma_alloc(size_t size, size_t alignment, uint64_t *out_paddr,
    void **out_vaddr, size_t *out_len)
{
	(void)alignment;
	if (size == 0)
		size = PAGE_SIZE;
	IOBufferMemoryDescriptor *md =
	    IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
	    kIODirectionInOut | kIOMemoryPhysicallyContiguous, size,
	    0xFFFFFFFFULL);
	if (md == NULL) {
		md = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
		    kernel_task,
		    kIODirectionInOut | kIOMemoryPhysicallyContiguous,
		    size, 0ULL);
	}
	if (md == NULL)
		return NULL;
	if (md->prepare() != kIOReturnSuccess) {
		md->release();
		return NULL;
	}
	IOByteCount segLen = 0;
	uint64_t paddr = md->getPhysicalSegment(0, &segLen, 0);
	if (paddr == 0 || segLen < size) {
		md->complete();
		md->release();
		return NULL;
	}
	struct eden_dma_mem *h = (struct eden_dma_mem *)IOMalloc(
	    sizeof(*h));
	if (h == NULL) {
		md->complete();
		md->release();
		return NULL;
	}
	h->md = md;
	h->va = md->getBytesNoCopy();
	h->paddr = paddr;
	h->len = size;
	if (out_paddr != NULL)
		*out_paddr = paddr;
	if (out_vaddr != NULL)
		*out_vaddr = h->va;
	if (out_len != NULL)
		*out_len = size;
	return h;
}

void
eden_io_dma_free(void *handle)
{
	struct eden_dma_mem *h = (struct eden_dma_mem *)handle;
	if (h == NULL)
		return;
	if (h->md != NULL) {
		h->md->complete();
		h->md->release();
	}
	IOFree(h, sizeof(*h));
}

static int
eden_fill_segments(IOMemoryDescriptor *desc, uint64_t offset, size_t len,
    struct eden_io_seg *segs, int maxsegs, int *out_segs)
{
	if (desc == NULL || segs == NULL || out_segs == NULL || maxsegs <= 0)
		return EINVAL;
	int n = 0;
	uint64_t done = 0;
	while (done < len) {
		IOByteCount segLen = 0;
		addr64_t phys = desc->getPhysicalSegment(
		    (IOByteCount)(offset + done), &segLen, 0);
		if (phys == 0 || segLen == 0)
			return EIO;
		if (segLen > len - done)
			segLen = len - done;
		if (n >= maxsegs)
			return EMSGSIZE;
		segs[n].addr = (uint64_t)phys;
		segs[n].len = (uint64_t)segLen;
		n++;
		done += segLen;
	}
	*out_segs = n;
	return 0;
}

int
eden_io_va_segments(const void *vaddr, size_t len, struct eden_io_seg *segs,
    int maxsegs, int *out_segs)
{
	if (out_segs != NULL)
		*out_segs = 0;
	if (len == 0) {
		if (out_segs != NULL)
			*out_segs = 0;
		return 0;
	}
	if (vaddr == NULL)
		return EINVAL;
	IOMemoryDescriptor *desc = IOMemoryDescriptor::withAddress(
	    (void *)vaddr, (IOByteCount)len, kIODirectionNone);
	if (desc == NULL)
		return ENOMEM;
	int err = eden_fill_segments(desc, 0, len, segs, maxsegs, out_segs);
	desc->release();
	return err;
}

int
eden_io_mem_segments(void *mem, uint64_t offset, size_t len,
    struct eden_io_seg *segs, int maxsegs, int *out_segs)
{
	if (out_segs != NULL)
		*out_segs = 0;
	if (len == 0)
		return 0;
	if (mem == NULL)
		return EINVAL;
	return eden_fill_segments((IOMemoryDescriptor *)mem, offset, len,
	    segs, maxsegs, out_segs);
}

/* ------------------------------------------------------------------ */
/* Interrupts                                                         */
/* ------------------------------------------------------------------ */

struct eden_intr {
	IOWorkLoop *workLoop;
	IOInterruptEventSource *source;
	eden_io_intr_filter filter;
	eden_io_intr_cb handler;
	void *arg;
};

static void
eden_io_intr_action(OSObject *owner, IOInterruptEventSource *sender,
    int count)
{
	(void)sender;
	(void)count;
	struct eden_intr *in = (struct eden_intr *)owner;
	if (in == NULL)
		return;
	if (in->filter != NULL) {
		int rc = in->filter(in->arg);
		if (rc == 2 && in->handler != NULL)
			in->handler(in->arg);
	} else if (in->handler != NULL) {
		in->handler(in->arg);
	}
}

void *
eden_io_intr_create(void *pci, eden_io_intr_filter filter,
    eden_io_intr_cb handler, void *arg, int *out_msix)
{
	IOPCIDevice *p = eden_pci(pci);
	if (p == NULL)
		return NULL;
	int chosen = -1;
	int chosenMsix = 0;
	for (int idx = 0; idx < 8; idx++) {
		int type = 0;
		if (p->getInterruptType(idx, &type) != kIOReturnSuccess)
			continue;
		if (!(type & kIOInterruptTypePCIMessaged)) {
			chosen = idx;
			chosenMsix = 0;
			break;
		}
		if (chosen < 0) {
			chosen = idx;
			chosenMsix = 1;
		}
	}
	if (chosen < 0) {
		struct eden_intr *polled = (struct eden_intr *)IOMalloc(
		    sizeof(*polled));
		if (polled == NULL)
			return NULL;
		memset(polled, 0, sizeof(*polled));
		polled->filter = filter;
		polled->handler = handler;
		polled->arg = arg;
		if (out_msix != NULL)
			*out_msix = -1;
		return polled;
	}
	struct eden_intr *in = (struct eden_intr *)IOMalloc(
	    sizeof(*in));
	if (in == NULL)
		return NULL;
	memset(in, 0, sizeof(*in));
	in->filter = filter;
	in->handler = handler;
	in->arg = arg;
	in->workLoop = IOWorkLoop::workLoop();
	if (in->workLoop == NULL) {
		IOFree(in, sizeof(*in));
		return NULL;
	}
	in->source = IOInterruptEventSource::interruptEventSource(
	    (OSObject *)in, eden_io_intr_action, (IOService *)p, chosen);
	if (in->source == NULL ||
	    in->workLoop->addEventSource(in->source) != kIOReturnSuccess) {
		if (in->source != NULL)
			in->source->release();
		in->workLoop->release();
		IOFree(in, sizeof(*in));
		return NULL;
	}
	in->source->enable();
	if (out_msix != NULL)
		*out_msix = chosenMsix;
	return in;
}

void
eden_io_intr_destroy(void *intr)
{
	struct eden_intr *in = (struct eden_intr *)intr;
	if (in == NULL)
		return;
	if (in->source != NULL) {
		in->source->disable();
		if (in->workLoop != NULL)
			in->workLoop->removeEventSource(in->source);
		in->source->release();
	}
	if (in->workLoop != NULL)
		in->workLoop->release();
	IOFree(in, sizeof(*in));
}

void
eden_io_intr_enable(void *intr, int enable)
{
	struct eden_intr *in = (struct eden_intr *)intr;
	if (in == NULL || in->source == NULL)
		return;
	if (enable)
		in->source->enable();
	else
		in->source->disable();
}
