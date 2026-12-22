// SPDX-License-Identifier: MPL-2.0
// F156 host/guest differential probe (extends F149): GPOS/GSUB remaining
// formats and corners, each in its own synthetic font (mkfont.py), complex
// script real fonts, and CTLine/CTRun extra APIs. Every case is one font
// file and one string; the expected values are whatever the macOS host
// prints (two identical host runs are the golden), so nothing here encodes
// an expected position.
// Usage: F156-ctprobe <fontdir>   (fontdir holds cases.txt and the fonts)
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
#define GUARD(tag, ...) do { @try { __VA_ARGS__; } @catch (NSException *e) { \
    printf("EXC %s: %s %s\n", tag, [[e name] UTF8String], [[e reason] UTF8String]); } } while (0)

static void watchdog(int sig) {
    (void)sig;
    printf("WATCHDOG %s\n", g_marker);
    fflush(stdout);
    _exit(99);
}

// Font from the exact file, so ambient installed fonts can never answer.
static CTFontRef fontFromFileSize(NSString *dir, NSString *file, CGFloat size) {
    NSURL *url = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:file]];
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    if (descs == NULL || CFArrayGetCount(descs) == 0) {
        if (descs) CFRelease(descs);
        return NULL;
    }
    CTFontRef f = CTFontCreateWithFontDescriptor((CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0), size, NULL);
    CFRelease(descs);
    return f;
}
static CTFontRef fontFromFile(NSString *dir, NSString *file) { return fontFromFileSize(dir, file, 17); }

// Attributed string with the font and ligatures off, so one character is one
// glyph and the positioning lookups are what the rows show. Kerning is left
// at its default: the synthetic fonts put their lookups under 'kern'.
static CFAttributedStringRef attrStringLig(CFStringRef text, CTFontRef font, int lig) {
    int zero = lig;
    CFNumberRef z = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFStringRef keys[] = { kCTFontAttributeName, kCTLigatureAttributeName };
    CFTypeRef vals[] = { font, z };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 2,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CFRelease(attrs);
    CFRelease(z);
    return as;
}

static CFAttributedStringRef attrString(CFStringRef text, CTFontRef font) { return attrStringLig(text, font, 0); }

static int g_ligOn = 0;
static void lineCaseAS(const char *tag, CFAttributedStringRef as, CTFontRef metricFont) {
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (line == NULL) { printf("%s: null line\n", tag); return; }
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CFRange lr = CTLineGetStringRange(line);
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    printf("%s: upem=%u w=%.4f asc=%.4f desc=%.4f lead=%.4f glyphs=%ld runs=%ld range=%ld,%ld\n",
           tag, (unsigned)CTFontGetUnitsPerEm(metricFont), w, asc, desc, lead,
           (long)CTLineGetGlyphCount(line), (long)(runs ? CFArrayGetCount(runs) : 0),
           (long)lr.location, (long)lr.length);
    for (CFIndex r = 0; runs && r < CFArrayGetCount(runs); r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
        CGFloat ra, rd, rl;
        double rw = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &ra, &rd, &rl);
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
        CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), badv, bori);
        printf("%s.run%ld: gc=%ld sr=%ld,%ld w=%.4f asc=%.4f desc=%.4f lead=%.4f status=%u\n",
               tag, (long)r, (long)gc, (long)sr.location, (long)sr.length, rw, ra, rd, rl,
               (unsigned)CTRunGetStatus(run));
        for (CFIndex i = 0; i < gc; i++)
            printf("%s.run%ld.g%ld: id=%u pos=%.4f,%.4f adv=%.4f si=%ld base=%.4f@%.4f,%.4f\n",
                   tag, (long)r, (long)i, (unsigned)glyphs[i], pos[i].x, pos[i].y, adv[i].width,
                   (long)si[i], badv[i].width, bori[i].x, bori[i].y);
        free(glyphs); free(pos); free(adv); free(si); free(badv); free(bori);
    }
    CFRelease(line);
}
static void lineCase(const char *tag, CTFontRef font, CFStringRef text) {
    if (font == NULL) { printf("%s: null font\n", tag); return; }
    CFAttributedStringRef as = g_ligOn ? attrStringLig(text, font, 1) : attrString(text, font);
    if (as == NULL) { printf("%s: null attr\n", tag); return; }
    lineCaseAS(tag, as, font);
    CFRelease(as);
}
// One string whose first `split` UTF-16 units use font a and the rest font b:
// pins whether shaping (joining, marks, kerning) crosses a font-segment edge.
static void mixedFontCase(const char *tag, CTFontRef fa, CTFontRef fb, CFStringRef text, CFIndex split) {
    if (fa == NULL || fb == NULL) { printf("%s: null font\n", tag); return; }
    CFIndex len = CFStringGetLength(text);
    if (split < 0 || split > len) { printf("%s: bad split\n", tag); return; }
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), text);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, split), kCTFontAttributeName, fa);
    CFAttributedStringSetAttribute(mas, CFRangeMake(split, len - split), kCTFontAttributeName, fb);
    MARK(tag);
    GUARD(tag, lineCaseAS(tag, mas, fa));
    CFRelease(mas);
}

