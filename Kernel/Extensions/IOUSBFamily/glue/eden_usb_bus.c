/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The FreeBSD bus, bus_space, bus_dma, PCI and libc calls the USB sources make.
 */

#include "eden_usb_global.h"
#include "eden_usb_hw.h"

#define	EDEN_USB_PAGE 4096

/* ---- libc ---- */

void
eden_usb_panic(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	eden_os_log(fmt, ap);
	va_end(ap);
	__builtin_trap();
}

int
printf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	eden_os_log(fmt, ap);
	va_end(ap);
	return (0);
}

int
snprintf(char *restrict buf, size_t len, const char *restrict fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = eden_os_vsnprintf(buf, len, fmt, ap);
	va_end(ap);
	return (n);
}

char *
eden_usb_strdup(const char *str)
{
	size_t len = strlen(str) + 1;
	char *copy = eden_os_alloc(len);

	if (copy != NULL)
		memcpy(copy, str, len);
	return (copy);
}

/* ---- bus_space: little-endian memory BAR ---- */

uint8_t
bus_space_read_1(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off)
{
	(void)t;
	return (*(volatile uint8_t *)(h + off));
}

uint16_t
bus_space_read_2(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off)
{
	(void)t;
	return (*(volatile uint16_t *)(h + off));
}

uint32_t
bus_space_read_4(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off)
{
	uint32_t val;

	(void)t;
	val = *(volatile uint32_t *)(h + off);
	eden_os_dma_sync();
	return (val);
}

void
bus_space_write_1(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off,
    uint8_t val)
{
	(void)t;
	eden_os_dma_sync();
	*(volatile uint8_t *)(h + off) = val;
}

void
bus_space_write_2(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off,
    uint16_t val)
{
	(void)t;
	eden_os_dma_sync();
	*(volatile uint16_t *)(h + off) = val;
}

void
bus_space_write_4(bus_space_tag_t t, bus_space_handle_t h, bus_size_t off,
    uint32_t val)
{
	struct eden_usb_hw *hw = (struct eden_usb_hw *)t;

	eden_os_dma_sync();
	*(volatile uint32_t *)(h + off) = val;
	/* The xHCI doorbell array: 256 registers from DBOFF. */
	if (hw != NULL && hw->door_off != 0 &&
	    (uintptr_t)h + off -
	    ((uintptr_t)hw->regs + hw->door_off) < 1024)
		__atomic_add_fetch(&hw->doorbells, 1, __ATOMIC_RELAXED);
}

/* ---- PCI and resources ---- */

static struct eden_usb_hw *
eden_hw(device_t dev)
{
	return (dev->dev_aux);
}

/* For eden_usb_dev.c: the hardware of a controller's device. */
struct eden_usb_hw *
eden_usb_hw_of(device_t dev)
{
	return (eden_hw(dev));
}

uint32_t
pci_read_config(device_t dev, int reg, int width)
{
	return (eden_hw(dev)->config_read(eden_hw(dev)->ctx, reg, width));
}

void
pci_write_config(device_t dev, int reg, uint32_t val, int width)
{
	eden_hw(dev)->config_write(eden_hw(dev)->ctx, reg, val, width);
}

uint16_t
pci_get_vendor(device_t dev)
{
	return (pci_read_config(dev, PCIR_VENDOR, 2));
}

uint16_t
pci_get_device(device_t dev)
{
	return (pci_read_config(dev, PCIR_DEVICE, 2));
}

uint32_t
pci_get_devid(device_t dev)
{
	return (pci_read_config(dev, PCIR_VENDOR, 4));
}

uint8_t
pci_get_class(device_t dev)
{
	return (pci_read_config(dev, PCIR_CLASS, 1));
}

uint8_t
pci_get_subclass(device_t dev)
{
	return (pci_read_config(dev, PCIR_SUBCLASS, 1));
}

uint8_t
pci_get_progif(device_t dev)
{
	return (pci_read_config(dev, PCIR_PROGIF, 1));
}

int
pci_enable_busmaster(device_t dev)
{
	pci_write_config(dev, PCIR_COMMAND,
	    pci_read_config(dev, PCIR_COMMAND, 2) |
	    PCIM_CMD_BUSMASTEREN | PCIM_CMD_MEMEN, 2);
	return (0);
}

