/* SPDX-License-Identifier: MPL-2.0 */
/* F20: derive CoreGraphics high-quality image resampling from the host. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned char *last_src;
static size_t last_n;

static void draw_gray_row(const unsigned char *src, size_t n, size_t dstW,
                         CGFloat x0, const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, 1, 8, 0, gray,
                                            kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, n, NULL);
    CGImageRef im = CGImageCreate(n, 1, 8, 8, n, gray,
                                 kCGImageAlphaNone, dp, NULL, true,
                                 kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextSetGrayFillColor(ctx, 0, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, dstW, 1));
    CGContextDrawImage(ctx, CGRectMake(x0, 0, dstW, 1), im);
    const unsigned char *out = CGBitmapContextGetData(ctx);
    printf("%s %zu", tag, dstW);
    for (size_t i = 0; i < dstW; i++) printf(" %u", out[i]);
    printf("\n");
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

static void draw_gray_rect(const unsigned char *src, size_t sw, size_t sh,
                           size_t dstW, size_t dstH, const char *tag) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, dstW, dstH, 8, 0, gray,
                                            kCGImageAlphaNone);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, sw * sh, NULL);
    CGImageRef im = CGImageCreate(sw, sh, 8, 8, sw, gray,
                                 kCGImageAlphaNone, dp, NULL, true,
                                 kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextSetGrayFillColor(ctx, 0, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, dstW, dstH));
    CGContextDrawImage(ctx, CGRectMake(0, 0, dstW, dstH), im);
    const unsigned char *out = CGBitmapContextGetData(ctx);
    for (size_t y = 0; y < dstH; y++) {
        printf("%s %zu %zu", tag, y, dstW);
        for (size_t x = 0; x < dstW; x++) printf(" %u", out[y * dstW + x]);
        printf("\n");
    }
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGContextRelease(ctx);
    CGColorSpaceRelease(gray);
}

int main(void) {
    unsigned char imp[16];
    memset(imp, 0, sizeof imp);
    imp[8] = 255;
    for (int s = 2; s <= 48; s *= 2) {
        char tag[32];
        snprintf(tag, sizeof tag, "IMP%d", s);
        draw_gray_row(imp, 16, 16 * s, 0, tag);
    }
    draw_gray_row(imp, 16, 48, 0, "IMP3");
    draw_gray_row(imp, 16, 80, 0, "IMP5");
    draw_gray_row(imp, 16, 96, 0, "IMP6");
    draw_gray_row(imp, 16, 112, 0, "IMP7");
    draw_gray_row(imp, 16, 160, 0, "IMP10");
    draw_gray_row(imp, 16, 192, 0, "IMP12");
    draw_gray_row(imp, 16, 16, 0, "IMP1");
    /* phase: destination rect offset by half a pixel */
    draw_gray_row(imp, 16, 64, 0.5, "IMP4O");
    /* step at 8/9 boundary, 16 wide source */
    unsigned char step16[16];
    for (int i = 0; i < 16; i++) step16[i] = i < 8 ? 0 : 255;
    draw_gray_row(step16, 16, 64, 0, "STEP4");
    draw_gray_row(step16, 16, 128, 0, "STEP8");
    /* downscale impulse: 64 -> 8/16/24/32 */
    unsigned char wide[64];
    memset(wide, 0, sizeof wide);
    wide[32] = 255;
    draw_gray_row(wide, 64, 8, 0, "DOWNA8");
    draw_gray_row(wide, 64, 16, 0, "DOWNA16");
    draw_gray_row(wide, 64, 24, 0, "DOWNA24");
    draw_gray_row(wide, 64, 32, 0, "DOWNA32");
    /* 2D impulse 8x8 -> 32x32 */
    unsigned char sq[64];
    memset(sq, 0, sizeof sq);
    sq[4 * 8 + 4] = 255;
    draw_gray_rect(sq, 8, 8, 32, 32, "IMP2D");
    (void)last_src;
    (void)last_n;
    return 0;
}
