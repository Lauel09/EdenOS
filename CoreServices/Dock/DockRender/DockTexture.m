/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockTexture.m -- BGRA IOSurface rasterization + CoreText helpers.
 *
 * Every texture is drawn once into an IOSurface and then attached directly to
 * a CALayer's `contents`; the compositor blits that surface zero-copy.  CG
 * user space is y-up (origin bottom-left) as in a CGBitmapContext; the first
 * row in surface memory is the top row of the image, so textures come out
 * upright in the compositor without any manual flip.
 */

#import "DockTexture.h"
#import <CoreText/CoreText.h>
#import <pthread.h>
#import <math.h>

/* ---- IOSurface lifecycle ------------------------------------------------- */

IOSurfaceRef DockTextureCreate(size_t pixelWidth, size_t pixelHeight) {
    if (pixelWidth == 0 || pixelHeight == 0 || pixelWidth > 8192 || pixelHeight > 8192) {
        return NULL;
    }
    int w = (int)pixelWidth;
    int h = (int)pixelHeight;
    int bpe = 4;
    int bpr = (int)(pixelWidth * 4);
    int pf = (int)0x42475241; /* 'BGRA' */
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (props == NULL) {
        return NULL;
    }
    CFNumberRef nW = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pf);
    IOSurfaceRef surf = NULL;
    if (nW && nH && nBPE && nBPR && nPF) {
        CFDictionarySetValue(props, kIOSurfaceWidth, nW);
        CFDictionarySetValue(props, kIOSurfaceHeight, nH);
        CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
        CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
        CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
        CFDictionarySetValue(props, kIOSurfaceIsGlobal, kCFBooleanTrue);
        surf = IOSurfaceCreate(props);
    }
    if (nW) CFRelease(nW);
    if (nH) CFRelease(nH);
    if (nBPE) CFRelease(nBPE);
    if (nBPR) CFRelease(nBPR);
    if (nPF) CFRelease(nPF);
    CFRelease(props);
    return surf;
}

CGContextRef DockTextureBegin(IOSurfaceRef surface) {
    if (surface == NULL) {
        return NULL;
    }
    if (IOSurfaceLock(surface, 0, NULL) != 0) {
        return NULL;
    }
    size_t w = IOSurfaceGetWidth(surface);
    size_t h = IOSurfaceGetHeight(surface);
    size_t bpr = IOSurfaceGetBytesPerRow(surface);
    void *base = IOSurfaceGetBaseAddress(surface);
    if (base == NULL || w == 0 || h == 0 || bpr < w * 4) {
        IOSurfaceUnlock(surface, 0, NULL);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = NULL;
    if (cs != NULL) {
        ctx = CGBitmapContextCreate(base, w, h, 8, bpr, cs,
                                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGColorSpaceRelease(cs);
    }
    if (ctx == NULL) {
        IOSurfaceUnlock(surface, 0, NULL);
        return NULL;
    }
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsAntialiasing(ctx, true);
    /* Start from a fully transparent buffer (copy blend ignores destination). */
    CGContextSaveGState(ctx);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 0.0);
    CGContextFillRect(ctx, CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h));
    CGContextRestoreGState(ctx);
    return ctx;
}

void DockTextureEnd(IOSurfaceRef surface, CGContextRef context) {
    if (context != NULL) {
        CGContextFlush(context);
        CGContextRelease(context);
    }
    if (surface != NULL) {
        IOSurfaceUnlock(surface, 0, NULL);
    }
}

void DockTextureRelease(IOSurfaceRef surface) {
    if (surface != NULL) {
        CFRelease(surface);
    }
}

/* ---- Colours ------------------------------------------------------------- */

CGColorRef DockCGCreateColor(DockColor c) {
    return CGColorCreateSRGB(c.r, c.g, c.b, c.a);
}

CGColorRef DockCGCreateColorScaled(DockColor c, CGFloat alphaScale) {
    CGFloat a = c.a * alphaScale;
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return CGColorCreateSRGB(c.r, c.g, c.b, a);
}

/* ---- Shapes -------------------------------------------------------------- */

static CGPathRef dock_rounded_path(CGRect rect, CGFloat radius) {
    CGFloat maxR = MIN(rect.size.width, rect.size.height) * 0.5;
    CGFloat r = radius;
    if (r < 0) r = 0;
    if (r > maxR) r = maxR;
    return CGPathCreateWithRoundedRect(rect, r, r, NULL);
}

