// SPDX-License-Identifier: MPL-2.0
// F141 host/guest differential probe for CoreText shaping: the F137 cases plus
// GPOS mark attachment (mark-to-base, mark-to-mark: per-glyph positions,
// advances, base advances and origins), 'ccmp' composition and GPOS single
// adjustment. Golden = two identical host runs.
// Usage: F146-ctprobe <fontdir>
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
    printf("EXC %s: %s %s\n", tag, [[e name] UTF8String], [[e reason] UTF8String]); } } while (0)
static void watchdog(int sig) {
    (void)sig;
    printf("WATCHDOG %s\n", g_marker);
    fflush(stdout);
    _exit(99);
}

// Font from the exact file in the probe font dir, so ambient installed fonts
// can never answer for it (host and guest then shape the same bytes).
static CTFontRef makeFontFromFile(NSString *dir, NSString *file) {
    NSURL *url = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:file]];
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    if (descs == NULL || CFArrayGetCount(descs) == 0) {
        if (descs) CFRelease(descs);
        return NULL;
    }
    CTFontRef f = CTFontCreateWithFontDescriptor((CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0), 17, NULL);
    CFRelease(descs);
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

// Attribute dictionary with the font plus optional kern/ligature keys:
// kernMode/ligMode < 0 leaves the key absent (the default).
static CFAttributedStringRef attrStringShaping(CFStringRef text, CTFontRef font,
                                              int kernMode, int kernValue,
                                              int ligMode, int ligValue) {
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (kernMode >= 0) {
        CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &kernValue);
        CFDictionarySetValue(attrs, kCTKernAttributeName, v);
        CFRelease(v);
    }
    if (ligMode >= 0) {
        CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &ligValue);
        CFDictionarySetValue(attrs, kCTLigatureAttributeName, v);
        CFRelease(v);
    }
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CFRelease(attrs);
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

static void lineMetricsCommon(const char *tag, CTLineRef line, int imageBounds) {
    if (!line) { printf("%s: null\n", tag); return; }
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CGRect img = imageBounds ? CTLineGetImageBounds(line, g_ctx) : CGRectZero;
    CGRect b0 = CTLineGetBoundsWithOptions(line, 0);
    CGRect bg = imageBounds ? CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds) : CGRectZero;
    CGRect bo = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseOpticalBounds);
    CFRange r = CTLineGetStringRange(line);
    printf("%s: w=%.4f asc=%.4f desc=%.4f lead=%.4f glyphs=%ld runs=%ld range=%ld,%ld trail=%.4f\n",
           tag, w, asc, desc, lead, (long)CTLineGetGlyphCount(line),
           (long)CFArrayGetCount(CTLineGetGlyphRuns(line)),
           (long)r.location, (long)r.length, CTLineGetTrailingWhitespaceWidth(line));
    if (imageBounds) printf("%s.img: %.4f,%.4f,%.4f,%.4f\n", tag, img.origin.x, img.origin.y, img.size.width, img.size.height);
    printf("%s.b0: %.4f,%.4f,%.4f,%.4f\n", tag, b0.origin.x, b0.origin.y, b0.size.width, b0.size.height);
    if (imageBounds) printf("%s.bg: %.4f,%.4f,%.4f,%.4f\n", tag, bg.origin.x, bg.origin.y, bg.size.width, bg.size.height);
    printf("%s.bo: %.4f,%.4f,%.4f,%.4f\n", tag, bo.origin.x, bo.origin.y, bo.size.width, bo.size.height);
}

