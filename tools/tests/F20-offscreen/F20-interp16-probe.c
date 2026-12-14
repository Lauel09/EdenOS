/* SPDX-License-Identifier: MPL-2.0 */
/* F20: derive CoreGraphics high-quality image resampling from the host,
   with a 16-bit context so kernel weights are visible exactly. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void draw_row16(const unsigned char *src, size_t n, size_t dstW,
                       const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, 1, 16, 0, gray,
                                            kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, n, NULL);
    CGImageRef im = CGImageCreate(n, 1, 8, 8, n, gray,
                                 kCGImageAlphaNone, dp, NULL, true,
                                 kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dstW, 1), im);
    const unsigned short *out = CGBitmapContextGetData(ctx);
    printf("%s %zu", tag, dstW);
    for (size_t i = 0; i < dstW; i++) printf(" %u", out[i]);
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
    draw_row16(imp, 16, 16, "IMP1");
    draw_row16(imp, 16, 32, "IMP2");
    draw_row16(imp, 16, 48, "IMP3");
    draw_row16(imp, 16, 64, "IMP4");
    draw_row16(imp, 16, 80, "IMP5");
    draw_row16(imp, 16, 96, "IMP6");
    draw_row16(imp, 16, 128, "IMP8");
    draw_row16(imp, 16, 192, "IMP12");
    draw_row16(imp, 16, 256, "IMP16");
    /* step: 16-wide source, left 8 black right 8 white */
    unsigned char step[16];
    for (int i = 0; i < 16; i++) step[i] = i < 8 ? 0 : 255;
    draw_row16(step, 16, 64, "STEP4");
    draw_row16(step, 16, 128, "STEP8");
    return 0;
}
