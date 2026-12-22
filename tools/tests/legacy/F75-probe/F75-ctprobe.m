// SPDX-License-Identifier: MPL-2.0
// F75 host/guest differential probe for CoreText breadth 5:
// supported languages, line bounds language extents, ruby annotation API and
// line metrics, run delegate metrics in line layout, frame progression.
// Usage: F75-ctprobe <text.ttf> <serif.ttf> <mono.ttf> <collection.ttc>
// Prints one stable golden line per check.
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <unistd.h>

static const char *g_marker = "start";
static const char *g_textPath = NULL;
#define MARK(name) (g_marker = (name))

static void watchdog(int sig) {
    (void)sig;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}

static void P(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static void PS(const char *key, CFStringRef s) {
    if (s == NULL) { P("%s: (null)", key); return; }
    char buf[2048];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) strcpy(buf, "?");
    P("%s: %s", key, buf);
}

// ---- fonts ----

static CTFontRef fontFromDataAtSize(NSData *data, CGFloat size) {
    if (data == nil) return NULL;
    CTFontDescriptorRef desc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)data);
    if (desc == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(desc, size, NULL);
    CFRelease(desc);
    return font;
}

static CTFontRef fontFromFile(NSString *path) {
    return fontFromDataAtSize([NSData dataWithContentsOfFile:path], 12.0);
}

static CFMutableAttributedStringRef attrString(NSString *s, CTFontRef font) {
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    if (mas == NULL) return NULL;
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), (CFStringRef)s);
    if (font) CFAttributedStringSetAttribute(mas, CFRangeMake(0, [s length]), kCTFontAttributeName, font);
    return mas;
}

static CTLineRef lineFor(NSString *s, CTFontRef font, CFStringRef attr, CFTypeRef value, CFRange range) {
    CFMutableAttributedStringRef mas = attrString(s, font);
    if (mas && attr && value) CFAttributedStringSetAttribute(mas, range, attr, value);
    if (mas == NULL) return NULL;
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    CFRelease(mas);
    return line;
}

static void PMetrics(const char *key, CTLineRef line) {
    if (line == NULL) { P("%s: (null)", key); return; }
    CGFloat a = -1, d = -1, l = -1;
    CGFloat w = CTLineGetTypographicBounds(line, &a, &d, &l);
    P("%s: %.6g %.6g %.6g %.6g", key, (double)w, (double)a, (double)d, (double)l);
}

static void PBounds(const char *key, CTLineRef line, CTLineBoundsOptions opts) {
    if (line == NULL) { P("%s: (null)", key); return; }
    CGRect r = CTLineGetBoundsWithOptions(line, opts);
    P("%s: %.6g %.6g %.6g %.6g", key, (double)r.origin.x, (double)r.origin.y, (double)r.size.width, (double)r.size.height);
}

// ---- run delegate ----

static CGFloat gRdAscent, gRdDescent, gRdWidth;
static CGFloat rdAscent(void *refCon) { (void)refCon; return gRdAscent; }
static CGFloat rdDescent(void *refCon) { (void)refCon; return gRdDescent; }
static CGFloat rdWidth(void *refCon) { (void)refCon; return gRdWidth; }

static CTRunDelegateRef makeDelegate(CGFloat asc, CGFloat desc, CGFloat width) {
    gRdAscent = asc; gRdDescent = desc; gRdWidth = width;
    CTRunDelegateCallbacks cb;
    memset(&cb, 0, sizeof(cb));
    cb.version = kCTRunDelegateVersion1;
    cb.getAscent = rdAscent;
    cb.getDescent = rdDescent;
    cb.getWidth = rdWidth;
    return CTRunDelegateCreate(&cb, NULL);
}

static void PRuns(const char *prefix, CTLineRef line) {
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    CFIndex rc = runs ? CFArrayGetCount(runs) : 0;
    P("%s-run-count: %ld", prefix, (long)rc);
    for (CFIndex i = 0; i < rc; i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CFRange rr = CTRunGetStringRange(run);
        CGFloat a = 0, d = 0, l = 0;
        double w = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &a, &d, &l);
        CGPoint pos = CGPointMake(-1, -1);
        CTRunGetPositions(run, CFRangeMake(0, 1), &pos);
        P("%s-run-%ld: range=%ld,%ld glyphs=%ld width=%.6g asc=%.6g desc=%.6g lead=%.6g pos=%.6g", prefix, (long)i,
            (long)rr.location, (long)rr.length, (long)CTRunGetGlyphCount(run), w, (double)a, (double)d, (double)l, (double)pos.x);
    }
}

