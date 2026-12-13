/* SPDX-License-Identifier: MPL-2.0 */
/* F17 offscreen CG probe 3: shadow blur scaling and high-quality image
   interpolation at several scales. Same source builds on the macOS host
   (SDK) and the ravynOS guest (sysroot); each render prints FNV plus a
   base64 PNG (PNG64) for host-side pixel comparison. */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#ifdef F17_HOST
#import <ImageIO/ImageIO.h>
#else
#import <Foundation/Foundation.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const char b64tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void print_b64(const unsigned char *data, size_t len, int nn)
{
    char line[96];
    size_t col = 0;
    for (size_t i = 0; i + 2 < len + 1; i += 3) {
        unsigned v = data[i] << 16;
        int rem = (len - i >= 3) ? 3 : (int)(len - i);
        if (rem > 1) v |= data[i + 1] << 8;
        if (rem > 2) v |= data[i + 2];
        char enc[4];
        enc[0] = b64tab[(v >> 18) & 63];
        enc[1] = b64tab[(v >> 12) & 63];
        enc[2] = rem > 1 ? b64tab[(v >> 6) & 63] : '=';
        enc[3] = rem > 2 ? b64tab[v & 63] : '=';
        for (int k = 0; k < 4; k++) {
            if (col == 0) snprintf(line, sizeof line, "PNG64 %02d ", nn);
            size_t L = strlen(line);
            line[L] = enc[k]; line[L + 1] = 0; col++;
            if (col == 80) { printf("%s\n", line); col = 0; line[0] = 0; }
        }
        if (rem < 3) break;
    }
    if (col) printf("%s\n", line);
    printf("PNG64 %02d END\n", nn);
    fflush(stdout);
}

static CGContextRef make_ctx(void)
{
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, 256, 256, 8, 0, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (ctx) CGContextSetShouldAntialias(ctx, false);
    return ctx;
}

static void finish(int nn, const char *name, CGContextRef ctx, const char *outdir)
{
    void *data = CGBitmapContextGetData(ctx);
    size_t bpr = CGBitmapContextGetBytesPerRow(ctx);
    size_t W = CGBitmapContextGetWidth(ctx), H = CGBitmapContextGetHeight(ctx);
    uint64_t h = 1469598103934665603ULL;
    if (data) for (size_t y = 0; y < H; y++)
        for (size_t i = 0; i < bpr; i++) { h ^= ((unsigned char *)data)[y * bpr + i]; h *= 1099511628211ULL; }
    printf("CGP %02d %s FNV=%016llx BPR=%lu\n", nn, name, (unsigned long long)h, (unsigned long)bpr);
    fflush(stdout);
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    if (!img) { printf("CGP %02d %s PNG=NOIMAGE\n", nn, name); return; }
#ifdef F17_HOST
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
#else
    CFMutableDataRef md = (CFMutableDataRef)[[NSMutableData alloc] init];
#endif
    CGImageDestinationRef dest = CGImageDestinationCreateWithData(md, (CFStringRef)@"public.png", 1, NULL);
    if (!dest) { printf("CGP %02d %s PNG=NODEST\n", nn, name); CGImageRelease(img); return; }
    CGImageDestinationAddImage(dest, img, NULL);
    int ok = CGImageDestinationFinalize(dest);
    size_t len = CFDataGetLength(md);
    printf("CGP %02d %s PNG=%d BYTES=%lu\n", nn, name, ok ? 1 : 0, (unsigned long)len);
    fflush(stdout);
    if (ok && len && outdir) {
        char path[512];
        snprintf(path, sizeof path, "%s/q%02d.png", outdir, nn);
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(CFDataGetBytePtr(md), 1, len, f); fclose(f); }
    }
    if (ok && len) print_b64(CFDataGetBytePtr(md), len, nn);
    CFRelease(dest); CFRelease(md); CGImageRelease(img);
}

static void white(CGContextRef ctx) {
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 256, 256));
}

int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : ".";
    printf("CGPROBE3-BEGIN\n"); fflush(stdout);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();

    /* shadow blur scaling: same rect/offset, four blur values */
    int blurs[4] = {2, 6, 12, 30};
    for (int k = 0; k < 4; k++) {
        CGContextRef ctx = make_ctx(); white(ctx);
        CGColorRef sc = CGColorCreate(rgb, (CGFloat[]){0, 0, 0, 0.8});
        CGContextSetShadowWithColor(ctx, CGSizeMake(10, 10), blurs[k], sc);
        CGColorRelease(sc);
        CGContextSetRGBFillColor(ctx, 0.1, 0.5, 0.9, 1);
        CGContextFillRect(ctx, CGRectMake(64, 64, 96, 96));
        char name[32];
        snprintf(name, sizeof name, "shadow%d", blurs[k]);
        finish(25 + k, name, ctx, outdir);
        CGContextRelease(ctx);
    }

    /* high interpolation, integer 24x upscale of an 8x8 checker */
    {
        CGContextRef ctx = make_ctx(); white(ctx);
        unsigned char raw[8*8*4];
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            unsigned char *p = raw + (y*8+x)*4;
            int c = (x+y) % 2;
            p[0] = c ? 255 : 0; p[1] = c ? 0 : 255; p[2] = c ? 128 : 64; p[3] = 255;
        }
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
        CGImageRef im = CGImageCreate(8,8,8,32,32,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big,dp,NULL,0,kCGRenderingIntentDefault);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
        if (im) CGContextDrawImage(ctx, CGRectMake(32,32,192,192), im);
        finish(29, "interp24x", ctx, outdir);
        if (im) CGImageRelease(im);
        if (dp) CGDataProviderRelease(dp);
        CGContextRelease(ctx);
    }

    /* high interpolation, non-integer 3.7x upscale */
    {
        CGContextRef ctx = make_ctx(); white(ctx);
        unsigned char raw[16*16*4];
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
            unsigned char *p = raw + (y*16+x)*4;
            p[0] = (x*16) & 255; p[1] = (y*16) & 255; p[2] = ((x+y)*8) & 255; p[3] = 255;
        }
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
        CGImageRef im = CGImageCreate(16,16,8,32,64,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big,dp,NULL,0,kCGRenderingIntentDefault);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
        if (im) CGContextDrawImage(ctx, CGRectMake(16.5,20.25,59.2,59.2), im);
        finish(30, "interp37x", ctx, outdir);
        if (im) CGImageRelease(im);
        if (dp) CGDataProviderRelease(dp);
        CGContextRelease(ctx);
    }

    CGColorSpaceRelease(rgb);
    printf("CGPROBE3-END\n"); fflush(stdout);
    return 0;
}
