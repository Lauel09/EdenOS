// SPDX-License-Identifier: MPL-2.0
// F122 host/guest differential probe for CoreText metrics: CTFont, CTLine,
// CTRun and CTTypesetter on registered Inter faces.
// Kerning and ligatures are disabled on every attributed string: OpenType
// shaping is a separate gap; this pins the metrics layer on nominal advances.
// Usage: F122-ctprobe <fontdir>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static const char *g_marker = "start";
static CGContextRef g_ctx = NULL;
#define MARK(name) (g_marker = (name))
#define GUARD(tag, ...) do { @try { __VA_ARGS__; } @catch (NSException *e) { \
    printf("EXC %s: %s\n", tag, [[e name] UTF8String]); } } while (0)
static void watchdog(int sig) {
    (void)sig;
    printf("WATCHDOG %s\n", g_marker);
    fflush(stdout);
    _exit(99);
}

static CTFontRef makeFont(const char *ps) {
    CFStringRef name = CFStringCreateWithCString(NULL, ps, kCFStringEncodingUTF8);
    CTFontRef f = CTFontCreateWithName(name, 17, NULL);
    CFRelease(name);
    return f;
}

static void fontMetrics(const char *tag, CTFontRef f, CGFloat size) {
    if (!f) { printf("%s: null\n", tag); return; }
    CTFontRef s = CTFontCreateCopyWithAttributes(f, size, NULL, NULL);
    CGRect bb = CTFontGetBoundingBox(s);
    printf("%s: asc=%.4f desc=%.4f lead=%.4f cap=%.4f x=%.4f ulp=%.4f ult=%.4f bb=%.4f,%.4f,%.4f,%.4f upem=%u\n",
           tag,
           CTFontGetAscent(s), CTFontGetDescent(s), CTFontGetLeading(s),
           CTFontGetCapHeight(s), CTFontGetXHeight(s),
           CTFontGetUnderlinePosition(s), CTFontGetUnderlineThickness(s),
           bb.origin.x, bb.origin.y, bb.size.width, bb.size.height,
           (unsigned)CTFontGetUnitsPerEm(s));
    CFRelease(s);
}

static void glyphMetrics(const char *tag, CTFontRef f, const char *utf8) {
    CFStringRef str = CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
    CFIndex n = CFStringGetLength(str);
    UniChar *chars = calloc((size_t)n, sizeof(UniChar));
    CFStringGetCharacters(str, CFRangeMake(0, n), chars);
    CGGlyph *glyphs = calloc((size_t)n, sizeof(CGGlyph));
    Boolean ok = CTFontGetGlyphsForCharacters(f, chars, glyphs, n);
    CGSize *adv = calloc((size_t)n, sizeof(CGSize));
    CGRect *rects = calloc((size_t)n, sizeof(CGRect));
    CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, glyphs, adv, n);
    CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationHorizontal, glyphs, rects, n);
    printf("%s: ok=%d n=%ld", tag, (int)ok, (long)n);
    for (CFIndex i = 0; i < n; i++)
        printf(" g%u=%.2fx%.2f@%.2f,%.2f,%.2f,%.2f", (unsigned)glyphs[i],
               adv[i].width, adv[i].height,
               rects[i].origin.x, rects[i].origin.y, rects[i].size.width, rects[i].size.height);
    printf("\n");
    free(chars); free(glyphs); free(adv); free(rects);
    CFRelease(str);
}

static CFAttributedStringRef attrString(CFStringRef text, CTFontRef font) {
    int zero = 0;
    CFNumberRef z = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFStringRef keys[] = { kCTFontAttributeName, kCTKernAttributeName, kCTLigatureAttributeName };
    CFTypeRef vals[] = { font, z, z };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 3,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CFRelease(attrs);
    CFRelease(z);
    return as;
}

static CFAttributedStringRef mixedString(CTFontRef f1, CTFontRef f2, CFStringRef s1, CFStringRef s2) {
    int zero = 0;
    CFNumberRef z = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFMutableAttributedStringRef as = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(as, CFRangeMake(0, 0), s1);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, CFAttributedStringGetLength(as)), kCTFontAttributeName, f1);
    CFIndex off = CFAttributedStringGetLength(as);
    CFAttributedStringReplaceString(as, CFRangeMake(off, 0), s2);
    CFAttributedStringSetAttribute(as, CFRangeMake(off, CFAttributedStringGetLength(as) - off), kCTFontAttributeName, f2);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, CFAttributedStringGetLength(as)), kCTKernAttributeName, z);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, CFAttributedStringGetLength(as)), kCTLigatureAttributeName, z);
    CFRelease(z);
    return (CFAttributedStringRef)as;
}

