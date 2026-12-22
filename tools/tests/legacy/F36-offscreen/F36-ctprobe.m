/* SPDX-License-Identifier: MPL-2.0 */
/* F36: CoreText run/glyph breadth probe with an explicit font file.
   argv[1] font path, argv[2] optional golden path (compare mode).
   Gated lines (compared host vs guest) start with a keyword from the
   table below; "info" lines are printed for both and never compared. */
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char outbuf[1 << 16];
static size_t outlen;

static void emitv(const char *fmt, va_list ap) {
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    if (n > 0) outlen += (size_t)n;
}

static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    emitv(fmt, ap);
    va_end(ap);
}

/* Detail lines are gated only when detail is set. */
static void emitd(int detail, const char *fmt, ...) {
    va_list ap;
    if (!detail) emit("info ");
    va_start(ap, fmt);
    emitv(fmt, ap);
    va_end(ap);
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

static void probe_string(CTFontRef font, const char *label, const char *text, int detail) {
    CFAttributedStringRef as = make_string(font, text);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    if (!line) { emit("line %s null\n", label); CFRelease(as); return; }
    CGFloat a = 0, d = 0, l = 0;
    CGFloat w = CTLineGetTypographicBounds(line, &a, &d, &l);
    emitd(detail, "line %s width=%.4f asc=%.4f desc=%.4f lead=%.4f\n", label, w, a, d, l);
    emit("tws %s %.4f\n", label, CTLineGetTrailingWhitespaceWidth(line));
    CFIndex gc = CTLineGetGlyphCount(line);
    emit("glyphcount %s %ld\n", label, (long)gc);
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    CFIndex rc = runs ? CFArrayGetCount(runs) : 0;
    emit("runcount %s %ld\n", label, (long)rc);
    for (CFIndex r = 0; r < rc && r < 3; r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
        CFIndex n = CTRunGetGlyphCount(run);
        CFRange sr = CTRunGetStringRange(run);
        CTRunStatus st = CTRunGetStatus(run);
        CGFloat ra = 0, rd = 0, rl = 0;
        double rw = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &ra, &rd, &rl);
        emit("rstatus %s %ld %u\n", label, (long)r, (unsigned)st);
        emitd(detail, "run %s %ld n=%ld range=%ld,%ld w=%.4f asc=%.4f desc=%.4f lead=%.4f\n",
              label, (long)r, (long)n, (long)sr.location, (long)sr.length, rw, ra, rd, rl);
        if (n > 0 && n < 64) {
            CGGlyph glyphs[64]; CGPoint pos[64]; CGSize adv[64]; CFIndex idx[64];
            CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs);
            CTRunGetPositions(run, CFRangeMake(0, 0), pos);
            CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
            CTRunGetStringIndices(run, CFRangeMake(0, 0), idx);
            if (detail) { emit("rglyph %s %ld", label, (long)r); for (CFIndex i = 0; i < n; i++) emit(" %u", glyphs[i]); emit("\n"); }
            if (detail) { emit("radv %s %ld", label, (long)r); for (CFIndex i = 0; i < n; i++) emit(" %.4f", adv[i].width); emit("\n"); }
            if (detail) { emit("rpos %s %ld", label, (long)r); for (CFIndex i = 0; i < n; i++) emit(" %.4f,%.4f", pos[i].x, pos[i].y); emit("\n"); }
            emit("ridx %s %ld", label, (long)r);
            for (CFIndex i = 0; i < n; i++) emit(" %ld", (long)idx[i]);
            emit("\n");
        }
        CGRect ib = CTRunGetImageBounds(run, NULL, CFRangeMake(0, 0));
        emit("info runib %s %ld %.4f %.4f %.4f %.4f\n", label, (long)r, ib.origin.x, ib.origin.y, ib.size.width, ib.size.height);
    }
    CGRect lib = CTLineGetImageBounds(line, NULL);
    emit("info lineib %s %.4f %.4f %.4f %.4f\n", label, lib.origin.x, lib.origin.y, lib.size.width, lib.size.height);
    CFIndex len = (CFIndex)CFStringGetLength(CFAttributedStringGetString(as));
    if (detail && len > 0 && len < 40) {
        emit("off %s", label);
        for (CFIndex i = 0; i <= len; i++) emit(" %.4f", CTLineGetOffsetForStringIndex(line, i, NULL));
        emit("\n");
    }
    CFRelease(line);
    CFRelease(as);
}

static int gated(const char *line) {
    static const char *keys[] = {"line ", "tws ", "glyphcount ", "runcount ", "rstatus ", "run ", "rglyph ", "radv ", "rpos ", "ridx ", "off "};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++)
        if (strncmp(line, keys[i], strlen(keys[i])) == 0) return 1;
    return 0;
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F36-CTPROBE cannot open %s\n", golden_path); return 2; }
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
        if (gated(pl) && gated(gl)) {
            total++;
            if (strcmp(pl, gl) == 0) { matches++; printf("MATCH %s\n", pl); }
            else printf("DIFF got[%s] want[%s]\n", pl, gl);
        }
        pl = pe + 1; gl = ge + 1;
    }
    printf("F36-CTPROBE matches=%d total=%d\n", matches, total);
    printf("F36-CTPROBE END\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: f36-ctprobe <font> [golden]\n"); return 2; }
    size_t flen = 0;
    void *fdata = xread(argv[1], &flen);
    if (!fdata) { fprintf(stderr, "f36-ctprobe: cannot read %s\n", argv[1]); return 2; }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, fdata, flen, NULL);
    CGFontRef cg = dp ? CGFontCreateWithDataProvider(dp) : NULL;
    if (dp) CGDataProviderRelease(dp);
    if (!cg) { fprintf(stderr, "f36-ctprobe: CGFontCreateWithDataProvider failed\n"); return 2; }
    CTFontRef font = CTFontCreateWithGraphicsFont(cg, 24, NULL, NULL);
    probe_string(font, "hello", "Hello, World! AVAGag", 1);
    probe_string(font, "trail", "Hello, World!   ", 1);
    probe_string(font, "spaces", "AV  Wa", 1);
    probe_string(font, "tab", "abc\tdef", 1);
    probe_string(font, "hebrew", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d", 0);
    CFRelease(font);
    CTFontRef font12 = CTFontCreateWithGraphicsFont(cg, 12, NULL, NULL);
    probe_string(font12, "tab12", "abc\tdef", 1);
    CFRelease(font12);
    CGFontRelease(cg);
    if (argc > 2) return compare(argv[2]);
    fwrite(outbuf, 1, outlen, stdout);
    printf("F36-CTPROBE END\n");
    return 0;
}