static void lineMetrics(const char *tag, CTLineRef line) {
    lineMetricsCommon(tag, line, 1);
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
        CGSize *badv = calloc((size_t)gc, sizeof(CGSize));
        CGPoint *bori = calloc((size_t)gc, sizeof(CGPoint));
        CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs);
        CTRunGetPositions(run, CFRangeMake(0, 0), pos);
        CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
        CTRunGetStringIndices(run, CFRangeMake(0, 0), si);
        if (badv && bori) CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), badv, bori);
        printf("%s.run%ld: gc=%ld sr=%ld,%ld w=%.4f asc=%.4f desc=%.4f lead=%.4f status=%u\n",
               tag, (long)i, (long)gc, (long)sr.location, (long)sr.length, w, asc, desc, lead,
               (unsigned)CTRunGetStatus(run));
        printf("%s.run%ld.glyphs:", tag, (long)i);
        for (CFIndex j = 0; j < gc; j++)
            printf(" %u@%.4f,%.4f+%.4f,%ld", (unsigned)glyphs[j], pos[j].x, pos[j].y, adv[j].width, (long)si[j]);
        printf("\n");
        printf("%s.run%ld.base:", tag, (long)i);
        for (CFIndex j = 0; j < gc; j++)
            printf(" +%.4f@%.4f,%.4f", badv ? badv[j].width : 0, bori ? bori[j].x : 0, bori ? bori[j].y : 0);
        printf("\n");
        free(glyphs); free(pos); free(adv); free(si); free(badv); free(bori);
    }
}

// CTRun breadth: attributes, text matrix, image bounds and subrange reads.
static void runBreadth(const char *tag, CTLineRef line) {
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    for (CFIndex i = 0; runs && i < CFArrayGetCount(runs); i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CFDictionaryRef attrs = CTRunGetAttributes(run);
        printf("%s.run%ld.attrs=%ld", tag, (long)i, attrs ? (long)CFDictionaryGetCount(attrs) : -1);
        if (attrs) {
            CFIndex n = CFDictionaryGetCount(attrs);
            const void *keys[16], *vals[16];
            CFDictionaryGetKeysAndValues(attrs, keys, vals);
            char names[16][64];
            for (CFIndex k = 0; k < n && k < 16; k++) {
                names[k][0] = 0;
                CFStringGetCString((CFStringRef)keys[k], names[k], sizeof(names[k]), kCFStringEncodingUTF8);
            }
            for (CFIndex a = 0; a < n && a < 16; a++)
                for (CFIndex b2 = a + 1; b2 < n && b2 < 16; b2++)
                    if (strcmp(names[a], names[b2]) > 0) {
                        char tmp[64]; memcpy(tmp, names[a], sizeof(tmp));
                        memcpy(names[a], names[b2], sizeof(tmp)); memcpy(names[b2], tmp, sizeof(tmp));
                        const void *tk = keys[a]; keys[a] = keys[b2]; keys[b2] = tk;
                        tk = vals[a]; vals[a] = vals[b2]; vals[b2] = tk;
                    }
            for (CFIndex k = 0; k < n && k < 16; k++) {
                CFTypeID tid = CFGetTypeID(vals[k]);
                printf(" %s=%s", names[k], tid == CFStringGetTypeID() ? "str"
                       : tid == CFNumberGetTypeID() ? "num" : "obj");
            }
        }
        printf("\n");
        CGAffineTransform tm = CTRunGetTextMatrix(run);
        printf("%s.run%ld.tm=%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", tag, (long)i,
               tm.a, tm.b, tm.c, tm.d, tm.tx, tm.ty);
        CGRect ib = CTRunGetImageBounds(run, g_ctx, CFRangeMake(0, 0));
        printf("%s.run%ld.img=%.4f,%.4f,%.4f,%.4f\n", tag, (long)i,
               ib.origin.x, ib.origin.y, ib.size.width, ib.size.height);
        CFIndex gc = CTRunGetGlyphCount(run);
        if (gc >= 3) {
            CGGlyph gs[3]; CGPoint ps[3]; CGSize as[3]; CFIndex si[3];
            CTRunGetGlyphs(run, CFRangeMake(1, 3), gs);
            CTRunGetPositions(run, CFRangeMake(1, 3), ps);
            CTRunGetAdvances(run, CFRangeMake(1, 3), as);
            CTRunGetStringIndices(run, CFRangeMake(1, 3), si);
            printf("%s.run%ld.sub:", tag, (long)i);
            for (int k = 0; k < 3; k++)
                printf(" %u@%.4f,%.4f+%.4f,%ld", (unsigned)gs[k], ps[k].x, ps[k].y,
                       as[k].width, (long)si[k]);
            printf("\n");
        }
    }
}

