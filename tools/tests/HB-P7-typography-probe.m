/*
 * HB-P7-typography-probe.m — Phase 7 P7-T1 Typography & 2x HiDPI Probe
 *
 * Built with -fno-objc-arc so identical source compiles cleanly against both
 * Apple macOS CoreText (opaque CF CTFontRef) and EdenOS CoreText (KTFont *).
 * Checks:
 *   1. UI_ROLES          - Sans (400/500/600/700), Mono, Serif metrics
 *   2. CASCADE_NO_TOFU   - ASCII, U+2500..U+259F box drawing, macOS symbols, emoji
 *   3. HIDPI_2X_SHARPNESS- Native 2x vs bilinear-upscaled 1x Sobel ratio >= 1.7x + CRC
 *   4. BASELINE_NO_CLIP  - "Agjpqy⌘" centered in 24pt (48px@2x), <=1px center err, 0 edge clip
 *   5. DARK_MODE_CONTRAST- White text on #1E1E1E dark bg, AA ink + luminance coverage
 *   6. COLOR_EMOJI_RGBA  - Color emoji non-monochrome premultiplied RGBA pixels
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_bytes(const uint8_t *buf, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

static CGContextRef create_rgba_ctx(int w, int h, uint8_t **out_buf) {
    size_t bytesPerRow = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)calloc((size_t)h, bytesPerRow);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)w, (size_t)h, 8, bytesPerRow, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }
    *out_buf = buf;
    return ctx;
}

static void fill_bg(CGContextRef ctx, int w, int h, CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    CGContextFillRect(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
    CGContextRestoreGState(ctx);
}

static void draw_string_ct(CGContextRef ctx, NSString *text, CTFontRef font,
                           CGFloat x, CGFloat y,
                           CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = { r, g, b, a };
    CGColorRef color = CGColorCreate(cs, comps);
    CGColorSpaceRelease(cs);

    NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
        (id)font, (id)kCTFontAttributeName,
        (id)color, (id)kCTForegroundColorAttributeName,
        nil];
    NSAttributedString *as = [[[NSAttributedString alloc] initWithString:text attributes:attrs] autorelease];
    CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)as);

    CGContextSaveGState(ctx);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    CGContextSetTextPosition(ctx, x, y);
    CTLineDraw(line, ctx);
    CGContextRestoreGState(ctx);

    CFRelease((CFTypeRef)line);
    CGColorRelease(color);
}

static double compute_sobel_sharpness(const uint8_t *rgba, int w, int h) {
    double sum_mag = 0.0;
    long active = 0;
    for (int y = 1; y < h - 1; y++) {
        for (int x = 1; x < w - 1; x++) {
            #define LUM(px, py) (0.299 * rgba[((py)*w + (px))*4 + 0] + \
                                 0.587 * rgba[((py)*w + (px))*4 + 1] + \
                                 0.114 * rgba[((py)*w + (px))*4 + 2])
            double tl = LUM(x-1, y-1), tc = LUM(x, y-1), tr = LUM(x+1, y-1);
            double ml = LUM(x-1, y  ),                   mr = LUM(x+1, y  );
            double bl = LUM(x-1, y+1), bc = LUM(x, y+1), br = LUM(x+1, y+1);
            #undef LUM
            double gx = -tl + tr - 2.0*ml + 2.0*mr - bl + br;
            double gy = -tl - 2.0*tc - tr + bl + 2.0*bc + br;
            double mag = sqrt(gx*gx + gy*gy);
            if (mag > 1.0) {
                sum_mag += mag;
                active++;
            }
        }
    }
    return (active > 0) ? (sum_mag / (double)active) : 0.0;
}

static void upscale_2x_bilinear(const uint8_t *src, int sw, int sh, uint8_t *dst) {
    int dw = sw * 2;
    int dh = sh * 2;
    for (int dy = 0; dy < dh; dy++) {
        double sy = ((double)dy + 0.5) * 0.5 - 0.5;
        if (sy < 0.0) sy = 0.0;
        if (sy > sh - 1.0) sy = sh - 1.0;
        int y0 = (int)floor(sy);
        int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
        double wy = sy - y0;

        for (int dx = 0; dx < dw; dx++) {
            double sx = ((double)dx + 0.5) * 0.5 - 0.5;
            if (sx < 0.0) sx = 0.0;
            if (sx > sw - 1.0) sx = sw - 1.0;
            int x0 = (int)floor(sx);
            int x1 = (x0 + 1 < sw) ? x0 + 1 : x0;
            double wx = sx - x0;

            for (int c = 0; c < 4; c++) {
                double v00 = src[(y0 * sw + x0) * 4 + c];
                double v10 = src[(y0 * sw + x1) * 4 + c];
                double v01 = src[(y1 * sw + x0) * 4 + c];
                double v11 = src[(y1 * sw + x1) * 4 + c];
                double v0 = v00 * (1.0 - wx) + v10 * wx;
                double v1 = v01 * (1.0 - wx) + v11 * wx;
                double v  = v0  * (1.0 - wy) + v1  * wy;
                int iv = (int)llround(v);
                if (iv < 0) iv = 0;
                if (iv > 255) iv = 255;
                dst[(dy * dw + dx) * 4 + c] = (uint8_t)iv;
            }
        }
    }
}

static int check_ui_roles(void) {
    int ok = 1;
    struct RoleSpec {
        const char *label;
        int is_ui_type;
        CTFontUIFontType ui_type;
        const char *name_primary;
        const char *name_fallback;
    } roles[] = {
        { "Sans400", 1, (CTFontUIFontType)2 /* kCTFontUIFontSystem */,           NULL,               NULL },
        { "Sans500", 0, (CTFontUIFontType)0,                                     "Inter-Medium",     ".AppleSystemUIFont" },
        { "Sans600", 0, (CTFontUIFontType)0,                                     "Inter-SemiBold",   ".AppleSystemUIFont" },
        { "Sans700", 1, (CTFontUIFontType)3 /* kCTFontUIFontEmphasizedSystem */, NULL,               NULL },
        { "Mono",    1, (CTFontUIFontType)1 /* kCTFontUIFontUserFixedPitch */,   NULL,               NULL },
        { "Serif",   0, (CTFontUIFontType)0,                                     "Times",            "Liberation Serif" },
    };
    int n = (int)(sizeof(roles) / sizeof(roles[0]));
    for (int i = 0; i < n; i++) {
        CTFontRef f = NULL;
        if (roles[i].is_ui_type) {
            f = CTFontCreateUIFontForLanguage(roles[i].ui_type, 13.0, NULL);
        } else {
            CFStringRef nm = CFStringCreateWithCString(NULL, roles[i].name_primary, kCFStringEncodingUTF8);
            f = CTFontCreateWithName(nm, 13.0, NULL);
            CFRelease(nm);
            if (!f && roles[i].name_fallback) {
                CFStringRef fb = CFStringCreateWithCString(NULL, roles[i].name_fallback, kCFStringEncodingUTF8);
                f = CTFontCreateWithName(fb, 13.0, NULL);
                CFRelease(fb);
            }
        }
        if (!f) {
            printf("  UI_ROLES[%s]: FAIL null font\n", roles[i].label);
            ok = 0;
            continue;
        }
        CGFloat asc = CTFontGetAscent(f);
        CGFloat desc = CTFontGetDescent(f);
        CGFloat lead = CTFontGetLeading(f);
        CGFloat cap = CTFontGetCapHeight(f);
        CGFloat xh = CTFontGetXHeight(f);
        CFStringRef ps = CTFontCopyPostScriptName(f);
        char psbuf[128] = "(unknown)";
        if (ps) {
            CFStringGetCString(ps, psbuf, sizeof(psbuf), kCFStringEncodingUTF8);
            CFRelease(ps);
        }
        int r_ok = (asc > 0.0 && desc > 0.0 && cap > 0.0);
        if (!r_ok) ok = 0;
        printf("  UI_ROLES[%s]: %s ps=%s asc=%.2f desc=%.2f lead=%.2f cap=%.2f xh=%.2f\n",
               roles[i].label, r_ok ? "OK" : "FAIL", psbuf, asc, desc, lead, cap, xh);
        CFRelease((CFTypeRef)f);
    }
    printf("CHECK UI_ROLES: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static int check_cascade_no_tofu(void) {
    CTFontRef base = CTFontCreateUIFontForLanguage((CTFontUIFontType)2, 14.0, NULL);
    if (!base) {
        printf("CHECK CASCADE_NO_TOFU: FAIL (no base font)\n");
        return 0;
    }

    NSArray *labels = [NSArray arrayWithObjects:@"ASCII", @"BOX_DRAWING", @"MAC_SYMBOLS", @"EMOJI", nil];
    NSArray *samples = [NSArray arrayWithObjects:
        @"Hello EdenOS 0123456789",
        @"┌─┬─┐│├┼┤└┴┘█▓▒░",
        @"⌘⌥⌃⇧⌫⏎⎋✓•▸▾✕−+",
        @"😀🚀🔥❤️✅⭐🎉📁",
        nil];

    int total_notdef = 0;
    int total_glyphs = 0;
    int ok = 1;

    for (NSUInteger i = 0; i < [samples count]; i++) {
        NSString *lbl = (NSString *)[labels objectAtIndex:i];
        NSString *s = (NSString *)[samples objectAtIndex:i];
        CTFontRef cfForStr = CTFontCreateForString(base, (CFStringRef)s, CFRangeMake(0, (CFIndex)[s length]));
        if (!cfForStr) {
            printf("  CASCADE[%s]: FAIL CTFontCreateForString returned NULL\n", [lbl UTF8String]);
            ok = 0;
        } else {
            CFRelease((CFTypeRef)cfForStr);
        }

        NSDictionary *attrs = [NSDictionary dictionaryWithObject:(id)base forKey:(id)kCTFontAttributeName];
        NSAttributedString *as = [[[NSAttributedString alloc] initWithString:s attributes:attrs] autorelease];
        CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)as);
        CFArrayRef runs = CTLineGetGlyphRuns(line);
        CFIndex rcount = runs ? CFArrayGetCount(runs) : 0;
        int sample_glyphs = 0;
        int sample_notdef = 0;

        for (CFIndex r = 0; r < rcount; r++) {
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
            CFIndex gc = CTRunGetGlyphCount(run);
            if (gc <= 0) continue;
            CGGlyph *glyphs = (CGGlyph *)calloc((size_t)gc, sizeof(CGGlyph));
            CTRunGetGlyphs(run, CFRangeMake(0, gc), glyphs);
            for (CFIndex g = 0; g < gc; g++) {
                sample_glyphs++;
                if (glyphs[g] == 0) {
                    sample_notdef++;
                }
            }
            free(glyphs);
        }
        CFRelease((CFTypeRef)line);

        total_glyphs += sample_glyphs;
        total_notdef += sample_notdef;
        int s_ok = (sample_glyphs > 0 && sample_notdef == 0);
        if (!s_ok) ok = 0;
        printf("  CASCADE[%s]: %s runs=%ld glyphs=%d notdef=%d\n",
               [lbl UTF8String], s_ok ? "OK" : "FAIL", (long)rcount, sample_glyphs, sample_notdef);
    }

    CFRelease((CFTypeRef)base);
    printf("CHECK CASCADE_NO_TOFU: %s (glyphs=%d notdef=%d)\n",
           ok ? "PASS" : "FAIL", total_glyphs, total_notdef);
    return ok;
}

