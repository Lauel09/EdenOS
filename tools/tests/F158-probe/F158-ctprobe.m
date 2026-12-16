// SPDX-License-Identifier: MPL-2.0
// F158 host/guest differential probe (extends the F156 survey): line-break
// edges, run attributes, font descriptor matching, glyph advances and
// bounding boxes, truncation and tab stops. Every expected value is whatever
// the macOS host prints; two identical host runs are the golden, nothing here
// hand-encodes a position.
// Usage: F158-ctprobe <fontdir>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>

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

static void psName(CTFontRef f, char *buf, size_t n) {
    strlcpy(buf, "null", n);
    if (f == NULL) return;
    CFStringRef ps = CTFontCopyPostScriptName(f);
    if (ps) { CFStringGetCString(ps, buf, n, kCFStringEncodingUTF8); CFRelease(ps); }
}

static void cfstr(const char *tag, CFStringRef s) {
    char buf[256] = "null";
    if (s) CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s: %s\n", tag, buf);
}

static void boundsStr(const char *tag, CGRect r) {
    if (CGRectIsNull(r)) { printf("%s: null\n", tag); return; }
    printf("%s: %.4f,%.4f %.4fx%.4f\n", tag, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

// Sorted attribute key names of one dictionary; values are printed by the
// caller through the APIs it pins, never through object descriptions (those
// can carry addresses or ambient font state).
static void printKeys(const char *tag, CFDictionaryRef d) {
    printf("%s keys:", tag);
    if (d == NULL) { printf(" null\n"); return; }
    CFIndex n = CFDictionaryGetCount(d);
    if (n == 0) { printf(" (none)\n"); return; }
    CFStringRef *keys = calloc((size_t)n, sizeof(CFStringRef));
    const void **values = calloc((size_t)n, sizeof(const void *));
    CFDictionaryGetKeysAndValues(d, (const void **)keys, values);
    char **names = calloc((size_t)n, sizeof(char *));
    for (CFIndex i = 0; i < n; i++) {
        char buf[256];
        if (CFStringGetCString(keys[i], buf, sizeof(buf), kCFStringEncodingUTF8)) names[i] = strdup(buf);
        else names[i] = strdup("?");
    }
    for (CFIndex i = 0; i < n; i++) for (CFIndex j = i + 1; j < n; j++)
        if (strcmp(names[j], names[i]) < 0) { char *t = names[i]; names[i] = names[j]; names[j] = t; }
    for (CFIndex i = 0; i < n; i++) { printf(" %s", names[i]); free(names[i]); }
    printf("\n");
    free(names);
    free(values);
    free(keys);
}

// One line: bounds, runs, attributes and every glyph. `slice` reads a
// subrange with sentinels so untouched buffer entries are visible.
static void dumpRuns(const char *tag, CTLineRef tl, int slice, int attrs) {
    if (tl == NULL) { printf("%s: null\n", tag); return; }
    double tw = CTLineGetTypographicBounds(tl, NULL, NULL, NULL);
    CFRange tsr = CTLineGetStringRange(tl);
    CFArrayRef truns = CTLineGetGlyphRuns(tl);
    printf("%s: w=%.4f glyphs=%ld runs=%ld range=%ld,%ld trail=%.4f\n", tag, tw,
           (long)CTLineGetGlyphCount(tl), (long)(truns ? CFArrayGetCount(truns) : 0),
           (long)tsr.location, (long)tsr.length, CTLineGetTrailingWhitespaceWidth(tl));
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
        CFRange sr = CTRunGetStringRange(run);
        printf("%s.run%ld: gc=%ld sr=%ld,%ld status=%u", tag, (long)r, (long)gc,
               (long)sr.location, (long)sr.length, (unsigned)CTRunGetStatus(run));
        if (attrs) {
            CFDictionaryRef ad = CTRunGetAttributes(run);
            CTFontRef rf = ad ? (CTFontRef)CFDictionaryGetValue(ad, kCTFontAttributeName) : NULL;
            char ps[128];
            psName(rf, ps, sizeof(ps));
            printf(" font=%s", ps);
            printKeys(" ", ad);
        }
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

// ---------------------------------------------------------------- breaks --
static void breakCase(const char *name, CTFontRef f, const char *utf8) {
    if (f == NULL) { printf("brk %s: null font\n", name); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
    if (s == NULL) { printf("brk %s: null string\n", name); return; }
    CFAttributedStringRef as = attrString(s, f);
    CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
    CTLineRef full = CTLineCreateWithAttributedString(as);
    double W = full ? CTLineGetTypographicBounds(full, NULL, NULL, NULL) : 0;
    CFIndex len = CFStringGetLength(s);
    printf("brk %s: len=%ld w=%.4f\n", name, (long)len, W);
    double widths[] = { 1e9, W, W / 2, 0 };
    CFIndex starts[] = { 0, 1, len / 2 };
    for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) {
        CFIndex lb = CTTypesetterSuggestLineBreak(ts, starts[j], widths[i]);
        CFIndex cb = CTTypesetterSuggestClusterBreak(ts, starts[j], widths[i]);
        printf("brk %s st=%ld w=%.4f: line=%ld cluster=%ld\n", name, (long)starts[j], widths[i],
               (long)lb, (long)cb);
        if (starts[j] == 0) {
            CTLineRef l = CTTypesetterCreateLine(ts, CFRangeMake(0, lb));
            if (l) {
                CFRange r = CTLineGetStringRange(l);
                printf("brkline %s w=%.4f: range=%ld,%ld w=%.4f glyphs=%ld\n", name, widths[i],
                       (long)r.location, (long)r.length, CTLineGetTypographicBounds(l, NULL, NULL, NULL),
                       (long)CTLineGetGlyphCount(l));
                CFRelease(l);
            } else {
                printf("brkline %s w=%.4f: null\n", name, widths[i]);
            }
        }
    }
    for (CFIndex k = 1; k <= len && k <= 3; k++) {
        CTLineRef p = CTTypesetterCreateLine(ts, CFRangeMake(0, k));
        double wk = p ? CTLineGetTypographicBounds(p, NULL, NULL, NULL) : 0;
        if (p) CFRelease(p);
        printf("brkfit %s k=%ld wk=%.4f: at=%ld below=%ld above=%ld\n", name, (long)k, wk,
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk),
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk - 0.001),
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk + 0.001));
    }
    CFRelease(ts);
    CFRelease(as);
    if (full) CFRelease(full);
    CFRelease(s);
}

