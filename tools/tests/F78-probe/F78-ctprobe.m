// SPDX-License-Identifier: MPL-2.0
// F78 host/guest differential probe for CoreText breadth 6: supported
// languages, line bounds, ruby annotations, frame progression, run details,
// typesetter offsets, truncation, justification, tab stops, paragraph style
// round-trips, font matching/collections and feature copies.
// Usage: F78-ctprobe <text.ttf> <serif.ttf> <mono.ttf> <collection.ttc>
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

    // inter-character: width is the ruby font's box width, independent of the
    // annotation text and of the range length.
    const char *icTexts[] = { "X", "XX", "" };
    for (unsigned i = 0; i < 3; i++) {
        CFStringRef t[kCTRubyPositionCount] = { NULL, NULL, CFSTR("IC"), NULL };
        t[2] = CFStringCreateWithCString(NULL, icTexts[i], kCFStringEncodingUTF8);
        CTRubyAnnotationRef ic = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 1.0, t);
        CFRelease(t[2]);
        line = lineFor(s, font, kCTRubyAnnotationAttributeName, ic, CFRangeMake(1, 1));
        char key[64];
        snprintf(key, sizeof(key), "rl-ic-%u", i);
        PMetrics(key, line);
        if (line) CFRelease(line);
        CFRelease(ic);
    }
    {
        CFStringRef t[kCTRubyPositionCount] = { NULL, NULL, CFSTR("IC"), NULL };
        CTRubyAnnotationRef ic = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 0.5, t);
        line = lineFor(s, font, kCTRubyAnnotationAttributeName, ic, CFRangeMake(1, 1));
        PMetrics("rl-ic-half", line);
        if (line) CFRelease(line);
        CFRelease(ic);
    }
    {
        NSDictionary *icAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
            (id)mono, (id)kCTFontAttributeName,
            [NSNumber numberWithDouble:0.4], (id)kCTRubyAnnotationSizeFactorAttributeName, nil];
        CTRubyAnnotationRef icMono = CTRubyAnnotationCreateWithAttributes(kCTRubyAlignmentAuto, kCTRubyOverhangAuto,
            kCTRubyPositionInterCharacter, CFSTR("M"), (CFDictionaryRef)icAttrs);
        line = lineFor(s, font, kCTRubyAnnotationAttributeName, icMono, CFRangeMake(1, 1));
        PMetrics("rl-ic-mono", line);
        if (line) CFRelease(line);
        CFRelease(icMono);
    }
    {
        CFStringRef t[kCTRubyPositionCount] = { NULL, NULL, CFSTR("IC"), NULL };
        CTRubyAnnotationRef ic = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 1.0, t);
        CFMutableAttributedStringRef mas = attrString(@"abcd", font);
        CFAttributedStringSetAttribute(mas, CFRangeMake(0, 1), kCTRubyAnnotationAttributeName, ic);
        CFAttributedStringSetAttribute(mas, CFRangeMake(2, 1), kCTRubyAnnotationAttributeName, ic);
        line = CTLineCreateWithAttributedString(mas);
        PMetrics("rl-ic-two", line);
        if (line) CFRelease(line);
        CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTRubyAnnotationAttributeName, ic);
        line = CTLineCreateWithAttributedString(mas);
        PMetrics("rl-ic-adjacent", line);
        if (line) CFRelease(line);
        CFRelease(mas);
        CFRelease(ic);
    }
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

// ---- run details: status, string indices, advances, text matrix ----