static void PRunDelegates(void) {
    CTFontRef font = fontFromFile([NSString stringWithUTF8String:g_textPath]);
    if (font == NULL) { P("rd-font: (null)"); return; }
    CTRunDelegateRef del = makeDelegate(20, 5, 30);
    CFMutableAttributedStringRef mas = attrString(@"aXb", font);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTRunDelegateAttributeName, del);
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    PMetrics("rd-line", line);
    P("rd-glyph-count: %ld", (long)CTLineGetGlyphCount(line));
    PRuns("rd", line);
    if (line) CFRelease(line);
    CFRelease(mas);

    mas = attrString(@"aXYZb", font);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 3), kCTRunDelegateAttributeName, del);
    line = CTLineCreateWithAttributedString(mas);
    PMetrics("rd-range-line", line);
    PRuns("rdrange", line);
    if (line) CFRelease(line);
    CFRelease(mas);

    // delegate with a zero-width callback result
    CTRunDelegateRef zero = makeDelegate(0, 0, 0);
    mas = attrString(@"aXb", font);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTRunDelegateAttributeName, zero);
    line = CTLineCreateWithAttributedString(mas);
    PMetrics("rd-zero-line", line);
    if (line) CFRelease(line);
    CFRelease(mas);
    CFRelease(zero);

    // typesetter break respects the delegate width
    CFAttributedStringRef plain = attrString(@"aaaaaaaaaaXbbbb", font);
    CFMutableAttributedStringRef mut = CFAttributedStringCreateMutableCopy(NULL, 0, plain);
    CFAttributedStringSetAttribute(mut, CFRangeMake(10, 1), kCTRunDelegateAttributeName, del);
    CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(mut);
    P("rd-break-100: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 100.0));
    CFRelease(ts);
    CFRelease(mut);
    CFRelease(plain);
    CFRelease(del);
    CFRelease(font);
}

// ---- ruby annotation ----

static void PRubyAPI(void) {
    CFStringRef texts[kCTRubyPositionCount];
    texts[0] = CFSTR("rb");
    texts[1] = CFSTR("ra");
    texts[2] = NULL;
    texts[3] = CFSTR("ri");
    CTRubyAnnotationRef ruby = CTRubyAnnotationCreate(kCTRubyAlignmentCenter, kCTRubyOverhangEnd, 0.5, texts);
    P("ruby-nonnull: %d", ruby != NULL);
    P("ruby-typeid-nonzero: %d", CTRubyAnnotationGetTypeID() != 0);
    P("ruby-align: %u", (unsigned)CTRubyAnnotationGetAlignment(ruby));
    P("ruby-overhang: %u", (unsigned)CTRubyAnnotationGetOverhang(ruby));
    P("ruby-sizefactor: %.6g", (double)CTRubyAnnotationGetSizeFactor(ruby));
    for (unsigned i = 0; i < kCTRubyPositionCount; i++) {
        char key[64];
        snprintf(key, sizeof(key), "ruby-text-%u", i);
        PS(key, CTRubyAnnotationGetTextForPosition(ruby, (CTRubyPosition)i));
    }
    P("ruby-text-invalid: %d", CTRubyAnnotationGetTextForPosition(ruby, (CTRubyPosition)4) == NULL);
    CTRubyAnnotationRef copy = CTRubyAnnotationCreateCopy(ruby);
    P("ruby-copy-nonnull: %d", copy != NULL);
    P("ruby-copy-align: %u", (unsigned)CTRubyAnnotationGetAlignment(copy));
    PS("ruby-copy-text-3", CTRubyAnnotationGetTextForPosition(copy, kCTRubyPositionInline));
    if (copy) CFRelease(copy);
    CFRelease(ruby);

    CTRubyAnnotationRef invalid = CTRubyAnnotationCreate(kCTRubyAlignmentInvalid, kCTRubyOverhangInvalid, 1.25, texts);
    P("ruby-invalid-align: %u", (unsigned)CTRubyAnnotationGetAlignment(invalid));
    P("ruby-invalid-overhang: %u", (unsigned)CTRubyAnnotationGetOverhang(invalid));
    P("ruby-invalid-sizefactor: %.6g", (double)CTRubyAnnotationGetSizeFactor(invalid));
    if (invalid) CFRelease(invalid);

    NSDictionary *attrs = [NSDictionary dictionaryWithObject:[NSNumber numberWithDouble:0.6]
                                                      forKey:(id)kCTRubyAnnotationSizeFactorAttributeName];
    CTRubyAnnotationRef created = CTRubyAnnotationCreateWithAttributes(kCTRubyAlignmentStart, kCTRubyOverhangNone,
        kCTRubyPositionAfter, CFSTR("xy"), (CFDictionaryRef)attrs);
    P("ruby-attrs-nonnull: %d", created != NULL);
    P("ruby-attrs-align: %u", (unsigned)CTRubyAnnotationGetAlignment(created));
    P("ruby-attrs-overhang: %u", (unsigned)CTRubyAnnotationGetOverhang(created));
    P("ruby-attrs-sizefactor: %.6g", (double)CTRubyAnnotationGetSizeFactor(created));
    PS("ruby-attrs-text-after", CTRubyAnnotationGetTextForPosition(created, kCTRubyPositionAfter));
    PS("ruby-attrs-text-before", CTRubyAnnotationGetTextForPosition(created, kCTRubyPositionBefore));
    if (created) CFRelease(created);

    PS("ruby-attr-size-factor", kCTRubyAnnotationSizeFactorAttributeName);
    PS("ruby-attr-scale-to-fit", kCTRubyAnnotationScaleToFitAttributeName);
}

