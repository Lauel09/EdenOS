/* SPDX-License-Identifier: MPL-2.0 */
/* F20: 2D impulse response of the high-quality resampler - the most direct
   measurement of Apple's 2D kernel. argv[1] = output dir. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void dump(const char *dir, const char *name, const unsigned char *src,
                 size_t sw, size_t sh, size_t dw, size_t dh) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dw, dh, 8, 0, gray, kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, sw * sh, NULL);
    CGImageRef im = CGImageCreate(sw, sh, 8, 8, sw, gray, kCGImageAlphaNone, dp,
                                 NULL, true, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dw, dh), im);
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.raw", dir, name);
    FILE *f = fopen(path, "wb");
    const unsigned char *base = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    for (size_t y = 0; y < dh; y++) fwrite(base + y * stride, 1, dw, f);
    fclose(f);
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    unsigned char sq[16 * 16];
    memset(sq, 0, sizeof sq);
    sq[8 * 16 + 8] = 200;
    int scales[] = {8, 12, 16, 24};
    for (int i = 0; i < 4; i++) {
        int s = scales[i];
        char name[32];
        snprintf(name, sizeof name, "imp2d-%d", s);
        dump(dir, name, sq, 16, 16, 16 * s, 16 * s);
    }
    return 0;
}
