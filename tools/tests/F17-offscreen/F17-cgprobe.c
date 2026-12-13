/* SPDX-License-Identifier: MPL-2.0 */
/* F17 offscreen CG probe: offscreen CGBitmapContext renders, PNG out.
   Same source builds on macOS host (SDK) and ravynOS guest (sysroot).
   Each probe prints FNV-1a over bitmap bytes + 4 sample pixels, writes
   <out>/pNN.png and a base64 line `PNG64 NN <chars>` (chunked) so a
   serial-only guest run can be reconstructed host-side for SSIM.
   Build host: clang -x objective-c -DF17_HOST cgprobe.c -framework CoreGraphics
     -framework CoreText -framework ImageIO -framework Foundation
   Build guest: ravyn clang --sysroot=<ravyn sdk> -F<sysroot>/.../Frameworks
     cgprobe.c -framework CoreGraphics -framework CoreText
     -framework ImageIO -framework Foundation -lobjc
   Only public SDK API is used (CG/CT/ImageIO headers). */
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

static CGContextRef make_ctx(void **data_out, size_t *bpr_out)
{
    size_t W = 256, H = 256;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGBitmapInfo info = kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big;
    CGContextRef ctx = CGBitmapContextCreate(NULL, W, H, 8, 0, cs, info);
    CGColorSpaceRelease(cs);
    if (ctx) CGContextSetShouldAntialias(ctx, false);
    *data_out = ctx ? CGBitmapContextGetData(ctx) : NULL;
    *bpr_out = ctx ? CGBitmapContextGetBytesPerRow(ctx) : 0;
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
    unsigned char s[4][4];
    if (data) {
        size_t pts[4][2] = {{0,0},{128,128},{255,255},{64,192}};
        for (int k = 0; k < 4; k++)
            memcpy(s[k], (unsigned char *)data + pts[k][1] * bpr + pts[k][0] * 4, 4);
    } else memset(s, 0, sizeof s);
    printf("CGP %02d %s FNV=%016llx BPR=%lu S0=%02x%02x%02x%02x S1=%02x%02x%02x%02x S2=%02x%02x%02x%02x S3=%02x%02x%02x%02x\n",
        nn, name, (unsigned long long)h, (unsigned long)bpr,
        s[0][0],s[0][1],s[0][2],s[0][3], s[1][0],s[1][1],s[1][2],s[1][3],
        s[2][0],s[2][1],s[2][2],s[2][3], s[3][0],s[3][1],s[3][2],s[3][3]);
    fflush(stdout);
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    if (!img) { printf("CGP %02d %s PNG=NOIMAGE\n", nn, name); return; }
#ifdef F17_HOST
    CFMutableDataRef data2 = CFDataCreateMutable(NULL, 0);
#else
    CFMutableDataRef data2 = (CFMutableDataRef)[[NSMutableData alloc] init];
#endif
    CGImageDestinationRef dest = CGImageDestinationCreateWithData(data2, (CFStringRef)@"public.png", 1, NULL);
    if (!dest) { printf("CGP %02d %s PNG=NODEST\n", nn, name); CGImageRelease(img); return; }
    CGImageDestinationAddImage(dest, img, NULL);
    int ok = CGImageDestinationFinalize(dest);
    size_t len = CFDataGetLength(data2);
    printf("CGP %02d %s PNG=%d BYTES=%lu\n", nn, name, ok ? 1 : 0, (unsigned long)len);
    fflush(stdout);
    if (ok && len && outdir) {
        char path[512];
        snprintf(path, sizeof path, "%s/p%02d.png", outdir, nn);
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(CFDataGetBytePtr(data2), 1, len, f); fclose(f); }
    }
    if (ok && len) print_b64(CFDataGetBytePtr(data2), len, nn);
    CFRelease(dest); CFRelease(data2); CGImageRelease(img);
}

static void white(CGContextRef ctx) { CGContextSetRGBFillColor(ctx, 1,1,1,1); CGContextFillRect(ctx, CGRectMake(0,0,256,256)); }