static int check_hidpi_2x_sharpness(void) {
    CTFontRef font = CTFontCreateUIFontForLanguage((CTFontUIFontType)2, 13.0, NULL);
    if (!font) {
        printf("CHECK HIDPI_2X_SHARPNESS: FAIL (no font)\n");
        return 0;
    }
    NSString *text = @"EdenOS 2x Retina Typography 12345";
    const int w1 = 260, h1 = 32;
    const int w2 = w1 * 2, h2 = h1 * 2;

    uint8_t *buf1 = NULL, *buf2 = NULL;
    CGContextRef ctx1 = create_rgba_ctx(w1, h1, &buf1);
    CGContextRef ctx2 = create_rgba_ctx(w2, h2, &buf2);
    if (!ctx1 || !ctx2) {
        printf("CHECK HIDPI_2X_SHARPNESS: FAIL (ctx alloc)\n");
        if (ctx1) CGContextRelease(ctx1);
        if (ctx2) CGContextRelease(ctx2);
        free(buf1);
        free(buf2);
        CFRelease((CFTypeRef)font);
        return 0;
    }

    fill_bg(ctx1, w1, h1, 1.0, 1.0, 1.0, 1.0);
    draw_string_ct(ctx1, text, font, 8.0, 10.0, 0.0, 0.0, 0.0, 1.0);

    fill_bg(ctx2, w2, h2, 1.0, 1.0, 1.0, 1.0);
    CGContextScaleCTM(ctx2, 2.0, 2.0);
    draw_string_ct(ctx2, text, font, 8.0, 10.0, 0.0, 0.0, 0.0, 1.0);

    uint8_t *buf1_up = (uint8_t *)calloc((size_t)w2 * (size_t)h2, 4);
    upscale_2x_bilinear(buf1, w1, h1, buf1_up);

    double s1_up = compute_sobel_sharpness(buf1_up, w2, h2);
    double s2    = compute_sobel_sharpness(buf2, w2, h2);
    double ratio = (s1_up > 1e-6) ? (s2 / s1_up) : 0.0;

    uint32_t crc1 = crc32_bytes(buf1_up, (size_t)w2 * (size_t)h2 * 4);
    uint32_t crc2 = crc32_bytes(buf2, (size_t)w2 * (size_t)h2 * 4);

    int ok = (s2 > 10.0 && ratio >= 1.70 && crc1 != crc2);
    printf("  HIDPI_2X: sobel_1x_up=%.2f sobel_2x=%.2f ratio=%.3fx crc1=0x%08x crc2=0x%08x\n",
           s1_up, s2, ratio, crc1, crc2);
    printf("CHECK HIDPI_2X_SHARPNESS: %s\n", ok ? "PASS" : "FAIL");

    free(buf1_up);
    CGContextRelease(ctx1);
    CGContextRelease(ctx2);
    free(buf1);
    free(buf2);
    CFRelease((CFTypeRef)font);
    return ok;
}

