/*
 * fbdev.c: BSD /dev/fb framebuffer device driver
 *
 * Exposes the EFI GOP framebuffer (driven by IOGOPFramebuffer) as a
 * BSD character device at /dev/fb.  Userspace (WindowServer's
 * BSDFramebuffer) can query display geometry via FBIOGTYPE /
 * FBIO_GETLINEWIDTH ioctls and memory-map the framebuffer via mmap.
 *
 * The framebuffer physical address and geometry come from
 * PE_current_console(), which is populated by the PE video
 * subsystem during early boot and updated by IOGOPFramebuffer.
 */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/conf.h>
#include <sys/proc.h>
#include <sys/uio.h>
#include <sys/malloc.h>
#include <sys/mman.h>
#include <sys/fbio.h>
#include <sys/fbdev.h>
#include <miscfs/devfs/devfs.h>
#include <libkern/OSAtomic.h>

#include <pexpert/pexpert.h>      /* PE_current_console */
#include <vm/vm_map.h>            /* vm_map_enter_mem_object */
#include <vm/pmap.h>              /* ppnum_t, PAGE_SHIFT */
#include <mach/vm_param.h>        /* PAGE_SIZE, round_page, trunc_page */
#include <device/device_port.h>   /* DEVICE_PAGER_CONTIGUOUS */
#include <vm/vm_kern_xnu.h>    /* device_pager_setup/populate */
#include <vm/vm_iokit.h>       /* vm_map_enter_mem_object_prefault */

int fbdev_major = -1;
static void *fbdev_node = NULL;
#if defined(__x86_64__)
static volatile UInt32 fbdev_owns_screen = 0;
#endif

/*
 * Geometry validity for the discovered GOP mode. IOGOPFramebuffer stores
 * v_baseAddr with the low "force mapping" bit set (cf. video_console.c,
 * which masks & ~3), so mask it before any use. Refuse modes whose stride
 * cannot hold a row instead of publishing a geometry userspace cannot map.
 */
static int
fbdev_video_ok(const PE_Video *video)
{
	unsigned long rowBytes;

	if ((video->v_baseAddr & ~(unsigned long)3) == 0 ||
	    video->v_width == 0 || video->v_height == 0 ||
	    video->v_rowBytes == 0 ||
	    (video->v_depth != 24 && video->v_depth != 32)) {
		return 0;
	}
	rowBytes = video->v_width * (video->v_depth / 8);
	if (video->v_rowBytes < rowBytes) {
		return 0;
	}
	if ((uint64_t)video->v_rowBytes * video->v_height > 0x7fffffffULL) {
		return 0;
	}
	return 1;
}

/* Forward declarations */
static int fbdev_open(dev_t dev, int flags, int devtype, struct proc *p);
static int fbdev_close(dev_t dev, int flags, int devtype, struct proc *p);
static int fbdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int flag, struct proc *p);
int fbdev_mmap(dev_t dev, vm_map_t map, vm_map_offset_t addr,
               vm_size_t size, vm_prot_t prot, vm_map_offset_t *retvalp);

static struct cdevsw fbdev_cdevsw = {
	.d_open       = fbdev_open,
	.d_close      = fbdev_close,
	.d_read       = eno_rdwrt,
	.d_write      = eno_rdwrt,
	.d_ioctl      = fbdev_ioctl,
	.d_stop       = eno_stop,
	.d_reset      = eno_reset,
	.d_ttys       = NULL,
	.d_select     = eno_select,
	.d_mmap       = eno_mmap,
	.d_strategy   = eno_strat,
	.d_reserved_1 = NULL,
	.d_reserved_2 = NULL,
	.d_type       = D_DISK,   /* non-tty char device */
};

/*
 * fbdev_init - MASTER pseudo-device init entry point.
 * Registers the char device and creates /dev/fb.
 */
int
fbdev_init(__unused int the_cnt)
{
	fbdev_major = cdevsw_add(-1, &fbdev_cdevsw);
	if (fbdev_major < 0) {
		printf("fbdev: cdevsw_add() failed");
		return fbdev_major;
	}

	/* Create /dev/fb */
	fbdev_node = devfs_make_node(makedev(fbdev_major, 0), DEVFS_CHAR,
	    UID_ROOT, GID_WHEEL, 0600, "fb");
	if (fbdev_node == NULL) {
		printf("fbdev: devfs_make_node(/dev/fb) failed");
		cdevsw_remove(fbdev_major, &fbdev_cdevsw);
		fbdev_major = -1;
		return ENODEV;
	}

	printf("fbdev: /dev/fb registered (major %d)", fbdev_major);
	return 0;
}

/*
 * fbdev_open - open /dev/fb
 */
static int
fbdev_open(__unused dev_t dev, __unused int flags,
           __unused int devtype, __unused struct proc *p)
{
	/* Just verify the framebuffer is present */
	PE_Video video;
	if (PE_current_console(&video) != 0 || !fbdev_video_ok(&video)) {
		return ENXIO;
	}
	return 0;
}

/*
 * fbdev_close - close /dev/fb
 */
static int
fbdev_close(__unused dev_t dev, __unused int flags,
            __unused int devtype, __unused struct proc *p)
{
#if defined(__x86_64__)
	if (OSCompareAndSwap(1, 0, &fbdev_owns_screen)) {
		uint32_t v = 0;

		/* The boot picture stays unless the boot is verbose. */
		if (PE_parse_boot_argn("-v", &v, sizeof(v)) ||
		    PE_parse_boot_argn("-s", &v, sizeof(v))) {
			initialize_screen(NULL, kPETextScreen);
		}
	}
#endif
	return 0;
}

