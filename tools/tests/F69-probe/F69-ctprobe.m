// SPDX-License-Identifier: MPL-2.0
// F69 host/guest differential probe for CoreText breadth 4: attribute and
// option constants, paragraph style, run delegate, font descriptor matching,
// font collection, typesetter and framesetter edges.
// Usage: F69-ctprobe <text.ttf> <serif.ttf> <mono.ttf> <collection.ttc>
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
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) strcpy(buf, "?");
    P("%s: %s", key, buf);
}

static NSString *numDesc(id v) {
    if (![v isKindOfClass:[NSNumber class]]) return [v description];
    NSNumber *n = v;
    const char *type = [n objCType];
    if (type && (strcmp(type, "f") == 0 || strcmp(type, "d") == 0))
        return [NSString stringWithFormat:@"%.6g", [n doubleValue]];
    return [NSString stringWithFormat:@"%lld", [n longLongValue]];
}

static void PVal(const char *key, CFTypeRef v) {
    if (v == NULL) { P("%s: (null)", key); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) { PS(key, (CFStringRef)v); return; }
    if (t == CFBooleanGetTypeID()) { P("%s: %d", key, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0); return; }
    if (t == CFNumberGetTypeID()) { P("%s: %s", key, [numDesc((id)v) UTF8String]); return; }
    PS(key, (CFStringRef)[(id)v description]);
}

static void PDict(const char *key, CFDictionaryRef d) {
    if (d == NULL) { P("%s: (null)", key); return; }
    NSMutableArray *parts = [NSMutableArray array];
    for (id k in [(NSDictionary *)d allKeys]) {
        id v = [(NSDictionary *)d objectForKey:k];
        NSString *vs = [v isKindOfClass:[NSString class]] ? v : numDesc(v);
        [parts addObject:[NSString stringWithFormat:@"%@=%@", [k description], vs]];
    }
    [parts sortUsingSelector:@selector(compare:)];
    P("%s: {%s}", key, [[parts componentsJoinedByString:@", "] UTF8String]);
}

static void PCount(const char *key, CFArrayRef a) {
    P("%s: %ld", key, a ? (long)CFArrayGetCount(a) : -1L);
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

static bool registerFontFile(NSString *path) {
    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, (CFStringRef)path, kCFURLPOSIXPathStyle, false);
    if (url == NULL) return false;
    bool ok = CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, NULL);
    CFRelease(url);
    return ok;
}

static CFAttributedStringRef attrString(NSString *s, CTFontRef font, CFDictionaryRef extra) {
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    if (font) [attrs setObject:(id)font forKey:(id)kCTFontAttributeName];
    if (extra) [attrs addEntriesFromDictionary:(NSDictionary *)extra];
    return CFAttributedStringCreate(NULL, (CFStringRef)s, (CFDictionaryRef)attrs);
}

// ---- constants ----

static void PK(const char *prefix, const char *name, CFStringRef value) {
    char key[128];
    snprintf(key, sizeof(key), "%s-%s", prefix, name);
    PS(key, value);
}

// ---- paragraph style ----

static void GetU8(const char *key, CTParagraphStyleRef ps, CTParagraphStyleSpecifier spec) {
    uint8_t v = 0xAB;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, spec, sizeof(v), &v);
    if (ok) P("%s: %u", key, (unsigned)v); else P("%s: (false)", key);
}

static void GetI8(const char *key, CTParagraphStyleRef ps, CTParagraphStyleSpecifier spec) {
    int8_t v = 0x55;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, spec, sizeof(v), &v);
    if (ok) P("%s: %d", key, (int)v); else P("%s: (false)", key);
}

static void GetCGFloat(const char *key, CTParagraphStyleRef ps, CTParagraphStyleSpecifier spec) {
    CGFloat v = -12345;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, spec, sizeof(v), &v);
    if (ok) P("%s: %.6g", key, (double)v); else P("%s: (false)", key);
}

static void GetLineBoundsOptions(const char *key, CTParagraphStyleRef ps) {
    CTLineBoundsOptions v = (CTLineBoundsOptions)-1;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierLineBoundsOptions, sizeof(v), &v);
    if (ok) P("%s: %llu", key, (unsigned long long)v); else P("%s: (false)", key);
}

static void GetTabStops(const char *key, CTParagraphStyleRef ps, bool printFirst) {
    CFArrayRef tabs = NULL;
    bool ok = CTParagraphStyleGetValueForSpecifier(ps, kCTParagraphStyleSpecifierTabStops, sizeof(tabs), &tabs);
    P("%s: %d %ld", key, ok, (ok && tabs) ? (long)CFArrayGetCount(tabs) : -1L);
    if (ok && tabs && printFirst && CFArrayGetCount(tabs) > 0) {
        CTTextTabRef t0 = (CTTextTabRef)CFArrayGetValueAtIndex(tabs, 0);
        P("%s-first: %.6g %u", key, (double)CTTextTabGetLocation(t0), (unsigned)CTTextTabGetAlignment(t0));
    }
}