static void PRubyLine(CTFontRef font, CTFontRef mono) {
    if (font == NULL) { P("rl-font: (null)"); return; }
    CFStringRef texts[kCTRubyPositionCount] = { CFSTR("RU"), NULL, NULL, NULL };
    CTRubyAnnotationRef ruby = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 0.5, texts);
    NSString *s = @"abc";
    CTLineRef line = lineFor(s, font, NULL, NULL, CFRangeMake(0, 0));
    PMetrics("rl-plain", line);
    PBounds("rl-plain-bounds", line, 0);
    PBounds("rl-plain-lang", line, kCTLineBoundsIncludeLanguageExtents);
    if (line) CFRelease(line);

    line = lineFor(s, font, kCTRubyAnnotationAttributeName, ruby, CFRangeMake(1, 1));
    PMetrics("rl-before", line);
    PBounds("rl-before-bounds", line, 0);
    PBounds("rl-before-lang", line, kCTLineBoundsIncludeLanguageExtents);
    P("rl-before-glyphs: %ld", (long)CTLineGetGlyphCount(line));
    PRuns("rl", line);
    if (line) CFRelease(line);

    CFStringRef texts2[kCTRubyPositionCount] = { NULL, CFSTR("RA"), NULL, NULL };
    CTRubyAnnotationRef rubyAfter = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 0.5, texts2);
    line = lineFor(s, font, kCTRubyAnnotationAttributeName, rubyAfter, CFRangeMake(1, 1));
    PMetrics("rl-after", line);
    if (line) CFRelease(line);
    CFRelease(rubyAfter);

    CFStringRef texts3[kCTRubyPositionCount] = { CFSTR("RU"), NULL, NULL, NULL };
    CTRubyAnnotationRef rubyFull = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 1.0, texts3);
    line = lineFor(s, font, kCTRubyAnnotationAttributeName, rubyFull, CFRangeMake(0, 3));
    PMetrics("rl-full", line);
    if (line) CFRelease(line);
    CFRelease(rubyFull);

    NSDictionary *fontAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
        (id)mono, (id)kCTFontAttributeName,
        [NSNumber numberWithDouble:0.4], (id)kCTRubyAnnotationSizeFactorAttributeName, nil];
    CTRubyAnnotationRef rubyMono = CTRubyAnnotationCreateWithAttributes(kCTRubyAlignmentAuto, kCTRubyOverhangAuto,
        kCTRubyPositionBefore, CFSTR("M"), (CFDictionaryRef)fontAttrs);
    line = lineFor(s, font, kCTRubyAnnotationAttributeName, rubyMono, CFRangeMake(1, 1));
    PMetrics("rl-mono", line);
    if (line) CFRelease(line);
    CFRelease(rubyMono);

    CFStringRef texts4[kCTRubyPositionCount] = { NULL, NULL, NULL, CFSTR("RIN") };
    CTRubyAnnotationRef rubyInline = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 0.5, texts4);
    line = lineFor(s, font, kCTRubyAnnotationAttributeName, rubyInline, CFRangeMake(1, 1));
    PMetrics("rl-inline", line);
    if (line) CFRelease(line);
    CFRelease(rubyInline);
    CFRelease(ruby);
}

// ---- frame progression ----