static void caretOffsets(const char *tag, CTLineRef line) {
    printf("%s.caret:", tag);
    CTLineEnumerateCaretOffsets(line, ^(double offset, CFIndex charIndex, bool leadingEdge, bool *stop) {
        printf(" %ld%s=%.4f", (long)charIndex, leadingEdge ? "L" : "T", offset);
    });
    printf("\n");
}

// Attributed string with the font plus a forced writing direction (an array of
// CFNumbers, outermost first, as CTStringAttributes documents).
static CFAttributedStringRef dirString(CFStringRef text, CTFontRef font, int level) {
    CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &level);
    CFArrayRef arr = CFArrayCreate(NULL, (const void **)&v, 1, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    CFDictionarySetValue(attrs, kCTWritingDirectionAttributeName, arr);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CFRelease(attrs); CFRelease(arr); CFRelease(v);
    return as;
}

// Line with an optional paragraph style, then its metrics and caret offsets.
static void paraCase(const char *tag, CTFontRef font, CFStringRef text, CTParagraphStyleRef ps) {
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (ps) CFDictionarySetValue(attrs, kCTParagraphStyleAttributeName, ps);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    lineMetricsCommon(tag, line, 0);
    if (line) caretOffsets(tag, line);
    if (line) CFRelease(line);
    CFRelease(as); CFRelease(attrs);
}

static void baselineCase(const char *tag, CTFontRef font, CFStringRef text, double off) {
    CFNumberRef v = CFNumberCreate(NULL, kCFNumberDoubleType, &off);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    CFDictionarySetValue(attrs, kCTBaselineOffsetAttributeName, v);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    lineMetricsCommon(tag, line, 0);
    if (line) runMetrics(tag, line);
    if (line) CFRelease(line);
    CFRelease(as); CFRelease(attrs); CFRelease(v);
}

static CGFloat delegateWidth(void *ref) { (void)ref; return 20; }
static CGFloat delegateAscent(void *ref) { (void)ref; return 8; }
static CGFloat delegateDescent(void *ref) { (void)ref; return 2; }
static void delegateDealloc(void *ref) { (void)ref; }

// Object-replacement character sized by a CTRunDelegate between two text runs.
static void delegateCase(const char *tag, CTFontRef font) {
    CTRunDelegateCallbacks cb;
    memset(&cb, 0, sizeof(cb));
    cb.version = kCTRunDelegateVersion1;
    cb.getAscent = delegateAscent;
    cb.getDescent = delegateDescent;
    cb.getWidth = delegateWidth;
    cb.dealloc = delegateDealloc;
    CTRunDelegateRef del = CTRunDelegateCreate(&cb, NULL);
    CFMutableAttributedStringRef as = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(as, CFRangeMake(0, 0), CFSTR("abxcd"));
    CFAttributedStringSetAttribute(as, CFRangeMake(0, 2), kCTFontAttributeName, font);
    CFAttributedStringSetAttribute(as, CFRangeMake(3, 2), kCTFontAttributeName, font);
    CFAttributedStringSetAttribute(as, CFRangeMake(2, 1), kCTRunDelegateAttributeName, del);
    /* Inter on the delegate char too: with no font Apple resolves it to
       Helvetica 12, which the guest does not ship, so the case would not be
       comparable across host and guest. */
    CFAttributedStringSetAttribute(as, CFRangeMake(2, 1), kCTFontAttributeName, font);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    lineMetricsCommon(tag, line, 0);
    if (line) {
        runMetrics(tag, line);
        caretOffsets(tag, line);
    }
    if (line) CFRelease(line);
    CFRelease(as);
    CFRelease(del);
}

