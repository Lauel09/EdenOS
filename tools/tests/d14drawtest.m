/*
 * d14drawtest — D14 graphics gate: CoreGraphics (Onyx2D) draws into /dev/fb.
 *
 * Stage 1 draws a known scene into a malloc'd bitmap and checks the pixels
 * (isolates the graphics libraries).  Stage 2 draws the same scene straight
 * into the mmap'd GOP framebuffer and reads the pixels back.  Prints one
 * verdict line each: D14-DRAW-MEM-OK / D14-DRAW-FB-OK, or a FAIL line.
 *
 * Scene (all colours opaque, BGRA in memory):
 *   background blue  (0,0,255), red rect (64,64)-(192,192), green triangle.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define RED   0x00ff0000u
#define BLUE  0x000000ffu
#define GREEN 0x0000ff00u

static void scene(CGContextRef c, size_t w, size_t h)
{
	CGContextSetRGBFillColor(c, 0, 0, 1, 1);
	CGContextFillRect(c, CGRectMake(0, 0, w, h));
	CGContextSetRGBFillColor(c, 1, 0, 0, 1);
	CGContextFillRect(c, CGRectMake(64, 64, 128, 128));
	CGContextSetRGBFillColor(c, 0, 1, 0, 1);
	CGContextMoveToPoint(c, 300, 300);
	CGContextAddLineToPoint(c, 500, 300);
	CGContextAddLineToPoint(c, 300, 500);
	CGContextFillPath(c);
	CGContextFlush(c);
}

/* Compare pixels ignoring the unused/alpha byte. */
/* Points are in CG user space (origin bottom-left); memory row = h-1-y.
 * A point outside the surface is skipped: the same table runs over the
 * 800x700 bitmap and the 800x600 framebuffer. */
static int check(const volatile uint32_t *px, size_t stride4, size_t w,
    size_t h, const char *tag)
{
	struct { size_t x, y; uint32_t want; } t[] = {
		{ 10, 10, BLUE }, { 100, 100, RED }, { 320, 320, GREEN },
		{ 600, 600, BLUE }, { 100, 400, BLUE },
	};
	int i, bad = 0;

	for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++) {
		uint32_t got;
		if (t[i].x >= w || t[i].y >= h)
			continue;
		got = px[(h - 1 - t[i].y) * stride4 + t[i].x] & 0x00ffffffu;
		if (got != t[i].want) {
			printf("D14-DRAW-FAIL %s (%zu,%zu) got 0x%06x want 0x%06x\n",
			    tag, t[i].x, t[i].y, got, t[i].want);
			bad = 1;
		}
	}
	return bad;
}

static CGContextRef make_ctx(void *data, size_t w, size_t h, size_t rowbytes)
{
	CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
	CGContextRef c = CGBitmapContextCreate(data, w, h, 8, rowbytes, cs,
	    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
	CGColorSpaceRelease(cs);
	return c;
}

int main(void)
{
	size_t w = 800, h = 700, mrow = w * 4;
	uint32_t *mem;
	CGContextRef c;
	int fd, stride = 0, bad;
	struct fbtype fb;
	size_t size;
	void *fbmem;

	@autoreleasepool {
		mem = calloc(h, mrow);
		c = make_ctx(mem, w, h, mrow);
		if (c == NULL) {
			printf("D14-DRAW-FAIL CGBitmapContextCreate(mem)\n");
			return 1;
		}
		scene(c, w, h);
		bad = check(mem, mrow / 4, w, h, "mem");
		CGContextRelease(c);
		if (bad)
			return 1;
		printf("D14-DRAW-MEM-OK\n");
		fflush(stdout);

		fd = open("/dev/fb", O_RDWR);
		if (fd < 0) {
			printf("D14-DRAW-FAIL open(/dev/fb)\n");
			return 1;
		}
		memset(&fb, 0, sizeof(fb));
		if (ioctl(fd, FBIOGTYPE, &fb) < 0 ||
		    ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
			printf("D14-DRAW-FAIL ioctl\n");
			return 1;
		}
		size = ((size_t)stride * fb.fb_height + 4095) & ~(size_t)4095;
		fbmem = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (fbmem == MAP_FAILED) {
			printf("D14-DRAW-FAIL mmap\n");
			return 1;
		}
		c = make_ctx(fbmem, fb.fb_width, fb.fb_height, stride);
		if (c == NULL) {
			printf("D14-DRAW-FAIL CGBitmapContextCreate(fb)\n");
			return 1;
		}
		scene(c, fb.fb_width, fb.fb_height);
		bad = check((volatile uint32_t *)fbmem, stride / 4, fb.fb_width,
		    fb.fb_height, "fb");
		CGContextRelease(c);
		if (bad)
			return 1;
		printf("D14-DRAW-FB-OK %dx%d\n", fb.fb_width, fb.fb_height);
	}
	return 0;
}
