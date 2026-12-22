/* SPDX-License-Identifier: MPL-2.0 */
/* F20: CoreText metrics/framesetter/pixel probe with an explicit font file.
   argv[1] font path, argv[2] optional golden path (compare mode). */
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char outbuf[1 << 16];
static size_t outlen;

static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    va_end(ap);
    if (n > 0) outlen += (size_t)n;
}

static unsigned long fnv(const unsigned char *p, size_t n) {
    unsigned long h = 1469598103934665603UL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211UL; }
    return h;
}

static void *xread(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *b = malloc(n > 0 ? n : 1);
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *len = n;
    return b;
}

static CFAttributedStringRef make_string(CTFontRef font, const char *text) {
    CFStringRef s = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    const void *keys[1] = {kCTFontAttributeName};
    const void *vals[1] = {font};
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, s, attrs);
    CFRelease(s);
    CFRelease(attrs);
    return as;
}

static void probe_font(CTFontRef font, int size) {
    emit("font %d asc=%.4f desc=%.4f lead=%.4f cap=%.4f xh=%.4f upem=%d\n", size,
         CTFontGetAscent(font), CTFontGetDescent(font), CTFontGetLeading(font),
         CTFontGetCapHeight(font), CTFontGetXHeight(font),
         (int)CTFontGetUnitsPerEm(font));
}

static void probe_line(CTFontRef font) {
    CFAttributedStringRef as = make_string(font, "Hello, World! AVAGag");
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CGFloat a = 0, d = 0, l = 0;
    CGFloat w = CTLineGetTypographicBounds(line, &a, &d, &l);
    emit("line width=%.4f asc=%.4f desc=%.4f lead=%.4f\n", w, a, d, l);
    CFRelease(line);
    CFRelease(as);
}

static void probe_frame(CTFontRef font, int size) {
    const char *text = "Hello, World! The quick brown fox jumps over the lazy dog. Hello, World! The quick brown fox jumps over the lazy dog.";
    CFAttributedStringRef as = make_string(font, text);
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
    CGSize suggest = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0),
        NULL, CGSizeMake(200, 100000), NULL);
    CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, 200, 400), NULL);
    CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, NULL);
    CFArrayRef lines = CTFrameGetLines(fr);
    CFIndex n = lines ? CFArrayGetCount(lines) : 0;
    emit("frame %d n=%ld suggestH=%.4f origins:", size, (long)n, suggest.height);
    if (n > 0) {
        CGPoint o[64];
        CFIndex m = n < 64 ? n : 64;
        CTFrameGetLineOrigins(fr, CFRangeMake(0, 0), o);
        for (CFIndex i = 0; i < m; i++) emit(" %.4f", o[i].y);
    }
    emit("\n");
    CFRelease(fr);
    CGPathRelease(path);
    CFRelease(fs);
    CFRelease(as);
}

static void probe_pixels(CTFontRef font) {
    CFAttributedStringRef as = make_string(font, "Hello, World! AVAGag");
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(NULL, 300, 80, 8, 0, cs, kCGImageAlphaNone);
    CGColorSpaceRelease(cs);
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 300, 80));
    CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
    CGContextTranslateCTM(ctx, 10, 50);
    CTLineDraw(line, ctx);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    emit("pix %016lx\n", fnv(b, stride * 80));
    CGContextRelease(ctx);
    CFRelease(line);
    CFRelease(as);
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F20-CTPROBE cannot open %s\n", golden_path); return 2; }
    static char golden[1 << 16];
    size_t glen = fread(golden, 1, sizeof golden - 1, f);
    golden[glen] = 0;
    fclose(f);
    char *gl = golden, *pl = outbuf;
    int matches = 0, total = 0;
    while (*pl && *gl) {
        char *pe = strchr(pl, '\n'), *ge = strchr(gl, '\n');
        if (!pe || !ge) break;
        *pe = 0; *ge = 0;
        total++;
        if (strcmp(pl, gl) == 0) { matches++; printf("MATCH %s\n", pl); }
        else printf("DIFF got[%s] want[%s]\n", pl, gl);
        pl = pe + 1; gl = ge + 1;
    }
    printf("F20-CTPROBE matches=%d total=%d\n", matches, total);
    printf("F20-CTPROBE END\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: f20-ctprobe <font> [golden]\n"); return 2; }
    size_t flen = 0;
    void *fdata = xread(argv[1], &flen);
    if (!fdata) { fprintf(stderr, "f20-ctprobe: cannot read %s\n", argv[1]); return 2; }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, fdata, flen, NULL);
    CGFontRef cg = dp ? CGFontCreateWithDataProvider(dp) : NULL;
    if (dp) CGDataProviderRelease(dp);
    if (!cg) { fprintf(stderr, "f20-ctprobe: CGFontCreateWithDataProvider failed\n"); return 2; }
    int sizes[] = {10, 24, 48};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        CTFontRef f = CTFontCreateWithGraphicsFont(cg, sizes[i], NULL, NULL);
        probe_font(f, sizes[i]);
        if (sizes[i] == 24) { probe_line(f); probe_frame(f, 24); probe_pixels(f); }
        if (sizes[i] == 10) probe_frame(f, 10);
        CFRelease(f);
    }
    CGFontRelease(cg);
    if (argc > 2) return compare(argv[2]);
    fwrite(outbuf, 1, outlen, stdout);
    printf("F20-CTPROBE END\n");
    return 0;
}