int
pci_disable_busmaster(device_t dev)
{
	pci_write_config(dev, PCIR_COMMAND,
	    pci_read_config(dev, PCIR_COMMAND, 2) & ~PCIM_CMD_BUSMASTEREN, 2);
	return (0);
}

/*
 * The interrupt vector is chosen by the host kernel (eden_usb_hw.irq_set), so
 * the driver is told there is no MSI for it to program and takes "rid 0".
 */
int
pci_msi_count(device_t dev)
{
	(void)dev;
	return (0);
}

int
pci_msix_count(device_t dev)
{
	(void)dev;
	return (0);
}

int
pci_alloc_msi(device_t dev, int *count)
{
	(void)dev;
	(void)count;
	return (ENXIO);
}

int
pci_alloc_msix(device_t dev, int *count)
{
	(void)dev;
	(void)count;
	return (ENXIO);
}

int
pci_release_msi(device_t dev)
{
	(void)dev;
	return (0);
}

int
pci_msix_table_bar(device_t dev)
{
	(void)dev;
	return (-1);
}

int
pci_msix_pba_bar(device_t dev)
{
	(void)dev;
	return (-1);
}

/* PCI Bus Power Management 1.2: PMCSR is at offset 4 of capability 1. */
void
eden_usb_pci_power_up(struct eden_usb_hw *hw)
{
	uint32_t bar[6], pmcsr;
	uint16_t cmd;
	uint8_t cap;
	int i, n;

	if ((hw->config_read(hw->ctx, PCIR_STATUS, 2) & PCIM_STATUS_CAPPRESENT) == 0)
		return;
	cap = hw->config_read(hw->ctx, PCIR_CAP_PTR, 1) & 0xfc;
	for (n = 0; cap >= 0x40 && n < 48; n++) {
		if (hw->config_read(hw->ctx, cap, 1) == PCIY_PMG)
			break;
		cap = hw->config_read(hw->ctx, cap + 1, 1) & 0xfc;
	}
	if (cap < 0x40 || n == 48)
		return;
	pmcsr = hw->config_read(hw->ctx, cap + 4, 2);
	if ((pmcsr & PCIM_PSTAT_DMASK) == PCIM_PSTAT_D0)
		return;
	/* D3 to D0 may reset the function, unless it says No_Soft_Reset. */
	cmd = hw->config_read(hw->ctx, PCIR_COMMAND, 2);
	for (i = 0; i < 6; i++)
		bar[i] = hw->config_read(hw->ctx, PCIR_BAR(i), 4);
	/* Leave the write-one-to-clear PME status alone. */
	hw->config_write(hw->ctx, cap + 4,
	    pmcsr & ~(PCIM_PSTAT_DMASK | PCIM_PSTAT_PME), 2);
	eden_os_sleep_ms(10);
	for (i = 0; i < 6; i++)
		hw->config_write(hw->ctx, PCIR_BAR(i), bar[i], 4);
	hw->config_write(hw->ctx, PCIR_COMMAND, cmd, 2);
	printf("IOUSBFamily: powered the controller up from D%u\n",
	    pmcsr & PCIM_PSTAT_DMASK);
}

static void
eden_config_command(struct eden_usb_hw *hw, uint16_t cmd)
{
	hw->config_write(hw->ctx, PCIR_COMMAND, cmd, 2);
}

/*
 * Maps the memory BAR at "reg" from config space, for a bridge whose devices
 * carry no platform resources. The BAR is sized with decoding off (PCI 3.0,
 * 6.2.5.1). One the firmware left at address 0 is placed at the top of the
 * bridge's window, as firmware allocates from the bottom.
 */
