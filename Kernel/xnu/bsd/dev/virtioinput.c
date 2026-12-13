/*
 * virtioinput.c: polled virtio-pci input producer for /dev/input/eventN.
 *
 * QEMU virt (and any PCI machine) has no i8042, so the x86_64 ps2.c
 * producer cannot feed evdev on arm64.  This driver claims virtio
 * input devices (QEMU virtio-keyboard-pci / virtio-tablet-pci) found
 * by walking the PCI ECAM window the loader publishes in the device
 * tree ("pci" node reg pairs, BOOT-CONTRACT s6), negotiates the
 * modern virtio-pci transport (spec 1.0, legacy rings only), and
 * converts event-queue records into evdev_inject() calls.  Polling
 * from evdev's read/select path (next to ps2_poll) keeps it
 * interrupt-free; the DT interrupt-map INTIDs exist for a later IRQ
 * follow-up.
 *
 * Discovery is runtime-driven: ECAM base/size from DT, BARs from the
 * capability list, queue size from the device (clamped to VQ_MAX).
 * Where no DT pci node exists (x86_64 ACPI boot) the probe logs once
 * and stays inert; the i8042 producer is unaffected.
 */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/evdev.h>
#include <sys/malloc.h>
#include <kern/locks.h>
#include <kern/clock.h>
#include <kern/thread_call.h>
#include <mach/vm_param.h>
#include <vm/vm_kern.h>
#include <vm/pmap.h>
#include <pexpert/device_tree.h>
/* ml_io_map (arm/machine_routines.h:456, i386/machine_routines.h:148;
 * guarded out of the bsd export set) and pmap_extract (LP64
 * <vm/pmap.h> hides it; decl arm/pmap.h:410). Declared here. */
extern vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern vm_offset_t pmap_extract(pmap_t pmap, vm_map_offset_t va);
#if defined(__x86_64__)
extern ppnum_t pmap_find_phys(pmap_t map, addr64_t va);
#endif

#define VIRTIO_IN_VENDOR	0x1af4
#define VIRTIO_ID_INPUT		18	/* virtio device type */

#define PCI_CFG_VENDOR		0x00
#define PCI_CFG_DEVICE		0x02
#define PCI_CFG_COMMAND		0x04
#define PCI_CFG_CLASS		0x08
#define PCI_CFG_SUBSYS_DEVICE	0x2e
#define PCI_CFG_CAP_PTR		0x34
#define PCI_CMD_MEM_BM		0x0006	/* memory space + bus master */

#define PCI_CAP_ID_VNDR		0x09
#define VIRTIO_PCI_CAP_COMMON	1
#define VIRTIO_PCI_CAP_NOTIFY	2
#define VIRTIO_PCI_CAP_DEVICE	4

/* virtio_pci_common_cfg offsets (spec 1.0 s4.1.4.1) */
#define VC_FEATURE_SELECT	0x00
#define VC_FEATURE		0x04
#define VC_DRIVER_FEATURE_SELECT 0x08
#define VC_DRIVER_FEATURE	0x0c
#define VC_DEVICE_STATUS	0x14
#define VC_QUEUE_SELECT		0x16
#define VC_QUEUE_SIZE		0x18
#define VC_QUEUE_ENABLE		0x1c
#define VC_QUEUE_NOTIFY_OFF	0x1e
#define VC_QUEUE_DESC		0x20
#define VC_QUEUE_AVAIL		0x28
#define VC_QUEUE_USED		0x30

#define VIRTIO_STATUS_ACK		0x01
#define VIRTIO_STATUS_DRIVER		0x02
#define VIRTIO_STATUS_DRIVER_OK		0x04
#define VIRTIO_STATUS_FEATURES_OK	0x08
#define VIRTIO_STATUS_RESET		0x00
#define VIRTIO_F_VERSION_1		32

#define VRING_DESC_F_WRITE	0x2
#define VQ_MAX			128
#define EVBUF_STRIDE		16	/* one page holds every buffer */
#define MAX_VIRTIO_INPUT	4

struct vring_desc {
	uint64_t addr;
	uint32_t len;
	uint16_t flags;
	uint16_t next;
} __attribute__((packed));

struct vring_used_elem {
	uint32_t id;
	uint32_t len;
} __attribute__((packed));

