// SPDX-License-Identifier: MPL-2.0
// F162 host/guest differential probe: extends F158 (included below, its main
// renamed) with the next families: deeper line breaking and typesetter
// fitting, run-attribute values, descriptor copy/matching, metrics, optical
// bounds, truncation, tab stops, justification, line bounds/carets and
// framesetter fitting, plus the known F158 differences that are pinnable with
// repo fonts: vertical forms, default-ignorable glyphs, astral surrogate
// mapping and variable-font axes/variations. Every expected value is whatever
// the macOS host prints; two identical host runs are the golden.
// Usage: F162-ctprobe <fontdir>
#define main f158_probe_main
#include "../F158-probe/F158-ctprobe.m"
#undef main

// Declared in newer CoreText headers than this SDK ships; the host and the
// guest CoreText both export them.
extern bool CTLineIsRightToLeft(CTLineRef line);
extern CFStringRef CTFrameCopyVisibleString(CTFrameRef frameRef);
extern CGFloat CTFontGetMaximumAdvance(CTFontRef font);
extern CTFontSymbolicTraits CTFontDescriptorGetSymbolicTraits(CTFontDescriptorRef descriptor);

// ------------------------------------------------------------- helpers ----
static void shortVal(CFTypeRef v) {
    if (v == NULL) { printf(" null"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFNumberGetTypeID()) {
        double d = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        printf(" n%.4f", d);
    } else if (t == CFStringGetTypeID()) {
        char b[128] = "?";
        CFStringGetCString((CFStringRef)v, b, sizeof(b), kCFStringEncodingUTF8);
        printf(" s'%s'", b);
    } else if (v == kCFBooleanTrue || v == kCFBooleanFalse) {
        printf(" b%d", v == kCFBooleanTrue ? 1 : 0);
    } else {
        printf(" t%lu", (unsigned long)t);
    }
}

static void lineVal(const char *tag, CFTypeRef v) {
    printf("%s:", tag);
    if (v && CFGetTypeID(v) == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)v;
        printf(" n=%ld", (long)CFArrayGetCount(a));
        for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 12; i++) shortVal(CFArrayGetValueAtIndex(a, i));
    } else if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
        CFDictionaryRef d = (CFDictionaryRef)v;
        printf(" n=%ld", (long)CFDictionaryGetCount(d));
        CFIndex n = CFDictionaryGetCount(d);
        if (n > 0 && n < 64) {
            const void **keys = calloc((size_t)n, sizeof(void *)), **vals = calloc((size_t)n, sizeof(void *));
            CFDictionaryGetKeysAndValues(d, keys, vals);
            for (CFIndex i = 0; i < n; i++) { printf(" k"); shortVal(keys[i]); printf("="); shortVal(vals[i]); }
            free(keys); free(vals);
        }
    } else {
        shortVal(v);
    }
    printf("\n");
}

static void colorVal(const char *tag, CGColorRef c) {
    if (c == NULL) { printf("%s: null\n", tag); return; }
    size_t n = CGColorGetNumberOfComponents(c);
    const CGFloat *p = CGColorGetComponents(c);
    printf("%s: n=%zu", tag, n);
    for (size_t i = 0; i < n && i < 8; i++) printf(" %.4f", p ? p[i] : -1.0);
    printf("\n");
}

static void attrVal(const char *tag, CFAttributedStringRef as, CFStringRef key, CFIndex idx) {
    CFTypeRef v = as ? CFAttributedStringGetAttribute(as, idx, key, NULL) : NULL;
    lineVal(tag, v);
}

static CTLineRef lineWithPairs(CFStringRef text, CTFontRef font, const void **keys, const void **vals, CFIndex n) {
    if (text == NULL || font == NULL) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, n + 1, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kCTFontAttributeName, font);
    for (CFIndex i = 0; i < n; i++) CFDictionarySetValue(d, keys[i], vals[i]);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, d);
    CFRelease(d);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (as) CFRelease(as);
    return line;
}

static void dumpLine(const char *tag, CTLineRef line, int attrs) {
    MARK(tag);
    GUARD(tag, dumpRuns(tag, line, 0, attrs));
}

// Copies and releases a +1 CFString into buf ("null" for NULL).
static void takeStr(CFStringRef s, char *buf, size_t n) {
    strlcpy(buf, "null", n);
    if (s) { CFStringGetCString(s, buf, n, kCFStringEncodingUTF8); CFRelease(s); }
}

// ---------------------------------------------------------- breaking more --
static void breaksMore(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    static const char *cases[][2] = {
        { "empty", "" },
        { "one-space", " " },
        { "all-spaces", "    " },
        { "one-tab", "\t" },
        { "nel", "ab\xC2\x85" "cd" },
        { "vt", "ab\x0B" "cd" },
        { "ff", "ab\x0C" "cd" },
        { "zwsp", "ab\xE2\x80\x8B" "cd" },
        { "wj", "ab\xE2\x81\xA0" "cd" },
        { "zwnj", "ab\xE2\x80\x8C" "cd" },
        { "zwj", "ab\xE2\x80\x8D" "cd" },
        { "shy", "co\xC2\xAD" "op" },
        { "emdash", "a\xE2\x80\x94" "b" },
        { "tab-word", "ab\tcd" },
        { "mixed-lf-tab", "ab\n\tcd" },
        { "spaces-lf", "ab  \n  cd" },
        { "crlf-single", "ab\r\ncd" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char tag[64];
        snprintf(tag, sizeof(tag), "brk2-%s", cases[i][0]);
        MARK(tag);
        GUARD(tag, breakCase(cases[i][0], f, cases[i][1]));
    }
    if (f) CFRelease(f);
    if (tah) {
        static const char *more[][2] = {
            { "hebrew", "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D \xD7\xA2\xD7\x95\xD7\x9C\xD7\x9D" },
            { "arabic-tab", "\xD8\xA8\xD8\xB3\xD9\x85\t\xD8\xA7\xD9\x84\xD9\x84\xD9\x87" },
            { "thai", "\xE0\xB8\xA0\xE0\xB8\xB2\xE0\xB8\xA9\xE0\xB8\xB2\xE0\xB9\x84\xE0\xB8\x97\xE0\xB8\xA2" },
        };
        for (size_t i = 0; i < sizeof(more) / sizeof(more[0]); i++) {
            char tag[64];
            snprintf(tag, sizeof(tag), "brk2-%s", more[i][0]);
            MARK(tag);
            GUARD(tag, breakCase(more[i][0], tah, more[i][1]));
        }
        CFRelease(tah);
    }
}

// --------------------------------------------------------- fitting more ---
static void fittingOne(const char *name, CTTypesetterRef ts, CFIndex len) {
    for (CFIndex k = 1; k <= len && k <= 8; k++) {
        CTLineRef p = CTTypesetterCreateLine(ts, CFRangeMake(0, k));
        double wk = p ? CTLineGetTypographicBounds(p, NULL, NULL, NULL) : 0;
        if (p) CFRelease(p);
        printf("fit %s k=%ld wk=%.4f: lo=%.0f at=%ld below=%ld above=%ld cl=%ld clbelow=%ld",
               name, (long)k, wk, -0.001,
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk),
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk - 0.001),
               (long)CTTypesetterSuggestLineBreak(ts, 0, wk + 0.001),
               (long)CTTypesetterSuggestClusterBreak(ts, 0, wk),
               (long)CTTypesetterSuggestClusterBreak(ts, 0, wk - 0.001));
        if (k >= 2) {
            printf(" off5=%ld off5c=%ld",
                   (long)CTTypesetterSuggestLineBreakWithOffset(ts, 0, wk, 5),
                   (long)CTTypesetterSuggestClusterBreakWithOffset(ts, 0, wk, 5));
        }
        printf("\n");
    }
    double full = 0;
    CTLineRef all = CTTypesetterCreateLine(ts, CFRangeMake(0, len));
    if (all) { full = CTLineGetTypographicBounds(all, NULL, NULL, NULL); CFRelease(all); }
    printf("fit %s full=%.4f\n", name, full);
    for (int step = 1; step <= 4; step++) {
        double width = full * step / 4.0;
        CFIndex start = 0;
        printf("fitwalk %s step=%d width=%.4f:", name, step, width);
        for (int lineNo = 0; lineNo < 6 && start < len; lineNo++) {
            CFIndex lb = CTTypesetterSuggestLineBreak(ts, start, width);
            if (lb <= 0) { printf(" stop@%ld", (long)start); break; }
            CTLineRef l = CTTypesetterCreateLine(ts, CFRangeMake(start, lb));
            CFRange r = l ? CTLineGetStringRange(l) : CFRangeMake(-1, -1);
            double w = l ? CTLineGetTypographicBounds(l, NULL, NULL, NULL) : 0;
            if (l) CFRelease(l);
            printf(" [%ld+%ld r=%ld,%ld w=%.4f]", (long)start, (long)lb, (long)r.location, (long)r.length, w);
            start += lb;
        }
        printf("\n");
    }
    for (double off = -5; off <= 5; off += 5) {
        CTLineRef l = CTTypesetterCreateLineWithOffset(ts, CFRangeMake(0, len < 4 ? len : 4), off);
        char tag[64];
        snprintf(tag, sizeof(tag), "fitline-off%.0f", off);
        dumpLine(tag, l, 0);
        if (l) CFRelease(l);
    }
}