// Line total only (plus glyph/run counts and ranges): for cases whose per-glyph
// advance distribution depends on GPOS mark attachment, while the total still
// shows whether a pair was kerned across a mark.
static void summaryCase(const char *tag, CTFontRef font, CFStringRef text,
                        int kernMode, int kernValue, int ligMode, int ligValue) {
    CFAttributedStringRef as = attrStringShaping(text, font, kernMode, kernValue, ligMode, ligValue);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (!line) { printf("%s: null\n", tag); if (as) CFRelease(as); return; }
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CFRange r = CTLineGetStringRange(line);
    printf("%s: w=%.4f glyphs=%ld runs=%ld range=%ld,%ld\n", tag, w,
           (long)CTLineGetGlyphCount(line), (long)CFArrayGetCount(CTLineGetGlyphRuns(line)),
           (long)r.location, (long)r.length);
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    for (CFIndex i = 0; runs && i < CFArrayGetCount(runs); i++) {
        CFRange sr = CTRunGetStringRange((CTRunRef)CFArrayGetValueAtIndex(runs, i));
        printf("%s.run%ld: sr=%ld,%ld\n", tag, (long)i, (long)sr.location, (long)sr.length);
    }
    CFRelease(line);
    if (as) CFRelease(as);
}

// One shaping check: font + optional kern/ligature attributes, then the line
// and run metrics (glyphs, positions, advances, string indices) of the result.
static void shapingCase(const char *tag, CTFontRef font, CFStringRef text,
                        int kernMode, int kernValue, int ligMode, int ligValue) {
    CFAttributedStringRef as = attrStringShaping(text, font, kernMode, kernValue, ligMode, ligValue);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    lineMetrics(tag, line);
    if (line) runMetrics(tag, line);
    if (line) CFRelease(line);
    if (as) CFRelease(as);
}

