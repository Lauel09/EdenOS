/* SPDX-License-Identifier: MPL-2.0 */
/* F20: 8-bit impulse response at 24x (the p21 scale) - is it tripled? */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    unsigned char src[16];
    memset(src, 0, sizeof src);
    src[8] = 255;
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    for (int s = 8; s <= 24; s += 8) {
        size_t w = 16 * s;
        CGContextRef ctx = CGBitmapContextCreate(NULL, w, 1, 8, 0, gray, kCGImageAlphaNone);
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, 16, NULL);
        CGImageRef im = CGImageCreate(16, 1, 8, 8, 16, gray, kCGImageAlphaNone, dp, NULL,
                                     true, kCGRenderingIntentDefault);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
        CGContextDrawImage(ctx, CGRectMake(0, 0, w, 1), im);
        const unsigned char *out = CGBitmapContextGetData(ctx);
        printf("S%d", s);
        for (size_t i = 8 * s - 4 * s; i < 8 * s + 4 * s; i++) printf(" %u", out[i]);
        printf("\n");
        CGImageRelease(im); CGDataProviderRelease(dp); CGContextRelease(ctx);
    }
    CGColorSpaceRelease(gray);
    return 0;
}