struct virtio_device {
	int		claimed;
	uint32_t	bus, dev, fn;
	vm_offset_t	common;		/* virtio common cfg (mapped) */
	vm_offset_t	notify;		/* notify region (mapped) */
	vm_offset_t	devcfg;		/* device cfg (mapped) */
	uint32_t	notify_mult;
	uint16_t	qnum;		/* negotiated queue size */
	vm_offset_t	ring_page;	/* desc+avail+used, one page */
	vm_offset_t	ring_phys;
	vm_offset_t	ev_page;
	vm_offset_t	ev_phys;
	uint16_t	last_used;
	uint16_t	avail_idx;	/* next avail slot to fill */
	int		frame_node;	/* node of current SYN frame */
};

static struct virtio_device virtio_devs[MAX_VIRTIO_INPUT];
static int virtio_tried;
static int virtio_claimed;
static lck_spin_t virtio_lock;
static lck_grp_t *virtio_lck_grp;
static int virtio_lock_ready;

/*
 * libinput only reads its evdev fd when epoll reports readiness, and
 * readiness appears only after evdev_inject() runs; inject runs only from
 * evdev_read/select, which libinput does not call on an idle fd.  A real
 * virtio-input device is interrupt-driven; this polled transport needs a
 * timer to drain the queues so the first event ever reaches select().
 * 20 ms keeps pointer latency under one compositor frame (50 ms).
 */
static thread_call_t virtio_in_tcall;
static int virtio_timer_started;

void virtio_input_poll(void);

static void
virtio_input_timer(thread_call_param_t p0, thread_call_param_t p1)
{
	uint64_t deadline;

	(void)p0;
	(void)p1;
	if (!virtio_lock_ready || virtio_claimed <= 0)
		return;
	virtio_input_poll();
	clock_interval_to_deadline(20, NSEC_PER_MSEC, &deadline);
	thread_call_enter_delayed(virtio_in_tcall, deadline);
}

static void
virtio_input_timer_start(void)
{
	uint64_t deadline;

	if (virtio_timer_started || virtio_claimed <= 0)
		return;
	virtio_in_tcall = thread_call_allocate(virtio_input_timer, NULL);
	if (virtio_in_tcall == NULL) {
		ravyn_klog(KLOG_ERROR,
		    "virtioinput: poll timer allocation failed");
		return;
	}
	virtio_timer_started = 1;
	ravyn_klog(KLOG_INFO,
	    "virtioinput: poll timer 20ms for %d device(s)", virtio_claimed);
	clock_interval_to_deadline(20, NSEC_PER_MSEC, &deadline);
	thread_call_enter_delayed(virtio_in_tcall, deadline);
}

#if defined(__arm64__)
#define virtio_mb() __asm__ volatile("dmb ish" ::: "memory")
#elif defined(__x86_64__)
#define virtio_mb() __asm__ volatile("mfence" ::: "memory")
#else
#define virtio_mb() __sync_synchronize()
#endif

static uint16_t
rd16(vm_offset_t base, uint32_t off)
{
	return *(volatile uint16_t *)(base + off);
}

static uint32_t
rd32(vm_offset_t base, uint32_t off)
{
	return *(volatile uint32_t *)(base + off);
}

static void
wr16(vm_offset_t base, uint32_t off, uint16_t v)
{
	*(volatile uint16_t *)(base + off) = v;
}

static void
wr32(vm_offset_t base, uint32_t off, uint32_t v)
{
	*(volatile uint32_t *)(base + off) = v;
}

/* Map a PCI memory BAR (probed size, page rounded, at least one page).
 * cfg is the function's ECAM-mapped config space.  Returns 0 on failure. */