// Reads cases.txt: one "<font file> TAB <utf8 string>" per line.
static int runManifest(NSString *dir, NSString *manifest) {
    NSString *path = [dir stringByAppendingPathComponent:manifest];
    NSString *all = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (all == nil) { printf("missing manifest %s\n", [manifest UTF8String]); return 0; }
    int n = 0;
    for (NSString *line in [all componentsSeparatedByString:@"\n"]) {
        if ([line length] == 0) continue;
        NSRange tab = [line rangeOfString:@"\t"];
        if (tab.location == NSNotFound) continue;
        NSString *file = [line substringToIndex:tab.location];
        NSString *text = [line substringFromIndex:tab.location + 1];
        CTFontRef f = fontFromFile(dir, file);
        g_ligOn = ([file rangeOfString:@"marklig"].location != NSNotFound || [file rangeOfString:@"gsub-lig"].location != NSNotFound) ? 1 : 0;
        char tag[160];
        snprintf(tag, sizeof(tag), "case %s", [[file stringByDeletingPathExtension] UTF8String]);
        MARK(tag);
        GUARD(tag, lineCase(tag, f, (CFStringRef)text));
        g_ligOn = 0;
        if (f) CFRelease(f);
        n++;
    }
    return n;
}

// Real-font breadth: the same strings through Inter, kern on and off.
static void realFont(NSString *dir, NSString *file, const char *strings[], int count) {
    CTFontRef f = fontFromFile(dir, file);
    if (f == NULL) { printf("real %s: null font\n", [file UTF8String]); return; }
    for (int i = 0; i < count; i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, strings[i], kCFStringEncodingUTF8);
        char tag[160];
        snprintf(tag, sizeof(tag), "real %s %d", [[file stringByDeletingPathExtension] UTF8String], i);
        MARK(tag);
        GUARD(tag, lineCase(tag, f, s));
        CFRelease(s);
    }
    CFRelease(f);
}

static void boundsStr(const char *tag, CGRect r) {
    if (CGRectIsNull(r)) { printf("%s: null\n", tag); return; }
    printf("%s: %.4f,%.4f %.4fx%.4f\n", tag, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

// One line's runs and glyphs; slice also pins subrange reads (sentinels show
// which entries the API leaves untouched).
static void dumpRuns(const char *tag, CTLineRef tl, int slice) {
    double tw = CTLineGetTypographicBounds(tl, NULL, NULL, NULL);
    CFRange tsr = CTLineGetStringRange(tl);
    CFArrayRef truns = CTLineGetGlyphRuns(tl);
    printf("%s: w=%.4f glyphs=%ld runs=%ld range=%ld,%ld\n", tag, tw,
           (long)CTLineGetGlyphCount(tl), (long)(truns ? CFArrayGetCount(truns) : 0),
           (long)tsr.location, (long)tsr.length);
    if (truns == NULL) return;
    for (CFIndex r = 0; r < CFArrayGetCount(truns); r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(truns, r);
        CFIndex gc = CTRunGetGlyphCount(run);
        if (gc < 0) gc = 0;
        CGGlyph *glyphs = calloc((size_t)gc + 1, sizeof(CGGlyph));
        CGSize *adv = calloc((size_t)gc + 1, sizeof(CGSize));
        CGPoint *pos = calloc((size_t)gc + 1, sizeof(CGPoint));
        CFIndex *si = calloc((size_t)gc + 1, sizeof(CFIndex));
        CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs);
        CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
        CTRunGetPositions(run, CFRangeMake(0, 0), pos);
        CTRunGetStringIndices(run, CFRangeMake(0, 0), si);
        printf("%s.run%ld status=%u", tag, (long)r, (unsigned)CTRunGetStatus(run));
        for (CFIndex k = 0; k < gc; k++)
            printf(" g%ld{id=%u pos=%.4f,%.4f adv=%.4f si=%ld}", (long)k, (unsigned)glyphs[k],
                   pos[k].x, pos[k].y, adv[k].width, (long)si[k]);
        printf("\n");
        if (slice && gc > 1) {
            for (CFIndex k = 0; k <= gc; k++) { glyphs[k] = 9999; adv[k].width = -999; si[k] = -999; }
            CTRunGetGlyphs(run, CFRangeMake(1, 1), glyphs);
            CTRunGetAdvances(run, CFRangeMake(1, 1), adv);
            CTRunGetStringIndices(run, CFRangeMake(1, 1), si);
            CGSize *badv = calloc((size_t)gc + 1, sizeof(CGSize));
            CGPoint *bori = calloc((size_t)gc + 1, sizeof(CGPoint));
            CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), badv, bori);
            printf("%s.run%ld.slice: id=%u adv=%.4f si=%ld base1=%.4f tail=%u/%.4f/%ld\n", tag, (long)r,
                   (unsigned)glyphs[0], adv[0].width, (long)si[0], badv[1].width,
                   (unsigned)glyphs[1], adv[1].width, (long)si[1]);
            free(badv); free(bori);
        }
        free(glyphs); free(adv); free(pos); free(si);
    }
}