static void fittingMore(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f) {
        CFStringRef s = CFStringCreateWithCString(NULL, "Hello World", kCFStringEncodingUTF8);
        CFAttributedStringRef as = attrString(s, f);
        CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
        MARK("fitting-latin");
        GUARD("fitting-latin", fittingOne("latin", ts, CFStringGetLength(s)));
        CFRelease(ts); CFRelease(as); CFRelease(s);
        CFRelease(f);
    }
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        CFStringRef s = CFStringCreateWithCString(NULL, "\xD8\xA8\xD8\xB3\xD9\x85 \xD8\xA7\xD9\x84\xD9\x84\xD9\x87", kCFStringEncodingUTF8);
        CFAttributedStringRef as = attrString(s, tah);
        CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
        MARK("fitting-arabic");
        GUARD("fitting-arabic", fittingOne("arabic", ts, CFStringGetLength(s)));
        CFRelease(ts); CFRelease(as); CFRelease(s);
        CFRelease(tah);
    }
}

// ---------------------------------------------------- run attribute values --
static void attrMore(NSString *dir) {
    CTFontRef reg = fontFromFile(dir, @"Inter-Regular.ttf");
    if (reg == NULL) { printf("attr2: null font\n"); return; }
    CFStringRef av = CFStringCreateWithCString(NULL, "AV", kCFStringEncodingUTF8);

    CGColorRef red = CGColorCreateGenericRGB(1, 0, 0, 1);
    CGColorRef blue = CGColorCreateGenericRGB(0, 0, 1, 0.5);
    const void *k1[] = { kCTForegroundColorAttributeName, kCTBackgroundColorAttributeName };
    const void *v1[] = { red, blue };
    CTLineRef l = lineWithPairs(av, reg, k1, v1, 2);
    dumpLine("attr2-colors", l, 1);
    if (l) CFRelease(l);

    double stroke = 2.0;
    CFNumberRef nstroke = CFNumberCreate(NULL, kCFNumberDoubleType, &stroke);
    const void *k2[] = { kCTStrokeWidthAttributeName, kCTStrokeColorAttributeName };
    const void *v2[] = { nstroke, red };
    l = lineWithPairs(av, reg, k2, v2, 2);
    dumpLine("attr2-stroke", l, 1);
    if (l) CFRelease(l);

    int under = 1;
    CFNumberRef nunder = CFNumberCreate(NULL, kCFNumberIntType, &under);
    const void *k3[] = { kCTUnderlineStyleAttributeName, kCTUnderlineColorAttributeName };
    const void *v3[] = { nunder, blue };
    l = lineWithPairs(av, reg, k3, v3, 2);
    dumpLine("attr2-underline", l, 1);
    if (l) CFRelease(l);

    int sup = 1;
    CFNumberRef nsup = CFNumberCreate(NULL, kCFNumberIntType, &sup);
    const void *k4[] = { kCTSuperscriptAttributeName };
    const void *v4[] = { nsup };
    l = lineWithPairs(av, reg, k4, v4, 1);
    dumpLine("attr2-superscript", l, 1);
    if (l) CFRelease(l);

    int wd[2] = { 0, 1 };
    CFNumberRef w0 = CFNumberCreate(NULL, kCFNumberIntType, &wd[0]);
    CFNumberRef w1 = CFNumberCreate(NULL, kCFNumberIntType, &wd[1]);
    CFArrayRef wdArr0 = CFArrayCreate(NULL, (const void **)&w0, 1, &kCFTypeArrayCallBacks);
    CFArrayRef wdArr1 = CFArrayCreate(NULL, (const void **)&w1, 1, &kCFTypeArrayCallBacks);
    const void *k5[] = { kCTWritingDirectionAttributeName };
    const void *v5[] = { wdArr0 };
    l = lineWithPairs(av, reg, k5, v5, 1);
    dumpLine("attr2-writing-0", l, 1);
    if (l) CFRelease(l);
    v5[0] = wdArr1;
    l = lineWithPairs(av, reg, k5, v5, 1);
    dumpLine("attr2-writing-1", l, 1);
    if (l) CFRelease(l);

    int interval = 0;
    CFNumberRef nint = CFNumberCreate(NULL, kCFNumberIntType, &interval);
    CTParagraphStyleSetting pset[1];
    pset[0].spec = kCTParagraphStyleSpecifierAlignment;
    pset[0].valueSize = sizeof(int);
    pset[0].value = &interval;
    CTParagraphStyleRef ps = CTParagraphStyleCreate(pset, 1);
    const void *k6[] = { kCTParagraphStyleAttributeName };
    const void *v6[] = { ps };
    l = lineWithPairs(av, reg, k6, v6, 1);
    dumpLine("attr2-paragraph", l, 1);
    if (l) CFRelease(l);
    CFRelease(ps);

    CFStringRef lang = CFStringCreateWithCString(NULL, "en", kCFStringEncodingUTF8);
    const void *k7[] = { kCTLanguageAttributeName };
    const void *v7[] = { lang };
    l = lineWithPairs(av, reg, k7, v7, 1);
    dumpLine("attr2-language", l, 1);
    if (l) CFRelease(l);
    CFRelease(lang);

    int shape = 1;
    CFNumberRef nshape = CFNumberCreate(NULL, kCFNumberIntType, &shape);
    const void *k8[] = { kCTCharacterShapeAttributeName };
    const void *v8[] = { nshape };
    l = lineWithPairs(av, reg, k8, v8, 1);
    dumpLine("attr2-shape", l, 1);
    if (l) CFRelease(l);
    CFRelease(nshape);

    CFStringRef term = CFStringCreateWithCString(NULL, ",", kCFStringEncodingUTF8);
    const void *k9[] = { kCTTabColumnTerminatorsAttributeName };
    const void *v9[] = { term };
    l = lineWithPairs(av, reg, k9, v9, 1);
    dumpLine("attr2-tabterm", l, 1);
    if (l) CFRelease(l);
    CFRelease(term);

    double off = -2.0;
    CFNumberRef noff = CFNumberCreate(NULL, kCFNumberDoubleType, &off);
    const void *k10[] = { kCTBaselineOffsetAttributeName };
    const void *v10[] = { noff };
    l = lineWithPairs(av, reg, k10, v10, 1);
    dumpLine("attr2-baseline-neg", l, 1);
    if (l) CFRelease(l);
    CFRelease(noff);

    // Mixed ranges: the run splits and the values follow the ranges.
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), av);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 2), kCTFontAttributeName, reg);
    double kk = 4.5;
    CFNumberRef nk = CFNumberCreate(NULL, kCFNumberDoubleType, &kk);
    CFAttributedStringSetAttribute(mas, CFRangeMake(1, 1), kCTKernAttributeName, nk);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, 1), kCTUnderlineStyleAttributeName, nunder);
    dumpLine("attr2-mixed", CTLineCreateWithAttributedString(mas), 1);
    CFRelease(nk);

    CFRelease(wdArr0); CFRelease(wdArr1); CFRelease(w0); CFRelease(w1); CFRelease(nsup);
    CFRelease(nunder);
    CFRelease(nstroke);
    CFRelease(av); CFRelease(reg);
    if (red) CFRelease(red);
    if (blue) CFRelease(blue);
}