static int
eden_map_bar(struct eden_usb_hw *hw, int reg, volatile uint8_t **base,
    size_t *size)
{
	uint32_t lo, hi = 0, mask_lo, mask_hi = 0xffffffffU;
	uint64_t addr, mask, len, window, window_size;
	uint16_t cmd;
	int is64;

	lo = hw->config_read(hw->ctx, reg, 4);
	if ((lo & 1) != 0 || lo == 0xffffffffU) {
		printf("IOUSBFamily: BAR 0x%x is not a memory BAR (0x%08x)\n",
		    reg, lo);
		return (ENXIO);
	}
	is64 = (lo & 6) == 4;
	cmd = hw->config_read(hw->ctx, PCIR_COMMAND, 2);
	eden_config_command(hw, cmd & ~PCIM_CMD_MEMEN);
	if (is64)
		hi = hw->config_read(hw->ctx, reg + 4, 4);
	hw->config_write(hw->ctx, reg, 0xffffffffU, 4);
	mask_lo = hw->config_read(hw->ctx, reg, 4);
	hw->config_write(hw->ctx, reg, lo, 4);
	if (is64) {
		hw->config_write(hw->ctx, reg + 4, 0xffffffffU, 4);
		mask_hi = hw->config_read(hw->ctx, reg + 4, 4);
		hw->config_write(hw->ctx, reg + 4, hi, 4);
	}
	mask = ((uint64_t)mask_hi << 32) | (mask_lo & ~0xfU);
	len = ~mask + 1;
	/* An xHCI register block is far below 256 MiB. */
	if ((mask_lo & ~0xfU) == 0 || len > 0x10000000 ||
	    (len & (len - 1)) != 0) {
		eden_config_command(hw, cmd);
		printf("IOUSBFamily: BAR 0x%x has a bad size mask "
		    "0x%08x:%08x\n", reg, mask_hi, mask_lo);
		return (ENXIO);
	}
	addr = ((uint64_t)hi << 32) | (lo & ~0xfU);
	if (addr == 0) {
		if (hw->bridge_window(hw->ctx, &window, &window_size) != 0 ||
		    len > window_size ||
		    ((window + window_size - len) & ~(len - 1)) < window) {
			eden_config_command(hw, cmd);
			printf("IOUSBFamily: BAR 0x%x is unassigned and the "
			    "bridge has no window for it\n", reg);
			return (ENXIO);
		}
		addr = (window + window_size - len) & ~(len - 1);
		hw->config_write(hw->ctx, reg, (uint32_t)addr | (lo & 0xf), 4);
		if (is64)
			hw->config_write(hw->ctx, reg + 4,
			    (uint32_t)(addr >> 32), 4);
		printf("IOUSBFamily: assigned unset BAR 0x%x at 0x%llx\n",
		    reg, (unsigned long long)addr);
	}
	eden_config_command(hw, cmd | PCIM_CMD_MEMEN);
	if (hw->phys_map(hw->ctx, addr, (size_t)len, base) != 0) {
		printf("IOUSBFamily: cannot map BAR 0x%x at 0x%llx+0x%llx\n",
		    reg, (unsigned long long)addr, (unsigned long long)len);
		return (ENOMEM);
	}
	*size = (size_t)len;
	printf("IOUSBFamily: BAR 0x%x mapped at 0x%llx+0x%llx\n", reg,
	    (unsigned long long)addr, (unsigned long long)len);
	return (0);
}

struct resource *
bus_alloc_resource_any(device_t dev, int type, int *rid, unsigned int flags)
{
	struct eden_usb_hw *hw = eden_hw(dev);
	struct resource *r;

	(void)flags;
	r = eden_os_alloc(sizeof(*r));
	if (r == NULL)
		return (NULL);
	r->type = type;
	r->rid = *rid;
	r->hw = hw;
	if (type != SYS_RES_MEMORY)
		return (r);
	if (hw->bar_map(hw->ctx, *rid, &r->base, &r->size) != 0 &&
	    eden_map_bar(hw, *rid, &r->base, &r->size) != 0) {
		eden_os_free(r);
		return (NULL);
	}
	/* The register BAR tells where the doorbells are (xHCI 5.3.7). */
	if (*rid == PCIR_BAR(0) && r->size >= 0x20) {
		hw->regs = r->base;
		hw->door_off = *(volatile uint32_t *)(r->base + 0x14) & ~3U;
	}
	return (r);
}

int
bus_release_resource(device_t dev, int type, int rid, struct resource *r)
{
	(void)dev;
	(void)type;
	(void)rid;
	eden_os_free(r);
	return (0);
}