static void PRunDetail(const char *prefix, CTLineRef line, BOOL full) {
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    CFIndex rc = runs ? CFArrayGetCount(runs) : 0;
    P("%s-run-count: %ld", prefix, (long)rc);
    for (CFIndex i = 0; i < rc; i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CFRange rr = CTRunGetStringRange(run);
        CFIndex gc = (CFIndex)CTRunGetGlyphCount(run);
        CTRunStatus st = CTRunGetStatus(run);
        CFIndex firstIdx = -1, lastIdx = -1;
        CGPoint firstPos = CGPointMake(-1, -1);
        CGSize firstAdv = CGSizeMake(-1, -1);
        if (gc > 0) {
            CTRunGetStringIndices(run, CFRangeMake(0, 1), &firstIdx);
            CTRunGetStringIndices(run, CFRangeMake(gc - 1, 1), &lastIdx);
            CTRunGetPositions(run, CFRangeMake(0, 1), &firstPos);
            CTRunGetAdvances(run, CFRangeMake(0, 1), &firstAdv);
        }
        CGAffineTransform m = CTRunGetTextMatrix(run);
        if (full)
            P("%s-run-%ld: range=%ld,%ld glyphs=%ld status=%u idx=%ld..%ld pos=%.6g adv=%.6g matrix=%.3g,%.3g,%.3g,%.3g,%.3g,%.3g",
              prefix, (long)i, (long)rr.location, (long)rr.length, (long)gc, (unsigned)st,
              (long)firstIdx, (long)lastIdx, (double)firstPos.x, (double)firstAdv.width,
              (double)m.a, (double)m.b, (double)m.c, (double)m.d, (double)m.tx, (double)m.ty);
        else
            P("%s-run-%ld: range=%ld,%ld glyphs=%ld status=%u idx=%ld..%ld matrix=%.3g,%.3g,%.3g,%.3g,%.3g,%.3g",
              prefix, (long)i, (long)rr.location, (long)rr.length, (long)gc, (unsigned)st,
              (long)firstIdx, (long)lastIdx,
              (double)m.a, (double)m.b, (double)m.c, (double)m.d, (double)m.tx, (double)m.ty);
    }
}

static void PMultiFont(CTFontRef text, CTFontRef serif, CTFontRef mono) {
    if (text == NULL || serif == NULL || mono == NULL) { P("mf-fonts: (null)"); return; }
    CFMutableAttributedStringRef mas = attrString(@"abc", text);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTFontAttributeName, serif);
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    PMetrics("mf2-line", line);
    PRunDetail("mf2", line, YES);
    if (line) CFRelease(line);
    CFAttributedStringSetAttribute(mas, CFRangeMake(2, 1), kCTFontAttributeName, mono);
    line = CTLineCreateWithAttributedString(mas);
    PMetrics("mf3-line", line);
    PRunDetail("mf3", line, YES);
    if (line) CFRelease(line);
    CFRelease(mas);
}

/* RTL text is left out: Inter has no Hebrew, so the host substitutes from
   Apple's cascade while the guest image has no fallback font at all; run
   splits and advances can never agree. See Docs/compat/F78.md. */
static void PBidi(CTFontRef text, CTFontRef serif) {
    (void)serif;
    if (text == NULL) { P("bidi-fonts: (null)"); return; }
    CFMutableAttributedStringRef mas = attrString(@"a b c", text);
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    P("bidi-ltr-spaces-glyphs: %ld", (long)CTLineGetGlyphCount(line));
    PRunDetail("bidi-ltr-spaces", line, NO);
    if (line) CFRelease(line);
    CFRelease(mas);
}

static void PLanguages(CTFontRef text, CTFontRef mono) {
    CTFontRef fonts[2] = { text, mono };
    const char *names[2] = { "text", "mono" };
    for (int i = 0; i < 2; i++) {
        if (fonts[i] == NULL) { P("lang-%s: (null)", names[i]); continue; }
        CFArrayRef langs = CTFontCopySupportedLanguages(fonts[i]);
        CFIndex n = langs ? CFArrayGetCount(langs) : -1;
        bool hasEn = false, hasJa = false;
        for (CFIndex j = 0; langs && j < n; j++) {
            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(langs, j);
            if (CFEqual(s, CFSTR("en"))) hasEn = true;
            if (CFEqual(s, CFSTR("ja"))) hasJa = true;
        }
        P("lang-%s: nonempty=%d hasEn=%d hasJa=%d", names[i], n > 0, hasEn, hasJa);
        if (langs) CFRelease(langs);
    }
}

// ---- typesetter offsets ----

