/* SPDX-License-Identifier: MPL-2.0 */
/* F20: is the high-quality kernel position independent? Multiple impulses in
   one row, each response compared. argv[1] = output dir. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    enum { SW = 64 };
    unsigned char src[SW];
    memset(src, 100, sizeof src);
    int pos[4] = {8, 24, 40, 56};
    for (int i = 0; i < 4; i++) src[pos[i]] = 200;
    int s = 8;
    size_t dw = SW * s;
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dw, 1, 8, 0, gray, kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, SW, NULL);
    CGImageRef im = CGImageCreate(SW, 1, 8, 8, SW, gray, kCGImageAlphaNone, dp, NULL,
                                 true, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dw, 1), im);
    const unsigned char *out = CGBitmapContextGetData(ctx);
    for (int i = 0; i < 4; i++) {
        printf("P%d", pos[i]);
        for (int x = pos[i] * s - 10; x < pos[i] * s + 11; x++) printf(" %d", out[x]);
        printf("\n");
    }
    char path[1024];
    snprintf(path, sizeof path, "%s/multi-imp.raw", dir);
    FILE *f = fopen(path, "wb");
    fwrite(out, 1, dw, f);
    fclose(f);
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
    return 0;
}