static void PProgression(CTFramesetterRef fs, const char *prefix, CTFrameProgression prog) {
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedInt:prog]
                                                     forKey:(id)kCTFrameProgressionAttributeName];
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddRect(path, NULL, CGRectMake(0, 0, 120, 80));
    CTFrameRef frame = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, (CFDictionaryRef)attrs);
    char key[128];
    if (frame == NULL) { P("%s: (null)", prefix); CGPathRelease(path); return; }
    CFArrayRef lines = CTFrameGetLines(frame);
    CFIndex n = lines ? CFArrayGetCount(lines) : 0;
    P("%s-lines: %ld", prefix, (long)n);
    CGPoint origins[16];
    CFIndex m = n > 16 ? 16 : n;
    CTFrameGetLineOrigins(frame, CFRangeMake(0, m), origins);
    for (CFIndex i = 0; i < m; i++)
        P("%s-origin-%ld: %.6g %.6g", prefix, (long)i, (double)origins[i].x, (double)origins[i].y);
    CFRange vr = CTFrameGetVisibleStringRange(frame);
    P("%s-visible: %ld %ld", prefix, (long)vr.location, (long)vr.length);
    CFRelease(frame);
    CGPathRelease(path);

    CFRange fit = CFRangeMake(-1, -1);
    CGSize size = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), (CFDictionaryRef)attrs, CGSizeMake(120, 1000), &fit);
    P("%s-suggest: %.6g %.6g %ld %ld", prefix, (double)size.width, (double)size.height, (long)fit.location, (long)fit.length);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (argc < 5) {
        fprintf(stderr, "usage: %s text.ttf serif.ttf mono.ttf collection.ttc\n", argv[0]);
        return 2;
    }
    NSString *textPath = [NSString stringWithUTF8String:argv[1]];
    NSString *serifPath = [NSString stringWithUTF8String:argv[2]];
    NSString *monoPath = [NSString stringWithUTF8String:argv[3]];
    NSString *collPath = [NSString stringWithUTF8String:argv[4]];

    P("F75-PROBE");
    signal(SIGALRM, watchdog);
    alarm(20);

    const char *section = "languages";
    @try {
        CTFontRef text = fontFromFile(textPath);
        CTFontRef serif = fontFromFile(serifPath);
        CTFontRef mono = fontFromFile(monoPath);
        CTFontRef coll = fontFromFile(collPath);
        (void)text; (void)serif; (void)mono; (void)coll;

        section = "bounds";
        MARK("bounds");
        NSString *samples[] = { @"Hello", @"(123)", @"\u0391\u0392\u0393", @"\u041f\u0440\u0438\u0432\u0435\u0442" };
        const char *names[] = { "latin", "punct", "greek", "cyrillic" };
        for (unsigned i = 0; i < 4; i++) {
            CTLineRef line = lineFor(samples[i], text, NULL, NULL, CFRangeMake(0, 0));
            char key[128];
            snprintf(key, sizeof(key), "lb-%s-plain", names[i]);
            PBounds(key, line, 0);
            snprintf(key, sizeof(key), "lb-%s-lang", names[i]);
            PBounds(key, line, kCTLineBoundsIncludeLanguageExtents);
            snprintf(key, sizeof(key), "lb-%s-lang-nolead", names[i]);
            PBounds(key, line, kCTLineBoundsIncludeLanguageExtents | kCTLineBoundsExcludeTypographicLeading);
            snprintf(key, sizeof(key), "lb-%s-glyph-eq-lang", names[i]);
            {
                CGRect g = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds);
                CGRect gl = CTLineGetBoundsWithOptions(line, kCTLineBoundsIncludeLanguageExtents | kCTLineBoundsUseGlyphPathBounds);
                P("%s: %d", key, CGRectEqualToRect(g, gl));
            }
            if (line) CFRelease(line);
        }
        {
            CTLineRef line = lineFor(@"Hello", text, NULL, NULL, CFRangeMake(0, 0));
            PBounds("lb-second-plain", line, 0);
            PBounds("lb-second-lang", line, kCTLineBoundsIncludeLanguageExtents);
            if (line) CFRelease(line);
        }

        section = "ruby-api";
        MARK("ruby-api");
        PRubyAPI();

        section = "ruby-line";
        MARK("ruby-line");
        PRubyLine(text, mono);

        section = "run-delegate";
        MARK("run-delegate");
        g_textPath = argv[1];
        PRunDelegates();

        section = "progression";
        MARK("progression");
        {
            CTFontRef font = fontFromFile(textPath);
            CFAttributedStringRef as = attrString(@"i i i i i i i i i i i i i i i i i i i i i i i i", font);
            CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
            PProgression(fs, "prog-tb", kCTFrameProgressionTopToBottom);
            PProgression(fs, "prog-rtl", kCTFrameProgressionRightToLeft);
            PProgression(fs, "prog-ltr", kCTFrameProgressionLeftToRight);
            CFRelease(fs);
            CFRelease(as);
            CFRelease(font);
        }

        if (coll) CFRelease(coll);
        if (mono) CFRelease(mono);
        if (serif) CFRelease(serif);
        if (text) CFRelease(text);
    } @catch (NSException *e) {
        P("EXC section=%s class=%s reason=%s", section, [[e name] UTF8String], [[e reason] UTF8String]);
    }

    [pool drain];
    return 0;
}
