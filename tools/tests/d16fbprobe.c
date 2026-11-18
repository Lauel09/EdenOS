/*
 * d16fbprobe — print the pixel at (x,y) of /dev/fb (default 10,10), e.g.
 * before and after WindowServer starts, to prove it drew through the
 * framebuffer.  Output: "FBPROBE <tag> (x,y)=0xAARRGGBB".
 */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	const char *tag = argc > 1 ? argv[1] : "";
	int x = argc > 2 ? atoi(argv[2]) : 10, y = argc > 3 ? atoi(argv[3]) : 10;
	struct fbtype fb;
	int stride = 0, fd = open("/dev/fb", O_RDWR);
	size_t size;
	volatile uint32_t *mem;

	if (fd < 0 || ioctl(fd, FBIOGTYPE, &fb) < 0 ||
	    ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
		printf("FBPROBE %s FAIL setup\n", tag);
		return 1;
	}
	size = ((size_t)stride * fb.fb_height + 4095) & ~(size_t)4095;
	mem = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) {
		printf("FBPROBE %s FAIL mmap\n", tag);
		return 1;
	}
	printf("FBPROBE %s (%d,%d)=0x%08x\n", tag, x, y, mem[(size_t)y * (stride / 4) + x]);
	return 0;
}