static vm_offset_t
map_bar(vm_offset_t cfg, uint32_t reg_off)
{
	uint32_t lo = rd32(cfg, reg_off);
	uint32_t saved_lo = lo, saved_hi = 0;
	uint64_t mask, addr;
	vm_size_t size;

	if (lo & 0x1)
		return 0;		/* I/O BAR: virtio caps never use one */
	if (((lo >> 1) & 0x3) == 0x2) {
		saved_hi = rd32(cfg, reg_off + 4);
		wr32(cfg, reg_off, 0xffffffffu);
		wr32(cfg, reg_off + 4, 0xffffffffu);
		mask = ((uint64_t)rd32(cfg, reg_off + 4) << 32) |
		    rd32(cfg, reg_off);
		wr32(cfg, reg_off, saved_lo);
		wr32(cfg, reg_off + 4, saved_hi);
		addr = ((uint64_t)saved_hi << 32) | (saved_lo & ~0xfu);
		mask &= ~0xfull;
	} else {
		wr32(cfg, reg_off, 0xffffffffu);
		mask = rd32(cfg, reg_off) & ~0xfu;
		wr32(cfg, reg_off, saved_lo);
		addr = saved_lo & ~0xfu;
	}
	if (addr == 0 || mask == 0)
		return 0;
	size = (vm_size_t)(~mask + 1);
	if (size < PAGE_SIZE)
		size = PAGE_SIZE;
	size = (size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
	return ml_io_map((vm_offset_t)addr, size);
}

static vm_offset_t
alloc_dma_page(void)
{
	vm_offset_t addr = 0;

	if (kmem_alloc_contig(kernel_map, &addr, PAGE_SIZE,
	    (vm_offset_t)(PAGE_SIZE - 1), 0, 0, KMA_NOPAGEWAIT,
	    VM_KERN_MEMORY_BSD) != KERN_SUCCESS)
		return 0;
	bzero((void *)addr, PAGE_SIZE);
	return addr;
}

/* Walk the vendor capability list; return mapped base+off for `want`. */
static vm_offset_t
find_cap(vm_offset_t cfg, uint8_t want, uint32_t *mult_out)
{
	uint8_t cap = (uint8_t)rd16(cfg, PCI_CFG_CAP_PTR);
	int guard = 0;

	while (cap && guard++ < 32) {
		uint8_t next = *(volatile uint8_t *)(cfg + cap + 1);
		uint8_t type = *(volatile uint8_t *)(cfg + cap + 3);

		if (*(volatile uint8_t *)(cfg + cap) == PCI_CAP_ID_VNDR &&
		    type == want) {
			uint8_t bar = *(volatile uint8_t *)(cfg + cap + 4);
			uint32_t off = rd32(cfg, cap + 8);
			vm_offset_t mapped;

			if (bar >= 6)
				return 0;
			mapped = map_bar(cfg, 0x10 + bar * 4);
			if (mapped == 0)
				return 0;
			if (mult_out)
				*mult_out = rd32(cfg, cap + 12);
			return mapped + off;
		}
		cap = next;
	}
	return 0;
}

/* VIRTIO_INPUT_CFG_ABS_INFO (virtio 1.0 s5.8.4): device-reported range.
 * absinfo{min,max,...} sits in the config union at offset 4. */
#define VIRTIO_INPUT_CFG_ABS_INFO	0x12
#define VIRTIO_INPUT_ABSINFO_SIZE	20

static int
virtio_absinfo(struct virtio_device *vd, uint8_t axis,
    uint32_t *min, uint32_t *max)
{
	volatile uint8_t *cfg = (volatile uint8_t *)vd->devcfg;

	if (cfg == NULL)
		return 0;
	cfg[0] = VIRTIO_INPUT_CFG_ABS_INFO;
	cfg[1] = axis;
	virtio_mb();
	if (cfg[2] < VIRTIO_INPUT_ABSINFO_SIZE)
		return 0;
	virtio_mb();
	*min = *(volatile uint32_t *)(cfg + 8);
	*max = *(volatile uint32_t *)(cfg + 12);
	return *max > *min;
}

static int
virtio_setup_device(struct virtio_device *vd, vm_offset_t ecam)
{
	vm_offset_t cfg = ecam + (vd->bus << 20) + (vd->dev << 15) +
	    (vd->fn << 12);
	uint32_t notify_mult = 0;
	uint16_t qsize, i;
	vm_offset_t desc_virt, avail_virt, used_virt;
	struct vring_desc *desc;
	uint16_t *avail_ring;

	vd->common = find_cap(cfg, VIRTIO_PCI_CAP_COMMON, NULL);
	vd->notify = find_cap(cfg, VIRTIO_PCI_CAP_NOTIFY, &notify_mult);
	if (vd->common == 0 || vd->notify == 0) {
		ravyn_klog(KLOG_ERROR,
		    "virtioinput: %u:%u.%u no common/notify caps\n",
		    vd->bus, vd->dev, vd->fn);
		return -1;
	}
	vd->notify_mult = notify_mult;

	/* Enable memory space + bus mastering for DMA. */
	wr16(cfg, PCI_CFG_COMMAND,
	    rd16(cfg, PCI_CFG_COMMAND) | PCI_CMD_MEM_BM);

	/* Device init handshake (spec 2.1.2). */
	*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) =
	    VIRTIO_STATUS_RESET;
	for (i = 0; i < 10000; i++) {
		if ((*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) &
		    VIRTIO_STATUS_ACK) == 0)
			break;
	}
	*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) =
	    VIRTIO_STATUS_ACK;
	*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) =
	    VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

	/* Offer only VIRTIO_F_VERSION_1 (legacy rings). */
	wr32(vd->common, VC_DRIVER_FEATURE_SELECT, 0);
	wr32(vd->common, VC_DRIVER_FEATURE, 0);
	wr32(vd->common, VC_DRIVER_FEATURE_SELECT, 1);
	wr32(vd->common, VC_DRIVER_FEATURE, 1u << (VIRTIO_F_VERSION_1 - 32));
	*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) =
	    VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
	    VIRTIO_STATUS_FEATURES_OK;
	if ((*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) &
	    VIRTIO_STATUS_FEATURES_OK) == 0) {
		ravyn_klog(KLOG_ERROR, "virtioinput: FEATURES_OK rejected\n");
		return -1;
	}

	/* Queue 0 (events): size is device-reported (spec 4.1.4.1). */
	wr16(vd->common, VC_QUEUE_SELECT, 0);
	qsize = rd16(vd->common, VC_QUEUE_SIZE);
	if (qsize == 0 || qsize > VQ_MAX) {
		ravyn_klog(KLOG_ERROR,
		    "virtioinput: unsupported queue size %u\n", qsize);
		return -1;
	}
	vd->qnum = qsize;

	vd->ring_page = alloc_dma_page();
	vd->ev_page = alloc_dma_page();
	if (vd->ring_page == 0 || vd->ev_page == 0) {
		ravyn_klog(KLOG_ERROR, "virtioinput: DMA page alloc failed\n");
		return -1;
	}
