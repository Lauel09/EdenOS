/* SPDX-License-Identifier: MPL-2.0 */
/* F17 offscreen CG probe 2: caps/joins, even-odd, blend modes, shadow blur,
   clip intersection, image interpolation, gradient extend, CT text last so a
   text-path crash cannot hide the earlier renders. Same source host + guest;
   prints FNV-1a over the bitmap plus a chunked base64 PNG (reconstructed and
   compared by F17-compare.py). Public SDK API only. */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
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

static void white(CGContextRef ctx) { CGContextSetRGBFillColor(ctx, 1,1,1,1); CGContextFillRect(ctx, CGRectMake(0,0,256,256)); }

int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : ".";
    printf("CGPROBE2-BEGIN\n"); fflush(stdout);
    CGContextRef ctx;
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();

    /* 15 even-odd fill: two overlapping squares, hole in the middle */
    ctx = make_ctx(); white(ctx);
    CGContextAddRect(ctx, CGRectMake(32,32,160,160));
    CGContextAddRect(ctx, CGRectMake(96,96,160,160));
    CGContextSetRGBFillColor(ctx, 0.2,0.4,0.9,1);
    CGContextEOFillPath(ctx);
    finish(15, "evenodd", ctx, outdir); CGContextRelease(ctx);

    /* 16 caps and joins */
    ctx = make_ctx(); white(ctx);
    CGContextSetRGBStrokeColor(ctx, 0,0,0,1); CGContextSetLineWidth(ctx, 14);
    CGContextSetLineCap(ctx, kCGLineCapRound); CGContextSetLineJoin(ctx, kCGLineJoinRound);
    CGContextMoveToPoint(ctx, 40, 200); CGContextAddLineToPoint(ctx, 128, 60);
    CGContextAddLineToPoint(ctx, 216, 200); CGContextStrokePath(ctx);
    CGContextSetLineCap(ctx, kCGLineCapSquare); CGContextSetLineJoin(ctx, kCGLineJoinMiter);
    CGContextSetRGBStrokeColor(ctx, 0.8,0,0,1);
    CGContextMoveToPoint(ctx, 40, 120); CGContextAddLineToPoint(ctx, 128, 20);
    CGContextAddLineToPoint(ctx, 216, 120); CGContextStrokePath(ctx);
    finish(16, "capsjoins", ctx, outdir); CGContextRelease(ctx);

    /* 17 multiply blend */
    ctx = make_ctx(); white(ctx);
    CGContextSetRGBFillColor(ctx, 0.3,0.7,0.2,1); CGContextFillRect(ctx, CGRectMake(24,24,160,160));
    CGContextSetBlendMode(ctx, kCGBlendModeMultiply);
    CGContextSetRGBFillColor(ctx, 0.9,0.2,0.5,1); CGContextFillRect(ctx, CGRectMake(72,72,160,160));
    finish(17, "multiply", ctx, outdir); CGContextRelease(ctx);

    /* 18 screen blend */
    ctx = make_ctx(); white(ctx);
    CGContextSetRGBFillColor(ctx, 0.3,0.7,0.2,1); CGContextFillRect(ctx, CGRectMake(24,24,160,160));
    CGContextSetBlendMode(ctx, kCGBlendModeScreen);
    CGContextSetRGBFillColor(ctx, 0.9,0.2,0.5,1); CGContextFillRect(ctx, CGRectMake(72,72,160,160));
    finish(18, "screen", ctx, outdir); CGContextRelease(ctx);

    /* 19 shadow blur */
    ctx = make_ctx(); white(ctx);
    {
        CGColorRef shadowColor = CGColorCreate(rgb, (CGFloat[]){0,0,0,0.8});
        CGContextSetShadowWithColor(ctx, CGSizeMake(10,10), 12, shadowColor);
        CGColorRelease(shadowColor);
    }
    CGContextSetRGBFillColor(ctx, 0.1,0.5,0.9,1);
    CGContextFillRect(ctx, CGRectMake(64,64,96,96));
    finish(19, "shadow", ctx, outdir); CGContextRelease(ctx);

    /* 20 clip intersection */
    ctx = make_ctx(); white(ctx);
    CGContextClipToRect(ctx, CGRectMake(16,16,180,180));
    CGContextClipToRect(ctx, CGRectMake(76,76,180,180));
    CGContextSetRGBFillColor(ctx, 0,0.6,0.3,1);
    CGContextFillRect(ctx, CGRectMake(0,0,256,256));
    finish(20, "clipx", ctx, outdir); CGContextRelease(ctx);

    /* 21 image interpolation high */
    ctx = make_ctx(); white(ctx);
    {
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
        printf("CGP 21 interp-image=%d\n", im ? 1 : 0);
        if (im) CGImageRelease(im);
        if (dp) CGDataProviderRelease(dp);
    }
    finish(21, "interphigh", ctx, outdir); CGContextRelease(ctx);

    /* 22 gradient extend before/after */
    ctx = make_ctx(); white(ctx);
    {
        CGFloat comps[8] = {1,0,0,1, 0,0,1,1};
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, NULL, 2);
        if (g) CGContextDrawLinearGradient(ctx, g, CGPointMake(96,128), CGPointMake(160,128),
            kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
        printf("CGP 22 extend-gradient=%d\n", g ? 1 : 0);
        if (g) CGGradientRelease(g);
    }
    finish(22, "extend", ctx, outdir); CGContextRelease(ctx);

    /* 23 CTLine metrics + draw (last: text path may crash) */
    ctx = make_ctx(); white(ctx);
    CGContextSetShouldAntialias(ctx, true);
    {
        CTFontRef font = CTFontCreateWithName((CFStringRef)@"Helvetica", 40, NULL);
        CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (font) CFDictionarySetValue(attrs, kCTFontAttributeName, font);
        CFStringRef str = (CFStringRef)@"Wg2";
#ifdef F17_HOST
        CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
#else
        CFAttributedStringRef as = (CFAttributedStringRef)[[NSAttributedString alloc] initWithString:(NSString *)str attributes:(NSDictionary *)attrs];
#endif
        CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
        CGFloat adv = 0, asc = 0, desc = 0, lead = 0;
        if (line) adv = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
        printf("CTL2 font=%d line=%d adv=%.2f asc=%.2f desc=%.2f\n", font?1:0, line?1:0, adv, asc, desc);
        if (line) { CGContextTranslateCTM(ctx, 20, 100); CTLineDraw(line, ctx); }
        if (line) CFRelease(line); if (as) CFRelease(as); if (attrs) CFRelease(attrs); if (font) CFRelease(font);
    }
    finish(23, "ctline2", ctx, outdir); CGContextRelease(ctx);

    /* 24 deprecated CG text path (the F5-reported fatal) */
    ctx = make_ctx(); white(ctx);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSelectFont(ctx, "Helvetica", 40, kCGEncodingMacRoman);
    CGContextSetRGBFillColor(ctx, 0,0,0,1);
    CGContextShowTextAtPoint(ctx, 20, 100, "Wg", 2);
    finish(24, "cgtext2", ctx, outdir); CGContextRelease(ctx);

    CGColorSpaceRelease(rgb);
    printf("CGPROBE2-END\n"); fflush(stdout);
    return 0;
}