static void PTypesetter(CTFontRef font) {
    if (font == NULL) { P("ts-font: (null)"); return; }
    NSString *s = @"aaaa bbbb cccc";
    CFAttributedStringRef as = attrString(s, font);
    CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
    P("ts-break-20: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 20));
    P("ts-break-20-off10: %ld", (long)CTTypesetterSuggestLineBreakWithOffset(ts, 0, 20, 10));
    P("ts-break-20-off20: %ld", (long)CTTypesetterSuggestLineBreakWithOffset(ts, 0, 20, 20));
    P("ts-break-60: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 60));
    P("ts-break-60-off10: %ld", (long)CTTypesetterSuggestLineBreakWithOffset(ts, 0, 60, 10));
    P("ts-break-5-from3: %ld", (long)CTTypesetterSuggestLineBreak(ts, 3, 20));
    P("ts-break-5-from3-off7: %ld", (long)CTTypesetterSuggestLineBreakWithOffset(ts, 3, 20, 7));
    P("ts-cluster-20: %ld", (long)CTTypesetterSuggestClusterBreak(ts, 0, 20));
    P("ts-cluster-20-off10: %ld", (long)CTTypesetterSuggestClusterBreakWithOffset(ts, 0, 20, 10));
    CTLineRef l0 = CTTypesetterCreateLine(ts, CFRangeMake(0, 10));
    CTLineRef l10 = CTTypesetterCreateLineWithOffset(ts, CFRangeMake(0, 10), 10);
    PMetrics("ts-line-0", l0);
    PMetrics("ts-line-10", l10);
    for (int i = 0; i < 3; i++) {
        double fl = i * 0.5;
        P("ts-pen-0-%d: %.6g", i, (double)CTLineGetPenOffsetForFlush(l0, fl, 100));
        P("ts-pen-10-%d: %.6g", i, (double)CTLineGetPenOffsetForFlush(l10, fl, 100));
    }
    CGFloat sec = -1;
    P("ts-idx-0-3: %.6g", (double)CTLineGetOffsetForStringIndex(l0, 3, NULL));
    P("ts-idx-10-3: %.6g", (double)CTLineGetOffsetForStringIndex(l10, 3, &sec));
    P("ts-idx-10-3-sec: %.6g", (double)sec);
    P("ts-pos-0: %ld", (long)CTLineGetStringIndexForPosition(l0, CGPointMake(1, 0)));
    P("ts-pos-10: %ld", (long)CTLineGetStringIndexForPosition(l10, CGPointMake(1, 0)));
    if (l0) CFRelease(l0);
    if (l10) CFRelease(l10);
    CFRelease(ts);
    CFRelease(as);
}

// ---- truncation ----

/* Truncated-line metrics depend on shaped advances (kerning), which the
   guest text path does not apply; only the API contract is pinned here
   (a wide enough width returns the same line, a tiny one returns NULL). */
static void PTruncation(CTFontRef font) {
    if (font == NULL) { P("tr-font: (null)"); return; }
    CTLineRef full = lineFor(@"Hello wonderful world", font, NULL, NULL, CFRangeMake(0, 0));
    CTLineRef token = lineFor(@"\u2026", font, NULL, NULL, CFRangeMake(0, 0));
    CTLineRef same = CTLineCreateTruncatedLine(full, 500, kCTLineTruncationEnd, token);
    P("tr-wide-same: %d", same == full);
    if (same) CFRelease(same);
    CTLineRef tiny = CTLineCreateTruncatedLine(full, 1, kCTLineTruncationEnd, token);
    P("tr-tiny-null: %d", tiny == NULL);
    if (tiny) CFRelease(tiny);
    if (full) CFRelease(full);
    if (token) CFRelease(token);
}

// ---- justification ----

static void PJustify(CTFontRef font) {
    if (font == NULL) { P("ju-font: (null)"); return; }
    /* Space-less: the host distributes the extra width over the gaps with
       weights 1/2 at the ends and 1 between. With spaces the host moves the
       extra around the space glyphs (uncharacterized); see Docs/compat/F78.md. */
    CTLineRef line = lineFor(@"abcdef", font, NULL, NULL, CFRangeMake(0, 0));
    double facs[] = { 0.0, 0.5, 1.0, 1.5 };
    for (int i = 0; i < 4; i++) {
        CTLineRef j = CTLineCreateJustifiedLine(line, facs[i], 200);
        char key[64];
        snprintf(key, sizeof(key), "ju-%g", facs[i]);
        PMetrics(key, j);
        if (j) {
            CGFloat sec = -1;
            P("%s-idx-6: %.6g %.6g", key, (double)CTLineGetOffsetForStringIndex(j, 6, &sec), (double)sec);
            P("%s-glyphs: %ld", key, (long)CTLineGetGlyphCount(j));
            CFRelease(j);
        }
    }
    CTLineRef narrow = CTLineCreateJustifiedLine(line, 1.0, 50);
    PMetrics("ju-narrow", narrow);
    if (narrow) CFRelease(narrow);
    if (line) CFRelease(line);
}

// ---- tab stops ----

static void PTabs(CTFontRef font) {
    if (font == NULL) { P("tab-font: (null)"); return; }
    NSString *s = @"a\tb\tc";
    CTLineRef line = lineFor(s, font, NULL, NULL, CFRangeMake(0, 0));
    PMetrics("tab-default", line);
    for (NSUInteger i = 0; i <= [s length]; i++)
        P("tab-default-i-%lu: %.6g", (unsigned long)i, (double)CTLineGetOffsetForStringIndex(line, (CFIndex)i, NULL));
    if (line) CFRelease(line);

    CTTextTabRef stops[3] = {
        CTTextTabCreate(kCTTextAlignmentLeft, 10, NULL),
        CTTextTabCreate(kCTTextAlignmentRight, 30, NULL),
        CTTextTabCreate(kCTTextAlignmentCenter, 50, NULL)
    };
    CFArrayRef tabArray = CFArrayCreate(NULL, (const void **)stops, 3, &kCFTypeArrayCallBacks);
    CTParagraphStyleSetting setting = { kCTParagraphStyleSpecifierTabStops, sizeof(tabArray), &tabArray };
    CTParagraphStyleRef ps = CTParagraphStyleCreate(&setting, 1);
    line = lineFor(s, font, kCTParagraphStyleAttributeName, ps, CFRangeMake(0, [s length]));
    PMetrics("tab-custom", line);
    for (NSUInteger i = 0; i <= [s length]; i++)
        P("tab-custom-i-%lu: %.6g", (unsigned long)i, (double)CTLineGetOffsetForStringIndex(line, (CFIndex)i, NULL));
    if (line) CFRelease(line);
    if (ps) CFRelease(ps);
    CFRelease(tabArray);
    for (int i = 0; i < 3; i++) CFRelease(stops[i]);
}

// ---- paragraph style round-trips ----

static void PParagraph(void) {
    CTParagraphStyleRef empty = CTParagraphStyleCreate(NULL, 0);
    for (unsigned spec = 0; spec < kCTParagraphStyleSpecifierCount; spec++) {
        unsigned char buf[64];
        memset(buf, 0xAA, sizeof(buf));
        bool ok = CTParagraphStyleGetValueForSpecifier(empty, (CTParagraphStyleSpecifier)spec, sizeof(buf), buf);
        if (spec == kCTParagraphStyleSpecifierTabStops) {
            CFArrayRef tabs = NULL, tabs2 = NULL;
            memcpy(&tabs, buf, sizeof(tabs));
            CTParagraphStyleGetValueForSpecifier(empty, (CTParagraphStyleSpecifier)spec, sizeof(tabs2), &tabs2);
            P("ps-def-%u: %d tabs=%ld same=%d", spec, ok, tabs ? (long)CFArrayGetCount(tabs) : -1, tabs == tabs2);
            for (CFIndex i = 0; tabs && i < CFArrayGetCount(tabs); i++) {
                CTTextTabRef t = (CTTextTabRef)CFArrayGetValueAtIndex(tabs, i);
                P("ps-def-%u-tab-%ld: %.6g %u", spec, (long)i, CTTextTabGetLocation(t), (unsigned)CTTextTabGetAlignment(t));
            }
            /* The default tab array is a shared singleton, not owned (host). */
        } else if (spec == kCTParagraphStyleSpecifierAlignment || spec == kCTParagraphStyleSpecifierLineBreakMode ||
                   spec == kCTParagraphStyleSpecifierBaseWritingDirection) {
            P("ps-def-%u: %d v=%u", spec, ok, (unsigned)buf[0]);
        } else if (spec == kCTParagraphStyleSpecifierLineBoundsOptions) {
            uint32_t v = 0;
            memcpy(&v, buf, sizeof(v));
            P("ps-def-%u: %d v=%u", spec, ok, (unsigned)v);
        } else {
            double v = 0;
            memcpy(&v, buf, sizeof(v));
            P("ps-def-%u: %d v=%.6g", spec, ok, v);
        }
    }
    CTTextTabRef tab = CTTextTabCreate(kCTTextAlignmentRight, 72, NULL);
    CFArrayRef tabs = CFArrayCreate(NULL, (const void **)&tab, 1, &kCFTypeArrayCallBacks);
    CTTextAlignment align = kCTTextAlignmentCenter;
    double indent = 12.5;
    CTLineBreakMode lbm = kCTLineBreakByCharWrapping;
    CTParagraphStyleSetting settings[4] = {
        { kCTParagraphStyleSpecifierAlignment, sizeof(align), &align },
        { kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(indent), &indent },
        { kCTParagraphStyleSpecifierLineBreakMode, sizeof(lbm), &lbm },
        { kCTParagraphStyleSpecifierTabStops, sizeof(tabs), &tabs },
    };
    CTParagraphStyleRef ps = CTParagraphStyleCreate(settings, 4);
    unsigned char buf[64];
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierAlignment, sizeof(buf), buf);
    P("ps-rt-align: %d v=%u", ok, (unsigned)buf[0]);
    ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(buf), buf);
    double dv = 0; memcpy(&dv, buf, sizeof(dv));
    P("ps-rt-indent: %d v=%.6g", ok, dv);
    ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierLineBreakMode, sizeof(buf), buf);
    P("ps-rt-lbm: %d v=%u", ok, (unsigned)buf[0]);
    ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierTabStops, sizeof(buf), buf);
    CFArrayRef got = NULL; memcpy(&got, buf, sizeof(got));
    P("ps-rt-tabs: %d n=%ld", ok, got ? (long)CFArrayGetCount(got) : -1);
    if (got) {
        CTTextTabRef t = (CTTextTabRef)CFArrayGetValueAtIndex(got, 0);
        P("ps-rt-tab-0: %.6g %u", CTTextTabGetLocation(t), (unsigned)CTTextTabGetAlignment(t));
        /* An explicitly set tab array comes back borrowed (host probe). */
    }
    unsigned char small[4];
    P("ps-small-buf: %d", CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(small), small));
    P("ps-invalid-spec: %d", CTParagraphStyleGetValueForSpecifier(ps, (CTParagraphStyleSpecifier)kCTParagraphStyleSpecifierCount, sizeof(buf), buf));
    CTParagraphStyleRef copy = CTParagraphStyleCreateCopy(ps);
    ok = CTParagraphStyleGetValueForSpecifier(copy, kCTParagraphStyleSpecifierAlignment, sizeof(buf), buf);
    P("ps-copy-align: %d v=%u", ok, (unsigned)buf[0]);
    CFRelease(copy);
    CFRelease(ps);
    CFRelease(tabs);
    CFRelease(tab);
    CFRelease(empty);
}