// Ligated case: a CFF glyph's image bounds come from Onyx2D's FreeType face,
// one font unit below the host for 66 of 215 FA glyphs (host hints the bbox at
// the native size, FreeType's control box does not); the gap is pinned in
// Docs/compat/F137.md, so only the metrics shaping determines are printed.
static void shapingCaseNoImage(const char *tag, CTFontRef font, CFStringRef text,
                               int kernMode, int kernValue, int ligMode, int ligValue) {
    CFAttributedStringRef as = attrStringShaping(text, font, kernMode, kernValue, ligMode, ligValue);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    lineMetricsCommon(tag, line, 0);
    if (line) runMetrics(tag, line);
    if (line) CFRelease(line);
    if (as) CFRelease(as);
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
    const char *files[] = { "Inter-Regular.ttf", "Inter-Bold.ttf", "FA6-Regular.otf" };
    int registered = 0;
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        NSString *p = [dir stringByAppendingPathComponent:[NSString stringWithUTF8String:files[i]]];
        if (CTFontManagerRegisterFontsForURL((CFURLRef)[NSURL fileURLWithPath:p], kCTFontManagerScopeProcess, NULL)) registered++;
    }
    printf("reg-count: %d\n", registered);

    CTFontRef reg = makeFontFromFile(dir, @"Inter-Regular.ttf");
    CTFontRef bold = makeFontFromFile(dir, @"Inter-Bold.ttf");
    CTFontRef fa = makeFontFromFile(dir, @"FA6-Regular.otf");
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
          lineMetrics("lm", linem); runMetrics("lm", linem); runBreadth("lm", linem));

    MARK("runs");
    if (line) GUARD("runs", runMetrics("l17", line));

    MARK("runs-breadth");
    if (line) GUARD("runs-breadth", runBreadth("l17", line));

    MARK("bidi");
    GUARD("bidi", CFAttributedStringRef asL = dirString(CFSTR("abc 123 def"), reg, 0);
          CTLineRef lineL = CTLineCreateWithAttributedString(asL);
          lineMetrics("bd0", lineL); runMetrics("bd0", lineL); lineIndexes("bd0", lineL, CFStringGetLength(CFSTR("abc 123 def")));
          CFAttributedStringRef asR = dirString(CFSTR("abc 123 def"), reg, 1);
          CTLineRef lineR = CTLineCreateWithAttributedString(asR);
          lineMetrics("bd1", lineR); runMetrics("bd1", lineR); lineIndexes("bd1", lineR, CFStringGetLength(CFSTR("abc 123 def")));
          CFAttributedStringRef asM = mixedString(reg, bold, CFSTR("Hello "), CFSTR("World"));
          CTLineRef lineM = CTLineCreateWithAttributedString(asM);
          runBreadth("mix", lineM));

    MARK("para");
    GUARD("para", CTParagraphStyleSetting set[2];
          CTTextAlignment align = kCTLeftTextAlignment;
          set[0].spec = kCTParagraphStyleSpecifierAlignment; set[0].valueSize = sizeof(align); set[0].value = &align;
          CGFloat spacing = 3.5;
          set[1].spec = kCTParagraphStyleSpecifierLineSpacingAdjustment; set[1].valueSize = sizeof(spacing); set[1].value = &spacing;
          CTParagraphStyleRef ps = CTParagraphStyleCreate(set, 2);
          paraCase("pa", reg, CFSTR("Hello, World!"), ps);
          paraCase("pn", reg, CFSTR("Hello, World!"), NULL);
          CFRelease(ps));

    MARK("baseline");
    GUARD("baseline", baselineCase("bl+", reg, CFSTR("Hello"), 3.5);
          baselineCase("bl-", reg, CFSTR("Hello"), -2.0));

    MARK("delegate");
    GUARD("delegate", delegateCase("dg", reg));

    MARK("shaping-kern");
    GUARD("shaping-kern",
          shapingCase("kd", reg, CFSTR("Wol"), -1, 0, 0, 0);
          shapingCase("k0", reg, CFSTR("Wol"), 0, 0, 0, 0);
          shapingCase("k1", reg, CFSTR("Wol"), 1, 1, 0, 0);
          shapingCase("k2", reg, CFSTR("Wol"), 2, 2, 0, 0);
          shapingCase("km1", reg, CFSTR("Wol"), 1, -1, 0, 0));

    MARK("shaping-liga");
    GUARD("shaping-liga",
          shapingCase("ld", reg, CFSTR("office ffi fi"), -1, 0, -1, 0);
          shapingCase("l0", reg, CFSTR("office ffi fi"), -1, 0, 0, 0);
          shapingCase("l1", reg, CFSTR("office ffi fi"), -1, 0, 1, 1);
          shapingCase("l2", reg, CFSTR("office ffi fi"), -1, 0, 1, 2));

    MARK("shaping-liga-fa");
    GUARD("shaping-liga-fa",
          shapingCaseNoImage("fd", fa, CFSTR("heart"), -1, 0, -1, 0);
          shapingCase("f0", fa, CFSTR("heart"), -1, 0, 0, 0);
          shapingCaseNoImage("f1", fa, CFSTR("heart"), -1, 0, 1, 1);
          shapingCaseNoImage("f2", fa, CFSTR("heart"), -1, 0, 1, 2));

    MARK("shaping-marks");
    GUARD("shaping-marks",
          summaryCase("qd", reg, CFSTR("Q\u0301V"), -1, 0, 0, 0);
          summaryCase("q0", reg, CFSTR("Q\u0301V"), 0, 0, 0, 0);
          summaryCase("vd", reg, CFSTR("V\u0301A"), -1, 0, 0, 0);
          summaryCase("v0", reg, CFSTR("V\u0301A"), 0, 0, 0, 0));

    MARK("ccmp");
    GUARD("ccmp",
          shapingCase("cc01", reg, CFSTR("A\u0301"), -1, 0, -1, 0);
          shapingCase("cc02", reg, CFSTR("a\u0308"), -1, 0, -1, 0);
          shapingCase("cc03", reg, CFSTR("e\u0301"), -1, 0, -1, 0);
          shapingCase("cc04", reg, CFSTR("n\u0303"), -1, 0, -1, 0);
          shapingCase("cc05", reg, CFSTR("o\u0308"), -1, 0, -1, 0);
          shapingCase("cc06", reg, CFSTR("A\u030A"), -1, 0, -1, 0);
          shapingCase("cc07", reg, CFSTR("U\u0308"), -1, 0, -1, 0);
          shapingCase("cc08", reg, CFSTR("i\u0301"), -1, 0, -1, 0);
          shapingCase("cc09", reg, CFSTR("A\u0301"), -1, 0, 0, 0);
          shapingCase("cc10", reg, CFSTR("A\u0301\u0327"), -1, 0, -1, 0);
          shapingCase("cc11", reg, CFSTR("Q\u0301"), -1, 0, -1, 0);
          shapingCase("cc12", reg, CFSTR("x\u0301"), -1, 0, -1, 0));

    MARK("mark-pos");
    GUARD("mark-pos",
          shapingCase("mp01", reg, CFSTR("A\u0301"), -1, 0, -1, 0);
          shapingCase("mp02", reg, CFSTR("o\u0308"), -1, 0, -1, 0);
          shapingCase("mp03", reg, CFSTR("n\u0303"), -1, 0, -1, 0);
          shapingCase("mp04", reg, CFSTR("A\u0300"), -1, 0, -1, 0);
          shapingCase("mp05", reg, CFSTR("Q\u0301V"), -1, 0, -1, 0);
          shapingCase("mp06", reg, CFSTR("Q\u0301V"), 0, 0, -1, 0);
          shapingCase("mp07", reg, CFSTR("e\u0301\u0308"), -1, 0, -1, 0);
          shapingCase("mp08", reg, CFSTR("A\u0301\u0302"), -1, 0, -1, 0);
          shapingCase("mp09", reg, CFSTR("o\u0308\u0301"), -1, 0, -1, 0);
          shapingCase("mp10", bold, CFSTR("A\u0301"), -1, 0, -1, 0);
          shapingCase("mp11", reg, CFSTR("V\u0301A"), -1, 0, -1, 0);
          shapingCase("mp12", reg, CFSTR("Q\u0301\u0308"), -1, 0, -1, 0);
          shapingCase("mp13", reg, CFSTR("Q\u0308\u0301"), -1, 0, -1, 0));

    MARK("mark-hmtx");
    GUARD("mark-hmtx", glyphMetrics("gmq", reg, "Q\u0301V"));

    MARK("mark-index");
    GUARD("mark-index", CFAttributedStringRef asm1 = attrStringShaping(CFSTR("Q\u0301V"), reg, -1, 0, -1, 0);
          CTLineRef linem1 = CTLineCreateWithAttributedString(asm1);
          lineIndexes("mi", linem1, 3);
          CFAttributedStringRef asm2 = attrStringShaping(CFSTR("A\u0301\u0302"), reg, -1, 0, -1, 0);
          CTLineRef linem2 = CTLineCreateWithAttributedString(asm2);
          lineIndexes("mi2", linem2, 3);
          CFAttributedStringRef asm3 = attrStringShaping(CFSTR("A\u0301"), reg, -1, 0, -1, 0);
          CTLineRef linem3 = CTLineCreateWithAttributedString(asm3);
          lineIndexes("mi3", linem3, 2);
          CFAttributedStringRef asm4 = attrStringShaping(CFSTR("office ffi fi"), reg, -1, 0, -1, 0);
          CTLineRef linem4 = CTLineCreateWithAttributedString(asm4);
          lineIndexes("mi4", linem4, 15));

    MARK("pos-single");
    GUARD("pos-single",
          shapingCase("ps01", reg, CFSTR("AVATAR"), 0, 0, -1, 0);
          shapingCase("ps02", reg, CFSTR("AVATAR"), -1, 0, -1, 0);
          shapingCase("ps03", reg, CFSTR("To"), 0, 0, -1, 0);
          shapingCase("ps04", reg, CFSTR("Wol"), 0, 0, -1, 0));

    MARK("shaping-mix");
    GUARD("shaping-mix", shapingCase("mx", reg, CFSTR("AVATAR To. Wol"), -1, 0, -1, 0));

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