int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : ".";
    printf("CGPROBE-BEGIN\n"); fflush(stdout);
    void *data; size_t bpr; CGContextRef ctx;
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();

    /* 01 solid fill */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetRGBFillColor(ctx, 1,0,0,1); CGContextFillRect(ctx, CGRectMake(32,32,128,96));
    finish(1, "fillrect", ctx, outdir); CGContextRelease(ctx);

    /* 02 stroke rect + line */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetRGBStrokeColor(ctx, 0,0,1,1); CGContextSetLineWidth(ctx, 5);
    CGContextStrokeRect(ctx, CGRectMake(48,48,160,120));
    CGContextSetRGBStrokeColor(ctx, 0,0.6,0,1); CGContextSetLineWidth(ctx, 3);
    CGContextMoveToPoint(ctx, 20, 220); CGContextAddLineToPoint(ctx, 236, 36); CGContextStrokePath(ctx);
    finish(2, "stroke", ctx, outdir); CGContextRelease(ctx);

    /* 03 ellipse fill+stroke */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetRGBFillColor(ctx, 0,0.8,0,1); CGContextFillEllipseInRect(ctx, CGRectMake(40,60,176,136));
    CGContextSetRGBStrokeColor(ctx, 0,0,0,1); CGContextSetLineWidth(ctx, 4);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(40,60,176,136));
    finish(3, "ellipse", ctx, outdir); CGContextRelease(ctx);

    /* 04 triangle path fill */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextMoveToPoint(ctx, 128, 220); CGContextAddLineToPoint(ctx, 36, 36); CGContextAddLineToPoint(ctx, 220, 36);
    CGContextClosePath(ctx); CGContextSetRGBFillColor(ctx, 1,0.5,0,1); CGContextFillPath(ctx);
    finish(4, "triangle", ctx, outdir); CGContextRelease(ctx);

    /* 05 bezier curve fill */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextMoveToPoint(ctx, 20, 60);
    CGContextAddCurveToPoint(ctx, 80, 240, 176, -40, 236, 196);
    CGContextAddLineToPoint(ctx, 236, 60); CGContextClosePath(ctx);
    CGContextSetRGBFillColor(ctx, 0.5,0,1,1); CGContextFillPath(ctx);
    finish(5, "bezier", ctx, outdir); CGContextRelease(ctx);

    /* 06 linear gradient (needs CGContextDrawLinearGradient) */
    ctx = make_ctx(&data, &bpr); white(ctx);
    {
        CGFloat comps[8] = {1,0,0,1, 0,0,1,1};
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, NULL, 2);
        CGContextClipToRect(ctx, CGRectMake(16,16,224,224));
        if (g) CGContextDrawLinearGradient(ctx, g, CGPointMake(16,128), CGPointMake(240,128), 0);
        printf("CGP 06 linear-gradient-created=%d\n", g ? 1 : 0);
        if (g) CGGradientRelease(g);
    }
    finish(6, "lingrad", ctx, outdir); CGContextRelease(ctx);

    /* 07 radial gradient 3 stops */
    ctx = make_ctx(&data, &bpr); white(ctx);
    {
        CGFloat comps[12] = {1,1,0,1, 0,0.8,0,1, 0,0,0,1};
        CGFloat locs[3] = {0, 0.5, 1};
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, locs, 3);
        if (g) CGContextDrawRadialGradient(ctx, g, CGPointMake(128,128), 0, CGPointMake(128,128), 110, kCGGradientDrawsAfterEndLocation);
        printf("CGP 07 radial-gradient-created=%d\n", g ? 1 : 0);
        if (g) CGGradientRelease(g);
    }
    finish(7, "radgrad", ctx, outdir); CGContextRelease(ctx);

    /* 08 clip to path then fill */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextAddEllipseInRect(ctx, CGRectMake(48,48,160,160)); CGContextClip(ctx);
    CGContextSetRGBFillColor(ctx, 0,0.8,0.8,1); CGContextFillRect(ctx, CGRectMake(0,0,256,256));
    finish(8, "clipfill", ctx, outdir); CGContextRelease(ctx);

    /* 09 alpha blend overlap */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetRGBFillColor(ctx, 1,0,0,1); CGContextFillRect(ctx, CGRectMake(32,32,160,160));
    CGContextSetRGBFillColor(ctx, 0,0,1,0.5); CGContextFillRect(ctx, CGRectMake(96,96,128,128));
    finish(9, "alphablend", ctx, outdir); CGContextRelease(ctx);

    /* 10 draw CGImage (checker) scaled, interpolation none */
    ctx = make_ctx(&data, &bpr); white(ctx);
    {
        unsigned char raw[64*64*4];
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
            int c = ((x/8)+(y/8)) % 2;
            unsigned char *p = raw + (y*64+x)*4;
            p[0] = c ? 255 : 0; p[1] = c ? 0 : 255; p[2] = 128; p[3] = 255;
        }
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
        CGImageRef im = CGImageCreate(64,64,8,32,256,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big,dp,NULL,0,kCGRenderingIntentDefault);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
        if (im) CGContextDrawImage(ctx, CGRectMake(32,64,128,128), im);
        printf("CGP 10 checker-image=%d\n", im ? 1 : 0);
        if (im) CGImageRelease(im);
        if (dp) CGDataProviderRelease(dp);
    }
    finish(10, "drawimage", ctx, outdir); CGContextRelease(ctx);

    /* 11 ImageIO decode: encode 32x32 raw -> PNG data -> CGImageSource -> draw */
    ctx = make_ctx(&data, &bpr); white(ctx);
    {
#ifdef F17_HOST
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
#else
        CFMutableDataRef md = (CFMutableDataRef)[[NSMutableData alloc] init];
#endif
        unsigned char raw[32*32*4];
        for (int i = 0; i < 32*32; i++) { raw[i*4]= (unsigned char)(i%256); raw[i*4+1]=(unsigned char)((i*3)%256); raw[i*4+2]=(unsigned char)(255-(i%256)); raw[i*4+3]=255; }
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
        CGImageRef src = CGImageCreate(32,32,8,32,128,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big,dp,NULL,0,kCGRenderingIntentDefault);
        CGImageDestinationRef dest = src ? CGImageDestinationCreateWithData(md, (CFStringRef)@"public.png", 1, NULL) : NULL;
        int enc = 0; if (dest) { CGImageDestinationAddImage(dest, src, NULL); enc = CGImageDestinationFinalize(dest); }
        CGImageSourceRef isrc = enc ? CGImageSourceCreateWithData(md, NULL) : NULL;
        CGImageRef dec = isrc ? CGImageSourceCreateImageAtIndex(isrc, 0, NULL) : NULL;
        printf("CGP 11 imageio enc=%d count=%lu dec=%d W=%lu H=%lu BPC=%lu ALPHA=%d\n", enc,
            isrc ? (unsigned long)CGImageSourceGetCount(isrc) : 0UL, dec ? 1 : 0,
            dec ? (unsigned long)CGImageGetWidth(dec) : 0UL, dec ? (unsigned long)CGImageGetHeight(dec) : 0UL,
            dec ? (unsigned long)CGImageGetBitsPerComponent(dec) : 0UL, dec ? (int)CGImageGetAlphaInfo(dec) : -1);
        if (dec) { CGContextSetInterpolationQuality(ctx, kCGInterpolationNone); CGContextDrawImage(ctx, CGRectMake(64,64,128,128), dec); }
        if (dec) CGImageRelease(dec); if (isrc) CFRelease(isrc); if (dest) CFRelease(dest);
        if (src) CGImageRelease(src); if (dp) CGDataProviderRelease(dp); CFRelease(md);
    }
    finish(11, "imageio", ctx, outdir); CGContextRelease(ctx);

    /* 14 dashed stroke */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetRGBStrokeColor(ctx, 0,0,0,1); CGContextSetLineWidth(ctx, 6);
    { CGFloat dash[2] = {12, 8}; CGContextSetLineDash(ctx, 0, dash, 2); }
    CGContextMoveToPoint(ctx, 24, 128); CGContextAddLineToPoint(ctx, 232, 128); CGContextStrokePath(ctx);
    finish(14, "dash", ctx, outdir); CGContextRelease(ctx);

    /* 12 CG text (AA on) */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSelectFont(ctx, "Helvetica", 48, kCGEncodingMacRoman);
    CGContextSetRGBFillColor(ctx, 0,0,0,1);
    CGContextShowTextAtPoint(ctx, 20, 100, "Ag", 2);
    finish(12, "cgtext", ctx, outdir); CGContextRelease(ctx);

    /* 13 CTLine text */
    ctx = make_ctx(&data, &bpr); white(ctx);
    CGContextSetShouldAntialias(ctx, true);
    {
        CTFontRef font = CTFontCreateWithName((CFStringRef)@"Helvetica", 48, NULL);
        CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CGColorRef black = CGColorCreate(rgb, (CGFloat[]){0,0,0,1});
        if (font) CFDictionarySetValue(attrs, kCTFontAttributeName, font);
        if (black) CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, black);
        CFStringRef str = (CFStringRef)@"Ag";