// ---- font descriptor matching and collections ----

static void PFontMatching(NSData *data) {
    if (data == nil) { P("fm-data: (null)"); return; }
    CTFontDescriptorRef desc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)data);
    P("fm-desc-nonnull: %d", desc != NULL);
    if (desc == NULL) return;
    CFTypeRef url = CTFontDescriptorCopyAttribute(desc, kCTFontURLAttribute);
    P("fm-desc-url: %d", url != NULL);
    if (url) CFRelease(url);
    CTFontDescriptorRef match = CTFontDescriptorCreateMatchingFontDescriptor(desc, NULL);
    P("fm-match-nonnull: %d", match != NULL);
    if (match) {
        CFTypeRef fam = CTFontDescriptorCopyAttribute(match, kCTFontFamilyNameAttribute);
        PS("fm-match-family", fam);
        if (fam) CFRelease(fam);
        CFTypeRef name = CTFontDescriptorCopyAttribute(match, kCTFontNameAttribute);
        PS("fm-match-name", name);
        if (name) CFRelease(name);
        CFTypeRef fmt = CTFontDescriptorCopyAttribute(match, kCTFontFormatAttribute);
        int f = -1;
        if (fmt) { CFNumberGetValue(fmt, kCFNumberIntType, &f); CFRelease(fmt); }
        P("fm-match-format: %d", f);
        CFRelease(match);
    }
    CFArrayRef matches = CTFontDescriptorCreateMatchingFontDescriptors(desc, NULL);
    P("fm-matches-count: %ld", matches ? (long)CFArrayGetCount(matches) : -1);
    if (matches) CFRelease(matches);
    CTFontDescriptorRef arr[1] = { desc };
    CFArrayRef descs = CFArrayCreate(NULL, (const void **)arr, 1, &kCFTypeArrayCallBacks);
    CTFontCollectionRef coll = CTFontCollectionCreateWithFontDescriptors(descs, NULL);
    CFArrayRef collMatches = CTFontCollectionCreateMatchingFontDescriptors(coll);
    P("fm-coll-count: %ld", collMatches ? (long)CFArrayGetCount(collMatches) : -1);
    if (collMatches) {
        CTFontDescriptorRef m = (CTFontDescriptorRef)CFArrayGetValueAtIndex(collMatches, 0);
        CFTypeRef fam = CTFontDescriptorCopyAttribute(m, kCTFontFamilyNameAttribute);
        PS("fm-coll-family", fam);
        if (fam) CFRelease(fam);
        CFRelease(collMatches);
    }
    CFArrayRef unique = CTFontCollectionCopyFontAttribute(coll, kCTFontFamilyNameAttribute, kCTFontCollectionCopyUnique);
    P("fm-coll-unique: %ld", unique ? (long)CFArrayGetCount(unique) : -1);
    if (unique) CFRelease(unique);
    CFRelease(coll);
    CFRelease(descs);
    CFRelease(desc);
}

