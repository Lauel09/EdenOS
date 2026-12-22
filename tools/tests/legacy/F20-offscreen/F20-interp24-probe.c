/* SPDX-License-Identifier: MPL-2.0 */
/* F20: is CG high-quality upscale = resample to 8x per source pixel, then nearest? */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long fnv(const unsigned char *p, size_t n) {
    unsigned long h = 1469598103934665603UL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211UL; }
    return h;
}

static CGImageRef make_checker(void) {
    unsigned char raw[8 * 8 * 4];
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        unsigned char *p = raw + (y * 8 + x) * 4;
        int c = (x + y) % 2;
        p[0] = c ? 255 : 0; p[1] = c ? 0 : 255; p[2] = c ? 128 : 64; p[3] = 255;
    }
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
    CGImageRef im = CGImageCreate(8, 8, 8, 32, 32, rgb,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, dp, NULL, true,
        kCGRenderingIntentDefault);
    return im;
}

static void render(CGImageRef im, size_t w, size_t h, unsigned char **out) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, w, h, 8, 0, rgb,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), im);
    memcpy(*out, CGBitmapContextGetData(ctx), w * h * 4);
    CGContextRelease(ctx);
    CGColorSpaceRelease(rgb);
}

int main(void) {
    CGImageRef im = make_checker();
    unsigned char *o24 = malloc(192 * 192 * 4);
    unsigned char *o8 = malloc(64 * 64 * 4);
    unsigned char *o3 = malloc(192 * 192 * 4);
    unsigned char *o12 = malloc(96 * 96 * 4);
    unsigned char *o6 = malloc(192 * 192 * 4);
    render(im, 192, 192, &o24);
    render(im, 64, 64, &o8);
    render(im, 96, 96, &o12);
    /* nearest 3x of the 64x64 8x render */
    for (int y = 0; y < 192; y++) for (int x = 0; x < 192; x++)
        memcpy(o3 + (y * 192 + x) * 4, o8 + ((y / 3) * 64 + (x / 3)) * 4, 4);
    /* nearest 2x of the 96x96 12x render */
    for (int y = 0; y < 192; y++) for (int x = 0; x < 192; x++)
        memcpy(o6 + (y * 192 + x) * 4, o12 + ((y / 2) * 96 + (x / 2)) * 4, 4);
    printf("H24   %016lx\n", fnv(o24, 192 * 192 * 4));
    printf("N3x8  %016lx\n", fnv(o3, 192 * 192 * 4));
    printf("H8    %016lx\n", fnv(o8, 64 * 64 * 4));
    printf("H12   %016lx\n", fnv(o12, 96 * 96 * 4));
    printf("N2x12 %016lx\n", fnv(o6, 192 * 192 * 4));
    /* compare row 96 pixel by pixel */
    int diff38 = 0, diff1212 = 0, first = -1;
    for (int i = 0; i < 192 * 4; i++) {
        if (o24[96 * 192 * 4 + i] != o3[96 * 192 * 4 + i]) { diff38++; if (first < 0) first = i; }
        if (o24[96 * 192 * 4 + i] != o6[96 * 192 * 4 + i]) diff1212++;
    }
    printf("DIFF 24vs3x8=%d first=%d  24vs2x12=%d\n", diff38, first, diff1212);
    printf("ROW24 ");
    for (int x = 0; x < 24; x++) printf("%d,", o24[(96 * 192 + x) * 4]);
    printf("\nROW8 ");
    for (int x = 0; x < 8; x++) printf("%d,", o8[(32 * 64 + x) * 4]);
    printf("\n");
    return 0;
}