/*
 * fbdev_ioctl - handle FBIOGTYPE, FBIO_GETLINEWIDTH
 */
static int
fbdev_ioctl(__unused dev_t dev, u_long cmd, caddr_t data,
            __unused int flag, __unused struct proc *p)
{
	PE_Video video;

	if (PE_current_console(&video) != 0 || !fbdev_video_ok(&video)) {
		return ENXIO;
	}

	switch (cmd) {
	case FBIOGTYPE: {
		struct fbtype *fb = (struct fbtype *)data;
		fb->fb_type     = FB_TYPE_RGBX;
		fb->fb_width    = video.v_width;
		fb->fb_height   = video.v_height;
		fb->fb_depth    = video.v_depth;
		fb->fb_cmsize   = 0;
		fb->fb_size     = video.v_rowBytes * video.v_height;
		fb->fb_widthbytes = video.v_rowBytes;
		return 0;
	}
	case FBIO_GETLINEWIDTH: {
		int *stride = (int *)data;
		*stride = video.v_rowBytes;
		return 0;
	}
	default:
		return ENOTTY;
	}
}

/*
 * fbdev_mmap - memory-map the framebuffer into the caller's address space.
 *
 * Builds a device-pager-backed VM object whose pages are the contiguous
 * physical GOP framebuffer pages reported by PE_current_console, then maps
 * that object into the caller's map.  The device pager is the smallest
 * mapping primitive available to a BSD char driver here: pmap_enter() and
 * struct _vm_map are MACH_KERNEL_PRIVATE and not visible to bsd builds.
 * Called from the VFS mmap path for /dev/fb (kern_mman.c).
 */
int
fbdev_mmap(dev_t dev, vm_map_t map, vm_map_offset_t addr,
           vm_size_t size, vm_prot_t prot, vm_map_offset_t *retvalp)
{
#pragma unused(dev)
	PE_Video video;
	vm_map_offset_t map_addr;
	memory_object_t pager;
	ppnum_t base_ppn;
	vm_size_t fb_size, map_size;
	kern_return_t kr;
	int error = 0;

	/* Verify the framebuffer is present */
	if (PE_current_console(&video) != 0 || !fbdev_video_ok(&video)) {
		return ENXIO;
	}

	/* Clamp the mapping size to the framebuffer size */
	fb_size = (vm_size_t)video.v_rowBytes * video.v_height;
	if (size == 0 || size > fb_size) {
		size = fb_size;
	}
	map_size = round_page(size);
	map_addr = trunc_page(addr);
	base_ppn = (ppnum_t)(trunc_page(video.v_baseAddr) >> PAGE_SHIFT);

	/*
	 * Create a physically contiguous write-combining device pager
	 * (DEVICE_PAGER_CONTIGUOUS | VM_WIMG_WCOMB).  Using
	 * DEVICE_PAGER_CONTIGUOUS routes faults through vm_fault's
	 * pmap_map_block(..., object->wimg_bits, 0) path, which passes
	 * VM_WIMG_WCOMB directly to pmap_enter even for unmanaged GOP MMIO
	 * pages (whereas the non-contiguous per-page fault path passes
	 * flags=0 and leaves unmanaged MMIO pages Uncached).
	 *
	 * On x86_64, VM_WIMG_WCOMB sets INTEL_PTE_PAT | INTEL_PTE_NCACHE
	 * (PAT index 6, programmed to WC by pat_init() in mtrr.c).
	 * On arm64, it maps via CACHE_ATTRINDX_WRITECOMB (Normal Non-Cacheable,
	 * matching video_console.c).
	 */
	const int pager_flags = DEVICE_PAGER_CONTIGUOUS |
	    DEVICE_PAGER_CACHE_INHIB | DEVICE_PAGER_COHERENT;
	pager = device_pager_setup(MEMORY_OBJECT_NULL, 0, map_size, pager_flags);
	if (pager == MEMORY_OBJECT_NULL) {
		error = ENOMEM;
		goto out;
	}
	kr = device_pager_populate_object(pager, 0, base_ppn, map_size);
	if (kr != KERN_SUCCESS) {
		error = EIO;
		goto out_pager;
	}

	/* A NULL hint means the caller has no fixed address preference. */
	vm_map_kernel_flags_t vmk_flags = VM_MAP_KERNEL_FLAGS_NONE;

	if (addr) {
		vmk_flags.vmf_fixed = true;
		vmk_flags.vmf_overwrite = true;
	}
	kr = vm_map_enter_mem_object_prefault(map, &map_addr, map_size, 0,
	    vmk_flags, (ipc_port_t)pager, 0, prot, prot, NULL, 0);
	if (kr != KERN_SUCCESS) {
		error = EIO;
	}

out_pager:
	memory_object_deallocate(pager);
out:
	if (error == 0) {
		if (retvalp != NULL) {
			*retvalp = map_addr;
		}
#if defined(__x86_64__)
		if ((prot & VM_PROT_WRITE) && OSCompareAndSwap(0, 1, &fbdev_owns_screen)) {
			initialize_screen(NULL, kPEDisableScreen);
		}
#endif
		printf("fbdev: mapped fb base=0x%llx size=%lu at 0x%llx wc=1",
		    (unsigned long long)video.v_baseAddr,
		    (unsigned long)map_size,
		    (unsigned long long)map_addr);
	} else {
		printf("fbdev: mmap failed base=0x%llx size=%lu error=%d",
		    (unsigned long long)video.v_baseAddr,
		    (unsigned long)map_size, error);
	}
	return error;
}
