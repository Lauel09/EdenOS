/* SPDX-License-Identifier: MPL-2.0 */
/* F81 CoreGraphics/Onyx2D offscreen breadth 5 differential probe: URL
   providers/consumers/image sources, image interpolation, blend modes,
   shadows, text state and position, mask clipping, stroked and dashed paths,
   radial gradients and transparency layers.  Every line must match the macOS
   host golden exactly; lines starting with "var " are measured but not gated,
   and F81-gate reports a bitmask of which var lines match the host. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFString.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

#if __has_include(<CoreGraphics/CGImageDestination.h>)
#include <CoreGraphics/CGImageDestination.h>
#include <CoreGraphics/CGImageSource.h>
#else
#include <ImageIO/CGImageDestination.h>
#include <ImageIO/CGImageSource.h>
#endif

#define W 17
#define H 13

static uint32_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static CGColorSpaceRef devRGB(void) { return CGColorSpaceCreateDeviceRGB(); }

static CGContextRef mkctx(size_t w, size_t h, CGColorSpaceRef cs, CGBitmapInfo bi) {
    return CGBitmapContextCreate(NULL, w, h, 8, 0, cs, bi);
}

/* Fresh transparent RGBA8 premultipliedLast 32Big canvas. */
static CGContextRef canvas(void) {
    CGContextRef c = mkctx(W, H, devRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, W, H));
    return c;
}

static CGContextRef canvas_sized(size_t w, size_t h) {
    CGContextRef c = mkctx(w, h, devRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, w, h));
    return c;
}

static const char *statsPrefix = "";
static const char *statsReason = "";
static void variantBegin(const char *why) { statsPrefix = "var "; statsReason = why; }
static void variantEnd(void) { statsPrefix = ""; statsReason = ""; }

static void stats_rgba(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, op = 0, pa = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    uint32_t asum = 0;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            uint8_t a = d[y * bpr + x * 4 + 3];
            if (!a) continue;
            nz++;
            asum += a;
            if (a == 255) op++; else pa++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s digest=%08x nz=%d opaque=%d partial=%d asum=%u bbox=%d,%d,%d,%d%s%s\n",
           statsPrefix, name, fnv(d, bpr * h), nz, op, pa, asum, minx, miny, maxx, maxy,
           statsReason[0] ? " reason=" : "", statsReason);
}

static long h100(double v) {
    if (isnan(v) || isinf(v)) return 999999;
    long r = lround(v * 100.0);
    return r == 0 ? 0 : r;
}

static void ppoint(const char *label, CGPoint p) {
    printf("%s x=%ld y=%ld\n", label, h100(p.x), h100(p.y));
}

static void prect(const char *label, CGRect r) {
    if (CGRectIsNull(r)) { printf("%s null\n", label); return; }
    if (CGRectIsInfinite(r)) { printf("%s infinite\n", label); return; }
    printf("%s x=%ld y=%ld w=%ld h=%ld\n", label,
           h100(r.origin.x), h100(r.origin.y), h100(r.size.width), h100(r.size.height));
}

static void pctm(const char *label, CGAffineTransform t) {
    printf("%s a=%ld b=%ld c=%ld d=%ld tx=%ld ty=%ld\n", label,
           h100(t.a), h100(t.b), h100(t.c), h100(t.d), h100(t.tx), h100(t.ty));
}

static CGImageRef image_from_bytes(size_t w, size_t h, size_t bpc, size_t bpp, size_t bpr,
                                   CGColorSpaceRef cs, CGBitmapInfo bi, const uint8_t *bytes,
                                   const CGFloat *decode) {
    CFDataRef d = CFDataCreate(NULL, bytes, bpr * h);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(d);
    CGImageRef img = CGImageCreate(w, h, bpc, bpp, bpr, cs, bi, dp, decode, false,
                                  kCGRenderingIntentDefault);
    CFRelease(d);
    CGDataProviderRelease(dp);
    return img;
}

/* ------------------------------------------------------------ file helpers */

static void file_write(const char *path, const void *bytes, size_t length) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    if (length) fwrite(bytes, 1, length, f);
    fclose(f);
}

static long file_length(const char *path) {
    FILE *f = fopen(path, "rb");
    long n = -1;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); }
    return n;
}