#ifdef F17_HOST
        CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
#else
        /* ravyn Foundation lacks CFAttributedStringCreate; NSAttributedString
           is the toll-free-bridged type CTLineCreateWithAttributedString
           consumes on this platform too. */
        CFAttributedStringRef as = (CFAttributedStringRef)[[NSAttributedString alloc] initWithString:(NSString *)str attributes:(NSDictionary *)attrs];
#endif
        CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
        CGFloat adv = 0, asc = 0, desc = 0, lead = 0;
        if (line) adv = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
        printf("CTL font=%d line=%d adv=%.2f asc=%.2f desc=%.2f fullname=%d glyphs=%lu\n",
            font?1:0, line?1:0, adv, asc, desc, font && CTFontCopyFullName(font) ? 1 : 0,
            font ? (unsigned long)CTFontGetGlyphCount(font) : 0UL);
        if (line) { CGContextSaveGState(ctx); CGContextTranslateCTM(ctx, 20, 100); CTLineDraw(line, ctx); CGContextRestoreGState(ctx); }
        if (line) CFRelease(line); if (as) CFRelease(as); if (black) CGColorRelease(black);
        if (attrs) CFRelease(attrs); if (font) CFRelease(font);
    }
    finish(13, "ctline", ctx, outdir); CGContextRelease(ctx);

    CGColorSpaceRelease(rgb);
    printf("CGPROBE-END\n"); fflush(stdout);
    return 0;
}
