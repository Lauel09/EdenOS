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
	(void)t;
	eden_os_dma_sync();
	*(volatile uint32_t *)(h + off) = val;
}

/* ---- PCI and resources ---- */

static struct eden_usb_hw *
eden_hw(device_t dev)
{
	return (dev->dev_aux);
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

struct resource *
bus_alloc_resource_any(device_t dev, int type, int *rid, unsigned int flags)
{
	struct resource *r;

	(void)flags;
	r = eden_os_alloc(sizeof(*r));
	if (r == NULL)
		return (NULL);
	r->type = type;
	r->rid = *rid;
	if (type == SYS_RES_MEMORY && eden_hw(dev)->bar_map(eden_hw(dev)->ctx,
	    *rid, &r->base, &r->size) != 0) {
		eden_os_free(r);
		return (NULL);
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
	(void)r;
	return (NULL);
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

int
bus_setup_intr(device_t dev, struct resource *r, int flags,
    driver_filter_t *filter, driver_intr_t *handler, void *arg, void **cookiep)
{
	(void)r;
	(void)flags;
	if (filter != NULL || handler == NULL)
		return (EINVAL);
	if (eden_hw(dev)->irq_set(eden_hw(dev)->ctx, handler, arg) != 0)
		return (ENXIO);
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
	while (buflen != 0) {
		size_t run = 0;
		uint64_t pa = eden_os_phys(va, buflen, &run);
		bus_size_t len = run < buflen ? run : buflen;

		if (len > t->maxsegsz)
			len = t->maxsegsz;
		if (t->boundary != 0) {
			bus_size_t room = t->boundary - (pa & (t->boundary - 1));

			if (len > room)
				len = room;
		}
		if (pa == 0 || len == 0 || pa + len - 1 > t->lowaddr ||
		    nseg == t->nsegments) {
			error = EFBIG;
			break;
		}
		segs[nseg].ds_addr = pa;
		segs[nseg].ds_len = len;
		nseg++;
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