static void breakEdges(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    static const char *cases[][2] = {
        { "ascii", "The quick brown fox jumps over the lazy dog" },
        { "spaces", "ab  cd   ef" },
        { "leadspace", "   abc" },
        { "trailspace", "abc   " },
        { "newline", "ab\ncd\nef" },
        { "nl-end", "ab\n" },
        { "nl-start", "\nab" },
        { "nl-double", "a\n\nb" },
        { "cr-mixed", "a\rb\r\nc" },
        { "cr", "ab\rcd" },
        { "crlf", "ab\r\ncd" },
        { "ls", "ab\xE2\x80\xA8" "cd" },
        { "ps", "ab\xE2\x80\xA9" "cd" },
        { "nbsp", "ab\xC2\xA0" "cd" },
        { "hyph", "co-op er-ation" },
        { "longword", "abcdefghijklmnopqrstuvwxyz" },
        { "marks", "A\xCC\x81" "B\xCC\xA7" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char tag[64];
        snprintf(tag, sizeof(tag), "breaks-%s", cases[i][0]);
        MARK(tag);
        GUARD(tag, breakCase(cases[i][0], f, cases[i][1]));
    }
    if (f) CFRelease(f);
    /* Arabic text pins shaping, not the host's system Arabic fallback face:
       load Tahoma explicitly like the F156 shaping cases. */
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        MARK("breaks-arabic");
        GUARD("breaks-arabic", breakCase("arabic", tah, "بسم الله"));
        CFRelease(tah);
    }
}

// ------------------------------------------------------------- attributes --
static CFAttributedStringRef attrStringExtra(CFStringRef text, CTFontRef font,
                                            const void **keys, const void **vals, CFIndex n) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, n + 1, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    int zero = 0;
    CFNumberRef z = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFDictionarySetValue(d, kCTFontAttributeName, font);
    CFDictionarySetValue(d, kCTLigatureAttributeName, z);
    CFRelease(z);
    for (CFIndex i = 0; i < n; i++) CFDictionarySetValue(d, keys[i], vals[i]);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, d);
    CFRelease(d);
    return as;
}

static void attrRunCase(const char *tag, CFAttributedStringRef as) {
    if (as == NULL) { printf("%s: null attr\n", tag); return; }
    CTLineRef line = CTLineCreateWithAttributedString(as);
    MARK(tag);
    GUARD(tag, dumpRuns(tag, line, 0, 1));
    if (line) CFRelease(line);
}

static CGFloat delAscent(void *refCon) { return (CGFloat)(intptr_t)refCon / 10.0; }
static CGFloat delDescent(void *refCon) { return 3; }
static CGFloat delWidth(void *refCon) { return 25; }