static void lineMetrics(const char *tag, CTLineRef line) {
    if (!line) { printf("%s: null\n", tag); return; }
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CGRect img = CTLineGetImageBounds(line, g_ctx);
    CGRect b0 = CTLineGetBoundsWithOptions(line, 0);
    CGRect bg = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds);
    CGRect bo = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseOpticalBounds);
    CFRange r = CTLineGetStringRange(line);
    printf("%s: w=%.4f asc=%.4f desc=%.4f lead=%.4f glyphs=%ld runs=%ld range=%ld,%ld trail=%.4f\n",
           tag, w, asc, desc, lead, (long)CTLineGetGlyphCount(line),
           (long)CFArrayGetCount(CTLineGetGlyphRuns(line)),
           (long)r.location, (long)r.length, CTLineGetTrailingWhitespaceWidth(line));
    printf("%s.img: %.4f,%.4f,%.4f,%.4f\n", tag, img.origin.x, img.origin.y, img.size.width, img.size.height);
    printf("%s.b0: %.4f,%.4f,%.4f,%.4f\n", tag, b0.origin.x, b0.origin.y, b0.size.width, b0.size.height);
    printf("%s.bg: %.4f,%.4f,%.4f,%.4f\n", tag, bg.origin.x, bg.origin.y, bg.size.width, bg.size.height);
    printf("%s.bo: %.4f,%.4f,%.4f,%.4f\n", tag, bo.origin.x, bo.origin.y, bo.size.width, bo.size.height);
}

static void lineIndexes(const char *tag, CTLineRef line, CFIndex len) {
    printf("%s.off:", tag);
    for (CFIndex i = 0; i <= len; i++) printf(" %ld=%.2f", (long)i, CTLineGetOffsetForStringIndex(line, i, NULL));
    printf("\n");
    printf("%s.idx:", tag);
    double xs[] = { 0, 1, 10, 50, 200 };
    for (unsigned i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
        CFIndex idx = 0;
        double sec = 0;
        idx = CTLineGetStringIndexForPosition(line, CGPointMake(xs[i], 0));
        printf(" %.0f=%ld", xs[i], (long)idx);
        (void)sec;
    }
    printf("\n");
    printf("%s.pen: left=%.4f right=%.4f\n", tag,
           CTLineGetPenOffsetForFlush(line, 0, 300), CTLineGetPenOffsetForFlush(line, 1, 300));
}

