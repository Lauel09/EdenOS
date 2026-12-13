/* F9 text probe: offscreen CoreGraphics/CoreText text into a bitmap context.
   Stock SDK only, so the same source runs on the macOS host and ravynOS.
   Prints per-check metrics (font creation, advances, text position, CT line
   bounds), ink statistics and the rendered bitmap as PNG64 for SSIM.
   Compare rules live in compare-text.py; thresholds are stated there. */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/NSString.h>
#ifdef TXT_HOST
#import <ImageIO/ImageIO.h>
#else
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define W 256
#define H 128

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
    CGContextRef ctx = CGBitmapContextCreate(NULL, W, H, 8, 0, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (ctx) {
        CGContextSetShouldAntialias(ctx, true);
        CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
        CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
    }
    return ctx;
}

static void ink_stats(int nn, CGContextRef ctx, const char *tag)
{
    unsigned char *data = (unsigned char *)CGBitmapContextGetData(ctx);
    size_t bpr = CGBitmapContextGetBytesPerRow(ctx);
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    uint64_t h = 1469598103934665603ULL;
    double ink = 0;

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned char *p = data + y * bpr + x * 4;
            h ^= p[0]; h *= 1099511628211ULL;
            h ^= p[1]; h *= 1099511628211ULL;
            h ^= p[2]; h *= 1099511628211ULL;
            int dark = 255 - (p[0] + p[1] + p[2]) / 3;
            if (dark > 16) {
                if (x < x0) x0 = x; if (x > x1) x1 = x;
                if (y < y0) y0 = y; if (y > y1) y1 = y;
            }
            ink += dark / 255.0;
        }
    if (x1 < 0) { x0 = y0 = x1 = y1 = -1; }
    printf("TXT %s ink x0=%d y0=%d x1=%d y1=%d cov=%.5f fnv=%016llx\n",
        tag, x0, y0, x1, y1, ink / (W * H), (unsigned long long)h);
    fflush(stdout);

    CGImageRef img = CGBitmapContextCreateImage(ctx);
    if (!img) { printf("TXT %s png=0\n", tag); return; }
#ifdef TXT_HOST
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
#else
    CFMutableDataRef md = (CFMutableDataRef)[NSMutableData data];
#endif
    CGImageDestinationRef dest = CGImageDestinationCreateWithData(md, (CFStringRef)@"public.png", 1, NULL);
    int ok = 0;
    if (dest) {
        CGImageDestinationAddImage(dest, img, NULL);
        ok = CGImageDestinationFinalize(dest);
    }
    printf("TXT %s png=%d bytes=%lu\n", tag, ok, (unsigned long)(ok ? CFDataGetLength(md) : 0));
    if (ok) print_b64(CFDataGetBytePtr(md), CFDataGetLength(md), nn);
    if (dest) CFRelease(dest);
    if (md) CFRelease(md);
    CGImageRelease(img);
}

int main(void)
{
    printf("TXT-BEGIN\n");

    CGFontRef font = CGFontCreateWithFontName((CFStringRef)@"Helvetica");
    int upem = font ? CGFontGetUnitsPerEm(font) : 0;
    printf("TXT ctx=1 cgfont=%d upem=%d\n", font ? 1 : 0, upem);

    if (font) {
        CGGlyph ga = CGFontGetGlyphWithGlyphName(font, (CFStringRef)@"A");
        CGGlyph gg = CGFontGetGlyphWithGlyphName(font, (CFStringRef)@"g");
        int advA = 0, advg = 0;
        CGFontGetGlyphAdvances(font, &ga, 1, &advA);
        CGFontGetGlyphAdvances(font, &gg, 1, &advg);
        printf("TXT adv A=%d g=%d\n",
            (int)lround(advA * 1000.0 / upem), (int)lround(advg * 1000.0 / upem));
        CGFontRelease(font);
    }

    CGContextRef ctx = make_ctx();
    CGContextSelectFont(ctx, "Helvetica", 48, kCGEncodingMacRoman);
    CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
    CGContextShowTextAtPoint(ctx, 20, 100, "Ag", 2);
    CGPoint pos = CGContextGetTextPosition(ctx);
    printf("TXT showtext pos=%.2f,%.2f\n", pos.x, pos.y);
    ink_stats(1, ctx, "cgtext");

    CGContextRef ctx2 = make_ctx();
    CTFontRef ctfont = CTFontCreateWithName((CFStringRef)@"Helvetica", 48, NULL);
    printf("TXT ctfont=%d\n", ctfont ? 1 : 0);
    if (ctfont) {
        unichar chars[2] = {'A', 'g'};
        CGGlyph gl[2] = {0, 0};
        CGSize ad[2] = {{0, 0}, {0, 0}};
        CTFontGetGlyphsForCharacters(ctfont, chars, gl, 2);
        CTFontGetAdvancesForGlyphs(ctfont, 0, gl, ad, 2);
        printf("TXT ctglyphs g0=%u g1=%u adv0=%.3f adv1=%.3f\n",
            (unsigned)gl[0], (unsigned)gl[1], ad[0].width, ad[1].width);
    }
    CTLineRef line = NULL;
    if (ctfont) {
        CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(attrs, kCTFontAttributeName, ctfont);
        CGColorRef black = CGColorCreate(CGColorSpaceCreateDeviceRGB(), (CGFloat[]){0,0,0,1});
        if (black) CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, black);
#ifdef TXT_HOST
        CFAttributedStringRef as = CFAttributedStringCreate(NULL, (CFStringRef)@"Ag", attrs);
#else
        CFAttributedStringRef as = (CFAttributedStringRef)[[NSAttributedString alloc]
            initWithString:@"Ag" attributes:(NSDictionary *)attrs];
#endif
        line = as ? CTLineCreateWithAttributedString(as) : NULL;
        printf("TXT ctline=%d fontattr=%d colorattr=%d\n", line ? 1 : 0,
            as && [((NSAttributedString *)as) attribute:(NSString *)kCTFontAttributeName atIndex:0 effectiveRange:NULL] ? 1 : 0,
            as && [((NSAttributedString *)as) attribute:(NSString *)kCTForegroundColorAttributeName atIndex:0 effectiveRange:NULL] ? 1 : 0);
        if (line) {
            CGFloat asc = 0, desc = 0, lead = 0;
            double width = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
            printf("TXT bounds width=%.2f w1000=%d asc=%.2f desc=%.2f lead=%.2f\n",
                width, (int)lround(width * 1000.0 / 48.0), asc, desc, lead);
            CGContextSetRGBFillColor(ctx2, 0, 0, 0, 1);
            CGContextTranslateCTM(ctx2, 20, 100);
            CTLineDraw(line, ctx2);
        }
        if (line) CFRelease(line);
        if (as) CFRelease(as);
        if (black) CGColorRelease(black);
        if (attrs) CFRelease(attrs);
    }
    ink_stats(2, ctx2, "ctline");
    if (ctfont) CFRelease(ctfont);

    printf("TXT-END\n");
    fflush(stdout);
    return 0;
}