static void attributeCases(NSString *dir) {
    CTFontRef reg = fontFromFile(dir, @"Inter-Regular.ttf");
    CTFontRef bold = fontFromFile(dir, @"Inter-Bold.ttf");
    if (reg == NULL) { printf("attrs: null font\n"); return; }
    CFStringRef av = CFStringCreateWithCString(NULL, "AVAVA", kCFStringEncodingUTF8);
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), av);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 5), kCTFontAttributeName, reg);
    double k5 = 5, km3 = -3, k0 = 0;
    CFNumberRef n5 = CFNumberCreate(NULL, kCFNumberDoubleType, &k5);
    CFNumberRef nm3 = CFNumberCreate(NULL, kCFNumberDoubleType, &km3);
    CFNumberRef n0 = CFNumberCreate(NULL, kCFNumberDoubleType, &k0);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 2), kCTKernAttributeName, n5);
    CFAttributedStringSetAttribute(mas, CFRangeMake(2, 2), kCTKernAttributeName, nm3);
    CFAttributedStringSetAttribute(mas, CFRangeMake(4, 1), kCTKernAttributeName, n0);
    attrRunCase("attr-kern", mas);
    CFRelease(n5); CFRelease(nm3); CFRelease(n0); CFRelease(av);

    CFStringRef hw = CFStringCreateWithCString(NULL, "Hello World", kCFStringEncodingUTF8);
    mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), hw);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 11), kCTFontAttributeName, reg);
    if (bold) CFAttributedStringSetAttribute(mas, CFRangeMake(5, 6), kCTFontAttributeName, bold);
    attrRunCase("attr-font", mas);
    CFRelease(hw);

    CFStringRef ab = CFStringCreateWithCString(NULL, "AB", kCFStringEncodingUTF8);
    mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), ab);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 2), kCTFontAttributeName, reg);
    double off = 5;
    CFNumberRef noff = CFNumberCreate(NULL, kCFNumberDoubleType, &off);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTBaselineOffsetAttributeName, noff);
    attrRunCase("attr-baseline", mas);
    CFRelease(noff); CFRelease(ab);

    CFStringRef of = CFStringCreateWithCString(NULL, "office fi AV", kCFStringEncodingUTF8);
    attrRunCase("attr-lig-on", attrStringLig(of, reg, 1));
    attrRunCase("attr-lig-off", attrStringLig(of, reg, 0));
    CFRelease(of);

    CFStringRef empty = CFStringCreateWithCString(NULL, "", kCFStringEncodingUTF8);
    attrRunCase("attr-empty", attrString(empty, reg));
    CFRelease(empty);

    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        CFStringRef ar = CFStringCreateWithCString(NULL, "بسم", kCFStringEncodingUTF8);
        CFStringRef langAr = CFStringCreateWithCString(NULL, "ar", kCFStringEncodingUTF8);
        const void *lk[] = { kCTLanguageAttributeName };
        const void *lv[] = { langAr };
        attrRunCase("attr-lang-ar", attrStringExtra(ar, tah, lk, lv, 1));
        attrRunCase("attr-lang-none", attrString(ar, tah));
        CFRelease(langAr);
        CFRelease(ar);
    }

    CFStringRef avv = CFStringCreateWithCString(NULL, "AV", kCFStringEncodingUTF8);
    attrRunCase("attr-horizontal", attrString(avv, reg));
    CFRelease(avv);
    if (tah) CFRelease(tah);

    CFStringRef del = CFStringCreateWithCString(NULL, "AXB", kCFStringEncodingUTF8);
    CTRunDelegateCallbacks cb;
    memset(&cb, 0, sizeof(cb));
    cb.version = kCTRunDelegateVersion1;
    cb.getAscent = delAscent;
    cb.getDescent = delDescent;
    cb.getWidth = delWidth;
    CTRunDelegateRef dele = CTRunDelegateCreate(&cb, (void *)(intptr_t)100);
    mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), del);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 3), kCTFontAttributeName, reg);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTRunDelegateAttributeName, dele);
    attrRunCase("attr-delegate", mas);
    if (dele) CFRelease(dele);
    CFRelease(del);

    CFStringRef ks = CFStringCreateWithCString(NULL, "abc", kCFStringEncodingUTF8);
    int underVal = 1;
    CFNumberRef under = CFNumberCreate(NULL, kCFNumberIntType, &underVal);
    double stroke = 2.0;
    CFNumberRef nstroke = CFNumberCreate(NULL, kCFNumberDoubleType, &stroke);
    CFNumberRef nk = CFNumberCreate(NULL, kCFNumberDoubleType, &k5);
    const void *ak[] = { kCTUnderlineStyleAttributeName, kCTStrokeWidthAttributeName, kCTKernAttributeName };
    const void *av2[] = { under, nstroke, nk };
    attrRunCase("attr-keys", attrStringExtra(ks, reg, ak, av2, 3));
    CFRelease(ks);

    CFStringRef cl = CFStringCreateWithCString(NULL, "A\xCC\x81", kCFStringEncodingUTF8);
    mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), cl);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 2), kCTFontAttributeName, reg);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTKernAttributeName, nk);
    attrRunCase("attr-mark-split", mas);
    CFRelease(cl);
    CFRelease(nk);
    CFRelease(nstroke);
    CFRelease(under);

    if (bold) CFRelease(bold);
    CFRelease(reg);
}