// ------------------------------------------------------- descriptor more --
static void descriptorMore(NSString *dir) {
    NSURL *url = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"InterVariable.ttf"]];
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    if (descs == NULL || CFArrayGetCount(descs) == 0) {
        printf("desc2: none\n");
        if (descs) CFRelease(descs);
        return;
    }
    CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0);
    printf("desc2 url count=%ld\n", (long)CFArrayGetCount(descs));
    CFArrayRef m = CTFontDescriptorCreateMatchingFontDescriptors(d, NULL);
    printf("desc2 plural url: n=%ld", m ? (long)CFArrayGetCount(m) : -1);
    if (m && CFArrayGetCount(m) <= 4) {
        for (CFIndex i = 0; i < CFArrayGetCount(m); i++) {
            CTFontDescriptorRef e = (CTFontDescriptorRef)CFArrayGetValueAtIndex(m, i);
            CFTypeRef nm = CTFontDescriptorCopyAttribute(e, kCTFontNameAttribute);
            CFTypeRef fm = CTFontDescriptorCopyAttribute(e, kCTFontFamilyNameAttribute);
            printf(" [%s/%s]", nm ? [(NSString *)nm UTF8String] : "-", fm ? [(NSString *)fm UTF8String] : "-");
            if (nm) CFRelease(nm);
            if (fm) CFRelease(fm);
        }
    }
    printf("\n");
    if (m) CFRelease(m);

    CTFontDescriptorRef fam = CTFontDescriptorCreateCopyWithFamily(d, CFSTR("Inter"));
    CFTypeRef fv = fam ? CTFontDescriptorCopyAttribute(fam, kCTFontFamilyNameAttribute) : NULL;
    cfstr("desc2 copy-family", (CFStringRef)fv);
    if (fv) CFRelease(fv);
    CTFontDescriptorRef famMatch = fam ? CTFontDescriptorCreateMatchingFontDescriptor(fam, NULL) : NULL;
    printf("desc2 family match: %s\n", famMatch ? "yes" : "null");
    if (famMatch) CFRelease(famMatch);
    if (fam) CFRelease(fam);

    CTFontDescriptorRef sym = CTFontDescriptorCreateCopyWithSymbolicTraits(d, kCTFontTraitBold, kCTFontTraitBold);
    printf("desc2 symbols: %u copy=%u\n", (unsigned)CTFontDescriptorGetSymbolicTraits(d),
           (unsigned)(sym ? CTFontDescriptorGetSymbolicTraits(sym) : 0));
    if (sym) CFRelease(sym);

    CTFontRef vf = CTFontCreateWithFontDescriptor(d, 17, NULL);
    CFArrayRef axes = vf ? CTFontCopyVariationAxes(vf) : NULL;
    if (axes && CFArrayGetCount(axes) > 0) {
        CFDictionaryRef ax = (CFDictionaryRef)CFArrayGetValueAtIndex(axes, 0);
        CFTypeRef idv = CFDictionaryGetValue(ax, kCTFontVariationAxisIdentifierKey);
        printf("desc2 axis0 id:");
        shortVal(idv);
        printf("\n");
        CTFontDescriptorRef var = idv ? CTFontDescriptorCreateCopyWithVariation(d, (CFNumberRef)idv, 42.0) : NULL;
        CFTypeRef vv = var ? CTFontDescriptorCopyAttribute(var, kCTFontVariationAttribute) : NULL;
        lineVal("desc2 variation", vv);
        if (vv) CFRelease(vv);
        if (var) {
            CTFontRef vfont = CTFontCreateWithFontDescriptor(var, 17, NULL);
            CGGlyph g = 0;
            unichar c = 'A';
            if (vfont) CTFontGetGlyphsForCharacters(vfont, &c, &g, 1);
            CGSize a = { 0, 0 };
            if (vfont) CTFontGetAdvancesForGlyphs(vfont, kCTFontOrientationHorizontal, &g, &a, 1);
            char psbuf[128];
            takeStr(vfont ? CTFontCopyPostScriptName(vfont) : NULL, psbuf, sizeof(psbuf));
            printf("desc2 variation font: ps=%s advA=%.4f\n", psbuf, a.width);
            if (vfont) CFRelease(vfont);
            CFRelease(var);
        }
    }
    if (axes) CFRelease(axes);
    if (vf) CFRelease(vf);

    CFStringRef nofam = CFSTR("NoSuchFamilyZZ");
    CFDictionaryRef noneDict = CFDictionaryCreate(NULL, (const void **)&kCTFontFamilyNameAttribute,
                                                  (const void **)&nofam, 1,
                                                  &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef none = CTFontDescriptorCreateWithAttributes(noneDict);
    CFArrayRef nm = CTFontDescriptorCreateMatchingFontDescriptors(none, NULL);
    printf("desc2 no-match: n=%ld\n", nm ? (long)CFArrayGetCount(nm) : -1);
    if (nm) CFRelease(nm);
    if (none) CFRelease(none);
    CFRelease(noneDict);

    CFNumberRef n20 = CFNumberCreate(NULL, kCFNumberIntType, &(int){20});
    CFStringRef rk[] = { kCTFontFamilyNameAttribute, kCTFontSizeAttribute };
    CFTypeRef rv[] = { CFSTR("Inter"), n20 };
    CFDictionaryRef rdict = CFDictionaryCreate(NULL, (const void **)rk, (const void **)rv, 2,
                                               &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef rd = CTFontDescriptorCreateWithAttributes(rdict);
    CTFontDescriptorRef rdCopy = CTFontDescriptorCreateWithAttributes(rdict);
    CFDictionaryRef sizeDict = CFDictionaryCreate(NULL, (const void **)&kCTFontSizeAttribute,
                                                  (const void **)&n20, 1,
                                                  &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef rd2 = CTFontDescriptorCreateCopyWithAttributes(rd, sizeDict);
    printf("desc2 equal: same=%d copied=%d\n", CFEqual(rd, rdCopy) ? 1 : 0, CFEqual(rd, rd2) ? 2 : 0);
    CFTypeRef loc = CTFontDescriptorCopyLocalizedAttribute(rd, kCTFontFamilyNameAttribute, NULL);
    cfstr("desc2 localized family", (CFStringRef)loc);
    if (loc) CFRelease(loc);
    CFRelease(sizeDict);
    if (rd2) CFRelease(rd2);
    if (rdCopy) CFRelease(rdCopy);
    if (rd) CFRelease(rd);
    CFRelease(rdict);
    CFRelease(n20);
    CFRelease(descs);
}

// ---------------------------------------------------------- metrics more --
static void variationAxes(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"InterVariable.ttf");
    if (f == NULL) { printf("var: null font\n"); return; }
    char psbuf[128];
    takeStr(CTFontCopyPostScriptName(f), psbuf, sizeof(psbuf));
    printf("var ps=%s size=%.4f\n", psbuf, CTFontGetSize(f));
    CFArrayRef axes = CTFontCopyVariationAxes(f);
    printf("var axes n=%ld\n", axes ? (long)CFArrayGetCount(axes) : -1);
    if (axes) {
        for (CFIndex i = 0; i < CFArrayGetCount(axes); i++) {
            CFDictionaryRef ax = (CFDictionaryRef)CFArrayGetValueAtIndex(axes, i);
            printf("var axis%ld:", (long)i);
            const void *keys[] = { kCTFontVariationAxisNameKey, kCTFontVariationAxisIdentifierKey,
                                   kCTFontVariationAxisMinimumValueKey, kCTFontVariationAxisMaximumValueKey,
                                   kCTFontVariationAxisDefaultValueKey };
            const char *tags[] = { "name", "id", "min", "max", "def" };
            for (int k = 0; k < 5; k++) {
                printf(" %s=", tags[k]);
                shortVal(ax ? CFDictionaryGetValue(ax, keys[k]) : NULL);
            }
            printf("\n");
        }
        CFDictionaryRef ax0 = (CFDictionaryRef)CFArrayGetValueAtIndex(axes, 0);
        CFNumberRef id0 = (CFNumberRef)CFDictionaryGetValue(ax0, kCTFontVariationAxisIdentifierKey);
        const void *vk = kCTFontVariationAttribute;
        double fortytwo = 42.0;
        CFNumberRef n42 = CFNumberCreate(NULL, kCFNumberDoubleType, &fortytwo);
        CFDictionaryRef inner = id0 ? CFDictionaryCreate(NULL, (const void **)&id0, (const void **)&n42, 1,
                                                         &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : NULL;
        CFDictionaryRef vd = inner ? CFDictionaryCreate(NULL, &vk, (const void **)&inner, 1,
                                                        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : NULL;
        CTFontDescriptorRef base = CTFontCopyFontDescriptor(f);
        CTFontDescriptorRef varDesc = (base && vd) ? CTFontDescriptorCreateCopyWithAttributes(base, vd) : NULL;
        CTFontRef vf = varDesc ? CTFontCreateWithFontDescriptor(varDesc, 17, NULL) : NULL;
        if (vf) {
            unichar cs[] = { 'A', 'H', 'o', 'n' };
            CGGlyph gs[4] = { 0 };
            CGSize adv[4] = { { 0, 0 } };
            CTFontGetGlyphsForCharacters(vf, cs, gs, 4);
            CTFontGetAdvancesForGlyphs(vf, kCTFontOrientationHorizontal, gs, adv, 4);
            printf("var axis0=42 advances: %.4f %.4f %.4f %.4f\n", adv[0].width, adv[1].width, adv[2].width, adv[3].width);
            CFDictionaryRef got = CTFontCopyVariation(vf);
            lineVal("var variation42", got);
            if (got) CFRelease(got);
            CFRelease(vf);
        }
        if (varDesc) CFRelease(varDesc);
        if (base) CFRelease(base);
        CFRelease(axes);
    }
    for (double size = 10; size <= 100; size += 43) {
        CTFontRef s = fontFromFileSize(dir, @"InterVariable.ttf", size);
        if (s == NULL) continue;
        unichar cs[] = { 'A', 'H', 'o', 'n' };
        CGGlyph gs[4] = { 0 };
        CGSize adv[4] = { { 0, 0 } };
        CTFontGetGlyphsForCharacters(s, cs, gs, 4);
        CTFontGetAdvancesForGlyphs(s, kCTFontOrientationHorizontal, gs, adv, 4);
        CFDictionaryRef got = CTFontCopyVariation(s);
        printf("var size=%.4f advances: %.4f %.4f %.4f %.4f variation:", size, adv[0].width, adv[1].width, adv[2].width, adv[3].width);
        shortVal(got);
        printf("\n");
        if (got) CFRelease(got);
        CFRelease(s);
    }
    CFRelease(f);
}

static void metricsMore(NSString *dir) {
    variationAxes(dir);
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("metric2: null font\n"); return; }
    CFCharacterSetRef set = CTFontCopyCharacterSet(f);
    unichar probe[] = { 'A', 0x00E9, 0x6F22, 0x200B, '\t', ' ' };
    printf("metric2 charset: set=%d", set ? 1 : 0);
    for (int i = 0; i < 6; i++) printf(" %04x=%d", (unsigned)probe[i], set ? CFCharacterSetIsCharacterMember(set, probe[i]) : -1);
    printf("\n");
    if (set) CFRelease(set);
    printf("metric2 encoding=%u\n", (unsigned)CTFontGetStringEncoding(f));
    CFArrayRef langs = CTFontCopySupportedLanguages(f);
    printf("metric2 languages n=%ld", langs ? (long)CFArrayGetCount(langs) : -1);
    if (langs) for (CFIndex i = 0; i < CFArrayGetCount(langs) && i < 3; i++) printf(" %s", [(NSString *)CFArrayGetValueAtIndex(langs, i) UTF8String]);
    printf("\n");
    if (langs) CFRelease(langs);
    CFArrayRef feats = CTFontCopyFeatures(f);
    printf("metric2 features n=%ld", feats ? (long)CFArrayGetCount(feats) : -1);
    if (feats) {
        for (CFIndex i = 0; i < CFArrayGetCount(feats) && i < 6; i++) {
            CFDictionaryRef fd = (CFDictionaryRef)CFArrayGetValueAtIndex(feats, i);
            int t = -1, s = -1;
            CFNumberRef tn = (CFNumberRef)CFDictionaryGetValue(fd, kCTFontFeatureTypeIdentifierKey);
            CFNumberRef sn = (CFNumberRef)CFDictionaryGetValue(fd, kCTFontFeatureSelectorIdentifierKey);
            if (tn) CFNumberGetValue(tn, kCFNumberIntType, &t);
            if (sn) CFNumberGetValue(sn, kCFNumberIntType, &s);
            printf(" %d/%d", t, s);
        }
    }
    printf("\n");
    if (feats) CFRelease(feats);
    CFArrayRef fset = CTFontCopyFeatureSettings(f);
    printf("metric2 feature-settings n=%ld", fset ? (long)CFArrayGetCount(fset) : -1);
    if (fset) for (CFIndex i = 0; i < CFArrayGetCount(fset) && i < 4; i++) printf(" [%ld]", (long)i);
    printf("\n");
    if (fset) CFRelease(fset);
    printf("metric2 max-advance=%.4f\n", CTFontGetMaximumAdvance(f));
    CGGlyph ag = 0;
    unichar ac = 'A';
    CTFontGetGlyphsForCharacters(f, &ac, &ag, 1);
    CFStringRef gname = CTFontCopyNameForGlyph(f, ag);
    cfstr("metric2 name-for-glyph A", gname);
    if (gname) CFRelease(gname);
    CFDataRef cmap = CTFontCopyTable(f, 'cmap', kCTFontTableOptionNoOptions);
    printf("metric2 cmap len=%ld missing-table=%d\n", cmap ? (long)CFDataGetLength(cmap) : -1,
           CTFontHasTable(f, 'zzzz') ? 1 : 0);
    if (cmap) CFRelease(cmap);
    printf("metric2 tables: gsub=%d gpos=%d morx=%d opbd=%d kern=%d\n",
           CTFontHasTable(f, 'GSUB') ? 1 : 0, CTFontHasTable(f, 'GPOS') ? 1 : 0,
           CTFontHasTable(f, 'morx') ? 1 : 0, CTFontHasTable(f, 'opbd') ? 1 : 0,
           CTFontHasTable(f, 'kern') ? 1 : 0);
    CGGlyph fg = 0;
    unichar fc = 'f';
    CTFontGetGlyphsForCharacters(f, &fc, &fg, 1);
    CGFloat carets[8];
    CFIndex nc = CTFontGetLigatureCaretPositions(f, fg, carets, 8);
    printf("metric2 carets f: n=%ld", (long)nc);
    for (CFIndex i = 0; i < nc && i < 8; i++) printf(" %.4f", carets[i]);
    printf("\n");
    CFStringRef abc = CFStringCreateWithCString(NULL, "abc", kCFStringEncodingUTF8);
    CTFontRef forStr = CTFontCreateForString(f, abc, CFRangeMake(0, 3));
    char fsps[128];
    takeStr(forStr ? CTFontCopyPostScriptName(forStr) : NULL, fsps, sizeof(fsps));
    printf("metric2 create-for-string: ps=%s size=%.4f\n", fsps, forStr ? CTFontGetSize(forStr) : 0);
    if (forStr) CFRelease(forStr);
    CFRelease(abc);
    CGAffineTransform rot = CGAffineTransformMakeRotation(0.5);
    CTFontRef scaled = CTFontCreateCopyWithAttributes(f, 30, &rot, NULL);
    printf("metric2 copy-attrs: size=%.4f matrix=%.4f,%.4f,%.4f,%.4f,%.4f,%.4f asc=%.4f\n",
           scaled ? CTFontGetSize(scaled) : 0,
           scaled ? CTFontGetMatrix(scaled).a : 0, scaled ? CTFontGetMatrix(scaled).b : 0,
           scaled ? CTFontGetMatrix(scaled).c : 0, scaled ? CTFontGetMatrix(scaled).d : 0,
           scaled ? CTFontGetMatrix(scaled).tx : 0, scaled ? CTFontGetMatrix(scaled).ty : 0,
           scaled ? CTFontGetAscent(scaled) : 0);
    if (scaled) CFRelease(scaled);
    CTFontRef fam = CTFontCreateCopyWithFamily(f, 12, NULL, CFSTR("Inter"));
    char famps[128], famfam[128];
    takeStr(fam ? CTFontCopyPostScriptName(fam) : NULL, famps, sizeof(famps));
    takeStr(fam ? CTFontCopyFamilyName(fam) : NULL, famfam, sizeof(famfam));
    printf("metric2 copy-family: ps=%s family=%s size=%.4f\n", famps, famfam, fam ? CTFontGetSize(fam) : 0);
    if (fam) CFRelease(fam);
    CTFontRef bolded = CTFontCreateCopyWithSymbolicTraits(f, 0, NULL, kCTFontTraitBold, kCTFontTraitBold);
    char bps[128];
    takeStr(bolded ? CTFontCopyPostScriptName(bolded) : NULL, bps, sizeof(bps));
    printf("metric2 copy-bold: ps=%s traits=%u size=%.4f\n", bps,
           (unsigned)(bolded ? CTFontGetSymbolicTraits(bolded) : 0), bolded ? CTFontGetSize(bolded) : 0);
    if (bolded) CFRelease(bolded);
    CGGlyph g2[3] = { 0 };
    unichar c2[3] = { 'A', 0x00E9, 0x6F22 };
    CTFontGetGlyphsForCharacters(f, c2, g2, 3);
    for (int o = 0; o < 3; o++) {
        CGSize adv[3] = { { 0, 0 } };
        double tot = CTFontGetAdvancesForGlyphs(f, (CTFontOrientation)o, g2, adv, 3);
        printf("metric2 adv-orientation %d: total=%.4f %.4f %.4f %.4f\n", o, tot, adv[0].width, adv[1].width, adv[2].width);
    }
    CGRect unionRect = CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationHorizontal, g2, NULL, 3);
    boundsStr("metric2 bbox-union", unionRect);
    CGRect opt[3];
    CGRect optUnion = CTFontGetOpticalBoundsForGlyphs(f, g2, opt, 3, 0);
    boundsStr("metric2 obbox-union", optUnion);
    for (int i = 0; i < 3; i++) boundsStr("metric2 obbox", opt[i]);
    CGFontRef gfont = CTFontCopyGraphicsFont(f, NULL);
    printf("metric2 graphics-font upem=%u\n", gfont ? (unsigned)CGFontGetUnitsPerEm(gfont) : 0);
    CFRelease(f);
}

// ------------------------------------------------------ truncation more --
static void truncMore(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    CTFontRef bold = fontFromFile(dir, @"Inter-Bold.ttf");
    if (f == NULL) { printf("trunc2: null font\n"); return; }
    CFStringRef hs = CFStringCreateWithCString(NULL, "Hello World", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(hs, f);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    double W = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    CFStringRef ts1 = CFStringCreateWithCString(NULL, "\xE2\x80\xA6", kCFStringEncodingUTF8);
    CTLineRef tok1 = CTLineCreateWithAttributedString(attrString(ts1, f));
    double T1 = CTLineGetTypographicBounds(tok1, NULL, NULL, NULL);
    double widths[] = { T1 - 0.5, T1, T1 + 0.5, W - 1, W, W + 1, 1e9 };
    for (int i = 0; i < 7; i++) {
        CTLineRef tl = CTLineCreateTruncatedLine(line, widths[i], kCTLineTruncationMiddle, tok1);
        char tag[64];
        snprintf(tag, sizeof(tag), "trunc2-mid-%d", (int)(widths[i] * 10));
        dumpLine(tag, tl, 0);
        if (tl) CFRelease(tl);
    }
    CFStringRef trail = CFStringCreateWithCString(NULL, "Hello   ", kCFStringEncodingUTF8);
    CTLineRef trailLine = CTLineCreateWithAttributedString(attrString(trail, f));
    CTLineRef trailTrunc = CTLineCreateTruncatedLine(trailLine, W * 0.7, kCTLineTruncationEnd, tok1);
    dumpLine("trunc2-trailing", trailTrunc, 0);
    if (trailTrunc) CFRelease(trailTrunc);
    if (trailLine) CFRelease(trailLine);
    CFRelease(trail);
    CFStringRef empty = CFStringCreateWithCString(NULL, "", kCFStringEncodingUTF8);
    CTLineRef emptyLine = CTLineCreateWithAttributedString(attrString(empty, f));
    CTLineRef emptyTrunc = CTLineCreateTruncatedLine(emptyLine, 100, kCTLineTruncationEnd, tok1);
    dumpLine("trunc2-empty", emptyTrunc, 0);
    if (emptyTrunc) CFRelease(emptyTrunc);
    if (emptyLine) CFRelease(emptyLine);
    CFRelease(empty);
    if (bold) {
        CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
        CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), hs);
        CFAttributedStringSetAttribute(mas, CFRangeMake(0, 11), kCTFontAttributeName, f);
        CFAttributedStringSetAttribute(mas, CFRangeMake(5, 6), kCTFontAttributeName, bold);
        double kk = 3.0;
        CFNumberRef nk = CFNumberCreate(NULL, kCFNumberDoubleType, &kk);
        CFAttributedStringSetAttribute(mas, CFRangeMake(2, 3), kCTKernAttributeName, nk);
        CTLineRef multi = CTLineCreateWithAttributedString(mas);
        double MW = CTLineGetTypographicBounds(multi, NULL, NULL, NULL);
        printf("trunc2 multi W=%.4f\n", MW);
        double mws[] = { MW * 0.3, MW * 0.5, MW * 0.8 };
        for (int i = 0; i < 3; i++) {
            CTLineRef tl = CTLineCreateTruncatedLine(multi, mws[i], kCTLineTruncationEnd, tok1);
            char tag[64];
            snprintf(tag, sizeof(tag), "trunc2-multi-%d", i);
            dumpLine(tag, tl, 0);
            if (tl) CFRelease(tl);
        }
        CTLineRef tl = CTLineCreateTruncatedLine(multi, MW * 0.5, kCTLineTruncationStart, tok1);
        dumpLine("trunc2-multi-start", tl, 0);
        if (tl) CFRelease(tl);
        if (multi) CFRelease(multi);
        CFRelease(nk);
        CFRelease(bold);
    }
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        CFStringRef ar = CFStringCreateWithCString(NULL, "\xD8\xA8\xD8\xB3\xD9\x85 \xD8\xA7\xD9\x84\xD9\x84\xD9\x87", kCFStringEncodingUTF8);
        CTLineRef arLine = CTLineCreateWithAttributedString(attrString(ar, tah));
        double AW = CTLineGetTypographicBounds(arLine, NULL, NULL, NULL);
        printf("trunc2 arabic W=%.4f\n", AW);
        CTLineRef at = CTLineCreateTruncatedLine(arLine, AW * 0.6, kCTLineTruncationEnd, NULL);
        dumpLine("trunc2-arabic-end", at, 0);
        if (at) CFRelease(at);
        if (arLine) CFRelease(arLine);
        CFRelease(ar);
        CFRelease(tah);
    }
    CFRelease(tok1);
    CFRelease(ts1);
    CFRelease(line);
    CFRelease(as);
    CFRelease(hs);
    CFRelease(f);
}