// ---- run delegate ----

static int rdDeallocCount = 0;
static void rdDealloc(void *refCon) { (void)refCon; rdDeallocCount++; }
static CGFloat rdAscent(void *refCon) { (void)refCon; return 10.0; }
static CGFloat rdDescent(void *refCon) { (void)refCon; return 3.0; }
static CGFloat rdWidth(void *refCon) { (void)refCon; return 7.0; }

// ---- descriptor progress ----

@interface ProgressRecorder : NSObject {
@public
    NSMutableArray *states;
    NSMutableArray *keys;
}
@end
@implementation ProgressRecorder
- init {
    self = [super init];
    states = [[NSMutableArray alloc] init];
    keys = [[NSMutableArray alloc] init];
    return self;
}
- (void)record:(CTFontDescriptorMatchingState)state dict:(CFDictionaryRef)dict {
    [states addObject:[NSNumber numberWithLong:(long)state]];
    NSMutableArray *ks = [NSMutableArray array];
    if (dict) {
        NSDictionary *d = (NSDictionary *)dict;
        for (id k in [d allKeys]) {
            id v = [d objectForKey:k];
            NSString *vs = [v isKindOfClass:[NSArray class]] ? [NSString stringWithFormat:@"array:%lu", (unsigned long)[v count]] : [v description];
            [ks addObject:[NSString stringWithFormat:@"%@=%@", k, vs]];
        }
        [ks sortUsingSelector:@selector(compare:)];
    }
    [keys addObject:[ks componentsJoinedByString:@","]];
}
- (NSString *)stateString {
    NSMutableArray *parts = [NSMutableArray array];
    for (NSUInteger i = 0; i < [states count]; i++)
        [parts addObject:[NSString stringWithFormat:@"%ld[%@]", (long)[[states objectAtIndex:i] longValue], [keys objectAtIndex:i]]];
    return [parts componentsJoinedByString:@";"];
}
- (void)dealloc { [states release]; [keys release]; [super dealloc]; }
@end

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

    P("F69-PROBE");
    signal(SIGALRM, watchdog);
    alarm(6);
    bool regText = registerFontFile(textPath);
    bool regSerif = registerFontFile(serifPath);
    bool regMono = registerFontFile(monoPath);
    bool regDup = registerFontFile(textPath);
    P("reg-text: %d", regText);
    P("reg-serif: %d", regSerif);
    P("reg-mono: %d", regMono);
    P("reg-dup: %d", regDup);
    (void)collPath;

    const char *section = "constants";
    @try {
    // ---- attribute and option constants ----
    PK("attr", "font", kCTFontAttributeName);
    PK("attr", "fg-from-context", kCTForegroundColorFromContextAttributeName);
    PK("attr", "kern", kCTKernAttributeName);
    PK("attr", "tracking", kCTTrackingAttributeName);
    PK("attr", "ligature", kCTLigatureAttributeName);
    PK("attr", "foreground-color", kCTForegroundColorAttributeName);
    PK("attr", "background-color", kCTBackgroundColorAttributeName);
    PK("attr", "paragraph-style", kCTParagraphStyleAttributeName);
    PK("attr", "stroke-width", kCTStrokeWidthAttributeName);
    PK("attr", "stroke-color", kCTStrokeColorAttributeName);
    PK("attr", "underline-style", kCTUnderlineStyleAttributeName);
    PK("attr", "superscript", kCTSuperscriptAttributeName);
    PK("attr", "underline-color", kCTUnderlineColorAttributeName);
    PK("attr", "vertical-forms", kCTVerticalFormsAttributeName);
    PK("attr", "horizontal-in-vertical", kCTHorizontalInVerticalFormsAttributeName);
    PK("attr", "glyph-info", kCTGlyphInfoAttributeName);
    PK("attr", "character-shape", kCTCharacterShapeAttributeName);
    PK("attr", "language", kCTLanguageAttributeName);
    PK("attr", "run-delegate", kCTRunDelegateAttributeName);
    PK("attr", "baseline-class", kCTBaselineClassAttributeName);
    PK("attr", "baseline-info", kCTBaselineInfoAttributeName);
    PK("attr", "baseline-reference-info", kCTBaselineReferenceInfoAttributeName);
    PK("attr", "baseline-offset", kCTBaselineOffsetAttributeName);
    PK("attr", "writing-direction", kCTWritingDirectionAttributeName);
    PK("attr", "ruby-annotation", kCTRubyAnnotationAttributeName);

    PK("key", "fd-match-source", kCTFontDescriptorMatchingSourceDescriptor);
    PK("key", "fd-match-descriptors", kCTFontDescriptorMatchingDescriptors);
    PK("key", "fd-match-result", kCTFontDescriptorMatchingResult);
    PK("key", "fd-match-percentage", kCTFontDescriptorMatchingPercentage);
    PK("key", "fd-match-current-asset", kCTFontDescriptorMatchingCurrentAssetSize);
    PK("key", "fd-match-total-downloaded", kCTFontDescriptorMatchingTotalDownloadedSize);
    PK("key", "fd-match-total-asset", kCTFontDescriptorMatchingTotalAssetSize);
    PK("key", "fd-match-error", kCTFontDescriptorMatchingError);
    PK("key", "fc-opt-remove-dup", kCTFontCollectionRemoveDuplicatesOption);
    PK("key", "fc-opt-include-disabled", kCTFontCollectionIncludeDisabledFontsOption);
    PK("key", "fc-opt-disallow-auto", kCTFontCollectionDisallowAutoActivationOption);
    PK("key", "ts-opt-unbounded", kCTTypesetterOptionAllowUnboundedLayout);
    PK("key", "ts-opt-no-bidi", kCTTypesetterOptionDisableBidiProcessing);
    PK("key", "ts-opt-forced-level", kCTTypesetterOptionForcedEmbeddingLevel);
    P("enum-fc-copy-default: %lu", (unsigned long)kCTFontCollectionCopyDefaultOptions);
    P("enum-fc-copy-unique: %lu", (unsigned long)kCTFontCollectionCopyUnique);
    P("enum-fc-copy-sort: %lu", (unsigned long)kCTFontCollectionCopyStandardSort);
    P("enum-frame-top-to-bottom: %lu", (unsigned long)kCTFrameProgressionTopToBottom);
    P("enum-frame-right-to-left: %lu", (unsigned long)kCTFrameProgressionRightToLeft);
    P("enum-frame-left-to-right: %lu", (unsigned long)kCTFrameProgressionLeftToRight);
    P("enum-frame-fill-evenodd: %lu", (unsigned long)kCTFramePathFillEvenOdd);
    P("enum-frame-fill-winding: %lu", (unsigned long)kCTFramePathFillWindingNumber);
    P("enum-ff-unrecognized: %lu", (unsigned long)kCTFontFormatUnrecognized);
    P("enum-ff-opentype-ps: %lu", (unsigned long)kCTFontFormatOpenTypePostScript);
    P("enum-ff-opentype-tt: %lu", (unsigned long)kCTFontFormatOpenTypeTrueType);
    P("enum-ff-truetype: %lu", (unsigned long)kCTFontFormatTrueType);
    P("enum-ff-postscript: %lu", (unsigned long)kCTFontFormatPostScript);
    P("enum-ff-bitmap: %lu", (unsigned long)kCTFontFormatBitmap);

    section = "paragraph";
    // ---- paragraph style ----
    {
        CTParagraphStyleRef ps = CTParagraphStyleCreate(NULL, 0);
        P("para-nonnull: %d", ps != NULL);
        P("para-typeid-nonzero: %d", CTParagraphStyleGetTypeID() != 0);
        GetU8("para-default-alignment", ps, kCTParagraphStyleSpecifierAlignment);
        GetCGFloat("para-default-firstline-indent", ps, kCTParagraphStyleSpecifierFirstLineHeadIndent);
        GetCGFloat("para-default-head-indent", ps, kCTParagraphStyleSpecifierHeadIndent);
        GetCGFloat("para-default-tail-indent", ps, kCTParagraphStyleSpecifierTailIndent);
        GetTabStops("para-default-tabstops", ps, true);
        GetCGFloat("para-default-tab-interval", ps, kCTParagraphStyleSpecifierDefaultTabInterval);
        GetU8("para-default-break-mode", ps, kCTParagraphStyleSpecifierLineBreakMode);
        GetCGFloat("para-default-height-multiple", ps, kCTParagraphStyleSpecifierLineHeightMultiple);
        GetCGFloat("para-default-max-height", ps, kCTParagraphStyleSpecifierMaximumLineHeight);
        GetCGFloat("para-default-min-height", ps, kCTParagraphStyleSpecifierMinimumLineHeight);
        GetCGFloat("para-default-line-spacing", ps, kCTParagraphStyleSpecifierLineSpacing);
        GetCGFloat("para-default-para-spacing", ps, kCTParagraphStyleSpecifierParagraphSpacing);
        GetCGFloat("para-default-para-before", ps, kCTParagraphStyleSpecifierParagraphSpacingBefore);
        GetI8("para-default-writing-direction", ps, kCTParagraphStyleSpecifierBaseWritingDirection);
        GetCGFloat("para-default-max-line-spacing", ps, kCTParagraphStyleSpecifierMaximumLineSpacing);
        GetCGFloat("para-default-min-line-spacing", ps, kCTParagraphStyleSpecifierMinimumLineSpacing);
        GetCGFloat("para-default-line-spacing-adjust", ps, kCTParagraphStyleSpecifierLineSpacingAdjustment);
        GetLineBoundsOptions("para-default-line-bounds-options", ps);

        CTTextAlignment center = kCTTextAlignmentCenter;
        CGFloat spacing = 5.5;
        CTParagraphStyleSetting settings[2];
        settings[0].spec = kCTParagraphStyleSpecifierAlignment;
        settings[0].valueSize = sizeof(center);
        settings[0].value = &center;
        settings[1].spec = kCTParagraphStyleSpecifierLineSpacing;
        settings[1].valueSize = sizeof(spacing);
        settings[1].value = &spacing;
        CTParagraphStyleRef set = CTParagraphStyleCreate(settings, 2);
        GetU8("para-set-alignment", set, kCTParagraphStyleSpecifierAlignment);
        GetCGFloat("para-set-line-spacing", set, kCTParagraphStyleSpecifierLineSpacing);
        GetCGFloat("para-set-other-default", set, kCTParagraphStyleSpecifierHeadIndent);
        GetU8("para-set-tabstops-spec", set, kCTParagraphStyleSpecifierTabStops);
        GetTabStops("para-set-tabstops", set, false);

        CTParagraphStyleRef copy = CTParagraphStyleCreateCopy(set);
        P("para-copy-distinct: %d", copy != NULL && copy != set);
        GetU8("para-copy-alignment", copy, kCTParagraphStyleSpecifierAlignment);

        uint8_t b8 = 0;
        P("para-small-buffer: %d", CTParagraphStyleGetValueForSpecifier(set, kCTParagraphStyleSpecifierAlignment, 0, &b8));
        P("para-count-spec: %d", CTParagraphStyleGetValueForSpecifier(set, kCTParagraphStyleSpecifierCount, sizeof(b8), &b8));
        P("para-null-buffer: %d", CTParagraphStyleGetValueForSpecifier(set, kCTParagraphStyleSpecifierAlignment, sizeof(b8), NULL));
        if (set) CFRelease(set);
        if (copy) CFRelease(copy);
        if (ps) CFRelease(ps);
    }

    section = "run-delegate";
    // ---- run delegate ----
    {
        CTRunDelegateCallbacks cb;
        memset(&cb, 0, sizeof(cb));
        cb.version = kCTRunDelegateVersion1;
        cb.dealloc = rdDealloc;
        cb.getAscent = rdAscent;
        cb.getDescent = rdDescent;
        cb.getWidth = rdWidth;
        int cookie = 42;
        rdDeallocCount = 0;
        CTRunDelegateRef rd = CTRunDelegateCreate(&cb, &cookie);
        P("rd-nonnull: %d", rd != NULL);
        P("rd-typeid-nonzero: %d", CTRunDelegateGetTypeID() != 0);
        P("rd-refcon: %d", rd != NULL && CTRunDelegateGetRefCon(rd) == &cookie);
        CTRunDelegateCallbacks bad = cb;
        bad.version = 2;
        P("rd-version2-null: %d", CTRunDelegateCreate(&bad, NULL) == NULL);
        bad.version = 0;
        P("rd-version0-null: %d", CTRunDelegateCreate(&bad, NULL) == NULL);
        P("rd-null-callbacks: %d", CTRunDelegateCreate(NULL, NULL) == NULL);
        P("rd-dealloc-before: %d", rdDeallocCount);
        CFRetain(rd);
        CFRelease(rd);
        P("rd-dealloc-extra-retain: %d", rdDeallocCount);
        CFRelease(rd);
        P("rd-dealloc-after: %d", rdDeallocCount);
    }

    section = "font-descriptor";
    // ---- font descriptor matching ----
    {
        NSData *textData = [NSData dataWithContentsOfFile:textPath];
        CTFontDescriptorRef dataDesc = textData ? CTFontManagerCreateFontDescriptorFromData((CFDataRef)textData) : NULL;
        P("fd-data-nonnull: %d", dataDesc != NULL);
        P("fd-typeid-nonzero: %d", CTFontDescriptorGetTypeID() != 0);
        if (dataDesc) {
            CFTypeRef v = CTFontDescriptorCopyAttribute(dataDesc, kCTFontNameAttribute);
            PS("fd-data-name", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(dataDesc, kCTFontURLAttribute);
            P("fd-data-url-null: %d", v == NULL); if (v) CFRelease(v);
            CFRelease(dataDesc);
        }

        CTFontDescriptorRef named = CTFontDescriptorCreateWithNameAndSize(CFSTR("Inter-Medium"), 12);
        P("fd-named-nonnull: %d", named != NULL);
        PDict("fd-named-attrs", CTFontDescriptorCopyAttributes(named));
        MARK("fd-create-from-desc");
        CTFontRef namedFont = CTFontCreateWithFontDescriptor(named, 12, NULL);
        P("fd-create-nonnull: %d", namedFont != NULL);
        MARK("fd-copy-family-from-font");
        CFStringRef namedFamily = namedFont ? CTFontCopyFamilyName(namedFont) : NULL;
        PS("fd-font-family", namedFamily); if (namedFamily) CFRelease(namedFamily);
        if (namedFont) CFRelease(namedFont);
        MARK("fd-copy-attr-family");
        P("fd-marker-family-call");
        CFTypeRef v = CTFontDescriptorCopyAttribute(named, kCTFontFamilyNameAttribute);
        P("fd-marker-family-ret: %d", v != NULL);
        PS("fd-named-family", (CFStringRef)v); if (v) CFRelease(v);
        P("fd-marker-family-done");

        MARK("fd-match");
        CTFontDescriptorRef m1 = CTFontDescriptorCreateMatchingFontDescriptor(named, NULL);
        P("fd-match-nonnull: %d", m1 != NULL);
        if (m1) {
            v = CTFontDescriptorCopyAttribute(m1, kCTFontNameAttribute);
            PS("fd-match-name", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(m1, kCTFontFamilyNameAttribute);
            PS("fd-match-family", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(m1, kCTFontFormatAttribute);
            PVal("fd-match-format", v); if (v) CFRelease(v);
        }
        CFArrayRef ms = CTFontDescriptorCreateMatchingFontDescriptors(named, NULL);
        PCount("fd-match-count", ms);
        if (ms) CFRelease(ms);

        const void *mandKeys[] = { kCTFontNameAttribute };
        const void *mandVals[] = { CFSTR("Inter-Medium") };
        CFSetRef mand = CFSetCreate(NULL, mandKeys, 1, &kCFTypeSetCallBacks);
        (void)mandVals;
        CFArrayRef ms2 = CTFontDescriptorCreateMatchingFontDescriptors(named, mand);
        PCount("fd-match-mandatory-count", ms2);
        if (ms2) CFRelease(ms2);
        CFRelease(mand);

        CFMutableDictionaryRef extra = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CGFloat size24 = 24;
        CFNumberRef sizeNum = CFNumberCreate(NULL, kCFNumberCGFloatType, &size24);
        CFDictionarySetValue(extra, kCTFontSizeAttribute, sizeNum);
        CFRelease(sizeNum);
        CTFontDescriptorRef copied = CTFontDescriptorCreateCopyWithAttributes(named, extra);
        CFRelease(extra);
        v = CTFontDescriptorCopyAttribute(copied, kCTFontSizeAttribute);
        PVal("fd-copy-attr-size", v); if (v) CFRelease(v);
        v = CTFontDescriptorCopyAttribute(copied, kCTFontNameAttribute);
        PS("fd-copy-attr-name", (CFStringRef)v); if (v) CFRelease(v);
        if (copied) CFRelease(copied);

        CTFontDescriptorRef fam = CTFontDescriptorCreateCopyWithFamily(named, CFSTR("Inter"));
        P("fd-copy-family-nonnull: %d", fam != NULL);
        if (fam) {
            v = CTFontDescriptorCopyAttribute(fam, kCTFontFamilyNameAttribute);
            PS("fd-copy-family-family", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(fam, kCTFontNameAttribute);
            PS("fd-copy-family-name", (CFStringRef)v); if (v) CFRelease(v);
            CFRelease(fam);
        }

        MARK("fd-traits");
        CTFontRef textFont = fontFromFile(textPath);
        if (textFont) {
            CTFontDescriptorRef fdesc = CTFontCopyFontDescriptor(textFont);
            CTFontDescriptorRef traitsDesc = CTFontDescriptorCreateCopyWithSymbolicTraits(fdesc, kCTFontTraitBold, kCTFontTraitBold);
            P("fd-copy-traits-mismatch-null: %d", traitsDesc == NULL);
            if (traitsDesc) CFRelease(traitsDesc);
            traitsDesc = CTFontDescriptorCreateCopyWithSymbolicTraits(fdesc, 0, kCTFontTraitBold);
            P("fd-copy-traits-match-nonnull: %d", traitsDesc != NULL);
            if (traitsDesc) CFRelease(traitsDesc);

            CFStringRef lang = NULL;
            v = CTFontDescriptorCopyLocalizedAttribute(fdesc, kCTFontFamilyNameAttribute, &lang);
            PS("fd-localized-family", (CFStringRef)v); if (v) CFRelease(v);
            PS("fd-localized-lang", lang); if (lang) CFRelease(lang);
            lang = NULL;
            v = CTFontDescriptorCopyLocalizedAttribute(fdesc, kCTFontSizeAttribute, &lang);
            P("fd-localized-size-null: %d", v == NULL);
            P("fd-localized-size-lang-null: %d", lang == NULL);
            if (v) CFRelease(v);
            if (lang) CFRelease(lang);
            CFRelease(fdesc);
            CFRelease(textFont);
        } else P("fd-copy-traits: (null font)");

        MARK("fd-progress");
        const void *one = named;
        CFArrayRef descs = CFArrayCreate(NULL, &one, 1, &kCFTypeArrayCallBacks);
        ProgressRecorder *rec = [[ProgressRecorder alloc] init];
        bool matched = CTFontDescriptorMatchFontDescriptorsWithProgressHandler(descs, NULL,
            ^bool(CTFontDescriptorMatchingState state, CFDictionaryRef progressDictionary) {
                [rec record:state dict:progressDictionary];
                return true;
            });
        P("fd-progress-result: %d", matched);
        [rec release];
        CFRelease(descs);
        CFRelease(named);
    }

    section = "font-collection";
    // ---- font collection ----
    {
        MARK("fc");
        CTFontDescriptorRef textDesc = CTFontDescriptorCreateWithNameAndSize(CFSTR("Inter-Medium"), 12);
        CTFontDescriptorRef serifDesc = CTFontDescriptorCreateWithNameAndSize(CFSTR("C059-Roman"), 12);
        const void *q1[] = { textDesc };
        CFArrayRef query = CFArrayCreate(NULL, q1, 1, &kCFTypeArrayCallBacks);
        CTFontCollectionRef coll = CTFontCollectionCreateWithFontDescriptors(query, NULL);
        P("fc-nonnull: %d", coll != NULL);
        P("fc-typeid-nonzero: %d", CTFontCollectionGetTypeID() != 0);
        CFArrayRef qcopy = CTFontCollectionCopyQueryDescriptors(coll);
        PCount("fc-query-count", qcopy);
        if (qcopy) CFRelease(qcopy);
        P("fc-exclusion-null: %d", CTFontCollectionCopyExclusionDescriptors(coll) == NULL);

        CFArrayRef matches = CTFontCollectionCreateMatchingFontDescriptors(coll);
        PCount("fc-match-count", matches);
        if (matches && CFArrayGetCount(matches) > 0) {
            CTFontDescriptorRef d0 = (CTFontDescriptorRef)CFArrayGetValueAtIndex(matches, 0);
            CFTypeRef v = CTFontDescriptorCopyAttribute(d0, kCTFontNameAttribute);
            PS("fc-match-first-name", (CFStringRef)v); if (v) CFRelease(v);
        }
        if (matches) CFRelease(matches);

        CFArrayRef names = CTFontCollectionCopyFontAttribute(coll, kCTFontNameAttribute, kCTFontCollectionCopyDefaultOptions);
        PCount("fc-fontattr-count", names);
        if (names && CFArrayGetCount(names) > 0) PS("fc-fontattr-first", (CFStringRef)CFArrayGetValueAtIndex(names, 0));
        if (names) CFRelease(names);
        names = CTFontCollectionCopyFontAttribute(coll, kCTFontNameAttribute, kCTFontCollectionCopyUnique | kCTFontCollectionCopyStandardSort);
        PCount("fc-fontattr-unique-count", names);
        if (names) CFRelease(names);

        const void *an[] = { kCTFontFamilyNameAttribute };
        CFSetRef attrNames = CFSetCreate(NULL, an, 1, &kCFTypeSetCallBacks);
        CFArrayRef attrDicts = CTFontCollectionCopyFontAttributes(coll, attrNames, 0);
        PCount("fc-fontattrs-count", attrDicts);
        if (attrDicts && CFArrayGetCount(attrDicts) > 0)
            PDict("fc-fontattrs-first", (CFDictionaryRef)CFArrayGetValueAtIndex(attrDicts, 0));
        if (attrDicts) CFRelease(attrDicts);
        CFRelease(attrNames);

        const void *q2[] = { serifDesc };
        CFArrayRef serifQuery = CFArrayCreate(NULL, q2, 1, &kCFTypeArrayCallBacks);
        CTFontCollectionRef copy = CTFontCollectionCreateCopyWithFontDescriptors(coll, serifQuery, NULL);
        CFArrayRef cq = CTFontCollectionCopyQueryDescriptors(copy);
        PCount("fc-copy-query-count", cq);
        if (cq) CFRelease(cq);
        CFArrayRef cm = CTFontCollectionCreateMatchingFontDescriptors(copy);
        PCount("fc-copy-match-count", cm);
        if (cm && CFArrayGetCount(cm) > 0) {
            CFTypeRef v = CTFontDescriptorCopyAttribute((CTFontDescriptorRef)CFArrayGetValueAtIndex(cm, 0), kCTFontNameAttribute);
            PS("fc-copy-match-first", (CFStringRef)v); if (v) CFRelease(v);
        }
        if (cm) CFRelease(cm);
        if (copy) CFRelease(copy);

        CTMutableFontCollectionRef mut = CTFontCollectionCreateMutableCopy(coll);
        P("fc-mutable-nonnull: %d", mut != NULL);
        CTFontCollectionSetQueryDescriptors(mut, serifQuery);
        CFArrayRef mq = CTFontCollectionCopyQueryDescriptors(mut);
        PCount("fc-mutable-query-count", mq);
        if (mq) CFRelease(mq);
        const void *ex[] = { serifDesc };
        CFArrayRef exclusion = CFArrayCreate(NULL, ex, 1, &kCFTypeArrayCallBacks);
        CTFontCollectionSetExclusionDescriptors(mut, exclusion);
        CFArrayRef mutMatches = CTFontCollectionCreateMatchingFontDescriptors(mut);
        PCount("fc-mutable-excluded-count", mutMatches);
        if (mutMatches) CFRelease(mutMatches);
        CFArrayRef xcopy = CTFontCollectionCopyExclusionDescriptors(mut);
        PCount("fc-mutable-exclusion-count", xcopy);
        if (xcopy) CFRelease(xcopy);
        if (exclusion) CFRelease(exclusion);
        if (mut) CFRelease(mut);

        CTFontCollectionRef avail = CTFontCollectionCreateFromAvailableFonts(NULL);
        P("fc-available-nonnull: %d", avail != NULL);
        CFArrayRef aq = CTFontCollectionCopyQueryDescriptors(avail);
        PCount("fc-available-query-count", aq);
        if (aq && CFArrayGetCount(aq) > 0) {
            CTFontDescriptorRef q0 = (CTFontDescriptorRef)CFArrayGetValueAtIndex(aq, 0);
            PDict("fc-available-query-first", CTFontDescriptorCopyAttributes(q0));
        }
        if (aq) CFRelease(aq);
        if (avail) CFRelease(avail);

        if (serifQuery) CFRelease(serifQuery);
        if (coll) CFRelease(coll);
        if (query) CFRelease(query);
        if (textDesc) CFRelease(textDesc);
        if (serifDesc) CFRelease(serifDesc);
    }

    section = "typesetter";
    // ---- typesetter ----
    {
        MARK("ts");
        CTFontRef font = fontFromFile(textPath);
        P("ts-font-nonnull: %d", font != NULL);
        if (font) {
            CFAttributedStringRef as = attrString(@"Hello world", font, NULL);
            CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(as);
            P("ts-nonnull: %d", ts != NULL);
            P("ts-typeid-nonzero: %d", CTTypesetterGetTypeID() != 0);
            P("ts-break-wide: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 1e6));
            P("ts-break-30: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 30.0));
            P("ts-break-60: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 60.0));
            P("ts-break-tiny: %ld", (long)CTTypesetterSuggestLineBreak(ts, 0, 0.1));
            P("ts-break-mid-start: %ld", (long)CTTypesetterSuggestLineBreak(ts, 6, 1e6));
            P("ts-break-past-end: %ld", (long)CTTypesetterSuggestLineBreak(ts, 11, 30.0));
            P("ts-cluster-30: %ld", (long)CTTypesetterSuggestClusterBreak(ts, 0, 30.0));
            P("ts-cluster-tiny: %ld", (long)CTTypesetterSuggestClusterBreak(ts, 0, 0.1));
            P("ts-break-offset-30-10: %ld", (long)CTTypesetterSuggestLineBreakWithOffset(ts, 0, 30.0, 10.0));
            P("ts-cluster-offset-30-10: %ld", (long)CTTypesetterSuggestClusterBreakWithOffset(ts, 0, 30.0, 10.0));
            CTLineRef line = CTTypesetterCreateLine(ts, CFRangeMake(0, 5));
            P("ts-line-nonnull: %d", line != NULL);
            if (line) {
                P("ts-line-width: %.6g", (double)CTLineGetTypographicBounds(line, NULL, NULL, NULL));
                CFRange r = CTLineGetStringRange(line);
                P("ts-line-range: %ld %ld", (long)r.location, (long)r.length);
                CFRelease(line);
            }
            line = CTTypesetterCreateLineWithOffset(ts, CFRangeMake(0, 5), 10.0);
            if (line) {
                CGRect b = CTLineGetBoundsWithOptions(line, 0);
                P("ts-line-offset-bounds: %.6g %.6g %.6g %.6g", (double)b.origin.x, (double)b.origin.y, (double)b.size.width, (double)b.size.height);
                CFRelease(line);
            } else P("ts-line-offset-bounds: (null)");
            CFAttributedStringRef empty = attrString(@"", font, NULL);
            CTTypesetterRef ets = CTTypesetterCreateWithAttributedString(empty);
            P("ts-empty-break: %ld", (long)CTTypesetterSuggestLineBreak(ets, 0, 100.0));
            CTLineRef eline = CTTypesetterCreateLine(ets, CFRangeMake(0, 0));
            P("ts-empty-line-nonnull: %d", eline != NULL);
            if (eline) {
                P("ts-empty-line-width: %.6g", (double)CTLineGetTypographicBounds(eline, NULL, NULL, NULL));
                CFRelease(eline);
            }
            CFRelease(ets);
            CFRelease(empty);
            CFRelease(ts);
            CFRelease(as);
            CFRelease(font);
        }
    }

    section = "framesetter";
    // ---- framesetter ----
    {
        MARK("fs");
        CTFontRef font = fontFromFile(textPath);
        if (font) {
            CFAttributedStringRef as = attrString(@"Hello world hello world", font, NULL);
            CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
            P("fs-nonnull: %d", fs != NULL);
            P("fs-typeid-nonzero: %d", CTFramesetterGetTypeID() != 0);
            CFRange fit = CFRangeMake(-1, -1);
            CGSize size = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(1000, 1000), &fit);
            P("fs-suggest-wide-height: %.6g", (double)size.height);
            P("fs-suggest-wide-fit: %ld %ld", (long)fit.location, (long)fit.length);
            fit = CFRangeMake(-1, -1);
            size = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(40, 1000), &fit);
            P("fs-suggest-narrow-height: %.6g", (double)size.height);
            P("fs-suggest-narrow-fit: %ld %ld", (long)fit.location, (long)fit.length);
            fit = CFRangeMake(-1, -1);
            size = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(1000, 10), &fit);
            P("fs-suggest-short-height: %.6g", (double)size.height);
            P("fs-suggest-short-fit: %ld %ld", (long)fit.location, (long)fit.length);
            CTTypesetterRef ts = CTFramesetterGetTypesetter(fs);
            P("fs-typesetter-nonnull: %d", ts != NULL);
            CGMutablePathRef path = CGPathCreateMutable();
            CGPathAddRect(path, NULL, CGRectMake(0, 0, 200, 100));
            CFDictionaryRef attrs = (CFDictionaryRef)[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:kCTFrameProgressionTopToBottom] forKey:(id)kCTFrameProgressionAttributeName];
            CTFrameRef frame = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, attrs);
            P("fs-frame-nonnull: %d", frame != NULL);
            if (frame) {
                CFArrayRef lines = CTFrameGetLines(frame);
                PCount("fs-frame-lines", lines);
                CFRange sr = CTFrameGetStringRange(frame);
                P("fs-frame-string-range: %ld %ld", (long)sr.location, (long)sr.length);
                CFRange vr = CTFrameGetVisibleStringRange(frame);
                P("fs-frame-visible-range: %ld %ld", (long)vr.location, (long)vr.length);
                CFIndex n = lines ? CFArrayGetCount(lines) : 0;
                CGPoint origins[8];
                if (n > 8) n = 8;
                CTFrameGetLineOrigins(frame, CFRangeMake(0, n), origins);
                for (CFIndex i = 0; i < n; i++)
                    P("fs-frame-origin-%ld: %.6g %.6g", (long)i, (double)origins[i].x, (double)origins[i].y);
                CFDictionaryRef fa = CTFrameGetFrameAttributes(frame);
                PVal("fs-frame-attrs-progression", fa ? CFDictionaryGetValue(fa, kCTFrameProgressionAttributeName) : NULL);
                CGPathRef fp = CTFrameGetPath(frame);
                P("fs-frame-path-nonnull: %d", fp != NULL);
                if (fp) {
                    CGRect b = CGPathGetBoundingBox(fp);
                    P("fs-frame-path-bounds: %.6g %.6g %.6g %.6g", (double)b.origin.x, (double)b.origin.y, (double)b.size.width, (double)b.size.height);
                }
                CFRelease(frame);
            }
            CGPathRelease(path);
            CFRelease(fs);
            CFRelease(as);
            CFRelease(font);
        }
    }

    } @catch (NSException *e) {
        P("EXC section=%s class=%s reason=%s", section, [[e name] UTF8String], [[e reason] UTF8String]);
    }

    [pool drain];
    return 0;
}