static void file_magic(const char *path, unsigned char out[4]) {
    FILE *f = fopen(path, "rb");
    memset(out, 0, 4);
    if (f) { fread(out, 1, 4, f); fclose(f); }
}

static CFURLRef file_url(const char *path) {
    CFStringRef s = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    CFURLRef u = s ? CFURLCreateWithFileSystemPath(NULL, s, kCFURLPOSIXPathStyle, false) : NULL;
    if (s) CFRelease(s);
    return u;
}

/* ------------------------------------------------------------ section 1 */

static void url_cases(void) {
    CGContextRef src = canvas_sized(3, 2);
    CGImageRef srcImg = NULL;

    if (src) {
        CGContextSetRGBFillColor(src, 1, 0, 0, 1);
        CGContextFillRect(src, CGRectMake(0, 0, 2, 2));
        CGContextSetRGBFillColor(src, 0, 0.5, 1, 1);
        CGContextFillRect(src, CGRectMake(2, 0, 1, 2));
        srcImg = CGBitmapContextCreateImage(src);
        CGContextRelease(src);
    }

    CFMutableDataRef png = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef enc = png ? CGImageDestinationCreateWithData(png, CFSTR("public.png"), 1, NULL) : NULL;
    if (enc && srcImg) { CGImageDestinationAddImage(enc, srcImg, NULL); CGImageDestinationFinalize(enc); }
    if (enc) CFRelease(enc);
    printf("var url png-len=%ld reason=png-encoder-len-differs\n", png ? (long)CFDataGetLength(png) : -1L);
    if (png && CFDataGetLength(png))
        file_write("/tmp/f81-url.png", CFDataGetBytePtr(png), CFDataGetLength(png));

    CFURLRef u = file_url("/tmp/f81-url.png");
    printf("url cfurl=%d\n", u != NULL);

    CGDataProviderRef dp = u ? CGDataProviderCreateWithURL(u) : NULL;
    printf("url provider=%d\n", dp != NULL);
    if (dp) {
        CFDataRef copy = CGDataProviderCopyData(dp);
        printf("var url provider-copy-len=%ld reason=png-encoder-len-differs\n", copy ? (long)CFDataGetLength(copy) : -1L);
        printf("url provider-copy-same=%d\n",
               copy && png && CFDataGetLength(copy) == CFDataGetLength(png) &&
               memcmp(CFDataGetBytePtr(copy), CFDataGetBytePtr(png), CFDataGetLength(png)) == 0);
        if (copy) CFRelease(copy);
        CGDataProviderRelease(dp);
    }

    CGImageSourceRef isrc = u ? CGImageSourceCreateWithURL(u, NULL) : NULL;
    printf("url source=%d count=%zu\n", isrc != NULL, isrc ? CGImageSourceGetCount(isrc) : 0);
    if (isrc) {
        CGImageRef img = CGImageSourceCreateImageAtIndex(isrc, 0, NULL);
        printf("url source-image=%d w=%zu h=%zu\n", img != NULL,
               img ? CGImageGetWidth(img) : 0, img ? CGImageGetHeight(img) : 0);
        if (img) {
            CGContextRef c = canvas_sized(3, 2);
            if (c) {
                CGContextDrawImage(c, CGRectMake(0, 0, 3, 2), img);
                stats_rgba("url source draw", c);
                CGContextRelease(c);
            }
            CGImageRelease(img);
        }
        CFRelease(isrc);
    }

    CFURLRef out = file_url("/tmp/f81-url-out.png");
    CGDataConsumerRef cons = out ? CGDataConsumerCreateWithURL(out) : NULL;
    printf("url consumer=%d\n", cons != NULL);
    if (cons && srcImg) {
        CGImageDestinationRef dst = CGImageDestinationCreateWithDataConsumer(cons, CFSTR("public.png"), 1, NULL);
        printf("url dest=%d\n", dst != NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, srcImg, NULL);
            printf("url final=%d\n", CGImageDestinationFinalize(dst));
            CFRelease(dst);
        }
        CGDataConsumerRelease(cons);
        cons = NULL;
        printf("var url written-len=%ld reason=png-encoder-len-differs\n", file_length("/tmp/f81-url-out.png"));
        unsigned char magic[4];
        file_magic("/tmp/f81-url-out.png", magic);
        printf("url written-magic=%02x%02x%02x%02x\n", magic[0], magic[1], magic[2], magic[3]);
    }
    if (cons) CGDataConsumerRelease(cons);

    CFURLRef miss = file_url("/tmp/f81-no-such-file");
    CGDataProviderRef mdp = miss ? CGDataProviderCreateWithURL(miss) : NULL;
    printf("url missing-provider=%d\n", mdp != NULL);
    if (mdp) {
        CFDataRef d = CGDataProviderCopyData(mdp);
        printf("url missing-copy=%ld\n", d ? (long)CFDataGetLength(d) : -1L);
        if (d) CFRelease(d);
        CGDataProviderRelease(mdp);
    }
    CGImageSourceRef msrc = miss ? CGImageSourceCreateWithURL(miss, NULL) : NULL;
    printf("url missing-source=%d\n", msrc != NULL);
    if (msrc) CFRelease(msrc);
    if (miss) CFRelease(miss);

    CFURLRef missOut = file_url("/tmp/f81-no-such-out");
    CGDataConsumerRef mcons = missOut ? CGDataConsumerCreateWithURL(missOut) : NULL;
    printf("url missing-consumer=%d\n", mcons != NULL);
    if (mcons) CGDataConsumerRelease(mcons);
    if (missOut) CFRelease(missOut);

    if (out) CFRelease(out);
    if (u) CFRelease(u);
    if (png) CFRelease(png);
    if (srcImg) CGImageRelease(srcImg);
}