// ---------------------------------------------------------- tab stops more --
static void tabMore(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("tabs2: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "a\tbb\tccc\tdddd", kCFStringEncodingUTF8);
    CFAttributedStringRef base = attrString(s, f);
    CTTextTabRef tabs[3];
    tabs[0] = CTTextTabCreate(kCTTextAlignmentRight, 50, NULL);
    tabs[1] = CTTextTabCreate(kCTTextAlignmentCenter, 100, NULL);
    tabs[2] = CTTextTabCreate(kCTTextAlignmentLeft, 150, NULL);
    CFArrayRef ta = CFArrayCreate(NULL, (const void **)tabs, 3, &kCFTypeArrayCallBacks);
    double dti = 20;
    CTParagraphStyleSetting set[2];
    set[0].spec = kCTParagraphStyleSpecifierTabStops;
    set[0].valueSize = sizeof(ta);
    set[0].value = &ta;
    set[1].spec = kCTParagraphStyleSpecifierDefaultTabInterval;
    set[1].valueSize = sizeof(dti);
    set[1].value = &dti;
    CTParagraphStyleRef ps = CTParagraphStyleCreate(set, 2);
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutableCopy(NULL, 0, base);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, CFAttributedStringGetLength(mas)),
                                   kCTParagraphStyleAttributeName, ps);
    CTLineRef tl = CTLineCreateWithAttributedString(mas);
    dumpLine("tabs2-mixed", tl, 0);
    for (CFIndex i = 0; i <= 15; i++) {
        CGFloat sec = 0;
        printf("tabs2 off%ld=%.4f sec=%.4f\n", (long)i, CTLineGetOffsetForStringIndex(tl, i, &sec), sec);
    }
    if (tl) CFRelease(tl);
    CFRelease(mas);
    CFRelease(ps);
    CFRelease(ta);
    for (int i = 0; i < 3; i++) CFRelease(tabs[i]);

    CFStringRef term = CFStringCreateWithCString(NULL, ",", kCFStringEncodingUTF8);
    const void *ok[] = { kCTTabColumnTerminatorsAttributeName };
    const void *ov[] = { term };
    CFDictionaryRef opts = CFDictionaryCreate(NULL, ok, ov, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTTextTabRef ct = CTTextTabCreate(kCTTextAlignmentLeft, 80, opts);
    CFDictionaryRef gotOpts = CTTextTabGetOptions(ct);
    printf("tabs2 options: n=%ld key=", gotOpts ? (long)CFDictionaryGetCount(gotOpts) : -1);
    if (gotOpts) {
        CFTypeRef tv = CFDictionaryGetValue(gotOpts, kCTTabColumnTerminatorsAttributeName);
        shortVal(tv);
    }
    printf("\n");
    CFRelease(ct);
    CFRelease(opts);
    CFRelease(term);

    CFStringRef s2 = CFStringCreateWithCString(NULL, "12,3X\tY", kCFStringEncodingUTF8);
    CFAttributedStringRef as2 = attrString(s2, f);
    dumpLine("tabs2-no-stops", CTLineCreateWithAttributedString(as2), 0);
    double zero = 0;
    CTParagraphStyleSetting zset;
    zset.spec = kCTParagraphStyleSpecifierDefaultTabInterval;
    zset.valueSize = sizeof(zero);
    zset.value = &zero;
    CTParagraphStyleRef zps = CTParagraphStyleCreate(&zset, 1);
    CFMutableAttributedStringRef zmas = CFAttributedStringCreateMutableCopy(NULL, 0, as2);
    CFAttributedStringSetAttribute(zmas, CFRangeMake(0, CFAttributedStringGetLength(zmas)),
                                   kCTParagraphStyleAttributeName, zps);
    CTLineRef ztl = CTLineCreateWithAttributedString(zmas);
    dumpLine("tabs2-zero-interval", ztl, 0);
    for (CFIndex i = 0; i <= 7; i++) printf("tabs2 zero off%ld=%.4f\n", (long)i, CTLineGetOffsetForStringIndex(ztl, i, NULL));
    if (ztl) CFRelease(ztl);
    CFRelease(zmas);
    CFRelease(zps);
    CFRelease(as2);
    CFRelease(s2);

    CFStringRef s3 = CFStringCreateWithCString(NULL, "abc\t", kCFStringEncodingUTF8);
    dumpLine("tabs2-end", CTLineCreateWithAttributedString(attrString(s3, f)), 0);
    CFRelease(s3);
    CFStringRef s4 = CFStringCreateWithCString(NULL, "a\n\tb", kCFStringEncodingUTF8);
    dumpLine("tabs2-after-lf", CTLineCreateWithAttributedString(attrString(s4, f)), 0);
    CFRelease(s4);
    CFRelease(base);
    CFRelease(s);
    CFRelease(f);
}

