#ifndef _SYS_FBDEV_H_
#define _SYS_FBDEV_H_

#include <sys/types.h>

#ifdef KERNEL_PRIVATE

#include <vm/vm_map.h>
#include <mach/vm_prot.h>

/* Exported by fbdev.c; registered as a pseudo-device via MASTER. */
extern int fbdev_major;

/*
 * Map the framebuffer physical memory into the given map at the
 * given address.  Called from the VFS mmap path for /dev/fb.
 * Returns 0 on success, errno on failure.
 */
int fbdev_mmap(dev_t dev, vm_map_t map, vm_map_offset_t addr,
               vm_size_t size, vm_prot_t prot, vm_map_offset_t *retvalp);

#endif /* KERNEL_PRIVATE */

#endif /* _SYS_FBDEV_H_ */