// Every truncation type at three widths, with and without the caller's token,
// each result dumped with run slicing.
static void dumpTruncSet(const char *prefix, CTLineRef line, CTLineRef token) {
    CGFloat w = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    CGFloat widths[] = { w * 0.3, w * 0.5, w * 0.7 };
    CTLineTruncationType types[] = { kCTLineTruncationEnd, kCTLineTruncationStart, kCTLineTruncationMiddle };
    const char *tn[] = { "end", "start", "middle" };
    for (int i = 0; i < 3; i++) {
        for (int t = 0; t < 3; t++) {
            CTLineRef tl = CTLineCreateTruncatedLine(line, widths[i], types[t], token);
            char tag[160];
            snprintf(tag, sizeof(tag), "%s-%s-%d", prefix, tn[t], (int)widths[i]);
            if (tl == NULL) { printf("%s: null\n", tag); continue; }
            MARK(tag);
            GUARD(tag, dumpRuns(tag, tl, 1));
            CFRelease(tl);
        }
    }
}

// Justification at the edges: partial factors, over-unity, squish and the
// non-positive factors.
static void dumpJustifySet(CTLineRef line) {
    CGFloat w = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    struct { CGFloat factor, width; const char *name; } js[] = {
        { 0.5, w + 20, "just-half" }, { 2.0, w + 20, "just-2x" },
        { 1.0, w - 5, "just-squish" }, { 0.5, w - 5, "just-half-squish" },
        { 0.0, w + 20, "just-zero" }, { -1.0, w + 20, "just-neg" },
        { 0.5, w, "just-half-at" }, { 0.5, w + 0.1, "just-half-tiny" },
        { 0.9, w - 5, "just-09-squish" }, { 1.5, w - 5, "just-15-squish" },
        { 2.0, w - 5, "just-2x-squish" }, { 0.25, w + 20, "just-quarter" },
        { 1.0, w, "just-1-at" },
    };
    for (int i = 0; i < (int)(sizeof(js) / sizeof(js[0])); i++) {
        CTLineRef jl = CTLineCreateJustifiedLine(line, js[i].factor, js[i].width);
        if (jl == NULL) { printf("%s: null\n", js[i].name); continue; }
        MARK(js[i].name);
        GUARD(js[i].name, dumpRuns(js[i].name, jl, 0));
        CFRelease(jl);
    }
}