// -------------------------------------------------------- justification ---
static void justifyCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("just: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "Hello World again", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(s, f);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    double W = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    double factors[] = { 0, 0.5, 1, 2, -1 };
    double widths[] = { W, W * 1.2, W * 0.8 };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 5; j++) {
        CTLineRef jl = CTLineCreateJustifiedLine(line, factors[j], widths[i]);
        char tag[64];
        snprintf(tag, sizeof(tag), "just-%d-%d", i, j);
        dumpLine(tag, jl, 0);
        if (jl) CFRelease(jl);
    }
    CFStringRef st = CFStringCreateWithCString(NULL, "a\tb c", kCFStringEncodingUTF8);
    CTLineRef tl = CTLineCreateWithAttributedString(attrString(st, f));
    CTLineRef jt = CTLineCreateJustifiedLine(tl, 1, CTLineGetTypographicBounds(tl, NULL, NULL, NULL) * 1.3);
    dumpLine("just-tab", jt, 0);
    if (jt) CFRelease(jt);
    if (tl) CFRelease(tl);
    CFRelease(st);
    CFRelease(line); CFRelease(as); CFRelease(s); CFRelease(f);
}

// ------------------------------------------------ bounds / carets / flush --
static void boundsCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("bounds: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "Hello World", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(s, f);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CTLineBoundsOptions opts[] = { 0, 1, 2, 4, 8, 16, 32, 3, 5, 9, 31, 63 };
    for (int i = 0; i < 12; i++) {
        CGRect r = CTLineGetBoundsWithOptions(line, opts[i]);
        char tag[64];
        snprintf(tag, sizeof(tag), "bounds-%d", (int)opts[i]);
        boundsStr(tag, r);
    }
    double factors[] = { -0.5, 0, 0.5, 1, 1.5 };
    double flush[] = { 0, 100, 1000 };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 5; j++)
        printf("flush w=%.0f f=%.1f: %.4f\n", flush[i], factors[j], CTLineGetPenOffsetForFlush(line, factors[j], flush[i]));
    printf("carets:");
    CTLineEnumerateCaretOffsets(line, ^(double offset, CFIndex charIndex, bool leadingEdge, bool *stop) {
        printf(" %ld:%.4f:%d", (long)charIndex, offset, leadingEdge ? 1 : 0);
    });
    printf("\n");
    double xs[] = { -10, 0, 1, 10, 50, 100, 200 };
    for (int i = 0; i < 7; i++)
        printf("index-for-pos x=%.0f: %ld\n", xs[i], (long)CTLineGetStringIndexForPosition(line, CGPointMake(xs[i], 0)));
    printf("index-for-pos y=100 x=50: %ld\n", (long)CTLineGetStringIndexForPosition(line, CGPointMake(50, 100)));
    printf("rtl: latin=%d\n", CTLineIsRightToLeft(line) ? 1 : 0);
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        CFStringRef ar = CFStringCreateWithCString(NULL, "\xD8\xA8\xD8\xB3\xD9\x85", kCFStringEncodingUTF8);
        CTLineRef al = CTLineCreateWithAttributedString(attrString(ar, tah));
        printf("rtl: arabic=%d\n", CTLineIsRightToLeft(al) ? 1 : 0);
        for (int i = 0; i < 12; i++) boundsStr("bounds-arabic", CTLineGetBoundsWithOptions(al, (CTLineBoundsOptions)(i == 0 ? 0 : 1 << (i % 6))));
        printf("carets-arabic:");
        CTLineEnumerateCaretOffsets(al, ^(double offset, CFIndex charIndex, bool leadingEdge, bool *stop) {
            printf(" %ld:%.4f:%d", (long)charIndex, offset, leadingEdge ? 1 : 0);
        });
        printf("\n");
        for (int i = 0; i < 5; i++)
            printf("index-for-pos-arabic x=%.0f: %ld\n", xs[i] + 10, (long)CTLineGetStringIndexForPosition(al, CGPointMake(xs[i] < 0 ? 0 : xs[i], 0)));
        CFRelease(al);
        CFRelease(ar);
        CFRelease(tah);
    }
    CFRelease(line); CFRelease(as); CFRelease(s); CFRelease(f);
}

