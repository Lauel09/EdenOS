/* SPDX-License-Identifier: MPL-2.0 */
/* F20: dump CG high-quality impulse responses at many scales, 16-bit gray.
   One impulse per row is too quantized; use a wide source with impulses every
   32 px so responses do not overlap; output text for offline fitting. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void dump(const unsigned char *src, size_t sw, size_t sh, size_t dw, size_t dh,
                 const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dw, dh, 16, 0, gray, kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, sw * sh, NULL);
    CGImageRef im = CGImageCreate(sw, sh, 8, 8, sw, gray, kCGImageAlphaNone, dp, NULL,
                                 true, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, dw, dh), im);
    const unsigned short *out = CGBitmapContextGetData(ctx);
    printf("%s %zu %zu %zu %zu\n", tag, sw, sh, dw, dh);
    for (size_t y = 0; y < dh; y++) {
        printf("R");
        for (size_t x = 0; x < dw; x++) printf(" %u", out[y * dw + x]);
        printf("\n");
    }
    CGImageRelease(im); CGDataProviderRelease(dp); CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(void) {
    unsigned char src[128 * 4];
    memset(src, 0, sizeof src);
    for (int y = 0; y < 4; y++)
        for (int x = 16; x < 128; x += 32)
            src[y * 128 + x] = 255;
    for (int s = 2; s <= 32; s++) {
        if (s == 9 || s == 11 || s == 13 || s == 14 || s == 15 || s == 17 || s == 18 ||
            s == 19 || s == 20 || s == 21 || s == 22 || s == 23 || s == 25 || s == 26 ||
            s == 27 || s == 28 || s == 29 || s == 30 || s == 31) continue;
        char tag[32];
        snprintf(tag, sizeof tag, "S%d", s);
        dump(src, 128, 4, 128 * s, 4, tag);
    }
    return 0;
}
