/* SPDX-License-Identifier: MPL-2.0 */
/* F20: weight curve w(u) - 2-pixel source [0,255] scaled up, 8-bit gray.
   Output/255 = weight of the white pixel at each destination column. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

static void draw2(size_t dstW, const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, 1, 8, 0, gray,
                                            kCGImageAlphaNone);
    unsigned char src[2] = {0, 255};
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, 2, NULL);
    CGImageRef im = CGImageCreate(2, 1, 8, 8, 2, gray, kCGImageAlphaNone, dp,
                                 NULL, true, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dstW, 1), im);
    const unsigned char *out = CGBitmapContextGetData(ctx);
    printf("%s %zu", tag, dstW);
    for (size_t i = 0; i < dstW; i++) printf(" %u", out[i]);
    printf("\n");
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(void) {
    draw2(32, "W16");
    draw2(34, "W17");
    draw2(48, "W24");
    draw2(64, "W32");
    draw2(96, "W48");
    return 0;
}