static void dock_stroke_path(CGContextRef ctx, CGPathRef path, DockColor stroke, CGFloat width) {
    if (stroke.a <= 0.001 || width <= 0) {
        return;
    }
    CGColorRef c = DockCGCreateColor(stroke);
    if (c == NULL) {
        return;
    }
    CGContextSaveGState(ctx);
    CGContextAddPath(ctx, path);
    CGContextSetStrokeColorWithColor(ctx, c);
    CGContextSetLineWidth(ctx, width);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);
    CGColorRelease(c);
}

void DockDrawGradientRoundedRect(CGContextRef ctx, CGRect rect, CGFloat radius,
                                 DockColor top, DockColor bottom,
                                 DockColor stroke, CGFloat strokeWidth) {
    if (ctx == NULL || rect.size.width <= 0 || rect.size.height <= 0) {
        return;
    }
    CGPathRef path = dock_rounded_path(rect, radius);
    if (path == NULL) {
        return;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs != NULL) {
        /* Color 0 at the gradient start (rect minY, the visual bottom) and
         * color 1 at the end (rect maxY, the visual top). */
        CGFloat comps[8] = { bottom.r, bottom.g, bottom.b, bottom.a,
                             top.r, top.g, top.b, top.a };
        CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef g = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
        if (g != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, path);
            CGContextClip(ctx);
            CGContextDrawLinearGradient(ctx, g,
                                        CGPointMake(CGRectGetMidX(rect), CGRectGetMinY(rect)),
                                        CGPointMake(CGRectGetMidX(rect), CGRectGetMaxY(rect)), 0);
            CGContextRestoreGState(ctx);
            CGGradientRelease(g);
        }
        CGColorSpaceRelease(cs);
    }
    dock_stroke_path(ctx, path, stroke, strokeWidth);
    CGPathRelease(path);
}

void DockDrawRoundedRect(CGContextRef ctx, CGRect rect, CGFloat radius,
                         DockColor fill, DockColor stroke, CGFloat strokeWidth) {
    if (ctx == NULL || rect.size.width <= 0 || rect.size.height <= 0) {
        return;
    }
    CGPathRef path = dock_rounded_path(rect, radius);
    if (path == NULL) {
        return;
    }
    if (fill.a > 0.001) {
        CGColorRef c = DockCGCreateColor(fill);
        if (c != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, path);
            CGContextSetFillColorWithColor(ctx, c);
            CGContextFillPath(ctx);
            CGContextRestoreGState(ctx);
            CGColorRelease(c);
        }
    }
    dock_stroke_path(ctx, path, stroke, strokeWidth);
    CGPathRelease(path);
}

void DockDrawEllipse(CGContextRef ctx, CGRect rect, DockColor fill, DockColor stroke,
                     CGFloat strokeWidth) {
    if (ctx == NULL || rect.size.width <= 0 || rect.size.height <= 0) {
        return;
    }
    CGPathRef path = CGPathCreateWithEllipseInRect(rect, NULL);
    if (path == NULL) {
        return;
    }
    if (fill.a > 0.001) {
        CGColorRef c = DockCGCreateColor(fill);
        if (c != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, path);
            CGContextSetFillColorWithColor(ctx, c);
            CGContextFillPath(ctx);
            CGContextRestoreGState(ctx);
            CGColorRelease(c);
        }
    }
    dock_stroke_path(ctx, path, stroke, strokeWidth);
    CGPathRelease(path);
}

/* ---- Text ---------------------------------------------------------------- */

#define DOCK_FONT_CACHE_CAP 32

typedef struct {
    int sizeQuarterPt;
    int bold;
    CFTypeRef font;
} DockFontCacheEntry;

static pthread_mutex_t g_dock_font_cache_lock = PTHREAD_MUTEX_INITIALIZER;
static DockFontCacheEntry g_dock_font_cache[DOCK_FONT_CACHE_CAP];
static int g_dock_font_cache_count = 0;

