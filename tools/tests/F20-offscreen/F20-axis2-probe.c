/* SPDX-License-Identifier: MPL-2.0 */
/* F20: isolate each resampling axis with wider sources (no 1-px special cases).
   argv[1] = output dir. */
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
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    unsigned char vals[4] = {40, 90, 150, 220};
    unsigned char v[16 * 4], h[4 * 16];
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 16; x++) v[y * 16 + x] = vals[y];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 4; x++) h[y * 4 + x] = vals[x];
    int scales[] = {8, 12, 16, 24};
    for (int i = 0; i < 4; i++) {
        int s = scales[i];
        dump(dir, "vaxis2", v, 16, 4, 16 * s, 4 * s);
        dump(dir, "haxis2", h, 4, 16, 4 * s, 16 * s);
    }
    return 0;
}