// -------------------------------------------------------------- descriptor --
static void descriptorCases(NSString *dir) {
    NSURL *url = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"Inter-Regular.ttf"]];
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    if (descs == NULL || CFArrayGetCount(descs) == 0) {
        printf("desc: none\n");
        if (descs) CFRelease(descs);
        return;
    }
    printf("desc count=%ld\n", (long)CFArrayGetCount(descs));
    CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0);
    CFDictionaryRef attrs = CTFontDescriptorCopyAttributes(d);
    printKeys("desc url", attrs);
    if (attrs) CFRelease(attrs);
    CFStringRef names[] = { kCTFontNameAttribute, kCTFontFamilyNameAttribute, kCTFontStyleNameAttribute,
                            kCTFontDisplayNameAttribute, kCTFontFormatAttribute, kCTFontURLAttribute };
    const char *tags[] = { "name", "family", "style", "display", "format", "url" };
    for (int i = 0; i < 6; i++) {
        CFTypeRef v = CTFontDescriptorCopyAttribute(d, names[i]);
        char tag[64];
        snprintf(tag, sizeof(tag), "desc attr %s", tags[i]);
        if (v == NULL) { printf("%s: null\n", tag); continue; }
        if (i == 5) {
            char buf[256] = "null";
            CFURLRef u = (CFURLRef)v;
            if ([(id)u isKindOfClass:[NSURL class]]) {
                NSString *lc = [(NSURL *)u lastPathComponent];
                if (lc) strlcpy(buf, [lc UTF8String], sizeof(buf));
            } else {
                CFStringRef p = CFURLCopyFileSystemPath(u, kCFURLPOSIXPathStyle);
                CFStringRef last = p ? CFURLCopyLastPathComponent(u) : NULL;
                if (last) { CFStringGetCString(last, buf, sizeof(buf), kCFStringEncodingUTF8); CFRelease(last); }
                if (p) CFRelease(p);
            }
            printf("%s: %s\n", tag, buf);
        } else if (CFGetTypeID(v) == CFStringGetTypeID()) {
            cfstr(tag, (CFStringRef)v);
        } else if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            int n = -1;
            CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n);
            printf("%s: %d\n", tag, n);
        } else {
            printf("%s: type=%lu\n", tag, (unsigned long)CFGetTypeID(v));
        }
        CFRelease(v);
    }

    CFNumberRef n20 = CFNumberCreate(NULL, kCFNumberIntType, &(int){20});
    CFStringRef sizeKey = kCTFontSizeAttribute;
    CFDictionaryRef extra = CFDictionaryCreate(NULL, (const void **)&sizeKey, (const void **)&n20, 1,
                                               &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef d2 = CTFontDescriptorCreateCopyWithAttributes(d, extra);
    CTFontRef f2 = d2 ? CTFontCreateWithFontDescriptor(d2, 0, NULL) : NULL;
    char ps[128];
    psName(f2, ps, sizeof(ps));
    char fam[128] = "null";
    if (f2) {
        CFStringRef fs = CTFontCopyFamilyName(f2);
        if (fs) { CFStringGetCString(fs, fam, sizeof(fam), kCFStringEncodingUTF8); CFRelease(fs); }
    }
    printf("desc copy-size: ps=%s size=%.4f family=%s\n", ps, f2 ? CTFontGetSize(f2) : 0.0, fam);
    if (f2) CFRelease(f2);
    if (d2) CFRelease(d2);
    CFRelease(extra);
    CFRelease(n20);

    CTFontDescriptorRef m = CTFontDescriptorCreateMatchingFontDescriptor(d, NULL);
    if (m) {
        CFStringRef mn = CTFontDescriptorCopyAttribute(m, kCTFontNameAttribute);
        CFStringRef mf = CTFontDescriptorCopyAttribute(m, kCTFontFamilyNameAttribute);
        CFStringRef ms = CTFontDescriptorCopyAttribute(m, kCTFontStyleNameAttribute);
        printf("desc match: name=%s family=%s style=%s\n",
               mn ? [(NSString *)mn UTF8String] : "null",
               mf ? [(NSString *)mf UTF8String] : "null",
               ms ? [(NSString *)ms UTF8String] : "null");
        if (mn) CFRelease(mn);
        if (mf) CFRelease(mf);
        if (ms) CFRelease(ms);
        CFRelease(m);
    } else {
        printf("desc match: null\n");
    }
    CFRelease(descs);

    // Attribute round-trip: no matching, so the installed font set cannot
    // answer and host and guest hold the same facts.
    CFNumberRef n20b = CFNumberCreate(NULL, kCFNumberIntType, &(int){20});
    CFStringRef rk[] = { kCTFontFamilyNameAttribute, kCTFontStyleNameAttribute, kCTFontSizeAttribute };
    CFTypeRef rv[] = { CFSTR("Inter"), CFSTR("Bold"), n20b };
    CFDictionaryRef rdict = CFDictionaryCreate(NULL, (const void **)rk, (const void **)rv, 3,
                                               &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef rd = CTFontDescriptorCreateWithAttributes(rdict);
    CFDictionaryRef rattrs = CTFontDescriptorCopyAttributes(rd);
    printKeys("desc rt", rattrs);
    if (rattrs) CFRelease(rattrs);
    CFTypeRef rt;
    rt = CTFontDescriptorCopyAttribute(rd, kCTFontFamilyNameAttribute);
    cfstr("desc rt family", (CFStringRef)rt);
    if (rt) CFRelease(rt);
    rt = CTFontDescriptorCopyAttribute(rd, kCTFontStyleNameAttribute);
    cfstr("desc rt style", (CFStringRef)rt);
    if (rt) CFRelease(rt);
    rt = CTFontDescriptorCopyAttribute(rd, kCTFontSizeAttribute);
    double sz = -1;
    if (rt && CFGetTypeID(rt) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)rt, kCFNumberDoubleType, &sz);
    printf("desc rt size: %.4f\n", sz);
    if (rt) CFRelease(rt);
    rt = CTFontDescriptorCopyAttribute(rd, kCTFontDisplayNameAttribute);
    cfstr("desc rt display-missing", (CFStringRef)rt);
    if (rt) CFRelease(rt);
    CFNumberRef n30 = CFNumberCreate(NULL, kCFNumberIntType, &(int){30});
    CFDictionaryRef od = CFDictionaryCreate(NULL, (const void **)&rk[2], (const void **)&n30, 1,
                                            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef rd2 = CTFontDescriptorCreateCopyWithAttributes(rd, od);
    rt = CTFontDescriptorCopyAttribute(rd2, kCTFontSizeAttribute);
    sz = -1;
    if (rt && CFGetTypeID(rt) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)rt, kCFNumberDoubleType, &sz);
    printf("desc rt copy size: %.4f equal=%d\n", sz, CFEqual(rd, rd2) ? 1 : 0);
    if (rt) CFRelease(rt);
    CFTypeRef fam2 = CTFontDescriptorCopyAttribute(rd2, kCTFontFamilyNameAttribute);
    cfstr("desc rt copy family", (CFStringRef)fam2);
    if (fam2) CFRelease(fam2);
    CTFontDescriptorRef rd3 = CTFontDescriptorCreateWithNameAndSize(CFSTR("Inter-Regular"), 17);
    CFTypeRef nm3 = CTFontDescriptorCopyAttribute(rd3, kCTFontNameAttribute);
    cfstr("desc name-size name", (CFStringRef)nm3);
    if (nm3) CFRelease(nm3);
    rt = CTFontDescriptorCopyAttribute(rd3, kCTFontSizeAttribute);
    sz = -1;
    if (rt && CFGetTypeID(rt) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)rt, kCFNumberDoubleType, &sz);
    printf("desc name-size size: %.4f\n", sz);
    if (rt) CFRelease(rt);
    CFRelease(rd3);
    CFRelease(rd2);
    CFRelease(od);
    CFRelease(n30);
    CFRelease(rd);
    CFRelease(rdict);
    CFRelease(n20b);
}