// ------------------------------------------------------------ framesetter --
static void frameCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("frame: null font\n"); return; }
    CFStringRef s = CFStringCreateWithCString(NULL, "Hello World this is a longer line of text for frames", kCFStringEncodingUTF8);
    CFAttributedStringRef as = attrString(s, f);
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
    CGSize cons[] = { { 50, 1e9 }, { 100, 1e9 }, { 1e9, 20 }, { 1e9, 1e9 }, { 0, 0 } };
    for (int i = 0; i < 5; i++) {
        CFRange fit = CFRangeMake(-1, -1);
        CGSize sz = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, cons[i], &fit);
        printf("frame size cons=%.0fx%.0f: %.4fx%.4f fit=%ld,%ld\n", cons[i].width, cons[i].height,
               sz.width, sz.height, (long)fit.location, (long)fit.length);
    }
    CFRange fit2 = CFRangeMake(-1, -1);
    CGSize sz2 = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(6, 20), NULL, CGSizeMake(80, 1e9), &fit2);
    printf("frame size range=6,20: %.4fx%.4f fit=%ld,%ld\n", sz2.width, sz2.height, (long)fit2.location, (long)fit2.length);
    CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, 80, 40), NULL);
    CTFrameRef frame = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, NULL);
    if (frame) {
        CFArrayRef lines = CTFrameGetLines(frame);
        CFRange sr = CTFrameGetStringRange(frame);
        CFRange vr = CTFrameGetVisibleStringRange(frame);
        printf("frame lines=%ld string=%ld,%ld visible=%ld,%ld\n", lines ? (long)CFArrayGetCount(lines) : -1,
               (long)sr.location, (long)sr.length, (long)vr.location, (long)vr.length);
        if (lines) {
            CGPoint origins[64];
            CFIndex n = CFArrayGetCount(lines);
            if (n > 64) n = 64;
            CTFrameGetLineOrigins(frame, CFRangeMake(0, 0), n > 0 ? origins : NULL);
            for (CFIndex i = 0; i < n; i++) {
                CTLineRef l = (CTLineRef)CFArrayGetValueAtIndex(lines, i);
                CFRange r = CTLineGetStringRange(l);
                printf("frame line%ld: range=%ld,%ld w=%.4f origin=%.4f,%.4f\n", (long)i, (long)r.location,
                       (long)r.length, CTLineGetTypographicBounds(l, NULL, NULL, NULL), origins[i].x, origins[i].y);
            }
        }
        CGPathRef gotPath = CTFrameGetPath(frame);
        CGRect pb = gotPath ? CGPathGetPathBoundingBox(gotPath) : CGRectNull;
        boundsStr("frame path", pb);
        CFDictionaryRef fa = CTFrameGetFrameAttributes(frame);
        printf("frame attrs: %ld\n", fa ? (long)CFDictionaryGetCount(fa) : -1);
        CFStringRef vis = CTFrameCopyVisibleString(frame);
        cfstr("frame visible-string", vis);
        if (vis) CFRelease(vis);
        CFRelease(frame);
    } else {
        printf("frame null\n");
    }
    int prog = kCTFrameProgressionRightToLeft;
    CFNumberRef np = CFNumberCreate(NULL, kCFNumberIntType, &prog);
    CFDictionaryRef fattrs = CFDictionaryCreate(NULL, (const void **)&kCTFrameProgressionAttributeName,
                                                (const void **)&np, 1, &kCFTypeDictionaryKeyCallBacks,
                                                &kCFTypeDictionaryValueCallBacks);
    CTFrameRef rframe = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, fattrs);
    if (rframe) {
        CFArrayRef lines = CTFrameGetLines(rframe);
        printf("frame-rtl lines=%ld visible=%ld,%ld\n", lines ? (long)CFArrayGetCount(lines) : -1,
               (long)CTFrameGetVisibleStringRange(rframe).location, (long)CTFrameGetVisibleStringRange(rframe).length);
        if (lines) {
            CFIndex n = CFArrayGetCount(lines);
            CGPoint origins[64];
            if (n > 64) n = 64;
            CTFrameGetLineOrigins(rframe, CFRangeMake(0, n), origins);
            for (CFIndex i = 0; i < n; i++) printf("frame-rtl origins%ld=%.4f,%.4f\n", (long)i, origins[i].x, origins[i].y);
        }
        CFRelease(rframe);
    }
    CFRelease(fattrs);
    CFRelease(np);
    CFRelease(path);
    CFRelease(fs);
    CFRelease(as);
    CFRelease(s);
    CFRelease(f);
}

