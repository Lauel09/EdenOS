#ifndef _SYS_FBIO_H_
#define _SYS_FBIO_H_

#include <sys/ioccom.h>

/*
 * Framebuffer ioctl definitions and struct fbtype.
 *
 * This matches the BSD /dev/fb interface so that userspace
 * (e.g. WindowServer's BSDFramebuffer) can query framebuffer
 * geometry and memory-map the display buffer.
 */
struct fbtype {
	int32_t	fb_type;		/* framebuffer type (see below) */
	int32_t	fb_width;		/* width in pixels */
	int32_t	fb_height;		/* height in pixels */
	int32_t	fb_depth;		/* bits per pixel */
	int32_t	fb_cmsize;		/* color map size (entries) */
	int32_t	fb_size;		/* total size in bytes */
	int32_t	fb_widthbytes;	/* bytes per row (stride) */
};

/* fb_type values */
#define FB_TYPE_INTEGER_LUT	0	/* indexed color with CLUT */
#define FB_TYPE_LUT_8		1	/* 8-bit indexed color */
#define FB_TYPE_LUT_16		2	/* 16-bit indexed color */
#define FB_TYPE_LUT_32		3	/* 32-bit indexed color */
#define FB_TYPE_RGBX		4	/* direct RGB, no alpha */
#define FB_TYPE_RGBA		5	/* direct RGBA */

#define FBIOGTYPE           _IOWR('f', 1, struct fbtype)
#define FBIO_GETLINEWIDTH   _IOWR('f', 2, int)
#define FBIO_GETBASEADDR    _IOWR('f', 3, uintptr_t)   /* physical base address */

#endif /* _SYS_FBIO_H_ */