// ---------------------------------------------------------------- metrics --
static void metricFont(NSString *dir, NSString *file) {
    char label[64];
    snprintf(label, sizeof(label), "%s", [[file stringByDeletingPathExtension] UTF8String]);
    CTFontRef f = fontFromFile(dir, file);
    if (f == NULL) { printf("metric %s: null font\n", label); return; }
    char ps[128];
    psName(f, ps, sizeof(ps));
    printf("metric %s: ps=%s size=%.4f upem=%u gcount=%ld asc=%.4f desc=%.4f lead=%.4f cap=%.4f xh=%.4f ulp=%.4f ult=%.4f slant=%.4f\n",
           label, ps, CTFontGetSize(f), CTFontGetUnitsPerEm(f), (long)CTFontGetGlyphCount(f),
           CTFontGetAscent(f), CTFontGetDescent(f), CTFontGetLeading(f), CTFontGetCapHeight(f),
           CTFontGetXHeight(f), CTFontGetUnderlinePosition(f), CTFontGetUnderlineThickness(f),
           CTFontGetSlantAngle(f));
    CGAffineTransform m = CTFontGetMatrix(f);
    printf("metric %s matrix: %.4f,%.4f %.4f,%.4f %.4f,%.4f\n", label, m.a, m.b, m.c, m.d, m.tx, m.ty);
    boundsStr("metric bbox", CTFontGetBoundingBox(f));
    unichar chars[] = { 'A', 'V', 'T', 'o', 'f', 'i', ' ', 0x00E9, 0x6F22 };
    CGGlyph glyphs[9] = { 0 };
    bool all = CTFontGetGlyphsForCharacters(f, chars, glyphs, 9);
    printf("metric %s glyphs: all=%d", label, all ? 1 : 0);
    for (int i = 0; i < 9; i++) printf(" %04x=%u", (unsigned)chars[i], (unsigned)glyphs[i]);
    printf("\n");
    CGSize adv[9] = { { 0, 0 } };
    double total = CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, glyphs, adv, 9);
    printf("metric %s adv: total=%.4f", label, total);
    for (int i = 0; i < 9; i++) printf(" %.4f", adv[i].width);
    printf("\n");
    CGSize vadv[9] = { { 0, 0 } };
    double vtotal = CTFontGetAdvancesForGlyphs(f, kCTFontOrientationVertical, glyphs, vadv, 9);
    printf("metric %s vadv: total=%.4f", label, vtotal);
    for (int i = 0; i < 9; i++) printf(" %.4f,%.4f", vadv[i].width, vadv[i].height);
    printf("\n");
    CGRect rects[9];
    CGRect br = CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationHorizontal, glyphs, rects, 9);
    printf("metric %s bbox-all: %.4f,%.4f %.4fx%.4f\n", label, br.origin.x, br.origin.y, br.size.width, br.size.height);
    for (int i = 0; i < 9; i++)
        printf("metric %s bbox %d: %.4f,%.4f %.4fx%.4f\n", label, i, rects[i].origin.x, rects[i].origin.y,
               rects[i].size.width, rects[i].size.height);
    CGRect vrects[9];
    CGRect vbr = CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationVertical, glyphs, vrects, 9);
    printf("metric %s vbbox-all: %.4f,%.4f %.4fx%.4f\n", label, vbr.origin.x, vbr.origin.y, vbr.size.width, vbr.size.height);
    for (int i = 0; i < 9; i++)
        printf("metric %s vbbox %d: %.4f,%.4f %.4fx%.4f\n", label, i, vrects[i].origin.x, vrects[i].origin.y,
               vrects[i].size.width, vrects[i].size.height);
    CGRect orects[9];
    CGRect ob = CTFontGetOpticalBoundsForGlyphs(f, glyphs, orects, 9, 0);
    printf("metric %s obbox-all: %.4f,%.4f %.4fx%.4f\n", label, ob.origin.x, ob.origin.y, ob.size.width, ob.size.height);
    for (int i = 0; i < 9; i++)
        printf("metric %s obbox %d: %.4f,%.4f %.4fx%.4f\n", label, i, orects[i].origin.x, orects[i].origin.y,
               orects[i].size.width, orects[i].size.height);
    CGSize trans[9] = { { 0, 0 } };
    CTFontGetVerticalTranslationsForGlyphs(f, glyphs, trans, 9);
    printf("metric %s vtrans:", label);
    for (int i = 0; i < 9; i++) printf(" %.4f,%.4f", trans[i].width, trans[i].height);
    printf("\n");
    CFStringRef gn[] = { CFSTR(".notdef"), CFSTR("A"), CFSTR("space"), CFSTR("zzz-no-glyph") };
    printf("metric %s glyphnames:", label);
    for (int i = 0; i < 4; i++) printf(" %u", (unsigned)CTFontGetGlyphWithName(f, gn[i]));
    printf("\n");
    CFArrayRef axes = CTFontCopyVariationAxes(f);
    printf("metric %s axes=%ld\n", label, axes ? (long)CFArrayGetCount(axes) : -1);
    if (axes) CFRelease(axes);
    CFRelease(f);
}