bus_space_tag_t
rman_get_bustag(struct resource *r)
{
	return ((bus_space_tag_t)r->hw);
}

bus_space_handle_t
rman_get_bushandle(struct resource *r)
{
	return ((bus_space_handle_t)(uintptr_t)r->base);
}

u_long
rman_get_size(struct resource *r)
{
	return (r->size);
}

int
rman_get_rid(struct resource *r)
{
	return (r->rid);
}

/* An operational register; 0 before the registers are mapped. */
static uint32_t
eden_oper_read(struct eden_usb_hw *hw, unsigned int reg)
{
	uint32_t oper;

	if (hw->regs == NULL)
		return (0);
	oper = *(volatile uint32_t *)hw->regs & 0xff;	/* CAPLENGTH */
	return (*(volatile uint32_t *)(hw->regs + oper + reg));
}

int
eden_usb_irq_lost(struct eden_usb_hw *hw)
{
	/* USBSTS.EINT stays set until the handler clears it. */
	if (hw->delivered || hw->polled || (eden_oper_read(hw, 4) & 0x8) == 0)
		return (0);
	return (++hw->missed >= 2);
}

/*
 * A poller calls the handler without an interrupt, so only let it through
 * while Run/Stop is set: before that the event ring is not set up.
 */
static void
eden_usb_intr(void *arg)
{
	struct eden_usb_hw *hw = arg;

	if (hw->polled) {
		if ((eden_oper_read(hw, 0) & 1) == 0)
			return;
	} else if (!hw->delivered && (eden_oper_read(hw, 4) & 0x8) != 0) {
		hw->delivered = 1;
	}
	hw->handler(hw->handler_arg);
}

int
bus_setup_intr(device_t dev, struct resource *r, int flags,
    driver_filter_t *filter, driver_intr_t *handler, void *arg, void **cookiep)
{
	struct eden_usb_hw *hw = eden_hw(dev);

	(void)r;
	(void)flags;
	if (filter != NULL || handler == NULL)
		return (EINVAL);
	hw->handler = handler;
	hw->handler_arg = arg;
	if (hw->irq_set(hw->ctx, eden_usb_intr, hw) != 0) {
		printf("IOUSBFamily: no interrupt source and no poll timer\n");
		return (ENXIO);
	}
	*cookiep = dev;
	return (0);
}

int
bus_teardown_intr(device_t dev, struct resource *r, void *cookie)
{
	(void)r;
	(void)cookie;
	(void)eden_hw(dev)->irq_set(eden_hw(dev)->ctx, NULL, NULL);
	return (0);
}

/* ---- bus_dma on coherent contiguous memory ---- */

struct eden_dma_tag {
	bus_size_t alignment;
	bus_size_t boundary;
	bus_addr_t lowaddr;
	bus_size_t maxsize;
	bus_size_t maxsegsz;
	int	nsegments;
};

struct eden_dma_map {
	void   *handle;		/* allocation behind bus_dmamem_alloc() */
};

int
bus_dma_tag_create(bus_dma_tag_t parent, bus_size_t alignment,
    bus_size_t boundary, bus_addr_t lowaddr, bus_addr_t highaddr,
    bus_dma_filter_t *filter, void *filterarg, bus_size_t maxsize,
    int nsegments, bus_size_t maxsegsz, int flags, bus_dma_lock_t *lockfunc,
    void *lockfuncarg, bus_dma_tag_t *dmat)
{
	struct eden_dma_tag *t;

	(void)parent;
	(void)highaddr;
	(void)filter;
	(void)filterarg;
	(void)flags;
	(void)lockfunc;
	(void)lockfuncarg;
	t = eden_os_alloc(sizeof(*t));
	if (t == NULL)
		return (ENOMEM);
	t->alignment = alignment ? alignment : 1;
	t->boundary = boundary;
	t->lowaddr = lowaddr;
	t->maxsize = maxsize;
	t->maxsegsz = maxsegsz ? maxsegsz : maxsize;
	t->nsegments = nsegments;
	*dmat = (bus_dma_tag_t)t;
	return (0);
}

int
bus_dma_tag_destroy(bus_dma_tag_t dmat)
{
	eden_os_free(dmat);
	return (0);
}