#if defined(__x86_64__)
	vd->ring_phys = (vm_offset_t)pmap_find_phys(kernel_pmap, vd->ring_page) * PAGE_SIZE;
	vd->ev_phys = (vm_offset_t)pmap_find_phys(kernel_pmap, vd->ev_page) * PAGE_SIZE;
#else
	vd->ring_phys = pmap_extract(kernel_pmap, vd->ring_page);
	vd->ev_phys = pmap_extract(kernel_pmap, vd->ev_page);
#endif
	if (vd->ring_phys == 0 || vd->ev_phys == 0) {
		ravyn_klog(KLOG_ERROR, "virtioinput: pmap_extract failed\n");
		return -1;
	}

	desc_virt = vd->ring_page;
	avail_virt = desc_virt + (vm_offset_t)qsize * sizeof(struct vring_desc);
	used_virt = (avail_virt + 4 + (vm_offset_t)qsize * 2 + 2 + 3) &
	    ~(vm_offset_t)3;
	desc = (struct vring_desc *)desc_virt;
	avail_ring = (uint16_t *)(avail_virt + 4);

	for (i = 0; i < qsize; i++) {
		desc[i].addr = vd->ev_phys + (uint64_t)i * EVBUF_STRIDE;
		desc[i].len = 8;	/* struct virtio_input_event */
		desc[i].flags = VRING_DESC_F_WRITE;
		desc[i].next = 0;
		avail_ring[i] = i;
	}
	*(volatile uint16_t *)(avail_virt + 2) = qsize;
	vd->avail_idx = qsize;
	vd->last_used = 0;
	vd->frame_node = 0;

	*(volatile uint64_t *)(vd->common + VC_QUEUE_DESC) = vd->ring_phys;
	*(volatile uint64_t *)(vd->common + VC_QUEUE_AVAIL) =
	    vd->ring_phys + (avail_virt - vd->ring_page);
	*(volatile uint64_t *)(vd->common + VC_QUEUE_USED) =
	    vd->ring_phys + (used_virt - vd->ring_page);
	*(volatile uint8_t *)(vd->common + VC_QUEUE_ENABLE) = 1;
	virtio_mb();

	/* Device config: name (evidence) and absolute axis ranges (published
	 * to evdev so libinput maps the pointer exactly). */
	vd->devcfg = find_cap(cfg, VIRTIO_PCI_CAP_DEVICE, NULL);
	if (vd->devcfg) {
		char name[64];
		unsigned int n, len;

		/* struct virtio_input_config (virtio 1.0 s5.8.4):
		 * select u8, subsel u8, size u8, reserved[5], union at +8.
		 * VIRTIO_INPUT_CFG_ID_NAME = 0x01, name string in the union. */
		*(volatile uint8_t *)(vd->devcfg + 0) = 0x01;
		*(volatile uint8_t *)(vd->devcfg + 1) = 0;
		virtio_mb();
		len = *(volatile uint8_t *)(vd->devcfg + 2);
		if (len >= sizeof(name))
			len = sizeof(name) - 1;
		virtio_mb();
		for (n = 0; n < len; n++) {
			char c = *(volatile char *)(vd->devcfg + 8 + n);

			name[n] = c;
			if (c == '\0')
				break;
		}
		name[n] = '\0';
		ravyn_klog(KLOG_INFO, "virtioinput: device \"%s\"\n", name);
	}

	/* Notify the event queue, then DRIVER_OK. */
	*(volatile uint16_t *)(vd->notify + vd->notify_mult * 0) = 0;
	*(volatile uint8_t *)(vd->common + VC_DEVICE_STATUS) =
	    VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
	    VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
	ravyn_klog(KLOG_INFO,
	    "virtioinput: %u:%u.%u ready (queue %u, notify x%u)\n",
	    vd->bus, vd->dev, vd->fn, qsize, notify_mult);

	/* VIRTIO_INPUT_CFG_ABS_INFO (virtio 1.0 s5.8.4): the device reports
	 * min/max per absolute axis. Publish them for the pointer node. */
	{
		uint32_t xmin, xmax, ymin, ymax;

		if (virtio_absinfo(vd, EVDEV_ABS_X, &xmin, &xmax) &&
		    virtio_absinfo(vd, EVDEV_ABS_Y, &ymin, &ymax)) {
			evdev_set_absinfo(1, EVDEV_ABS_X, (int32_t)xmin,
			    (int32_t)xmax);
			evdev_set_absinfo(1, EVDEV_ABS_Y, (int32_t)ymin,
			    (int32_t)ymax);
			ravyn_klog(KLOG_INFO,
			    "virtioinput: abs X %u..%u Y %u..%u\n",
			    xmin, xmax, ymin, ymax);
		}
	}
	return 0;
}