static int check_baseline_no_clip(void) {
    CTFontRef font = CTFontCreateUIFontForLanguage((CTFontUIFontType)2, 13.0, NULL);
    if (!font) {
        printf("CHECK BASELINE_NO_CLIP: FAIL (no font)\n");
        return 0;
    }
    const CGFloat stripPt = 24.0;
    const int scale = 2;
    const int w = 160 * scale;
    const int h = (int)(stripPt * scale); /* 48px */

    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_ctx(w, h, &buf);
    fill_bg(ctx, w, h, 1.0, 1.0, 1.0, 1.0);
    CGContextScaleCTM(ctx, (CGFloat)scale, (CGFloat)scale);

    NSString *text = @"Agjpqy⌘";
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:(id)font forKey:(id)kCTFontAttributeName];
    NSAttributedString *as = [[[NSAttributedString alloc] initWithString:text attributes:attrs] autorelease];
    CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)as);
    CGFloat asc = 0, desc = 0, lead = 0;
    double width = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CGFloat cap = CTFontGetCapHeight(font);
    CFRelease((CFTypeRef)line);

    /* Center visual ink (capHeight + descent) vertically in the 24pt strip */
    CGFloat baselineY = (stripPt - cap + desc) * 0.5;
    draw_string_ct(ctx, text, font, 12.0, baselineY, 0.0, 0.0, 0.0, 1.0);

    int minRow = h, maxRow = -1;
    int topClip = 0, botClip = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t r = buf[(y * w + x) * 4 + 0];
            uint8_t g = buf[(y * w + x) * 4 + 1];
            uint8_t b = buf[(y * w + x) * 4 + 2];
            int lum = (r * 77 + g * 150 + b * 29) >> 8;
            if (lum < 245) {
                if (y < minRow) minRow = y;
                if (y > maxRow) maxRow = y;
                if (y == 0) topClip++;
                if (y == h - 1) botClip++;
            }
        }
    }

    double centerErrPt = 999.0;
    double centerErrPx = 999.0;
    if (maxRow >= minRow) {
        double inkCenterPx = 0.5 * (minRow + maxRow);
        double stripCenterPx = 0.5 * (h - 1);
        centerErrPx = fabs(inkCenterPx - stripCenterPx);
        centerErrPt = centerErrPx / (double)scale;
    }

    /* Enforce <= 1.0px centering error (at 2x) and 0 clipped edge rows */
    int ok = (maxRow > minRow && topClip == 0 && botClip == 0 && centerErrPx <= 1.0);
    printf("  BASELINE: width=%.2f asc=%.2f desc=%.2f cap=%.2f baseY=%.2f inkRows=[%d..%d]/%d topClip=%d botClip=%d errPx=%.2f errPt=%.2f\n",
           width, asc, desc, cap, baselineY, minRow, maxRow, h, topClip, botClip, centerErrPx, centerErrPt);
    printf("CHECK BASELINE_NO_CLIP: %s\n", ok ? "PASS" : "FAIL");

    CGContextRelease(ctx);
    free(buf);
    CFRelease((CFTypeRef)font);
    return ok;
}

