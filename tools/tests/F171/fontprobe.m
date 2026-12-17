/* SPDX-License-Identifier: MPL-2.0 */
/* F171 font probe: resolves macOS system font aliases through CoreText and
   renders multi-weight Latin and UTF-8 text offscreen into a bitmap, printing
   per-check verdicts, ink statistics and a PNG64 of each image. Stock SDK
   only, so the same source builds on the host and runs in ravynOS. */
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>

#define W 320
#define H 96

static CFStringRef cfstr(const char *utf8) {
    return CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
}

static int sFailures = 0;

static void check(const char *name, int ok, const char *detail) {
    printf("CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    if (!ok) sFailures++;
}

static const char *cstr(CFStringRef s) {
    static char buf[256];
    buf[0] = 0;
    if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    return buf;
}

static const char b64tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void print_b64(const unsigned char *data, size_t len, int nn) {
    char line[96];
    size_t col = 0;
    for (size_t i = 0; i < len; i += 3) {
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
    }
    if (col) printf("%s\n", line);
    printf("PNG64 %02d END\n", nn);
    fflush(stdout);
}

static CGContextRef make_ctx(void) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, W, H, 8, 0, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (ctx) {
        CGContextSetShouldAntialias(ctx, true);
        CGContextSetShouldSmoothFonts(ctx, false);
        CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
        CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
    }
    return ctx;
}

static void render(CTFontRef font, const char *utf8, const char *tag, int nn) {
    if (font == NULL) { check(tag, 0, "no font"); return; }
    CFStringRef string = CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat black[4] = { 0, 0, 0, 1 };
    CGColorRef color = CGColorCreate(cs, black);
    const void *keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
    const void *values[] = { font, color };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, values, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, string, attrs);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    CGContextRef ctx = make_ctx();
    if (line && ctx) {
        CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
        CGContextTranslateCTM(ctx, 10, 52);
        CTLineDraw(line, ctx);
    }
    unsigned char *data = ctx ? (unsigned char *)CGBitmapContextGetData(ctx) : NULL;
    size_t bpr = ctx ? CGBitmapContextGetBytesPerRow(ctx) : 0;
    long ink = 0, aa = 0;
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    if (data) {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                unsigned char *p = data + y * bpr + x * 4;
                int dark = 255 - (p[0] + p[1] + p[2]) / 3;
                if (dark > 16) {
                    ink += dark;
                    if (x < x0) x0 = x; if (x > x1) x1 = x;
                    if (y < y0) y0 = y; if (y > y1) y1 = y;
                }
                if (dark > 0 && dark < 250) aa++;
            }
    }
    char detail[256];
    snprintf(detail, sizeof detail, "ink=%ld aa=%ld bbox=%d,%d-%d,%d", ink, aa, x0, y0, x1, y1);
    check(tag, ink > 0 && aa > 0, detail);
    int png = 0;
    if (ctx) {
        CGImageRef img = CGBitmapContextCreateImage(ctx);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dest = md ? CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL) : NULL;
        if (dest) {
            CGImageDestinationAddImage(dest, img, NULL);
            png = CGImageDestinationFinalize(dest) ? 1 : 0;
        }
        printf("PNG %s ok=%d bytes=%lu\n", tag, png, (unsigned long)(png ? CFDataGetLength(md) : 0));
        if (png) print_b64(CFDataGetBytePtr(md), CFDataGetLength(md), nn);
        if (dest) CFRelease(dest);
        if (md) CFRelease(md);
        if (img) CGImageRelease(img);
    }
    if (ctx) CGContextRelease(ctx);
    if (line) CFRelease(line);
    if (as) CFRelease(as);
    if (attrs) CFRelease(attrs);
    if (color) CGColorRelease(color);
    if (cs) CGColorSpaceRelease(cs);
    if (string) CFRelease(string);
}

/* The alias names macOS UI and documents use, each expected to resolve. */
static const char *aliases[] = {
    ".AppleSystemUIFont", "SF Pro", "Helvetica", "Helvetica Neue",
    "Menlo", "Monaco", "Times", "Courier", NULL
};

static const char *latin = "Hamburgefonstiv 0123";
static const char *utf8 = "H\xc3\xa9llo, w\xc3\xb6rld \xe2\x80\x94 \xe2\x80\x9cquotes\xe2\x80\x9d \xe2\x82\xac";

static void alias_checks(const char *name) {
    CFStringRef cname = cfstr(name);
    CTFontRef font = CTFontCreateWithName(cname, 24, NULL);
    if (cname) CFRelease(cname);
    char detail[320];
    if (font == NULL) {
        snprintf(detail, sizeof detail, "name=%s", name);
        check("font", 0, detail);
        printf("FONT %s created=0\n", name);
        return;
    }
    CFStringRef ps = CTFontCopyPostScriptName(font);
    CFStringRef fam = CTFontCopyFamilyName(font);
    printf("FONT %s created=1 ps=%s family=%s\n", name, cstr(ps), cstr(fam));
    snprintf(detail, sizeof detail, "name=%s ps=%s", name, cstr(ps));
    check("font", 1, detail);
    UniChar chars[64];
    CGGlyph glyphs[64];
    CFStringRef ustring = cfstr(utf8);
    CFIndex n = CFStringGetLength(ustring);
    if (n > 64) n = 64;
    CFStringGetCharacters(ustring, CFRangeMake(0, n), chars);
    bool all = CTFontGetGlyphsForCharacters(font, chars, glyphs, (size_t)n);
    int missing = 0;
    for (CFIndex i = 0; i < n; i++) if (glyphs[i] == 0) missing++;
    snprintf(detail, sizeof detail, "name=%s missing=%d", name, missing);
    check("glyphs", all && missing == 0, detail);
    if (ps) CFRelease(ps);
    if (fam) CFRelease(fam);
    if (ustring) CFRelease(ustring);
    CFRelease(font);
}