/* ------------------------------------------------------------ section 2 */

static void interpolation_cases(void) {
    CGColorSpaceRef rgb = devRGB();
    static const uint8_t px[16] = { 255, 0, 0, 255,  0, 255, 0, 255,
                                   0, 0, 255, 255,  255, 255, 0, 255 };
    CGImageRef img = image_from_bytes(2, 2, 8, 32, 8, rgb,
                                     kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, px, NULL);
    CGInterpolationQuality qs[5] = { kCGInterpolationNone, kCGInterpolationLow,
                                    kCGInterpolationMedium, kCGInterpolationHigh,
                                    kCGInterpolationDefault };
    const char *names[5] = { "none", "low", "medium", "high", "default" };

    for (int i = 0; i < 5; i++) {
        CGContextRef c = canvas_sized(9, 9);
        if (!c) continue;
        CGContextSetInterpolationQuality(c, qs[i]);
        CGContextSetShouldAntialias(c, false);
        CGContextDrawImage(c, CGRectMake(0, 0, 8, 8), img);
        char name[64];
        snprintf(name, sizeof name, "img interp %s", names[i]);
        if (qs[i] == kCGInterpolationLow || qs[i] == kCGInterpolationDefault)
            variantBegin("interp-low-bilinear-differs");
        stats_rgba(name, c);
        variantEnd();
        CGContextRelease(c);
    }
    {
        CGContextRef c = canvas_sized(9, 9);
        if (c) {
            CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
            CGContextSetShouldAntialias(c, false);
            CGContextDrawImage(c, CGRectMake(0.5, 0.25, 7, 7.5), img);
            stats_rgba("img interp frac", c);
            CGContextRelease(c);
        }
    }
    if (img) CGImageRelease(img);
    CGColorSpaceRelease(rgb);
}

static const char *const blendNames[] = {
    "normal", "multiply", "screen", "overlay", "darken", "lighten",
    "color-dodge", "color-burn", "soft-light", "hard-light", "difference",
    "exclusion", "hue", "saturation", "color", "luminosity", "clear", "copy",
    "source-in", "source-out", "source-atop", "destination-over",
    "destination-in", "destination-out", "destination-atop", "xor",
    "plus-darker", "plus-lighter"
};

static void blend_cases(void) {
    for (int m = 0; m < 28; m++) {
        CGContextRef c = canvas();
        if (!c) continue;
        CGContextSetRGBFillColor(c, 0, 0, 1, 1);
        CGContextFillRect(c, CGRectMake(0, 0, 8, 8));
        CGContextSetBlendMode(c, (CGBlendMode)m);
        CGContextSetRGBFillColor(c, 1, 0.5, 0, 0.8);
        CGContextFillRect(c, CGRectMake(3, 3, 7, 6));
        char name[64];
        snprintf(name, sizeof name, "blend %s", blendNames[m]);
        stats_rgba(name, c);
        CGContextRelease(c);
    }
}

