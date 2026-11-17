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

#include <pexpert/pexpert.h>      /* PE_current_console */
#include <vm/vm_map.h>            /* current_map, vm_map_enter */
#include <vm/pmap.h>              /* pmap_enter, vm_map_pmap */
#include <mach/vm_param.h>        /* PAGE_SIZE */

int fbdev_major = -1;
static void *fbdev_node = NULL;

/* Forward declarations */
static int fbdev_open(dev_t dev, int flags, int devtype, struct proc *p);
static int fbdev_close(dev_t dev, int flags, int devtype, struct proc *p);
static int fbdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int flag, struct proc *p);
static int fbdev_mmap(dev_t dev, vm_map_t map, vm_map_offset_t addr,
                      vm_size_t size, vm_prot_t prot);

static struct cdevsw fbdev_cdevsw = {
	.d_open       = fbdev_open,
	.d_close      = fbdev_close,
	.d_read       = eno_rdwrt,
	.d_write      = eno_rdwrt,
	.d_ioctl      = fbdev_ioctl,
	.d_stop       = eno,
	.d_reset      = eno,
	.d_ttys       = NULL,
	.d_select     = eno,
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
		printf("fbdev: cdevsw_add() failed\n");
		return fbdev_major;
	}

	/* Create /dev/fb */
	fbdev_node = devfs_make_node(makedev(fbdev_major, 0), DEVFS_CHAR,
	    UID_ROOT, GID_WHEEL, 0644, "fb");
	if (fbdev_node == NULL) {
		printf("fbdev: devfs_make_node(/dev/fb) failed\n");
		cdevsw_remove(fbdev_major);
		fbdev_major = -1;
		return ENODEV;
	}

	printf("fbdev: /dev/fb registered (major %d)\n", fbdev_major);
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
	if (PE_current_console(&video) != 0 || video.v_baseAddr == 0) {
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
	return 0;
}

/*
 * fbdev_ioctl - handle FBIOGTYPE, FBIO_GETLINEWIDTH, FBIO_GETBASEADDR
 */
static int
fbdev_ioctl(__unused dev_t dev, u_long cmd, caddr_t data,
            __unused int flag, __unused struct proc *p)
{
	PE_Video video;

	if (PE_current_console(&video) != 0 || video.v_baseAddr == 0) {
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
	case FBIO_GETBASEADDR: {
		uintptr_t *addr = (uintptr_t *)data;
		*addr = video.v_baseAddr;
		return 0;
	}
	default:
		return ENOTTY;
	}
}

/*
 * fbdev_mmap - memory-map the framebuffer into the caller's address space.
 *
 * Maps each physical page of the framebuffer (from PE_current_console)
 * into the given map at the given address using pmap_enter.
 * Called from the VFS mmap path for /dev/fb.
 */
int
fbdev_mmap(dev_t dev, vm_map_t map, vm_map_offset_t addr,
           vm_size_t size, vm_prot_t prot)
{
#pragma unused(dev)
	PE_Video video;
	vm_offset_t pa;
	vm_map_offset_t vaddr;
	vm_size_t map_size;
	int i;
	kern_return_t kr;

	if (PE_current_console(&video) != 0 || video.v_baseAddr == 0) {
		return ENXIO;
	}

	/* Clamp the mapping size to the framebuffer size */
	map_size = (vm_size_t)video.v_rowBytes * video.v_height;
	if (size > map_size)
		size = map_size;

	pa = (vm_offset_t)video.v_baseAddr & ~(PAGE_SIZE - 1);
	vaddr = addr & ~(PAGE_SIZE - 1);

	/* Map each page of the framebuffer into the caller's map */
	for (i = 0; i < size; i += PAGE_SIZE) {
		ppnum_t pn = (ppnum_t)((pa + i) / PAGE_SIZE);

		kr = pmap_enter(vm_map_pmap(map),
		    vaddr + i,
		    pn,
		    prot,
		    prot,
		    0,
		    FALSE);
		if (kr != KERN_SUCCESS) {
			return EIO;
		}
	}

	return 0;
}