// ---- font features and variations ----

static void PFeatures(CTFontRef font) {
    if (font == NULL) { P("ft-font: (null)"); return; }
    /* CTFontCopyFeatures: the host derives AAT feature entries from the
       OpenType feature list (Inter-Medium: 29 entries, C059 with no
       GSUB/GPOS: NULL). The OpenType-to-AAT mapping is not public; ours
       returns NULL. See Docs/compat/F78.md (INFO_NEEDED). */
    CFArrayRef settings = CTFontCopyFeatureSettings(font);
    P("ft-settings: %ld", settings ? (long)CFArrayGetCount(settings) : -1);
    if (settings) CFRelease(settings);
    CFArrayRef axes = CTFontCopyVariationAxes(font);
    P("ft-axes: %ld", axes ? (long)CFArrayGetCount(axes) : -1);
    if (axes) CFRelease(axes);
    CTFontDescriptorRef fd = CTFontCopyFontDescriptor(font);
    CFNumberRef liga = CFNumberCreate(NULL, kCFNumberIntType, &(int){ 1 });
    CFNumberRef sel = CFNumberCreate(NULL, kCFNumberIntType, &(int){ 2 });
    CTFontDescriptorRef withF = CTFontDescriptorCreateCopyWithFeature(fd, liga, sel);
    CFTypeRef fs = CTFontDescriptorCopyAttribute(withF, kCTFontFeatureSettingsAttribute);
    P("ft-copy-feature: %d", fs != NULL);
    if (fs) {
        P("ft-copy-feature-count: %ld", (long)CFArrayGetCount((CFArrayRef)fs));
        CFRelease(fs);
    }
    CFRelease(withF);
    CFRelease(liga);
    CFRelease(sel);
    CFRelease(fd);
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

    P("F78-PROBE");
    signal(SIGALRM, watchdog);
    alarm(60);

    const char *section = "languages";
    @try {
        CTFontRef text = fontFromFile(textPath);
        CTFontRef serif = fontFromFile(serifPath);
        CTFontRef mono = fontFromFile(monoPath);
        CTFontRef coll = fontFromFile(collPath);
        (void)text; (void)serif; (void)mono; (void)coll;

        section = "languages";
        MARK("languages");
        PLanguages(text, mono);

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

        section = "multi-font";
        MARK("multi-font");
        PMultiFont(text, serif, mono);

        section = "bidi";
        MARK("bidi");
        PBidi(text, serif);

        section = "typesetter";
        MARK("typesetter");
        PTypesetter(text);

        section = "truncation";
        MARK("truncation");
        PTruncation(text);

        section = "justify";
        MARK("justify");
        PJustify(text);

        section = "tabs";
        MARK("tabs");
        PTabs(text);

        section = "paragraph";
        MARK("paragraph");
        PParagraph();

        section = "font-matching";
        MARK("font-matching");
        PFontMatching([NSData dataWithContentsOfFile:textPath]);

        section = "features";
        MARK("features");
        PFeatures(text);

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