int
bus_dmamap_create(bus_dma_tag_t dmat, int flags, bus_dmamap_t *mapp)
{
	(void)dmat;
	(void)flags;
	*mapp = eden_os_alloc(sizeof(struct eden_dma_map));
	return (*mapp == NULL ? ENOMEM : 0);
}

int
bus_dmamap_destroy(bus_dma_tag_t dmat, bus_dmamap_t map)
{
	(void)dmat;
	eden_os_free(map);
	return (0);
}

int
bus_dmamem_alloc(bus_dma_tag_t dmat, void **vaddr, int flags,
    bus_dmamap_t *mapp)
{
	struct eden_dma_tag *t = (struct eden_dma_tag *)dmat;
	struct eden_dma_map *map;

	(void)flags;
	map = eden_os_alloc(sizeof(*map));
	if (map == NULL)
		return (ENOMEM);
	*vaddr = eden_os_dma_alloc(t->maxsize, t->alignment, t->lowaddr,
	    &map->handle);
	if (*vaddr == NULL) {
		eden_os_free(map);
		return (ENOMEM);
	}
	*mapp = map;
	return (0);
}

void
bus_dmamem_free(bus_dma_tag_t dmat, void *vaddr, bus_dmamap_t map)
{
	struct eden_dma_map *m = map;

	(void)dmat;
	(void)vaddr;
	eden_os_dma_free(m->handle);
	eden_os_free(m);
}

/*
 * The callback always runs before this returns. Segments honour the tag's
 * maximum segment size and boundary; an address the device cannot reach fails
 * the load, as no bounce buffers exist.
 */
int
bus_dmamap_load(bus_dma_tag_t dmat, bus_dmamap_t map, void *buf,
    bus_size_t buflen, bus_dmamap_callback_t *callback, void *arg, int flags)
{
	struct eden_dma_tag *t = (struct eden_dma_tag *)dmat;
	bus_dma_segment_t *segs;
	const uint8_t *va = buf;
	int nseg = 0, error = 0;

	(void)map;
	(void)flags;
	segs = eden_os_alloc(sizeof(*segs) * (size_t)t->nsegments);
	if (segs == NULL) {
		callback(arg, NULL, 0, ENOMEM);
		return (ENOMEM);
	}
	/*
	 * Page by page, joined up to the tag's limits: every segment but the
	 * first then starts on a page, as usb_busdma.c expects.
	 */
	while (buflen != 0) {
		size_t run = 0;
		uint64_t pa = eden_os_phys(va, buflen, &run);
		bus_size_t len = run < buflen ? run : buflen;
		bus_size_t room = PAGE_SIZE - (pa & (PAGE_SIZE - 1));

		if (len > room)
			len = room;
		if (len > t->maxsegsz)
			len = t->maxsegsz;
		if (t->boundary != 0) {
			room = t->boundary - (pa & (t->boundary - 1));
			if (len > room)
				len = room;
		}
		if (pa == 0 || len == 0 || pa + len - 1 > t->lowaddr) {
			error = EFBIG;
			break;
		}
		if (nseg != 0 &&
		    segs[nseg - 1].ds_addr + segs[nseg - 1].ds_len == pa &&
		    segs[nseg - 1].ds_len + len <= t->maxsegsz &&
		    (t->boundary == 0 || (pa & (t->boundary - 1)) != 0)) {
			segs[nseg - 1].ds_len += len;
		} else {
			if (nseg == t->nsegments) {
				error = EFBIG;
				break;
			}
			segs[nseg].ds_addr = pa;
			segs[nseg].ds_len = len;
			nseg++;
		}
		va += len;
		buflen -= len;
	}
	callback(arg, segs, error ? 0 : nseg, error);
	eden_os_free(segs);
	return (error);
}

void
bus_dmamap_unload(bus_dma_tag_t dmat, bus_dmamap_t map)
{
	(void)dmat;
	(void)map;
}

void
bus_dmamap_sync(bus_dma_tag_t dmat, bus_dmamap_t map, int flags)
{
	(void)dmat;
	(void)map;
	(void)flags;
	eden_os_dma_sync();
}
