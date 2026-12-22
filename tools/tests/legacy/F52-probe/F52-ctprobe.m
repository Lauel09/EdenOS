// SPDX-License-Identifier: MPL-2.0
// F52 host/guest differential probe for CoreText breadth.
// Usage: F52-ctprobe [font-file]
// Prints one stable golden line per check. With a font file the font checks
// load that exact file on both sides, so host and guest see the same metrics.
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <math.h>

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
    char buf[512];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) strcpy(buf, "?");
    P("%s: %s", key, buf);
}

static void PN(const char *key, double d) { P("%s: %.3f", key, d); }
static void PB(const char *key, bool b) { P("%s: %d", key, b ? 1 : 0); }

static void PDKeys(const char *key, CFDictionaryRef d) {
    if (!d) { P("%s: (null)", key); return; }
    NSArray *keys = [[(NSDictionary *)d allKeys] sortedArrayUsingSelector:@selector(compare:)];
    NSMutableArray *names = [NSMutableArray array];
    for (id k in keys) [names addObject:[k description]];
    P("%s: %s", key, [[names componentsJoinedByString:@","] UTF8String]);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    // ---- attribute-name constants (string values are the ABI) ----
    PS("const-kCTFontAttributeName", kCTFontAttributeName);
    PS("const-kCTForegroundColorAttributeName", kCTForegroundColorAttributeName);
    PS("const-kCTKernAttributeName", kCTKernAttributeName);
    PS("const-kCTTrackingAttributeName", kCTTrackingAttributeName);
    PS("const-kCTLigatureAttributeName", kCTLigatureAttributeName);
    PS("const-kCTBackgroundColorAttributeName", kCTBackgroundColorAttributeName);
    PS("const-kCTParagraphStyleAttributeName", kCTParagraphStyleAttributeName);
    PS("const-kCTStrokeWidthAttributeName", kCTStrokeWidthAttributeName);
    PS("const-kCTStrokeColorAttributeName", kCTStrokeColorAttributeName);
    PS("const-kCTUnderlineStyleAttributeName", kCTUnderlineStyleAttributeName);
    PS("const-kCTUnderlineColorAttributeName", kCTUnderlineColorAttributeName);
    PS("const-kCTSuperscriptAttributeName", kCTSuperscriptAttributeName);
    PS("const-kCTGlyphInfoAttributeName", kCTGlyphInfoAttributeName);
    PS("const-kCTRunDelegateAttributeName", kCTRunDelegateAttributeName);
    PS("const-kCTLanguageAttributeName", kCTLanguageAttributeName);
    PS("const-kCTBaselineOffsetAttributeName", kCTBaselineOffsetAttributeName);
    PS("const-kCTWritingDirectionAttributeName", kCTWritingDirectionAttributeName);
    PS("const-kCTVerticalFormsAttributeName", kCTVerticalFormsAttributeName);
    PS("const-kCTCharacterShapeAttributeName", kCTCharacterShapeAttributeName);
    PS("const-kCTBaselineClassAttributeName", kCTBaselineClassAttributeName);
    PS("const-kCTBaselineInfoAttributeName", kCTBaselineInfoAttributeName);
    PS("const-kCTBaselineReferenceInfoAttributeName", kCTBaselineReferenceInfoAttributeName);
    PS("const-kCTFontNameAttribute", kCTFontNameAttribute);
    PS("const-kCTFontSizeAttribute", kCTFontSizeAttribute);
    PS("const-kCTFontFamilyNameAttribute", kCTFontFamilyNameAttribute);
    PS("const-kCTFontDisplayNameAttribute", kCTFontDisplayNameAttribute);
    PS("const-kCTFontStyleNameAttribute", kCTFontStyleNameAttribute);
    PS("const-kCTFontTraitsAttribute", kCTFontTraitsAttribute);
    PS("const-kCTFontURLAttribute", kCTFontURLAttribute);
    PS("const-kCTFontSymbolicTrait", kCTFontSymbolicTrait);
    PS("const-kCTFontWeightTrait", kCTFontWeightTrait);
    PS("const-kCTFontWidthTrait", kCTFontWidthTrait);
    PS("const-kCTFontSlantTrait", kCTFontSlantTrait);
    PS("const-kCTFontFamilyNameKey", kCTFontFamilyNameKey);
    PS("const-kCTFontSubFamilyNameKey", kCTFontSubFamilyNameKey);
    PS("const-kCTFontStyleNameKey", kCTFontStyleNameKey);
    PS("const-kCTFontFullNameKey", kCTFontFullNameKey);
    PS("const-kCTFontPostScriptNameKey", kCTFontPostScriptNameKey);
    PS("const-kCTFontFeatureTypeIdentifierKey", kCTFontFeatureTypeIdentifierKey);
    PS("const-kCTFontFeatureSelectorIdentifierKey", kCTFontFeatureSelectorIdentifierKey);
    PS("const-kCTFontVariationAxisIdentifierKey", kCTFontVariationAxisIdentifierKey);
    PS("const-kCTFontVariationAxisNameKey", kCTFontVariationAxisNameKey);
    PS("const-kCTBaselineClassRoman", kCTBaselineClassRoman);
    PS("const-kCTBaselineClassMath", kCTBaselineClassMath);
    PS("const-kCTFontCollectionRemoveDuplicatesOption", kCTFontCollectionRemoveDuplicatesOption);
    PS("const-kCTTabColumnTerminatorsAttributeName", kCTTabColumnTerminatorsAttributeName);
    PS("const-kCTTypesetterOptionForcedEmbeddingLevel", kCTTypesetterOptionForcedEmbeddingLevel);

    // ---- font descriptor ----
    CTFontDescriptorRef desc = CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica"), 12);
    PB("desc-nonnull", desc != NULL);
    PDKeys("desc-keys", CTFontDescriptorCopyAttributes(desc));
    CFTypeRef v = CTFontDescriptorCopyAttribute(desc, kCTFontNameAttribute);
    PS("desc-name", (CFStringRef)v);
    if (v) CFRelease(v);
    v = CTFontDescriptorCopyAttribute(desc, kCTFontSizeAttribute);
    PN("desc-size", v ? [(NSNumber *)v doubleValue] : -1);
    if (v) CFRelease(v);

    CFMutableDictionaryRef more = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(more, kCTFontSizeAttribute, (id)@24);
    CTFontDescriptorRef desc24 = CTFontDescriptorCreateCopyWithAttributes(desc, more);
    v = CTFontDescriptorCopyAttribute(desc24, kCTFontSizeAttribute);
    PN("desc-copy-size", v ? [(NSNumber *)v doubleValue] : -1);
    if (v) CFRelease(v);
    CFRelease(more);
    PDKeys("desc-copy-keys", CTFontDescriptorCopyAttributes(desc24));

    CTFontDescriptorRef fam = CTFontDescriptorCreateCopyWithFamily(desc, CFSTR("Courier"));
    PDKeys("desc-family-keys", CTFontDescriptorCopyAttributes(fam));
    v = CTFontDescriptorCopyAttribute(fam, kCTFontFamilyNameAttribute);
    /* By-name family resolution depends on the system font catalogue
       (host Courier vs guest fallback); pin only that it resolves. */
    PB("desc-family-nonnull", v != NULL);
    if (v) CFRelease(v);
    if (fam) CFRelease(fam);

    CTFontDescriptorRef match = CTFontDescriptorCreateMatchingFontDescriptor(desc, NULL);
    PB("desc-match-nonnull", match != NULL);
    if (match) CFRelease(match);

    CFArrayRef matches = CTFontDescriptorCreateMatchingFontDescriptors(NULL, NULL);
    P("desc-match-null-null: %d", matches == NULL);
    if (matches) CFRelease(matches);

    CFTypeID did = CTFontDescriptorGetTypeID();
    PB("desc-typeid-stable", did == CTFontDescriptorGetTypeID());

    // ---- paragraph style ----
    CTTextAlignment align = kCTTextAlignmentCenter;
    CGFloat lineSpacing = 5.5, paraSpacing = 10, firstIndent = 7;
    CTParagraphStyleSetting settings[4] = {
        { kCTParagraphStyleSpecifierAlignment, sizeof(align), &align },
        { kCTParagraphStyleSpecifierLineSpacing, sizeof(lineSpacing), &lineSpacing },
        { kCTParagraphStyleSpecifierParagraphSpacing, sizeof(paraSpacing), &paraSpacing },
        { kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(firstIndent), &firstIndent },
    };
    CTParagraphStyleRef style = CTParagraphStyleCreate(settings, 4);
    CTTextAlignment gotAlign = 0; CGFloat gotLS = 0, gotPS = 0, gotFI = 0;
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierAlignment, sizeof(gotAlign), &gotAlign);
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierLineSpacing, sizeof(gotLS), &gotLS);
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierParagraphSpacing, sizeof(gotPS), &gotPS);
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(gotFI), &gotFI);
    P("style-align: %d", (int)gotAlign);
    PN("style-linespacing", gotLS);
    PN("style-paraspacing", gotPS);
    PN("style-firstindent", gotFI);
    CGFloat dval = 0; CTTextAlignment dalign = 0; CTLineBreakMode dbreak = 0; CTWritingDirection ddir = 0;
    CTParagraphStyleRef empty = CTParagraphStyleCreate(NULL, 0);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierAlignment, sizeof(dalign), &dalign);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierHeadIndent, sizeof(dval), &dval);
    P("style-default-align: %d", (int)dalign);
    PN("style-default-headindent", dval);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierLineBreakMode, sizeof(dbreak), &dbreak);
    P("style-default-linebreak: %d", (int)dbreak);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierBaseWritingDirection, sizeof(ddir), &ddir);
    P("style-default-writingdir: %d", (int)ddir);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierMinimumLineHeight, sizeof(dval), &dval);
    PN("style-default-minlineheight", dval);
    CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierMaximumLineSpacing, sizeof(dval), &dval);
    P("style-default-maxlinespacing-huge: %d", dval > 1e6);
    CFArrayRef tabs = NULL;
    bool haveTabs = CTParagraphStyleGetValueForSpecifier(empty, kCTParagraphStyleSpecifierTabStops, sizeof(tabs), &tabs);
    P("style-default-tabs: %d,%ld", haveTabs, (haveTabs && tabs) ? (long)CFArrayGetCount(tabs) : -1);
    CFRelease(empty);
    CTParagraphStyleRef styleCopy = CTParagraphStyleCreateCopy(style);
    CGFloat copied = 0;
    CTParagraphStyleGetValueForSpecifier(styleCopy, kCTParagraphStyleSpecifierLineSpacing, sizeof(copied), &copied);
    PN("style-copy-linespacing", copied);
    PB("style-smallbuffer", CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierLineSpacing, 1, &copied));
    CGFloat zeroed = 42;
    PB("style-invalidspec", CTParagraphStyleGetValueForSpecifier(style, (CTParagraphStyleSpecifier)999, sizeof(zeroed), &zeroed));
    PN("style-invalidspec-zeroed", zeroed);
    PB("style-typeid-stable", CTParagraphStyleGetTypeID() == CTParagraphStyleGetTypeID());
    CFRelease(styleCopy);
    CFRelease(style);

    // ---- text tab ----
    CTTextTabRef tab = CTTextTabCreate(kCTTextAlignmentLeft, 100, NULL);
    PN("tab-location", CTTextTabGetLocation(tab));
    P("tab-align: %d", (int)CTTextTabGetAlignment(tab));
    PB("tab-options-null", CTTextTabGetOptions(tab) == NULL);
    PB("tab-typeid-stable", CTTextTabGetTypeID() == CTTextTabGetTypeID());
    CFRelease(tab);

    // ---- run delegate ----
    static const CTRunDelegateCallbacks callbacks = { kCTRunDelegateVersion1, NULL, NULL, NULL, NULL };
    int refcon = 42;
    CTRunDelegateRef del = CTRunDelegateCreate(&callbacks, &refcon);
    PB("delegate-nonnull", del != NULL);
    P("delegate-refcon: %d", del ? (CTRunDelegateGetRefCon(del) == &refcon) : -1);
    PB("delegate-typeid-stable", CTRunDelegateGetTypeID() == CTRunDelegateGetTypeID());
    if (del) CFRelease(del);

    // ---- font from a font file: identical file on host and guest ----
    CTFontRef font = NULL;
    if (argc > 1) {
        NSData *data = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[1]]];
        if (data) {
            CGDataProviderRef provider = CGDataProviderCreateWithCFData((CFDataRef)data);
            CGFontRef cg = provider ? CGFontCreateWithDataProvider(provider) : NULL;
            if (provider) CGDataProviderRelease(provider);
            if (cg) {
                font = CTFontCreateWithGraphicsFont(cg, 12, NULL, NULL);
                CGFontRelease(cg);
            }
        }
    }
    PB("font-nonnull", font != NULL);
    if (font) {
        PN("font-size", CTFontGetSize(font));
        P("font-upem: %d", CTFontGetUnitsPerEm(font) > 0);
        PS("font-family", CTFontCopyFamilyName(font));
        PS("font-display", CTFontCopyDisplayName(font));
        PS("font-psname", CTFontCopyPostScriptName(font));
        PS("font-full", CTFontCopyFullName(font));
        PS("font-name-family", CTFontCopyName(font, kCTFontFamilyNameKey));
        PS("font-name-ps", CTFontCopyName(font, kCTFontPostScriptNameKey));
        CFStringRef lang = NULL;
        CFStringRef loc = CTFontCopyLocalizedName(font, kCTFontFamilyNameKey, &lang);
        PS("font-localized-family", loc);
        PS("font-localized-language", lang);
        if (loc) CFRelease(loc);
        if (lang) CFRelease(lang);

        CGGlyph ga = CTFontGetGlyphWithName(font, CFSTR("A"));
        P("font-glyph-A-nonzero: %d", ga != 0);
        PS("font-glyphname-A", CTFontCopyNameForGlyph(font, ga));
        CGGlyph gb = CTFontGetGlyphWithName(font, CFSTR("B"));
        CGSize advA = CGSizeZero, advB = CGSizeZero;
        double sumA = CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &ga, &advA, 1);
        CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &gb, &advB, 1);
        PB("font-advance-A-pos", advA.width > 0);
        PB("font-advance-return-matches", fabs(sumA - advA.width) < 0.001);

        CGRect bbox = CGRectNull;
        CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &ga, &bbox, 1);
        PB("font-bbox-A-nonempty", !CGRectIsEmpty(bbox));
        CGAffineTransform m = CTFontGetMatrix(font);
        PB("font-matrix-identity", CGAffineTransformIsIdentity(m));

        CTFontSymbolicTraits traits = CTFontGetSymbolicTraits(font);
        P("font-sym-bold: %d", (traits & kCTFontTraitBold) != 0);
        P("font-sym-italic: %d", (traits & kCTFontTraitItalic) != 0);
        CFDictionaryRef traitDict = CTFontCopyTraits(font);
        PDKeys("font-traits-keys", traitDict);
        if (traitDict) CFRelease(traitDict);

        CFCharacterSetRef cs = CTFontCopyCharacterSet(font);
        PB("font-charset-A", cs ? CFCharacterSetIsCharacterMember(cs, 'A') : false);
        PB("font-charset-PUA", cs ? CFCharacterSetIsCharacterMember(cs, 0xE000) : true);
        if (cs) CFRelease(cs);
        P("font-stringencoding: %u", (unsigned)CTFontGetStringEncoding(font));
        CFArrayRef langs = CTFontCopySupportedLanguages(font);
        PB("font-langs-en", langs ? CFArrayContainsValue(langs, CFRangeMake(0, CFArrayGetCount(langs)), CFSTR("en")) : false);
        if (langs) CFRelease(langs);

        CGFontRef g = CTFontCopyGraphicsFont(font, NULL);
        PB("font-graphicsfont", g != NULL);
        if (g) CGFontRelease(g);

        CTFontDescriptorRef fd = CTFontCopyFontDescriptor(font);
        PDKeys("font-desc-keys", fd ? CTFontDescriptorCopyAttributes(fd) : NULL);
        v = fd ? CTFontDescriptorCopyAttribute(fd, kCTFontSizeAttribute) : NULL;
        PN("font-desc-size", v ? [(NSNumber *)v doubleValue] : -1);
        if (v) CFRelease(v);
        v = fd ? CTFontDescriptorCopyAttribute(fd, kCTFontFamilyNameAttribute) : NULL;
        PS("font-desc-family", (CFStringRef)v);
        if (v) CFRelease(v);
        if (fd) CFRelease(fd);

        CTFontRef big = CTFontCreateCopyWithAttributes(font, 30, NULL, NULL);
        PN("font-copy-size", big ? CTFontGetSize(big) : -1);
        if (big) CFRelease(big);

        // ---- line ----
        NSDictionary *attrs = [NSDictionary dictionaryWithObject:(id)font forKey:(id)kCTFontAttributeName];
        NSAttributedString *as = [[NSAttributedString alloc] initWithString:@"Hello, World" attributes:attrs];
        CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)as);
        PB("line-nonnull", line != NULL);
        if (line) {
            P("line-glyphcount: %ld", (long)CTLineGetGlyphCount(line));
            CFRange lr = CTLineGetStringRange(line);
            P("line-range: %ld,%ld", (long)lr.location, (long)lr.length);
            CGFloat asc = 0, dsc = 0, lead = 0;
            CGFloat width = CTLineGetTypographicBounds(line, &asc, &dsc, &lead);
            PB("line-width-pos", width > 0);
            PB("line-ascent-pos", asc > 0);
            PB("line-descent-nonneg", dsc >= 0);
            CFArrayRef runs = CTLineGetGlyphRuns(line);
            P("line-run-count: %ld", runs ? (long)CFArrayGetCount(runs) : -1);
            if (runs && CFArrayGetCount(runs) > 0) {
                CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
                P("run-glyphcount: %ld", (long)CTRunGetGlyphCount(run));
                CTRunStatus st = CTRunGetStatus(run);
                P("run-status-rtl: %d", (st & kCTRunStatusRightToLeft) != 0);
            }
            CGSize advH = CGSizeZero;
            CGGlyph gh = CTFontGetGlyphWithName(font, CFSTR("H"));
            CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &gh, &advH, 1);
            CGFloat off1 = CTLineGetOffsetForStringIndex(line, 1, NULL);
            PB("line-offset-index1-advH", fabs(off1 - advH.width) < 0.001);
            P("line-index-for-pos0: %ld", (long)CTLineGetStringIndexForPosition(line, CGPointMake(0, 0)));
            CFRelease(line);
        }
        NSAttributedString *trail = [[NSAttributedString alloc] initWithString:@"Hello   " attributes:attrs];
        CTLineRef tline = CTLineCreateWithAttributedString((CFAttributedStringRef)trail);
        PB("line-trailing-ws-pos", tline && CTLineGetTrailingWhitespaceWidth(tline) > 0);
        if (tline) CFRelease(tline);
        [trail release];

        // ---- typesetter ----
        NSAttributedString *tsa = [[NSAttributedString alloc] initWithString:@"Hello world, this is a typesetter test." attributes:attrs];
        CTTypesetterRef ts = CTTypesetterCreateWithAttributedString((CFAttributedStringRef)tsa);
        PB("typesetter-nonnull", ts != NULL);
        if (ts) {
            CGGlyph helloGlyphs[5] = {0};
            unichar helloChars[5] = {'H','e','l','l','o'};
            CTFontGetGlyphsForCharacters(font, helloChars, helloGlyphs, 5);
            CGSize helloAdv[5];
            double helloWidth = CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, helloGlyphs, helloAdv, 5);
            P("typesetter-break-hello: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, helloWidth));
            P("typesetter-cluster-hello: %ld", (long)CTTypesetterSuggestClusterBreak(ts, 0, helloWidth));
            P("typesetter-break-tiny: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 1));
            P("typesetter-break-huge: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 1e9));
            CFIndex brk = CTTypesetterSuggestLineBreak(ts, 0, helloWidth);
            CTLineRef tl = CTTypesetterCreateLine(ts, CFRangeMake(0, brk));
            PB("typesetter-line-nonnull", tl != NULL);
            if (tl) {
                P("typesetter-line-glyphs: %ld", (long)CTLineGetGlyphCount(tl));
                CFRange tr = CTLineGetStringRange(tl);
                P("typesetter-line-range: %ld,%ld", (long)tr.location, (long)tr.length);
                CFRelease(tl);
            }
            PB("typesetter-typeid-stable", CTTypesetterGetTypeID() == CTTypesetterGetTypeID());
            CFRelease(ts);
        }
        [tsa release];
        [as release];
    }

    // ---- collection (font-list independent checks) ----
    CTFontDescriptorRef d2 = CTFontDescriptorCreateWithNameAndSize(CFSTR("Courier"), 14);
    const void *descs[2] = { desc, d2 };
    CFArrayRef descArray = CFArrayCreate(NULL, descs, 2, &kCFTypeArrayCallBacks);
    CTFontCollectionRef coll = CTFontCollectionCreateWithFontDescriptors(descArray, NULL);
    CFArrayRef q = CTFontCollectionCopyQueryDescriptors(coll);
    P("coll-query-count: %ld", q ? (long)CFArrayGetCount(q) : -1);
    if (q) CFRelease(q);
    CFArrayRef collMatches = CTFontCollectionCreateMatchingFontDescriptors(coll);
    PB("coll-match-nonnull", collMatches != NULL);
    if (collMatches) CFRelease(collMatches);
    CTFontCollectionRef mc = CTFontCollectionCreateMutableCopy(coll);
    PB("coll-mutable-nonnull", mc != NULL);
    if (mc) {
        CTFontCollectionSetQueryDescriptors((CTMutableFontCollectionRef)mc, descArray);
        CFArrayRef mq = CTFontCollectionCopyQueryDescriptors(mc);
        P("coll-mutable-query-count: %ld", mq ? (long)CFArrayGetCount(mq) : -1);
        if (mq) CFRelease(mq);
        CFRelease(mc);
    }
    PB("coll-typeid-stable", CTFontCollectionGetTypeID() == CTFontCollectionGetTypeID());
    CFRelease(coll);
    CFRelease(descArray);
    CFRelease(d2);

    CTFontCollectionRef available = CTFontCollectionCreateFromAvailableFonts(NULL);
    PB("coll-available-nonnull", available != NULL);
    if (available) {
        CFArrayRef all = CTFontCollectionCreateMatchingFontDescriptors(available);
        PB("coll-available-nonempty", all != NULL && CFArrayGetCount(all) > 0);
        if (all && CFArrayGetCount(all) > 0) {
            CTFontDescriptorRef first = (CTFontDescriptorRef)CFArrayGetValueAtIndex(all, 0);
            CFStringRef family = (CFStringRef)CTFontDescriptorCopyAttribute(first, kCTFontFamilyNameAttribute);
            PB("coll-available-family-nonnull", family != NULL);
            if (family) {
                CFMutableDictionaryRef query = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CFDictionarySetValue(query, kCTFontFamilyNameAttribute, family);
                CTFontDescriptorRef qd = CTFontDescriptorCreateWithAttributes(query);
                CFArrayRef qa = CFArrayCreate(NULL, (const void **)&qd, 1, &kCFTypeArrayCallBacks);
                CTFontCollectionRef filtered = CTFontCollectionCreateCopyWithFontDescriptors(available, qa, NULL);
                CFArrayRef fm = filtered ? CTFontCollectionCreateMatchingFontDescriptors(filtered) : NULL;
                PB("coll-family-filter-nonempty", fm != NULL && CFArrayGetCount(fm) > 0);
                PB("coll-family-filter-nonnull", fm != NULL);
                if (fm) CFRelease(fm);
                if (filtered) CFRelease(filtered);
                CFRelease(qa);
                CFRelease(qd);
                CFRelease(query);
                CFRelease(family);
            }
        }
        if (all) CFRelease(all);
        CFRelease(available);
    }

    // ---- glyph info ----
    if (font) {
        CGGlyph ga = CTFontGetGlyphWithName(font, CFSTR("A"));
        CTGlyphInfoRef gi = CTGlyphInfoCreateWithGlyphName(CFSTR("A"), font, CFSTR("A"));
        PB("glyphinfo-nonnull", gi != NULL);
        PS("glyphinfo-name", gi ? CTGlyphInfoGetGlyphName(gi) : NULL);
        P("glyphinfo-glyph-eq: %d", gi ? (CTGlyphInfoGetGlyph(gi) == ga) : -1);
        P("glyphinfo-cid: %u", gi ? (unsigned)CTGlyphInfoGetCharacterIdentifier(gi) : 0);
        if (gi) CFRelease(gi);
        CTGlyphInfoRef gi2 = CTGlyphInfoCreateWithGlyph(ga, font, CFSTR("A"));
        P("glyphinfo2-name-null: %d", gi2 ? (CTGlyphInfoGetGlyphName(gi2) == NULL) : -1);
        P("glyphinfo2-glyph-eq: %d", gi2 ? (CTGlyphInfoGetGlyph(gi2) == ga) : -1);
        if (gi2) CFRelease(gi2);
    }
    CTGlyphInfoRef gi3 = CTGlyphInfoCreateWithCharacterIdentifier(1234, kCTCharacterCollectionAdobeJapan1, CFSTR("A"));
    P("glyphinfo3-cid: %u", gi3 ? (unsigned)CTGlyphInfoGetCharacterIdentifier(gi3) : 0);
    P("glyphinfo3-coll: %d", gi3 ? (int)CTGlyphInfoGetCharacterCollection(gi3) : -1);
    if (gi3) CFRelease(gi3);
    PB("glyphinfo-typeid-stable", CTGlyphInfoGetTypeID() == CTGlyphInfoGetTypeID());

    P("F52-CTPROBE-END");

    if (font) CFRelease(font);
    CFRelease(desc24);
    CFRelease(desc);
    [pool release];
    return 0;
}