// ------------------------------------------------------- truncation / tabs --
static void truncationCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("trunc: null font\n"); return; }
    CFStringRef hs = CFStringCreateWithCString(NULL, "Hello World", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(hs, f);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    double W = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    CFStringRef ts1 = CFStringCreateWithCString(NULL, "\xE2\x80\xA6", kCFStringEncodingUTF8);
    CFStringRef ts3 = CFStringCreateWithCString(NULL, "...", kCFStringEncodingUTF8);
    CTLineRef tok1 = CTLineCreateWithAttributedString(attrString(ts1, f));
    CTLineRef tok3 = CTLineCreateWithAttributedString(attrString(ts3, f));
    double T1 = CTLineGetTypographicBounds(tok1, NULL, NULL, NULL);
    double T3 = CTLineGetTypographicBounds(tok3, NULL, NULL, NULL);
    printf("trunc: W=%.4f T1=%.4f T3=%.4f\n", W, T1, T3);
    double widths[] = { -1, 0, T1 - 0.1, T1, W * 0.5, W - 0.1, W };
    CTLineTruncationType types[] = { kCTLineTruncationEnd, kCTLineTruncationStart, kCTLineTruncationMiddle };
    const char *tn[] = { "end", "start", "middle" };
    CTLineRef tokens[] = { NULL, tok1, tok3 };
    const char *tkn[] = { "none", "ell", "dots" };
    for (int i = 0; i < 7; i++) for (int t = 0; t < 3; t++) for (int k = 0; k < 3; k++) {
        CTLineRef tl = CTLineCreateTruncatedLine(line, widths[i], types[t], tokens[k]);
        char tag[128];
        snprintf(tag, sizeof(tag), "trunc-%s-%d-%s", tn[t], (int)(widths[i] * 100), tkn[k]);
        MARK(tag);
        GUARD(tag, dumpRuns(tag, tl, 0, 0));
        if (tl) CFRelease(tl);
    }
    CFStringRef one = CFStringCreateWithCString(NULL, "A", kCFStringEncodingUTF8);
    CFStringRef two = CFStringCreateWithCString(NULL, "AV", kCFStringEncodingUTF8);
    CTLineRef l1 = CTLineCreateWithAttributedString(attrString(one, f));
    CTLineRef l2 = CTLineCreateWithAttributedString(attrString(two, f));
    CTLineRef m1 = CTLineCreateTruncatedLine(l1, 100, kCTLineTruncationMiddle, tok1);
    CTLineRef m2 = CTLineCreateTruncatedLine(l2, 100, kCTLineTruncationMiddle, tok1);
    CTLineRef m3 = CTLineCreateTruncatedLine(l2, 5, kCTLineTruncationMiddle, tok1);
    dumpRuns("trunc-one-mid", m1, 0, 0);
    dumpRuns("trunc-two-mid", m2, 0, 0);
    dumpRuns("trunc-two-mid-tight", m3, 0, 0);
    if (m1) CFRelease(m1);
    if (m2) CFRelease(m2);
    if (m3) CFRelease(m3);
    CFRelease(l1); CFRelease(l2);
    CFRelease(one); CFRelease(two);
    CFRelease(tok1); CFRelease(tok3);
    CFRelease(ts1); CFRelease(ts3);
    CFRelease(line); CFRelease(as); CFRelease(hs); CFRelease(f);
}