static int check_dark_mode_contrast(void) {
    CTFontRef font = CTFontCreateUIFontForLanguage((CTFontUIFontType)2, 13.0, NULL);
    if (!font) {
        printf("CHECK DARK_MODE_CONTRAST: FAIL (no font)\n");
        return 0;
    }
    const int w = 440, h = 56;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_ctx(w, h, &buf);
    const CGFloat bg = 30.0 / 255.0; /* #1E1E1E */
    fill_bg(ctx, w, h, bg, bg, bg, 1.0);
    CGContextScaleCTM(ctx, 2.0, 2.0);
    draw_string_ct(ctx, @"Dark Mode Contrast AaBbCc 123", font, 8.0, 9.0, 1.0, 1.0, 1.0, 1.0);

    long aaPixels = 0;
    long brightPixels = 0;
    double lumSum = 0.0;
    for (int i = 0; i < w * h; i++) {
        uint8_t r = buf[i * 4 + 0];
        uint8_t g = buf[i * 4 + 1];
        uint8_t b = buf[i * 4 + 2];
        double lum = (0.299 * r + 0.587 * g + 0.114 * b);
        if (lum > 35.0) {
            lumSum += (lum - 30.0) / 225.0;
            if (lum < 220.0) aaPixels++;
            if (lum >= 180.0) brightPixels++;
        }
    }
    double coverage = lumSum / (double)(w * h);
    int ok = (aaPixels > 100 && brightPixels > 100 && coverage > 0.01 && coverage < 0.60);
    printf("  DARK_MODE: aaPixels=%ld brightPixels=%ld coverage=%.4f\n",
           aaPixels, brightPixels, coverage);
    printf("CHECK DARK_MODE_CONTRAST: %s\n", ok ? "PASS" : "FAIL");

    CGContextRelease(ctx);
    free(buf);
    CFRelease((CFTypeRef)font);
    return ok;
}

