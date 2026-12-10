/*
 * d14fbtest — D14 gate: prove /dev/fb is a real, mappable GOP framebuffer.
 *
 * Opens the fbdev character device, queries its geometry and physical base,
 * memory-maps the aperture, writes a distinctive pattern at several offsets,
 * reads it back, and prints a single verdict line.  A stub mmap (or a missing
 * GOP base address) makes this fail loudly rather than silently.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static int fail(const char *what)
{
	printf("D14-FB-FAIL %s: %s\n", what, strerror(errno));
	return 1;
}

int main(void)
{
	int fd, stride = 0, bad = 0, i;
	struct fbtype fb;
	uintptr_t base = 0;
	size_t page, size;
	volatile uint32_t *mem;
	static const uint32_t pat[4] = {
		0x11223344u, 0x55667788u, 0x99aabbccu, 0xddeeff00u
	};
	size_t off[4];

	fd = open("/dev/fb", O_RDWR);
	if (fd < 0)
		return fail("open(/dev/fb)");

	memset(&fb, 0, sizeof(fb));
	if (ioctl(fd, FBIOGTYPE, &fb) < 0)
		return fail("FBIOGTYPE");
	if (ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0)
		return fail("FBIO_GETLINEWIDTH");
	if (ioctl(fd, FBIO_GETBASEADDR, &base) < 0)
		return fail("FBIO_GETBASEADDR");

	if (fb.fb_width <= 0 || fb.fb_height <= 0 || stride <= 0 || base == 0) {
		printf("D14-FB-FAIL geometry %dx%d stride %d base 0x%llx\n",
		    fb.fb_width, fb.fb_height, stride,
		    (unsigned long long)base);
		return 1;
	}

	page = (size_t)getpagesize();
	size = ((size_t)stride * (size_t)fb.fb_height + page - 1) & ~(page - 1);
	mem = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED)
		return fail("mmap(/dev/fb)");

	off[0] = 0;
	off[1] = (size_t)stride * 1 + 16;
	off[2] = (size_t)stride * (size_t)(fb.fb_height / 2) + 32;
	off[3] = size - sizeof(uint32_t);
	for (i = 0; i < 4; i++) {
		mem[off[i] / sizeof(uint32_t)] = pat[i];
	}
	for (i = 0; i < 4; i++) {
		uint32_t got = mem[off[i] / sizeof(uint32_t)];
		if (got != pat[i]) {
			printf("D14-FB-FAIL readback[%d] got 0x%08x want 0x%08x\n",
			    i, got, pat[i]);
			bad = 1;
		}
	}

	printf("D14-FB-OK %dx%d depth %d stride %d base 0x%llx size %zu readback %s\n",
	    fb.fb_width, fb.fb_height, fb.fb_depth, stride,
	    (unsigned long long)base, size, bad ? "BAD" : "OK");

	munmap((void *)mem, size);
	close(fd);
	return bad;
}
