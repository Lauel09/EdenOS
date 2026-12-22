/* SPDX-License-Identifier: MPL-2.0 */
/* F20: dump raw 8-bit gray renders (impulse, noise, checker) at several scales
   so the host's resampling model can be fitted offline. argv[1] = output dir. */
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
    snprintf(path, sizeof path, "%s/%s-%zux%zu.raw", dir, name, dw, dh);
    FILE *f = fopen(path, "wb");
    const unsigned char *base = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    for (size_t y = 0; y < dh; y++) fwrite(base + y * stride, 1, dw, f);
    fclose(f);
    printf("%s %zu %zu %zu\n", name, dw, dh, stride);
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

static void dumpsrc(const char *dir, const char *name, const unsigned char *p, size_t w, size_t h) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-src.raw", dir, name);
    FILE *f = fopen(path, "wb");
    fwrite(p, 1, w * h, f);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    unsigned char imp[16];
    memset(imp, 0, sizeof imp);
    imp[8] = 200;
    unsigned char noise[32 * 4];
    unsigned int seed = 12345;
    for (size_t i = 0; i < sizeof noise; i++) {
        seed = seed * 1103515245u + 12345u;
        noise[i] = (unsigned char)(seed >> 16);
    }
    unsigned char checker[8 * 8];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            checker[y * 8 + x] = ((x + y) & 1) ? 255 : 0;
    dumpsrc(dir, "imp", imp, 16, 1);
    dumpsrc(dir, "noise", noise, 32, 4);
    dumpsrc(dir, "chk", checker, 8, 8);
    int scales[] = {8, 12, 16, 24};
    for (int i = 0; i < 4; i++) {
        int s = scales[i];
        dump(dir, "imp", imp, 16, 1, 16 * s, 1);
        unsigned char impv2[32];
        for (int y = 0; y < 16; y++) { impv2[2*y] = imp[y]; impv2[2*y+1] = imp[y]; }
        dump(dir, "impv", impv2, 2, 16, 2, 16 * s);
        dump(dir, "noise", noise, 32, 4, 32 * s, 4 * s);
        dump(dir, "chk", checker, 8, 8, 8 * s, 8 * s);
    }
    return 0;
}