static int check_color_emoji_rgba(void) {
    CTFontRef font = CTFontCreateUIFontForLanguage((CTFontUIFontType)2, 20.0, NULL);
    if (!font) {
        printf("CHECK COLOR_EMOJI_RGBA: FAIL (no font)\n");
        return 0;
    }
    const int w = 220, h = 72;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_ctx(w, h, &buf);
    CGContextScaleCTM(ctx, 2.0, 2.0);
    draw_string_ct(ctx, @"😀🚀🔥", font, 6.0, 10.0, 0.0, 0.0, 0.0, 1.0);

    long nonZeroAlpha = 0;
    long colorPixels = 0;
    int maxDiff = 0;
    for (int i = 0; i < w * h; i++) {
        uint8_t r = buf[i * 4 + 0];
        uint8_t g = buf[i * 4 + 1];
        uint8_t b = buf[i * 4 + 2];
        uint8_t a = buf[i * 4 + 3];
        if (a > 8) {
            nonZeroAlpha++;
            int d1 = abs((int)r - (int)g);
            int d2 = abs((int)g - (int)b);
            int d3 = abs((int)r - (int)b);
            int md = d1 > d2 ? (d1 > d3 ? d1 : d3) : (d2 > d3 ? d2 : d3);
            if (md > maxDiff) maxDiff = md;
            if (md > 8) colorPixels++;
        }
    }
    int ok = (nonZeroAlpha > 50 && colorPixels > 20);
    printf("  COLOR_EMOJI: nonZeroAlpha=%ld colorPixels=%ld maxChannelDiff=%d\n",
           nonZeroAlpha, colorPixels, maxDiff);
    printf("CHECK COLOR_EMOJI_RGBA: %s\n", ok ? "PASS" : "FAIL");

    CGContextRelease(ctx);
    free(buf);
    CFRelease((CFTypeRef)font);
    return ok;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int fails = 0;
    printf("=== HB-P7-typography-probe ===\n");
    if (!check_ui_roles())           fails++;
    if (!check_cascade_no_tofu())    fails++;
    if (!check_hidpi_2x_sharpness()) fails++;
    if (!check_baseline_no_clip())   fails++;
    if (!check_dark_mode_contrast()) fails++;
    if (!check_color_emoji_rgba())   fails++;
    printf("=== SUMMARY: FAILS=%d %s ===\n", fails, fails == 0 ? "PASS" : "FAIL");
    [pool drain];
    return fails == 0 ? 0 : 1;
}
