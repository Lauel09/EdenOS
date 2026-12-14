/* SPDX-License-Identifier: MPL-2.0 */
/* F20: constant-source response - reveals whether Apple's high filter
   normalizes per phase. 8-bit gray, constant rows at several scales. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

static void draw_const(unsigned char v, size_t n, size_t dstW, const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, 1, 8, 0, gray,
                                            kCGImageAlphaNone);
    unsigned char *src = malloc(n);
    memset(src, v, n);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, n, NULL);
    CGImageRef im = CGImageCreate(n, 1, 8, 8, n, gray,
                                 kCGImageAlphaNone, dp, NULL, true,
                                 kCGRenderingIntentDefault);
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
    draw_const(100, 16, 64, "CONST4");
    draw_const(100, 16, 128, "CONST8");
    draw_const(100, 16, 192, "CONST12");
    draw_const(100, 16, 32, "CONST2");
    return 0;
}