static void
virtio_probe(void)
{
	DTEntry entry;
	uintptr_t *reg_prop = NULL;
	uint32_t prop_size = 0;
	vm_offset_t ecam = 0;
	uint32_t bus, dev, fn;
	int claimed = 0;

	if (DTFindEntry("compatible", "pci-host-ecam-generic", &entry) ==
	    kSuccess &&
	    DTGetProperty(entry, "reg", (void **)&reg_prop, &prop_size) ==
	    kSuccess && prop_size >= 2 * sizeof(uintptr_t)) {
		vm_size_t ecam_size = (vm_size_t)reg_prop[1];

		ecam = ml_io_map((vm_offset_t)reg_prop[0],
		    ecam_size ? ecam_size : 0x10000000);
		if (ecam)
			ravyn_klog(KLOG_INFO,
			    "virtioinput: DT ECAM 0x%lx+0x%lx\n",
			    (unsigned long)reg_prop[0],
			    (unsigned long)ecam_size);
	}
	if (ecam == 0) {
		/* No DT pci node (x86_64 ACPI boot): stay inert. */
		ravyn_klog(KLOG_INFO,
		    "virtioinput: no DT pci ECAM node, producer inert\n");
		return;
	}

	for (bus = 0; bus < 8; bus++) {
		for (dev = 0; dev < 8; dev++) {
			for (fn = 0; fn < 8; fn++) {
				vm_offset_t cfg = ecam + (bus << 20) +
				    (dev << 15) + (fn << 12);
				uint16_t vendor = rd16(cfg, PCI_CFG_VENDOR);
				uint16_t device, subdev;

				if (vendor != VIRTIO_IN_VENDOR)
					continue;
				device = rd16(cfg, PCI_CFG_DEVICE);
				subdev = rd16(cfg, PCI_CFG_SUBSYS_DEVICE);
				ravyn_klog(KLOG_INFO,
				    "virtioinput: pci %u:%u.%u 1af4:%04x subdev %04x class %06x\n",
				    bus, dev, fn, device, subdev,
				    rd32(cfg, PCI_CFG_CLASS) >> 8);
				if (claimed >= MAX_VIRTIO_INPUT)
					continue;
				/* virtio type 18 (input): subsystem
				 * device id 0x0012, or the transitional
				 * PCI device ids QEMU assigns. */
				if (subdev != VIRTIO_ID_INPUT &&
				    device != 0x1051 && device != 0x1052)
					continue;
				virtio_devs[claimed].bus = bus;
				virtio_devs[claimed].dev = dev;
				virtio_devs[claimed].fn = fn;
				if (virtio_setup_device(&virtio_devs[claimed],
				    ecam) == 0) {
					virtio_devs[claimed].claimed = 1;
					claimed++;
				}
			}
		}
	}
	virtio_claimed = claimed;
	ravyn_klog(KLOG_INFO, "virtioinput: claimed %d input device(s)\n",
	    claimed);
}

