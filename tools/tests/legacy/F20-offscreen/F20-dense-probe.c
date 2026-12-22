/* SPDX-License-Identifier: MPL-2.0 */
/* F20: dense 1-D kernel sampling - impulse at source pixel 8 of a 16-wide
   row, 16-bit gray output, scales 4..40. Each scale samples w(d) at a
   different phase grid, so together they reveal Apple's weight curve. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

static void draw16(const unsigned char *src, size_t n, size_t dstW, int s) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, 1, 16, 0, gray,
                                            kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, n, NULL);
    CGImageRef im = CGImageCreate(n, 1, 8, 8, n, gray, kCGImageAlphaNone, dp,
                                 NULL, true, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dstW, 1), im);
    const unsigned short *out = CGBitmapContextGetData(ctx);
    printf("%d", s);
    for (size_t i = 0; i < dstW; i++)
        printf(" %u", (unsigned)out[i]);
    printf("\n");
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(void) {
    unsigned char imp[16];
    memset(imp, 0, sizeof imp);
    imp[8] = 255;
    for (int s = 4; s <= 40; s++)
        draw16(imp, 16, 16 * s, s);
    return 0;
}