// ------------------------------------------------------- vertical forms ---
static void verticalCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("vert: null font\n"); return; }
    CFStringRef av = CFStringCreateWithCString(NULL, "AV", kCFStringEncodingUTF8);
    const void *k[] = { kCTVerticalFormsAttributeName };
    const void *v[] = { kCFBooleanTrue };
    CTLineRef l = lineWithPairs(av, f, k, v, 1);
    dumpLine("vert-av", l, 1);
    if (l) CFRelease(l);
    CFStringRef ab = CFStringCreateWithCString(NULL, "abog", kCFStringEncodingUTF8);
    l = lineWithPairs(ab, f, k, v, 1);
    dumpLine("vert-abog", l, 1);
    if (l) CFRelease(l);
    for (int i = 0; i <= 3; i++) {
        CFNumberRef ni = CFNumberCreate(NULL, kCFNumberIntType, &i);
        const void *k2[] = { kCTVerticalFormsAttributeName, kCTHorizontalInVerticalFormsAttributeName };
        const void *v2[] = { kCFBooleanTrue, ni };
        l = lineWithPairs(av, f, k2, v2, 2);
        char tag[64];
        snprintf(tag, sizeof(tag), "vert-hiv%d", i);
        dumpLine(tag, l, 1);
        if (l) CFRelease(l);
        CFRelease(ni);
    }
    CFStringRef ac = CFStringCreateWithCString(NULL, "\xE6\xBC\xA2", kCFStringEncodingUTF8);
    CTFontRef tah = fontFromFile(dir, @"Tahoma.ttf");
    if (tah) {
        l = lineWithPairs(ac, tah, k, v, 1);
        dumpLine("vert-cjk-tahoma", l, 1);
        if (l) CFRelease(l);
        CFRelease(tah);
    }
    CFRelease(ac);
    CFRelease(ab);
    CFRelease(av);
    CFRelease(f);
}
static void ignorableCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("ign: null font\n"); return; }
    static const char *cases[][2] = {
        { "zwsp", "A\xE2\x80\x8B" "B" },
        { "zwsp-only", "\xE2\x80\x8B" },
        { "zwnj", "A\xE2\x80\x8C" "B" },
        { "zwj", "A\xE2\x80\x8D" "B" },
        { "wj", "A\xE2\x81\xA0" "B" },
        { "shy", "A\xC2\xAD" "B" },
        { "vs16", "A\xEF\xB8\x8F" "B" },
        { "bom", "A\xEF\xBB\xBF" "B" },
        { "lrm", "A\xE2\x80\x8E" "B" },
        { "rlm", "A\xE2\x80\x8F" "B" },
        { "lre", "A\xE2\x80\xAA" "B" },
        { "pdf", "A\xE2\x80\xAC" "B" },
        { "fig", "f\xE2\x80\x8B" "i" },
        { "fig-zwj", "f\xE2\x80\x8D" "i" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, cases[i][1], kCFStringEncodingUTF8);
        char tag[64];
        snprintf(tag, sizeof(tag), "ign-%s", cases[i][0]);
        CTLineRef l = CTLineCreateWithAttributedString(attrStringLig(s, f, 1));
        dumpLine(tag, l, 0);
        if (l) CFRelease(l);
        l = CTLineCreateWithAttributedString(attrStringLig(s, f, 0));
        snprintf(tag, sizeof(tag), "ign-%s-lig0", cases[i][0]);
        dumpLine(tag, l, 0);
        if (l) CFRelease(l);
        CFRelease(s);
    }
    CFRelease(f);
}