static CTFontRef copy_traits(CTFontRef base, CTFontSymbolicTraits t) {
    return CTFontCreateCopyWithSymbolicTraits(base, 24, NULL, t, t);
}

static void style_checks(const char *name) {
    CFStringRef cname = cfstr(name);
    CTFontRef base = CTFontCreateWithName(cname, 24, NULL);
    if (cname) CFRelease(cname);
    char detail[320];
    if (base == NULL) { check("style", 0, name); return; }
    CTFontRef bold = copy_traits(base, kCTFontTraitBold);
    CTFontRef italic = copy_traits(base, kCTFontTraitItalic);
    CTFontRef both = copy_traits(base, (CTFontSymbolicTraits)(kCTFontTraitBold | kCTFontTraitItalic));
    CFStringRef psBase = CTFontCopyPostScriptName(base);
    CFStringRef psBold = bold ? CTFontCopyPostScriptName(bold) : NULL;
    CFStringRef psItalic = italic ? CTFontCopyPostScriptName(italic) : NULL;
    CFStringRef psBoth = both ? CTFontCopyPostScriptName(both) : NULL;
    printf("STYLE %s base=%s bold=%s italic=%s both=%s\n", name,
        cstr(psBase), cstr(psBold), cstr(psItalic), cstr(psBoth));
    snprintf(detail, sizeof detail, "name=%s bold=%s", name, cstr(psBold));
    check("style-bold", bold != NULL && (CTFontGetSymbolicTraits(bold) & kCTFontTraitBold) != 0, detail);
    snprintf(detail, sizeof detail, "name=%s italic=%s", name, cstr(psItalic));
    check("style-italic", italic != NULL && (CTFontGetSymbolicTraits(italic) & kCTFontTraitItalic) != 0, detail);
    snprintf(detail, sizeof detail, "name=%s both=%s", name, cstr(psBoth));
    check("style-both", both != NULL &&
        (CTFontGetSymbolicTraits(both) & (kCTFontTraitBold | kCTFontTraitItalic)) ==
            (kCTFontTraitBold | kCTFontTraitItalic), detail);
    check("style-distinct", psBold && psItalic && psBoth &&
        !CFEqual(psBase, psBold) && !CFEqual(psBase, psItalic) && !CFEqual(psBase, psBoth) &&
        !CFEqual(psBold, psBoth) && !CFEqual(psItalic, psBoth), name);
    if (psBase) CFRelease(psBase);
    if (psBold) CFRelease(psBold);
    if (psItalic) CFRelease(psItalic);
    if (psBoth) CFRelease(psBoth);
    if (bold) CFRelease(bold);
    if (italic) CFRelease(italic);
    if (both) CFRelease(both);
    CFRelease(base);
}

int main(void) {
    printf("F171-BEGIN\n");
    int nn = 1;
    for (int i = 0; aliases[i]; i++) alias_checks(aliases[i]);
    for (int i = 0; aliases[i]; i++) {
        CFStringRef cname = cfstr(aliases[i]);
        CTFontRef font = CTFontCreateWithName(cname, 24, NULL);
        if (cname) CFRelease(cname);
        if (font) {
            char tag[64];
            snprintf(tag, sizeof tag, "render-%s", aliases[i]);
            render(font, latin, tag, nn++);
            CFRelease(font);
        }
    }
    style_checks(".AppleSystemUIFont");
    style_checks("Times");
    style_checks("Menlo");
    CTFontRef ui = CTFontCreateUIFontForLanguage(kCTFontSystemFontType, 13, NULL);
    printf("UIFONT system created=%d ps=%s\n", ui ? 1 : 0,
        ui ? cstr(CTFontCopyPostScriptName(ui)) : "-");
    check("uifont-system", ui != NULL, ui ? cstr(CTFontCopyPostScriptName(ui)) : "null");
    if (ui) CFRelease(ui);
    CTFontRef base = CTFontCreateWithName(CFSTR("Helvetica"), 24, NULL);
    if (base) {
        CTFontRef bold = copy_traits(base, kCTFontTraitBold);
        CTFontRef both = copy_traits(base, (CTFontSymbolicTraits)(kCTFontTraitBold | kCTFontTraitItalic));
        render(base, utf8, "render-utf8-regular", nn++);
        if (bold) render(bold, utf8, "render-utf8-bold", nn++);
        if (both) render(both, utf8, "render-utf8-bolditalic", nn++);
        if (bold) CFRelease(bold);
        if (both) CFRelease(both);
        CFRelease(base);
    }
    printf("F171-END failures=%d\n", sFailures);
    fflush(stdout);
    return sFailures == 0 ? 0 : 1;
}