CTFontRef DockCreateUIFont(CGFloat fontSize, BOOL bold) {
    int q = (int)llround((double)fontSize * 4.0);
    if (q < 4) q = 4;
    int b = bold ? 1 : 0;

    pthread_mutex_lock(&g_dock_font_cache_lock);
    for (int i = 0; i < g_dock_font_cache_count; i++) {
        if (g_dock_font_cache[i].sizeQuarterPt == q && g_dock_font_cache[i].bold == b &&
            g_dock_font_cache[i].font != NULL) {
            CFTypeRef hit = g_dock_font_cache[i].font;
            CFRetain(hit);
            pthread_mutex_unlock(&g_dock_font_cache_lock);
            return (__bridge CTFontRef)hit;
        }
    }
    pthread_mutex_unlock(&g_dock_font_cache_lock);

    CTFontRef font = CTFontCreateUIFontForLanguage(bold ? kCTFontUIFontEmphasizedSystem
                                                        : kCTFontUIFontSystem,
                                                   fontSize, NULL);
    if (font == NULL) {
        font = CTFontCreateWithName(bold ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica"),
                                    fontSize, NULL);
    }
    if (font == NULL) {
        return NULL;
    }

    CFTypeRef fontCF = (__bridge CFTypeRef)font;
    pthread_mutex_lock(&g_dock_font_cache_lock);
    for (int i = 0; i < g_dock_font_cache_count; i++) {
        if (g_dock_font_cache[i].sizeQuarterPt == q && g_dock_font_cache[i].bold == b &&
            g_dock_font_cache[i].font != NULL) {
            CFTypeRef hit = g_dock_font_cache[i].font;
            CFRetain(hit);
            pthread_mutex_unlock(&g_dock_font_cache_lock);
            CFRelease(fontCF);
            return (__bridge CTFontRef)hit;
        }
    }
    if (g_dock_font_cache_count < DOCK_FONT_CACHE_CAP) {
        CFRetain(fontCF);
        g_dock_font_cache[g_dock_font_cache_count].sizeQuarterPt = q;
        g_dock_font_cache[g_dock_font_cache_count].bold = b;
        g_dock_font_cache[g_dock_font_cache_count].font = fontCF;
        g_dock_font_cache_count++;
    }
    pthread_mutex_unlock(&g_dock_font_cache_lock);
    return font;
}

static CTLineRef dock_create_line(NSString *text, CGFloat fontSize, BOOL bold, DockColor color) {
    CTFontRef font = DockCreateUIFont(fontSize, bold);
    if (font == NULL) {
        return NULL;
    }
    CGColorRef cg = DockCGCreateColor(color);
    NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
                               font, (__bridge id)kCTFontAttributeName,
                               (__bridge id)cg, (__bridge id)kCTForegroundColorAttributeName,
                               nil];
    if (cg != NULL) {
        CGColorRelease(cg);
    }
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:text attributes:attrs];
    CTLineRef line = NULL;
    if (as != nil) {
        line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)as);
    }
    CFRelease((__bridge CFTypeRef)font);
    return line;
}

CGFloat DockDrawTextCentered(CGContextRef ctx, NSString *text, CGRect rect, CGFloat fontSize,
                             DockColor color, BOOL bold, CGFloat *outAscent, CGFloat *outDescent) {
    if (ctx == NULL || text == nil || [text length] == 0) {
        return 0.0;
    }
    CTLineRef line = dock_create_line(text, fontSize, bold, color);
    if (line == NULL) {
        return 0.0;
    }
    CGFloat ascent = 0.0, descent = 0.0, leading = 0.0;
    CGFloat width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    if (outAscent != NULL) *outAscent = ascent;
    if (outDescent != NULL) *outDescent = descent;

    CGFloat baseline = rect.origin.y + (rect.size.height - (ascent + descent)) * 0.5 + descent;
    CGContextSaveGState(ctx);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    CGContextSetTextPosition(ctx, rect.origin.x + (rect.size.width - width) * 0.5, baseline);
    CTLineDraw(line, ctx);
    CGContextRestoreGState(ctx);

    CFRelease(line);
    return width;
}

CGSize DockMeasureText(NSString *text, CGFloat fontSize, BOOL bold) {
    CGSize size = CGSizeMake(0.0, 0.0);
    if (text == nil || [text length] == 0) {
        return size;
    }
    CTLineRef line = dock_create_line(text, fontSize, bold, DockColorMake(0, 0, 0, 1));
    if (line == NULL) {
        return size;
    }
    CGFloat ascent = 0.0, descent = 0.0, leading = 0.0;
    size.width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    size.height = ascent + descent;
    CFRelease(line);
    return size;
}

void DockMeasureLabelText(const char *text, double fontSize, int bold,
                          double *outWidth, double *outHeight) {
    double w = 0.0, h = 0.0;
    if (text != NULL && text[0] != '\0') {
        NSString *s = [NSString stringWithUTF8String:text];
        if (s != nil) {
            CGSize sz = DockMeasureText(s, (CGFloat)fontSize, bold ? YES : NO);
            w = sz.width;
            h = sz.height;
        }
    }
    if (outWidth != NULL) *outWidth = w;
    if (outHeight != NULL) *outHeight = h;
}