// CTLine/CTRun extra APIs on Inter (host/guest differential, no expected values hardcoded).
static void extraAPIs(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("extra: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "AVgy To", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(s, f);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    if (line == NULL) { printf("extra: null line\n"); CFRelease(s); CFRelease(as); CFRelease(f); return; }
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    if (runs && CFArrayGetCount(runs) > 0) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
        char tag[160];
        MARK("extra-run");
        snprintf(tag, sizeof(tag), "extra imagebounds");
        boundsStr(tag, CTRunGetImageBounds(run, NULL, CFRangeMake(0, 0)));
        snprintf(tag, sizeof(tag), "extra imagebounds-sub");
        boundsStr(tag, CTRunGetImageBounds(run, NULL, CFRangeMake(1, 2)));
        CGAffineTransform tm = CTRunGetTextMatrix(run);
        printf("extra textmatrix: %.4f,%.4f %.4f,%.4f %.4f,%.4f\n", tm.a, tm.b, tm.c, tm.d, tm.tx, tm.ty);
        CFIndex gc = CTRunGetGlyphCount(run);
        CGSize *adv = calloc((size_t)(gc + 3), sizeof(CGSize));
        CTRunGetAdvances(run, CFRangeMake(1, 2), adv);
        printf("extra adv-sub: %.4f %.4f\n", adv[0].width, adv[1].width);
        adv[0].width = adv[1].width = adv[2].width = -999;
        CTRunGetAdvances(run, CFRangeMake(gc, 1), adv);
        printf("extra adv-oob-end: %.4f %.4f %.4f\n", adv[0].width, adv[1].width, adv[2].width);
        adv[0].width = adv[1].width = adv[2].width = -999;
        CTRunGetAdvances(run, CFRangeMake(gc + 5, 2), adv);
        printf("extra adv-oob-far: %.4f %.4f %.4f\n", adv[0].width, adv[1].width, adv[2].width);
        const CGSize *padv = CTRunGetAdvancesPtr(run);
        printf("extra advptr: %s %.4f\n", padv ? "yes" : "no", padv ? padv[0].width : 0.0);
        const CGGlyph *pg = CTRunGetGlyphsPtr(run);
        printf("extra glyphptr: %s %u\n", pg ? "yes" : "no", pg ? (unsigned)pg[0] : 0u);
        printf("extra run-count: %ld\n", (long)gc);
        free(adv);
    }
    boundsStr("extra linebounds-exclead", CTLineGetBoundsWithOptions(line, kCTLineBoundsExcludeTypographicLeading));
    boundsStr("extra linebounds-glyphpath", CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds));
    boundsStr("extra linebounds-lang", CTLineGetBoundsWithOptions(line, kCTLineBoundsIncludeLanguageExtents));
    boundsStr("extra linebounds-optical", CTLineGetBoundsWithOptions(line, kCTLineBoundsUseOpticalBounds));
    boundsStr("extra linebounds-0", CTLineGetBoundsWithOptions(line, 0));
    boundsStr("extra lineimagebounds", CTLineGetImageBounds(line, NULL));
    double w = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    printf("extra flush: %.4f %.4f %.4f (w=%.4f)\n",
           CTLineGetPenOffsetForFlush(line, 0, w + 10), CTLineGetPenOffsetForFlush(line, 0.5, w + 10),
           CTLineGetPenOffsetForFlush(line, 1, w + 10), w);
    printf("extra stringidx-at: %ld %ld %ld\n",
           (long)CTLineGetStringIndexForPosition(line, CGPointMake(0, 0)),
           (long)CTLineGetStringIndexForPosition(line, CGPointMake(w / 2, 0)),
           (long)CTLineGetStringIndexForPosition(line, CGPointMake(w + 100, 0)));
    CGFloat sec = -1;
    for (CFIndex i = 0; i <= 3; i++) {
        CGFloat off = CTLineGetOffsetForStringIndex(line, i, &sec);
        printf("extra offsetforidx%ld: %.4f sec=%.4f\n", (long)i, off, sec);
    }
    __block int caretN = 0;
    CTLineEnumerateCaretOffsets(line, ^(double offset, CFIndex charIndex, bool leadingEdge, bool *stop) {
        printf("extra caret%ld: idx=%ld lead=%d off=%.4f\n", (long)caretN, (long)charIndex, leadingEdge ? 1 : 0, offset);
        caretN++;
    });
    printf("extra caretcount: %d\n", caretN);
    CFStringRef ell = CFStringCreateWithCString(NULL, "\xE2\x80\xA6", kCFStringEncodingUTF8);
    CFAttributedStringRef eas = attrString(ell, f);
    CTLineRef tok = CTLineCreateWithAttributedString(eas);
    CTLineRef trE = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationEnd, NULL);
    CTLineRef trS = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationStart, NULL);
    CTLineRef trM = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationMiddle, NULL);
    CTLineRef trMT = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationMiddle, tok);
    CTLineRef trET = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationEnd, tok);
    CTLineRef trST = CTLineCreateTruncatedLine(line, w / 2, kCTLineTruncationStart, tok);
    CTLineRef ju = CTLineCreateJustifiedLine(line, 1.0, w + 20);
    CTLineRef *tls[] = { &trE, &trS, &trM, &trMT, &trET, &trST, &ju };
    const char *tnames[] = { "trunc-end", "trunc-start", "trunc-middle", "trunc-middle-token",
                             "trunc-end-token", "trunc-start-token", "justified" };
    for (int i = 0; i < 7; i++) {
        CTLineRef tl = *tls[i];
        if (tl == NULL) { printf("extra %s: null\n", tnames[i]); continue; }
        char tag[160];
        snprintf(tag, sizeof(tag), "extra %s", tnames[i]);
        MARK(tag);
        GUARD(tag, dumpRuns(tag, tl, 0));
        CFRelease(tl);
    }
    CFStringRef ms = CFStringCreateWithCString(NULL, "A\xCC\x81Q\xCC\xA7V", kCFStringEncodingUTF8);
    CFAttributedStringRef mas = attrString(ms, f);
    CTLineRef mline = mas ? CTLineCreateWithAttributedString(mas) : NULL;
    if (mline) {
        MARK("truncmark");
        GUARD("truncmark", dumpTruncSet("truncmark", mline, NULL));
        MARK("truncmark-token");
        GUARD("truncmark-token", dumpTruncSet("truncmark-token", mline, tok));
        CFRelease(mline);
    } else {
        printf("truncmark: null line\n");
    }
    if (mas) CFRelease(mas);
    CFRelease(ms);
    MARK("justify");
    GUARD("justify", dumpJustifySet(line));
    CFStringRef off = CFStringCreateWithCString(NULL, "office", kCFStringEncodingUTF8);
    CFAttributedStringRef oas = attrStringLig(off, f, 1);
    CTLineRef oline = oas ? CTLineCreateWithAttributedString(oas) : NULL;
    if (oline) { MARK("ligline"); GUARD("ligline", dumpRuns("ligline", oline, 1)); CFRelease(oline); }
    else printf("ligline: null line\n");
    if (oas) CFRelease(oas);
    CFRelease(off);
    CFRelease(tok); CFRelease(eas); CFRelease(ell);
    CFRelease(line); CFRelease(as); CFRelease(s); CFRelease(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, watchdog);
    alarm(30);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    const char *inter[] = {
        "AV", "fi", "office", "A\xCC\x81", "Q\xCC\xA7", "To", "WAVE To",
    };
    realFont(dir, @"Inter-Regular.ttf", inter, 7);
    realFont(dir, @"Inter-Bold.ttf", inter, 3);
    const char *arabic[] = {
        "\xD8\xA8\xD8\xB3\xD9\x85", "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85",
        "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9", "\xD8\xA7\xD9\x84\xD9\x84\xD9\x87",
    };
    realFont(dir, @"Tahoma.ttf", arabic, 4);
    const char *hebrew[] = {
        "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", "\xD7\xA2\xD7\x91\xD7\xA8\xD7\x99\xD7\xAA", "\xD7\x90\xD7\x91\xD7\x92",
    };
    realFont(dir, @"Tahoma.ttf", hebrew, 3);
    CTFontRef tahoma17 = fontFromFile(dir, @"Tahoma.ttf");
    CTFontRef tahoma18 = fontFromFileSize(dir, @"Tahoma.ttf", 18);
    if (tahoma17 && tahoma18) {
        CFStringRef segA = CFStringCreateWithCString(NULL, "\xD8\xA8\xD8\xB3\xD9\x85", kCFStringEncodingUTF8);
        mixedFontCase("mixed-arab-1", tahoma17, tahoma18, segA, 1);
        mixedFontCase("mixed-arab-2", tahoma17, tahoma18, segA, 2);
        CFRelease(segA);
        CFStringRef segH = CFStringCreateWithCString(NULL, "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", kCFStringEncodingUTF8);
        mixedFontCase("mixed-hebr-1", tahoma17, tahoma18, segH, 1);
        CFRelease(segH);
    }
    if (tahoma17) CFRelease(tahoma17);
    if (tahoma18) CFRelease(tahoma18);
    MARK("extra");
    GUARD("extra", extraAPIs(dir));
    int n = runManifest(dir, @"cases.txt");
    printf("cases=%d\n", n);
    [pool release];
    return 0;
}