static void runMetrics(const char *tag, CTLineRef line) {
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    CFIndex n = runs ? CFArrayGetCount(runs) : 0;
    printf("%s.runs=%ld\n", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CGFloat asc, desc, lead;
        double w = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &asc, &desc, &lead);
        CFIndex gc = CTRunGetGlyphCount(run);
        CFRange sr = CTRunGetStringRange(run);
        CGGlyph *glyphs = calloc((size_t)gc, sizeof(CGGlyph));
        CGPoint *pos = calloc((size_t)gc, sizeof(CGPoint));
        CGSize *adv = calloc((size_t)gc, sizeof(CGSize));
        CFIndex *si = calloc((size_t)gc, sizeof(CFIndex));
        CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs);
        CTRunGetPositions(run, CFRangeMake(0, 0), pos);
        CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
        CTRunGetStringIndices(run, CFRangeMake(0, 0), si);
        printf("%s.run%ld: gc=%ld sr=%ld,%ld w=%.4f asc=%.4f desc=%.4f lead=%.4f status=%u\n",
               tag, (long)i, (long)gc, (long)sr.location, (long)sr.length, w, asc, desc, lead,
               (unsigned)CTRunGetStatus(run));
        printf("%s.run%ld.glyphs:", tag, (long)i);
        for (CFIndex j = 0; j < gc; j++)
            printf(" %u@%.2f,%.2f+%.2f,%ld", (unsigned)glyphs[j], pos[j].x, pos[j].y, adv[j].width, (long)si[j]);
        printf("\n");
        free(glyphs); free(pos); free(adv); free(si);
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    signal(SIGALRM, watchdog);
    alarm(20);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    g_ctx = CGBitmapContextCreate(calloc(1, 1024 * 1024 * 4), 1024, 1024, 8, 4096, cs, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    const char *files[] = { "Inter-Regular.ttf", "Inter-Bold.ttf" };
    int registered = 0;
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        NSString *p = [dir stringByAppendingPathComponent:[NSString stringWithUTF8String:files[i]]];
        if (CTFontManagerRegisterFontsForURL((CFURLRef)[NSURL fileURLWithPath:p], kCTFontManagerScopeProcess, NULL)) registered++;
    }
    printf("reg-count: %d\n", registered);

    CTFontRef reg = makeFont("Inter-Regular");
    CTFontRef bold = makeFont("Inter-Bold");
    CFStringRef rn = reg ? CTFontCopyPostScriptName(reg) : NULL;
    char rbuf[64] = "";
    if (rn) { CFStringGetCString(rn, rbuf, sizeof(rbuf), kCFStringEncodingUTF8); CFRelease(rn); }
    printf("resolved: %s\n", reg ? rbuf : "(null)");

    MARK("font-metrics");
    fontMetrics("fm12", reg, 12);
    fontMetrics("fm17", reg, 17);
    fontMetrics("fm100", reg, 100);
    fontMetrics("fb17", bold, 17);

    MARK("glyph-metrics");
    GUARD("glyph-metrics", glyphMetrics("gm17", reg, "Hello AVW"); glyphMetrics("gmb17", bold, "To j"));

    CFStringRef text = CFSTR("Hello, World!");
    CFAttributedStringRef as = NULL;
    CTLineRef line = NULL;

    MARK("line-basic");
    GUARD("line-basic", as = attrString(text, reg); line = CTLineCreateWithAttributedString(as);
          lineMetrics("l17", line); lineIndexes("l17", line, CFStringGetLength(text)));

    MARK("line-space");
    GUARD("line-space", CFStringRef spaced = CFSTR("Hello, World!   ");
          CFAttributedStringRef as2 = attrString(spaced, reg);
          CTLineRef line2 = CTLineCreateWithAttributedString(as2);
          lineMetrics("ls", line2); lineIndexes("ls", line2, CFStringGetLength(spaced)));

    MARK("line-empty");
    GUARD("line-empty", CFAttributedStringRef ase = attrString(CFSTR(""), reg);
          CTLineRef linee = CTLineCreateWithAttributedString(ase);
          lineMetrics("le", linee));

    MARK("line-mixed");
    GUARD("line-mixed", CFAttributedStringRef asMixed = mixedString(reg, bold, CFSTR("Hello"), CFSTR(" World"));
          CTLineRef linem = CTLineCreateWithAttributedString(asMixed);
          lineMetrics("lm", linem); runMetrics("lm", linem));

    MARK("runs");
    if (line) GUARD("runs", runMetrics("l17", line));

    MARK("typesetter");
    GUARD("typesetter", CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
          double widths[] = { 0, 10, 25, 50, 100, 1000 };
          printf("ts.break:");
          for (unsigned i = 0; i < sizeof(widths) / sizeof(widths[0]); i++)
              printf(" %.0f=%ld", widths[i], (long)CTTypesetterSuggestLineBreak(ts, 0, widths[i]));
          printf("\n");
          printf("ts.cluster: 50=%ld 100=%ld\n",
                 (long)CTTypesetterSuggestClusterBreak(ts, 0, 50),
                 (long)CTTypesetterSuggestClusterBreak(ts, 0, 100));
          CTLineRef tl = CTTypesetterCreateLine(ts, CFRangeMake(0, 6));
          lineMetrics("tsl", tl));

    MARK("framesetter");
    GUARD("framesetter", CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
          CGSize s1 = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(100, 1000), NULL);
          CGSize s2 = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 5), NULL, CGSizeMake(20, 1000), NULL);
          printf("fs: %.4f,%.4f %.4f,%.4f\n", s1.width, s1.height, s2.width, s2.height));

    printf("done\n");
    fflush(stdout);
    [pool release];
    return 0;
}
