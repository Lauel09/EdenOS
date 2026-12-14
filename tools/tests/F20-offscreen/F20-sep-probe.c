/* SPDX-License-Identifier: MPL-2.0 */
/* F20: test 2D separability of the high-quality resampler: render f(x)g(y) and
   compare with the outer product of the 1D renders. argv[1] = output dir. */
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
    unsigned char f[8] = {40, 90, 150, 220, 30, 200, 100, 250};
    unsigned char g[8] = {220, 10, 130, 70, 180, 40, 90, 250};
    unsigned char A[64], B[64], C[64];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            A[y * 8 + x] = f[y];
            B[y * 8 + x] = g[x];
            C[y * 8 + x] = (unsigned char)(((int)f[y] * g[x] + 127) / 255);
        }
    for (int s = 8; s <= 16; s *= 2) {
        char na[32], nb[32], nc[32];
        snprintf(na, sizeof na, "sepA-%d", s);
        snprintf(nb, sizeof nb, "sepB-%d", s);
        snprintf(nc, sizeof nc, "sepC-%d", s);
        dump(dir, na, A, 8, 8, 8 * s, 8 * s);
        dump(dir, nb, B, 8, 8, 8 * s, 8 * s);
        dump(dir, nc, C, 8, 8, 8 * s, 8 * s);
    }
    return 0;
}