static void
virtio_poll_device(struct virtio_device *vd)
{
	vm_offset_t avail_virt = vd->ring_page +
	    (vm_offset_t)vd->qnum * sizeof(struct vring_desc);
	vm_offset_t used_virt = (avail_virt + 4 +
	    (vm_offset_t)vd->qnum * 2 + 2 + 3) & ~(vm_offset_t)3;
	volatile uint16_t *used_idxp = (volatile uint16_t *)(used_virt + 2);
	volatile uint16_t *avail_idxp = (volatile uint16_t *)(avail_virt + 2);
	struct vring_used_elem *used_ring =
	    (struct vring_used_elem *)(used_virt + 4);
	uint16_t *avail_ring = (uint16_t *)(avail_virt + 4);
	uint16_t used_idx;
	int refilled = 0;

	virtio_mb();
	used_idx = *used_idxp;
	if (used_idx == vd->last_used)
		return;
	virtio_mb();
	while (vd->last_used != used_idx) {
		struct vring_used_elem *e =
		    &used_ring[vd->last_used % vd->qnum];
		uint32_t id = e->id;
		volatile uint8_t *evp;
		uint16_t type, code;
		int32_t value;
		int node;

		if (id >= vd->qnum) {
			vd->last_used++;
			continue;
		}
		evp = (volatile uint8_t *)(vd->ev_page + id * EVBUF_STRIDE);
		type = *(volatile uint16_t *)(evp + 0);
		code = *(volatile uint16_t *)(evp + 2);
		value = *(volatile int32_t *)(evp + 4);
		vd->last_used++;

		if (type == EVDEV_EV_KEY && code < 0x100)
			node = 0;		/* keyboard */
		else if (type == EVDEV_EV_ABS || type == EVDEV_EV_REL ||
		    (type == EVDEV_EV_KEY && code >= 0x100))
			node = 1;		/* pointer / buttons */
		else
			node = vd->frame_node;

		if (type == EVDEV_EV_SYN)
			evdev_inject_syn(node);
		else {
			evdev_inject(node, type, code, value);
			vd->frame_node = node;
		}

		/* Resubmit this buffer: ring slot, barrier, then index. */
		avail_ring[vd->avail_idx % vd->qnum] = (uint16_t)id;
		vd->avail_idx++;
		virtio_mb();
		*avail_idxp = vd->avail_idx;
		refilled = 1;
	}
	if (refilled) {
		virtio_mb();
		*(volatile uint16_t *)(vd->notify + vd->notify_mult * 0) = 0;
	}
}

/*
 * virtio_input_init - lock setup, called from evdev_init beside
 * ps2_init.  The PCI probe itself is lazy (first poll, process
 * context), matching ps2_poll's on-demand draining.
 */
void
virtio_input_init(void)
{
	if (!virtio_lock_ready) {
		virtio_lck_grp = lck_grp_alloc_init("virtioinput",
		    LCK_GRP_ATTR_NULL);
		lck_spin_init(&virtio_lock, virtio_lck_grp,
		    lck_attr_alloc_init());
		virtio_lock_ready = 1;
	}
}

/*
 * virtio_input_poll - drain claimed virtio input queues into evdev.
 * Called from evdev_read/evdev_select beside ps2_poll().  The probe
 * runs unlocked on first use (it may sleep/map); concurrent first
 * callers simply see zero claimed devices until it completes.
 */
void
virtio_input_poll(void)
{
	int i;

	if (!virtio_lock_ready)
		virtio_input_init();
	if (!virtio_tried) {
		virtio_tried = 1;
		virtio_probe();
	}
	lck_spin_lock(&virtio_lock);
	for (i = 0; i < virtio_claimed; i++) {
		if (virtio_devs[i].claimed)
			virtio_poll_device(&virtio_devs[i]);
	}
	lck_spin_unlock(&virtio_lock);
	virtio_input_timer_start();
}