static void shadow_cases(void) {
    CGContextRef c = canvas();
    if (c) {
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextSetShadow(c, CGSizeMake(2, 1), 0);
        CGContextFillRect(c, CGRectMake(2, 2, 5, 4));
        stats_rgba("shadow hard", c);
        CGContextRelease(c);
    }
    c = canvas();
    if (c) {
        CGColorRef black = CGColorCreateGenericRGB(0, 0, 0, 0.5);
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextSetShadowWithColor(c, CGSizeMake(1.5, 1.5), 2.5, black);
        CGContextFillRect(c, CGRectMake(3, 3, 6, 5));
        variantBegin("shadow-gaussian-kernel-differs");
        stats_rgba("shadow blur", c);
        variantEnd();
        CGColorRelease(black);
        CGContextRelease(c);
    }
}

static void text_cases(void) {
    CGContextRef c = canvas();
    if (!c) return;
    ppoint("text pos initial", CGContextGetTextPosition(c));
    pctm("text matrix initial", CGContextGetTextMatrix(c));
    CGContextSetTextPosition(c, 3.5, 7.25);
    ppoint("text pos set", CGContextGetTextPosition(c));
    CGContextSetTextMatrix(c, CGAffineTransformMake(2, 0, 0, 3, 4, 5));
    pctm("text matrix set", CGContextGetTextMatrix(c));
    CGContextSetTextPosition(c, 1, 2);
    ppoint("text pos after matrix", CGContextGetTextPosition(c));
    CGContextSetTextMatrix(c, CGAffineTransformIdentity);
    pctm("text matrix identity", CGContextGetTextMatrix(c));

    CGFontRef font = CGFontCreateWithFontName(CFSTR("Helvetica"));
    printf("var text font=%d reason=guest-sysroot-no-fonts\n", font != NULL);
    if (font) CGContextSetFont(c, font);
    CGContextSetFontSize(c, 12);
    CGContextSetTextPosition(c, 1, 8);
    CGContextShowText(c, "Hi", 2);
    ppoint("text pos after show", CGContextGetTextPosition(c));
    stats_rgba("text show", c);
    if (font) CGFontRelease(font);
    CGContextRelease(c);
}

/* ------------------------------------------------------------ section 3 */

static void mask_cases(void) {
    static const uint8_t mask2x2[4] = { 0, 85, 170, 255 };
    CFDataRef md = CFDataCreate(NULL, mask2x2, 4);
    CGDataProviderRef mp = CGDataProviderCreateWithCFData(md);
    CGImageRef mask = CGImageMaskCreate(2, 2, 8, 8, 2, mp, NULL, false);

    CGContextRef c = canvas_sized(4, 4);
    if (c) {
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextClipToMask(c, CGRectMake(0, 0, 4, 4), mask);
        CGContextFillRect(c, CGRectMake(0, 0, 4, 4));
        variantBegin("mask-sampling-under-fix");
        stats_rgba("mask clip", c);
        variantEnd();
        CGContextRelease(c);
    }
    c = canvas_sized(4, 4);
    if (c) {
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextClipToRect(c, CGRectMake(0, 0, 3, 4));
        CGContextClipToMask(c, CGRectMake(0, 0, 4, 4), mask);
        CGContextFillRect(c, CGRectMake(0, 0, 4, 4));
        variantBegin("mask-sampling-under-fix");
        stats_rgba("mask clip rect", c);
        variantEnd();
        CGContextRelease(c);
    }
    if (mask) CGImageRelease(mask);
    if (mp) CGDataProviderRelease(mp);
    if (md) CFRelease(md);
}