// ---------------------------------------------------- astral surrogates ---
static void astralCases(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    if (f == NULL) { printf("astral: null font\n"); return; }
    unichar seqs[][4] = {
        { 'A', 0xD835, 0xDC00, 'B' },
        { 0xD835, 0xDC00, 0, 0 },
        { 'A', 0xD83D, 0xDE00, 'B' },
        { 'A', 0xDBFF, 0xDFFF, 'B' },
        { 'A', 0xD800, 0xDC00, 'B' },
    };
    const char *tags[] = { "mathA", "pair-only", "emoji", "max", "min" };
    for (int i = 0; i < 5; i++) {
        CGGlyph glyphs[4] = { 0xEEEE, 0xEEEE, 0xEEEE, 0xEEEE };
        bool ok = CTFontGetGlyphsForCharacters(f, seqs[i], glyphs, 4);
        printf("astral %s: ok=%d", tags[i], ok ? 1 : 0);
        for (int k = 0; k < 4; k++) printf(" %u", (unsigned)glyphs[k]);
        printf("\n");
        CGSize adv[4] = { { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 } };
        CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, glyphs, adv, 4);
        printf("astral %s adv:", tags[i]);
        for (int k = 0; k < 4; k++) printf(" %.4f", adv[k].width);
        printf("\n");
    }
    CFRelease(f);
}

// --------------------------------------------------- step diagnostics ----
static const char *diagClass(id o) {
    return o ? [[(id)[o class] description] UTF8String] : "null";
}

static void diagCase(NSString *dir) {
    CTFontRef f = fontFromFile(dir, @"Inter-Regular.ttf");
    printf("diag font: %s\n", f ? "ok" : "null");
    CFStringRef s = CFStringCreateWithCString(NULL, "The quick brown fox", kCFStringEncodingUTF8);
    printf("diag s class: %s\n", diagClass((id)s));
    CFAttributedStringRef as = NULL;
    GUARD("diag-attr", as = attrString(s, f));
    if (as != NULL) {
        printf("diag as string class: %s\n", diagClass((id)CFAttributedStringGetString(as)));
        CTTypesetterRef ts = NULL;
        CTLineRef line = NULL;
        GUARD("diag-ts", ts = CTTypesetterCreateWithAttributedString(as));
        GUARD("diag-line", line = CTLineCreateWithAttributedString(as));
        if (line) {
            GUARD("diag-bounds", CTLineGetTypographicBounds(line, NULL, NULL, NULL));
            GUARD("diag-range", CTLineGetStringRange(line));
            GUARD("diag-glyphs", CTLineGetGlyphCount(line));
            CFRelease(line);
        }
        if (ts) {
            GUARD("diag-suggest", CTTypesetterSuggestLineBreak(ts, 0, 100.0));
            CTLineRef l2 = NULL;
            GUARD("diag-tsline", l2 = CTTypesetterCreateLine(ts, CFRangeMake(0, 5)));
            if (l2) { GUARD("diag-tsline-range", CTLineGetStringRange(l2)); CFRelease(l2); }
            CFRelease(ts);
        }
        CFRelease(as);
    }
    NSMutableAttributedString *mas = [[NSMutableAttributedString alloc] initWithString:@"abc"];
    NSAttributedString *part = [[NSAttributedString alloc] initWithString:@"def"];
    [mas appendAttributedString:part];
    [part release];
    CFStringRef ms = (CFStringRef)[mas string];
    printf("diag ms class: %s len=%ld\n", diagClass((id)ms), (long)CFStringGetLength(ms));
    GUARD("diag-ms-char", CFStringGetCharacterAtIndex(ms, 1));
    GUARD("diag-ms-chars", { unichar c[3]; CFStringGetCharacters(ms, CFRangeMake(0, 3), c); });
    GUARD("diag-ms-cstr", { char b[16]; CFStringGetCString(ms, b, sizeof(b), kCFStringEncodingUTF8); });
    GUARD("diag-ms-cstrptr", CFStringGetCStringPtr(ms, kCFStringEncodingASCII));
    GUARD("diag-ms-charptr", CFStringGetCharactersPtr(ms));
    GUARD("diag-ms-inline", { CFStringInlineBuffer ib; CFStringInitInlineBuffer(ms, &ib, CFRangeMake(0, 6)); });
    GUARD("diag-ms-compare", CFStringCompare(ms, CFSTR("abcdef"), 0));
    GUARD("diag-ms-find", CFStringFind(ms, CFSTR("cd"), 0));
    GUARD("diag-ms-hasprefix", CFStringHasPrefix(ms, CFSTR("ab")));
    GUARD("diag-ms-hash", CFHash(ms));
    GUARD("diag-ms-utf8", { const char *u = [(NSString *)ms UTF8String]; printf("diag ms utf8: %s\n", u); });
    [mas release];
    CFMutableAttributedStringRef cma = CFAttributedStringCreateMutable(NULL, 0);
    GUARD("diag-cma-replace", CFAttributedStringReplaceString(cma, CFRangeMake(0, 0), CFSTR("abc")));
    GUARD("diag-cma-setattr", CFAttributedStringSetAttribute(cma, CFRangeMake(0, 3), kCTFontAttributeName, f));
    GUARD("diag-cma-getattr", CFAttributedStringGetAttribute(cma, 1, kCTFontAttributeName, NULL));
    GUARD("diag-cma-getstr", {
        CFStringRef x = CFAttributedStringGetString(cma);
        printf("diag cma string class: %s\n", diagClass((id)x));
    });
    CFRelease(cma);
    CFRelease(s);
    if (f) CFRelease(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, watchdog);
    alarm(120);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    MARK("breaks");
    GUARD("breaks", breakEdges(dir));
    MARK("breaks-more");
    GUARD("breaks-more", breaksMore(dir));
    MARK("attrs");
    GUARD("attrs", attributeCases(dir));
    MARK("attrs-more");
    GUARD("attrs-more", attrMore(dir));
    MARK("descriptor");
    GUARD("descriptor", descriptorCases(dir));
    MARK("descriptor-more");
    GUARD("descriptor-more", descriptorMore(dir));
    MARK("metrics");
    GUARD("metrics", metricFont(dir, @"Inter-Regular.ttf"));
    GUARD("metrics", metricFont(dir, @"Tahoma.ttf"));
    MARK("metrics-more");
    GUARD("metrics-more", metricsMore(dir));
    MARK("fitting");
    GUARD("fitting", fittingMore(dir));
    MARK("trunc");
    GUARD("trunc", truncationCases(dir));
    MARK("trunc-more");
    GUARD("trunc-more", truncMore(dir));
    MARK("tabs");
    GUARD("tabs", tabCases(dir));
    MARK("tabs-more");
    GUARD("tabs-more", tabMore(dir));
    MARK("justify");
    GUARD("justify", justifyCases(dir));
    MARK("bounds");
    GUARD("bounds", boundsCases(dir));
    MARK("frame");
    GUARD("frame", frameCases(dir));
    MARK("vertical");
    GUARD("vertical", verticalCases(dir));
    MARK("ignorables");
    GUARD("ignorables", ignorableCases(dir));
    MARK("astral");
    GUARD("astral", astralCases(dir));
    MARK("diag");
    GUARD("diag", diagCase(dir));
    printf("done\n");
    [pool release];
    return 0;
}
