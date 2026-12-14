/* SPDX-License-Identifier: MPL-2.0 */
/* F20: does the high-quality result depend on source size? Checkerboards of
   8x8 and 16x16 at the same destination size. argv[1] = output dir. */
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
    unsigned char c8[64], c16[256];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) c8[y * 8 + x] = ((x + y) & 1) ? 255 : 0;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) c16[y * 16 + x] = ((x / 2 + y / 2) & 1) ? 255 : 0;
    dump(dir, "sz8-64", c8, 8, 8, 64, 64);
    dump(dir, "sz8-128", c8, 8, 8, 128, 128);
    dump(dir, "sz16-128", c16, 16, 16, 128, 128);
    dump(dir, "sz16-64", c16, 16, 16, 64, 64);
    return 0;
}