static void stroke_cases(void) {
    const CGLineCap caps[3] = { kCGLineCapButt, kCGLineCapRound, kCGLineCapSquare };
    const char *capNames[3] = { "butt", "round", "square" };
    for (int i = 0; i < 3; i++) {
        CGContextRef c = canvas();
        if (!c) continue;
        CGContextSetShouldAntialias(c, true);
        CGContextSetLineWidth(c, 3);
        CGContextSetLineCap(c, caps[i]);
        CGContextMoveToPoint(c, 3, 3);
        CGContextAddLineToPoint(c, 13, 9);
        CGContextStrokePath(c);
        char name[64];
        snprintf(name, sizeof name, "stroke cap %s", capNames[i]);
        variantBegin("host-analytic-coverage-vs-64-sample-grid");
        stats_rgba(name, c);
        variantEnd();
        CGContextRelease(c);
    }
    const CGLineJoin joins[3] = { kCGLineJoinMiter, kCGLineJoinRound, kCGLineJoinBevel };
    const char *joinNames[3] = { "miter", "round", "bevel" };
    for (int i = 0; i < 3; i++) {
        CGContextRef c = canvas();
        if (!c) continue;
        CGContextSetShouldAntialias(c, true);
        CGContextSetLineWidth(c, 2.5);
        CGContextSetLineJoin(c, joins[i]);
        CGContextMoveToPoint(c, 3, 3);
        CGContextAddLineToPoint(c, 10, 9);
        CGContextAddLineToPoint(c, 14, 2);
        CGContextStrokePath(c);
        char name[64];
        snprintf(name, sizeof name, "stroke join %s", joinNames[i]);
        variantBegin("host-analytic-coverage-vs-64-sample-grid");
        stats_rgba(name, c);
        variantEnd();
        CGContextRelease(c);
    }
    {
        CGContextRef c = canvas();
        if (c) {
            CGFloat dash[2] = { 3, 2 };
            CGContextSetLineWidth(c, 2);
            CGContextSetLineDash(c, 1, dash, 2);
            CGContextStrokeRect(c, CGRectMake(2, 2, 12, 8));
            variantBegin("dash-pattern-differs");
            stats_rgba("stroke dash rect", c);
            variantEnd();
            CGContextRelease(c);
        }
    }
    {
        CGContextRef c = canvas();
        if (c) {
            CGContextSetLineWidth(c, 2);
            CGContextStrokeEllipseInRect(c, CGRectMake(2, 2, 12, 8));
            variantBegin("curve-flattening-differs");
            stats_rgba("stroke ellipse", c);
            variantEnd();
            CGContextRelease(c);
        }
    }
}

static void gradient_cases(void) {
    CGColorSpaceRef rgb = devRGB();
    CGContextRef c = canvas();
    if (c) {
        CGFloat ramp[12] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1 };
        CGFloat locs[3] = { 0, 0.5, 1 };
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, ramp, locs, 3);
        if (g) {
            CGContextDrawRadialGradient(c, g, CGPointMake(8, 6), 0, CGPointMake(8, 6), 9, 0);
            variantBegin("host-gradient-dither");
            stats_rgba("grad radial", c);
            variantEnd();
            CGGradientRelease(g);
        }
        CGContextRelease(c);
    }
    c = canvas();
    if (c) {
        CGFloat ramp[8] = { 0, 0, 0, 1, 1, 1, 1, 1 };
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, ramp, NULL, 2);
        if (g) {
            CGContextDrawLinearGradient(c, g, CGPointMake(4, 0), CGPointMake(12, 0),
                                       kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            variantBegin("host-gradient-dither");
            stats_rgba("grad extend", c);
            variantEnd();
            CGGradientRelease(g);
        }
        CGContextRelease(c);
    }
    CGColorSpaceRelease(rgb);
}

static void layer_cases(void) {
    CGContextRef c = canvas();
    if (!c) return;
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSetRGBFillColor(c, 1, 0, 0, 0.5);
    CGContextFillRect(c, CGRectMake(2, 2, 10, 8));
    CGContextSetRGBFillColor(c, 0, 0, 1, 0.5);
    CGContextFillRect(c, CGRectMake(5, 4, 9, 7));
    CGContextEndTransparencyLayer(c);
    stats_rgba("layer composite", c);
    CGContextRelease(c);

    c = canvas();
    if (!c) return;
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(2, 2, 10, 8));
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(5, 4, 9, 7));
    CGContextEndTransparencyLayer(c);
    stats_rgba("layer alpha", c);
    CGContextRelease(c);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F81-CGPROBE v1\n");
    printf("F81-CGPROBE probe=ok\n");
    url_cases();
    interpolation_cases();
    blend_cases();
    shadow_cases();
    text_cases();
    mask_cases();
    stroke_cases();
    gradient_cases();
    layer_cases();
    printf("F81-CGPROBE done\n");
    return 0;
}