static void tabCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("tabs: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "a\tb\tc\td", kCFStringEncodingUTF8);
    CFAttributedStringRef base = attrString(s, f);
    dumpRuns("tabs-default", CTLineCreateWithAttributedString(base), 0, 0);
    CTTextTabRef tabs[2];
    tabs[0] = CTTextTabCreate(kCTTextAlignmentRight, 100, NULL);
    tabs[1] = CTTextTabCreate(kCTTextAlignmentLeft, 160, NULL);
    printf("tab get: right loc=%.4f align=%u opts=%p; left loc=%.4f align=%u\n",
           CTTextTabGetLocation(tabs[0]), (unsigned)CTTextTabGetAlignment(tabs[0]),
           (void *)CTTextTabGetOptions(tabs[0]), CTTextTabGetLocation(tabs[1]),
           (unsigned)CTTextTabGetAlignment(tabs[1]));
    CFArrayRef ta = CFArrayCreate(NULL, (const void **)tabs, 2, &kCFTypeArrayCallBacks);
    double dti = 28;
    CTParagraphStyleSetting set[2];
    set[0].spec = kCTParagraphStyleSpecifierTabStops;
    set[0].valueSize = sizeof(ta);
    set[0].value = &ta;
    set[1].spec = kCTParagraphStyleSpecifierDefaultTabInterval;
    set[1].valueSize = sizeof(dti);
    set[1].value = &dti;
    CTParagraphStyleRef ps = CTParagraphStyleCreate(set, 2);
    CFArrayRef got = NULL;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierTabStops, sizeof(got), &got);
    printf("tabs get: ok=%d n=%ld loc0=%.4f align0=%u\n", ok ? 1 : 0, got ? (long)CFArrayGetCount(got) : -1,
           got ? CTTextTabGetLocation((CTTextTabRef)CFArrayGetValueAtIndex(got, 0)) : -1,
           got ? (unsigned)CTTextTabGetAlignment((CTTextTabRef)CFArrayGetValueAtIndex(got, 0)) : 99);
    double gotdti = -1;
    CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierDefaultTabInterval, sizeof(gotdti), &gotdti);
    printf("tabs get dti: %.4f\n", gotdti);
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutableCopy(NULL, 0, base);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, CFAttributedStringGetLength(mas)),
                                   kCTParagraphStyleAttributeName, ps);
    CTLineRef tl = CTLineCreateWithAttributedString(mas);
    dumpRuns("tabs-stops", tl, 0, 0);
    for (CFIndex i = 0; i <= 7; i++) {
        CGFloat sec = 0;
        printf("tabs off%ld=%.4f sec=%.4f\n", (long)i, CTLineGetOffsetForStringIndex(tl, i, &sec), sec);
    }
    CFRelease(tl);
    CFRelease(mas);
    CFRelease(ps);
    CFRelease(ta);
    CFRelease(tabs[0]); CFRelease(tabs[1]);
    CFStringRef s2 = CFStringCreateWithCString(NULL, "\t\tX", kCFStringEncodingUTF8);
    CFAttributedStringRef as2 = attrString(s2, f);
    dumpRuns("tabs-lead", CTLineCreateWithAttributedString(as2), 0, 0);
    CFRelease(as2); CFRelease(s2);
    CFStringRef s3 = CFStringCreateWithCString(NULL, "a\tXYZ\tb", kCFStringEncodingUTF8);
    CFAttributedStringRef as3 = attrString(s3, f);
    CTTextTabRef ct = CTTextTabCreate(kCTTextAlignmentCenter, 100, NULL);
    CFArrayRef ca = CFArrayCreate(NULL, (const void **)&ct, 1, &kCFTypeArrayCallBacks);
    CTParagraphStyleSetting cset;
    cset.spec = kCTParagraphStyleSpecifierTabStops;
    cset.valueSize = sizeof(ca);
    cset.value = &ca;
    CTParagraphStyleRef cps = CTParagraphStyleCreate(&cset, 1);
    CFMutableAttributedStringRef cmas = CFAttributedStringCreateMutableCopy(NULL, 0, as3);
    CFAttributedStringSetAttribute(cmas, CFRangeMake(0, CFAttributedStringGetLength(cmas)),
                                   kCTParagraphStyleAttributeName, cps);
    dumpRuns("tabs-center", CTLineCreateWithAttributedString(cmas), 0, 0);
    CFRelease(cmas); CFRelease(cps); CFRelease(ca); CFRelease(ct);
    CFRelease(as3); CFRelease(s3);
    CFRelease(base); CFRelease(s); CFRelease(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, watchdog);
    alarm(60);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    MARK("breaks");
    GUARD("breaks", breakEdges(dir));
    MARK("attrs");
    GUARD("attrs", attributeCases(dir));
    MARK("descriptor");
    GUARD("descriptor", descriptorCases(dir));
    MARK("metrics");
    GUARD("metrics", metricFont(dir, @"Inter-Regular.ttf"));
    GUARD("metrics", metricFont(dir, @"Tahoma.ttf"));
    MARK("trunc");
    GUARD("trunc", truncationCases(dir));
    MARK("tabs");
    GUARD("tabs", tabCases(dir));
    printf("done\n");
    [pool release];
    return 0;
}
