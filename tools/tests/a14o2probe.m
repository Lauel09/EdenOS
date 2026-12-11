/*
 * a14o2probe — prove the Onyx2D/O2Context path WindowServer's draw loop uses
 * works on this architecture: create a 64x64 ARGB-first bitmap context,
 * fill it with the D16 proof colours (desktop 0.10/0.16/0.26 and magenta),
 * read the bytes back and assert them.  Prints A14-O2-OK on success.
 *
 * This is the same API sequence as -[BSDFramebuffer openFramebuffer:] +
 * -[WindowServer run]'s proof fill, so a failure here isolates Onyx2D from
 * WindowServer startup.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CGColorSpace.h>
#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2BitmapContext.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2Image.h>
#include <stdio.h>

int main(void)
{
	@autoreleasepool {
		CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
		O2Context *ctx = [O2Context createWithBytes:NULL width:64 height:64
		    bitsPerComponent:8 bytesPerRow:64 * 4 colorSpace:(__bridge O2ColorSpaceRef)cs
		    bitmapInfo:(O2BitmapInfo)kO2ImageAlphaPremultipliedFirst
		    releaseCallback:NULL releaseInfo:NULL];
		if (ctx == nil) {
			printf("A14-O2-FAIL no context\n");
			return 1;
		}
		O2ContextSetRGBFillColor(ctx, 0.10, 0.16, 0.26, 1.0);
		O2ContextFillRect(ctx, (O2Rect)NSMakeRect(0, 0, 64, 64));
		O2ContextSetRGBFillColor(ctx, 1, 0, 1, 1);
		O2ContextFillRect(ctx, (O2Rect)NSMakeRect(8, 8, 16, 16));

		uint8_t *px = [[ctx surface] pixelBytes];
		if (px == NULL) {
			printf("A14-O2-FAIL no pixels\n");
			return 1;
		}
		/* ARGB-first little endian: bytes B,G,R,A.  (8,8) is inside the
		 * proof rect; (48,48) is outside it and inside the desktop fill. */
		uint32_t rect = (uint32_t)px[(8 * 64 + 8) * 4] |
		    ((uint32_t)px[(8 * 64 + 8) * 4 + 1] << 8) |
		    ((uint32_t)px[(8 * 64 + 8) * 4 + 2] << 16);
		uint32_t bg = (uint32_t)px[(48 * 64 + 48) * 4] |
		    ((uint32_t)px[(48 * 64 + 48) * 4 + 1] << 8) |
		    ((uint32_t)px[(48 * 64 + 48) * 4 + 2] << 16);
		printf("A14-O2 rect=0x%06x bg=0x%06x\n", rect, bg);
		/* Quantisation: 0.10/0.16/0.26 -> 0x1a/0x29/0x42 with rounding. */
		if ((rect & 0xFFFFFF) != 0xFF00FF ||
		    (bg & 0xFFFCF0) != 0x1A2840) {
			printf("A14-O2-FAIL colours\n");
			return 1;
		}
		printf("A14-O2-OK\n");
	}
	return 0;
}
